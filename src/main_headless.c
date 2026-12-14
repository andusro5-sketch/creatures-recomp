/* creatures-headless: runs the port without a window. Used for tests, CI, coverage and the recompiler checks.
 * usage: creatures-headless creatures_tape.bin frames [options]
 *   -i script          input script lines "<frame> <buttons>": buttons from L R U D J S C P (left right up down
 *                      jump shoot confirm pause) or '-' for none; the state holds until the next line
 *   -r seed            random play once the script has run out (deterministic for a seed)
 *   -file N            the game's first level load fetches side B file N instead of file 1 (2..10)
 *   -lives             unlimited lives (the port's extra)          -wide   widescreen pictures
 *   -shot f:file.ppm   picture of frame f        -sidlog file   SID writes with their cycle
 *   -noport            pure 6502 emulation (no recompiled code)          -verify   check every native chunk
 *   -cov file          executed-code map (read, added to, written)       -cimg file  code bytes as executed
 *   -dumpram file      64K RAM at the end        -p f:addr=val  poke (hex) before frame f
 *   -trace f file      instruction trace from frame f                    -report file  continue from an F12 report */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "c64/machine.h"
#include "c64/vic.h"
#include "game/game.h"
#include "game/hostio.h"
#include "game/recomp.h"
#include "game/widescreen.h"
#include "game/achievements.h"
#include "input.h"
#include "assets/tape.h"

static TapeAssets TA;
typedef struct { long frame; char btn[16]; } Ev;
static Ev ev[8192]; static int nev, iev;
typedef struct { long frame; char path[256]; } Shot;
static Shot shots[256]; static int nshot;
typedef struct { long frame; u16 addr; u8 val; } Poke;
/* -watch ADDR: print every write to ADDR with the instruction that made it (use with -noport for exact PCs) */
static int watch_addr = -1; static long watch_frame;
/* -press FRAME: fire (confirm) for 10 frames from FRAME, over the top of scripted or random play */
static long press[64]; static int npress;
/* -skip N (testing): N frames into each part, end it the way the game does: in play, the level-end timer ($1266, see
 * $1490/$1C86); on a torture screen, its rescue flags (found by their code, below) */
static long skip_every; static int skip_files = -1; static long skip_at;
static void skip_part(long fr) {
    if (!skip_every) return;
    if (game_files_loaded != skip_files) { skip_files = game_files_loaded; skip_at = fr + skip_every; }
    if (fr < skip_at) return;
    /* torture screen: its loop sets an "over" flag (LDA $DC01 / AND #$80 / ... / LDA #$01 / STA over) and the
     * end code checks a "rescued" flag (LDA $1288 / BEQ / LDA rescued / BEQ); the addresses differ per screen */
    static const u8 loop[] = { 0xAD, 0x01, 0xDC, 0x29, 0x80, 0xD0 }, done[] = { 0xAD, 0x88, 0x12, 0xF0 };
    int over = -1, rescued = -1;
    for (int a = 0x8000; a < 0xAC00 && (over < 0 || rescued < 0); a++) {
        if (over < 0 && !memcmp(&M.ram[a], loop, 6) && M.ram[a + 16] == 0xA9 && M.ram[a + 18] == 0x8D)
            over = M.ram[a + 19] | M.ram[a + 20] << 8;
        if (rescued < 0 && !memcmp(&M.ram[a], done, 4) && M.ram[a + 5] == 0xAD && M.ram[a + 8] == 0xF0)
            rescued = M.ram[a + 6] | M.ram[a + 7] << 8;
    }
    if (over >= 0 && rescued >= 0) { M.ram[rescued] = 1; M.ram[over] = 1; }
    else if (!M.ram[0x1266]) M.ram[0x1266] = 1;
    skip_at = fr + 300;   /* not over yet (a screen waiting for fire, the shop): try again a bit later */
}
static void watch_write(u16 a, u8 v) { if (a == watch_addr) printf("watch: frame %ld pc $%04X wrote $%04X = $%02X\n", watch_frame, M.pc, a, v); }
static Poke pokes[64]; static int npoke;
static FILE *sidlog;

