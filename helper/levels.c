// Reads the MPC's level meters off its screen and gives them to the S61's Mixer and Track pages, and what the
// tracks have on the timeline of its Arrange screen to the Arrange page.
//
// A script cannot read levels. While the S61 shows one of those and the MPC its Track Mixer or
// Main page, this borrows the MPC app's display buffers, maps them read-only and looks at the bars
// 20 times a second (see meters.c). It changes nothing in the app. Where the buffers cannot be had,
// or the picture is not one it knows, the S61 shows no meters.
//
// The same thread copies the MPC's open window to the S61's page popup, up to 10 times a second (see
// window.c), and a plugin's page to its page plugin. Only the rows that changed are drawn and sent. For its
// page sound it reads the waveform of a drum pad (see wave.c), only after the script says that it changed.
//
// And it reads the sequences and the song off the MPC's screen (see sequences.c): the names for the S61's
// screens, the rest for the script.

#define _GNU_SOURCE
#include "levels.h"
#include "display.h"
#include "effects.h"
#include "meters.h"
#include "scale.h"
#include "screens.h"
#include "sequences.h"
#include "wave.h"
#include "window.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <setjmp.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#ifndef SYS_pidfd_open
#define SYS_pidfd_open 434
#endif
#ifndef SYS_pidfd_getfd
#define SYS_pidfd_getfd 438
#endif

#define PICTURE_BYTES ((size_t)1280 * 800 * 4)
#define BUFFERS_MAX 8
#define READ_MS 50
#define IDLE_MS 200                          /* between looks whether meters are wanted */
#define BORROW_MS 3000                       /* at least this long between two searches for buffers */
#define AGAIN_MS 4                           /* before another look after a sudden fall, */
#define AGAIN_MAX 3                          /* at most this often */
#define COPY_MS 100                          /* between two looks at a window; */
#define COPY_TURNED_MS 250                   /* a turned picture has to be read as a whole */
#define POINTER_MS 40                        /* the S61's pointer on a plugin's page moves smoother, */
#define COPY_IDLE_MS 200                     /* and a page where nothing moves */
#define COPY_IDLE_AFTER_MS 3000              /* for this long can wait */
#define SETTLE_MS 6                          /* after a change, look again until it is over, */
#define SETTLE_MAX 3                         /* at most this often */
#define MISSING_MS 700                       /* then the S61 shows a page of its own */
#define WAVE_MS 100                          /* between two readings of a waveform, */
#define WAVE_SETTLE_MS 300                   /* until two are the same this long after the change */
#define WAVE_END_MS 1500                     /* or in any case this long after it, when a sound plays */
#define WAVE_IDLE_MS 50                      /* between two looks whether there is something new */
#define WAVE_AGAIN_MS 500                    /* and whether the MPC's page is back */
#define LANE_MS 200                          /* between two tracks of the timeline: all 8 take 1.6 s */
#define SEQUENCES_MS 250                     /* between two looks at the sequences, */
#define SEQUENCES_AGAIN_MS 60                /* and while something changes there */
#define CHECK_MS 1000                        /* between two looks whether the app still uses them */

void logf_(const char *fmt, ...);

static struct { uint32_t *map; ino_t id; int file; } buffers[BUFFERS_MAX];
                                             /* file: its descriptor in the app */
static int buffer_count;
static int process = -1;                     /* the app they belong to, as a pidfd */
static char fd_folder[64];                   /* and the folder that lists its open files */
static int upright;                          /* this app had the meters in a picture that is not turned */

// Set while this thread looks at the app's memory. Should that ever go away under it, the meters stay
// off and the rest of the helper goes on.
static __thread volatile sig_atomic_t looking;
static sigjmp_buf give_up;

void levels_fault(void) {
    if (looking) siglongjmp(give_up, 1);
}

static atomic_int question, answer, switches;          /* another thread asks this one for a look, see ask */
enum { NO_QUESTION, ASK_STRIPS, ASK_LAYER, ASK_PAD };
static char strip_names[METER_STRIPS][METER_STRIP_NAME];

static double now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}

#define REST_MS 15                           /* the least between two copies: a page that moves all the time takes long */
static void sleep_ms(double ms) {
    if (ms <= 0) return;
    struct timespec t = {(time_t)(ms / 1e3), (long)((ms - 1e3 * (int)(ms / 1e3)) * 1e6)};
    nanosleep(&t, NULL);
}

