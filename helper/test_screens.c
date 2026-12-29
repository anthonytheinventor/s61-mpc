// Tests screens.c on a PC. A small model of the keyboard's display unpacks every message, so what
// is checked is what the keyboard would show. Run helper/test.sh.
//   test_screens            the checks
//   test_screens PAGES OUT  draws the pages in the text file PAGES ("slot text" lines, "= name"
//                           ends a page) into OUT/name.ppm
#include "screens.c"
#include "wave.c"
void window_read(uint32_t *to, const uint32_t *from, size_t n) { memcpy(to, from, n * sizeof *to); }

#include <time.h>

static uint16_t picture[SCREEN_H][CANVAS_W], shown[SCREEN_H][CANVAS_W], display[SCREEN_H][CANVAS_W];
static unsigned char message[DISPLAY_MESSAGE_MAX];
static int have_shown, bytes_sent;

// Unpacks one message. Returns 0 if it is malformed.
static int receive(const unsigned char *m, int length) {
    if (length < 28 || m[0] != 0x84 || m[2] > 1 || m[3] != 0x60) return 0;
    int x = m[8] << 8 | m[9], y = m[10] << 8 | m[11], w = m[12] << 8 | m[13], h = m[14] << 8 | m[15];
    if (x != 0 || w != SCREEN_W || h < 1 || y + h > SCREEN_H) return 0;
    int at = 0, pairs = w * h / 2, i = 16;
    while (i + 4 <= length) {
        int code = m[i], count = m[i + 1] << 16 | m[i + 2] << 8 | m[i + 3];
        i += 4;
        if (code == 0x40) return i == length && at == pairs;
        if (code == 3) continue;
        if (code > 2 || at + count > pairs) return 0;
        for (int k = 0; k < count && code != 2; k++) {
            const unsigned char *pair = m + i + (code == 0 ? 4 * k : 0);
            if (pair + 4 > m + length) return 0;
            uint16_t *to = &display[y + (at + k) * 2 / w][m[2] * SCREEN_W + (at + k) * 2 % w];
            to[0] = (uint16_t)(pair[0] << 8 | pair[1]);
            to[1] = (uint16_t)(pair[2] << 8 | pair[3]);
        }
        at += count;
        i += code == 0 ? 4 * count : code == 1 ? 4 : 0;
    }
    return 0;
}

// Draw and send what changed. Returns 0 if the display does not show the picture afterwards.
static int update(void) {
    screens_draw(picture);
    bytes_sent = 0;
    for (int screen = 0; screen < 2; screen++) {
        int n = screens_encode(message, screen, picture, have_shown ? shown : NULL);
        if (n > DISPLAY_MESSAGE_MAX || (n > 0 && !receive(message, n))) return 0;
        bytes_sent += n;
    }
    memcpy(shown, picture, sizeof shown);
    have_shown = 1;
    return memcmp(display, picture, sizeof display) == 0;
}

static void set(int slot, const char *t) { screens_set((unsigned)slot, t, (unsigned)strlen(t)); }

static int draw_file(const char *path, const char *folder) {
    FILE *f = fopen(path, "rb");
    if (!f) return 1;
    char line[300];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == '=') {
            char name[400];
            struct timespec a, b;
            clock_gettime(CLOCK_MONOTONIC, &a);
            int good = update();
            clock_gettime(CLOCK_MONOTONIC, &b);
            printf("%-14s %s, %6d bytes, %.2f ms here\n", line + 2, good ? "ok" : "BAD", bytes_sent,
                   (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6);
            snprintf(name, sizeof name, "%s/%s.ppm", folder, line + 2);
            FILE *o = fopen(name, "wb");
            if (!o) return 1;
            fprintf(o, "P6 %d %d 255\n", CANVAS_W, SCREEN_H);
            for (int y = 0; y < SCREEN_H; y++)
                for (int x = 0; x < CANVAS_W; x++) {
                    int c = display[y][x], r = c >> 11, g = c >> 5 & 63, b5 = c & 31;
                    fputc(r << 3 | r >> 2, o);
                    fputc(g << 2 | g >> 4, o);
                    fputc(b5 << 3 | b5 >> 2, o);
                }
            fclose(o);
        } else if (strncmp(line, "name ", 5) == 0) {      // "name 3 file": the picture of a sequence's name
            static struct name_picture name;
            char *file = strchr(line + 5, ' ');
            FILE *o = file ? fopen(file + 1, "rb") : NULL;
            if (o && fread(&name, sizeof name, 1, o) == 1) screens_name(atoi(line + 5), &name);
            if (o) fclose(o);
        } else if (strcmp(line, "forget") == 0) {
            screens_forget_names();
        } else {
            char *space = strchr(line, ' ');
            if (strncmp(line, "wave ", 5) == 0) {        // "wave FILE", "wave ~FILE" (oscillator) or "wave =FILE" (mono): a picture of the MPC's SAMPLES page
                static struct wave wave;
                static uint32_t rows[WAVE_MPC_H * WAVE_MPC_W];
                static unsigned char rgb[800 * WAVE_MPC_W * 3];
                int kind = line[5] == '~' ? WAVE_OSCILLATOR : line[5] == '=' ? WAVE_MONO : WAVE_SAMPLE, curve = kind != WAVE_SAMPLE;
                FILE *p = fopen(line + 5 + curve, "rb");
                if (!p) { printf("no %s\n", line + 5 + curve); return 1; }
                int head = fscanf(p, "P6 1280 800 255");
                fgetc(p);
                size_t got = fread(rgb, 1, sizeof rgb, p);
                fclose(p);
                for (int i = 0; i < WAVE_MPC_H * WAVE_MPC_W; i++) {
                    const unsigned char *q = rgb + (WAVE_MPC_Y * WAVE_MPC_W + i) * 3;
                    rows[i] = (uint32_t)(q[0] << 16 | q[1] << 8 | q[2]);
                }
                static uint32_t whole[800 * WAVE_MPC_W];
                for (int i = 0; i < 800 * WAVE_MPC_W; i++) whole[i] = (uint32_t)(rgb[3 * i] << 16 | rgb[3 * i + 1] << 8 | rgb[3 * i + 2]);
                struct picture of = {whole, 0, 0};
                int layer = wave_page(&of);
                struct timespec a, b;
                clock_gettime(CLOCK_MONOTONIC, &a);
                int any = wave_read(rows, kind, &wave);
                clock_gettime(CLOCK_MONOTONIC, &b);
                printf("  wave %d page %d %d %d: start %d end %d loop %d head %d, %.2f ms, read %zu\n", head, layer, wave_switches(&of), any, wave.start, wave.end, wave.loop, wave.head,
                       (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6, got);
                screens_wave(any && layer ? &wave : NULL);
                continue;
            }
            if (space) set(atoi(line), space + 1);
        }
    }
    fclose(f);
    return 0;
}

static int expect(const char *name, int ok) {
    printf("%s  %s\n", ok ? "ok  " : "FAIL", name);
    return !ok;
}

