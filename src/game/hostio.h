#ifndef CREATURES_HOSTIO_H
#define CREATURES_HOSTIO_H
#include <stdint.h>
/* routes the game's joystick / keyboard reads to the input contexts (by the address of the reading instruction) */
void hostio_install(void);

/* Game memory the port's extras use (original cassette, addresses after side A has loaded) */
#define GAME_MUSIC     0x12B4   /* music in the levels: 0 off (set at every stage start, $37A6), 1 on; see hostio.c */
#define GAME_LIVES     0xB7BF   /* lives left; 4 at a new game ($18A3), one less per life ($1CA0, $E76E), <0 = over */
#define GAME_HI_SCORES 0xFAF3   /* "today's top heroes": 8 scores of 4 digits (0-9), best first */
#define GAME_HI_NAMES  0xFB17   /* then 8 names of 4 characters (ASCII; $FF pads a short name) */
#define GAME_HI_BYTES  (GAME_HI_NAMES + 32 - GAME_HI_SCORES)

/* once per frame before the frame runs: unlimited lives keeps the counter from going down */
extern int hostio_music;   /* -1: leave the game's music switch alone; 0/1: the player's setting (hostio.c) */
void hostio_set_music(int on);
void hostio_frame(int unlimited_lives);
/* the high-score table as it is in memory (GAME_HI_BYTES bytes); 0 if it does not look like one */
int  hostio_hiscores_get(uint8_t *out);
int  hostio_hiscores_set(const uint8_t *in);   /* puts a saved table back (checked first); 0 if refused */
#endif
