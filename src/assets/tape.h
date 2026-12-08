/* Extraction from the ORIGINAL Thalamus cassette (two .tap files: side A and side B).
 *
 * The cassette is played on the cycle-exact core. Side A's Cyberload boot (encrypted stages, timer-driven
 * decryption, its own turbo loader) runs as on a real C64 and starts the game, which then asks for side B and
 * loads its files with its own loader ($14D3, X = file number; the IRQ handler at $48EC reads the pulses).
 *
 * Result: the machine as the game first enters its loader (all of side A loaded, the "rewind side B" screen up),
 * and, for each of the 11 files on side B, exactly what the original loader writes. */
#ifndef CREATURES_TAPE_H
#define CREATURES_TAPE_H
#include "../c64/machine.h"

#define TAPE_FILES 11                   /* side B: T, 1..9, C (see docs/ARCHITECTURE.md) */
#define TAPE_MAX_PATCH 24000
#define TAPE_LOADER_ENTRY 0x14D3        /* the game's cassette loader: X = file number, never returns */
#define TAPE_LOADER_DONE  0x1566        /* where the game continues once the file is in */
typedef struct {
    uint32_t n;                         /* bytes written while the file loaded */
    int32_t tape_pos;                   /* side B pulse index where this file's load started */
    uint16_t addr[TAPE_MAX_PATCH];
    uint8_t  val[TAPE_MAX_PATCH];
    u8 a, x, y, p, sp;                  /* registers / flags at TAPE_LOADER_DONE */
    u8 colram[1024];                    /* colour RAM afterwards (the loading screen writes some) */
    Cia cia1_before, cia1_after, cia2_before, cia2_after;
    u8 vic_before[64], vic_after[64];
    u8 sid_before[32], sid_after[32];
    u8 colram_before[1024];
} TapeFile;

typedef struct {
    Machine start;                      /* state at the first entry to TAPE_LOADER_ENTRY (side A done) */
    TapeFile file[TAPE_FILES];
} TapeAssets;

typedef void (*TapeProgress)(const char *what, int percent);
int tape_is_side_a(const char *path);   /* quick check (reads only the boot header) */
int tape_extract(const char *side_a, const char *side_b, TapeAssets *out, TapeProgress cb, char *err, int errlen);
int tape_assets_save(const char *path, const TapeAssets *a);
int tape_assets_load(const char *path, TapeAssets *a);
uint32_t tape_assets_fingerprint(const TapeAssets *a);
/* the loading screen: tape_extract also keeps the machine as side A's Cyberload picture is up and its music
 * starts. Run it with no tape and the loader waits for the tape forever, music and all. */
extern Machine tape_loader_snapshot; extern int tape_loader_valid;
int tape_loader_save(const char *path);
int tape_loader_load(const char *path);
/* native replacement for the cassette loader: apply side B file `file` to the running machine */
void tape_file_apply(const TapeAssets *a, int file);

/* research hooks (optional) */
extern void (*tape_frame_hook)(long frame, int side);
extern void (*tape_eol_hook)(int raster);   /* raster line callback while side A plays */
#endif
