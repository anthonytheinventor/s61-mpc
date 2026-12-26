// Tests levels.c on a PC: which of the MPC's meters goes to which of the S61's tracks, and how the
// thread borrows the display buffers of an app. It draws the MPC's pages itself, and a process of its
// own stands for the app. Run helper/test.sh.
#define LEVELS_TEST
#include "levels.c"
#include "meters.c"

#include <signal.h>
#include <stdarg.h>
#include <sys/prctl.h>
#include <sys/wait.h>

static uint32_t page[800][1280];
static struct mixer_view view;
static int failures;

void logf_(const char *fmt, ...) { (void)fmt; }

// What the thread sees of the display, and what it sent last.
static volatile int wanted, sent[9], lowest;
static int app;
static int find_mpc(void) { return app; }
int display_mixer(struct mixer_view *v) { *v = view; return wanted; }
void display_levels(const struct mixer_view *v, const int levels[9][2]) {
    (void)v;
    for (int i = 0; i < 9; i++) sent[i] = levels[i][0];
    if (sent[0] < lowest) lowest = sent[0];
}

static void expect(const char *name, int ok) {
    printf("%s  %s\n", ok ? "ok  " : "FAIL", name);
    failures += !ok;
}

static void fill(int x, int y, int w, int h, uint32_t color) {
    for (int row = y; row < y + h; row++)
        for (int i = x; i < x + w; i++) page[row][i] = color;
}

static uint32_t color_of(int track) { return 0x900000u + (uint32_t)(track * 37 % 200) * 256 + (uint32_t)(track * 91 % 256); }

static void draw_number(int x, int y, int number, uint32_t ink, uint32_t behind) {
    char text[8];
    snprintf(text, sizeof text, "%d", number);
    for (int i = 0; text[i]; i++)
        for (int row = 0; row < DIGIT_H; row++)
            for (int k = 0; k < 10 + (text[i] == '4'); k++) {
                uint32_t c = 0;
                int part = digits[text[i] - '0'][row][k] - '0';
                for (int shift = 0; shift < 24; shift += 8)
                    c |= ((ink >> shift & 255) * (uint32_t)part + (behind >> shift & 255) * (uint32_t)(9 - part)) / 9 << shift;
                page[y + row][x + i * 11 + k] = c;
            }
}

// The Track Mixer from track `first` on, `count` tracks. A track's level is 100 + 3 * its number.
static void draw_mixer(int first, int count, int current) {
    fill(0, 0, 1280, 736, 0x171717);
    fill(0, 736, 1280, 64, 0);
    fill(16, 739, 181, 6, 0xD31145);
    for (int t = 1; t < 5; t++) fill(16 + 213 * t, 739, 181, 6, 0x242428);
    for (int s = 0; s < 8 && s < count; s++) {
        int x = 3 + 159 * s, track = first + s;
        uint32_t color = color_of(track), face = track == current ? color : 0x1E1D1E;
        fill(x, 0, 157, 736, 0x1E1D1E);
        fill(x, 0, 157, 5, color);
        fill(x, 7, 157, 95, face);
        fill(x + 157, 0, 2, 736, 0);
        draw_number(x + 32, NUMBER_Y, track, track == current ? 0xFFFFFF : color, face);
        fill(x + 45, BOTTOM_ROW - 100 - 3 * track, 33, 100 + 3 * track, color);
        fill(x + 80, BOTTOM_ROW - 3, 33, 3, color);
    }
}

static void draw_main(uint32_t color, int left, int right) {
    fill(0, 0, 1280, 800, 0x171717);
    fill(120, 118, 64, 612, 0x242428);
    fill(188, 118, 64, 612, 0x242428);
    fill(120, 118, 64, 5, color);
    fill(188, 118, 64, 5, 0xA2A9AD);
    fill(134, 730 - left, 34, left, color);
    fill(202, 730 - right, 34, right, 0xA2A9AD);
}

static void show(int first, int count) {
    memset(&view, 0, sizeof view);
    view.first = first;
    view.current = -1;
    for (int i = 0; i < 8 && i < count; i++) {
        view.track[i].used = 1;
        view.track[i].color = color_of(first + i);
    }
}

static int levels[9][2];
static int read_page(int main_page) {
    struct picture p;
    for (int i = 0; i < 9; i++) levels[i][0] = levels[i][1] = -1;
    if (!find_picture(main_page, &p)) return 0;
    read_levels(&p, &view, main_page, levels);
    return 1;
}