#ifndef LEVELS_TEST
// The process whose program is called MPC, or 0.
static int find_mpc(void) {
    DIR *proc = opendir("/proc");
    struct dirent *e;
    int found = 0;
    while (proc && !found && (e = readdir(proc)) != NULL) {
        char path[300], program[300];
        int pid = atoi(e->d_name);
        if (pid <= 0) continue;
        snprintf(path, sizeof path, "/proc/%d/exe", pid);
        ssize_t n = readlink(path, program, sizeof program - 1);
        if (n <= 0) continue;
        program[n] = 0;
        const char *name = strrchr(program, '/');
        if (name && strcmp(name, "/MPC") == 0) found = pid;
    }
    if (proc) closedir(proc);
    return found;
}
#else
static int find_mpc(void);
#endif

static struct window window;                 /* the MPC's, as last seen, */
static struct picture window_picture;        /* and the buffer it was seen in */

static void return_buffers(void) {
    window_forget(&window);
    while (buffer_count > 0) munmap(buffers[--buffer_count].map, PICTURE_BYTES);
    if (process >= 0) close(process);
    process = -1;
}

// Whether a file is display memory. "memfd:fakedrm" is the display of the emulator this is tested in.
static int is_display(const char *path) {
    char target[200];
    ssize_t n = readlink(path, target, sizeof target - 1);
    if (n <= 0) return 0;
    target[n] = 0;
    return strstr(target, "dmabuf") || strstr(target, "memfd:fakedrm");
}

// Whether the app is running and still has every borrowed buffer. It may have replaced them.
static int still_used(void) {
    struct pollfd ended = {process, POLLIN, 0};
    if (process < 0 || poll(&ended, 1, 0) != 0) return 0;
    for (int i = 0; i < buffer_count; i++) {
        char path[100];
        struct stat st;
        snprintf(path, sizeof path, "%s/%d", fd_folder, buffers[i].file);
        if (!is_display(path) || stat(path, &st) != 0 || st.st_ino != buffers[i].id) return 0;
    }
    return 1;
}

// Map the app's display buffers that have the size of the screen.
static void borrow_buffers(void) {
    static int said;                         // one line in the log is enough
    static int last;
    int error = 0;
    return_buffers();
    int pid = find_mpc();
    if (pid != last) upright = 0;
    last = pid;
    process = pid ? (int)syscall(SYS_pidfd_open, pid, 0) : -1;
    if (process < 0) {
        if (!said++) logf_("meters: cannot reach the MPC app: %s", pid ? strerror(errno) : "not found");
        return;
    }
    fcntl(process, F_SETFD, FD_CLOEXEC);
    snprintf(fd_folder, sizeof fd_folder, "/proc/%d/fd", pid);
    DIR *files = opendir(fd_folder);
    struct dirent *e;
    while (files && buffer_count < BUFFERS_MAX && (e = readdir(files)) != NULL) {
        char path[400];
        struct stat st;
        snprintf(path, sizeof path, "%s/%s", fd_folder, e->d_name);
        if (!is_display(path)) continue;
        int fd = (int)syscall(SYS_pidfd_getfd, process, atoi(e->d_name), 0);
        if (fd < 0) {
            error = errno;
            continue;
        }
        // The app may have closed that file and opened another in between. Its position is shared with
        // the app, so nothing but display memory may be moved in.
        snprintf(path, sizeof path, "/proc/self/fd/%d", fd);
        if (!is_display(path)) {
            close(fd);
            continue;
        }
        off_t size = lseek(fd, 0, SEEK_END);
        int wanted = fstat(fd, &st) == 0 && size >= (off_t)PICTURE_BYTES && size < (off_t)PICTURE_BYTES + 65536;
        for (int i = 0; i < buffer_count; i++) wanted = wanted && buffers[i].id != st.st_ino;
        void *map = wanted ? mmap(NULL, PICTURE_BYTES, PROT_READ, MAP_SHARED, fd, 0) : MAP_FAILED;
        if (map != MAP_FAILED) {
            buffers[buffer_count].map = map;
            buffers[buffer_count].file = atoi(e->d_name);
            buffers[buffer_count++].id = st.st_ino;
        }
        close(fd);
    }
    if (files) closedir(files);
    if (!said++) logf_("meters: %d display buffers%s%s", buffer_count, error ? ", " : "", error ? strerror(error) : "");
}

