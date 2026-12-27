// Tests screens.c on a PC. A small model of the keyboard's display unpacks every message, so what
// is checked is what the keyboard would show. Run helper/test.sh.
//   test_screens            the checks
//   test_screens PAGES OUT  draws the pages in the text file PAGES ("slot text" lines, "= name"
//                           ends a page) into OUT/name.ppm
#include "screens.c"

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
        } else {
            char *space = strchr(line, ' ');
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
        "40 96", "96 1", "r00aaffClip", "pff0000Beat", "q5200ffStabs", "off4400Take", "ff00ff 3 Rhodes", "-999999", "x"};
    static const char *const words[] = {"IN", "AUTO", "OFF", "RECORD ARM", "Monitor", "Always on: you hear what you play or sing."};
    static const char *const states[] = {"---", "R--", "ow-", "--t", "rwtGRID VIEW", "Owt", "-w-BROWSER", "", "R"};
    static const char *const rows[] = {"0", "1", "2", "3", "4", "5", "6", ""}, *const sends[] = {"", "0 -INF dB", "501 -6.00dB", "1000 0.00dB", "9999 x"};
    static const char *const lists[] = {"", "0", "1", "2", "3", "7", "-1", "presets", "rack", "folder", "none", "AIR Non-Lin Reverb", "44 PRESETS", "10 60"};
    static const char *const positions[] = {"", "1 1 00", "12 4 95", "9999 12 88"};
    if (slot == S_STATUS && rand() % 4) set(slot, states[(size_t)rand() % (sizeof states / sizeof states[0])]);
    else if (slot == S_POSITION) set(slot, positions[(size_t)rand() % (sizeof positions / sizeof positions[0])]);
    else if (within(slot, S_LEGEND, 36) && rand() % 4) set(slot, rand() % 2 ? "QUANTIZE|Timing Correct" : "|");
    else if (slot == S_KNOB_ROW) set(slot, rows[rand() % 8]);
    else if (within(slot, S_SEND, 4 * COLUMNS)) set(slot, sends[rand() % 5]);
    else if (slot == S_FIRST_TRACK && rand() % 2) set(slot, rand() % 2 ? "0" : "9");
    else if (slot >= S_FX_NAME && rand() % 2) set(slot, lists[(size_t)rand() % (sizeof lists / sizeof lists[0])]);
    else if (slot >= S_MONITOR && rand() % 2) set(slot, words[(size_t)rand() % (sizeof words / sizeof words[0])]);
    else set(slot, samples[(size_t)rand() % (sizeof samples / sizeof samples[0])]);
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
            set(S_STATUS, round == 2 ? "---" : "RwtSTEP SEQUENCER");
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

    // The encoder: a white frame where it is, none while it works the MPC, and what it does under a finger.
    static const struct { const char *page; int x, y; } frames[] = {
        {"mixer", 2 * COLUMN + 60, STRIP_Y - 1}, {"track", 100, 38}, {"effects", FX_W + 60, TRACK_Y}, {"clips", 700, BODY_Y + CLIP_H - 2},
        {"steps", 50, 39}, {"setup", 200, 74}, {"fxlist", 200, 72}, {"plugins", 200, 72}, {"keygroups", 200, 72}, {"popup", 400, 36},
    };
    for (int slot = 0; slot < SLOT_COUNT; slot++) set(slot, "");
    set(S_TRACK_NAME + 2, "Keys");
    set(S_TRACK_FLAGS + 2, "c");
    set(S_FX_SLOT, "1");
    set(S_ROW, "1");
    set(S_OPTION, "Monitor");
    set(S_FX_LIST, "None");
    int framed = 1, told = 1;
    for (size_t p = 0; p < sizeof frames / sizeof frames[0]; p++) {
        int silent = p >= 5 && p <= 8;      // they tell it themselves
        set(S_PAGE, frames[p].page);
        for (int round = 0; round < 6; round++) {
            int here = round % 2, finger = round / 2 % 2;
            set(S_ENCODER, here ? "1" : "");
            set(S_TOUCH, finger ? "1" : "");
            screens_draw(picture);
            framed = framed && (picture[frames[p].y][frames[p].x] == to_565(WHITE)) == here;
            uint16_t line = picture[KNOB_Y + 1][940], tag = picture[KNOB_Y + 22][500];
            told = told && (line == tag && line == to_565(here ? WHITE : ACCENT)) == (finger && !(here && silent));
        }
    }
    bad += expect("a white frame shows where the encoder is, and only then", framed);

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

    // The questions: the marked choice has the frame.
    int asked = 1;
    for (int p = 0; p < 2; p++) {
        set(S_PAGE, p == 0 ? "types" : "remove");
        for (int i = 0; i < 2; i++) set(S_CHOICE + i, "Choice");
        for (int now = 0; now < 2; now++) {
            set(S_CHOICE_PICK, now == 0 ? "0" : "1");
            screens_draw(picture);
            for (int i = 0; i < 2; i++) asked = asked && (picture[72 + i * 28][200] == to_565(WHITE)) == (i == now);
        }
    }
    bad += expect("a question frames the marked answer", asked);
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
