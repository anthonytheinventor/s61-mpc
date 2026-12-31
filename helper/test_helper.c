// Tests s61helper.c on a PC: a socket pair stands in for the keyboard, and the ALSA calls are
// replaced here so the MIDI it sends can be read back. Run helper/test.sh.
#define _GNU_SOURCE
#include "usb.h"
#undef KEYBOARD_READY                 // a socket always takes something, so it says that it holds something in the usual way
#define KEYBOARD_READY POLLIN
#define main s61helper_main
#include "s61helper.c"
#undef main
static const struct keyboard_model small = {0x1610, 49, "S49", "KOMPLETE KONTROL S49 MK2"}, large = {0x1620, 61, "S61", "KOMPLETE KONTROL S61 MK2"};
const struct keyboard_model *volatile keyboard_model = &large;
int keyboard_open(char *path, size_t n) { (void)path; (void)n; return -1; }       // the real ones are tested by test_usb.py
void keyboard_close(int fd) { close(fd); }
void keyboard_release(int fd) { (void)fd; }
ssize_t keyboard_read(int fd, void *data, size_t size) { return read(fd, data, size); }
ssize_t keyboard_write(int fd, const void *data, size_t size) { return write(fd, data, size); }
#define DISPLAY_TEST
#define changed display_changed
#define waiting display_waiting
#include "display.c"
#undef changed
#undef waiting
#define mix screens_mix
#include "screens.c"
int levels_effects_strips(char strips[METER_STRIPS][METER_STRIP_NAME]) { (void)strips; return 0; }
int levels_drum_layer(int *switches) { return *switches = 0; }
int levels_pad_effects(void) { return 0; }
int levels_start(void) { return 1; }           // tested by test_levels.c
void levels_fault(void) { _exit(42); }        // as if it had been the meters
#include <sys/stat.h>
#include <sys/wait.h>

static char sent[8000];

int snd_seq_event_output_direct(snd_seq_t *h, snd_seq_event_t *ev) {
    (void)h;
    char one[32];
    if (ev->source.port == 9)            // the port for Fixed Velocity
        snprintf(one, sizeof one, "%s%d=%d ", ev->type == SND_SEQ_EVENT_NOTEON ? "play" : "end", ev->data.note.note, ev->data.note.velocity);
    else if (ev->type == SND_SEQ_EVENT_CONTROLLER)
        snprintf(one, sizeof one, "cc%u=%d ", ev->data.control.param, ev->data.control.value);
    else
        snprintf(one, sizeof one, "%s%d ", ev->type == SND_SEQ_EVENT_NOTEON ? "+" : "-", ev->data.note.note);
    strcat(sent, one);
    return 0;
}
static int chatter = -1;             // readable while the script has sent something
int snd_seq_poll_descriptors_count(snd_seq_t *h, short e) { (void)h; (void)e; return chatter >= 0; }
int snd_seq_poll_descriptors(snd_seq_t *h, struct pollfd *p, unsigned n, short e) {
    (void)h;
    if (chatter < 0 || n < 1) return 0;
    *p = (struct pollfd){.fd = chatter, .events = e};
    return 1;
}

// The ALSA clients on this pretend MPC. The keyboard's own port appears when keyboard_client is set.
static int keyboard_client = -1, connects;
static const char *client_name = "KOMPLETE KONTROL S61 MK2";
int snd_seq_query_next_client(snd_seq_t *h, snd_seq_client_info_t *info) {
    (void)h;
    if (snd_seq_client_info_get_client(info) >= 0) return -ENOENT;
    snd_seq_client_info_set_client(info, keyboard_client < 0 ? 14 : keyboard_client);
    return 0;
}
const char *snd_seq_client_info_get_name(snd_seq_client_info_t *info) {
    return snd_seq_client_info_get_client(info) == 14 ? "Midi Through" : client_name;
}
int snd_seq_connect_from(snd_seq_t *h, int p, int client, int other) {
    (void)h; (void)p;
    connects++;
    return client == keyboard_client && other == 0 ? 0 : -1;
}

// Messages waiting for the helper, as the sequencer would deliver them.
static snd_seq_event_t waiting[8];
static int waiting_n, waiting_i;
int snd_seq_event_input(snd_seq_t *h, snd_seq_event_t **ev) {
    (void)h;
    char c;
    while (chatter >= 0 && recv(chatter, &c, 1, MSG_DONTWAIT) > 0) { }
    if (waiting_i >= waiting_n) { waiting_i = waiting_n = 0; return -EAGAIN; }
    *ev = &waiting[waiting_i++];
    return 0;
}

static void queue_sysex(const char *bytes, unsigned n) {
    snd_seq_event_t *ev = &waiting[waiting_n++];
    snd_seq_ev_clear(ev);
    snd_seq_ev_set_sysex(ev, n, (void *)(size_t)bytes);
}
#define COMMAND(byte) queue_sysex("\xF0\x7D" "S61" byte "\xF7", 7)

static void queue_cc(unsigned cc, int value) {
    snd_seq_event_t *ev = &waiting[waiting_n++];
    snd_seq_ev_clear(ev);
    snd_seq_ev_set_controller(ev, 0, cc, value);
}

// A message from the keyboard's own port.
static void queue_played(int client, int type, int number, int value) {
    snd_seq_event_t *ev = &waiting[waiting_n++];
    snd_seq_ev_clear(ev);
    if (type == SND_SEQ_EVENT_CONTROLLER) snd_seq_ev_set_controller(ev, 0, number, value);
    else snd_seq_ev_set_noteon(ev, 0, number, value);
    ev->type = (snd_seq_event_type_t)type;
    ev->source.client = (unsigned char)client;
}

// Key lights for all notes: 0 except the pairs given, note then value, ended by -1.
static unsigned char *key_message(const int *pairs) {
    static unsigned char m[4][135];
    static int next;
    unsigned char *p = m[next++ % 4];
    memset(p, 0, 135);
    memcpy(p, "\xF0\x7D" "S61\x04", 6);
    for (; pairs[0] >= 0; pairs += 2) p[6 + pairs[0]] = (unsigned char)pairs[1];
    p[134] = 0xF7;
    return p;
}
#define KEYS(...) queue_sysex((char *)key_message((const int[]){__VA_ARGS__, -1}), 135)

