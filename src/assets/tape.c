#include "tape.h"
#include "kernal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------- TAP ---------------- */
static uint32_t *tap_read(const char *path, long *count, char *err, int errlen) {
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(err, errlen, "cannot open %s", path); return NULL; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc(n > 0 ? n : 1);
    if (n <= 0 || fread(d, 1, n, f) != (size_t)n) { fclose(f); free(d); snprintf(err, errlen, "read error %s", path); return NULL; }
    fclose(f);
    if (n < 20 || memcmp(d, "C64-TAPE-RAW", 12)) { free(d); snprintf(err, errlen, "%s is not a C64 .tap file", path); return NULL; }
    int ver = d[12];
    uint32_t *p = malloc(sizeof(uint32_t) * (n + 1)); long np = 0;
    for (long i = 20; i < n;) {
        uint8_t b = d[i++];
        if (b) p[np++] = b * 8u;
        else if (ver >= 1 && i + 3 <= n) { p[np++] = d[i] | d[i + 1] << 8 | d[i + 2] << 16; i += 3; }
        else p[np++] = 256 * 8u;
    }
    free(d); *count = np; return p;
}

/* ---------------- standard CBM tape blocks (the boot header the KERNAL loads) ---------------- */
typedef struct { long pos, end; int len; uint8_t data[256]; } CbmBlock;
static int cbm_blocks(const uint32_t *p, long n, CbmBlock *out, int max) {
    /* thresholds from the three histogram peaks of the first 50000 pulses */
    static long h[256]; memset(h, 0, sizeof h);
    long lim = n < 50000 ? n : 50000;
    for (long i = 0; i < lim; i++) { uint32_t v = p[i] / 8; if (v > 0x20 && v < 0x80) h[v]++; }
    int pk[3] = {0, 0, 0};
    for (int v = 0x21; v < 0x80; v++) if (h[v] > h[pk[0]]) pk[0] = v;
    for (int k = 1; k < 3; k++) for (int v = pk[k - 1] + 6; v < pk[k - 1] + 40 && v < 0x80; v++) if (h[v] > h[pk[k]]) pk[k] = v;
    if (!pk[0] || h[pk[1]] < 20 || h[pk[2]] < 20) return 0;
    uint32_t sm = (pk[0] + pk[1]) * 4, ml = (pk[1] + pk[2]) * 4;
    int nb = 0;
    for (long i = 0; i + 20 < lim && nb < max;) {
        #define CLS(x) ((x) < sm ? 0 : (x) < ml ? 1 : 2)
        if (!(CLS(p[i]) == 2 && CLS(p[i + 1]) == 1)) { i++; continue; }
        CbmBlock *b = &out[nb]; b->len = 0; b->pos = i;
        long j = i;
        while (j + 20 <= lim && CLS(p[j]) == 2 && CLS(p[j + 1]) == 1 && b->len < 256) {
            int v = 0, ok = 1;
            for (int k = 0; k < 9 && ok; k++) {
                int a = CLS(p[j + 2 + 2 * k]), c = CLS(p[j + 3 + 2 * k]);
                int bit = (a == 0 && c == 1) ? 0 : (a == 1 && c == 0) ? 1 : -1;
                if (bit < 0) ok = 0; else if (k < 8) v |= bit << k;
            }
            if (!ok) break;
            b->data[b->len++] = (uint8_t)v; j += 20;
        }
        b->end = j;
        if (b->len > 8) nb++;
        i = j > i ? j + 1 : i + 1;
        #undef CLS
    }
    return nb;
}

/* side A's boot header: "FLUFFY THANGS", loaded to $029F-$033B (over the KERNAL's vectors) */
static const char BOOT_NAME[] = "FLUFFY THANGS";
static int header_ok(const CbmBlock *blk, int nblk) {
    if (nblk < 4 || blk[0].len < 9 + 192 || blk[0].data[9] != 3) return 0;
    const uint8_t *hdr = blk[0].data + 9;
    if (hdr[5] != 0x08 || memcmp(hdr + 6, BOOT_NAME, sizeof BOOT_NAME - 1)) return 0;   /* name: $08 (case lock) + text */
    return (hdr[1] | hdr[2] << 8) == 0x029F && (hdr[3] | hdr[4] << 8) == 0x033B && blk[2].len >= 9 + 156;
}

