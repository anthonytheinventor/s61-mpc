// The whole s61helper for test_usb.py, with only the ALSA sequencer replaced: the MIDI that it sends is printed, and
// the messages it gets come from the standard input, one a line, in hex.
#include "s61helper.c"

int snd_seq_open(snd_seq_t **h, const char *name, int streams, int mode) {
    (void)name; (void)streams; (void)mode;
    *h = (snd_seq_t *)1;
    return 0;
}
int snd_seq_set_client_name(snd_seq_t *h, const char *name) { (void)h; (void)name; return 0; }
int snd_seq_set_client_pool_input(snd_seq_t *h, size_t size) { (void)h; (void)size; return 0; }
int snd_seq_create_simple_port(snd_seq_t *h, const char *name, unsigned caps, unsigned type) {
    (void)h; (void)name; (void)caps; (void)type;
    return 0;
}
int snd_seq_query_next_client(snd_seq_t *h, snd_seq_client_info_t *info) { (void)h; (void)info; return -ENOENT; }
int snd_seq_connect_from(snd_seq_t *h, int mine, int client, int other) { (void)h; (void)mine; (void)client; (void)other; return -1; }
int snd_seq_poll_descriptors_count(snd_seq_t *h, short events) { (void)h; (void)events; return 1; }
int snd_seq_poll_descriptors(snd_seq_t *h, struct pollfd *p, unsigned n, short events) {
    (void)h; (void)n;
    *p = (struct pollfd){.fd = 0, .events = events};
    return 1;
}

int snd_seq_event_output_direct(snd_seq_t *h, snd_seq_event_t *ev) {
    (void)h;
    if (ev->type == SND_SEQ_EVENT_CONTROLLER) printf("cc%u=%d\n", ev->data.control.param, ev->data.control.value);
    else printf("%s%d\n", ev->type == SND_SEQ_EVENT_NOTEON ? "+" : "-", ev->data.note.note);
    fflush(stdout);
    return 0;
}

int snd_seq_event_input(snd_seq_t *h, snd_seq_event_t **out) {
    static snd_seq_event_t ev;
    static unsigned char bytes[300];
    char line[700];
    size_t n = 0;
    unsigned value;
    (void)h;
    struct pollfd p = {.fd = 0, .events = POLLIN};
    if (poll(&p, 1, 0) <= 0) return -EAGAIN;
    for (size_t i = 0; i < sizeof line; i++) {
        if (read(0, line + i, 1) != 1) {
            if (!getenv("S61_ALONE")) _exit(3);               // the test has ended
            usleep(5000);                                     // detached, without messages
            return -EAGAIN;
        }
        if (line[i] == '\n') { line[i] = 0; break; }
    }
    for (char *c = line; n < sizeof bytes && sscanf(c, "%2x", &value) == 1; c += 2) bytes[n++] = (unsigned char)value;
    snd_seq_ev_clear(&ev);
    if (bytes[0] == 0xB0) snd_seq_ev_set_controller(&ev, 0, bytes[1], bytes[2]);
    else snd_seq_ev_set_sysex(&ev, n, bytes);
    *out = &ev;
    return 0;
}
