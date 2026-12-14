#ifndef CREATURES_GAME_H
#define CREATURES_GAME_H
#include "../assets/tape.h"

/* start from the captured state (the game entering its loader for side B's first file) with the native loader */
void game_boot_tape(const TapeAssets *A);
extern int game_load_hold_frames;    /* keep the "LOADING" screen up this long before each load (0: instant) */
extern int (*game_load_skip)(void); /* if set and true, end that wait early */
extern int game_files_loaded;       /* side B files the native loader has applied since boot */
extern int game_last_file;          /* the last one (-1 = none yet) */
/* testing: when the game first asks for side B file 1 (the first level), load this file instead (2..10; -1 = off) */
extern int game_start_file;
#endif