// ---- the app: buffer 0 is upright and 1 is turned, as on Gen 1
static struct { volatile int busy, fresh, quiet, wiping; uint32_t page[800][1280]; volatile uint32_t *map[2]; } *shared;
static void run_app(void) {
    prctl(PR_SET_PDEATHSIG, SIGKILL);
    int file[2] = {-1, -1};
    int small = memfd_create("fakedrm", 0);          // a cursor, say
    if (ftruncate(small, 4096) != 0) _exit(1);
    for (;;) {
        while (!shared->busy) {
            usleep(200);
            // Clear the first bar (1) or the line that tells the page (2) and draw it again, a hundred times a second.
            int from = shared->wiping == 1 ? 100 : 739, to = shared->wiping == 1 ? BOTTOM_ROW : 745;
            for (int part = 0; part < 2 && shared->wiping; part++) {
                for (int y = from; y < to; y++)
                    for (int x = 48; x < 160; x++) shared->map[0][y * 1280 + x] = part ? shared->page[y][x] : 0x171717;
                usleep(part ? 7000 : 2500);
            }
        }
        for (int i = 0; i < 2 && (shared->fresh == 1 || shared->fresh == 3); i++) {
            static int again[2];                     // the app has each open twice
            if (file[i] >= 0) {
                munmap((void *)shared->map[i], PICTURE_BYTES);
                close(file[i]);
                close(again[i]);
            }
            file[i] = memfd_create("fakedrm", 0);
            if (ftruncate(file[i], (off_t)PICTURE_BYTES) != 0) _exit(1);
            again[i] = dup(file[i]);
            shared->map[i] = mmap(NULL, PICTURE_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, file[i], 0);
        }
        if (shared->fresh == 2 && ftruncate(file[0], 0) != 0) _exit(1);    // memory that goes away
        if (shared->fresh == 4) {            // one more buffer, a turned one that has the page
            int more = memfd_create("fakedrm", 0);
            if (ftruncate(more, (off_t)PICTURE_BYTES) != 0) _exit(1);
            shared->map[1] = mmap(NULL, PICTURE_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, more, 0);
        }
        for (int y = 0; y < 800 && shared->fresh != 2 && shared->fresh != 3; y++)
            for (int x = 0; x < 1280; x++) {
                if (shared->quiet != 2) shared->map[0][y * 1280 + x] = shared->page[y][x];
                if (shared->quiet != 1) shared->map[1][(1279 - x) * 800 + y] = shared->page[y][x];
            }
        shared->busy = 0;
    }
}

static void start_app(void) {
    app = fork();
    if (app == 0) run_app();
}

// Show the page that was drawn. fresh: 1 = in new buffers, 2 = not at all, the memory goes away.
// 3 = as 1, but the app keeps showing nothing in them. quiet: 1 = the turned buffer stays as it was, 2 = the upright one does.
static void show_page(int fresh, int quiet) {
    memcpy(shared->page, page, sizeof page);
    shared->fresh = fresh;
    shared->quiet = quiet;
    shared->busy = 1;
    while (shared->busy) usleep(200);
}

static int borrowed_maps(int *writable) {
    FILE *f = fopen("/proc/self/maps", "r");
    char line[400];
    int n = 0;
    *writable = 0;
    while (f && fgets(line, sizeof line, f))
        if (strstr(line, "fakedrm")) {
            n++;
            *writable += strstr(line, "rw") != NULL;
        }
    if (f) fclose(f);
    return n;
}

static void on_fault(int s) {
    levels_fault();
    _exit(100 + s);
}

static int open_files(void) {
    DIR *d = opendir("/proc/self/fd");
    int n = 0;
    while (d && readdir(d)) n++;
    if (d) closedir(d);
    return n;
}

static int level_of(int track) { return ((100 + 3 * track) * METER_H + METER_FULL / 2) / METER_FULL; }

// All tracks in one color, so that only the numbers tell them apart.
static void draw_plain_mixer(int first) {
    draw_mixer(first, 8, 0);
    for (int s = 0; s < 8; s++) {
        int x = 3 + 159 * s;
        fill(x, 0, 157, 5, 0x00AAFF);
        fill(x + 45, BOTTOM_ROW - 100 - 3 * (first + s), 33, 100 + 3 * (first + s), 0x00AAFF);
    }
}

