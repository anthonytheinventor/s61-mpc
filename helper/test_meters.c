// Checks meters.c. Usage: test_meters [picture.ppm ...]
// Without arguments it draws strips itself: every bar height, with the fader and the peak line at
// many places. 9 rows may be missed: 6 behind the fader and the 3 that count as silence. With
// pictures (1280 x 800 PPM) it compares with a slow, full count.

#include "meters.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t page[800][1280], turned[1280][800];

static void fill(int x0, int x1, int y0, int y1, uint32_t c) {
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) if (y >= 0 && y < 800 && x >= 0 && x < 1280) page[y][x] = c;
}

static void empty_page(void) {
    fill(0, 1280, 0, 800, 0x1E1D1E);
    for (int s = 1; s < 8; ++s) fill(2 + 159 * s, 4 + 159 * s, 0, 736, 0);
    fill(0, 1280, 736, 800, 0);
    fill(16, 197, 739, 745, 0xD31145);
    for (int t = 1; t < 5; ++t) fill(16 + 213 * t, 197 + 213 * t, 739, 745, 0x242428);
}

static void strip(int s, uint32_t color, int left, int right, int fader, int peak) {
    int x = 4 + 159 * s;
    fill(x + 1, x + 156, 0, 5, color);
    fill(x + 1, x + 156, 120, 732, 0x343334);
    fill(x + 44, x + 77, 651 - left, 651, color);
    fill(x + 79, x + 113, 651 - right, 651, color);
    if (peak) fill(x + 44, x + 113, 651 - peak, 653 - peak, color);
    if (fader) {
        fill(x + 33, x + 122, 650 - fader, 653 - fader, 0xFFFFFF);
        fill(x + 33, x + 122, 653 - fader, 655 - fader, 0x232223);
    }
}

static int failures;

// The Main page. what: '=' the track and the output, 'r' the track and a return, '1' a single pad and the track.
static void main_page(int wide, char what, uint32_t color, int left, int right) {
    static const int cap[2][2][2] = { { { 120, 184 }, { 188, 252 } }, { { 120, 388 }, { 392, 660 } } };
    static const int bars[2][2][2][2] = { { { { 134, 150 }, { 152, 168 } }, { { 202, 218 }, { 220, 236 } } },
        { { { 141, 151 }, { 153, 163 } }, { { 413, 423 }, { 425, 435 } } } };
    int bottom = wide ? 674 : 730, full = wide ? 362 : METER_FULL, x = wide ? 412 : 198, y = wide ? 148 : 142;
    fill(0, 1280, 0, 800, 0x171717);
    for (int m = 0; m < 2; ++m) {
        uint32_t c = m == 0 ? what == '1' ? 0x00FF66 : color : what == '=' ? 0xA2A9AD : what == 'r' ? 0xECEC24 : color;
        fill(cap[wide][m][0], cap[wide][m][1], 118, 730, 0x242428);
        fill(cap[wide][m][0], cap[wide][m][1], 118, 123, c);
        if (wide) fill(cap[1][m][0], cap[1][m][0] + 64, 294, 730, 0x1E1D1E);
        int with_track = (m == 1) == (what == '1');
        for (int side = 0; side < 2; ++side) {
            int level = !with_track ? (what == '=' ? full / 2 : full / 3) : side ? right : left;
            fill(bars[wide][m][side][0], bars[wide][m][side][1], bottom - (level > 3 ? level : 3), bottom, c);
            // The input beside it, and the fader.
            int beside = side ? bars[wide][m][1][1] + 3 : bars[wide][m][0][0] - 5;
            fill(beside, beside + 2, bottom - full, bottom, 0xD0FF7F);
        }
        if (wide) fill(cap[1][m][0] + 8, cap[1][m][0] + 64, 417, 420, 0xFFFFFF);
        if (m == 1 && what == 'r') {
            fill(x, x + 14, y, y + 2, c);
            fill(x + 12, x + 14, y, y + 14, c);
            fill(x, x + 6, y + 6, y + 12, c);
        } else if (m == 1) {
            for (int k = 0; k < 4; ++k) fill(x + 8 * (k & 1), x + 6 + 8 * (k & 1), y + 8 * (k >> 1), y + 6 + 8 * (k >> 1), c);
        }
    }
}