static int expect(const char *name, int ok) {
    printf("%s  %s%s%s%s\n", ok ? "ok  " : "FAIL", name, ok ? "" : ": sent \"", ok ? "" : sent, ok ? "" : "\"");
    return !ok;
}

// What the keyboard received: reads one report and compares its first bytes.
static int got(int fd, const void *want, size_t n, size_t size) {
    unsigned char buf[300];
    return recv(fd, buf, sizeof buf, MSG_DONTWAIT) == (ssize_t)size && memcmp(buf, want, n) == 0;
}
static int nothing_left(int fd) { char c; return recv(fd, &c, 1, MSG_DONTWAIT) < 0; }

// The key lights the keyboard received, given like key_message but by key, 0 = the lowest.
static int got_keys(int fd, const int *pairs) {
    unsigned char want[250] = {0x81};
    for (; pairs[0] >= 0; pairs += 2) want[1 + pairs[0]] = (unsigned char)pairs[1];
    return got(fd, want, sizeof want, sizeof want);
}
#define GOT_KEYS(fd, ...) got_keys(fd, (const int[]){__VA_ARGS__, -1})
#define GOT_DARK_KEYS(fd) got_keys(fd, (const int[]){-1})

static const unsigned char take[] = {0xA0, 0x00, 0x10}, give[] = {0xA0, 0x93, 0x00};
static unsigned char report[51];     // what the simulated keyboard reports next

static void set_knob(int knob, int position) {
    report[KNOB_BYTE + 2 * (knob - 1)] = (unsigned char)position;
    report[KNOB_BYTE + 2 * (knob - 1) + 1] = (unsigned char)(position >> 8);
}

static int check_controls(void) {
    unsigned char flags[FLAG_BYTES] = {0}, want_lights[LIGHT_REPORT_SIZE] = {0x80};
    int sv[2], bad = 0, encoder = 0, knobs[KNOB_COUNT] = {0}, start = 0;
    if (socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sv) != 0) return 1;
#define SEND() (sent[0] = 0, write(sv[1], report, sizeof report) == (ssize_t)sizeof report && \
                read_hid(sv[0], flags, &encoder, knobs, &start) == 1)
    report[0] = 0x01;
    report[31] = 36;
    set_knob(1, 990);
    SEND();
    set_knob(1, 998);
    SEND();
    bad += expect("knobs stay silent until taken over", sent[0] == 0);

    queue_cc(18, 5);
    queue_cc(0, 7);
    read_seq(sv[0]);
    bad += expect("lights wait for the takeover", nothing_left(sv[1]));
    COMMAND("\x01");
    read_seq(sv[0]);
    want_lights[1 + 18] = 5;
    want_lights[1] = 7;
    bad += expect("takeover, then the waiting lights", strcmp(sent, "cc90=0 cc109=127 ") == 0 && got(sv[1], take, 3, 3) &&
                  got(sv[1], want_lights, sizeof want_lights, sizeof want_lights) && GOT_DARK_KEYS(sv[1]) && nothing_left(sv[1]));

    set_knob(1, 998);
    set_knob(2, 300);
    SEND();
    bad += expect("a knob's jump at the takeover sends nothing", sent[0] == 0);
    set_knob(1, 6);
    SEND();
    bad += expect("knob 1 wraps upward", strcmp(sent, "cc101=1 ") == 0);
    set_knob(1, 990);
    SEND();
    bad += expect("knob 1 wraps downward", strcmp(sent, "cc101=126 ") == 0);
    set_knob(8, 80);
    SEND();
    bad += expect("knob 8, ten clicks at once", strcmp(sent, "cc108=10 ") == 0);

    // Slow turns, whatever the size of the steps the keyboard reports: 400 counts are 50 clicks.
    for (int step = 1; step <= 9; step++) {
        int clicks = 0, position = 80;
        for (int left = 400; left > 0; left -= step) {
            position += left < step ? left : step;
            set_knob(8, position);
            SEND();
            if (sent[0]) clicks += atoi(sent + 6);
        }
        set_knob(8, 80);
        SEND();
        char name[60];
        snprintf(name, sizeof name, "a turn in steps of %d gives 50 clicks, and 50 back", step);
        bad += expect(name, clicks == 50 && strcmp(sent, "cc108=78 ") == 0);
    }
    set_knob(8, 87);
    SEND();
    set_knob(8, 73);
    SEND();
    set_knob(8, 80);
    bad += expect("a knob that trembles sends nothing", sent[0] == 0);
    SEND();

    static const struct { int byte, mask; const char *name, *want; } buttons[] = {
        {1, 0x10, "F1", "+4 "}, {2, 0x10, "Play", "+12 "}, {2, 0x80, "Shift", "+15 "},
        {3, 0x01, "Stop", "+16 "}, {4, 0x01, "Mute", "+24 "}, {5, 0x20, "MIDI", "+37 "},
        {6, 0x08, "encoder push", "+43 "}, {7, 0x80, "knob 1 touch", "+55 "}, {8, 0x04, "Fixed Velocity", "+58 "},
    };
    for (size_t i = 0; i < sizeof buttons / sizeof buttons[0]; i++) {
        report[buttons[i].byte] = (unsigned char)buttons[i].mask;
        SEND();
        bad += expect(buttons[i].name, strcmp(sent, buttons[i].want) == 0);
        report[buttons[i].byte] = 0;
        SEND();
    }
    report[30] = 0x01;
    SEND();
    bad += expect("encoder one way", strcmp(sent, "cc100=1 ") == 0);
    report[30] = 0x0F;
    SEND();
    bad += expect("encoder the other way, past 0", strcmp(sent, "cc100=126 ") == 0);
    report[0] = 0xAA;
    sent[0] = 0;
    bad += expect("other reports are ignored", write(sv[1], report, sizeof report) > 0 &&
                  read_hid(sv[0], flags, &encoder, knobs, &start) == 0 && sent[0] == 0);

    queue_cc(18, 5);
    queue_cc(69, 5);
    read_seq(sv[0]);
    bad += expect("unchanged and unknown lights send nothing", nothing_left(sv[1]));

    unsigned char dark[LIGHT_REPORT_SIZE] = {0x80};
    COMMAND("\x02");
    read_seq(sv[0]);
    bad += expect("given back, lights off", got(sv[1], dark, sizeof dark, sizeof dark) && got(sv[1], give, 3, 3) && nothing_left(sv[1]));
    close(sv[0]);
    close(sv[1]);
    return bad;
}