/* ---------------- running the tape ---------------- */
static int trapped;
Machine tape_loader_snapshot; int tape_loader_valid;
void (*tape_frame_hook)(long frame, int side);
void (*tape_eol_hook)(int raster);
static void on_trap(const char *why, u16 pc) { (void)why; (void)pc; trapped = 1; }

int tape_is_side_a(const char *path) {
    long n; char err[64];
    uint32_t *p = tap_read(path, &n, err, sizeof err); if (!p) return 0;
    CbmBlock blk[8]; int ok = header_ok(blk, cbm_blocks(p, n, blk, 8));
    free(p);
    return ok;
}

/* the loading screen: the picture comes in from the tape over a few seconds; the snapshot is the machine when the
 * picture (screen and colour RAM below the scrolling top line) has stopped changing */
static long cur_frame;
static void extract_sid_write(u8 reg, u8 val, uint64_t cycle) { (void)reg; (void)val; (void)cycle; }
static uint32_t picture_hash(void) {
    uint32_t h = 2166136261u;
    for (int i = 40; i < 1000; i++) { h ^= M.ram[0x400 + i]; h *= 16777619u; h ^= M.colram[i]; h *= 16777619u; }   /* row 0 scrolls */
    return h;
}

/* RAM at power-on: blocks of 64 bytes of $00 and $FF (as on real C64s and in VICE). The boot checks that the RAM
 * under the KERNAL is not all one value. */
static void power_on_ram(void) {
    for (int a = 0; a < 65536; a++) M.ram[a] = (u8)(((a & 64) ? 0xFF : 0) ^ ((a & 0x4000) ? 0xFF : 0));
}