static void random_text(int slot) {
    static const char *const samples[] = {"", "Écho: Mute on", "Å: Solo", "0", "1", "2", "5", "7", "128.00", "1 2 03", "12 4 95", "cmsaq", "c", "500", "b250",
        "1000", "-50", "50", "On", "A name that is much too long for its place", "ff0000", "00aaff", "\xE9t\xE9", "9", "1/16T", "Audio",
        "40 96", "96 1", "e808080", "E00aaff", "w00aaff", "Xff0000", "P00ff00Bass", "r00aaffClip", "pff0000Beat", "q5200ffStabs", "off4400Take", "ff00ff 3 Rhodes", "-999999", "x"};
    static const char *const words[] = {"IN", "AUTO", "OFF", "RECORD ARM", "Monitor", "Always on: you hear what you play or sing."};
    static const char *const states[] = {"----", "R---", "ow--", "--t-", "rwt-GRID VIEW", "Owtc", "-w-cBROWSER", "", "R", "---c", "r-tc"};
    static const char *const rows[] = {"0", "1", "2", "3", "4", "5", "6", ""}, *const sends[] = {"", "0 -INF dB", "501 -6.00dB", "1000 0.00dB", "9999 x"};
    static const char *const lists[] = {"", "0", "1", "2", "3", "7", "-1", "presets", "rack", "folder", "none", "AIR Non-Lin Reverb", "44 PRESETS", "10 60"};
    static const char *const shapes[] = {"", "s 0 20 10 40 50 30 37 37 37 3", "a 0 0 0 100 0 0 89 66 0 -1", "e 0 10 0 5 0 0 50 50 50 1",
        "s 999 -5 100 100 1000 100 0 100 999 9", "points 0 3", "choose 151 156", "choose 9999 7", "x", "wave", "list", "drive", "none", "slots", "inserts", "inserts"};
    static const char *const sounds[] = {"wave 5 1", "wave 5 1 250", "wave 5 1 99999", "curve 5 1", "", "2 |AMP|FILTER|PITCH", "so-s----2", "--------1", "SAMPLE|A name that is much too long for its place", "=Remove?", "-TYPE|AHDS", "=SAMPLE PLAYS|One Shot", "A01  Kick", "150 151"};
    static const char *const positions[] = {"", "1 1 00", "12 4 95", "9999 12 88", "1 1 000", "12 4 959", "9999 12 888"};
    static const char *const songs[] = {"", "1 16 16", "1 32 8", "33 64 200", "1 9999 3", "5 1 9", "0 480", "120 121", "-5 2000", "959", "-3", "5000", "0", "aLead", "cBeat 1", "qBeat 2", "-",
        "ffff0000ffff0000ffff0000ffff0000ffff0000", "8000000000000000000000000000000000000001", "xyz"};
    static const char *const views[] = {"48 13 4 2 1 896 0", "0 16 4 1 3 448 1", "0 1 3 4 1 896 2", "30 43 4 8 1 100 0", "-9 999 0 99 1 9999 0", ""};
    static const char *const rolls[] = {"", "000>0B17000@0@o", "100>5O0000>00", "0000_1000001", "zz~~~~~~", "300", "448 56", "12"};
    static const char *const places[] = {"", "1 ucfp 8 92.0", "7 x - -", "12 ucprf 128 119.95", "3 un 1 92.0", "128 xcf - -", "0 u 1 1", "5", "-3 u - -",
        "1 2 4 p 2", "2 128 1 f 0", "3 5 0 - 0", "4 1 9999 pf 9999", "9 0 0 ef 0", "16 300 -5 p 1", "*Rec goes to \x01""02 on track 1", "\x01""22\x01""00\x01zz", "\x01", "400", "-1"};
    static const char *const files[] = {"", "/Drum Loops|", "Kick 01|0.51 s", "A long name of a sa...he end 120 bpm|12345:59", "=No samples in this folder", "0", "3", "9", "-1", "0 7", "40 3000", "2990 3000", "x",
        "Internal storage / .. / Drum Loops"};
    static const char *const strips[] = {"", "1|TRACK|EFFECTS|Q-LINKS 1-8|Q-LINKS 9-16", "4|TRACK|EFFECTS|Q-LINKS 1-8|Q-LINKS 9-16", "2|AMP ENV|FILTER ENV|PITCH ENV|AUX ENV",
        "9|ONE", "0|", "3", "2|A name that is much too long for its place", "1|A|B|C|D|E|F|G|H", "x||y"};
    static const char *const ways[] = {"", "BROWSER|Kits", "PLUG-IN|Settings of effect 1", "SHIFT + PLUG-IN|Q-Link mode", "|No sound", "|", "x", "PLUG-IN|"};
    if (slot == S_STRIP) set(slot, strips[(size_t)rand() % (sizeof strips / sizeof strips[0])]);
    else if (within(slot, S_WAYS, WAYS)) set(slot, ways[(size_t)rand() % (sizeof ways / sizeof ways[0])]);
    else if (within(slot, S_DRIVE, 11)) set(slot, files[(size_t)rand() % (sizeof files / sizeof files[0])]);
    else if (slot == S_INSTRUMENT) set(slot, rand() % 3 ? words[(size_t)rand() % (sizeof words / sizeof words[0])] : "");
    else if (slot >= S_SEQ_CARD && rand() % 8) set(slot, places[(size_t)rand() % (sizeof places / sizeof places[0])]);
    else if (within(slot, S_ROLL_VIEW, ROLL_ALL) && rand() % 4)
        set(slot, slot == S_ROLL_VIEW ? views[(size_t)rand() % (sizeof views / sizeof views[0])] : rolls[(size_t)rand() % (sizeof rolls / sizeof rolls[0])]);
    else if (slot == S_STATUS && rand() % 4) set(slot, states[(size_t)rand() % (sizeof states / sizeof states[0])]);
    else if (slot == S_POSITION) set(slot, positions[(size_t)rand() % (sizeof positions / sizeof positions[0])]);
    else if (within(slot, S_LEGEND, 36) && rand() % 4) set(slot, rand() % 2 ? "QUANTIZE|Timing Correct" : "|");
    else if (slot == S_KNOB_ROW) set(slot, rows[rand() % 8]);
    else if ((slot == S_WINDOW || slot == S_TITLE || slot == S_POPUP || slot == S_HINT + 1 || within(slot, S_CHOICE, 8) || within(slot, S_OPTION, 4)) && rand() % 2)
        set(slot, sounds[(size_t)rand() % (sizeof sounds / sizeof sounds[0])]);
    else if (slot == S_SHAPE) set(slot, shapes[(size_t)rand() % (sizeof shapes / sizeof shapes[0])]);
    else if (within(slot, S_CHOICE, 5) && rand() % 2) set(slot, "32|-100|Pad XY Center Dist|Layer 1 Osc Start Phase");
    else if (within(slot, S_SEND, 4 * COLUMNS)) set(slot, sends[rand() % 5]);
    else if (slot == S_FIRST_TRACK && rand() % 2) set(slot, rand() % 2 ? "0" : "9");
    else if (slot >= S_SONG_SOURCE && rand() % 5) set(slot, songs[(size_t)rand() % (sizeof songs / sizeof songs[0])]);
    else if (slot >= S_FX_NAME && rand() % 2) set(slot, lists[(size_t)rand() % (sizeof lists / sizeof lists[0])]);
    else if (slot >= S_MONITOR && rand() % 2) set(slot, words[(size_t)rand() % (sizeof words / sizeof words[0])]);
    else set(slot, samples[(size_t)rand() % (sizeof samples / sizeof samples[0])]);
}

// A name as the helper takes it off the MPC's screen.
static void a_name(int which, int w, int ink) {
    struct name_picture name;
    memset(&name, 0, sizeof name);
    name.w = w;
    for (int y = 4; y <= NAME_BASE && w > 0; y++)
        for (int x = 0; x < w; x++) if (x % 9 < 3) name.ink[y][x / 2] |= (unsigned char)(x % 2 ? ink : ink << 4);
    screens_name(which, &name);
}

