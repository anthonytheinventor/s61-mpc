// Sends the pages of screens.c to the S61's two screens: USB interface 3, bulk endpoint 3.
//
// A picture takes up to about 35 ms to send, so this runs on a thread of its own and the knobs and
// buttons never wait for it. Changes that arrive meanwhile are drawn together the next time. Only
// that thread uses screens.c.

#define _GNU_SOURCE
#include "display.h"
#include "meters.h"
#include "screens.h"
#include "wave.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include <linux/usbdevice_fs.h>

#define USB_VENDOR 0x17CC
#define USB_PRODUCT 0x1620
#define INTERFACE 3
#define ENDPOINT 0x03
#define PIECE 16384                  /* bytes per transfer, a whole number of USB packets */
#define TIMEOUT_MS 500               /* for one piece */
#define FRAME_MS 40                  /* at most 25 pictures a second */
#define RETRY_MS 1000
#define MAX_ERRORS 5                 /* in a row, then the screens rest until the next connection */

void logf_(const char *fmt, ...);

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static int connected, waiting, busy;         /* waiting: there is something new to draw */
static int claimed;                          /* this program has the screens */
static int gave_up;                          /* the screens rest until the next connection */
static unsigned connection;                  /* counts connections */

static char texts[SLOT_COUNT][SLOT_SIZE];    /* the newest texts, and which are not drawn yet */
static unsigned char fresh[SLOT_COUNT];

static uint32_t copy[SCREEN_H][CANVAS_W]; /* of the MPC's window, and its rows that are not drawn yet */
static int copy_from = SCREEN_H, copy_to;
static pthread_mutex_t copy_lock = PTHREAD_MUTEX_INITIALIZER;     /* for these three. Never wait for `lock` with it */
static unsigned copy_number = 1;             /* counts the windows, or the times one was asked for */
static int copies;                           /* there is somebody who makes them */
static struct wave wave;                     /* the waveform of the page sound */
static int wave_new;                         /* 1 = it is not drawn yet, -1 = there is none any more */

#define NAMES_MAX 20                         /* names of sequences on their way to the thread that draws, under copy_lock */
static struct { int which; struct name_picture picture; } new_names[NAMES_MAX];
static int new_name_count, names_forgotten;

static uint16_t picture[SCREEN_H][CANVAS_W], shown[SCREEN_H][CANVAS_W];
static int have_shown[2];                    /* shown holds what this screen displays */
static unsigned char message[DISPLAY_MESSAGE_MAX];

#ifndef DISPLAY_TEST
static int read_number(const char *folder, const char *name, int base) {
    char path[400], text[32] = "";
    snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/%s", folder, name);
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char *ok = fgets(text, sizeof text, f);
    fclose(f);
    return ok ? (int)strtol(text, NULL, base) : -1;
}

// Open the keyboard's USB device and claim the screens. Returns -1 if that is not possible.
static int open_screens(void) {
    DIR *d = opendir("/sys/bus/usb/devices");
    if (!d) return -1;
    struct dirent *e;
    int fd = -1;
    while (fd < 0 && (e = readdir(d)) != NULL) {
        if (read_number(e->d_name, "idVendor", 16) != USB_VENDOR || read_number(e->d_name, "idProduct", 16) != USB_PRODUCT) continue;
        char path[64];
        snprintf(path, sizeof path, "/dev/bus/usb/%03d/%03d", read_number(e->d_name, "busnum", 10), read_number(e->d_name, "devnum", 10));
        fd = open(path, O_RDWR | O_CLOEXEC);
        if (fd < 0) {
            logf_("screens: %s: %s", path, strerror(errno));
            break;
        }
        unsigned interface = INTERFACE;
        if (ioctl(fd, USBDEVFS_CLAIMINTERFACE, &interface) != 0) {
            logf_("screens: claim failed: %s", strerror(errno));
            close(fd);
            fd = -1;
            break;
        }
    }
    closedir(d);
    return fd;
}

static void close_screens(int fd) {
    unsigned interface = INTERFACE;
    ioctl(fd, USBDEVFS_RELEASEINTERFACE, &interface);
    close(fd);
}

