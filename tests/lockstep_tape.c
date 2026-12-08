/* lockstep_tape side_a.tap side_b.tap
 * The native cassette loader against the original: for every side B file, the original loader plays the real tape
 * on the cycle-exact core, from the state the game is in when it asks for the file, and the native loader applies
 * that file to the same state. Afterwards RAM, colour RAM, VIC, SID, registers, stack pointer and the CIA set-up
 * must be identical (only the free-running timer counters and the time-of-day clocks may differ: no time passes
 * in a native load). Needs your own cassette images. */
#include "assets/tape.h"
#include "assets/kernal.h"
#include "c64/machine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static TapeAssets A;
static uint32_t *tap_read(const char *path, long *count) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc(n); if (fread(d, 1, n, f) != (size_t)n) { fclose(f); free(d); return NULL; } fclose(f);
    uint32_t *p = malloc(sizeof(uint32_t) * (n + 1)); long np = 0;
    for (long i = 20; i < n;) { uint8_t b = d[i++]; if (b) p[np++] = b * 8u; else if (i + 3 <= n) { p[np++] = d[i] | d[i + 1] << 8 | d[i + 2] << 16; i += 3; } }
    free(d); *count = np; return p;
}
static int cia_same(const Cia *a, const Cia *b) {
    Cia x = *a, y = *b;
    x.ta = y.ta = 0; x.tb = y.tb = 0; memset(x.tod, 0, 4); memset(y.tod, 0, 4); x.tod_div = y.tod_div = 0;
    x.icr_data = y.icr_data = 0; x.int_pending = y.int_pending = 0; x.irq_out = y.irq_out = 0; x.pipe_a = y.pipe_a = 0; x.pipe_b = y.pipe_b = 0;
    return !memcmp(&x, &y, sizeof x);
}
int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s side_a.tap side_b.tap\n", argv[0]); return 1; }
    char err[256];
    if (tape_extract(argv[1], argv[2], &A, NULL, err, sizeof err)) { fprintf(stderr, "extract: %s\n", err); return 1; }
    long nb = 0; uint32_t *pb = tap_read(argv[2], &nb);
    if (!pb) { fprintf(stderr, "cannot read %s\n", argv[2]); return 1; }
    int fails = 0;
    static Machine orig;
    for (int f = 0; f < TAPE_FILES; f++) {
        /* original loader, real tape */
        M = A.start; memset(machine_hooks, 0, sizeof machine_hooks); kernal_install();
        machine_tape_insert(pb, nb, A.file[f].tape_pos); machine_tape_play(1);
        M.x = (u8)f; M.ram[0x12A2] = (u8)f;
        uint64_t f0 = M.frame;
        while (M.pc != TAPE_LOADER_DONE) if (cpu_step() < 0 || M.frame - f0 > 30000) { printf("file %d: original loader did not finish\n", f); return 1; }
        orig = M;
        /* native loader */
        M = A.start; M.x = (u8)f; M.ram[0x12A2] = (u8)f;
        tape_file_apply(&A, f);
        int d = 0;
        for (int a = 0; a < 65536; a++) if (M.ram[a] != orig.ram[a]) { if (d < 5) printf("file %d: RAM $%04X native %02X original %02X\n", f, a, M.ram[a], orig.ram[a]); d++; }
        if (memcmp(M.colram, orig.colram, 1024)) { printf("file %d: colour RAM differs\n", f); d++; }
        if (memcmp(M.vic, orig.vic, 0x2F)) { printf("file %d: VIC differs\n", f); d++; }
        if (memcmp(M.sid, orig.sid, 32)) { printf("file %d: SID differs\n", f); d++; }
        if (M.a != orig.a || M.x != orig.x || M.y != orig.y || M.sp != orig.sp || M.pc != orig.pc || M.fi != orig.fi || M.fc != orig.fc || M.fz != orig.fz || M.fn != orig.fn)
            { printf("file %d: registers differ\n", f); d++; }
        if (!cia_same(&M.cia1, &orig.cia1) || !cia_same(&M.cia2, &orig.cia2)) { printf("file %d: CIA set-up differs\n", f); d++; }
        printf("file %2d: %s (%u bytes written by the loader)\n", f, d ? "DIFFERENT" : "identical", A.file[f].n);
        fails += d != 0;
    }
    printf("%d failures\n", fails);
    return fails != 0;
}
