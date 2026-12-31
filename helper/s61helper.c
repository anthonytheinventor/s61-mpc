// s61helper: turns the Komplete Kontrol S61 MK2's buttons, knobs and 4-D encoder (USB HID) into MIDI
// on an ALSA sequencer port called "S61 Controls", which the MPC can read with a controller script,
// and sets the button lights and key lights and draws the pages on the two screens that the script
// asks for.
//
// It runs as its own process, so a fault here cannot take the MPC software down. One copy runs at a
// time; it keeps running while the MPC is on and waits for the keyboard when it is unplugged.
//
// MIDI it sends on channel 1:
//   note N on/off   flag bit N of HID input report 0x01 changed (buttons, encoder moves, push and
//                   touch, knob touch). Bits are numbered from bit 0 of report byte 1.
//   CC 100          4-D encoder turned: 1-63 = that many counts one way, 65-127 = the other way.
//   CC 101-108      knobs 1-8 turned, in the same form, while the helper has the controls
//   CC 109          127 = the helper has the keyboard's controls, 0 = it does not
//   CC 110          the note of a key that was just pressed. The keys themselves reach the MPC
//                   directly; the helper only listens, so the script can tell which pad is which note.
//   CC 111          a finger on the touch strip: 1 (left) to 127 (right), 0 = it let go
//   CC 112          an answer for the Effects page, see effects.h
//   CC 70-89        the options saved for the script, in order, when it asks for the controls
//
// MIDI it accepts on the same port:
//   CC N, value V   set light N (0-68, the order of HID output report 0x80). 0 = off. Most lights
//                   take 4-7 for 25-100 %; Mute, Solo, F1-F8 and the ribbon also take a color, as
//                   color * 4 + 0-3. All lights are sent again when the keyboard is plugged back in.
//   F0 7D 53 36 31 01 F7   take over the controls, now and after each replug
//   F0 7D 53 36 31 02 F7   give them back to the keyboard
//   F0 7D 53 36 31 03 ... F7   texts for the screens, each as: 32 + slot / 64, 32 + slot % 64,
//                   32 + length, then that many characters. The slots are listed in screens.h. Characters from Latin-1's
//                   upper half (160-255) are sent as byte 2 and the character minus 128. The helper
//                   keeps the texts, so a page returns when the keyboard is plugged back in.
//   F0 7D 53 36 31 04 ... F7   key lights: 128 values, one per MIDI note, each a color (1-17) * 4 +
//                   brightness 0-3, or below 4 = off. 72 + (color - 1) * 3 + brightness 0-2 is a color that is
//                   brightest while the key is held. 124-127 is blue, by brightness, and 123 green: both are violet
//                   while the key is held. The helper shows the part that the keys play now, so
//                   the lights stay on their notes when Octave - or + moves the keyboard.
//   F0 7D 53 36 31 05 ... F7   the 25 lights of the touch strip, left to right, with the same values. These are
//                   lights 44-68.
//   F0 7D 53 36 31 06 ... F7   save the script's options: up to 20 values, each 32 + 0-94. A script cannot
//                   write files. The helper keeps them in options.txt, in its own folder, and does not know
//                   what they mean.
//   F0 7D 53 36 31 07 ... F7   a command for the Effects page: a letter and up to two values, see effects.h
//
// Taking over (HID output report 0xA0) holds in the keyboard's RAM only: the knobs, buttons and
// ribbon stop sending their own MIDI. Keys and wheels are not affected. The keyboard forgets it when
// it is unplugged, and the helper gives the controls back when it is stopped.

#define _GNU_SOURCE
#include <alsa/asoundlib.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <sys/wait.h>
#include "version.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#include "display.h"
#include "effects.h"
#include "instruments.h"
#include "levels.h"
#include "usb.h"