// Returns 0 when the whole message has gone out.
static int transfer(int fd, unsigned char *data, int length) {
    while (length > 0) {
        struct usbdevfs_bulktransfer piece = {
            .ep = ENDPOINT, .len = length < PIECE ? (unsigned)length : PIECE, .timeout = TIMEOUT_MS, .data = data};
        int sent = ioctl(fd, USBDEVFS_BULK, &piece);
        if (sent <= 0) {
            int error = sent < 0 ? errno : EIO;
            unsigned endpoint = ENDPOINT;
            if (error == EPIPE) ioctl(fd, USBDEVFS_CLEAR_HALT, &endpoint);
            return error;
        }
        data += sent;
        length -= sent;
    }
    return 0;
}
#else
static int open_screens(void);
static void close_screens(int fd);
static int transfer(int fd, unsigned char *data, int length);
#endif

static double now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}
static void sleep_ms(double ms) {
    if (ms <= 0) return;
    struct timespec t = {(time_t)(ms / 1e3), (long)((ms - 1e3 * (int)(ms / 1e3)) * 1e6)};
    nanosleep(&t, NULL);
}

// Send both screens. Returns 0, or the error.
static int send_picture(int fd) {
    for (int screen = 0; screen < 2; screen++) {
        int n = screens_encode(message, screen, picture, have_shown[screen] ? shown : NULL);
        if (n == 0) continue;
        have_shown[screen] = 0;              // unknown until all of it has arrived
        int error = transfer(fd, message, n);
        if (error) return error;
        for (int y = 0; y < SCREEN_H; y++)
            memcpy(shown[y] + screen * SCREEN_W, picture[y] + screen * SCREEN_W, SCREEN_W * sizeof(uint16_t));
        have_shown[screen] = 1;
    }
    return 0;
}

static void *run_screens(void *unused) {
    (void)unused;
    static char new_texts[SLOT_COUNT][SLOT_SIZE];
    static unsigned char is_new[SLOT_COUNT];
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 5);     // the MPC's own work goes first
    int fd = -1, errors = 0;
    unsigned mine = 0;
    double last = 0;
    for (;;) {
        pthread_mutex_lock(&lock);
        busy = 0;
        pthread_cond_broadcast(&changed);
        while (connected ? !waiting || (errors >= MAX_ERRORS && mine == connection) : fd < 0) pthread_cond_wait(&changed, &lock);
        if (!connected || mine != connection) {
            if (fd >= 0) close_screens(fd);
            fd = -1;
            claimed = 0;
            errors = 0;
            mine = connection;
            have_shown[0] = have_shown[1] = 0;
            screens_redraw_all();
            if (!connected) {
                pthread_cond_broadcast(&changed);
                pthread_mutex_unlock(&lock);
                continue;
            }
        }
        busy = 1;
        waiting = 0;
        memcpy(new_texts, texts, sizeof texts);
        memcpy(is_new, fresh, sizeof fresh);
        memset(fresh, 0, sizeof fresh);
        if (wave_new) screens_wave(wave_new > 0 ? &wave : NULL);
        wave_new = 0;
        pthread_mutex_unlock(&lock);
        pthread_mutex_lock(&copy_lock);
        screens_window(copy_from, copy_to, copy);
        copy_from = SCREEN_H;
        copy_to = 0;
        if (names_forgotten) screens_forget_names();
        names_forgotten = 0;
        for (int i = 0; i < new_name_count; i++) screens_name(new_names[i].which, &new_names[i].picture);
        new_name_count = 0;
        pthread_mutex_unlock(&copy_lock);

        double start = now_ms();
        for (unsigned slot = 0; slot < SLOT_COUNT; slot++)
            if (is_new[slot]) screens_set(slot, new_texts[slot], (unsigned)strlen(new_texts[slot]));
        screens_draw(picture);
        if (fd < 0) fd = open_screens();
        int error = fd < 0 ? ENODEV : send_picture(fd);
        if (error) {
            if (fd >= 0) {
                logf_("screens: %s", strerror(error));
                close_screens(fd);
            }
            fd = -1;
            have_shown[0] = have_shown[1] = 0;
            if (++errors == MAX_ERRORS) logf_("screens: giving up until the keyboard is plugged in again");
        } else if (last == 0 || errors) {
            logf_("screens: first picture took %.0f ms", now_ms() - start);
            errors = 0;
        }
        last = now_ms();

        pthread_mutex_lock(&lock);
        claimed = fd >= 0;
        busy = 0;                            // sleeping holds up nobody
        if (error) waiting = 1;
        if (errors >= MAX_ERRORS && mine == connection) gave_up = 1;
        pthread_cond_broadcast(&changed);
        pthread_mutex_unlock(&lock);
        sleep_ms(error ? RETRY_MS : FRAME_MS - (last - start));
    }
    return NULL;
}

int display_start(void) {
    pthread_t thread;
    return pthread_create(&thread, NULL, run_screens, NULL) == 0;
}

