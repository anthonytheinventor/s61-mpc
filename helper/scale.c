// Reads the root note and the scale off the MPC's Pad Perform window. No script function tells them, and the project's file
// has them only once it is saved.
//
// The MPC draws the same text the same way each time, so shapes of its letters and names are enough. A name can stand
// on a lighter ground, where the cursor is: only what is nearly white counts.

#include "scale.h"

#include <stdlib.h>

#define LETTER_X 63                          /* on the MPC's screen: the root, */
#define LETTER_Y 361
#define LETTER_ROWS 26
#define LETTER_COLUMNS 20
#define ROOT_END 122
#define LETTER_SLACK 14                      /* points that may differ. Two letters differ in 36 or more, */
#define NAME_X 179                           /* and the name of the scale */
#define NAME_END 376
#define NAME_Y 350
#define NAME_ROWS 46
#define NAME_SLACK 130                       /* here it is 300 or more */
#define STEM 15                              /* rows of the line that a b starts with */

#include "scale_shapes.h"

static int is_white(const struct window *w, int x, int y) {
    uint32_t c = w->copy[y][x];
    return (c >> 16 & 255) + (c >> 8 & 255) + (c & 255) > 460;
}

static int white_in(const struct window *w, int x, int from, int rows) {
    int ink = 0;
    for (int y = from; y < from + rows; y++) ink += is_white(w, x, y);
    return ink;
}

static int read_root(const struct window *w) {
    for (int letter = 0; letter < 7; letter++) {
        int other = 0;
        for (int y = 0; y < LETTER_ROWS && other <= LETTER_SLACK; y++)
            for (int x = 0; x < LETTER_COLUMNS; x++) other += is_white(w, LETTER_X + x, LETTER_Y + y) != (int)(letter_shapes[letter][y] >> x & 1);
        if (other <= LETTER_SLACK) return 'A' + letter;
    }
    return 0;
}

// What stands behind the letter, after a gap: 'b', '#' or nothing.
static char read_sign(const struct window *w) {
    int x = LETTER_X;
    while (x < ROOT_END && !white_in(w, x, LETTER_Y, LETTER_ROWS)) x++;
    while (x < ROOT_END && white_in(w, x, LETTER_Y, LETTER_ROWS)) x++;
    while (x < ROOT_END && !white_in(w, x, LETTER_Y, LETTER_ROWS)) x++;
    if (x >= ROOT_END - 1) return 0;
    return white_in(w, x, LETTER_Y, LETTER_ROWS) >= STEM || white_in(w, x + 1, LETTER_Y, LETTER_ROWS) >= STEM ? 'b' : '#';
}

const char *scale_read(const struct window *w, char root[3]) {
    int columns[NAME_END - NAME_X];
    for (int x = 0; x < NAME_END - NAME_X; x++) columns[x] = white_in(w, NAME_X + x, NAME_Y, NAME_ROWS);
    for (size_t i = 0; i < sizeof scale_shapes / sizeof scale_shapes[0]; i++) {
        const char *shape = scale_shapes[i].columns;
        int other = 0;
        for (int x = 0; x < NAME_END - NAME_X && other <= NAME_SLACK; x++) {
            other += abs(columns[x] - (*shape ? *shape - 'A' : 0));
            shape += *shape != 0;
        }
        if (other > NAME_SLACK) continue;
        root[0] = (char)read_root(w);
        root[1] = read_sign(w);
        root[2] = 0;
        return root[0] ? scale_shapes[i].name : NULL;
    }
    return NULL;
}
