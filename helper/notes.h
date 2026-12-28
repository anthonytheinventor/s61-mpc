// The notes and automation of a clip, for the script, which can change them but not read them. See notes.c.

#ifndef NOTES_H
#define NOTES_H

#include "library.h"

#define TRACK_FILE EFFECTS_FOLDER "/track"   /* the script has the MPC save the current track here */
#define NOTES_FILE EFFECTS_FOLDER "/notes.lua"

void notes_start(void);                      /* once, at the start */

// Command W a b, passed on by effects.c: row 64 * a + b of the clips, or 0 for the arrangement. Reads the
// track file once and deletes it, so that an old one never counts as a new one. Returns an answer.
int notes_command(int row);

// Answers for the script, sent as CC 112 like those in effects.h.
enum { NOTES_READ = 80, NOTES_FAILED = 81 };

#endif