// With the lock held. Returns 1 if the text is a new one.
static int set_text(unsigned slot, const char *text, unsigned length) {
    if (strlen(texts[slot]) == length && memcmp(texts[slot], text, length) == 0) return 0;
    memcpy(texts[slot], text, length);
    texts[slot][length] = 0;
    fresh[slot] = 1;
    waiting = 1;
    pthread_cond_broadcast(&changed);
    return 1;
}

// With the lock held.
static void forget_levels(void) {
    for (unsigned i = S_LEVEL; i <= S_OUT_LEVEL; i++) set_text(i, "", 0);
    for (unsigned i = 0; i < 8; i++) set_text(S_SONG_PARTS + i, "", 0);
}

// With the lock held. Another window: nothing is known about its copy yet.
static void forget_copy(void) {
    set_text(S_COPY, "0", copies ? 0 : 1);
    if (++copy_number == 0) copy_number = 1;
}

void display_set(unsigned slot, const char *text, unsigned length) {
    // The levels, the copy and the parts of the song do not come from the script.
    if (slot >= SLOT_COUNT || (slot >= S_LEVEL && slot <= S_OUT_LEVEL) || slot == S_COPY || (slot >= S_SONG_PARTS && slot < S_SONG_PARTS + 8)) return;
    if (length >= SLOT_SIZE) length = SLOT_SIZE - 1;
    pthread_mutex_lock(&lock);
    // Levels that belong to other tracks go away at once.
    if (set_text(slot, text, length)) {
        if (slot == S_PAGE || slot == S_FIRST_TRACK || slot == S_METERS) forget_levels();
        if (slot == S_WINDOW) forget_copy();
        if (slot == S_WINDOW && !length) wave_new = -1;
    }
    pthread_mutex_unlock(&lock);
}

// With the lock held.
static int look_at_mixer(struct mixer_view *view) {
    memset(view, 0, sizeof *view);
    int with_meters = strcmp(texts[S_PAGE], "mixer") == 0 || strcmp(texts[S_PAGE], "track") == 0 ||
                      strcmp(texts[S_PAGE], "clips") == 0;
    if (strcmp(texts[S_METERS], "arrange") == 0) with_meters = strcmp(texts[S_PAGE], "arrange") == 0;
    if (!connected || gave_up || !with_meters || !texts[S_METERS][0]) return 0;
    snprintf(view->source, sizeof view->source, "%.7s", texts[S_METERS]);
    view->first = atoi(texts[S_FIRST_TRACK]);
    view->current = -1;
    for (int i = 0; i < 8; i++) {
        view->track[i].used = texts[S_TRACK_NAME + i][0] != 0;
        view->track[i].color = (unsigned)strtoul(texts[S_TRACK_COLOR + i], NULL, 16);
        const char *flags = texts[S_TRACK_FLAGS + i];
        view->track[i].place = view->first > 0 ? meters_place('T', view->first + i) : meters_place(flags[0], flags[0] ? atoi(flags + 1) : 0);
        if (view->track[i].used && strchr(flags, 'c')) view->current = i;
    }
    return 1;
}

int display_mixer(struct mixer_view *view) {
    pthread_mutex_lock(&lock);
    int shown_now = look_at_mixer(view);
    pthread_mutex_unlock(&lock);
    return shown_now;
}

void display_levels(const struct mixer_view *view, const int levels[9][2]) {
    struct mixer_view now;
    pthread_mutex_lock(&lock);
    if (look_at_mixer(&now) && memcmp(&now, view, sizeof now) == 0) {
        for (unsigned i = 0; i < 9; i++) {
            char text[24] = "";
            if (levels[i][0] >= 0) snprintf(text, sizeof text, "%d %d", levels[i][0], levels[i][1]);
            set_text(S_LEVEL + i, text, (unsigned)strlen(text));
        }
    }
    pthread_mutex_unlock(&lock);
}

// With the lock held.
static unsigned window_wanted(void) {
    int shown = strcmp(texts[S_PAGE], "popup") == 0 || strcmp(texts[S_PAGE], "plugin") == 0 || strcmp(texts[S_PAGE], "sound") == 0;
    return connected && !gave_up && texts[S_WINDOW][0] && shown ? copy_number : 0;
}

unsigned display_window(void) {
    pthread_mutex_lock(&lock);
    unsigned wanted = window_wanted();
    pthread_mutex_unlock(&lock);
    return wanted;
}

