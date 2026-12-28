// Copies the MPC's open window from a picture of its screen (1280 x 800) to the S61's two screens.
//
// Every window of the MPC looks alike: one gray line around it, a black header with the title and a
// close button, a dark gray body, and one thin red box around the field that has the cursor. That is
// enough to find it and to pick what to show, so there is no list of windows here. A few, for saving and
// exporting, fill the screen instead, with a lighter header. So have the list and the number pad that a push
// on a field opens.
//
// The MPC's screen memory is slow to read. So this looks at every sixth row, each time at others, and
// reads the rows between only where one has changed.
//
// A plugin's page is no window: it fills the MPC's screen between the header and the six page tabs. The
// left screen shows all of it, the right one the part around the control that was last picked or moved.
// The tabs go above F1-F6.
//
// Five of the MPC's own pages, its Browser and so on, are copied as well. All of one would be too small to read. So
// for each there is a plan of its parts and their places on the two screens. A list or number pad that opens over
// a page is found as over a window.

#ifndef WINDOW_H
#define WINDOW_H

#include "meters.h"
#include <stddef.h>
#include "screens.h"

#define PIECES 24
#define WINDOW_TITLE_H 22                    /* the title, at the top of the left screen */
#define COPY_ROWS SCREEN_H                   /* rows of the picture: those under the captions, then the ones
                                                for the captions, which only a plugin's page uses */

struct piece {                               /* a part of the window and its place on the screens */
    int x, y, w, h;                          /* on the MPC */
    int to_x, to_y, to_w, to_h;
};

struct window_row {                          /* what a row of the window holds */
    int from, to;                            /* anything but background; from > to = nothing */
    int red_from, red_to;                    /* its longest line in the cursor's color, likewise */
    uint32_t color;                          /* on a plugin's page: the color of that line */
};

struct window {
    int found;
    int full_screen;                         /* it has no line around it: WINDOW_PAGE, _LIST or _PAD */
    int left, top, right, bottom;            /* the gray line */
    int header;                              /* rows of the header under it */
    struct piece piece[PIECES];              /* the title, then one or two parts of the body; more on a page */
    int pieces;
    int cursor[4];                           /* the red box: left, top, right, bottom; left < 0 = none */
    int from, to;                            /* the columns of the body that hold something */
    int magnified;                           /* the second part is the neighborhood of the cursor */
    int phase;                               /* which rows come next */
    int tries;                               /* looks since the last one without a torn row */
    int new_from, new_to;                    /* rows of `picture` that changed since window_taken */
    unsigned long rows_read;
    int plugin;                              /* set by the caller: look for a plugin's page, */
    int page;                                /* or for this page of the MPC, one of MPC_BROWSER and so on, */
    int turning;                             /* one of the S61's knobs is in use, */
    int pointer[2];                          /* and where its pointer is on the MPC; x < 0 = none */
    int drawn[2];                            /* the pointer in `picture` */
    int view[2];                             /* a page's list and what is around its cursor begin on this row */
    int covered;                             /* something large is open over the page */
    int target[4];                           /* what the right screen is about: left, top, right, bottom */
    int moved[4];                            /* what has changed since the last window_draw, likewise, */
    int moved_pixels;
    uint32_t back;                           /* the color of the page's header, */
    uint32_t marked;                         /* and that of the box around the control with the cursor */
    struct window_row row[800];
    unsigned char changed[800], fresh[800];
    unsigned char same[800];                 /* as the row above it */
    short like[800];                         /* the first of the equal rows it belongs to */
    uint32_t copy[800][1280];                /* the window as it was read */
    uint32_t picture[COPY_ROWS][CANVAS_W];   /* 0xRRGGBB */
};

enum { MPC_BROWSER = 1, MPC_SAMPLER, MPC_SAMPLE_EDIT, MPC_LIST_EDIT, MPC_LOOPER };
enum { WINDOW_PAGE = 1, WINDOW_LIST, WINDOW_PAD };
enum { WINDOW_NONE, WINDOW_SAME, WINDOW_CHANGED, WINDOW_TORN };

// Forget the window, so that the next look searches for one.
void window_forget(struct window *w);

// Which page of a plugin is open, from the row of tabs: 0-5 = the tab above that F key, 7 = none that shows,
// + 8 or 16 if there is something on its left or right: another tab, or an arrow to more of them.
int window_tabs(const struct window *w);

// The same of one of the MPC's own pages, with numbers that no tabs have.
enum { PAGE_ITSELF = 6, PAGE_LIST = 14, PAGE_LETTERS = 22, PAGE_RECORDS = 30 };   /* a list or number pad, or keys to type with, are open over it; the Sampler records */
int window_over(const struct window *w);

// One look. WINDOW_TORN: the MPC is just drawing, and what it has not finished was left out.
int window_look(struct picture *p, struct window *w);

// Put what has changed into w->picture. Returns 1 if that changed.
int window_draw(struct window *w);
void window_taken(struct window *w);

// Read pixels that lie one after another in the screen memory, in the way that is fastest there.
void window_read(uint32_t *to, const uint32_t *from, size_t n);

#endif