static void write_ppm(const char *p) {
    FILE *f = fopen(p, "wb"); if (!f) return;
    int w = vic_wide ? VIC_WFB_W : VIC_FB_W;
    fprintf(f, "P6 %d %d 255\n", w, VIC_FB_H);
    for (int y = 0; y < VIC_FB_H; y++) for (int x = 0; x < w; x++) {
        uint32_t c = vic_palette[(vic_wide ? vic_wfb[y][x] : vic_fb[y][x]) & 15];
        fputc(c >> 16, f); fputc((c >> 8) & 255, f); fputc(c & 255, f);
    }
    fclose(f);
}
static void sid_write(u8 r, u8 v, uint64_t cyc) { if (sidlog) fprintf(sidlog, "%llu %02x %02x\n", (unsigned long long)cyc, r, v); }
static int trapped;
static void trap(const char *w, u16 pc) { fprintf(stderr, "trap: %s at $%04X (frame %llu)\n", w, pc, (unsigned long long)M.frame); trapped = 1; }
static u8 *load64k(const char *path) {
    u8 *m = calloc(65536, 1); FILE *f = fopen(path, "rb");
    if (f) { if (fread(m, 1, 65536, f)) {} fclose(f); }
    return m;
}
static void save64k(const char *path, const u8 *m) { FILE *f = fopen(path, "wb"); if (f) { fwrite(m, 1, 65536, f); fclose(f); } }

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s creatures_tape.bin frames [options] (see the top of main_headless.c)\n", argv[0]); return 1; }
    if (tape_assets_load(argv[1], &TA)) { fprintf(stderr, "cannot load %s (run creatures-extract-tape first)\n", argv[1]); return 1; }
    long frames = atol(argv[2]);
    const char *dumpram = NULL, *covpath = NULL, *cimgpath = NULL, *report = NULL;
    int use_recomp = 1, lives = 0, start_file = -1; unsigned rseed = 0; int rmode = 0;
    u8 *cov = NULL, *cimg = NULL;
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "-i") && i + 1 < argc) { FILE *f = fopen(argv[++i], "r"); while (f && nev < 8192 && fscanf(f, "%ld %15s", &ev[nev].frame, ev[nev].btn) == 2) nev++; if (f) fclose(f); }
        else if (!strcmp(argv[i], "-shot") && i + 1 < argc) { char *s = argv[++i]; char *c = strchr(s, ':'); if (c && nshot < 256) { shots[nshot].frame = atol(s); snprintf(shots[nshot].path, 256, "%s", c + 1); nshot++; } }
        else if (!strcmp(argv[i], "-sidlog") && i + 1 < argc) sidlog = fopen(argv[++i], "w");
        else if (!strcmp(argv[i], "-file") && i + 1 < argc) start_file = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-lives")) lives = 1;
        else if (!strcmp(argv[i], "-wide")) widescreen_set(1);
        else if (!strcmp(argv[i], "-r") && i + 1 < argc) { rseed = (unsigned)atoi(argv[++i]) * 2654435761u + 1; rmode = 1; }
        else if (!strcmp(argv[i], "-cov") && i + 1 < argc) { covpath = argv[++i]; cov = load64k(covpath); }
        else if (!strcmp(argv[i], "-cimg") && i + 1 < argc) { cimgpath = argv[++i]; cimg = load64k(cimgpath); }
        else if (!strcmp(argv[i], "-noport")) use_recomp = 0;
        else if (!strcmp(argv[i], "-verify")) { use_recomp = 1; recomp_verify(1); }
        else if (!strcmp(argv[i], "-trace") && i + 2 < argc) { machine_trace_frame = atol(argv[++i]); machine_trace_out = fopen(argv[++i], "w"); }
        else if (!strcmp(argv[i], "-dumpram") && i + 1 < argc) dumpram = argv[++i];
        else if (!strcmp(argv[i], "-report") && i + 1 < argc) report = argv[++i];
        else if (!strcmp(argv[i], "-press") && i + 1 < argc && npress < 64) press[npress++] = atol(argv[++i]);
        else if (!strcmp(argv[i], "-ach")) ach_verbose = 1;
        else if (!strcmp(argv[i], "-hold") && i + 1 < argc) game_load_hold_frames = atoi(argv[++i]);   /* the SDL front end's loading-screen wait */
        else if (!strcmp(argv[i], "-music") && i + 1 < argc) hostio_music = atoi(argv[++i]) ? 1 : 0;
        else if (!strcmp(argv[i], "-skip") && i + 1 < argc) skip_every = atol(argv[++i]);
        else if (!strcmp(argv[i], "-watch") && i + 1 < argc) watch_addr = (int)strtol(argv[++i], 0, 16);
        else if (!strcmp(argv[i], "-p") && i + 1 < argc && npoke < 64) { unsigned a, v; long fr; if (sscanf(argv[++i], "%ld:%x=%x", &fr, &a, &v) == 3) { pokes[npoke].frame = fr; pokes[npoke].addr = (u16)a; pokes[npoke].val = (u8)v; npoke++; } }
        else { fprintf(stderr, "unknown option %s\n", argv[i]); return 1; }
    }
    hostio_install();
    game_boot_tape(&TA);
    game_start_file = start_file;
    if (use_recomp) recomp_install();
    machine_exec_trace = cov;
    machine_exec_image = cimg;
    if (report) {
        FILE *rf = fopen(report, "rb"); char mg[8]; uint32_t ver = 0, sz = 0;
        if (!rf || fread(mg, 1, 8, rf) != 8 || memcmp(mg, "CREATSNP", 8) || fread(&ver, 4, 1, rf) != 1 || fread(&sz, 4, 1, rf) != 1 || sz != sizeof M || fread(&M, sizeof M, 1, rf) != 1) {
            fprintf(stderr, "cannot load report %s\n", report); return 1; }
        fclose(rf);
    }
    vic_reset();
    H.end_of_line = vic_end_of_line; H.sid_write = sid_write; H.trap = trap;
    InputDevice d = {0};
    if (watch_addr >= 0) machine_write_observer = watch_write;
    for (long fr = 0; fr < frames; fr++) {
        watch_frame = fr;
        while (iev < nev && ev[iev].frame <= fr) {
            memset(&d, 0, sizeof d);
            for (char *c = ev[iev].btn; *c; c++) switch (*c) {
                case 'L': d.dpad_left = 1; break; case 'R': d.dpad_right = 1; break;
                case 'U': d.dpad_up = 1; break;   case 'D': d.dpad_down = 1; break;
                case 'J': d.btn_jump = 1; break;  case 'S': d.btn_shoot = 1; break;
                case 'C': d.btn_confirm = 1; break; case 'P': d.btn_start = 1; break; }
            iev++;
        }
        if (rmode && iev >= nev && fr % 8 == 0) {   /* random play: hold a random control for a while */
            static int hold; if (--hold <= 0) { rseed ^= rseed << 13; rseed ^= rseed >> 17; rseed ^= rseed << 5;
                memset(&d, 0, sizeof d); unsigned r = rseed;
                d.dpad_right = (r & 3) != 0; d.dpad_left = (r & 3) == 0; d.btn_jump = (r >> 2) % 4 == 0; d.btn_shoot = (r >> 5) % 3 == 0;
                d.btn_confirm = (r >> 8) % 7 == 0; d.dpad_down = (r >> 14) % 9 == 0; hold = 1 + (r >> 17) % 6; } }
        { InputDevice dp = d; for (int k = 0; k < npress; k++) if (fr >= press[k] && fr < press[k] + 10) dp.btn_confirm = 1;
          input_update(&dp); }
        for (int k = 0; k < npoke; k++) if (pokes[k].frame == fr) M.ram[pokes[k].addr] = pokes[k].val;
        skip_part(fr);
        hostio_frame(lives);
        if (machine_run_frame() < 0 || trapped) { fprintf(stderr, "stopped at frame %ld\n", fr); return 2; }
        if (ach_verbose) { if (fr == 0) { A.enabled = 1; ach_init(NULL, CREATURES_VERSION); } ach_frame(lives); }
        for (int k = 0; k < nshot; k++) if (shots[k].frame == fr) write_ppm(shots[k].path);
    }
    fprintf(stderr, "ran %ld frames, pc $%04X, %llu cycles, side B files loaded %d (last %d)\n", frames, M.pc,
            (unsigned long long)M.cycles, game_files_loaded, game_last_file);
    if (sidlog) fclose(sidlog);
    if (dumpram) save64k(dumpram, M.ram);
    if (cimgpath) { save64k(cimgpath, cimg); fprintf(stderr, "code image: %lu opcode conflicts\n", machine_exec_conflicts); }
    if (covpath) save64k(covpath, cov);
    if (use_recomp) recomp_report();
    return 0;
}