static void test_thread(void) {
    int writable;
    shared = mmap(NULL, sizeof *shared, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    start_app();
    show(1, 8);
    strcpy(view.source, "mixer");
    for (int i = 0; i < 8; i++) view.track[i].color = 0x00AAFF;
    draw_plain_mixer(1);
    show_page(1, 0);
    levels_start();
    usleep(300000);
    expect("nothing is borrowed until meters are wanted", borrowed_maps(&writable) == 0);
    wanted = 1;
    usleep(400000);
    expect("the thread finds the app's meters", sent[0] == level_of(1) && sent[7] == level_of(8) && sent[8] == -1);
    expect("each buffer is borrowed once, read-only", borrowed_maps(&writable) == 2 && writable == 0);

    int stale = 0;
    for (int round = 0; round < 6; round++) {
        draw_plain_mixer(1);
        show_page(0, 0);
        usleep(150000 + 7000 * (unsigned)round);
        draw_plain_mixer(9);
        show_page(0, 0);
        usleep(170000);
        for (int i = 0; i < 8; i++) stale += sent[i] != -1;
    }
    expect("tracks 9-16 never pass for 1-8, even in the same color", stale == 0);

    draw_plain_mixer(1);
    show_page(0, 0);
    usleep(170000);
    int before = sent[0];
    for (int wiping = 1; wiping <= 2; wiping++) {
        shared->wiping = wiping;
        usleep(150000);
        lowest = before;
        usleep(2500000);
        expect(wiping == 1 ? "a bar that is being drawn does not drop out" : "nor do all while the page is being drawn", lowest == level_of(1));
        shared->wiping = 0;
        usleep(20000);
    }
    // A louder and a softer first track.
    fill(48, BOTTOM_ROW - 400, 33, 400, 0x00AAFF);
    show_page(0, 0);
    usleep(75000);
    int loud = sent[0];
    fill(48, BOTTOM_ROW - 400, 33, 390, 0x1E1D1E);
    show_page(0, 0);
    usleep(150000);
    expect("a rise shows at once and a fall soon after", loud > 3 * before && sent[0] == (10 * METER_H + METER_FULL / 2) / METER_FULL);
    draw_plain_mixer(1);
    show_page(0, 0);
    usleep(150000);
    draw_main(0x00AAFF, METER_FULL, METER_FULL / 2);
    show_page(0, 1);
    usleep(150000);
    expect("an older turned picture does not count", before == level_of(1) && sent[0] == -1);
    strcpy(view.source, "main");
    view.current = 2;
    usleep(150000);
    expect("the Main page is read too", sent[2] == METER_H && sent[8] == METER_H / 2);
    strcpy(view.source, "mixer");

    // The upright picture shows something else, a turned one still has the mixer. That holds after
    // the S61 has left its Mixer page and come back, too.
    draw_plain_mixer(1);
    show_page(0, 0);
    usleep(150000);
    draw_main(0x00AAFF, METER_FULL, METER_FULL / 2);
    show_page(0, 1);
    wanted = 0;
    usleep(300000);
    wanted = 1;
    usleep(300000);
    expect("nor does it after the page was left", sent[0] == -1);

    draw_plain_mixer(1);
    show_page(1, 0);
    usleep(1300000);
    expect("new buffers of the app are found", sent[7] == level_of(8) && borrowed_maps(&writable) == 2);
    wanted = 0;
    usleep(300000);
    expect("the buffers go back when no meters are wanted", borrowed_maps(&writable) == 0);

    int files = open_files();
    for (int i = 0; i < 6; i++) {
        wanted = 1;
        usleep(260000);
        wanted = 0;
        usleep(260000);
    }
    expect("no descriptor stays open", open_files() == files);
    wanted = 1;
    usleep(400000);
    for (int i = 0; i < 3000; i++) {
        levels_fault();                      // a crash of another thread is none of the meters' business
        usleep(20);
    }
    expect("only a fault of the meters themselves ends them", sent[7] == level_of(8));
    kill(app, SIGKILL);
    waitpid(app, NULL, 0);
    usleep(1300000);
    expect("no meters once the app has ended", sent[0] == -1 && borrowed_maps(&writable) == 0);

    // The app starts again and shows the mixer only in a buffer that it makes later.
    start_app();
    draw_plain_mixer(1);
    show_page(3, 0);
    usleep(3300000);
    before = borrowed_maps(&writable);
    show_page(4, 2);
    usleep(3300000);
    expect("buffers that come later are found", before == 2 && sent[7] == level_of(8));
    kill(app, SIGKILL);
    waitpid(app, NULL, 0);

    wanted = 0;
    start_app();
    show_page(1, 2);
    usleep(300000);
    wanted = 1;
    usleep(400000);
    expect("a turned picture will do where there is no other", sent[0] == level_of(1));
    show_page(0, 0);
    usleep(150000);
    before = sent[0];
    signal(SIGBUS, on_fault);
    show_page(2, 0);
    usleep(300000);
    expect("memory that goes away ends the meters and nothing else", before == level_of(1) && sent[0] == -1 && borrowed_maps(&writable) == 0);
    kill(app, SIGKILL);
    waitpid(app, NULL, 0);
}

int main(void) {
    static uint32_t empty[800][1280];
    buffers[0].map = &empty[0][0];
    buffers[1].map = &page[0][0];
    buffer_count = 2;

    // Every place the MPC can scroll to, against every group of eight on the S61.
    int numbers = 1, right = 1, alone = 1;
    for (int first = 1; first <= 121; first++) {
        draw_mixer(first, 8, first + first % 9);
        struct picture p = {&page[0][0], 0, 0};
        numbers = numbers && meters_first_track(&p) == first;
        for (int group = 1; group <= 121; group += 8) {
            show(group, 8);
            if (!read_page(0)) { right = 0; continue; }
            for (int i = 0; i < 8; i++) {
                int track = group + i, on = track >= first && track < first + 8;
                int want = ((100 + 3 * track) * METER_H + METER_FULL / 2) / METER_FULL;
                if (on ? abs(levels[i][0] - want) > 1 || levels[i][1] != 0 : levels[i][0] != -1) right = 0;
            }
            alone = alone && levels[8][0] == -1;
        }
    }
    expect("the first track's number is read, 1 to 121", numbers);
    expect("each meter goes to its own track, and only if the MPC shows it", right);
    expect("the Track Mixer gives no level for the main output", alone);

    draw_mixer(6, 3, 0);
    show(1, 8);
    expect("three tracks are three meters", read_page(0) && levels[4][0] == -1 && levels[5][0] > 0 && levels[7][0] > 0);
    view.track[6].color ^= 0x404040;
    expect("a track whose color does not fit gets no meter", read_page(0) && levels[5][0] > 0 && levels[6][0] == -1);

    // Submix 4 after three tracks, with the number and the color that track 4 has.
    draw_mixer(1, 8, 0);
    show(1, 8);
    for (int s = 3; s < 8; s++) {
        int x = 3 + 159 * s, returns = s == 5, output = s > 5;
        if (output) {
            fill(x + 11, 24, 12, 3, color_of(1 + s));
            fill(x + 11, 29, 12, 3, color_of(1 + s));
        } else {
            fill(x + 9, 18, 14, 2, color_of(1 + s));
            fill(x + (returns ? 21 : 9), 20, 2, 10, color_of(1 + s));
        }
    }
    expect("submixes, returns and outputs are not tracks", read_page(0) && levels[2][0] > 0 && levels[3][0] == -1 && levels[5][0] == -1 && levels[7][0] == -1);
    draw_mixer(1, 8, 0);
    for (int s = 0; s < 8; s++) fill(3 + 159 * s + 9, 18, 14, 14, color_of(1 + s));
    expect("a track with a square icon is one", read_page(0) && levels[0][0] > 0 && levels[7][0] > 0);

    draw_mixer(9, 8, 0);
    show(9, 8);
    read_page(0);
    for (int i = 0; i < 8; i++) view.track[i].color = 0x00AAFF;
    for (int s = 0; s < 8; s++) fill(3 + 159 * s, 0, 157, 5, 0x00AAFF);
    draw_number(35, NUMBER_Y, 88, color_of(9), 0x1E1D1E);
    expect("no meters if the numbers make no sense", read_page(0) && levels[0][0] == -1 && levels[7][0] == -1);

    draw_main(0x00AAFF, METER_FULL, METER_FULL / 2);
    show(9, 8);
    view.current = 3;
    view.track[3].color = 0x00ABFE;
    expect("the Main page fills the current track and the output", read_page(1) && levels[3][0] == METER_H && levels[3][1] == METER_H &&
           levels[2][0] == -1 && levels[8][0] == METER_H / 2);
    view.track[3].color = 0xFFAA00;
    expect("the Main page's meter needs the right color too", read_page(1) && levels[3][0] == -1 && levels[8][0] == METER_H / 2);
    view.current = -1;
    expect("only the output if the S61 does not show the current track", read_page(1) && levels[3][0] == -1 && levels[8][0] == METER_H / 2);
    expect("the Main page is not taken for the Track Mixer", !read_page(0));
    fill(100, 300, 600, 300, 0x2F2F34);
    expect("no meters with a window over them", !read_page(1));
    buffer_count = 0;
    upright = 0;
    test_thread();
    printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
