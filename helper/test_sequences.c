// Checks sequences.c on pictures of the MPC's two screens that it draws itself. Run helper/test.sh.
//   test_sequences picture.ppm ...    prints what it reads off pictures of the MPC's screen, 1280x800
#include "sequences.c"

static uint32_t page[800][1280], turned_page[1280][800];

static int load(const char *path) {
    static unsigned char rgb[800 * 1280 * 3];
    int w = 0, h = 0;
    FILE *f = fopen(path, "rb");
    int good = f && fscanf(f, "P6 %d %d 255", &w, &h) == 2 && w == 1280 && h == 800 && fgetc(f) != EOF && fread(rgb, 1, sizeof rgb, f) == sizeof rgb;
    if (f) fclose(f);
    for (int k = 0; good && k < 800 * 1280; ++k) page[k / 1280][k % 1280] = (uint32_t)rgb[3 * k] << 16 | (uint32_t)rgb[3 * k + 1] << 8 | rgb[3 * k + 2];
    return good;
}
static void turn_page(void) {
    for (int y = 0; y < 800; ++y) for (int x = 0; x < 1280; ++x) turned_page[1279 - x][y] = page[y][x] | 0xFF000000;
}

static int read_files(int count, char **files) {
    struct sequence_view view;
    for (int i = 1; i < count; ++i) {
        const char *name = strrchr(files[i], '/') ? strrchr(files[i], '/') + 1 : files[i];
        if (!load(files[i])) { printf("%s: cannot read\n", name); continue; }
        turn_page();
        struct picture p = { i % 2 ? &turned_page[0][0] : &page[0][0], i % 2, 0 };
        memset(&view, 0, sizeof view);
        sequences_forget();
        sequences_look(&p, &view);
        p.looks = 0;
        sequences_look(&p, &view);
        unsigned long second = p.looks;
        p.looks = 0;
        sequences_look(&p, &view);
        printf("== %s %s current %d finish %d song %d (%lu and %lu pixels)\n", name, view.screen == SEQ_NEXT ? "next" : view.screen == SEQ_SONG ? "song" : view.screen == SEQ_KEYBOARD ? "keys" : "none",
               view.current, view.end, view.song, second, p.looks);
        for (int k = 0; k < SEQUENCE_ROWS; ++k) if (view.row[k].number) printf("row %d %d: %d %d %d %d\n", k, view.row[k].number, view.row[k].sequence, view.row[k].repeats, view.row[k].bars, view.row[k].tempo);
        for (int k = 0; k < SEQUENCE_PADS; ++k) if (view.pad[k].number) printf("pad %d %d: %d %d %d\n", k, view.pad[k].number, view.pad[k].named, view.pad[k].bars, view.pad[k].tempo);
        struct name_picture picture;
        for (int which; (which = sequences_name(&picture)) >= 0; ) {
            if (!getenv("NAMES") || !picture.w) continue;
            printf("name %d %d ", which, picture.w);
            for (int y = 0; y < NAME_H; ++y) for (int x = 0; x < picture.w; ++x) printf("%x", x % 2 ? picture.ink[y][x / 2] & 15 : picture.ink[y][x / 2] >> 4);
            printf("\n");
        }
    }
    return 0;
}

// ---------------------------------------------------------------- the screens
static void paint(int x, int y, int w, int h, uint32_t color) {
    for (int row = y; row < y + h; ++row) for (int i = x; i < x + w; ++i) page[row][i] = color;
}
static uint32_t between(uint32_t behind, uint32_t ink, int level) {
    uint32_t color = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        int a = (int)(behind >> shift & 255), b = (int)(ink >> shift & 255);
        color |= (uint32_t)(a + (b - a) * (level == 9 ? 100 : level * 11) / 100) << shift;
    }
    return color;
}
// Text with the digits of one of the fonts. y as sequences.c reads it.
static int write_text(int x, int y, const char *text, const Font *font, uint32_t ink) {
    for (; *text; ++text) {
        int letter = *text >= '0' && *text <= '9' ? *text - '0' : font != &label_font ? -1 : *text == 'S' ? 18 : *text >= 'A' && *text <= 'H' ? *text - 'A' + 10 : -1, w = 0;
        if (*text == '.' || *text == ':') {
            paint(x, y + 15, 2, 3, ink);
            if (*text == ':') paint(x, y + 6, 2, 3, ink);
            w = 2;
        } else if (*text == ' ') {
            w = 4;
        } else if (letter >= 0) {
            const char *shape = font->shapes[letter * font->each];
            for (int row = 0; row < font->h; ++row)
                for (int i = 0; i < font->w; ++i) {
                    int level = shape[row * font->w + i] - '0';
                    if (level) page[y + font->top + row][x + i] = between(page[y + font->top + row][x + i], ink, level);
                    w = level >= 3 && i >= w ? i + 1 : w;
                }
        } else {                                                     // some other letter, as wide as it has to be for the reader
            w = *text == 'P' || *text == 'B' ? 9 : *text == 'M' ? 12 : *text == 'r' ? 4 : 7;
            paint(x, y + 5, w, 9, ink);
        }
        x += w + 2;
    }
    return x;
}
static void put(int x, int y, const Font *font, uint32_t ink, const char *format, int number, int more) {
    char text[40];
    snprintf(text, sizeof text, format, number, more);
    write_text(x, y, text, font, ink);
}
static void write_name(int x, int base, int w) {                     // it stands on the row before base
    for (int i = 0; i < w; i += 14) paint(x + i, base - 16, 7, 16, 0xFFFFFF);
}