enum { MIXER_PAGE, MAIN_PAGE, ARRANGE_PAGE };
static int shown_in(int buffer, int turned, int which, struct picture *p) {
    *p = (struct picture){buffers[buffer].map, turned, 0};
    return which == ARRANGE_PAGE ? meters_arrange_shown(p) : which == MAIN_PAGE ? meters_main_shown(p) : meters_mixer_shown(p);
}

// Find the picture with the meters. Where the app keeps an upright picture, the turned ones are copies
// that can be older, so they do not count.
static int find_picture(int which, struct picture *p) {
    for (int way = 0; way < (upright ? 1 : 2) * buffer_count; way++) {
        int turned = way >= buffer_count;
        if (!shown_in(way % buffer_count, turned, which, p)) continue;
        upright = !turned;
        return 1;
    }
    return 0;
}

static int same_color(unsigned a, unsigned b) {
    for (int shift = 0; shift <= 16; shift += 8)
        if (abs((int)(a >> shift & 255) - (int)(b >> shift & 255)) > 4) return 0;
    return 1;
}

static void set_level(int level[2], const struct strip *strip) {
    for (int side = 0; side < 2; side++) level[side] = (strip->level[side] * METER_H + METER_FULL / 2) / METER_FULL;
}

// The levels for the S61's eight tracks and the main output. A track gets a meter only if its place in
// the mixer and its color both fit.
static void read_levels(struct picture *p, const struct mixer_view *view, int main_page, int levels[9][2]) {
    struct strip strips[METER_STRIPS];
    if (main_page) {
        meters_read_main(p, strips);
        if (strips[1].used) set_level(levels[8], &strips[1]);
        if (view->current >= 0 && strips[0].used && same_color(strips[0].color, view->track[view->current].color)) set_level(levels[view->current], &strips[0]);
        return;
    }
    meters_read_mixer(p, strips);
    for (int i = 0; i < 8; i++)
        for (int s = 0; s < METER_STRIPS && view->track[i].used && view->track[i].place; s++)
            if (strips[s].place == view->track[i].place && same_color(strips[s].color, view->track[i].color)) set_level(levels[i], &strips[s]);
}

// One look at the picture. Returns 0 if it does not show the meters.
static int look_at_levels(const struct mixer_view *view, int main_page, int levels[9][2]) {
    struct picture p;
    for (int i = 0; i < 9; i++) levels[i][0] = levels[i][1] = -1;
    looking = 1;
    int found = find_picture(main_page, &p);
    if (found) read_levels(&p, view, main_page, levels);
    looking = 0;
    return found;
}

static void keep_highest(int levels[9][2], const int other[9][2]) {
    for (int i = 0; i < 9; i++)
        for (int side = 0; side < 2; side++)
            if (other[i][side] > levels[i][side]) levels[i][side] = other[i][side];
}

// Whether a meter is gone, or fell faster than the MPC lets them fall.
static int fell(const int levels[9][2], const int before[9][2]) {
    for (int i = 0; i < 9; i++)
        for (int side = 0; side < 2; side++)
            if (before[i][side] - levels[i][side] > (levels[i][side] < 0 ? 0 : METER_H / 8)) return 1;
    return 0;
}

// The MPC clears a meter before it draws it again. A look in between finds it empty, so a sudden fall
// calls for another look, and what the last reading found counts as well.
static int read_steady(const struct mixer_view *view, int main_page, int levels[9][2]) {
    static struct mixer_view last_view;
    static int last[9][2];
    int now[9][2], again[9][2];
    if (memcmp(&last_view, view, sizeof last_view) != 0) memset(last, -1, sizeof last);
    last_view = *view;
    int found = look_at_levels(view, main_page, now);
    for (int i = 0; i < AGAIN_MAX && fell((const int (*)[2])now, (const int (*)[2])last); i++) {
        sleep_ms(AGAIN_MS);
        found |= look_at_levels(view, main_page, again);
        keep_highest(now, (const int (*)[2])again);
    }
    memcpy(levels, now, sizeof now);
    keep_highest(levels, (const int (*)[2])last);
    memcpy(last, now, sizeof last);
    return found;
}

