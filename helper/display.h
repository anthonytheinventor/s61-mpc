// Sends the pages of screens.c to the S61's screens, on a thread of its own.

#ifndef DISPLAY_H
#define DISPLAY_H

int display_start(void);                     /* once, at the start; 0 if it failed */
void display_set(unsigned slot, const char *text, unsigned length);

// What the Mixer or Track page shows, for the thread that reads the MPC's level meters.
struct mixer_view {
    char source[8];                          /* the MPC's page with meters: mixer or main */
    int first;                               /* number of the first track */
    int current;                             /* 0-7 = the MPC's current track, or -1 */
    struct { int used; unsigned color; } track[8];
};
int display_mixer(struct mixer_view *view);  /* 0 if the S61 shows no page with meters now */
// Heights of the bars, 0-METER_H; -1 = no meter. 8 tracks and the main output. Dropped if the page
// has changed since it was looked at.
void display_levels(const struct mixer_view *view, const int levels[9][2]);

void display_connect(void);                  /* the keyboard's controls are taken over */
void display_disconnect(void);               /* before they are given back, or the keyboard is gone */

#endif
