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

static int native_cassette_load(void) {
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
    game_files_loaded = 0; game_last_file = -1; game_start_file = -1;
}
