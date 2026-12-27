// Shows the MPC's level meters on the S61's Mixer and Track pages, on a thread of its own.

#ifndef LEVELS_H
#define LEVELS_H

int levels_start(void);                      /* once, at the start; 0 if it failed */
void levels_fault(void);                     /* on SIGSEGV and SIGBUS; does not return if it was the meters */

#endif