#define PORT_NAME "S61 Controls"
#define LOG_PATH "/tmp/s61helper.log"
#define REPORT_ID 0x01
#define FLAG_BYTES 8
#define FLAG_BITS (FLAG_BYTES * 8)
#define KNOB_COUNT 8
#define KNOB_BYTE 10                 /* 8 positions of 16 bits */
#define KNOB_RANGE 1000              /* positions wrap here */
#define KNOB_COUNTS_PER_CLICK 8
#define ENCODER_BYTE 30              /* low 4 bits */
#define FIRST_KEY_BYTE 31            /* the note that the lowest key plays */
#define ENCODER_CC 100
#define FIRST_KNOB_CC 101
#define TAKEN_CC 109
#define KEY_CC 110
#define STRIP_CC 111
#define EFFECTS_CC 112
#define SWALLOW_CC 113               /* 127: the script takes the keys' notes away from the tracks, 0: no more */
#define FIRST_OPTION_CC 70
#define OPTIONS_SENT_CC 90
#define OPTION_COUNT 20
#define LAST_OPTION_VALUE 94
#define OPTIONS_START "S61 options 1:"   /* then the values, and a dot so that half a file is noticed */
#define STRIP_REPORT_ID 0x02
#define STRIP_BYTE 7                 /* 16 bits, 0 = not touched */
#define STRIP_RANGE 1024
#define STRIP_PLAY 6                 /* a finger that rests trembles by less than this */
#define LIGHT_REPORT_ID 0x80
#define LIGHT_REPORT_SIZE 80         /* report id, one byte per light, the rest 0 */
#define LIGHT_COUNT 69
#define FIRST_STRIP_LIGHT 44
#define STRIP_LIGHT_COUNT 25
#define KEY_REPORT_ID 0x81
#define KEY_REPORT_SIZE 250          /* report id, one byte per key, the rest 0 */
#define NOTE_COUNT 128
#define LAST_COLOR (17 * 4 + 3)
#define MODE_REPORT_ID 0xA0
#define BLUE (11 * 4)                 /* the keyboard's colors, dimmest */
#define VIOLET (13 * 4 + 3)          /* brightest */
#define PAD_KEY 72                   /* a key light from the script, to 122: (color - 1) * 3 + brightness 0-2, brightest while held */
#define GREEN (7 * 4 + 3)
#define PLAYED_KEY 123               /* a key light from the script: GREEN, VIOLET while held */
#define BLUE_KEY 124                 /* a key light from the script, to 127: BLUE by brightness, VIOLET while held */
#define NOTES_NAME "S61 Fixed Velocity"

static snd_seq_t *seq;
static int port = -1;
static unsigned char lights[LIGHT_REPORT_SIZE] = {LIGHT_REPORT_ID};
static int lights_changed;
static unsigned char note_lights[NOTE_COUNT];                       /* what the script asked for */
static unsigned char key_lights[KEY_REPORT_SIZE] = {KEY_REPORT_ID}; /* what the keyboard shows */
static unsigned char held[NOTE_COUNT];                              /* notes whose key is down */

/* Fixed Velocity. The keyboard leaves it to the program that has its controls, and the MPC's Full Level
   is for pads only. So the script takes the keys' own notes away from the tracks, and the helper plays
   them again on a port of its own, all at one velocity. */
static snd_seq_t *notes_seq;
static int notes_port = -1;
static int velocity_wanted;          /* what the script asked for, 0 = as played */
static int velocity_now;             /* what the helper plays with, 0 = it plays nothing */
static int swallow_asked;            /* the script was asked to take the notes away, no answer yet */
static unsigned char played[NOTE_COUNT];                            /* notes that the helper started */
static int first_key = 36;           /* the note that the lowest key plays */
static int keys_client = -1;         /* the keyboard's own MIDI port, while the helper listens to it */

static int want_takeover;            /* the script asked for the controls */
static volatile sig_atomic_t open_fd = -1;    /* the keyboard */
static volatile sig_atomic_t taken_fd = -1;   /* the same, while the helper has its controls */
static int knobs_known;              /* the knobs' positions have been read since the takeover */
static int strip_sent;               /* the touch strip as the script knows it, 0 = not touched */
static int strip_at;                 /* the position that stands for */
static int strip_next;               /* the last position read, not sent yet, or 0 */

static char options_path[PATH_MAX];    /* empty = options cannot be saved */
static int options[OPTION_COUNT], option_count;
/* A thread of its own writes the file: a busy drive must not hold up the controls. */
static pthread_mutex_t options_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t options_wait = PTHREAD_COND_INITIALIZER;
static int options_waiting, options_busy, options_failed;

static unsigned char sysex[1024];      /* message being received */
static unsigned sysex_length;

void logf_(const char *fmt, ...);
void logf_(const char *fmt, ...) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    fprintf(stderr, "[%6ld.%03ld] ", (long)ts.tv_sec, ts.tv_nsec / 1000000);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    fflush(stderr);
}

// Detach from the MPC process: new session, no inherited files, default signals and scheduling.
static void detach(void) {
    pid_t pid = fork();
    if (pid < 0) _exit(1);
    if (pid > 0) _exit(0);  // the launcher reaps this first child at once
    setsid();
    close_range(3, ~0U, 0);
    int null = open("/dev/null", O_RDWR);
    int log = open(LOG_PATH, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (null >= 0) dup2(null, 0);
    if (log >= 0) { dup2(log, 1); dup2(log, 2); }
    if (null > 2) close(null);
    if (log > 2) close(log);
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, NULL);
    for (int s = 1; s < NSIG; s++) signal(s, SIG_DFL);
    signal(SIGPIPE, SIG_IGN);
    struct sched_param sp = {0};
    sched_setscheduler(0, SCHED_OTHER, &sp);
    if (chdir("/") != 0) { /* not fatal */ }
}