// Key lights: on their notes in every octave of the keyboard, and dark when given back.
static int check_keys(void) {
    unsigned char flags[FLAG_BYTES] = {0}, scrap[300];
    int sv[2], bad = 0, encoder = 0, knobs[KNOB_COUNT] = {0}, start = 0;
    if (socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sv) != 0) return 1;
    memset(report, 0, sizeof report);
    report[0] = 0x01;
    report[31] = 36;
    KEYS(36, 7, 60, 31, 96, 71, 24, 4, 97, 5, 127, 6);
    read_seq(sv[0]);
    bad += expect("key lights wait for the takeover", nothing_left(sv[1]));
    COMMAND("\x01");
    read_seq(sv[0]);
    while (recv(sv[1], scrap, sizeof scrap, MSG_DONTWAIT) != 250) if (nothing_left(sv[1])) break;
    KEYS(36, 7, 60, 31, 96, 71, 24, 4, 97, 5, 127, 6);
    read_seq(sv[0]);
    bad += expect("the same key lights are not sent twice", nothing_left(sv[1]) && scrap[1] == 7 && scrap[25] == 31 && scrap[61] == 71 && scrap[62] == 0);
    KEYS(36, 7, 97, 9);
    read_seq(sv[0]);
    bad += expect("key lights, lowest key to highest", GOT_KEYS(sv[1], 0, 7) && nothing_left(sv[1]));
    report[31] = 48;
    SEND();
    bad += expect("Octave + moves the lights with their notes", GOT_KEYS(sv[1], 49, 9) && sent[0] == 0);
    report[31] = 96;
    KEYS(36, 7, 97, 9, 127, 12);
    read_seq(sv[0]);
    SEND();
    bad += expect("notes above 127 stay dark", GOT_KEYS(sv[1], 1, 9, 31, 12) && nothing_left(sv[1]));
    report[31] = 24;
    SEND();
    bad += expect("Octave - does too", GOT_KEYS(sv[1], 12, 7));
    KEYS(36, 3, 37, 1, 38, 2, 39, 71);
    read_seq(sv[0]);
    bad += expect("values that are no color stay dark", GOT_KEYS(sv[1], 15, 71));
    queue_sysex("\xF0\x7D" "S61\x04\x07\x07\xF7", 9);
    read_seq(sv[0]);
    bad += expect("a short key message is ignored", nothing_left(sv[1]));

    connects = 0;
    listen_to_keys();
    bad += expect("no keyboard port yet", keys_client < 0 && connects == 0);
    keyboard_client = 20;
    listen_to_keys();
    listen_to_keys();
    bad += expect("listens to the keyboard's port once", keys_client == 20 && connects == 1);
    sent[0] = 0;
    queue_played(20, SND_SEQ_EVENT_NOTEON, 60, 100);
    queue_played(20, SND_SEQ_EVENT_NOTEON, 60, 0);
    queue_played(20, SND_SEQ_EVENT_NOTEOFF, 61, 64);
    queue_played(20, SND_SEQ_EVENT_CONTROLLER, 1, 90);
    queue_played(20, SND_SEQ_EVENT_CONTROLLER, 64, 127);
    read_seq(sv[0]);
    bad += expect("tells the script a key went down, and nothing else", strcmp(sent, "cc110=60 ") == 0);
    bad += expect("the wheel and pedal are not taken for lights", nothing_left(sv[1]));

    KEYS(59, 72, 60, 73, 61, 122, 62, 3);
    read_seq(sv[0]);
    bad += expect("the colors of drum pads, by brightness", GOT_KEYS(sv[1], 35, 4, 36, 5, 37, 70, 38, 0) && nothing_left(sv[1]));
    queue_played(20, SND_SEQ_EVENT_NOTEON, 60, 100);
    queue_played(20, SND_SEQ_EVENT_NOTEON, 61, 100);
    queue_played(20, SND_SEQ_EVENT_NOTEON, 62, 100);
    read_seq(sv[0]);
    bad += expect("a held key of a drum pad is bright", GOT_KEYS(sv[1], 35, 4, 36, 7, 37, 71, 38, 0) && nothing_left(sv[1]));
    queue_played(20, SND_SEQ_EVENT_NOTEOFF, 60, 64);
    queue_played(20, SND_SEQ_EVENT_NOTEOFF, 61, 64);
    queue_played(20, SND_SEQ_EVENT_NOTEOFF, 62, 64);
    read_seq(sv[0]);
    bad += expect("and dim again when it is released", GOT_KEYS(sv[1], 35, 4, 36, 5, 37, 70, 38, 0) && nothing_left(sv[1]));

    KEYS(59, 123, 60, 123, 61, 124, 62, 124);
    read_seq(sv[0]);
    bad += expect("notes of the track are green among blue keys", GOT_KEYS(sv[1], 35, 31, 36, 31, 37, 44, 38, 44) && nothing_left(sv[1]));
    queue_played(20, SND_SEQ_EVENT_NOTEON, 60, 100);
    read_seq(sv[0]);
    bad += expect("a note of the track is green, and violet while its key is held", GOT_KEYS(sv[1], 35, 31, 36, 55, 37, 44, 38, 44) && nothing_left(sv[1]));
    queue_played(20, SND_SEQ_EVENT_NOTEOFF, 60, 64);
    read_seq(sv[0]);
    bad += expect("and green again when it is released", GOT_KEYS(sv[1], 35, 31, 36, 31, 37, 44, 38, 44) && nothing_left(sv[1]));

    KEYS(59, 124, 60, 124, 61, 127, 62, 31);
    read_seq(sv[0]);
    bad += expect("blue keys, by brightness", GOT_KEYS(sv[1], 35, 44, 36, 44, 37, 47, 38, 31) && nothing_left(sv[1]));
    queue_played(20, SND_SEQ_EVENT_NOTEON, 60, 100);
    queue_played(20, SND_SEQ_EVENT_NOTEON, 62, 100);
    read_seq(sv[0]);
    bad += expect("a held blue key is violet, another color stays", GOT_KEYS(sv[1], 35, 44, 36, 55, 37, 47, 38, 31) && nothing_left(sv[1]));
    queue_played(20, SND_SEQ_EVENT_NOTEOFF, 60, 64);
    queue_played(20, SND_SEQ_EVENT_NOTEON, 62, 0);
    read_seq(sv[0]);
    bad += expect("a released key is blue again", GOT_KEYS(sv[1], 35, 44, 36, 44, 37, 47, 38, 31) && nothing_left(sv[1]));
    #define VELOCITY(byte) queue_sysex("\xF0\x7D" "S61\x08" byte "\xF7", 8)
    #define DOWN(note, velocity) queue_played(20, SND_SEQ_EVENT_NOTEON, note, velocity)
    #define UP(note) queue_played(20, SND_SEQ_EVENT_NOTEOFF, note, 64)
    #define SAYS(text) (read_seq(sv[0]), strcmp(sent, text) == 0 || (fprintf(stderr, "sent: %s\n", sent), 0))
    memset(held, 0, sizeof held);
    notes_port = 9;
    sent[0] = 0;
    DOWN(60, 50);
    VELOCITY("\x7F");
    bad += expect("Fixed Velocity waits while a key is down", SAYS("cc110=60 "));
    sent[0] = 0;
    UP(60);
    bad += expect("and asks for the notes after its release", SAYS("cc113=127 "));
    sent[0] = 0;
    DOWN(61, 50);
    VELOCITY("\x02");
    bad += expect("a key that came first keeps its own note", SAYS("cc110=61 cc113=0 "));
    sent[0] = 0;
    UP(61);
    VELOCITY("\x02");
    bad += expect("then it asks again", SAYS("cc113=127 "));
    sent[0] = 0;
    DOWN(62, 1);
    DOWN(64, 90);
    UP(62);
    bad += expect("every key plays at 127", SAYS("cc110=62 play62=127 cc110=64 play64=127 end62=0 "));
    sent[0] = 0;
    VELOCITY("\x40");
    DOWN(65, 20);
    bad += expect("half", SAYS("cc110=65 play65=64 "));
    sent[0] = 0;
    VELOCITY("\x00");
    DOWN(66, 20);
    UP(64);
    UP(65);
    UP(66);
    bad += expect("off: held notes still end, new ones are the keyboard's own", SAYS("cc113=0 cc110=66 end64=0 end65=0 "));
    sent[0] = 0;
    VELOCITY("\x02");
    bad += expect("a late answer starts nothing", SAYS("") && velocity_now == 0);
    VELOCITY("\x7F");
    VELOCITY("\x02");
    DOWN(67, 20);
    read_seq(sv[0]);
    sent[0] = 0;
    forget_keys();
    bad += expect("unplugged: the note ends, the tracks get their notes back", strcmp(sent, "end67=0 cc113=0 ") == 0 && velocity_now == 0);
    velocity_wanted = 0;
    notes_port = -1;
    listen_to_keys();
    connects = 1;
    while (recv(sv[1], scrap, sizeof scrap, MSG_DONTWAIT) > 0) { }
    held[60] = 1;
    KEYS(60, 124);
    read_seq(sv[0]);
    bad += expect("a key held before the keys turn blue is violet", GOT_KEYS(sv[1], 36, 55) && nothing_left(sv[1]));
    held[60] = 0;

    held[60] = 0;
    forget_keys();
    client_name = "KOMPLETE KONTROL S49 MK2 MIDI 1";
    listen_to_keys();
    bad += expect("an S61 does not listen to the port of an S49", keys_client < 0);
    keyboard_model = &small;
    listen_to_keys();
    bad += expect("an S49 does", keys_client == 20);
    KEYS(71, 7, 72, 9, 73, 11);                          // an octave down, so its keys play 24 to 72
    read_seq(sv[0]);
    bad += expect("an S49 has 49 key lights", GOT_KEYS(sv[1], 47, 7, 48, 9) && nothing_left(sv[1]));
    keyboard_model = &large;
    client_name = "KOMPLETE KONTROL S61 MK2";
    connects = 1;

    COMMAND("\x02");
    read_seq(sv[0]);
    bad += expect("given back, keys dark", recv(sv[1], scrap, sizeof scrap, MSG_DONTWAIT) == LIGHT_REPORT_SIZE &&
                  GOT_DARK_KEYS(sv[1]) && got(sv[1], give, 3, 3) && nothing_left(sv[1]));
    keys_client = -1;
    first_key = 36;
    close(sv[0]);
    close(sv[1]);
    return bad;
}