int tape_extract(const char *side_a, const char *side_b, TapeAssets *A, TapeProgress cb, char *err, int errlen) {
    long na, nb;
    uint32_t *pa = tap_read(side_a, &na, err, errlen); if (!pa) return 1;
    uint32_t *pb = tap_read(side_b, &nb, err, errlen); if (!pb) { free(pa); return 1; }
    CbmBlock blk[8]; int nblk = cbm_blocks(pa, na, blk, 8);
    static Machine before;   /* the machine before each file's load */
    if (!header_ok(blk, nblk)) { snprintf(err, errlen, "side A: not Creatures (Thalamus tape): boot header not found"); goto fail; }

    /* The machine as the KERNAL's tape load ends: header in the cassette buffer ($033C), "FLUFFY THANGS" loaded at
     * $029F-$033B (over the vectors), and the KERNAL has put back the IRQ vector it saved at $029F - which the load
     * replaced with $02A6. The next timer interrupt therefore enters the boot code at $02A6. */
    machine_reset();
    memset(machine_hooks, 0, sizeof(NativeHook) * 65536);
    H.trap = on_trap; H.read_joy2 = NULL; H.read_keys = NULL; H.end_of_line = tape_eol_hook; H.sid_write = extract_sid_write; H.end_of_frame = NULL;
    trapped = 0;
    power_on_ram();
    memset(M.ram + 0x200, 0, 0x200);
    memset(M.ram + 0x400, 0x20, 1000);
    for (int i = 0; i < 1000; i++) M.colram[i] = 14;
    memcpy(M.ram + 0x033C, blk[0].data + 9, 192);
    memcpy(M.ram + 0x029F, blk[2].data + 9, 156);
    M.ram[0x314] = 0xA6; M.ram[0x315] = 0x02;   /* the KERNAL restores the IRQ vector from $029F */
    M.ram[0x286] = 14;
    bus_write(0, 0x2F); bus_write(1, 0x37);     /* motor off (the KERNAL stops it at the end of a load) */
    M.vic[0x11] = 0x1B; M.vic[0x18] = 0x15; M.vic[0x20] = 14; M.vic[0x21] = 6;
    M.sp = 0xF0; M.fi = 1; M.x = 0; M.pc = 0x02A6;   /* inside the interrupt ($FF48 pushed A, X, Y) */
    kernal_install();
    machine_tape_insert(pa, na, blk[3].end); machine_tape_play(1);

    /* play side A until the game enters its cassette loader for the first time (it has asked for side B) */
    tape_loader_valid = 0;
    uint32_t pic = 0; long pic_same = 0;
    for (long fr = 0; ; fr++) {
        cur_frame = fr;
        if (fr > 20000 || trapped) { snprintf(err, errlen, "side A: boot did not reach the game (frame %ld, $%04X)", fr, M.pc); goto fail; }
        uint64_t f0 = M.frame; int reached = 0;
        while (M.frame == f0) {
            if (M.pc == TAPE_LOADER_ENTRY && M.ram[0x080B] != 0 /* game in memory */ && M.ram[0x14D3] == 0xBD) { reached = 1; break; }
            if (cpu_step() < 0) { snprintf(err, errlen, "side A: emulation trap at $%04X", M.pc); goto fail; }
        }
        if (reached) break;
        if (tape_frame_hook) tape_frame_hook(fr, 0);
        /* keep the machine once the picture has been complete for three seconds (the loader's own animation and any
         * music keep running in it) */
        if (!tape_loader_valid && M.pc >= 0xC000 && M.pc < 0xC400 && M.ram[0xC000] == 0x20) {   /* Cyberload's last stage */
            uint32_t h = picture_hash();
            pic_same = h == pic ? pic_same + 1 : 0; pic = h;
            if (pic_same >= 150) { tape_loader_snapshot = M; tape_loader_snapshot.take_irq = tape_loader_snapshot.take_nmi = 0; tape_loader_valid = 1; }
        }
        if (cb && fr % 250 == 0) cb("Loading side A", (int)(machine_tape_position() * 60 / na));
    }
    if (M.x != 0) { snprintf(err, errlen, "side A: the game asked for file %d first", M.x); goto fail; }
    A->start = M;
    A->start.take_irq = A->start.take_nmi = 0;

    /* side B: from the start state, run the original loader for each file and record every byte it writes.
     * The loader looks for the file by its name byte, so it can start anywhere before the file. */
    static u8 trace[65536];
    long tpos = 0;
    for (int file = 0; file < TAPE_FILES; file++) {
        if (cb) cb("Loading side B", 60 + file * 40 / TAPE_FILES);
        M = A->start;
        machine_tape_insert(pb, nb, tpos); machine_tape_play(1);
        M.x = (u8)file; M.ram[0x12A2] = (u8)file;
        TapeFile *L = &A->file[file];
        L->tape_pos = (int32_t)tpos;
        Machine *b = &before; *b = M;
        memset(trace, 0, sizeof trace); machine_write_trace = trace;
        while (M.pc != TAPE_LOADER_DONE) {
            if (cpu_step() < 0 || M.frame - b->frame > 30000 || machine_tape_position() >= nb - 1) {
                machine_write_trace = NULL;
                snprintf(err, errlen, "side B: file %d of %d could not be read", file + 1, TAPE_FILES); goto fail;
            }
        }
        machine_write_trace = NULL;
        L->n = 0;
        for (int a = 0; a < 65536; a++) {
            if (!trace[a]) continue;
            if (a >= 0xD000 && a < 0xE000 && M.ram[a] == b->ram[a]) continue;   /* an I/O write, not RAM */
            if (L->n >= TAPE_MAX_PATCH) { snprintf(err, errlen, "side B: file %d: too many writes", file); goto fail; }
            L->addr[L->n] = (uint16_t)a; L->val[L->n] = M.ram[a]; L->n++;
        }
        L->a = M.a; L->x = M.x; L->y = M.y; L->sp = M.sp;
        L->p = (u8)((M.fn << 7) | (M.fv << 6) | 0x20 | (M.fd << 3) | (M.fi << 2) | (M.fz << 1) | M.fc);
        L->cia1_before = b->cia1; L->cia1_after = M.cia1;
        L->cia2_before = b->cia2; L->cia2_after = M.cia2;
        memcpy(L->vic_before, b->vic, 64); memcpy(L->vic_after, M.vic, 64);
        memcpy(L->sid_before, b->sid, 32); memcpy(L->sid_after, M.sid, 32);
        memcpy(L->colram_before, b->colram, 1024); memcpy(L->colram, M.colram, 1024);
        tpos = machine_tape_position();
    }
    machine_tape_insert(NULL, 0, 0);
    free(pa); free(pb);
    if (cb) cb("Done", 100);
    return 0;
fail:
    machine_write_trace = NULL;
    machine_tape_insert(NULL, 0, 0);
    free(pa); free(pb);
    return 1;
}