// One copy only: hold an abstract socket name for as long as this process lives.
static int claim_single_instance(void) {
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return 0;
    struct sockaddr_un addr = {0};
    addr.sun_family = AF_UNIX;
    const char name[] = "\0s61helper";
    memcpy(addr.sun_path, name, sizeof name - 1);
    if (bind(fd, (struct sockaddr *)&addr, offsetof(struct sockaddr_un, sun_path) + sizeof name - 1) != 0) {
        close(fd);
        return 0;
    }
    return 1;  // fd intentionally kept open
}

// The helper itself runs in a child process. When a fault ends it, this one starts it again, but gives up on one that
// fails again and again at once. Returns in the child only.
#define FAULT 3                      /* the exit status after a fault */
#define RESTARTS 5
static void watch_over(void) {
    for (int failed = 0;; sleep(2)) {
        struct timespec from, to;
        clock_gettime(CLOCK_MONOTONIC, &from);
        pid_t pid = fork();
        if (pid == 0) return;
        if (pid < 0) {
            logf_("nothing starts it again after a fault: %s", strerror(errno));
            return;
        }
        int status;
        while (waitpid(pid, &status, 0) < 0)
            if (errno != EINTR) _exit(1);
        if (WIFEXITED(status) && WEXITSTATUS(status) != FAULT) _exit(WEXITSTATUS(status));
        clock_gettime(CLOCK_MONOTONIC, &to);
        failed = to.tv_sec - from.tv_sec < 60 ? failed + 1 : 1;
        if (failed > RESTARTS) {
            logf_("failed %d times, not started again", failed);
            _exit(1);
        }
        logf_("started again after a fault");
    }
}

static int open_seq(void) {
    if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0) return 0;
    snd_seq_set_client_name(seq, PORT_NAME);
    snd_seq_set_client_pool_input(seq, 1000);     // room for a whole page of texts; not fatal if refused
    port = snd_seq_create_simple_port(seq, PORT_NAME,
                                      SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ |
                                      SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
                                      SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    return port >= 0;
}