// The touch strip: its finger and its lights.
static int check_strip(void) {
    unsigned char flags[FLAG_BYTES] = {0}, scrap[300], want_lights[LIGHT_REPORT_SIZE];
    int sv[2], bad = 0, encoder = 0, knobs[KNOB_COUNT] = {0}, start = 0;
    if (socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sv) != 0) return 1;
#define TOUCH(position) do { \
        unsigned char m[11] = {0x02, 1, 0, 1, 0, 9, 9, (position) & 255, (position) >> 8}; \
        if (write(sv[1], m, sizeof m) != sizeof m || read_hid(sv[0], flags, &encoder, knobs, &start) != 1) bad++; \
    } while (0)
    sent[0] = 0;
    TOUCH(500);
    TOUCH(0);
    bad += expect("the strip stays silent until taken over", sent[0] == 0);
    COMMAND("\x01");
    read_seq(sv[0]);
    while (!nothing_left(sv[1])) if (recv(sv[1], scrap, sizeof scrap, MSG_DONTWAIT) < 0) break;

    sent[0] = 0;
    TOUCH(1);
    bad += expect("a touch at the left end is sent at once", strcmp(sent, "cc111=1 ") == 0);
    TOUCH(512); TOUCH(1024); TOUCH(1024); TOUCH(0);
    bad += expect("a slide to the right end, then let go", strcmp(sent, "cc111=1 cc111=63 cc111=127 cc111=0 ") == 0);
    sent[0] = 0;
    TOUCH(512); TOUCH(0);
    bad += expect("a short tap", strcmp(sent, "cc111=63 cc111=0 ") == 0);
    sent[0] = 0;
    TOUCH(512); TOUCH(600); TOUCH(100); TOUCH(0);
    bad += expect("a slip while letting go is dropped", strcmp(sent, "cc111=63 cc111=74 cc111=0 ") == 0);
    sent[0] = 0;
    TOUCH(512);
    for (int i = 0; i < 50; i++) TOUCH(512 + i % 11 - 5);
    bad += expect("a finger that rests sends nothing more", strcmp(sent, "cc111=63 ") == 0);
    TOUCH(0);
    int steps = 0, last = 0, wrong = 0;
    sent[0] = 0;
    for (int position = 1; position <= 1024; position++) TOUCH(position);
    TOUCH(1024); TOUCH(0);
    for (char *p = sent; (p = strstr(p, "cc111=")) != NULL; steps++) {
        int value = atoi(p += 6);
        if (value != 0 && value != last + 1) wrong++;
        last = value;
    }
    bad += expect("a slow slide passes every step once", steps == 128 && wrong == 0 && last == 0);
    sent[0] = 0;
    TOUCH(5000); TOUCH(0);
    bad += expect("a position no strip has stays in range", strcmp(sent, "cc111=127 cc111=0 ") == 0);
    const unsigned char cut[] = {0x02, 1, 0, 1, 0, 9, 9, 5};
    sent[0] = 0;
    bad += expect("a short report is ignored", write(sv[1], cut, sizeof cut) > 0 &&
                  read_hid(sv[0], flags, &encoder, knobs, &start) == 0 && sent[0] == 0);

    memcpy(want_lights, lights, sizeof lights);
    memset(want_lights + 45, 7, 25);
    want_lights[45] = 71;
    want_lights[46] = want_lights[69] = 0;
