/* Runtime for the original cassette. Starts from the machine state the original reaches when it first enters its
 * cassette loader ($14D3, side A fully loaded, side B's first file asked for) and replaces only that loader with a
 * native routine that applies exactly what the original loader writes for file X (captured by tape_extract).
 * Everything else, including the code that picks the file and the code that runs after each load ($1566), is the
 * original program. */
#include "game.h"
#include "../c64/machine.h"
#include "../assets/kernal.h"
#include <string.h>

static const TapeAssets *tape_assets;
int game_files_loaded, game_last_file = -1, game_start_file = -1;

/* The game shows its "LOADING x.y" screen (a picture of the island) while a file comes off the tape. The native
 * load is instant, so that screen only flashed by. game_load_hold_frames > 0 keeps it up that long: the file is
 * applied at once (so the screen's status line reads "LOADING", not the original's "rewind side B" prompt), then
 * the hook keeps the program counter on $14D3, returning a line's worth of cycles each time, so the frame,
 * interrupts and music go on as they would while the original loader read the tape; after that it continues where
 * the loaded program does. game_load_skip, if set, ends the wait early (fire). */
int game_load_hold_frames;
int (*game_load_skip)(void);
static long hold_until = -1; static u16 hold_pc;
static int native_cassette_load(void) {
    if (hold_until >= 0) {   /* waiting on the "LOADING" screen; the file is already in */
        if ((long)M.frame < hold_until && !(game_load_skip && game_load_skip())) return 63;
        hold_until = -1; M.pc = hold_pc;
        return 6;
    }
    int file = M.x;
    if (file == 1 && game_start_file > 1 && game_start_file < TAPE_FILES) {   /* testing: start further on (once) */
        file = game_start_file; game_start_file = -1;
        /* what playing through would have left in memory: every file before it, in order (small files such as
         * the shop only load over the top of the world before them) */
        for (int f = 1; f < file; f++) tape_file_apply(tape_assets, f);
        M.x = (u8)file; M.ram[0x12A2] = (u8)file;
    }
    if (file >= TAPE_FILES) file = TAPE_FILES - 1;
    tape_file_apply(tape_assets, file);
    game_files_loaded++; game_last_file = file;
    if (game_load_hold_frames > 0) { hold_pc = M.pc; M.pc = TAPE_LOADER_ENTRY; hold_until = (long)M.frame + game_load_hold_frames; }
    return 6;
}

void game_boot_tape(const TapeAssets *A) {
    tape_assets = A;
    M = A->start;
    M.take_irq = M.take_nmi = 0;
    machine_tape_insert(NULL, 0, 0);
    memset(machine_hooks, 0, sizeof machine_hooks);
    kernal_install();                       /* only active while the KERNAL is banked in */
    machine_set_hook(TAPE_LOADER_ENTRY, native_cassette_load);
    game_files_loaded = 0; game_last_file = -1; game_start_file = -1; hold_until = -1;
}
