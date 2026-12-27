// Reads the MPC's level meters off its screen and gives them to the S61's Mixer and Track pages.
//
// A script cannot read levels. While the S61 shows one of those and the MPC its Track Mixer or
// Main page, this borrows the MPC app's display buffers, maps them read-only and looks at the bars
// 20 times a second (see meters.c). It changes nothing in the app. Where the buffers cannot be had,
// or the picture is not one it knows, the S61 shows no meters.

#define _GNU_SOURCE
#include "levels.h"
#include "display.h"
#include "meters.h"
#include "screens.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <setjmp.h>
#include <signal.h>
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

static double now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}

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

static void return_buffers(void) {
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

static int shown_in(int buffer, int turned, int main_page, struct picture *p) {
    *p = (struct picture){buffers[buffer].map, turned, 0};
    return main_page ? meters_main_shown(p) : meters_mixer_shown(p);
}

// Find the picture with the meters. Where the app keeps an upright picture, the turned ones are copies
// that can be older, so they do not count.
static int find_picture(int main_page, struct picture *p) {
    for (int way = 0; way < (upright ? 1 : 2) * buffer_count; way++) {
        int turned = way >= buffer_count;
        if (!shown_in(way % buffer_count, turned, main_page, p)) continue;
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

// The levels for the S61's eight tracks and the main output. A track gets a meter only if both its
// number and its color fit.
static void read_levels(struct picture *p, const struct mixer_view *view, int main_page, int levels[9][2]) {
    struct strip strips[METER_STRIPS];
    if (main_page) {
        meters_read_main(p, strips);
        set_level(levels[8], &strips[1]);
        if (view->current >= 0 && same_color(strips[0].color, view->track[view->current].color)) set_level(levels[view->current], &strips[0]);
        return;
    }
    int first = meters_first_track(p);
    if (first == 0 || view->first <= 0) return;
    meters_read_mixer(p, strips);
    for (int i = 0; i < 8; i++) {
        int s = view->first + i - first;
        if (s < 0 || s >= METER_STRIPS || !strips[s].used || !view->track[i].used) continue;
        if (same_color(strips[s].color, view->track[i].color)) set_level(levels[i], &strips[s]);
    }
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
        if (display_mixer(&view)) display_levels(&view, none);
        logf_("meters: the MPC's picture went away; no more meters");
        return NULL;
    }
    for (;;) {
        struct mixer_view view;
        double start = now_ms();
        if (!display_mixer(&view)) {
            return_buffers();
            found = 0;
            borrowed = -BORROW_MS;
            sleep_ms(IDLE_MS);
            continue;
        }
        int levels[9][2], main_page = strcmp(view.source, "main") == 0;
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