#define STRIP_LIGHTS "\xF0\x7D" "S61\x05\x47\x01\7\7\7\7\7\7\7\7\7\7\7\7\7\7\7\7\7\7\7\7\7\7\x7F\xF7"
    queue_sysex(STRIP_LIGHTS, 32);
    queue_cc(18, 6);
    want_lights[1 + 18] = 6;
    read_seq(sv[0]);
    bad += expect("strip lights go out with the button lights, in one report",
                  got(sv[1], want_lights, sizeof want_lights, sizeof want_lights) && nothing_left(sv[1]));
    queue_sysex(STRIP_LIGHTS, 32);
    queue_sysex("\xF0\x7D" "S61\x05\7\7\xF7", 9);
    read_seq(sv[0]);
    bad += expect("the same strip lights, or too few, send nothing", nothing_left(sv[1]));
    TOUCH(300);
    COMMAND("\x02");
    COMMAND("\x01");
    read_seq(sv[0]);
    sent[0] = 0;
    TOUCH(300);
    bad += expect("a finger still there after a new takeover counts as a touch", strcmp(sent, "cc111=37 ") == 0);
    COMMAND("\x02");
    read_seq(sv[0]);
    close(sv[0]);
    close(sv[1]);
    return bad;
}

// Plug in after the script asked for the controls, hold Shift, unplug.
static int check_replug(void) {
    int sv[2], bad = 0;
    unsigned char want_lights[LIGHT_REPORT_SIZE];
    memcpy(want_lights, lights, sizeof lights);
    note_lights[60] = 31;
    if (socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sv) != 0) return 1;
    want_takeover = 1;
    sent[0] = 0;
    memset(report, 0, sizeof report);
    report[0] = 0x01;
    report[2] = 0x80;
    if (write(sv[1], report, sizeof report) < 0) return 1;
    pid_t unplug = fork();
    if (unplug == 0) { close(sv[0]); usleep(150000); shutdown(sv[1], SHUT_RDWR); _exit(0); }
    use_keyboard(sv[0]);
    bad += expect("taken over when plugged in, Shift released when unplugged",
                  strcmp(sent, "cc109=127 +15 cc109=0 -15 ") == 0);
    bad += expect("lights sent again", got(sv[1], take, 3, 3) && got(sv[1], want_lights, sizeof want_lights, sizeof want_lights) &&
                  GOT_KEYS(sv[1], 24, 31));
    bad += expect("stops listening when unplugged", connects == 2 && keys_client < 0);
    close(sv[0]);
    close(sv[1]);
    return bad;
}

// Without a keyboard the script goes on sending. The helper must still look for one every second.
static int check_search(void) {
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) return 1;
    pid_t script = fork();
    if (script == 0) {
        for (int i = 0; i < 80 && write(sv[1], "x", 1) == 1; i++) usleep(50000);
        _exit(0);
    }
    chatter = sv[0];
    long long start = now_ms_();
    run(-1, NULL);
    long long took = now_ms_() - start;
    chatter = -1;
    close(sv[0]);
    close(sv[1]);
    waitpid(script, NULL, 0);
    return expect("looks for the keyboard every second while messages keep coming", took >= 900 && took < 1300);
}