static void check_main(void) {
    struct strip strips[2];
    int worst = 0;
    for (int wide = 0; wide < 2; ++wide) for (const char *what = "=r1"; *what; ++what) for (int level = 0; level <= (wide ? 362 : METER_FULL); ++level) {
        int full = wide ? 362 : METER_FULL, right = (level * 7 + 90) % (full + 1);
        main_page(wide, *what, 0x3366FF, level, right);
        struct picture p = { &page[0][0], 0, 0 };
        meters_read_main(&p, strips);
        int found = meters_main_shown(&p) && !meters_mixer_shown(&p) && strips[0].used && strips[0].color == 0x3366FF && strips[1].used == (*what == '=');
        int off_left = abs(strips[0].level[0] - level * METER_FULL / full), off_right = abs(strips[0].level[1] - right * METER_FULL / full);
        int off = off_left > off_right ? off_left : off_right;
        worst = off > worst ? off : worst;
        if (!found || off > 9 || (strips[1].used && abs(strips[1].level[0] - METER_FULL / 2) > 3)) {
            if (failures++ < 5) printf("Main, wide %d, %c, level %d: found %d, off %d\n", wide, *what, level, found, off);
        }
    }
    // The MPC has cleared the lowest rows of the bars and not drawn them yet.
    for (int wide = 0; wide < 2; ++wide) {
        int bottom = wide ? 674 : 730, level = wide ? 181 : METER_FULL / 2;
        main_page(wide, '=', 0x3366FF, level, level);
        fill(wide ? 128 : 134, wide ? 435 : 236, bottom - 10, bottom, 0x171717);
        struct picture p = { &page[0][0], 0, 0 };
        meters_read_main(&p, strips);
        if (meters_main_width(&p) != 1 + wide) { printf("the strips of a Main page, wide %d, have width %d\n", wide, meters_main_width(&p)); ++failures; }
        if (!strips[0].used || !strips[1].used || abs(strips[0].level[0] - METER_FULL / 2) > 3) { printf("a half drawn Main page, wide %d, is not read\n", wide); ++failures; }
    }
    // Under a window the page is dimmed.
    for (int wide = 0; wide < 2; ++wide) {
        main_page(wide, '=', 0x3366FF, 100, 100);
        for (int y = 0; y < 800; ++y) for (int x = 0; x < 1280; ++x) page[y][x] = page[y][x] >> 1 & 0x7F7F7F;
        struct picture p = { &page[0][0], 0, 0 };
        meters_read_main(&p, strips);
        if (meters_main_shown(&p) || meters_main_width(&p) || strips[0].used || strips[1].used) { printf("a dimmed Main page taken for the page\n"); ++failures; }
    }
    printf("Main page: worst error %d rows, %d failures\n", worst, failures);
}

static void turn(void) {
    for (int y = 0; y < 800; ++y) for (int x = 0; x < 1280; ++x) turned[1279 - x][y] = page[y][x] | 0xFF000000;
}

