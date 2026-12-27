// The pages on the S61's two color screens.
//
// screens.c draws them from short texts that the script sends, one text per slot. It knows nothing
// about USB. display.c sends the finished pictures to the keyboard.

#ifndef SCREENS_H
#define SCREENS_H

#include <stdint.h>

#define SCREEN_W 480
#define SCREEN_H 272
#define CANVAS_W (2 * SCREEN_W)              /* both screens, drawn as one picture */

// Slots. Those with "8 *" or a similar note hold one text per column, left to right.
enum {
    S_PAGE = 0,                              /* qlinks track mixer perform clips steps popup idle setup legend
                                                effects fxlist plugins keygroups types remove */
    S_TRACK_NAME = 1,                        /* 8 * name, empty = no track */
    S_TRACK_COLOR = 9,                       /* 8 * rrggbb */
    S_TRACK_FLAGS = 17,                      /* 8 * letters: c current, m muted, s soloed, a armed,
                                                q silenced by another track's solo */
    S_TRACK_LEVEL = 25,                      /* 8 * fader, 0-1000 */
    S_TRACK_VOLUME = 33,                     /* 8 * volume as text */
    S_TRACK_PAN = 41,                        /* 8 * -50 to 50, empty = no pan */
    S_KNOB_NAME = 49,                        /* 8 * empty = this knob does nothing */
    S_KNOB_VALUE = 57,                       /* 8 * value as text */
    S_KNOB_BAR = 65,                         /* 8 * 0-1000, with a leading b from the center,
                                                empty = no bar */
    S_FOCUS = 73,                            /* 0-7 = the knob being turned, or empty */
    S_OTHER_NAME = 74,                       /* 8 * the Q-Links of the other page */
    S_OTHER_VALUE = 82,
    S_FIRST_TRACK = 90,                      /* number of the first track shown, 0 = returns,
                                                outputs or submixes */
    S_NUMBER = 91,                           /* current track: number, name, color, type, preset */
    S_NAME = 92,
    S_COLOR = 93,
    S_TYPE = 94,
    S_PRESET = 95,
    S_POSITION = 96,                         /* "bar beat tick" */
    S_PLAYING = 97,                          /* 1 = playing */
    S_TEMPO = 98,
    S_DIVISION = 99,
    S_SWING = 100,
    S_PROGRESS = 101,                        /* 0-1000 through the sequence, or its loop while that is on */
    S_LOOP = 102,                            /* 1 = on */
    S_BARS = 103,
    S_KNOB_PAGE = 104,                       /* 1 or 2, on the Q-Links page */
    S_PRESET_NUMBER = 105,
    S_PRESET_LIST = 106,                     /* 5 * preset names, the current one in the middle, on
                                                the Track and Perform pages */
    S_TRACK_LIST = 111,                      /* 5 * "rrggbb number name" */
    S_TRACK_LIST_ROW = 116,                  /* 0-4 = the current track */
    S_FIRST_ROW = 117,                       /* number of the first clip row shown, 0 = the arrangement */
    S_ROW = 118,                             /* 0-5 = the row the buttons launch */
    S_BUTTON = 119,                          /* 8 * button captions in a popup, and on the Shift legend */
    S_CLIP = 128,                            /* 48 * state letter, rrggbb, name; 6 rows of 8.
                                                r ready, q queued, p playing, o recording */
    S_STEP = 176,                            /* 16 * velocity in percent, empty = off */
    S_STEP_NOW = 192,                        /* 0-15 = step under the playhead, or empty */
    S_STEP_PAGE = 193,                       /* 1 = steps 1-8, 2 = steps 9-16 */
    S_PAD = 194,
    S_PARAMETER = 195,
    S_POPUP = 196,                           /* the popup's title */
    S_CORRECT = 197,                         /* Timing Correct: 1 = on, 0 = off, empty = other popup */
    S_STRENGTH = 198,
    S_MONITOR = 199,                         /* 8 * OFF, IN, AUTO or MERGE, on the Mixer page, empty = none */
    S_TAB = 207,                             /* Setup: 0-6 = the tab shown */
    // The pages types and remove use some of these, too: S_TITLE, S_CHOICE and its two, S_POPUP for the
    // title on the right, S_OPTION with S_OPTION_VALUE for 2 facts, S_HINT, and S_BUTTON for what a push does.
    S_TITLE = 208,                           /* the list's title, and its color or empty */
    S_TITLE_COLOR = 209,
    S_OPTION = 210,                          /* 5 * option name, empty = no more options */
    S_OPTION_VALUE = 215,                    /* 5 * its value as text */
    S_OPTION_ROW = 220,                      /* 0-4 = the option marked */
    S_CHOICE = 221,                          /* 12 * what it can be, empty = no more choices */
    S_CHOICE_NOW = 233,                      /* 0-11 = the choice in use, or empty */
    S_CHOICE_PICK = 234,                     /* 0-11 = the choice marked while choosing, or empty */
    S_HINT = 235,                            /* 2 * a line of explanation */
    S_METERS = 237,                          /* the MPC's page that has level meters: mixer, main or
                                                empty */
    S_STATUS = 238,                          /* recording: r = Rec armed, R = recording, o and O = the same for
                                                Overdub; w = automation is written; t = Timing Correct
                                                is off; "-" for each that is not so; then the MPC's
                                                screen, in capitals, or nothing */
    S_MESSAGE = 239,                         /* what a button just did, for two seconds */
    S_LEGEND = 240,                          /* 36 * "BUTTON|what it does with Shift", 4 columns of 9 */
    S_KNOB_ROW = 276,                        /* what the knobs move on the Mixer page: 0 = volume, 1 = pan,
                                                2 = monitor, 3-6 = sends 1-4 */
    S_SEND = 277,                            /* 32 * "level text", level 0-1000, empty = the track has no
                                                sends; 4 rows of 8, on the Mixer page */
    S_LEVEL = 309,                           /* 8 * "left right", 0-METER_H, empty = no meter. The
                                                helper sets these itself, see levels.c */
    S_OUT_LEVEL = 317,                       /* the same for the main output */
    S_FX_NAME = 318,                         /* Effects: 4 * the effect in a slot, empty = none, a space = not known yet */
    S_FX_PRESET = 322,                       /* 4 * 3 presets, the one in use in the middle */
    S_FX_NUMBER = 334,                       /* 4 * its number, empty = settings that are no preset */
    S_FX_COUNT = 338,                        /* 4 * how many presets there are, empty = none */
    S_FX_ON = 342,                           /* 4 * 1 = on, 0 = off */
    S_FX_SLOT = 346,                         /* 0-3 = the slot marked, empty = the track cannot have any */
    S_FX_ALL = 347,                          /* 0 = all effects of the track are switched off */
    S_FX_GROUP = 348,                        /* a list (fxlist, plugins, keygroups): 0-7 = the tab
                                                shown */
    S_FX_LIST_SLOT = 349,                    /* 1-4 = the slot it is for. Instruments and keygroups:
                                                what is listed */
    S_FX_LIST = 350,                         /* 7 * a line on the left screen, with a leading / for
                                                a folder of keygroups */
    S_FX_ROW = 357,                          /* 0-6 = the one marked */
    S_FX_BAR = 358,                          /* "top height" of the scroll bar, 0-194, empty = none */
    S_FX_SIDE = 359,                         /* 1 = the encoder moves in the presets, or in a folder */
    S_FX_KIND = 360,                         /* what the right screen shows: presets, rack, folder, none,
                                                empty, plain, keygroup, closed, bare, wait */
    S_FX_TITLE = 361,
    S_FX_NOTE = 362,
    S_FX_ITEM = 363,                         /* 6 * a line on it, or a keygroup's samples and size */
    S_FX_PICK = 369,                         /* 0-5 = the one marked, or -1 */
    S_ENCODER = 370,                         /* 1 = the encoder works this page, which frames where in white;
                                                empty = it works the MPC */
    S_TOUCH = 371,                           /* 1 = a finger rests on the encoder */
    S_JOB = 372,                             /* 4 * what it does then: turned, pushed, tilted up or down,
                                                tilted left or right; empty = nothing */
    S_FIELD = 376,                           /* the field that the encoder is on. Track page: 0 = track,
                                                1 = type, 2 = preset or keygroup. Timing Correct: 0 = division,
                                                1 = triplet, 2 = on or off, 3 = swing, 4 = strength */
    SLOT_COUNT = 377
};
#define SLOT_SIZE 48
#define METER_H 96                           /* the height of the faders and meters */

// Store a text. Returns 1 if it changed, and marks what has to be drawn again.
int screens_set(unsigned slot, const char *text, unsigned length);

// Draw everything again the next time.
void screens_redraw_all(void);

// Draw what changed into the picture, as RGB565 in the processor's own byte order. Returns 0 if
// nothing did.
int screens_draw(uint16_t picture[SCREEN_H][CANVAS_W]);

// The keyboard's display message for one screen: the rows that differ from `shown`, or all of them
// if shown is NULL. Returns its length, 0 if nothing differs. out holds DISPLAY_MESSAGE_MAX bytes.
#define DISPLAY_MESSAGE_MAX (64 + SCREEN_W * SCREEN_H * 2)
int screens_encode(unsigned char *out, int screen, uint16_t picture[SCREEN_H][CANVAS_W],
                   uint16_t shown[SCREEN_H][CANVAS_W]);

#endif