// The screens: the USB transfers are replaced by a counter that can also fail.
static _Atomic int opens, transfers, fail_next, open_now;
static int open_screens(void) { opens++; open_now = 1; return 7; }
static void close_screens(int fd) { (void)fd; open_now = 0; }
static int transfer(int fd, unsigned char *data, int length) {
    (void)fd;
    if (length < 28 || data[0] != 0x84) return EINVAL;
    transfers++;
    usleep(3000);
    if (fail_next) { fail_next--; return ETIMEDOUT; }
    return 0;
}

// Queue one message with one or two texts, as the script writes it.
static void queue_texts(int slot, const char *text, int slot2, const char *text2) {
    static char m[4][300];
    static int next;
    char *start = m[next++ % 4], *p = start + sprintf(start, "\xF0\x7D" "S61\x03");
    p += sprintf(p, "%c%c%c%s", 32 + slot / 64, 32 + slot % 64, (int)(32 + strlen(text)), text);
    if (text2) p += sprintf(p, "%c%c%c%s", 32 + slot2 / 64, 32 + slot2 % 64, (int)(32 + strlen(text2)), text2);
    *p++ = (char)0xF7;
    queue_sysex(start, (int)(p - start));
}

static int check_screens(void) {
    int bad = 0;
    display_disconnect();
    usleep(60000);
    opens = transfers = 0;
    queue_texts(S_PAGE, "qlinks", S_NAME, "Caf\x02\x69");
    read_seq(-1);
    usleep(80000);
    bad += expect("nothing is sent without the keyboard", transfers == 0);
    display_connect();
    usleep(100000);
    bad += expect("both screens are sent when it is taken over, with the texts from before", opens == 1 &&
                  transfers == 2 && strcmp(slots[S_PAGE], "qlinks") == 0 && strcmp(slots[S_NAME], "Caf\xE9") == 0);
    queue_texts(S_KNOB_VALUE + 1, "31", -1, NULL);
    queue_texts(S_KNOB_NAME, "GAIN", -1, NULL);
    read_seq(-1);
    usleep(100000);
    bad += expect("a knob on the left sends only the left screen, once or twice", transfers == 3 || transfers == 4);
    int before = transfers;
    queue_sysex("\xF0\x7D" "S61\x03 Q`GAIN\xF7", 14);
    read_seq(-1);
    usleep(80000);
    bad += expect("a text longer than its message is ignored", transfers == before);
    char longest[250] = "\xF0\x7D" "S61\x03 Q\xFF";
    memset(longest + 9, 'x', 240);
    longest[249] = (char)0xF7;
    queue_sysex(longest, sizeof longest);
    read_seq(-1);
    usleep(80000);
    bad += expect("a length no text can have is ignored", transfers == before);
    // Meters: only on the Mixer and Track pages, and never on tracks they were not read for.
    struct mixer_view view, other;
    int levels[9][2] = {{10, 20}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {5, 6}};
    bad += expect("no meters on another page", !display_mixer(&view));
    display_set(S_PAGE, "mixer", 5);
    bad += expect("no meters if the MPC shows none", !display_mixer(&view));
    display_set(S_METERS, "main", 4);
    display_set(S_FIRST_TRACK, "9", 1);
    display_set(S_TRACK_NAME + 2, "Bass", 4);
    display_set(S_TRACK_COLOR + 2, "00aaff", 6);
    display_set(S_TRACK_FLAGS + 2, "ca", 2);
    bad += expect("the Mixer page's tracks are known", display_mixer(&view) && view.first == 9 && view.current == 2 &&
                  view.track[2].used && view.track[2].color == 0x00AAFF && !view.track[3].used && strcmp(view.source, "main") == 0);
    display_levels(&view, (const int (*)[2])levels);
    bad += expect("levels are shown", strcmp(texts[S_LEVEL], "10 20") == 0 && !texts[S_LEVEL + 1][0] && strcmp(texts[S_OUT_LEVEL], "5 6") == 0);
    bad += expect("and their places in the mixer", view.track[2].place == 11);
    display_set(S_FIRST_TRACK, "0", 1);
    static const char *const masters[] = {"R1c", "R4", "O1", "O4m", "B1", "B8", "", "c"};
    static const int places[] = {MASTERS + 9, MASTERS + 12, MASTERS + 13, MASTERS + 16, MASTERS + 1, MASTERS + 8, 0, 0};
    int placed = 1;
    for (int i = 0; i < 8; i++) display_set(S_TRACK_FLAGS + (unsigned)i, masters[i], (unsigned)strlen(masters[i]));
    display_mixer(&other);
    for (int i = 0; i < 8; i++) placed = placed && other.track[i].place == places[i];
    bad += expect("returns, outputs and submixes have places of their own", placed && !texts[S_LEVEL][0]);
    for (int i = 0; i < 8; i++) display_set(S_TRACK_FLAGS + (unsigned)i, i == 2 ? "ca" : "", i == 2 ? 2 : 0);
    display_set(S_FIRST_TRACK, "9", 1);
    display_mixer(&view);
    display_levels(&view, (const int (*)[2])levels);
    display_set(S_FIRST_TRACK, "17", 2);
    bad += expect("other tracks: the old levels go away", !texts[S_LEVEL][0] && !texts[S_OUT_LEVEL][0]);
    display_levels(&view, (const int (*)[2])levels);
    bad += expect("levels read for other tracks are dropped", !texts[S_LEVEL][0]);
    display_mixer(&other);
    display_levels(&other, (const int (*)[2])levels);
    display_set(S_PAGE, "track", 5);
    bad += expect("the Track page has meters too, and starts without any", display_mixer(&other) && other.current == 2 && !texts[S_LEVEL][0]);
    display_levels(&other, (const int (*)[2])levels);
    bad += expect("they are shown there", strcmp(texts[S_LEVEL], "10 20") == 0);
    display_set(S_PAGE, "clips", 5);
    bad += expect("so has the clip page", display_mixer(&other) && !texts[S_LEVEL][0]);
    display_set(S_PAGE, "arrange", 7);
    int none = !display_mixer(&other);
    display_set(S_METERS, "arrange", 7);
    display_mixer(&other);
    display_parts(&other, 2, "0ff0");
    bad += expect("the Arrange page gets what lies on the timeline", none && strcmp(texts[S_SONG_PARTS + 2], "0ff0") == 0);
    display_set(S_FIRST_TRACK, "1", 1);
    display_parts(&other, 2, "0ff0");
    bad += expect("but not for other tracks", !texts[S_SONG_PARTS + 2][0]);
    display_set(S_PAGE, "track", 5);
    bad += expect("and other pages do not", !display_mixer(&other));
    display_set(S_METERS, "main", 4);
    display_mixer(&other);
    display_levels(&other, (const int (*)[2])levels);
    display_set(S_METERS, "", 0);
    bad += expect("the MPC shows another page: no meters", !texts[S_LEVEL][0] && !display_mixer(&other));
    set_text(S_LEVEL, "9 9", 3);
    display_disconnect();
    display_connect();
    bad += expect("plugged in again: no levels from before", !texts[S_LEVEL][0]);
    display_set(S_LEVEL, "1 1", 3);
    bad += expect("the script cannot set levels", !texts[S_LEVEL][0]);
    int reached = 1;
    for (unsigned slot = 1; slot < SLOT_COUNT + 9; slot++) {
        display_set(slot, "7", 1);
        if (slot < SLOT_COUNT) reached = reached && (strcmp(texts[slot], "7") == 0) == ((slot < S_LEVEL || slot > S_OUT_LEVEL) && slot != S_COPY && (slot < S_SONG_PARTS || slot >= S_SONG_PARTS + 8));
        if (slot != S_PAGE && slot != S_METERS) display_set(slot, "", 0);
    }
    display_set(S_METERS, "", 0);
    bad += expect("every other text reaches the screens", reached);
    // The copy of the MPC's window.
    static uint32_t lines[SCREEN_H][CANVAS_W];
    display_set(S_WINDOW, "Erase", 5);
    bad += expect("nobody makes copies: the page shows its own", strcmp(texts[S_COPY], "0") == 0 && !display_window());
    display_copies(1);
    bad += expect("no copy on another page", !display_window());
    display_set(S_PAGE, "popup", 5);
    unsigned number = display_window();
    bad += expect("somebody does: a copy is wanted", number && !texts[S_COPY][0]);
    for (int x = 0; x < CANVAS_W; x++) lines[100][x] = 0xFFFFFF;
    display_copy(number, 0, WINDOW_ROWS, lines);
    usleep(120000);
    bad += expect("it reaches the screens", strcmp(texts[S_COPY], "1") == 0 && shown[WINDOW_Y + 100][5] == 0xFFFF && shown[WINDOW_Y + 100][900] == 0xFFFF);
    memset(lines, 0, sizeof lines);
    display_copy(number, 99, 102, lines);
    usleep(120000);
    bad += expect("and so does a change", shown[WINDOW_Y + 100][5] == 0);
    display_copy(number, 0, 0, NULL);
    bad += expect("it can go away again", strcmp(texts[S_COPY], "0") == 0);
    display_set(S_WINDOW, "", 0);
    display_set(S_WINDOW, "Erase", 5);
    unsigned next = display_window();
    display_copy(number, 0, WINDOW_ROWS, lines);
    bad += expect("a window that is opened again gets a new copy, and none from before", next && next != number && !texts[S_COPY][0]);
    display_disconnect();
    display_connect();
    number = next;
    next = display_window();
    bad += expect("plugged in again: a new copy", next && next != number && !texts[S_COPY][0]);
    // What the copy is of: a window, a plugin's page, or one of the MPC's own.
    int at[2], of[4];
    of[0] = display_plugin(at);
    display_set(S_PAGE, "plugin", 6);
    of[1] = display_plugin(at);
    display_set(S_PAGES, "4", 1);
    display_set(S_POINTER, "88 147", 6);
    of[2] = display_plugin(at);
    display_set(S_PAGE, "popup", 5);
    int finger = at[0] == 88 && at[1] == 147;
    of[3] = display_plugin(at);
    bad += expect("the MPC's own pages are told from a plugin's", of[0] == 0 && of[1] == 1 && of[2] == -4 && finger && of[3] == 0 && at[0] == -1);
    display_set(S_PAGES, "", 0);
    display_set(S_POINTER, "", 0);
    display_copies(0);
    bad += expect("if the meters end, so do the copies", strcmp(texts[S_COPY], "0") == 0);
    display_set(S_WINDOW, "", 0);
    display_set(S_PAGE, "mixer", 5);
    unlink("/tmp/s61fx/now.xfx");
    int started = effects_start(), answer = 0;
    queue_sysex("\xF0\x7D" "S61\x07N@@\xF7", 10);
    read_seq(-1);
    for (int i = 0; i < 100 && !answer; i++) { usleep(20000); answer = effects_answer(); }
    bad += expect("the Effects page's commands are carried out and its texts are there", started && answer == EFFECTS_UNREAD && strcmp(texts[S_FX_NAME], " ") == 0);
    display_set(S_PAGE, "qlinks", 6);
    usleep(100000);
    before = transfers;
    int opened = opens;
    fail_next = 1;
    display_set(S_KNOB_NAME, "DRIVE", 5);
    for (int i = 0; i < 100 && transfers < before + 3; i++) usleep(50000);
    usleep(100000);
    bad += expect("after an error everything is sent again", opens == opened + 1 && transfers == before + 3);
    display_set(S_PAGE, "mixer", 5);
    display_set(S_METERS, "main", 4);
    usleep(100000);
    int before_errors = display_mixer(&view);
    fail_next = 5;
    display_set(S_TRACK_NAME + 2, "Keys", 4);
    for (int i = 0; i < 160 && fail_next > 0; i++) usleep(50000);
    usleep(100000);
    bad += expect("no meters once the screens have been given up", before_errors && fail_next == 0 && !display_mixer(&view));
    display_disconnect();
    display_connect();
    usleep(100000);
    bad += expect("plugged in again: meters again", display_mixer(&view));
    display_disconnect();
    before = transfers;
    usleep(100000);
    bad += expect("nothing is sent after giving back", transfers == before && !open_now);
    return bad;
}

