// Reads the level meters off a picture of the MPC's screen (1280 x 800).
//
// The MPC tells a script no levels, but it draws them. The Track Mixer's Volume tab has two bars for
// each of eight tracks, the Main page two for the current track and two for the main output. This
// finds how high each bar reaches with few looks at the picture, because the MPC's screen memory is
// slow to read.

#ifndef METERS_H
#define METERS_H

#include <stdint.h>

#define METER_STRIPS 8
#define METER_FULL 508                       /* a level at the top of the scale, +6 dB */

// The picture. If turned, it is stored on its side, 800 x 1280, as the screen of Gen 1 takes it.
struct picture {
    const volatile uint32_t *pixels;         /* 0xXXRRGGBB */
    int turned;
    unsigned long looks;                     /* pixels read so far */
};

struct strip {
    int used;                                /* 0 = no track here */
    uint32_t color;                          /* the track's, 0xRRGGBB */
    int level[2];                            /* left and right, 0-METER_FULL; on the fader's scale */
};

// 1 if the picture shows the Track Mixer's Volume tab with nothing over it.
int meters_mixer_shown(struct picture *p);

// The number of the first track there, or 0 if it cannot be read. The others follow it.
int meters_first_track(struct picture *p);

// Read all strips of the Track Mixer. Those of submixes, returns and outputs count as unused.
void meters_read_mixer(struct picture *p, struct strip strips[METER_STRIPS]);

// 1 if the picture shows the Main page with nothing over its meters.
int meters_main_shown(struct picture *p);

// Read the Main page: 0 = the current track, 1 = the main output.
void meters_read_main(struct picture *p, struct strip strips[2]);

// A level in dB; -100 for silence.
double meters_db(int level);

#endif
