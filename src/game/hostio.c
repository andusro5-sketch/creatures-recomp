/* Routes the game's joystick / keyboard reads to the right input context, by the address of the instruction doing
 * the read, and the small extras that look at the game's memory (unlimited lives, the saved high-score table). */
#include "../c64/machine.h"
#include "../input.h"
#include "hostio.h"
#include <string.h>

/* Read sites (original cassette): $11AF is the player's control during play (all bits). Everything else - fire on
 * the title ($FF71) and on the "get ready" screens ($383E), left/right for the music switch there ($3AAD, $3AB8),
 * and the idle-stick check before the pause key ($2630, $2640) - gets the screen context. */
/* Music in the levels: the game keeps it in $12B4 (0 off, 1 on) and sets it to 0 at the start of every stage
 * ($37A6), so each "get ready" screen starts with music off and left/right there ($3AAD, $3AB8) switch it; a level
 * plays its music if it is on ($1AE9). hostio_music >= 0: when a "get ready" screen starts (its first read at $3AAD),
 * the switch is set to it; while the screen is up, the player's left/right choice is kept in it for the next stage.
 * -1 leaves the game as it was. */
int hostio_music = -1;
static long music_seen = -10;
static u8 read_joy2(u16 pc) {
    if (pc == 0x11AF) return input_joy_gameplay();
    if (pc == 0x3AAD && hostio_music >= 0) {
        if ((long)M.frame - music_seen > 2) M.ram[GAME_MUSIC] = (u8)hostio_music;   /* a new "get ready" screen */
        else hostio_music = M.ram[GAME_MUSIC] ? 1 : 0;                              /* the player's left/right */
        music_seen = (long)M.frame;
    }
    return input_joy_menu();
}
void hostio_set_music(int on) {   /* from the settings: on a "get ready" screen at once, otherwise from the next stage */
    hostio_music = on ? 1 : 0;
    if ((long)M.frame - music_seen <= 2) M.ram[GAME_MUSIC] = (u8)hostio_music;
}

/* C64 keyboard: the game reads only RUN/STOP (column 7, row 7) for its pause, at $2639. */
static u8 read_keys(u8 col, u16 pc) {
    (void)pc;
    u8 rows = 0xFF;
    if (!(col & 0x80) && input_pause_held()) rows &= ~0x80;
    return rows;
}

void hostio_install(void) { H.read_joy2 = read_joy2; H.read_keys = read_keys; }

void hostio_frame(int unlimited_lives) {
    u8 *lives = &M.ram[GAME_LIVES];
    if (unlimited_lives && *lives < 4) *lives = 4;   /* a lost life is given back before the next one can be lost */
}

static int table_ok(const u8 *t) {
    for (int i = 0; i < 32; i++) if (t[i] > 9) return 0;             /* digits */
    for (int i = 0; i < 32; i++) {                                    /* names: printable or the $FF pad */
        u8 c = t[GAME_HI_NAMES - GAME_HI_SCORES + i];
        if (c != 0xFF && (c < 0x20 || c > 0x5F)) return 0;
    }
    for (int e = 1; e < 8; e++) {                                     /* best first */
        const u8 *a = t + (e - 1) * 4, *b = t + e * 4;
        if (memcmp(a, b, 4) < 0) return 0;
    }
    return 1;
}
int hostio_hiscores_get(uint8_t *out) {
    memcpy(out, M.ram + GAME_HI_SCORES, GAME_HI_BYTES);
    return table_ok(out);
}
int hostio_hiscores_set(const uint8_t *in) {
    if (!table_ok(in)) return 0;
    memcpy(M.ram + GAME_HI_SCORES, in, 32);                                   /* scores */
    memcpy(M.ram + GAME_HI_NAMES, in + (GAME_HI_NAMES - GAME_HI_SCORES), 32); /* names (the 4 bytes between stay) */
    return 1;
}