// A crash is first offered to the meters; everything else that stops the helper is not.
static int stopped_by(int s) {
    pid_t child = fork();
    if (child == 0) on_stop(s);
    int status = 0;
    waitpid(child, &status, 0);
    return WEXITSTATUS(status);
}

// The options: saved, sent when the script asks for the controls, and none from a damaged file.
static int file_is(const char *want) {
    char now[400] = "";
    FILE *f = fopen(options_path, "r");
    if (!f) return want == NULL;
    size_t n = fread(now, 1, sizeof now - 1, f);
    fclose(f);
    return want && n == strlen(want) && strcmp(now, want) == 0;
}
static int loads(const char *content, int count) {
    FILE *f = fopen(options_path, "w");
    if (!f || fputs(content, f) < 0 || fclose(f) != 0) return 0;
    option_count = 0;
    load_options();
    return option_count == count;
}

// Take the messages, then wait for the thread that writes the file.
static void read_and_save(void) {
    read_seq(-1);
    for (;;) {
        pthread_mutex_lock(&options_lock);
        int done = !options_waiting && !options_busy;
        pthread_mutex_unlock(&options_lock);
        if (done) return;
        usleep(1000);
    }
}
static ino_t file_number(void) {
    struct stat st;
    return stat(options_path, &st) == 0 ? st.st_ino : 0;
}