static void draw_screen(int song, int first, int marked, int rows, int bank) {
    paint(0, 0, 1280, 800, BACK);
    paint(12, 122, 410, 48, HEAD);
    paint(song ? 315 : 275, 140, 18, 14, 0x909094);
    for (int i = 0; i < SEQUENCE_ROWS; ++i) {
        int y = row_y[i], n = first + i, on = n == marked;
        uint32_t ink = on ? 0x141414 : 0xFFFFFF;
        paint(12, y - 25, 410, 69, on ? MARKED : LINE);
        if (n >= first + rows) {
            if (n == first + rows && song) write_name(143, y + 18, 140);
            continue;
        }
        put(20, y, &row_font, ink, "%d", n, 0);
        if (song) {
            put(62, y, &value_font, ink, "%d:", n * 29 % 128 + 1, 0);
            put(232, y, &value_font, ink, "%d", n * 111, 0);
            put(300, y, &value_font, ink, "%d.%02d", 92, 0);
            put(368, y, &value_font, ink, "%d", n * 7, 0);
        } else {
            put(258, y, &value_font, ink, "%d", n * 7, 0);
            put(345, y, &value_font, ink, "%d.%02d", 60 + n, n * 9 % 100);
        }
    }
    if (song) {
        put(20, 58, &title_font, 0x808080, "%d", 31, 0);
        write_name(53, 82, 150);
    }
    for (int i = 0; i < SEQUENCE_PADS; ++i) {
        char label[40];
        int n = bank * SEQUENCE_PADS + i + 1, x = PAD_X(i), y = PAD_Y(i);
        paint(x, y, 203, 145, HEAD);
        if (song) snprintf(label, sizeof label, "%c %02d", 'A' + bank, i + 1);
        else snprintf(label, sizeof label, "S %02d", n);
        write_text(x + 14, y + 14, label, &label_font, 0x909094);
        if (!song) write_name(x + 15, y + 128, 20 + 10 * i);
        if (song && i % 5 == 4) paint(x + 15, y + 58, 8, 2, 0xFFFFFF);          // "-", an empty one
        if (song && i % 5 < 4) {
            write_name(x + 15, y + 64, 20 + 10 * i);
            put(x + 16, y + 74, &small_font, 0xA0A0B0, "%d bars", n, 0);
            put(x + 16, y + 102, &small_font, 0xA0A0B0, "%d.%02dBPM", 100 + n, n % 100);
        }
    }
}

static int failures;
static void expect(const char *name, int ok) {
    printf("%s  %s\n", ok ? "ok  " : "FAIL", name);
    failures += !ok;
}
static struct sequence_view view;
static int look(int times, int from_turned) {
    struct picture p = {from_turned ? &turned_page[0][0] : &page[0][0], from_turned, 0};
    int result = 0;
    if (from_turned) turn_page();
    while (times-- > 0) result = sequences_look(&p, &view);
    return result;
}