// What the MPC's Effects tab shows, or its page of a sample. The script may have just opened that, so look at the
// buffers of now.
static void look_for_answer(void) {
    if (buffer_count == 0 || !still_used()) borrow_buffers();
    looking = 1;
    int behind = 0;                                      // what a window or the mixer can have replaced: the last choice
    for (int way = 0; way < (upright ? 1 : 2) * buffer_count && !answer; way++) {
        struct picture p = {buffers[way % buffer_count].map, way >= buffer_count, 0};
        int seen = question == ASK_LAYER ? wave_page(&p) : question == ASK_PAD ? wave_pad_effects(&p) : meters_effects_strips(&p, strip_names);
        if (!seen) continue;
        upright = way < buffer_count;
        if (question == ASK_LAYER) switches = wave_switches(&p);
        if (question == ASK_PAD && seen & PAD_EDIT) behind = seen;
        else answer = seen;
    }
    if (!answer) answer = behind;
    looking = 0;
}

// Only one thread asks, that of effects.c.
static int ask(int what) {
    question = NO_QUESTION;
    answer = 0;
    question = what;
    for (int i = 0; i < 50 && question; i++) sleep_ms(10);
    return question ? 0 : answer;                        // a late answer waits for the next question
}
int levels_drum_layer(int *on) {
    int page = ask(ASK_LAYER);
    *on = page ? switches : 0;
    return page;
}
int levels_pad_effects(void) { return ask(ASK_PAD); }
int levels_effects_strips(char strips[METER_STRIPS][METER_STRIP_NAME]) {
    if (!ask(ASK_STRIPS)) return 0;
    memcpy(strips, strip_names, sizeof strip_names);
    return 1;
}

// ---- the MPC's window
// One look at the window, or for it.
static int look_at_window(void) {
    int seen = WINDOW_NONE;
    if (window.found) seen = window_look(&window_picture, &window);
    for (int way = 0; way < (upright ? 1 : 2) * buffer_count && seen == WINDOW_NONE; way++) {
        window_picture = (struct picture){buffers[way % buffer_count].map, way >= buffer_count, 0};
        seen = window_look(&window_picture, &window);
        if (seen != WINDOW_NONE) upright = !window_picture.turned;
    }
    return seen;
}

// Pad Perform is open: the script hears of each scale that it shows. The MPC may be drawing, so two looks have to agree.
static const char *name_before, *name_told;
static void follow_scale(void) {
    static char root_before[3], root_told[3];
    char root[3];
    const char *name = scale_read(&window, root);
    if (!name) return;
    int settled = name == name_before && strcmp(root, root_before) == 0;
    name_before = name;
    strcpy(root_before, root);
    if (!settled || (name == name_told && strcmp(root, root_told) == 0)) return;
    name_told = name;
    strcpy(root_told, root);
    effects_scale_seen(root, name);
}

// Send what has changed to the S61. Returns 0 if there is no window.
static int copy_window(unsigned number, double *wait) {
    static unsigned last;
    static int tabs;                         // the ones the script knows
    static double last_seen, last_new;
    int plugin = display_plugin(window.pointer), page = plugin < 0 && plugin >= -MPC_LOOPER ? -plugin : 0;
    if (number != last || page != window.page) {
        window_forget(&window);
        last_seen = last_new = now_ms();
        last = number;
        name_before = name_told = NULL;
        tabs = -1;
    }
    window.page = page;
    window.plugin = plugin > 0;
    window.turning = plugin == 2;
    looking = 1;
    int seen = look_at_window();
    // The MPC may be drawing just now: wait for the rest rather than show half of it.
    for (int i = 0; i < SETTLE_MAX && (seen == WINDOW_CHANGED || seen == WINDOW_TORN); i++) {
        sleep_ms(SETTLE_MS);
        seen = look_at_window();
    }
    looking = 0;
    if (!window.found) {
        if (now_ms() - last_seen > MISSING_MS) display_copy(number, 0, 0, NULL);
        return 0;
    }
    last_seen = now_ms();
    if (window_draw(&window)) {
        display_copy(number, window.new_from, window.new_to, window.picture);
        last_new = last_seen;
    }
    window_taken(&window);
    if (!window.page && !window.plugin && display_window_is("Pad Perform")) follow_scale();
    int now = window.page ? window_over(&window) : window.plugin ? window_tabs(&window) : tabs;
    if (now != tabs) {
        tabs = now;
        effects_say(PLUGIN_TABS + tabs);
    }
    if ((window.plugin || window.page) && !window_picture.turned) *wait = window.pointer[0] >= 0 ? POINTER_MS : last_seen - last_new > COPY_IDLE_AFTER_MS ? COPY_IDLE_MS : COPY_MS;
    return 1;
}