// The port for Fixed Velocity belongs to a client of its own, so the MPC lists it by its own name.
static void open_notes(void) {
    if (snd_seq_open(&notes_seq, "default", SND_SEQ_OPEN_OUTPUT, SND_SEQ_NONBLOCK) < 0) { notes_seq = NULL; return; }
    snd_seq_set_client_name(notes_seq, NOTES_NAME);
    notes_port = snd_seq_create_simple_port(notes_seq, NOTES_NAME, SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ,
                                            SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
}

static void play(int note, int velocity) {
    if (notes_port < 0) return;
    snd_seq_event_t ev;
    snd_seq_ev_clear(&ev);
    if (velocity > 0) snd_seq_ev_set_noteon(&ev, 0, note, velocity);
    else snd_seq_ev_set_noteoff(&ev, 0, note, 0);
    snd_seq_ev_set_source(&ev, notes_port);
    snd_seq_ev_set_subs(&ev);
    snd_seq_ev_set_direct(&ev);
    snd_seq_event_output_direct(notes_seq, &ev);
    played[note] = velocity > 0;
}

static void send_event(snd_seq_event_t *ev) {
    snd_seq_ev_set_source(ev, port);
    snd_seq_ev_set_subs(ev);
    snd_seq_ev_set_direct(ev);
    snd_seq_event_output_direct(seq, ev);
}

static void send_note(int note, int on) {
    snd_seq_event_t ev;
    snd_seq_ev_clear(&ev);
    if (on) snd_seq_ev_set_noteon(&ev, 0, note, 127);
    else snd_seq_ev_set_noteoff(&ev, 0, note, 0);
    send_event(&ev);
}

static void send_cc(int cc, int value) {
    snd_seq_event_t ev;
    snd_seq_ev_clear(&ev);
    snd_seq_ev_set_controller(&ev, 0, cc, value);
    send_event(&ev);
}

static int keys_down(void) {
    for (int note = 0; note < NOTE_COUNT; note++) if (held[note]) return 1;
    return 0;
}

// Bring Fixed Velocity to what the script asked for. A note must end the way it began, or it would sound on:
// the script only takes the notes away while no key is down. The helper's own notes it ends itself.
static void settle_velocity(void) {
    if (velocity_wanted == 0 || keys_client < 0) {
        if (velocity_now != 0 || swallow_asked) send_cc(SWALLOW_CC, 0);
        velocity_now = swallow_asked = 0;
    } else if (velocity_now != 0) {
        velocity_now = velocity_wanted;
    } else if (!swallow_asked && notes_port >= 0 && !keys_down()) {
        swallow_asked = 1;
        send_cc(SWALLOW_CC, 127);
    }
}

// The script has taken the notes away. A key that went down in the meantime reached its track: wait for its release.
static void swallowed(void) {
    if (!swallow_asked) return;
    swallow_asked = 0;
    if (keys_down()) send_cc(SWALLOW_CC, 0);
    else velocity_now = velocity_wanted;
}

static void key_played(int note, int down) {
    held[note] = (unsigned char)down;
    if (down && velocity_now != 0) play(note, velocity_now);
    else if (!down && played[note]) play(note, 0);
    if (!down) settle_velocity();
}

// The keyboard is gone: no key is down any more.
static void forget_keys(void) {
    keys_client = -1;
    for (int note = 0; note < NOTE_COUNT; note++) if (played[note]) play(note, 0);
    memset(held, 0, sizeof held);
    settle_velocity();
}

// Listen to the keyboard's own MIDI port, next to the MPC. Port 0 carries the keys. The port can
// appear a moment after the HID device, so this is called again until it is there.
static void listen_to_keys(void) {
    const char *name = keyboard_model->client;
    snd_seq_client_info_t *client;
    snd_seq_client_info_alloca(&client);
    snd_seq_client_info_set_client(client, -1);
    while (keys_client < 0 && snd_seq_query_next_client(seq, client) >= 0) {
        if (strncasecmp(snd_seq_client_info_get_name(client), name, strlen(name)) != 0) continue;
        int id = snd_seq_client_info_get_client(client);
        if (snd_seq_connect_from(seq, port, id, 0) < 0) continue;
        keys_client = id;
        logf_("listening to the keys");
        settle_velocity();
    }
}

static const unsigned char take_report[] = {MODE_REPORT_ID, 0x00, 0x10};
static const unsigned char give_report[] = {MODE_REPORT_ID, 0x93, 0x00};

static int write_report(int fd, const unsigned char *report, size_t size, const char *what) {
    if (keyboard_write(fd, report, size) == (ssize_t)size) return 1;
    logf_("%s: write failed: %s", what, strerror(errno));
    return 0;
}

static void send_lights(int fd) {
    lights_changed = 0;
    if (taken_fd >= 0) write_report(fd, lights, sizeof lights, "lights");
}

// Blue keys turn violet while they are held, as on a keyboard that nothing controls, and the keys of drum pads light up
// in their color. The helper hears the keys itself, so this does not wait for the script.
static unsigned char key_color(int note) {
    unsigned char value = note_lights[note];
    if (value >= BLUE_KEY) return held[note] ? VIOLET : (unsigned char)(BLUE + value - BLUE_KEY);
    if (value == PLAYED_KEY) return held[note] ? VIOLET : GREEN;
    if (value < PAD_KEY) return value;
    value -= PAD_KEY;
    return (unsigned char)((value / 3 + 1) * 4 + (held[note] ? 3 : value % 3));
}

// Show the script's key lights on the keys that play those notes now. Sends nothing if the keyboard
// already shows them.
static void send_key_lights(int fd) {
    unsigned char now[KEY_REPORT_SIZE] = {KEY_REPORT_ID};
    for (int key = 0; key < keyboard_model->keys && first_key + key < NOTE_COUNT; key++)
        now[1 + key] = key_color(first_key + key);
    if (taken_fd < 0 || memcmp(now, key_lights, sizeof now) == 0) return;
    if (write_report(fd, now, sizeof now, "key lights")) memcpy(key_lights, now, sizeof now);
}

static void take_over(int fd) {
    if (!write_report(fd, take_report, sizeof take_report, "take over")) return;
    if (taken_fd < 0) {
        logf_("controls taken over");
        knobs_known = 0;
        strip_sent = strip_next = 0;
        key_lights[1] = 0xFF;    // whatever the keys show now, send their lights
    }
    taken_fd = fd;
    send_lights(fd);
    send_key_lights(fd);
    display_connect();
    velocity_wanted = velocity_now = swallow_asked = 0;    // the script lets the notes through and asks anew
    send_cc(TAKEN_CC, 127);
}

static void give_back(void) {
    if (taken_fd < 0) return;
    display_disconnect();
    static const unsigned char dark[LIGHT_REPORT_SIZE] = {LIGHT_REPORT_ID};
    write_report(taken_fd, dark, sizeof dark, "lights");
    memset(note_lights, 0, sizeof note_lights);
    send_key_lights(taken_fd);
    if (write_report(taken_fd, give_report, sizeof give_report, "give back")) logf_("controls given back");
    taken_fd = -1;
    send_cc(TAKEN_CC, 0);
}

// On a request to stop and after a crash, so the keyboard is usable again.
static volatile sig_atomic_t stopping;
static void on_stop(int s) {
    // On a request to stop, the main loop ends what still sounds first. Should it hang, the alarm comes.
    if ((s == SIGTERM || s == SIGINT || s == SIGHUP) && !stopping) {
        stopping = 1;
        alarm(2);
        return;
    }
    if (s == SIGSEGV || s == SIGBUS) levels_fault();
    char line[] = "stopped by signal 00\n";
    line[18] = (char)('0' + s / 10 % 10);
    line[19] = (char)('0' + s % 10);
    if (write(2, line, sizeof line - 1) < 0) { /* nothing to do */ }
    static const unsigned char dark_keys[KEY_REPORT_SIZE] = {KEY_REPORT_ID};
    if (taken_fd >= 0 && memcmp(key_lights, dark_keys, sizeof dark_keys) != 0 &&
        keyboard_write(taken_fd, dark_keys, sizeof dark_keys) < 0) { /* nothing to do */ }
    if (taken_fd >= 0 && keyboard_write(taken_fd, give_report, sizeof give_report) < 0) { /* nothing to do */ }
    if (open_fd >= 0) keyboard_release(open_fd);
    _exit(stopping ? 0 : FAULT);
}

// The options that the script saved. A file that is not complete counts as none.
static void load_options(void) {
    char line[300] = "", *p = line + sizeof OPTIONS_START - 1;
    int values[OPTION_COUNT] = {0}, n = 0;
    FILE *f = options_path[0] ? fopen(options_path, "r") : NULL;
    if (!f) return;
    if (!fgets(line, sizeof line, f)) line[0] = 0;
    fclose(f);
    if (strncmp(line, OPTIONS_START, sizeof OPTIONS_START - 1) != 0) return;
    for (;;) {
        char *end;
        long value = strtol(p, &end, 10);
        if (end == p) break;
        if (n == OPTION_COUNT || value < 0 || value > LAST_OPTION_VALUE) return;
        values[n++] = (int)value;
        p = end;
    }
    if (strcmp(p, " .\n") != 0) return;
    memcpy(options, values, sizeof options);
    option_count = n;
}

// Write a new file first and then put it in the old one's place, so that a power cut leaves one of the
// two complete.
static int write_options(const int *value, int count) {
    char next[sizeof options_path + 4], line[300];
    int n = snprintf(line, sizeof line, OPTIONS_START);
    for (int i = 0; i < count; i++) n += snprintf(line + n, sizeof line - (size_t)n, " %d", value[i]);
    n += snprintf(line + n, sizeof line - (size_t)n, " .\n");
    snprintf(next, sizeof next, "%s.new", options_path);
    int fd = open(next, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return 0;
    int good = write(fd, line, (size_t)n) == n && fsync(fd) == 0;
    if (close(fd) != 0) good = 0;
    if (good && rename(next, options_path) == 0) {
        char *slash = strrchr(next, '/');
        if (slash) *slash = 0;
        fd = open(next, O_RDONLY | O_DIRECTORY | O_CLOEXEC);   // the new name must reach the drive too
        if (fd >= 0) {
            fsync(fd);
            close(fd);
        }
        return 1;
    }
    int error = errno;
    unlink(next);
    errno = error;
    return 0;
}

static void *run_options(void *unused) {
    (void)unused;
    pthread_mutex_lock(&options_lock);
    for (;;) {
        while (!options_waiting) pthread_cond_wait(&options_wait, &options_lock);
        int values[OPTION_COUNT], n = option_count;
        memcpy(values, options, sizeof values);
        options_waiting = 0;
        options_busy = 1;
        pthread_mutex_unlock(&options_lock);
        int good = write_options(values, n);
        if (!good) logf_("options not saved: %s", strerror(errno));
        pthread_mutex_lock(&options_lock);
        options_busy = 0;
        options_failed = !good;
    }
    return NULL;
}

static void save_options(const unsigned char *value, unsigned n) {
    int values[OPTION_COUNT] = {0};
    if (n < 1 || n > OPTION_COUNT || !options_path[0]) return;
    for (unsigned i = 0; i < n; i++) {
        values[i] = value[i] - 32;
        if (values[i] < 0 || values[i] > LAST_OPTION_VALUE) return;
    }
    static int started;
    pthread_t thread;
    if (!started) started = pthread_create(&thread, NULL, run_options, NULL) == 0;
    pthread_mutex_lock(&options_lock);
    // The script sends them several times. After a failed write, that is the next try.
    if (option_count != (int)n || memcmp(options, values, sizeof values) != 0 || (options_failed && !options_busy)) {
        memcpy(options, values, sizeof values);
        option_count = (int)n;
        options_waiting = 1;
        pthread_cond_signal(&options_wait);
    }
    pthread_mutex_unlock(&options_lock);
}

static void send_options(void) {
    for (int i = 0; i < option_count; i++) send_cc(FIRST_OPTION_CC + i, options[i]);
    send_cc(OPTIONS_SENT_CC, option_count);
}

// options.txt lies next to this program.
static void find_options(void) {
    ssize_t n = readlink("/proc/self/exe", options_path, sizeof options_path - 1);
    options_path[n > 0 ? n : 0] = 0;
    char *slash = strrchr(options_path, '/');
    if (!slash || (size_t)(slash + 1 - options_path) + sizeof "options.txt" > sizeof options_path) {
        options_path[0] = 0;
        return;
    }
    strcpy(slash + 1, "samples.txt");
    samples_remember(options_path);
    strcpy(slash + 1, "options.txt");
    load_options();
}

// Texts for the screens.
static void read_texts(const unsigned char *p, const unsigned char *end) {
    while (end - p >= 3) {
        if (p[0] < 32 || p[1] < 32 || p[2] < 32) return;
        unsigned slot = (p[0] - 32u) * 64 + p[1] - 32, length = p[2] - 32u, n = 0;
        char text[128];
        p += 3;
        if (length > (size_t)(end - p) || length > sizeof text) return;
        for (unsigned i = 0; i < length; i++) {
            if (p[i] == 2 && i + 1 < length) text[n++] = (char)(p[++i] + 128);
            else text[n++] = (char)p[i];
        }
        display_set(slot, text, n);
        p += length;
    }
}

// A light as the keyboard takes it, from a script's message: below 4 = off.
static unsigned char color(unsigned char value) {
    return value >= 4 && value <= LAST_COLOR ? value : 0;
}

// A complete message from the script, F0 to F7.
static void handle_sysex(int fd) {
    static const unsigned char id[] = {0xF0, 0x7D, 0x53, 0x36, 0x31};
    if (sysex_length < sizeof id + 2 || memcmp(sysex, id, sizeof id) != 0) return;
    int command = sysex[sizeof id];
    if (command == 3) {
        read_texts(sysex + sizeof id + 1, sysex + sysex_length - 1);
    } else if (command == 4) {
        const unsigned char *value = sysex + sizeof id + 1;
        if (sysex_length != sizeof id + 1 + NOTE_COUNT + 1) return;
        for (int note = 0; note < NOTE_COUNT; note++)
            note_lights[note] = value[note] >= PAD_KEY && value[note] < 128 ? value[note] : color(value[note]);
        if (fd >= 0) send_key_lights(fd);
    } else if (command == 5) {
        const unsigned char *value = sysex + sizeof id + 1;
        if (sysex_length != sizeof id + 1 + STRIP_LIGHT_COUNT + 1) return;
        for (int i = 0; i < STRIP_LIGHT_COUNT; i++) {
            unsigned char *light = &lights[1 + FIRST_STRIP_LIGHT + i];
            if (*light != color(value[i])) lights_changed = 1;
            *light = color(value[i]);
        }
    } else if (command == 6) {
        save_options(sysex + sizeof id + 1, sysex_length - (unsigned)sizeof id - 2);
    } else if (command == 7) {
        effects_command(sysex + sizeof id + 1, sysex_length - (unsigned)sizeof id - 2);
    } else if (command == 1) {
        send_options();
        want_takeover = 1;
        if (fd >= 0) take_over(fd);
    } else if (command == 8 && sysex_length == sizeof id + 3) {
        int value = sysex[sizeof id + 1];
        if (value == 2) swallowed();
        else { velocity_wanted = value > 2 ? value : 0; settle_velocity(); }
    } else if (command == 2) {
        want_takeover = 0;
        velocity_wanted = 0;
        settle_velocity();
        give_back();
    }
}

// Long messages can arrive in several events. One that does not fit is dropped.
static void read_sysex(int fd, const unsigned char *data, unsigned n) {
    for (unsigned i = 0; i < n; i++) {
        if (data[i] == 0xF0) sysex_length = 0;
        if (sysex_length < sizeof sysex) sysex[sysex_length] = data[i];
        sysex_length++;
        if (data[i] == 0xF7) {
            if (sysex_length <= sizeof sysex) handle_sysex(fd);
            sysex_length = 0;
        }
    }
}

// Apply the script's messages waiting on the sequencer port. With no keyboard (fd < 0) only
// remember them. Several lights that change together go out in one report. What the keyboard plays
// arrives here too: the script hears of keys going down, and blue keys show which ones are held.
static void read_seq(int fd) {
    snd_seq_event_t *ev;
    int keys_changed = 0;
    while (snd_seq_event_input(seq, &ev) >= 0 && ev) {
        if (keys_client >= 0 && ev->source.client == keys_client) {
            if (ev->type != SND_SEQ_EVENT_NOTEON && ev->type != SND_SEQ_EVENT_NOTEOFF) continue;
            int note = ev->data.note.note & 127, down = ev->type == SND_SEQ_EVENT_NOTEON && ev->data.note.velocity > 0;
            if (down) send_cc(KEY_CC, note);
            if (ev->data.note.channel == 0) key_played(note, down);
            keys_changed = 1;
            continue;
        }
        if (ev->type == SND_SEQ_EVENT_SYSEX) read_sysex(fd, ev->data.ext.ptr, ev->data.ext.len);
        if (ev->type != SND_SEQ_EVENT_CONTROLLER) continue;
        unsigned light = ev->data.control.param;
        int value = ev->data.control.value;
        if (light >= LIGHT_COUNT || value < 0 || value > 127 || lights[1 + light] == value) continue;
        lights[1 + light] = (unsigned char)value;
        lights_changed = 1;
    }
    if (lights_changed && fd >= 0) send_lights(fd);
    if (keys_changed && fd >= 0) send_key_lights(fd);
}

// Send a note for every flag that differs between two states.
static void send_changes(const unsigned char *was, const unsigned char *now) {
    for (int bit = 0; bit < FLAG_BITS; bit++) {
        int a = (was[bit / 8] >> (bit % 8)) & 1, b = (now[bit / 8] >> (bit % 8)) & 1;
        if (a != b) send_note(bit, b);
    }
}

// Signed whole clicks between two knob positions, which wrap.
static int knob_clicks(int was, int now) {
    int delta = now - was;
    if (delta > KNOB_RANGE / 2) delta -= KNOB_RANGE;
    if (delta < -KNOB_RANGE / 2) delta += KNOB_RANGE;
    return delta / KNOB_COUNTS_PER_CLICK;
}

static void send_strip(int position) {
    int value = position > 0 ? 1 + (position - 1) * 126 / (STRIP_RANGE - 1) : 0;
    strip_at = position;
    if (value != strip_sent) send_cc(STRIP_CC, value);
    strip_sent = value;
}

// The touch strip reports about 100 times a second while a finger is on it. The first position goes
// out at once, the others when the next one is there: a finger that lifts can slip at the end, and
// that last position is dropped.
static void read_strip(int position) {
    if (position > STRIP_RANGE) position = STRIP_RANGE;
    if (position == 0 || strip_sent == 0) {
        strip_next = 0;
        send_strip(position);
        return;
    }
    int moved = abs(strip_next - strip_at);
    if (strip_next > 0 && (moved >= STRIP_PLAY || strip_next == 1 || strip_next == STRIP_RANGE)) send_strip(strip_next);
    strip_next = position;
}

// The keyboard reports only when something changes, so its first report already holds a press and
// counts like any other: flags starts at all off. Only the encoder and knobs need a starting
// position. Returns 1 for a new report handled, 0 for a report ignored, -1 when the keyboard has
// gone.
static int read_hid(int fd, unsigned char *flags, int *encoder, int *knobs, int *have_start) {
    unsigned char buf[64];
    ssize_t r = keyboard_read(fd, buf, sizeof buf);
    if (r < 0) {
        if (errno == EINTR || errno == EAGAIN) return 0;
        logf_("read ended: %s", strerror(errno));
        return -1;
    }
    if (r > STRIP_BYTE + 1 && buf[0] == STRIP_REPORT_ID) {
        if (taken_fd >= 0) read_strip(buf[STRIP_BYTE] | buf[STRIP_BYTE + 1] << 8);
        return 1;
    }
    if (r <= ENCODER_BYTE || buf[0] != REPORT_ID) return 0;

    int enc = buf[ENCODER_BYTE] & 0x0F, position[KNOB_COUNT];
    for (int k = 0; k < KNOB_COUNT; k++)
        position[k] = buf[KNOB_BYTE + 2 * k] | buf[KNOB_BYTE + 2 * k + 1] << 8;
    if (!*have_start) {
        *encoder = enc;
        knobs_known = 0;
        *have_start = 1;
        logf_("first report: %d bytes, encoder %d", (int)r, enc);
    }

    if (!knobs_known) memcpy(knobs, position, sizeof position);
    knobs_known = 1;

    // Octave - and +, on the keyboard itself, move the notes that the keys play.
    if (r > FIRST_KEY_BYTE && buf[FIRST_KEY_BYTE] < NOTE_COUNT && buf[FIRST_KEY_BYTE] != first_key) {
        first_key = buf[FIRST_KEY_BYTE];
        send_key_lights(fd);
    }

    send_changes(flags, buf + 1);
    memcpy(flags, buf + 1, FLAG_BYTES);

    int delta = (enc - *encoder) & 0x0F;
    if (delta >= 8) delta -= 16;
    *encoder = enc;
    if (delta != 0) send_cc(ENCODER_CC, delta > 0 ? delta : 128 + delta);

    for (int k = 0; k < KNOB_COUNT; k++) {
        int clicks = knob_clicks(knobs[k], position[k]);
        // Only what was sent counts as done, so slow turns add up to clicks as well.
        knobs[k] = (knobs[k] + clicks * KNOB_COUNTS_PER_CLICK + KNOB_RANGE) % KNOB_RANGE;
        if (clicks != 0 && taken_fd >= 0) send_cc(FIRST_KNOB_CC + k, clicks > 0 ? clicks : 128 + clicks);
    }
    return 1;
}

static long long now_ms_(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

// Wait for the keyboard's reports and for the script's messages. Returns when the keyboard goes away, or
// after one second when there is no keyboard (fd < 0), so the caller can look for it again. The
// script's messages do not extend that second: it sends some all the time.
// flags is left holding the buttons that were down when the keyboard went.
static void run(int fd, unsigned char *flags) {
    int have_start = 0, encoder = 0, knobs[KNOB_COUNT] = {0};

    if (fd >= 0 && want_takeover) take_over(fd);

    long long until = now_ms_() + 1000;
    int nseq = snd_seq_poll_descriptors_count(seq, POLLIN);
    if (nseq < 0 || nseq > 6) nseq = 0;
    for (;;) {
        struct pollfd pfd[8];
        int n = 0;
        if (fd >= 0) pfd[n++] = (struct pollfd){.fd = fd, .events = KEYBOARD_READY};
        int seq_first = n;
        n += snd_seq_poll_descriptors(seq, pfd + n, (unsigned)nseq, POLLIN);
        pfd[n] = (struct pollfd){.fd = effects_fd(), .events = POLLIN};    // -1 is skipped

        if (stopping) {
            forget_keys();
            give_back();
            if (open_fd >= 0) keyboard_release(open_fd);
            logf_("stopped");
            _exit(0);
        }
        if (fd >= 0 && keys_client < 0) listen_to_keys();
        long long left = until - now_ms_();
        if (fd < 0 && left <= 0) return;   // time to look for the keyboard again
        int ready = poll(pfd, (nfds_t)n + 1, fd < 0 ? (int)left : keys_client < 0 ? 1000 : -1);
        if (ready < 0 && errno != EINTR) return;
        if (ready <= 0) continue;

        for (int answer; (answer = effects_answer()) != 0;) send_cc(EFFECTS_CC, answer);
        for (int i = seq_first; i < n; i++)
            if (pfd[i].revents & POLLIN) { read_seq(fd); break; }
        if (fd >= 0 && (pfd[0].revents & (POLLERR | POLLHUP | POLLNVAL))) {
            logf_("keyboard gone");
            return;
        }
        if (fd >= 0 && (pfd[0].revents & KEYBOARD_READY) && read_hid(fd, flags, &encoder, knobs, &have_start) < 0)
            return;
    }
}

// Serve one connected keyboard until it goes away, then release every button that was still down.
static void use_keyboard(int fd) {
    static const unsigned char all_off[FLAG_BYTES];
    unsigned char flags[FLAG_BYTES] = {0};
    run(fd, flags);
    // The script hears first that the keyboard is gone, so it does not take the releases for taps.
    int was_taken = taken_fd >= 0;
    taken_fd = -1;
    forget_keys();
    first_key = 36;
    memset(key_lights + 1, 0, sizeof key_lights - 1);    // dark when it comes back
    if (was_taken) send_cc(TAKEN_CC, 0);
    send_changes(flags, all_off);
    if (was_taken) display_disconnect();
}

int main(int argc, char **argv) {
    int detached = argc > 1 && strcmp(argv[1], "--detach") == 0;
    if (detached) {
        detach();
        if (!claim_single_instance()) {
            logf_("already running");
            return 0;
        }
        if (ftruncate(2, 0) != 0) { /* the log keeps the last run too */ }
        watch_over();
    }
    static const int stops[] = {SIGTERM, SIGINT, SIGHUP, SIGALRM, SIGSEGV, SIGBUS, SIGABRT, SIGFPE, SIGILL};
    for (size_t i = 0; i < sizeof stops / sizeof stops[0]; i++) signal(stops[i], on_stop);
    if (!detached && !claim_single_instance()) {
        logf_("already running");
        return 0;
    }
    logf_("s61helper %s", VERSION);
    if (!open_seq()) {
        logf_("could not open the ALSA sequencer");
        return 1;
    }
    open_notes();
    if (notes_port < 0) logf_("no Fixed Velocity: no port for its notes");
    find_options();
    if (!display_start()) logf_("the screens stay off: no thread");
    else if (!levels_start()) logf_("no meters: no thread");
    if (!effects_start()) logf_("no Effects page: %s", strerror(errno));
    logf_("sequencer port \"%s\" open", PORT_NAME);

    for (;;) {
        static int last_error;
        char path[64];
        int fd = keyboard_open(path, sizeof path);
        if (fd >= 0) {
            logf_("reading %s, %s", path, keyboard_model->name);
            last_error = 0;
            open_fd = fd;
            use_keyboard(fd);
            keyboard_close(fd);
            open_fd = -1;
        } else if (errno != ENODEV && errno != last_error) {
            last_error = errno;
            logf_("cannot use the keyboard at %s: %s", path, strerror(errno));
        }
        run(-1, NULL);      // keep taking messages while waiting for the keyboard
    }
}