int main(int count, char **names) {
    struct strip strips[METER_STRIPS];
    unsigned long most = 0;
    int worst = 0;
    if (count < 2) {
        long cases = 0;
        empty_page();
        for (int level = 3; level <= METER_FULL; ++level) {
            for (int k = level % 10; k < 40; k += 10) {    // 4 of 40 cases per height, others the next time
                int want[8][2];
                for (int s = 0; s < 8; ++s) {
                    want[s][0] = s == 7 ? 0 : level;
                    want[s][1] = s == 7 ? 0 : 3 + (level * 7 + s * 61 + k * 13) % (METER_FULL - 2);
                    int top = want[s][0] > want[s][1] ? want[s][0] : want[s][1];
                    int fader = k == 0 ? 0 : k < 25 ? level + k - 12 : (k * 37 + s * 91) % 508;
                    int peak = k % 3 ? top + 1 + (k * 5 + s) % 60 : 0;
                    if (s < 7) strip(s, 0x00FF00 + (uint32_t)s * 0x200000, want[s][0], want[s][1], fader, peak > 508 ? 0 : peak);
                }
                int sides = level % 16 == 0 ? 2 : 1;           // the turned picture now and then: slow to draw
                if (sides == 2) turn();
                for (int side = 0; side < sides; ++side) {
                    struct picture p = { side ? &turned[0][0] : &page[0][0], side, 0 };
                    if (!meters_mixer_shown(&p)) { printf("not recognized\n"); return 1; }
                    p.looks = 0;
                    meters_read_mixer(&p, strips);
                    if (p.looks > most) most = p.looks;
                    for (int s = 0; s < 8; ++s) for (int c = 0; c < 2; ++c) {
                        int w = want[s][c] <= 3 ? 0 : want[s][c], off = abs(strips[s].level[c] - w);
                        ++cases;
                        if (off > worst) worst = off;
                        if (strips[s].used != (s < 7) || off > 9) {
                            if (++failures < 6) printf("level %d case %d strip %d: %d, read %d\n", level, k, s, w, strips[s].level[c]);
                        }
                    }
                }
            }
        }
        // Another tab, or a popup that dims the page, is not the mixer.
        fill(0, 1280, 739, 745, 0x242428);
        struct picture p = { &page[0][0], 0, 0 };
        if (meters_mixer_shown(&p)) { printf("wrong tab taken for the mixer\n"); ++failures; }
        check_main();
        printf("%ld bars, worst error %d rows, at most %lu pixels per reading, %d failures\n", cases, worst, most, failures);
        return failures != 0;
    }
    for (int i = 1; i < count; ++i) {
        FILE *f = fopen(names[i], "rb");
        int w = 0, h = 0;
        static unsigned char rgb[800 * 1280 * 3];
        if (f == NULL || fscanf(f, "P6 %d %d 255", &w, &h) != 2 || fgetc(f) == EOF || fread(rgb, 1, sizeof rgb, f) != sizeof rgb) { printf("%s: cannot read\n", names[i]); if (f) fclose(f); continue; }
        fclose(f);
        for (int k = 0; k < 800 * 1280; ++k) page[k / 1280][k % 1280] = (uint32_t)rgb[3 * k] << 16 | (uint32_t)rgb[3 * k + 1] << 8 | rgb[3 * k + 2];
        struct picture p = { &page[0][0], 0, 0 };
        const char *name = strrchr(names[i], '/') ? strrchr(names[i], '/') + 1 : names[i];
        int mixer = meters_mixer_shown(&p), on_main = meters_main_shown(&p), first = 0;
        if (mixer && on_main) { printf("%s: both pages at once\n", name); ++failures; continue; }
        if (on_main) {
            meters_read_main(&p, strips);
            if (!strips[0].used) { printf("%s: Main page, no track, output %d\n", name, strips[1].used); continue; }
            printf("%s: Main page, track %06x %.1f %.1f, output%s %.1f %.1f\n", name, (unsigned)strips[0].color, meters_db(strips[0].level[0]),
                   meters_db(strips[0].level[1]), strips[1].used ? "" : " hidden", meters_db(strips[1].level[0]), meters_db(strips[1].level[1]));
            continue;
        }
        if (!mixer) { printf("%s: neither page\n", name); continue; }
        p.looks = 0;
        first = meters_first_track(&p);
        printf("from track %d (%lu pixels) ", first, p.looks);
        meters_read_mixer(&p, strips);
        printf("%s:", name);
        for (int s = 0; s < 8; ++s) printf(" %d", strips[s].place);
        for (int s = 0; s < 8; ++s) {
            if (!strips[s].used) { printf("  -"); continue; }
            for (int c = 0; c < 2; ++c) {
                int x = (c ? 99 : 64) + 159 * s, y = 650, gap = 0, top = 650;
                for (; y > 130 && gap < 8; --y) if (page[y][x] == strips[s].color) { top = y; gap = 0; } else if (++gap && y < 648 && 651 - top <= 3) break;
                int w2 = 651 - top <= 3 ? 0 : 651 - top;
                if (abs(w2 - strips[s].level[c]) > 9) { ++failures; printf(" [WRONG %d]", w2); }
                printf(" %5.1f", meters_db(strips[s].level[c]));
            }
            printf(" |");
        }
        printf("\n");
    }
    return failures != 0;
}