// The waveform for the page sound, page being what wave_page has to say and kind one of wave.h's. Each number is a change on the MPC: read until
// it has drawn that, and then leave its screen alone. Returns 0 if its page is not on the screen.
static int read_waveform(unsigned number, int page, int kind) {
    static uint32_t rows[WAVE_MPC_H * WAVE_MPC_W];
    static struct wave last, now;
    static unsigned reading;
    static int done, shown;
    static double since, looked;
    double start = now_ms();
    if (number != reading) {
        reading = number;
        since = start;
        done = shown = 0;
    }
    if (done && (shown || start - looked < WAVE_AGAIN_MS)) {
        sleep_ms(WAVE_IDLE_MS);
        return shown;
    }
    looked = start;
    int seen = 0;
    looking = 1;
    for (int way = 0; way < (upright ? 1 : 2) * buffer_count && seen != page; way++) {
        struct picture p = {buffers[way % buffer_count].map, way >= buffer_count, 0};
        if ((seen = wave_page(&p)) != page) continue;
        upright = !p.turned;
        wave_copy(&p, rows);
    }
    looking = 0;
    if (seen == page) {
        wave_read(rows, kind, &now);
        now.head = -1;                       // showing where it plays would take reading all the time
        int same = shown && memcmp(&now, &last, sizeof now) == 0;
        last = now;
        if (!same) display_wave(number, &now);
        done = start - since >= (same ? WAVE_SETTLE_MS : WAVE_END_MS);
        shown = 1;
    } else if (!done && start - since > MISSING_MS) {
        display_wave(number, NULL);
        done = 1;
        shown = 0;
    }
    sleep_ms(WAVE_MS - (now_ms() - start) > REST_MS ? WAVE_MS - (now_ms() - start) : REST_MS);
    return seen == page;
}

// What the next of the S61's tracks has on the MPC's timeline. Returns 0 if the picture does not show it.
static int read_parts(const struct mixer_view *view) {
    static struct mixer_view last_view;
    static unsigned char last[8][LANE_CELLS];
    static int turn, odd;
    struct lane lanes[LANES_MAX];
    struct picture p;
    unsigned char cells[LANE_CELLS];
    char digits[LANE_CELLS / 4 + 1] = "";
    if (memcmp(&last_view, view, sizeof last_view) != 0) memset(last, 0, sizeof last), turn = 0;
    last_view = *view;
    for (int i = 0; i < 8 && !view->track[turn].used; i++) turn = (turn + 1) % 8;
    int track = turn, found = 0, shown = 0;
    looking = 1;
    shown = find_picture(ARRANGE_PAGE, &p);
    if (shown && view->first > 0) {
        // The MPC's first lane is track 1. Only if every color fits are they the tracks we think.
        int count = meters_find_lanes(&p, lanes), at = view->first - 1 + track;
        found = at < count;
        for (int i = 0; i < 8 && view->first - 1 + i < count; i++)
            found = found && (!view->track[i].used || same_color(lanes[view->first - 1 + i].color, view->track[i].color));
        if (found) meters_read_lane(&p, &lanes[at], odd, cells);
    }
    looking = 0;
    if (++turn == 8) turn = 0, odd ^= 1;
    if (!found) return shown;
    // The MPC clears what it draws again. So a part is gone only if two readings do not have it.
    for (int k = 0; k < LANE_CELLS / 4; k++) {
        int digit = 0;
        for (int bit = 0; bit < 4; bit++) digit = digit << 1 | (cells[4 * k + bit] || last[track][4 * k + bit]);
        digits[k] = "0123456789abcdef"[digit];
    }
    digits[LANE_CELLS / 4] = 0;
    memcpy(last[track], cells, sizeof cells);
    display_parts(view, track, digits);
    return 1;
}

#ifndef EFFECTS_FOLDER
#define EFFECTS_FOLDER "/tmp/s61fx"          /* as in effects.c, which makes it */
#endif