int display_plugin(int pointer[2]) {
    pthread_mutex_lock(&lock);
    int plugin = strcmp(texts[S_PAGE], "plugin") != 0 ? 0 : texts[S_PAGES][0] ? -atoi(texts[S_PAGES]) : texts[S_FOCUS][0] ? 2 : 1;
    if (!plugin || sscanf(texts[S_POINTER], "%d %d", &pointer[0], &pointer[1]) != 2) pointer[0] = pointer[1] = -1;
    pthread_mutex_unlock(&lock);
    return plugin;
}

void display_copy(unsigned number, int from, int to, uint32_t new_picture[SCREEN_H][CANVAS_W]) {
    if (!number || number != display_window()) return;
    if (new_picture && from < to) {              // the thread that sends the MIDI must not wait for this
        pthread_mutex_lock(&copy_lock);
        memcpy(copy[from], new_picture[from], (size_t)(to - from) * sizeof copy[0]);
        if (from < copy_from) copy_from = from;
        if (to > copy_to) copy_to = to;
        pthread_mutex_unlock(&copy_lock);
    }
    pthread_mutex_lock(&lock);
    if (number == window_wanted()) {
        if (new_picture && from < to) {
            waiting = 1;
            pthread_cond_broadcast(&changed);
        }
        set_text(S_COPY, new_picture ? "1" : "0", 1);
    }
    pthread_mutex_unlock(&lock);
}

int display_wave_wanted(int *layer) {
    char kind;
    int n;
    pthread_mutex_lock(&lock);
    int wanted = strcmp(texts[S_PAGE], "sound") == 0 && sscanf(texts[S_WINDOW], "%c%*s %d %d", &kind, &n, layer) == 3;
    pthread_mutex_unlock(&lock);
    return !wanted ? 0 : kind == 'c' ? WAVE_OSCILLATOR : kind == 'm' ? WAVE_MONO : kind == 's' ? WAVE_STEREO : WAVE_SAMPLE;
}

void display_wave(unsigned number, const struct wave *new_wave) {
    pthread_mutex_lock(&lock);
    if (number && number == window_wanted()) {
        if (new_wave) wave = *new_wave;
        wave_new = new_wave ? 1 : -1;
        waiting = 1;
        pthread_cond_broadcast(&changed);
        set_text(S_COPY, new_wave ? "1" : "0", 1);
    }
    pthread_mutex_unlock(&lock);
}

void display_copies(int possible) {
    pthread_mutex_lock(&lock);
    copies = possible;
    forget_copy();
    pthread_mutex_unlock(&lock);
}

void display_parts(const struct mixer_view *view, int track, const char *digits) {
    struct mixer_view now;
    pthread_mutex_lock(&lock);
    if (look_at_mixer(&now) && memcmp(&now, view, sizeof now) == 0)
        set_text(S_SONG_PARTS + (unsigned)track, digits, (unsigned)strlen(digits));
    pthread_mutex_unlock(&lock);
}

int display_sequences(void) {
    pthread_mutex_lock(&lock);
    int wanted = -1;
    if (connected && !gave_up && strncmp(texts[S_METERS], "sequences ", 10) == 0) wanted = atoi(texts[S_METERS] + 10);
    pthread_mutex_unlock(&lock);
    return wanted;
}

int display_names_free(void) {
    pthread_mutex_lock(&copy_lock);
    int room = NAMES_MAX - new_name_count;
    pthread_mutex_unlock(&copy_lock);
    return room;
}

void display_forget_names(void) {
    pthread_mutex_lock(&copy_lock);
    names_forgotten = 1;
    new_name_count = 0;
    pthread_mutex_unlock(&copy_lock);
}

void display_name(int which, const struct name_picture *name) {
    pthread_mutex_lock(&copy_lock);
    if (new_name_count < NAMES_MAX) {
        new_names[new_name_count].which = which;
        new_names[new_name_count++].picture = *name;
    }
    pthread_mutex_unlock(&copy_lock);
    pthread_mutex_lock(&lock);
    waiting = 1;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
}

void display_connect(void) {
    pthread_mutex_lock(&lock);
    if (!connected) {
        connected = 1;
        connection++;
        gave_up = 0;
        forget_levels();                     // they are from before
        forget_copy();
        waiting = 1;
        pthread_cond_broadcast(&changed);
    }
    pthread_mutex_unlock(&lock);
}

// Returns once nothing more is being sent and the screens are released.
void display_disconnect(void) {
    pthread_mutex_lock(&lock);
    connected = 0;
    pthread_cond_broadcast(&changed);
    while (busy || claimed) pthread_cond_wait(&changed, &lock);
    pthread_mutex_unlock(&lock);
}