int main(int argc, char **argv) {
    if (argc == 3) return draw_file(argv[1], argv[2]);
    int bad = 0;
    static uint16_t whole[SCREEN_H][CANVAS_W];

    srand(1);
    int good = 1, same = 1;
    for (size_t p = 0; p < sizeof pages / sizeof pages[0]; p++) {
        set(S_PAGE, pages[p].name);
        for (int round = 0; round < 500; round++) {
            for (int n = rand() % 6; n >= 0; n--) random_text(1 + rand() % (SLOT_COUNT - 1));
            if (rand() % 20 == 0) {
                static struct wave any;
                for (int i = 0; i < WAVE_COLUMNS; i++) any.up[i] = (short)(rand() % 1000), any.down[i] = (short)(rand() % 1000 - (rand() & 1) * any.up[i]);
                any.start = rand() % (WAVE_COLUMNS + 1) - 1, any.end = rand() % (WAVE_COLUMNS + 1) - 1, any.head = -1, any.loop = rand() % (WAVE_COLUMNS + 1) - 1;
                screens_wave(rand() % 4 ? &any : NULL);
            }
            if (rand() % 9 == 0) a_name(rand() % 6 ? rand() % 6 : SONG_NAME, rand() % 5 * 60, 15);
            good = good && update();
            if (round % 5) continue;
            screens_redraw_all();                     // the same page, drawn from scratch
            screens_draw(whole);
            if (memcmp(whole, picture, sizeof whole) != 0 && same) {
                same = 0;
                printf("      %s differs after %d rounds\n", pages[p].name, round);
            }
        }
    }
    bad += expect("the display shows every picture that was sent", good);
    bad += expect("drawing only what changed gives the whole page", same);

    // The same for the first empty track, which offers to add one.
    same = 1;
    for (size_t p = 0; p < sizeof pages / sizeof pages[0]; p++) {
        for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
        set(S_PAGE, pages[p].name);
        for (int round = 0; round < 300; round++) {
            int i = rand() % COLUMNS;
            if (rand() % 3) set(S_TRACK_NAME + i, rand() % 2 ? "" : "Kick");
            else if (rand() % 2) set(S_TRACK_FLAGS + i, rand() % 2 ? "cmsa" : "");
            else set(S_LEVEL + i, rand() % 2 ? "40 80" : "");
            screens_draw(picture);
            screens_redraw_all();
            screens_draw(whole);
            same = same && memcmp(whole, picture, sizeof whole) == 0;
        }
    }
    bad += expect("so it does while tracks come and go", same);
    for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
    set(S_PAGE, "mixer");
    set(S_TRACK_NAME, "Kick");
    screens_draw(whole);
    int hint = 0, other = 0;
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < COLUMN - 4; x++) {
            hint += whole[y][COLUMN + 2 + x] != whole[2][COLUMN + 2];
            other += whole[y][2 * COLUMN + 2 + x] != whole[2][2 * COLUMN + 2];
        }
    bad += expect("only the first empty track offers to add one", hint > 60 && other == 0);

    // The rows of the Mixer page: a send that is not marked does not show in the big value, a track
    // without sends, pan or Monitor shows none, and returns have no solo.
    set(S_TRACK_COLOR, "00aaff");
    set(S_TRACK_NAME + 1, "MIDI");
    set(S_FIRST_TRACK, "1");
    set(S_TRACK_PAN, "-20");
    set(S_MONITOR, "AUTO");
    for (int send = 0; send < 4; send++) set(S_SEND + send * COLUMNS, send == 1 ? "501 -6.00dB" : "0 -INF dB");
    static uint16_t rows[KNOB_ROWS][SCREEN_H][CANVAS_W];
    int differ = 1, bare = 1;
    for (int row = 0; row < KNOB_ROWS; row++) {
        char number[12];
        snprintf(number, sizeof number, "%d", row);
        set(S_KNOB_ROW, number);
        good = good && update();
        memcpy(rows[row], picture, sizeof picture);
        for (int before = 0; before < row; before++) differ = differ && memcmp(rows[row], rows[before], sizeof picture) != 0;
        for (int y = 79; row > 0 && y < SCREEN_H; y++)
            for (int x = COLUMN + 4; x < 2 * COLUMN - 4; x++) bare = bare && (row < FIRST_SEND_ROW && y > 104 && y < 214 ? 1 : picture[y][x] == to_565(PAGE));
    }
    bad += expect("every row of the Mixer page looks different", differ);
    bad += expect("a track without pan, Monitor and sends shows none", bare);
    // Each state of Monitor, on both rows that show it, drawn alone.
    static const char *const states[] = {"OFF", "AUTO", "IN", "MERGE", "", "MERGE"};
    int alone = 1, lit = 1;
    for (int row = 0; row <= MONITOR_ROW; row += MONITOR_ROW) {
        set(S_KNOB_ROW, row ? "2" : "0");
        screens_draw(picture);
        for (size_t k = 0; k < sizeof states / sizeof states[0]; k++) {
            set(S_MONITOR, states[k]);
            screens_draw(picture);
            screens_redraw_all();
            screens_draw(whole);
            alone = alone && memcmp(whole, picture, sizeof whole) == 0;
            int y = row ? 243 : MONITOR_Y + 1, heard = strcmp(states[k], "IN") == 0 || strcmp(states[k], "MERGE") == 0;
            lit = lit && (picture[y][28] == to_565(SELECT)) == heard;
        }
    }
    bad += expect("a change of Monitor alone is drawn whole", alone);
    bad += expect("In and Merge are lit, the other states are not", lit);
    int solo_before = picture[65][48] != to_565(PAGE);
    set(S_FIRST_TRACK, "0");
    good = good && update();
    bad += expect("returns have no solo button", good && solo_before && picture[65][48] == to_565(PAGE));

    // The ways on from the Mixer page: PLUG-IN and SHIFT + MIXER, and MAIN on the main output.
    static const struct { const char *page, *type, *status, *flags; int plug_in, other; } onward[] = {
        {"mixer", "Audio", "----", "1c", 1, 1}, {"mixer", "MIDI", "----", "1c", 0, 1}, {"mixer", "Output", "----TRACK MIXER", "O1c", 1, 1},
        {"effects", "Output", "----TRACK MIXER", "", 0, 1}, {"effects", "Output", "----", "", 0, 0}, {"track", "Audio", "----TRACK MIXER", "", 0, 0},
    };
    int shown_ways = 1, main_told = 1;
    static uint16_t again[SCREEN_H][CANVAS_W];
    for (size_t k = 0; k < 2 * sizeof onward / sizeof onward[0]; k++) {
        size_t c = k % (sizeof onward / sizeof onward[0]);
        int finger = k >= sizeof onward / sizeof onward[0], y = finger ? KNOB_Y + 47 : strcmp(onward[c].page, "effects") == 0 ? 45 : 37, keys = 0;
        for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
        set(S_PAGE, onward[c].page);
        set(S_ENCODER, "1");
        set(S_TOUCH, finger ? "1" : "");
        set(S_TRACK_NAME + 4, "Strip");
        screens_draw(picture);
        set(S_TYPE, onward[c].type);
        set(S_STATUS, onward[c].status);
        set(S_FIRST_TRACK, onward[c].flags[0] == 'O' ? "0" : "1");
        set(S_TRACK_FLAGS + 4, onward[c].flags);
        screens_draw(picture);
        screens_redraw_all();
        screens_draw(again);
        for (int x = 486, run = 0; x < 954; x++) {       // the faces of the keys, one row above their letters
            run = picture[y][x] == to_565(FOCUS) ? run + 1 : 0;
            keys += run == 20;
        }
        int masters = onward[c].flags[0] == 'O';
        shown_ways = shown_ways && memcmp(again, picture, sizeof again) == 0 && (keys > 0) == (onward[c].plug_in || onward[c].other) &&
                     (strcmp(onward[c].page, "mixer") != 0 || keys == onward[c].plug_in + 1 + (masters && !finger));
        int letters = 0;
        for (int px = 4 * COLUMN + 42; px < 4 * COLUMN + 80; px++) letters += picture[65][px] == to_565(LABEL);
        if (strcmp(onward[c].page, "mixer") == 0) main_told = main_told && (letters > 0) == masters;
    }
    bad += expect("the Mixer page shows the ways to the effects, the outputs and back", shown_ways);
    bad += expect("the main output is called MAIN", main_told);

    // The Track page: every knob's value shows, moving one draws only its column, and the meter is that of
    // the current track.
    for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
    set(S_PAGE, "track");
    for (int i = 0; i < COLUMNS; i++) set(S_TRACK_NAME + i, "Track");
    set(S_TRACK_FLAGS + 5, "c");
    set(S_COLOR, "00aaff");
    set(S_PRESET_NUMBER, "3");
    static const char *const names[] = {"PRESET", "VOLUME", "PAN", "MONITOR", "SEND 1", "SEND 2", "SEND 3", "SEND 4"};
    static const char *const values[2][8] = {{"003", "0.00dB", "C", "OFF", "0.00dB", "0.00dB", "0.00dB", "0.00dB"},
                                             {"004", "+6.00dB", "+50", "AUTO", "-INF dB", "-INF dB", "-INF dB", "-INF dB"}};
    static const char *const bars[2][8] = {{"", "708", "b500", "", "1000", "1000", "1000", "1000"}, {"", "1000", "b1000", "", "0", "0", "0", "0"}};
    for (int i = 0; i < COLUMNS; i++) set(S_KNOB_NAME + i, names[i]), set(S_KNOB_VALUE + i, values[0][i]), set(S_KNOB_BAR + i, bars[0][i]);
    good = good && update();
    int columns = 1, pictures = 1, complete = 1;
    for (int i = 0; i < COLUMNS; i++) {
        memcpy(whole, picture, sizeof whole);
        set(S_KNOB_VALUE + i, values[1][i]);
        set(S_KNOB_BAR + i, bars[1][i]);
        good = good && update();
        int graphic = 0;
        for (int y = 0; y < SCREEN_H; y++)
            for (int x = 0; x < CANVAS_W; x++)
                if (whole[y][x] != picture[y][x]) {
                    columns = columns && x / COLUMN == i && y >= TRACK_Y;
                    graphic += y < 212;
                }
        pictures = pictures && (graphic > 60 || i == PRESET_KNOB);
        for (int back = 1; back >= 0; back--) {
            memcpy(whole, picture, sizeof whole);
            screens_redraw_all();
            screens_draw(picture);
            complete = complete && memcmp(whole, picture, sizeof whole) == 0;
            set(S_KNOB_BAR + i, bars[!back][i]);
            good = good && update();
        }
    }
    bad += expect("moving it draws all that changes", complete);
    int before_list = picture[111 + 2 * 19 + 2][8] == to_565(SELECT);
    memcpy(whole, picture, sizeof whole);
    set(S_PRESET_LIST + 1, "Glass Bells");
    good = good && update();
    bad += expect("the presets are listed there, the current one marked", before_list && memcmp(whole, picture, sizeof whole) != 0);
    bad += expect("a knob on the Track page changes its own column", columns);
    bad += expect("and the picture there, not only the text", pictures);
    int bar = 0, others = 0;
    for (int i = 0; i < COLUMNS; i++) {
        set(S_LEVEL + i, "90 90");
        good = good && update();
        *(i == 5 ? &bar : &others) += picture[FADER_BOTTOM - 30][COLUMN + 42] == to_565(0x00AAFF);
        set(S_LEVEL + i, "");
    }
    bad += expect("the meter there is the current track's", good && bar == 1 && others == 0);

    // The status line: recording is never pushed out by a message.
    for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
    int kept = 1;
    for (size_t p = 0; p < sizeof status_places / sizeof status_places[0]; p++) {
        const Status *at = status_places + p;
        set(S_PAGE, at->page);
        for (int round = 0; round < 3; round++) {
            set(S_STATUS, round == 2 ? "----" : "RwtcSTEP SEQUENCER");
            set(S_MESSAGE, round == 0 ? "" : "A message that is longer than the place it has");
            screens_draw(picture);
            int red = 0, letters = 0;
            for (int y = at->y - 13; y < at->y + 4; y++)
                for (int x = at->x0; x < at->x1; x++) {
                    red += x > at->x1 - 130 && picture[y][x] == to_565(ACCENT);
                    letters += x < at->x0 + 40 && picture[y][x] == to_565(WHITE);
                }
            kept = kept && (round == 2 ? red == 0 : red > 300) && (round == 0 || letters > 20);
        }
    }
    bad += expect("every page tells of a recording, with a message beside it", kept);

    // The settings of a plugin: one of its pages is marked, or none.
    for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
    set(S_PAGE, "settings");
    for (int i = 0; i < 3; i++) set(S_BUTTON + i, "PAGE");
    int marked = 1;
    for (int now = 0; now < 4; now++) {
        static const char *const tabs[] = {"0", "2", "", "7"};
        set(S_TAB, tabs[now]);
        screens_draw(picture);
        for (int i = 0; i < COLUMNS; i++) marked = marked && (picture[6][i * COLUMN + 60] == to_565(SELECT)) == (now < 2 && i == now * 2);
    }
    bad += expect("the page of a plugin that is shown is marked, and no other", marked);

    // An envelope: where it starts, its highest part, and the level that it holds or ends at.
    static const struct { const char *text; int full, held; } curves[] = {
        {"s 0 50 0 50 50 50 50 50 50 -1", SHAPE_X + 40, SHAPE_X + 100}, {"a 0 50 0 100 0 0 50 50 50 -1", SHAPE_X + 40, 0},
        {"e 0 0 0 50 0 0 50 50 50 -1", SHAPE_X + 300, 0},
    };
    int drawn = 1;
    for (size_t i = 0; i < sizeof curves / sizeof curves[0]; i++) {
        set(S_SHAPE, curves[i].text);
        screens_draw(picture);
        drawn = drawn && picture[SHAPE_Y - 1][curves[i].full] == to_565(ACCENT);
        if (curves[i].held) drawn = drawn && picture[SHAPE_Y + SHAPE_H / 2][curves[i].held] == to_565(ACCENT);
    }
    bad += expect("an envelope reaches its top and holds its level", drawn && bent(370, 37) > 480 && bent(370, 37) < 520 && bent(0, 90) == 0 && bent(1000, 5) == 1000);

    // The encoder: a white frame where it is, none while it works the MPC, and what it does under a finger.
    static const struct { const char *page; int x, y; } frames[] = {
        {"mixer", 2 * COLUMN + 60, STRIP_Y - 1}, {"track", 100, 38}, {"effects", FX_W + 60, TRACK_Y}, {"clips", 700, BODY_Y + CLIP_H - 2},
        {"steps", 50, 39}, {"setup", 200, 74}, {"fxlist", 200, 72}, {"plugins", 200, 72}, {"keygroups", 200, 72}, {"kits", 200, 72}, {"popup", 400, 36},
        {"settings", 3 * COLUMN + 60, KNOB_Y + 1}, {"arrange", 500, RULER_Y - 1}, {"matrix", 200, 72},
    };
    for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
    set(S_TRACK_NAME + 2, "Keys");
    set(S_TRACK_FLAGS + 2, "c");
    set(S_FX_SLOT, "1");
    set(S_ROW, "1");
    set(S_OPTION, "Monitor");
    set(S_FX_LIST, "None");
    set(S_PAD, "3");
    int framed = 1, told = 1, unframed = 1;
    for (size_t p = 0; p < sizeof frames / sizeof frames[0]; p++) {
        int silent = p >= 5 && p <= 9;      // they tell it themselves
        set(S_CHOICE, strcmp(frames[p].page, "matrix") == 0 ? "+ Add a point" : "");
        set(S_CHOICE_PICK, strcmp(frames[p].page, "matrix") == 0 ? "0" : "");
        set(S_PAGE, frames[p].page);
        for (int round = 0; round < 6; round++) {
            int here = round % 2, finger = round / 2 % 2;
            set(S_ENCODER, here ? "1" : "");
            set(S_TOUCH, finger ? "1" : "");
            screens_draw(picture);
            framed = framed && (picture[frames[p].y][frames[p].x] == to_565(WHITE)) == here;
            uint16_t line = picture[jobs_top() + 1][940], tag = picture[jobs_top() + 22][500];
            told = told && (line == tag && line == to_565(here ? WHITE : ACCENT)) == (finger && !(here && silent));
        }
        // A held button has the encoder ("t"): it works the S61, but nothing on the page.
        for (int finger = 0; finger < 2; finger++) {
            set(S_ENCODER, "t");
            set(S_TOUCH, finger ? "1" : "");
            screens_draw(picture);
            unframed = unframed && picture[frames[p].y][frames[p].x] != to_565(WHITE);
            uint16_t line = picture[jobs_top() + 1][940], tag = picture[jobs_top() + 22][500];
            told = told && (line == tag && line == to_565(WHITE)) == finger;
        }
    }
    bad += expect("a white frame shows where the encoder is, and only then", framed);
    bad += expect("no frame while a held button has the encoder", unframed);
    // Setup tells the version, and in red when the helper has another one than the scripts.
    int red[3];
    static const char *const versions[] = {VERSION, "0.0.1", VERSION};
    set(S_PAGE, "setup");
    set(S_ENCODER, "");
    set(S_TOUCH, "");
    for (int v = 0; v < 3; v++) {
        set(S_VERSION, versions[v]);
        screens_draw(picture);
        red[v] = 0;
        for (int y = 0; y < SCREEN_H; y++)
            if (y < KEY_H || y > 240)
                for (int x = 490; x < CANVAS_W; x++) red[v] += picture[y][x] == to_565(ACCENT);
    }
    bad += expect("setup shows when the helper and the scripts differ", red[0] == 0 && red[1] > 60 && red[2] == 0);
    // A track without presets to step through says which buttons lead to its sound, or that there is none.
    static uint16_t plain[SCREEN_H][CANVAS_W];
    set(S_PAGE, "track");
    set(S_ENCODER, "");
    set(S_TOUCH, "");
    set(S_TYPE, "Drum");
    set(S_KNOB_NAME, "");
    set(S_WAYS, "|No sound");
    set(S_WAYS + 1, "|on the MPC");
    screens_redraw_all();
    screens_draw(plain);
    set(S_WAYS, "BROWSER|Presets");
    set(S_WAYS + 1, "PLUG-IN|Settings");
    set(S_TYPE, "Plugin");
    set(S_KNOB_NAME, "PRESET");
    set(S_PRESET_NUMBER, "");
    screens_redraw_all();
    screens_draw(picture);
    int keys = 0, no_keys = 0, words = 0;
    for (int y = 112; y < 220; y++)
        for (int x = 4; x < COLUMN - 4; x++) {
            keys += picture[y][x] == to_565(FOCUS);
            no_keys += plain[y][x] == to_565(FOCUS);
            words += plain[y][x] != to_565(PAGE);
        }
    bad += expect("a track without presets of its own names the buttons that lead to its sound", keys > 800 && no_keys < 40 && words > 150);
    set(S_KNOB_NAME, "");
    set(S_TYPE, "");
    // The MPC's Tempo window shows the tempo where other windows show the position.
    static uint16_t window[SCREEN_H][CANVAS_W];
    set(S_PAGE, "popup");
    set(S_POPUP, "ERASE");
    set(S_POSITION, "");
    set(S_TEMPO, "128.00");
    screens_redraw_all();
    screens_draw(window);
    set(S_POPUP, "TEMPO");
    screens_redraw_all();
    screens_draw(picture);
    set(S_TEMPO, "128.50");
    screens_draw(picture);
    screens_redraw_all();
    screens_draw(plain);
    int digits = 0, elsewhere = 0;
    for (int y = 110; y < 170; y++)
        for (int x = 600; x < 900; x++) {
            digits += picture[y][x] != to_565(PANEL);
            elsewhere += window[y][x] != to_565(PANEL);
        }
    bad += expect("the Tempo window shows the tempo, also after it changed", digits > 600 && elsewhere == 0 && memcmp(plain, picture, sizeof plain) == 0);
    set(S_POPUP, "");
    set(S_TEMPO, "");

    // The fields of the Track page and of the Timing Correct window: one frame, where the encoder is.
    static const struct { const char *page; int count, at[5][2]; } fields[] = {
        {"track", 3, {{100, 38}, {250, 38}, {390, 38}}}, {"popup", 5, {{200, 105}, {430, 105}, {830, 81}, {550, 134}, {780, 134}}},
    };
    int one = 1;
    set(S_TYPE, "Plugin");
    set(S_TOUCH, "");
    set(S_ENCODER, "1");
    for (size_t p = 0; p < 2; p++) {
        set(S_PAGE, fields[p].page);
        set(S_CORRECT, p == 1 ? "1/16" : "");
        for (int now = 0; now < fields[p].count; now++) {
            char number[12];
            snprintf(number, sizeof number, "%d", now);
            set(S_FIELD, number);
            screens_draw(picture);
            for (int i = 0; i < fields[p].count; i++) one = one && (picture[fields[p].at[i][1]][fields[p].at[i][0]] == to_565(WHITE)) == (i == now);
        }
    }
    set(S_CORRECT, "");
    set(S_FIELD, "");
    bad += expect("one field at a time has the frame", one);

    // A track that can have a kit says so, in the field that opens the list.
    static const char *const kinds[] = {"Audio", "Drum", "Keygroup", "Plugin"};
    int asks = 1;
    set(S_PAGE, "track");
    set(S_PRESET, "");
    for (int i = 0; i < 4; i++) {
        int letters = 0;
        set(S_TYPE, kinds[i]);
        screens_draw(picture);
        for (int y = 44; y < 98; y++)
            for (int x = 316; x < 470; x++) letters += picture[y][x] == to_565(LABEL);
        asks = asks && (letters > 20) == (i > 0);
    }
    bad += expect("drum, keygroup and plugin tracks have a third field", asks);

    // The questions: the marked choice has the frame.
    int asked = 1;
    for (int p = 0; p < 4; p++) {
        set(S_PAGE, p == 0 ? "types" : p == 1 ? "remove" : p == 2 ? "tracks" : "tools");
        for (int i = 0; i < 2; i++) set(S_CHOICE + i, "Choice");
        for (int now = 0; now < 2; now++) {
            set(S_CHOICE_PICK, now == 0 ? "0" : "1");
            screens_draw(picture);
            for (int i = 0; i < 2; i++) asked = asked && (picture[72 + i * 28][200] == to_565(WHITE)) == (i == now);
        }
    }
    bad += expect("a question frames the marked answer", asked);

    // The list of tracks: the color, and what is set, each only where it is so.
    int rows_right = 1;
    set(S_PAGE, "tracks");
    set(S_CHOICE, "12ab34Pmsac|1  Bass");
    set(S_CHOICE + 1, "12ab34D|2  Kit");
    screens_draw(picture);
    for (int i = 0; i < 2; i++) {
        rows_right = rows_right && picture[72 + i * 28 + 12][13] == to_565(0x12AB34);
        rows_right = rows_right && (picture[72 + i * 28 + 6][345] == to_565(MUTE)) == (i == 0) && (picture[72 + i * 28 + 6][364] == to_565(SOLO)) == (i == 0);
        int dot = 0, clips = 0;
        for (int y = 72 + i * 28; y < 99 + i * 28; y++)
            for (int x = 380; x < 425; x++) dot += picture[y][x] == to_565(ACCENT), clips += picture[y][x] == to_565(QUEUE);
        rows_right = rows_right && (dot > 20) == (i == 0) && (clips > 10) == (i == 0);
    }
    bad += expect("the list of tracks tells mute, solo, arm and clip", rows_right);
    // The encoder to the right names the marked track. The lines after the tracks have no sound to tell of.
    int right_names = 1;
    set(S_BUTTON, "SELECT");
    for (int track = 1; track >= 0; track--) {
        set(S_OPTION, track ? "SOUND" : "");
        screens_draw(picture);
        int ink = 0;
        for (int y = 250; y < 262; y++)
            for (int x = 496 + 3 * 113; x < 496 + 4 * 113; x++) ink += picture[y][x] == to_565(DISABLED);
        right_names = right_names && (ink > 20) == track;
    }
    set(S_BUTTON, "");
    bad += expect("and that right names a track, on the lines of tracks only", right_names);

    // A name by letters: one letter has the frame, and moves with its row and place.
    int spelled = 1;
    set(S_PAGE, "letters");
    set(S_OPTION, "Night Dri");
    set(S_CHOICE, "ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    set(S_CHOICE + 1, "abcdefghijklmnopqrstuvwxyz");
    set(S_CHOICE + 2, "0123456789-&+#/.,()'!?");
    for (int row = 0; row < 3; row++) {
        set(S_CHOICE_NOW, row == 0 ? "0" : row == 1 ? "1" : "2");
        for (int at = 0; at < 26; at += 21) {
            set(S_CHOICE_PICK, at ? "21" : "0");
            screens_draw(picture);
            for (int r = 0; r < 3; r++)
                for (int a = 0; a < 26; a += 21) spelled = spelled && (picture[116 + r * 38 + 5][15 + a * 17] == to_565(0xCCD0E5) || picture[116 + r * 38 + 5][15 + a * 17] == to_565(SELECT)) == (r == row && a == at);
        }
    }
    bad += expect("a name by letters frames the letter", spelled);
    set(S_OPTION, "");
    set(S_CHOICE_NOW, "");
    int told_right = 1;
    set(S_ENCODER, "");
    for (int finger = 1; finger >= 0; finger--) {
        static uint16_t fresh[SCREEN_H][CANVAS_W];
        set(S_TOUCH, finger ? "1" : "");
        screens_draw(picture);
        screens_redraw_all();
        screens_draw(fresh);
        told_right = told_right && memcmp(fresh, picture, sizeof fresh) == 0;
    }
    bad += expect("and tells of the MPC while Shift is held", told_right);
    bad += expect("under a finger the screens tell what it works", told);

    // The Notes page: notes where they belong, the marked one framed, and a playhead that leaves nothing behind.
    for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
    set(S_PAGE, "notes");
    set(S_ENCODER, "1");
    set(S_ROLL_VIEW, "60 13 4 2 1 448 0");                          // C3 to C4, two bars, the clip ends after one
    set(S_ROLL_ITEM, "000>0O" "1@0>5o");                          // C3 at 0, 14 wide; F3 at 64 + 16, marked
    screens_draw(picture);
    int low = ROLL_Y + 12 * 10 + 5, high = ROLL_Y + 7 * 10;
    int right = picture[low][ROLL_X + 5] == to_565(velocity_color(127)) && picture[low][ROLL_X + 20] != picture[low][ROLL_X + 5] &&
        picture[high][ROLL_X + 85] == to_565(WHITE) && picture[high + 5][ROLL_X + 85] == to_565(velocity_color(127));
    static uint16_t without[SCREEN_H][CANVAS_W];
    memcpy(without, picture, sizeof without);
    set(S_ROLL_HEAD, "300");
    screens_draw(picture);
    right = right && picture[100][ROLL_X + 300] == to_565(PLAYHEAD);
    set(S_ROLL_HEAD, "304");
    screens_draw(picture);
    right = right && picture[100][ROLL_X + 300] == without[100][ROLL_X + 300];
    set(S_ROLL_HEAD, "");
    screens_draw(picture);
    bad += expect("notes are where they belong, and the playhead passes", right && memcmp(picture, without, sizeof without) == 0);

    // The arrangement: parts, loop and playhead are where the script says, and a clip in place of the
    // arrangement takes the encoder's frame to the way back.
    for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
    set(S_PAGE, "arrange");
    set(S_TRACK_NAME, "Drums");
    set(S_TRACK_COLOR, "00aaff");
    set(S_SONG_VIEW, "1 16 12");
    set(S_SONG_PARTS, "4000000000000000000000000000000000000000");
    set(S_SONG_LOOP, "240 480");
    set(S_LOOP, "1");
    set(S_ENCODER, "1");
    good = good && update();
    int part = picture[LANES_Y + 4][8] == to_565(0x00AAFF) && picture[LANES_Y + 4][3] != to_565(0x00AAFF) && picture[LANES_Y + 4][14] != to_565(0x00AAFF);
    bad += expect("a part of the song is where it was recorded", part);
    bad += expect("bars after the end of the song are dark", picture[LANES_Y + 4][719] != 0 && picture[LANES_Y + 4][725] == 0);
    bad += expect("the loop spans its bars", picture[RULER_Y + 1][241] == to_565(STEP_ON) && picture[RULER_Y + 1][478] == to_565(STEP_ON) && picture[RULER_Y + 1][482] != to_565(STEP_ON));
    int most_head = 0, at_head = 1;
    for (int x = 0; x < CANVAS_W; x += 7) {
        char place[12];
        snprintf(place, sizeof place, "%d", x);
        set(S_SONG_HEAD, place);
        good = good && update();
        if (bytes_sent > most_head) most_head = bytes_sent;
        at_head = at_head && picture[LANES_Y + 30][x] == to_565(PLAYHEAD);
    }
    printf("      the playhead moves: at most %d bytes\n", most_head);
    bad += expect("the playhead runs along the song and sends little", good && at_head && most_head < 12000);
    int around = picture[RULER_Y - 1][500] == to_565(WHITE);
    set(S_SONG_SOURCE, "cBeat 1");
    set(S_SONG_AWAY, "1");
    good = good && update();
    bad += expect("a clip that plays over the arrangement shows, with the way back", good && around && picture[RULER_Y - 1][500] != to_565(WHITE) &&
                  picture[SONG_Y + 2][300] == to_565(WHITE) && picture[SOURCE_Y + 2][110] == to_565(QUEUE));

    // Meters: moving all of them sends little, so that they can run beside everything else.
    for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
    set(S_PAGE, "mixer");
    for (int i = 0; i < 8; i++) {
        set(S_TRACK_NAME + i, "Track");
        set(S_TRACK_COLOR + i, "00aaff");
        set(S_TRACK_LEVEL + i, "708");
    }
    good = good && update();
    int most = 0, most_drawn = 0;
    for (int round = 0; round < 200; round++) {
        for (int i = 0; i < 9; i++) {
            char levels[24];
            snprintf(levels, sizeof levels, "%d %d", rand() % (METER_H + 1), rand() % (METER_H + 1));
            set(S_LEVEL + i, levels);
        }
        int drawn = 0;
        for (int i = 0; i < dirty_count; i++) drawn += (dirty[i].x1 - dirty[i].x0) * (dirty[i].y1 - dirty[i].y0);
        if (drawn > most_drawn) most_drawn = drawn;
        good = good && update();
        if (bytes_sent > most) most = bytes_sent;
    }
    printf("      9 meters moving at once: at most %d bytes of %d, %d pixels drawn\n", most, 2 * SCREEN_W * SCREEN_H * 2, most_drawn);
    bad += expect("moving meters send under 5 % of a picture", good && most < 2 * SCREEN_W * SCREEN_H * 2 / 20);
    set(S_LEVEL, "96 0");
    update();
    bad += expect("a meter reaches the top of the scale, a silent one stays at the bottom",
                  picture[FADER_BOTTOM - METER_H + 1][40] == to_565(0x00AAFF) && picture[FADER_BOTTOM - 1][60] == to_565(0x00AAFF) &&
                  picture[FADER_BOTTOM - 2][60] != to_565(0x00AAFF));

    // The copy of the MPC's window. The rows that changed are drawn, and nothing over them but what counts.
    static uint32_t copy[SCREEN_H][CANVAS_W];
    for (int y = 0; y < WINDOW_ROWS; y++)
        for (int x = 0; x < CANVAS_W; x++) copy[y][x] = (uint32_t)(y < 22 ? 0x101010 : (x / 9 * 40 % 256) << 16 | (y / 7 * 30 % 256) << 8 | 0x40);
    for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
    set(S_PAGE, "popup");
    set(S_BUTTON + 3, "CLOSE");
    set(S_POPUP, "ERASE");
    set(S_NAME, "Bass");
    set(S_COPY, "0");
    set(S_WINDOW, "Erase");
    good = good && update();
    memcpy(whole, picture, sizeof whole);
    set(S_WINDOW, "");
    good = good && update();
    bad += expect("without a copy the page is as it was before there were any", memcmp(whole, picture, sizeof whole) == 0);
    set(S_WINDOW, "Erase");
    set(S_COPY, "");
    good = good && update();
    bad += expect("the title is there before the copy is", memcmp(whole, picture, sizeof whole) != 0);
    screens_window(0, WINDOW_ROWS, copy);
    set(S_COPY, "1");
    good = good && update();
    int as_copied = 1;
    for (int y = 0; y < WINDOW_ROWS; y++)
        for (int x = 0; x < CANVAS_W; x++) as_copied = as_copied && picture[WINDOW_Y + y][x] == to_565(copy[y][x]);
    bad += expect("the copy fills both screens under the captions", as_copied);
    good = good && update() && bytes_sent == 0;
    for (int x = 100; x < 300; x++) copy[90][x] = 0xFFFFFF;
    screens_window(88, 94, copy);
    good = good && update();
    bad += expect("a changed row costs little", bytes_sent > 0 && bytes_sent < 200 && picture[WINDOW_Y + 90][200] == 0xFFFF);
    set(S_POSITION, "5 1 00");
    good = good && update();
    bad += expect("the song position does not disturb it", bytes_sent == 0);
    memcpy(whole, picture, sizeof whole);
    set(S_KNOB_NAME + 1, "PAN");
    set(S_FOCUS, "1");
    good = good && update();
    int knobs_there = memcmp(whole, picture, sizeof whole) != 0 && memcmp(whole, picture, KNOB_Y * sizeof whole[0]) == 0;
    set(S_FOCUS, "");
    good = good && update();
    bad += expect("a finger on a knob shows the knobs, and then the copy is back", knobs_there && memcmp(whole, picture, sizeof whole) == 0);
    set(S_STATUS, "R---");
    good = good && update();
    bad += expect("recording shows beside the title", memcmp(whole, picture, sizeof whole) != 0 && memcmp(whole[60], picture[60], (SCREEN_H - 60) * sizeof whole[0]) == 0);
    set(S_STATUS, "");

    // The copy of a plugin's page has rows for the places above F1-F6, too.
    static uint32_t plugin[SCREEN_H][CANVAS_W];
    for (int y = 0; y < SCREEN_H; y++)
        for (int x = 0; x < CANVAS_W; x++) plugin[y][x] = (uint32_t)(x / 5 * 24 % 256) << 16 | (uint32_t)(y / 3 * 40 % 256) << 8;
    set(S_BUTTON + 3, "TAB 4");
    set(S_BUTTON + 7, "TOUCH");
    set(S_WINDOW, "plugin");
    set(S_COPY, "0");
    set(S_PAGE, "plugin");
    good = good && update();
    memcpy(whole, picture, sizeof whole);
    screens_window(0, SCREEN_H, plugin);
    set(S_COPY, "1");
    good = good && update();
    as_copied = memcmp(whole, picture, sizeof whole) != 0;
    for (int y = 0; y < SCREEN_H; y++)
        for (int x = 0; x < (y < WINDOW_Y ? 6 * COLUMN : CANVAS_W); x++) as_copied = as_copied && picture[y][x] == to_565(plugin[y < WINDOW_Y ? WINDOW_ROWS + y : y - WINDOW_Y][x]);
    bad += expect("a plugin's page fills both screens, its tabs above F1-F6", as_copied);
    for (int x = 0; x < CANVAS_W; x++) plugin[WINDOW_ROWS + 20][x] = plugin[100][x] = 0xFFFFFF;
    screens_window(WINDOW_ROWS + 18, WINDOW_ROWS + 22, plugin);
    good = good && update();
    bad += expect("a tab that changes is drawn alone", bytes_sent > 0 && picture[20][100] == 0xFFFF && picture[20][6 * COLUMN + 5] != 0xFFFF && picture[WINDOW_Y + 100][100] != 0xFFFF);
    screens_window(100, WINDOW_ROWS + 22, plugin);
    good = good && update();
    memcpy(whole, picture, sizeof whole);
    screens_redraw_all();
    good = good && update();
    bad += expect("rows of both come over at once", picture[WINDOW_Y + 100][100] == 0xFFFF && memcmp(whole, picture, sizeof whole) == 0);
    set(S_MESSAGE, "Q-Links 9-16");
    set(S_STATUS, "R---");
    good = good && update();
    told = memcmp(whole[SCREEN_H - 24], picture[SCREEN_H - 24], 24 * sizeof whole[0]) != 0 && memcmp(whole[10], picture[10], sizeof whole[0]) != 0;
    set(S_MESSAGE, "");
    set(S_STATUS, "");
    good = good && update();
    bad += expect("what a button did and recording show over it, and go away again", told && memcmp(whole, picture, sizeof whole) == 0);

    // One of the MPC's own pages: the same, but a button of the MPC's page can have its place above F1-F6.
    set(S_BUTTON + 3, "");
    set(S_PAGES, "2");
    good = good && update();
    int alike_first = memcmp(whole, picture, sizeof whole) == 0;
    set(S_BUTTON + 5, "ARM");
    good = good && update();
    int own = 0, not_there = 0;
    for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < CANVAS_W; x++) {
        int differs = picture[y][x] != whole[y][x];
        if (y < WINDOW_Y && x / COLUMN == 5) own += differs; else not_there += differs;
    }
    bad += expect("a page of the MPC's looks like a plugin's, with a button of its own if there is one", alike_first && own > 500 && not_there == 0);
    set(S_BUTTON + 5, "");
    set(S_PAGES, "");

    {
    // The clip page: where a take goes, what waits and what records can be told apart, and the meters.
    for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
    set(S_PAGE, "clips");
    set(S_ROW, "1");
    static const char *const cells[] = {"e00aaff", "E00aaff", "w00aaff", "X00aaff", "p00aaffBass", "P00aaffBass", "", "r00aaffBass"};
    for (int i = 0; i < COLUMNS; i++) {
        set(S_TRACK_NAME + i, "Track");
        set(S_CLIP + COLUMNS + i, cells[i]);
    }
    set(S_CLIP, "e00aaff");
    set(S_LEVEL, "96 48");
    good = good && update();
    int y = BODY_Y + CLIP_H, marked = 1, letters = 0, plus[2] = {0, 0};
    for (int i = 0; i < COLUMNS; i++) marked = marked && (picture[y + 11][i * COLUMN + 2] == to_565(WHITE)) == (i == 1 || i == 3 || i == 5);
    bad += expect("a white edge marks the selected slot, and only that", marked);
    bad += expect("a recording is red, a waiting slot has a red frame, a playing clip keeps its color",
                  picture[y + 20][3 * COLUMN + 60] == to_565(ACCENT) && picture[y + 20][2 * COLUMN + 60] == to_565(ACCENT) &&
                  picture[y + 18][2 * COLUMN + 115] != to_565(ACCENT) && picture[y + 20][4 * COLUMN + 60] == to_565(0x00AAFF));
    for (int row = 0; row < 2; row++)
        for (int dy = 2; dy < 20; dy++)
            for (int x = 50; x < 72; x++) plus[row] += picture[BODY_Y + row * CLIP_H + dy][x] != to_565(PAGE);
    bad += expect("an empty slot shows a plus in the outlined row alone", plus[0] == 0 && plus[1] > 10);
    bad += expect("a meter runs along each track button", picture[30][118] == to_565(PLAY) && picture[32][55] == to_565(PLAY) &&
                  picture[32][65] == to_565(BLACK) && picture[30][COLUMN + 60] == to_565(PANEL));
    for (int i = 0; i < 2; i++) {
        set(S_TARGET, i == 0 ? "Bass, row 2" : "");
        good = good && update();
        letters = 0;
        for (int dy = 183; dy < 203; dy++)
            for (int x = 98; x < 478; x++) letters += picture[dy][x] != to_565(HEADER);
        good = good && (letters > 100) == (i == 0);
    }
    bad += expect("the page tells where a take goes", good);
    }

    {
    // The waveform read from the MPC's screen: two channels, the markers with their squares, and where it plays.
    static uint32_t rows[WAVE_MPC_H * WAVE_MPC_W];
    static struct wave wave;
    for (int mono = 0; mono < 2; mono++) {
        for (int i = 0; i < WAVE_MPC_H * WAVE_MPC_W; i++) {
            int x = i % WAVE_MPC_W, y = i / WAVE_MPC_W - (WAVE_SAMPLE_Y - WAVE_MPC_Y), middle = mono ? 111 : y < 111 ? 55 : 167, tall = mono ? 80 : 40;
            int inside = x >= 320 && x <= 960;
            rows[i] = inside ? 0x222222 : 0x171717;
            if (abs(y - middle) <= tall && x % 100 < 50) rows[i] = inside ? 0xFF0000 : 0x400000;
            if (x >= 320 && x < 372 && y >= 17 && y < 69) rows[i] = 0x299B56;
            if (x > 908 && x <= 960 && y >= 153 && y < 205) rows[i] = 0x9E163A;
            if (x == 320) rows[i] = 0x2DD06C;
            if (x == 960) rows[i] = 0xD31145;
            if (x == 640) rows[i] = 0xFFFFFF;
            if (x >= 480 && x < 532 && y >= 85 && y < 137) rows[i] = 0x3086BC;
            if (x == 480) rows[i] = 0x2B698F;
            if (x >= 480 && x < 960 && y >= 2 && y < 6) rows[i] = 0x36B2FF;
            if (x >= 480 && x < 960 && y == 6) rows[i] = 0x254051;       // its edge is blended
            if (y == 111 && !mono) rows[i] = 0;
        }
        int found = wave_read(rows, WAVE_SAMPLE, &wave), wrong = 0;
        for (int i = 1; i < WAVE_COLUMNS - 1; i++) {
            int from = i * WAVE_MPC_W / WAVE_COLUMNS, to = (i + 1) * WAVE_MPC_W / WAVE_COLUMNS, loud = 0, quiet = 0;
            for (int x = from; x <= to; x++) loud += x % 100 < 50, quiet += x % 100 >= 50;
            if (loud && quiet) continue;
            wrong += loud ? abs(wave.up[i] - (mono ? 720 : 727)) > 25 && abs(wave.down[i] - (mono ? 720 : 727)) > 25 : wave.up[i] > 0 || wave.down[i] > 0;
        }
        bad += expect(mono ? "a waveform of one channel is read" : "a waveform of two channels is read", found && wrong == 0);
        bad += expect("with its start, its end, its loop and where it plays", wave.loop == 480 * WAVE_COLUMNS / WAVE_MPC_W && wave.start == 320 * WAVE_COLUMNS / WAVE_MPC_W && wave.end == 960 * WAVE_COLUMNS / WAVE_MPC_W && wave.head == 640 * WAVE_COLUMNS / WAVE_MPC_W);
    }
    for (int i = 0; i < WAVE_MPC_H * WAVE_MPC_W; i++) rows[i] = 0x222222;
    bad += expect("nothing is read from an empty page", !wave_read(rows, 0, &wave) && wave.start < 0 && wave.end < 0);
    }
    // Sequences and the song: a name from the MPC's screen stands on the card and in a line, and no longer than there
    // is room; the frame follows the encoder; and an empty sequence has no name.
    {
        for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
        a_name(0, 90, 15);
        a_name(1, 200, 15);
        set(S_PAGE, "sequences");
        set(S_ENCODER, "1");
        set(S_SEQ_CARD, "1 uc 8 92.0");
        set(S_SEQ_CARD + 1, "2 uf - -");
        set(S_SEQ_CARD + 2, "3 x - -");
        set(S_SEQ_SAY, "Go to \x01""00 now");
        screens_draw(picture);
        int ink[4] = {0}, over = 0, line = 0;
        for (int y = 42; y < 56; y++)
            for (int x = 0; x < 4 * COLUMN; x++) ink[x / COLUMN] += picture[y][x] == to_565(WHITE) && x % COLUMN > 5 && x % COLUMN < 115;
        for (int y = 42; y < 56; y++) for (int x = 115; x < 118; x++) over += picture[y][COLUMN + x] == to_565(WHITE);
        for (int y = SAY_Y; y < SAY_Y + 24; y++) for (int x = 8; x < 300; x++) line += picture[y][x] == to_565(WHITE);
        bad += expect("a sequence shows its name, and one that is empty has none", ink[0] > 300 && ink[1] > 300 && ink[2] == 0 && ink[3] == 0 && !over && line > 300);
        bad += expect("the frame is on the encoder's sequence", picture[60][COLUMN + 1] == to_565(WHITE) && picture[60][1] != to_565(WHITE));
        set(S_PAGE, "song");
        set(S_SEQ_STEP, "1 1 2 p 1");
        set(S_SEQ_STEP + 1, "2 2 0 f 0");
        set(S_SEQ_STEP + 2, "3 0 0 e 0");
        set(S_SEQ_PROGRESS, "500");
        screens_draw(picture);
        int y = STEPS_Y + 48;
        bad += expect("a step shows how far it is, and the frame", picture[y][20] == to_565(PLAY) && picture[y][100] == to_565(HEADER) &&
                      picture[STEPS_Y + 20][COLUMN + 1] == to_565(WHITE) && picture[STEPS_Y + 20][3 * COLUMN + 60] == to_565(VOID_FACE));
    }

    // What the usability review asked for.
    {
        for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
        static struct name_picture named;
        named.w = 78;
        memset(named.ink, 0xFF, sizeof named.ink);
        screens_name(1, &named);
        set(S_PAGE, "song");
        set(S_SEQ_CARD + 1, "2 u 4 120");
        screens_draw(picture);
        int without = 0, with = 0;
        for (int x = COLUMN + 20; x < 2 * COLUMN - 4; x++) without += picture[16][x] == to_565(WHITE);
        named.w = 40;
        screens_name(1, &named);
        screens_draw(picture);
        for (int x = COLUMN + 20; x < 2 * COLUMN - 4; x++) with += picture[16][x] == to_565(WHITE);
        bad += expect("a long name of a sequence goes without its number, and is whole", without >= 78 && with >= 40 && with < 60);

        for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
        set(S_PAGE, "qlinks");
        set(S_KNOB_NAME, "SEQUENCE LOOP START POINT");
        set(S_KNOB_NAME + 1, "PAN");
        set(S_KNOB_VALUE, "1");
        const Status *at = status_place();
        int ink[4] = {0};
        for (int k = 0; k < 4; k++) {
            set(S_FOCUS, k == 1 ? "0" : k == 2 ? "1" : k == 3 ? "0" : "");
            if (k == 3) set(S_MESSAGE, "Undo");
            good = good && update();
            for (int y = at->y - 13; y < at->y + 4; y++) for (int x = at->x0; x < at->x1; x++) ink[k] += picture[y][x] == to_565(WHITE);
        }
        bad += expect("a finger on a knob tells its full name if that was cut", good && ink[0] == 0 && ink[1] > 200 && ink[2] == 0 && ink[3] > 0 && ink[3] < ink[1]);

        for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
        int tags = 1;
        for (size_t p = 0; p < sizeof status_places / sizeof status_places[0]; p++) {
            at = status_places + p;
            set(S_PAGE, at->page);
            for (int k = 0; k < 2; k++) {
                set(S_STATUS, k ? "---c" : "----");
                good = good && update();
                int yellow = 0;
                for (int y = at->y - 13; y < at->y + 4; y++) for (int x = at->x0; x < at->x1; x++) yellow += picture[y][x] == to_565(QUEUE);
                tags = tags && (k ? yellow > 60 : yellow == 0);
            }
        }
        bad += expect("every page tells when Rec goes into a clip", good && tags);

        // The strip of page names.
        static const char *const knob_pages[] = {"track", "effects", "qlinks"};
        int shown_there = 1, covered = 1, red_tag = 1, whole_strip = 1;
        for (int p = 0; p < 3; p++) {
            for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
            set(S_PAGE, knob_pages[p]);
            at = status_place();
            int line[3] = {0}, tag = 0;
            for (int k = 0; k < 3; k++) {
                set(S_STATUS, k == 2 ? "Rw-cSAMPLE EDIT" : "----");
                set(S_STRIP, "4|TRACK|EFFECTS|Q-LINKS 1-8|Q-LINKS 9-16");
                set(S_MESSAGE, k == 1 ? "Undo: 1 step back" : "");
                good = good && update();
                for (int x = at->x0; x < at->x1; x++) line[k] += picture[at->y + 7][x] == to_565(ACCENT);
                if (k == 2) for (int x = at->x0; x < at->x1; x++) tag += picture[at->y - 12][x] == to_565(ACCENT);
            }
            shown_there = shown_there && line[0] == width(F_KEY, "Q-LINKS 9-16");
            covered = covered && line[1] == 0;
            whole_strip = whole_strip && line[2] == line[0];
            red_tag = red_tag && tag > 50;
        }
        bad += expect("each knob page has the names of all, the one shown over a line", good && shown_there);
        bad += expect("a message covers them, with their line", covered);
        bad += expect("a take, Write and TO CLIP fit beside all names", whole_strip && red_tag);

        for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
        set(S_PAGE, "qlinks");
        int gray[3] = {0};
        for (int k = 0; k < 3; k++) {
            set(S_OTHER_NAME + 7, k == 1 ? "X" : "");
            good = good && update();
            for (int y = 156; y < 178; y++) for (int x = 4; x < SCREEN_W; x++) gray[k] += picture[y][x] == to_565(MID);
        }
        bad += expect("a page without any Q-Link says so, until there is one", good && gray[0] > 100 && gray[1] == 0 && gray[2] == gray[0]);
        set(S_PAGE, "sequences");
        set(S_KNOB_NAME, "BARS");
        set(S_KNOB_VALUE, "4");
        good = good && update();
        int now = 0, later = 0;
        for (int y = 245; y < 264; y++) for (int x = 20; x < 100; x++) now += picture[y][x] == to_565(WHITE);
        set(S_KNOB_VALUE, "\0034");
        good = good && update();
        for (int y = 245; y < 264; y++) for (int x = 20; x < 100; x++) later += picture[y][x] == to_565(WHITE);
        bad += expect("a value that is not set yet is gray", good && now > 10 && later == 0);
    }

    // Pictures that are hard to pack.
    for (int kind = 0; kind < 4; kind++) {
        for (int y = 0; y < SCREEN_H; y++)
            for (int x = 0; x < CANVAS_W; x++)
                picture[y][x] = (uint16_t)(kind == 0 ? rand() : kind == 1 ? x % 4 < 2 : kind == 2 ? (x / 2 % 3 == 0) * rand() : 7);
        for (int again = 0; again < 2; again++) {
            for (int screen = 0; screen < 2; screen++) {
                int n = screens_encode(message, screen, picture, again ? shown : NULL);
                good = good && n > 0 && n <= DISPLAY_MESSAGE_MAX && receive(message, n);
            }
            good = good && memcmp(display, picture, sizeof display) == 0;
            for (int i = 0; i < 2000; i++) {
                shown[rand() % SCREEN_H][rand() % CANVAS_W] ^= 1;
            }
            memcpy(display, shown, sizeof display);
            for (int y = 0; y < SCREEN_H; y++) shown[y][0] = display[y][0] = (uint16_t)~picture[y][0], shown[y][SCREEN_W] = display[y][SCREEN_W] = (uint16_t)~picture[y][SCREEN_W];
        }
    }
    bad += expect("noise, stripes and plain color arrive intact", good);
    memcpy(shown, picture, sizeof shown);
    bad += expect("nothing is sent when nothing changed", screens_encode(message, 0, picture, shown) == 0);
    bad += expect("a slot that does not exist is refused", !screens_set(SLOT_COUNT, "x", 1));
    printf(bad ? "%d failed\n" : "all passed\n", bad);
    return bad != 0;
}