// One look at the sequences or the song. Returns 0 if the MPC shows neither, and how long the next look can wait.
static int read_sequences(int number, int first, double *wait) {
    static struct sequence_view view;
    static int last_number;
    struct picture p = {NULL, 0, 0};
    int shown = 0;
    if (first) view.screen = -1;             // the script knows nothing yet
    if (number != last_number) {
        sequences_forget();
        display_forget_names();
    }
    last_number = number;
    looking = 1;
    for (int way = 0; way < (upright ? 1 : 2) * buffer_count && !shown; way++) {
        p = (struct picture){buffers[way % buffer_count].map, way >= buffer_count, 0};
        shown = sequences_shown(&p);
        if (shown) upright = !p.turned;
    }
    int result = buffer_count > 0 ? sequences_look(&p, &view) : 0;
    looking = 0;
    struct name_picture name;
    for (int which; display_names_free() > 0 && (which = sequences_name(&name)) >= 0; ) display_name(which, &name);
    if (result & SEQ_CHANGED) {
        if (sequences_write(EFFECTS_FOLDER "/sequences.lua", &view)) effects_say(EFFECTS_SEQUENCES);
        else view.screen = -1;               // try again
    }
    *wait = result & (SEQ_CHANGED | SEQ_AGAIN) ? SEQUENCES_AGAIN_MS : SEQUENCES_MS;
    return shown;
}

static void *run_levels(void *unused) {
    (void)unused;
    // Stay out of the way of the audio: low priority, and off the cores the MPC keeps for it.
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
    cpu_set_t cores;
    CPU_ZERO(&cores);
    CPU_SET(0, &cores);
    CPU_SET(1, &cores);
    sched_setaffinity(0, sizeof cores, &cores);
    static double borrowed = -BORROW_MS, checked;
    static int found;                        // at the last reading
    if (sigsetjmp(give_up, 1)) {
        static const int none[9][2] = {{-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}};
        struct mixer_view view;
        looking = 0;
        return_buffers();
        display_copies(0);
        if (display_mixer(&view)) display_levels(&view, none);
        logf_("meters: the MPC's picture went away; no more meters and windows");
        return NULL;
    }
    display_copies(1);
    for (;;) {
        struct mixer_view view;
        double start = now_ms();
        if (question) {
            look_for_answer();
            question = NO_QUESTION;
        }
        unsigned number = display_window();
        static int read_before;
        int sequences = number ? -1 : display_sequences();
        if (sequences < 0) read_before = 0;
        if (!number && sequences < 0 && !display_mixer(&view)) {
            return_buffers();
            found = 0;
            borrowed = -BORROW_MS;
            sleep_ms(IDLE_MS);
            continue;
        }
        if (buffer_count > 0 && start - checked >= CHECK_MS) {
            checked = start;
            if (!still_used()) {
                return_buffers();
                upright = 0;
                found = 0;
                borrowed = -BORROW_MS;
            }
        }
        // Not found: none borrowed yet, or the app has made more of them since.
        if (!found && start - borrowed >= BORROW_MS) {
            borrow_buffers();
            borrowed = checked = start;
        }
        if (number) {
            int layer, kind = display_wave_wanted(&layer);
            if (kind) {
                found = read_waveform(number, kind == WAVE_OSCILLATOR ? layer + 8 : layer, kind);
                continue;
            }
            double wait = window_picture.turned ? COPY_TURNED_MS : COPY_MS;
            found = copy_window(number, &wait);
            double left = wait - (now_ms() - start);
            sleep_ms(left > REST_MS ? left : REST_MS);
            continue;
        }
        if (sequences >= 0) {
            double wait;
            found = read_sequences(sequences, !read_before, &wait);
            read_before = 1;
            sleep_ms(wait - (now_ms() - start));
            continue;
        }
        if (strcmp(view.source, "arrange") == 0) {
            found = read_parts(&view);
            sleep_ms(LANE_MS - (now_ms() - start));
            continue;
        }
        int levels[9][2], main_page = strcmp(view.source, "main") == 0;
        found = read_steady(&view, main_page, levels);
        display_levels(&view, (const int (*)[2])levels);
        sleep_ms(READ_MS - (now_ms() - start));
    }
    return NULL;
}

int levels_start(void) {
    pthread_t thread;
    return pthread_create(&thread, NULL, run_levels, NULL) == 0;
}