static int check_options(void) {
    char folder[] = "/tmp/s61optionsXXXXXX", other[PATH_MAX + 8];
    int bad = 0;
    find_options();
    bad += expect("options.txt lies next to the program", strcmp(strrchr(options_path, '/'), "/options.txt") == 0 && option_count == 0);
    if (!mkdtemp(folder)) return 1;
    snprintf(options_path, sizeof options_path, "%s/options.txt", folder);
    sent[0] = 0;
    COMMAND("\x01");
    read_and_save();
    bad += expect("no options are sent before any were saved", strcmp(sent, "cc90=0 ") == 0);
    sent[0] = 0;
    queue_sysex("\xF0\x7D" "S61\x06 !~\x22\xF7", 11);
    read_and_save();
    bad += expect("options are written to the file", file_is("S61 options 1: 0 1 94 2 .\n") && sent[0] == 0);
    option_count = 0;
    load_options();
    COMMAND("\x01");
    read_and_save();
    bad += expect("and sent when the script asks for the controls, after a restart too", strcmp(sent, "cc70=0 cc71=1 cc72=94 cc73=2 cc90=4 ") == 0);
    ino_t before = file_number();
    queue_sysex("\xF0\x7D" "S61\x06 !~\x22\xF7", 11);
    read_and_save();
    bad += expect("the same options are not written again", before != 0 && file_number() == before);

    static const char *const refused[] = {"\xF0\x7D" "S61\x06\xF7", "\xF0\x7D" "S61\x06 \x1F\xF7", "\xF0\x7D" "S61\x06 \x7F\xF7",
                                          "\xF0\x7D" "S61\x06                     \xF7"};
    for (int i = 0; i < 4; i++) queue_sysex(refused[i], (unsigned)strlen(refused[i]));
    read_and_save();
    bad += expect("no values, bad values or too many change nothing", option_count == 4 && file_is("S61 options 1: 0 1 94 2 .\n"));
    queue_sysex("\xF0\x7D" "S61\x06~~~~~~~~~~~~~~~~~~~~\xF7", 27);
    read_and_save();
    option_count = 0;
    load_options();
    bad += expect("twenty values fit", option_count == 20 && options[19] == 94);

    bad += expect("a cut or damaged file counts as none", loads("S61 options 1: 1 2 .\n", 2) && loads("", 0) && loads("S61 options 1: 1 2", 0) &&
                  loads("S61 options 1: 1 2 .", 0) && loads("S61 options 1: 1 99 .\n", 0) && loads("S61 options 1: 1 -2 .\n", 0) &&
                  loads("S61 options 1: 1 x .\n", 0) && loads("S61 options 2: 1 2 .\n", 0) &&
                  loads("S61 options 1: 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 .\n", 0) &&
                  loads("S61 options 1: 99999999999999999999999999 .\n", 0) && loads("S61 options 1: .\n", 0));

    unlink(options_path);
    snprintf(other, sizeof other, "%s.new", options_path);
    bad += expect("no second file is left behind", access(other, F_OK) != 0);
    if (mkdir(options_path, 0755) != 0) return bad + 1;       // a folder in the way: the rename fails
    queue_sysex("\xF0\x7D" "S61\x06!\xF7", 8);
    read_and_save();
    bad += expect("a write that fails leaves nothing behind and the options stay", option_count == 1 && options[0] == 1 && options_failed && access(other, F_OK) != 0);
    rmdir(options_path);
    queue_sysex("\xF0\x7D" "S61\x06!\xF7", 8);
    read_and_save();
    bad += expect("the same options sent again are the next try", !options_failed && file_is("S61 options 1: 1 .\n"));
    unlink(options_path);
    rmdir(folder);
    option_count = 0;
    options_path[0] = 0;
    want_takeover = 0;
    return bad;
}

int main(void) {
    display_start();
    int bad = check_controls();
    bad += expect("a crash goes to the meters first, a request to stop does not",
                  stopped_by(SIGSEGV) == 42 && stopped_by(SIGBUS) == 42 && stopped_by(SIGTERM) == 0 && stopped_by(SIGABRT) == FAULT);
    bad += check_keys();
    bad += check_strip();
    bad += check_options();
    bad += check_replug();
    bad += check_search();
    bad += check_screens();
    printf(bad ? "%d failed\n" : "all passed\n", bad);
    return bad != 0;
}
