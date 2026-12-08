/* creatures-extract-tape side_a.tap side_b.tap [out_dir]
 * Plays both sides of your own cassette on the emulated C64 and writes creatures_tape.bin and creatures_loader.bin. */
#include "../assets/tape.h"
#include <stdio.h>
#include <string.h>
static void progress(const char *what, int pct) { fprintf(stderr, "\r%-20s %3d%%", what, pct); if (pct == 100) fputc('\n', stderr); }
int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s side_a.tap side_b.tap [out_dir]\n", argv[0]); return 1; }
    static TapeAssets A; char err[256] = "", err2[256] = "";
    if (tape_extract(argv[1], argv[2], &A, progress, err, sizeof err) && tape_extract(argv[2], argv[1], &A, progress, err2, sizeof err2)) {
        fprintf(stderr, "\nerror: %s\n", err); return 2;
    }
    char p1[1024], p2[1024]; const char *d = argc > 3 ? argv[3] : ".";
    snprintf(p1, sizeof p1, "%s/creatures_tape.bin", d); snprintf(p2, sizeof p2, "%s/creatures_loader.bin", d);
    if (tape_assets_save(p1, &A) || tape_loader_save(p2)) { fprintf(stderr, "cannot write to %s\n", d); return 3; }
    fprintf(stderr, "fingerprint %08x\n", tape_assets_fingerprint(&A));
    for (int f = 0; f < TAPE_FILES; f++) fprintf(stderr, "file %2d: %5u bytes written, from side B pulse %d\n", f, A.file[f].n, A.file[f].tape_pos);
    fprintf(stderr, "wrote %s and %s\n", p1, p2);
    return 0;
}
