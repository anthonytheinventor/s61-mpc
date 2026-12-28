// Shows the MPC's level meters on the S61's Mixer and Track pages, and the MPC's windows on its page popup,
// on a thread of its own.

#ifndef LEVELS_H
#define LEVELS_H

#include "meters.h"

int levels_start(void);                      /* once, at the start; 0 if it failed */
int levels_effects_strips(char strips[METER_STRIPS][METER_STRIP_NAME]);
                                             /* meters_effects_strips for the MPC's screen. Takes up to half a second */
int levels_drum_layer(int *switches);        /* wave_page and wave_switches of wave.h, in the same way */
int levels_pad_effects(void);                /* wave_pad_effects, in the same way */
void levels_fault(void);                     /* on SIGSEGV and SIGBUS; does not return if it was the meters */

#endif