static void apply_diff(u8 *dst, const u8 *before, const u8 *after, size_t n) {
    for (size_t i = 0; i < n; i++) if (before[i] != after[i]) dst[i] = after[i];
}
void tape_file_apply(const TapeAssets *A, int file) {
    const TapeFile *L = &A->file[file < 0 ? 0 : file >= TAPE_FILES ? TAPE_FILES - 1 : file];
    for (uint32_t i = 0; i < L->n; i++) M.ram[L->addr[i]] = L->val[i];
    /* CIA: what the loader configured, but not the free-running counters and time-of-day clocks: those only
     * measure elapsed time, and the native load takes none (an infinitely fast tape) */
    for (int c = 0; c < 2; c++) {
        Cia *cia = c ? &M.cia2 : &M.cia1;
        u16 ta = cia->ta, tb = cia->tb; u8 tod[4]; memcpy(tod, cia->tod, 4); int div = cia->tod_div;
        apply_diff((u8 *)cia, (const u8 *)(c ? &L->cia2_before : &L->cia1_before), (const u8 *)(c ? &L->cia2_after : &L->cia1_after), sizeof(Cia));
        cia->ta = ta; cia->tb = tb; memcpy(cia->tod, tod, 4); cia->tod_div = div;
    }
    apply_diff(M.vic, L->vic_before, L->vic_after, 64);
    apply_diff(M.sid, L->sid_before, L->sid_after, 32);
    apply_diff(M.colram, L->colram_before, L->colram, 1024);
    M.irq_line = M.vic[0x12] | ((M.vic[0x11] & 0x80) << 1);
    M.a = L->a; M.x = L->x; M.y = L->y; M.sp = L->sp;
    M.fn = L->p >> 7 & 1; M.fv = L->p >> 6 & 1; M.fd = L->p >> 3 & 1; M.fi = L->p >> 2 & 1; M.fz = L->p >> 1 & 1; M.fc = L->p & 1;
    M.pc = TAPE_LOADER_DONE;
}

static const char TMAGIC[8] = { 'C','R','E','A','T','A','P','1' };
static const char LMAGIC[8] = { 'C','R','E','A','L','D','R','1' };
static int save_blob(const char *path, const char *magic, const void *p, uint32_t sz) {
    FILE *f = fopen(path, "wb"); if (!f) return 1;
    int ok = fwrite(magic, 1, 8, f) == 8 && fwrite(&sz, 4, 1, f) == 1 && fwrite(p, sz, 1, f) == 1;
    return (fclose(f) || !ok) ? 1 : 0;
}
static int load_blob(const char *path, const char *magic, void *p, uint32_t sz) {
    FILE *f = fopen(path, "rb"); if (!f) return 1;
    char m[8]; uint32_t s = 0;
    int ok = fread(m, 1, 8, f) == 8 && !memcmp(m, magic, 8) && fread(&s, 4, 1, f) == 1 && s == sz && fread(p, sz, 1, f) == 1;
    fclose(f); return ok ? 0 : 2;
}
int tape_loader_save(const char *path) { return tape_loader_valid ? save_blob(path, LMAGIC, &tape_loader_snapshot, sizeof tape_loader_snapshot) : 1; }
int tape_loader_load(const char *path) { int r = load_blob(path, LMAGIC, &tape_loader_snapshot, sizeof tape_loader_snapshot); tape_loader_valid = r == 0; return r; }
int tape_assets_save(const char *path, const TapeAssets *a) { return save_blob(path, TMAGIC, a, sizeof *a); }
int tape_assets_load(const char *path, TapeAssets *a) { return load_blob(path, TMAGIC, a, sizeof *a); }
/* the game itself: memory and loaded files, without zero page and stack (what interrupts happened to leave there
 * depends on where a recording's pulses fall) */
uint32_t tape_assets_fingerprint(const TapeAssets *a) {
    uint32_t h = 2166136261u;
    for (int i = 0x200; i < 65536; i++) { h ^= a->start.ram[i]; h *= 16777619u; }
    for (int f = 0; f < TAPE_FILES; f++) for (uint32_t i = 0; i < a->file[f].n; i++) {
        if (a->file[f].addr[i] < 0x200) continue;
        h ^= a->file[f].val[i]; h *= 16777619u; h ^= a->file[f].addr[i] & 0xFF; h *= 16777619u; }
    return h;
}