int main(int count, char **files) {
    if (count > 1) return read_files(count, files);
    int good = 1, pads = 1;
    for (int first = 1; first <= 121; first += 8) {
        for (int way = 0; way < 2; ++way) {
            draw_screen(0, first, first + 3, 8, (first - 1) / 16);
            sequences_forget();
            look(3, way);
            good = good && view.screen == SEQ_NEXT && view.current == first + 3;
            for (int i = 0; i < 8; ++i) {
                int n = first + i;
                good = good && view.row[i].number == n && view.row[i].bars == n * 7 && view.row[i].tempo == (60 + n) * 100 + n * 9 % 100;
            }
            for (int i = 0; i < SEQUENCE_PADS; ++i) pads = pads && view.pad[i].number == (first - 1) / 16 * 16 + i + 1 && view.pad[i].named;
        }
    }
    expect("numbers, bars and tempos of 128 sequences, on the marked row too, turned or not", good);
    expect("a name for each of the 16 pads", pads);

    struct name_picture name;
    int widths[NAMES] = {0}, found = 0;
    for (int which; (which = sequences_name(&name)) >= 0; ++found) widths[which] = name.w;
    expect("each name comes once, as wide as it is", found == 16 && widths[112] > 0 && widths[127] > 80 && widths[127] < 130 && widths[0] == 0 && sequences_name(&name) < 0);

    draw_screen(0, 1, 2, 8, 0);
    paint(PAD_X(4), PAD_Y(4) + 90, 203, 50, HEAD);
    look(3, 0);
    expect("a pad without a name has none", view.pad[4].number == 5 && !view.pad[4].named && view.pad[5].named);

    draw_screen(1, 3, 5, 6, 7);
    look(3, 0);
    good = view.screen == SEQ_SONG && view.song == 31 && view.current == 5 && view.end == 9 && view.row[6].number == 0;
    for (int i = 0; i < 6; ++i) {
        int n = 3 + i;
        good = good && view.row[i].number == n && view.row[i].sequence == n * 29 % 128 + 1 && view.row[i].repeats == n * 111 && view.row[i].bars == n * 7;
    }
    expect("the steps of a song, and where it ends", good);
    good = 1;
    for (int i = 0; i < SEQUENCE_PADS; ++i) {
        int n = 113 + i, there = i % 5 < 4;
        good = good && view.pad[i].number == n && view.pad[i].named == there && view.pad[i].bars == (there ? n : -1) && view.pad[i].tempo == (there ? (100 + n) * 100 + n % 100 : -1);
    }
    expect("bars and tempo on its pads, and nothing on an empty one", good);
    draw_screen(1, 1, 1, 0, 0);
    look(3, 0);
    expect("a song without steps", view.end == 1 && view.row[0].number == 0);

    // What the MPC draws just now, or what lies over it, is no number.
    good = 1;
    for (int cut = 0; cut < 26; ++cut) {
        draw_screen(0, 41, 42, 8, 2);
        for (int i = 0; i < 8; ++i) paint(0, row_y[i] - 2 + cut, 1280, 3, BACK);
        for (int i = 0; i < 16; ++i) paint(PAD_X(i), PAD_Y(i) + 12 + cut, 203, 3, BACK);
        look(3, 0);
        for (int i = 0; i < 8; ++i) {
            int n = view.row[i].number;
            good = good && (n == 0 || (n == 41 + i && (view.row[i].bars == -1 || view.row[i].bars == n * 7) && (view.row[i].tempo == -1 || view.row[i].tempo == (60 + n) * 100 + n * 9 % 100)));
        }
        for (int i = 0; i < 16; ++i) good = good && (view.pad[i].number == 0 || view.pad[i].number == 33 + i);
    }
    expect("no wrong number while the MPC draws", good);
    draw_screen(0, 41, 42, 8, 2);
    look(3, 0);
    paint(334, 195, 84, 22, LINE);
    put(345, 195, &value_font, 0xFFFFFF, "%d.%02d", 77, 50);
    int once = look(1, 0) & (SEQ_AGAIN | SEQ_CHANGED), missing = view.row[0].tempo;
    look(1, 0);
    expect("a new value counts after two looks", once == (SEQ_AGAIN | SEQ_CHANGED) && missing == -1 && view.row[0].tempo == 7750 && !(look(1, 0) & (SEQ_CHANGED | SEQ_AGAIN)));
    for (int y = 0; y < 800; ++y) for (int x = 0; x < 1280; ++x) page[y][x] = page[y][x] >> 1 & 0x7F7F7F;
    look(2, 0);
    expect("nothing while a window is over it", view.screen == SEQ_NOTHING && view.current == 0);
    paint(0, 0, 1280, 800, BACK);
    paint(0, 0, 1280, 60, KEY_FACE);
    paint(60, 230, 1160, 100, MARKED);
    paint(300, 710, 500, 80, KEY_FACE);
    look(1, 0);
    good = view.screen == SEQ_KEYBOARD;
    paint(430, 200, 840, 250, HEAD);
    look(1, 0);
    good = good && view.screen == SEQ_KEYBOARD;
    paint(0, 415, 430, 150, LINE);
    look(1, 0);
    expect("the MPC's keyboard, also while a part of the pads or of the list is still over it", good && view.screen == SEQ_KEYBOARD);
    paint(60, 230, 1160, 100, BACK);
    look(1, 0);
    expect("no keyboard without its field", view.screen == SEQ_NOTHING);
    printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
