/* Creatures - native port, SDL2 front end.
 *
 * First run: give it the two .tap images of your own cassette (side A and side B): on the command line, dropped
 * onto the program, in its folder, or with --game <folder>. They are played once on the emulated C64 (about half
 * a minute) and the result is kept in creatures_tape.bin / creatures_loader.bin; after that the game starts at once.
 *
 * Keys: F11 / Alt+Enter = fullscreen, F9 = widescreen, F10 = 6581/8580 SID, F12 = problem report. Controls: see input.h, settings.c.
 */
#include <SDL.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif
#include "c64/machine.h"
#include "c64/vic.h"
#include "game/game.h"
#include "game/hostio.h"
#include "game/achievements.h"
#include "game/recomp.h"
#include "game/widescreen.h"
#include "input.h"
#include "audio/resid_shim.h"
#include "assets/tape.h"
#include "settings.h"
#include "frontend/menu.h"
#include "hud/font.h"
#include "frontend/icon_data.h"
/* fire on a fresh press ends the wait on the game's "LOADING" screen (game_load_hold_frames) */
static int load_skip(void) {
    static int was = 1;
    int now = !(input_joy_menu() & 0x10);
    int press = now && !was; was = now;
    return press;
}

#define TITLE "Creatures"
void platform_input_open(void);
void platform_input_configure(const Settings *s, char *warn, int warnlen);
void platform_input_event(const SDL_Event *e);
void platform_input_poll(int to_game);
const InputDevice *platform_input_last(void);
const char *platform_confirm_label(void);

#define SAMPLE_RATE 48000
#define MAX_SIDW 8192

static TapeAssets TA;
static struct { uint64_t cyc; u8 reg, val; } sidw[MAX_SIDW];
static int nsidw;
static ResidShim *sid;
static int sid_model = 6581;

static void on_sid_write(u8 reg, u8 val, uint64_t cyc) {
    if (nsidw < MAX_SIDW) { sidw[nsidw].cyc = cyc; sidw[nsidw].reg = reg; sidw[nsidw].val = val; nsidw++; }
}
static SDL_Window *win; static SDL_Renderer *ren;
static void on_trap(const char *why, u16 pc) {
    char msg[160]; snprintf(msg, sizeof msg, "Emulation trap: %s at $%04X", why, pc);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, TITLE, msg, win);
}

static int ends_with(const char *s, const char *e) { size_t n = strlen(s), m = strlen(e); return n >= m && !SDL_strcasecmp(s + n - m, e); }

/* first-run extraction plays the whole cassette through the emulator: show progress */
static void progress(const char *what, int pct) {
    char t[128]; snprintf(t, sizeof t, TITLE " - reading your cassette (first run only): %s %d%%", what, pct);
    SDL_SetWindowTitle(win, t);
    SDL_PumpEvents();
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255); SDL_RenderClear(ren);
    SDL_Rect frame = { 40, VIC_FB_H / 2 - 8, 280, 16 }, bar = { 42, VIC_FB_H / 2 - 6, 276 * pct / 100, 12 };
    SDL_SetRenderDrawColor(ren, 0x55, 0xA0, 0x49, 255); SDL_RenderFillRect(ren, &frame);   /* C64 green on black */
    SDL_SetRenderDrawColor(ren, 0x94, 0xE0, 0x89, 255); SDL_RenderFillRect(ren, &bar);
    SDL_RenderPresent(ren);
}

/* the .tap files in a folder */
#ifdef _WIN32
#include <windows.h>
static int list_taps(const char *dir, char out[][1024], int max) {
    char pat[1100]; snprintf(pat, sizeof pat, "%s*.tap", dir);
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd); int n = 0;
    if (h == INVALID_HANDLE_VALUE) return 0;
    do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && n < max) snprintf(out[n++], 1024, "%s%s", dir, fd.cFileName); } while (FindNextFileA(h, &fd));
    FindClose(h); return n;
}
#else
#include <dirent.h>
static int list_taps(const char *dir, char out[][1024], int max) {
    DIR *d = opendir(dir); struct dirent *e; int n = 0;
    if (!d) return 0;
    while ((e = readdir(d)) && n < max) if (ends_with(e->d_name, ".tap")) snprintf(out[n++], 1024, "%s%s", dir, e->d_name);
    closedir(d); return n;
}
#endif

/* find side A among the .tap files, then the side B that goes with it; returns 0 and fills TA */
static int extract_from_folder(const char *dir, char *err, int errlen) {
    static char taps[16][1024]; int n = list_taps(dir, taps, 16);
    for (int a = 0; a < n; a++) {
        if (!tape_is_side_a(taps[a])) continue;
        for (int b = 0; b < n; b++) if (b != a && !tape_is_side_a(taps[b]))
            if (!tape_extract(taps[a], taps[b], &TA, progress, err, errlen)) return 0;
    }
    if (n && !err[0]) snprintf(err, (size_t)errlen, "the .tap files there are not the Creatures cassette");
    return 1;
}

static void make_dir(const char *p) {
#ifdef _WIN32
    _mkdir(p);
#else
    mkdir(p, 0755);
#endif
}

/* RecompLauncher's one-time setup step: --prepare --data DIR side_a.tap side_b.tap
 * reads the cassette into DIR without opening a window, reporting "progress <0..1> <text>" lines;
 * a tape that is not right is reported as "wrong-input <id> <reason>" with a non-zero exit */
static void prepare_progress(const char *what, int pct) {
    printf("progress %.2f Reading your cassette: %s\n", pct / 100.0, what); fflush(stdout);
}
static int prepare(const char *data, int argc, char **argv) {
    char tpath[1100], lpath[1100], err[256] = "", err2[256] = "";
    snprintf(tpath, sizeof tpath, "%screatures_tape.bin", data);
    snprintf(lpath, sizeof lpath, "%screatures_loader.bin", data);
    const char *taps[2] = {0}; int nt = 0;
    for (int i = 1; i < argc; i++) if (ends_with(argv[i], ".tap") && nt < 2) taps[nt++] = argv[i];
    if (nt < 2) {
        printf("wrong-input %s both sides of the cassette are needed (two .tap files)\n", nt ? "side_b" : "side_a");
        return 3;
    }
    if (!tape_assets_load(tpath, &TA) && (tape_loader_load(lpath), tape_loader_valid)) {
        printf("progress 1 Already built\n"); return 0;
    }
    printf("progress 0 Reading your cassette\n"); fflush(stdout);
    if (tape_extract(taps[0], taps[1], &TA, prepare_progress, err, sizeof err) &&
        tape_extract(taps[1], taps[0], &TA, prepare_progress, err2, sizeof err2)) {   /* either order */
        /* side A is recognised by its boot header; if neither file has it, side A is the one to pick again */
        int have_a = tape_is_side_a(taps[0]) || tape_is_side_a(taps[1]);
        printf("wrong-input %s %s\n", have_a ? "side_b" : "side_a", have_a ? (strncmp(err, "side A", 6) ? err : err2) : "this is not side A of the Creatures cassette");
        return 3;
    }
    if (tape_assets_save(tpath, &TA) || tape_loader_save(lpath)) { printf("could not write to %s\n", data); return 4; }
    printf("progress 1 Ready to play\n");
    return 0;
}

static int load_or_extract(const char *base, const char *data, int argc, char **argv) {
    char tpath[1100], lpath[1100], err[256] = "";
    snprintf(tpath, sizeof tpath, "%screatures_tape.bin", data);
    snprintf(lpath, sizeof lpath, "%screatures_loader.bin", data);
    const char *taps[2] = {0}; int nt = 0;
    const char *gdir = NULL;   /* --game <folder>: a folder holding both .tap files */
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--game") && i + 1 < argc && !ends_with(argv[i + 1], ".tap")) { gdir = argv[++i]; continue; }
        if (ends_with(argv[i], ".tap") && nt < 2) taps[nt++] = argv[i];
    }
    int have = !tape_assets_load(tpath, &TA);
    if (have) tape_loader_load(lpath);
    if (have && tape_loader_valid) return 0;   /* read on an earlier start (a launcher passes the tapes every time) */
    if (nt == 2) {
        if (tape_extract(taps[0], taps[1], &TA, progress, err, sizeof err) &&
            tape_extract(taps[1], taps[0], &TA, progress, err, sizeof err)) {   /* either order */
            char msg[400]; snprintf(msg, sizeof msg, "Could not read the cassette images:\n%s", err);
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, TITLE, msg, win); return 1;
        }
        tape_assets_save(tpath, &TA); tape_loader_save(lpath); return 0;
    }
    char gd[1024] = "";
    if (gdir) { size_t L = strlen(gdir); snprintf(gd, sizeof gd, "%s%s", gdir, (L && (gdir[L-1] == '/' || gdir[L-1] == '\\')) ? "" : "/"); }
    const char *dir = gdir ? gd : base;
    if (!extract_from_folder(dir, err, sizeof err)) { tape_assets_save(tpath, &TA); tape_loader_save(lpath); return 0; }
    if (have) return 0;   /* an older data file without the loading screen: play without it */
    {   /* nothing to start from: say exactly what is needed and where */
        static char found[16][1024]; int ntap = list_taps(dir, found, 16);
        char msg[2600];
        snprintf(msg, sizeof msg,
            TITLE " needs your own copy of the original 1990 Thalamus cassette.\n\n"
            "WHAT TO DO\n"
            "1. Get the two tape image files of the cassette (.tap files): one for side A and one for side B.\n"
            "   The file names do not matter.\n"
            "2. Put both .tap files in this folder:\n\n   %s\n\n"
            "3. Start " TITLE " again. The first start reads the tapes (about half a minute);\n"
            "   after that the game starts straight away.\n\n"
            "%s%s%s"
            "This program contains no game data, so it cannot run without them.\n"
            "Details and the checksums of known good files: README.md",
            dir,
            ntap ? "Found .tap files here, but they could not be used:\n   " : "No .tap files were found in that folder.\n\n",
            ntap ? (err[0] ? err : "they are not both sides of the Creatures cassette") : "",
            ntap ? "\n\n" : "");
        fputs(msg, stderr); fputs("\n", stderr);
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, TITLE " - game files needed", msg, win);
    }
    return 1;
}

/* creatures_save.txt: the high-score table ("hiscores = " 68 hex bytes) */
static char save_path[1100];
static int hiscores_loaded;
static void hiscores_restore(int on) {
    hiscores_loaded = 0;
    if (!on) return;
    FILE *f = fopen(save_path, "r"); if (!f) return;
    char line[512]; uint8_t t[GAME_HI_BYTES];
    while (fgets(line, sizeof line, f)) {
        if (strncmp(line, "hiscores = ", 11)) continue;
        int ok = 1;
        for (int i = 0; i < GAME_HI_BYTES && ok; i++) { unsigned v; if (sscanf(line + 11 + i * 2, "%2x", &v) != 1) ok = 0; else t[i] = (uint8_t)v; }
        if (ok && hostio_hiscores_set(t)) hiscores_loaded = 1;
    }
    fclose(f);
}
static void hiscores_store(int on) {
    uint8_t t[GAME_HI_BYTES];
    if (!on || !hostio_hiscores_get(t)) return;
    FILE *f = fopen(save_path, "w"); if (!f) return;
    fprintf(f, "; Creatures - kept by the port: today's top heroes (scores, then names, as in the game's memory)\nhiscores = ");
    for (int i = 0; i < GAME_HI_BYTES; i++) fprintf(f, "%02x", t[i]);
    fprintf(f, "\n"); fclose(f);
}

/* keep the table on disk whenever it changes (a crash or a pulled plug loses nothing) */
static void hiscores_watch(int on) {
    static uint8_t last[GAME_HI_BYTES]; static int have_last;
    uint8_t t[GAME_HI_BYTES];
    if (!on || !hostio_hiscores_get(t)) return;
    if (have_last && !memcmp(t, last, sizeof t)) return;
    if (have_last) hiscores_store(on);
    memcpy(last, t, sizeof t); have_last = 1;
}

/* The C64 character ROM, if the player has one (from VICE, say: C64/chargen): side A's loading picture is drawn
 * with its characters. Looked for in the data folder and next to the program. Without it there is no loading screen. */
static uint8_t chargen[4096];
static int load_chargen(const char *const *dirs, int ndirs) {
    static const char *const names[] = { "chargen", "chargen.bin", "chargen.rom", "chargen-901225-01.bin", "characters.901225-01.bin" };
    for (int d = 0; d < ndirs; d++) for (unsigned n = 0; n < sizeof names / sizeof *names; n++) {
        char p[1200]; snprintf(p, sizeof p, "%s%s", dirs[d], names[n]);
        FILE *f = fopen(p, "rb"); if (!f) continue;
        size_t got = fread(chargen, 1, sizeof chargen, f); int more = fgetc(f) != EOF; fclose(f);
        /* 4096 bytes; the '@' (screen code 0) of every C64 character ROM starts with $3C $66 $6E */
        if (got == sizeof chargen && !more && chargen[0] == 0x3C && chargen[1] == 0x66 && chargen[2] == 0x6E) { vic_chargen = chargen; return 1; }
    }
    return 0;
}

static void boot(int save_hiscores) {
    game_boot_tape(&TA); recomp_install();
    hiscores_restore(save_hiscores);
}

int main(int argc, char **argv) {
    char *base = SDL_GetBasePath(); if (!base) base = SDL_strdup("./");
    {   /* inside an AppImage the program's folder is a read-only mount: use the folder the AppImage is in */
        const char *ai = getenv("APPIMAGE"); const char *sl = ai ? strrchr(ai, '/') : NULL;
        if (sl) { size_t l = (size_t)(sl - ai) + 1; char *b = SDL_malloc(l + 1); memcpy(b, ai, l); b[l] = 0; SDL_free(base); base = b; }
        else if (getenv("APPDIR")) {
            const char *ad = getenv("APPDIR"); size_t l = strlen(ad); char *b = SDL_malloc(l + 2);
            memcpy(b, ad, l); b[l] = '/'; b[l + 1] = 0; SDL_free(base); base = b;
        }
    }
    /* settings, saves and the prepared game data: --data DIR, else RecompLauncher's data folder, else next to the program */
    static char data[1024]; const char *dd = getenv("RECOMPLAUNCHER_DATA");
    for (int i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "--data")) dd = argv[i + 1];
    if (dd && *dd) {
        size_t l = strlen(dd); int sep = dd[l - 1] == '/' || dd[l - 1] == '\\';
        snprintf(data, sizeof data, "%s%s", dd, sep ? "" : "/");
        make_dir(data);
    } else snprintf(data, sizeof data, "%s", base);
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--prepare")) { int rc = prepare(data, argc, argv); fflush(stdout); return rc; }   /* no window */
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) < 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    static Settings cfg; char ini[1100]; int bad = 0;
    settings_default(&cfg);
    snprintf(ini, sizeof ini, "%screatures.ini", data);
    if (settings_load(ini, &cfg, &bad) < 0) settings_save_default(ini);
    snprintf(save_path, sizeof save_path, "%screatures_save.txt", data);
    { char ap[1100]; snprintf(ap, sizeof ap, "%screatures_achievements.txt", data);
      A.enabled = cfg.achievements; ach_init(ap, CREATURES_VERSION); }
    sid_model = cfg.sid_model;
    hostio_music = cfg.music;
    game_load_hold_frames = cfg.loading_seconds * 50;   /* PAL frames */
    game_load_skip = load_skip;

    /* the window: the scale asked for, but no bigger than the screen; on a Steam Deck, or in its game mode, fullscreen */
    int win_scale = cfg.scale, wbase = cfg.widescreen ? 480 : 360;
    SDL_Rect usable;
    if (!SDL_GetDisplayUsableBounds(0, &usable))
        while (win_scale > 1 && (wbase * win_scale > usable.w || VIC_FB_H * win_scale > usable.h)) win_scale--;
    const char *deck = getenv("SteamDeck"), *steamos = getenv("SteamOS");
    if ((deck && deck[0] == '1') || (steamos && steamos[0] == '1') || getenv("GAMESCOPE_WAYLAND_DISPLAY")) cfg.fullscreen = 1;
    win = SDL_CreateWindow(TITLE, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, wbase * win_scale, VIC_FB_H * win_scale,
                           SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (cfg.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    if (win) {   /* window icon (the .exe icon is set by creatures.rc on Windows) */
        SDL_Surface *ic = SDL_CreateRGBSurfaceWithFormatFrom((void *)creatures_icon_rgba, 64, 64, 32, 64 * 4, SDL_PIXELFORMAT_RGBA32);
        if (ic) { SDL_SetWindowIcon(win, ic); SDL_FreeSurface(ic); }
    }
    if (win) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    if (win && !ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);   /* no GPU driver: still playable */
    SDL_Texture *tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, VIC_WFB_W, VIC_FB_H) : NULL;
    SDL_Texture *crt_tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, VIC_WFB_W, VIC_FB_H * 3) : NULL;
    if (crt_tex) SDL_SetTextureScaleMode(crt_tex, SDL_ScaleModeLinear);   /* the soft part of the CRT look */
    if (!tex) {
        char msg[300]; snprintf(msg, sizeof msg, "Could not open a window: %s", SDL_GetError());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, TITLE, msg, NULL); return 1;
    }
    /* PAL C64 pixels are slightly narrow (aspect ~0.936): 384 px wide shows as ~360 square px, the 512 px
     * widescreen picture as ~480 (16:9 at 272 lines) */
    widescreen_set(cfg.widescreen);
    SDL_RenderSetLogicalSize(ren, cfg.widescreen ? 480 : 360, VIC_FB_H);
    SDL_RenderSetIntegerScale(ren, cfg.integer_scale ? SDL_TRUE : SDL_FALSE);
    if (load_or_extract(base, data, argc, argv)) return 2;   /* exit code 2: game files missing (see recomplauncher.json) */
    SDL_SetWindowTitle(win, TITLE);

    SDL_AudioSpec want = {0}, have = {0};
    int have_audio = SDL_InitSubSystem(SDL_INIT_AUDIO) == 0;   /* no sound device: the game still runs (timer pacing) */
    want.freq = SAMPLE_RATE; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = 1024;
    SDL_AudioDeviceID dev = have_audio ? SDL_OpenAudioDevice(NULL, 0, &want, &have, 0) : 0;
    sid = resid_create(PAL_CPU_HZ, SAMPLE_RATE, sid_model);
    if (dev) SDL_PauseAudioDevice(dev, 0);

    platform_input_open();
    {   /* report creatures.ini problems once, without stopping the game */
        static char warn[2048]; platform_input_configure(&cfg, warn, sizeof warn);
        if (bad) { size_t l = strlen(warn); snprintf(warn + l, sizeof warn - l, "%d line(s) not understood.\n", bad); }
        if (warn[0]) { fputs(warn, stderr); char msg[2300]; snprintf(msg, sizeof msg, "Some settings in creatures.ini were ignored:\n\n%s", warn);
                       SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, TITLE, msg, win); }
    }
    hostio_install();
    { const char *dirs[2] = { data, base }; load_chargen(dirs, 2); }
    int intro = cfg.intro && tape_loader_valid && vic_chargen;
    boot(cfg.save_hiscores);
    if (intro) {   /* the cassette's loading screen: the loader keeps waiting for the tape, its music keeps playing */
        M = tape_loader_snapshot; machine_tape_insert(NULL, 0, 0); machine_tape_play(0); machine_hooks_off = 1;
    }
    vic_reset();
    machine_interp_instr = 0;
    H.end_of_line = vic_end_of_line; H.sid_write = on_sid_write; H.trap = on_trap;

    static int16_t abuf[SAMPLE_RATE / 25];
    uint64_t frame_start_cycle = M.cycles;   /* SID writes are timed against this */
    double frame_ticks = (double)SDL_GetPerformanceFrequency() * PAL_CYCLES_PER_FRAME / PAL_CPU_HZ, next_tick = (double)SDL_GetPerformanceCounter();
    /* automated smoke test: CREATURES_SMOKE_FRAMES=n runs n frames and exits (CREATURES_SMOKE_SHOT=file.ppm saves the last frame) */
    const char *smoke = SDL_getenv("CREATURES_SMOKE_FRAMES"); long smoke_frames = smoke ? atol(smoke) : 0, frames_run = 0;
    const char *smk2 = SDL_getenv("CREATURES_SMOKE_START"); long smoke_start = smk2 ? atol(smk2) : 0;   /* test: 'press' start at this frame */
    int running = 1;
    static Menu menu; static uint8_t shown[VIC_FB_H][VIC_WFB_W];
    static Uint32 argb[VIC_FB_H * 3][VIC_WFB_W];
    int menu_was_held = 0;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            platform_input_event(&e);
            if (e.type == SDL_QUIT) running = 0;
            if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                SDL_Keycode k = e.key.keysym.sym;
                if (k == SDLK_F11 || (k == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT))) {
                    cfg.fullscreen = !cfg.fullscreen;
                    SDL_SetWindowFullscreen(win, cfg.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                }
                if (k == SDLK_F9) {   /* widescreen on/off */
                    cfg.widescreen = !cfg.widescreen; widescreen_set(cfg.widescreen);
                    SDL_RenderSetLogicalSize(ren, cfg.widescreen ? 480 : 360, VIC_FB_H);
                }
                if (k == SDLK_F12) {   /* problem report: the whole machine and the picture, for the developer to load */
                    char sp[1100]; time_t now = time(NULL); struct tm *lt = localtime(&now);
                    snprintf(sp, sizeof sp, "%screatures_report_%04d%02d%02d_%02d%02d%02d.bin", data, lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday, lt->tm_hour, lt->tm_min, lt->tm_sec);
                    FILE *f = fopen(sp, "wb");
                    if (f) {
                        uint32_t sz = sizeof M, ver = 1;
                        fwrite("CREATSNP", 1, 8, f); fwrite(&ver, 4, 1, f); fwrite(&sz, 4, 1, f); fwrite(&M, sizeof M, 1, f);
                        fwrite(&cfg, sizeof cfg, 1, f); fwrite(shown, sizeof shown, 1, f); fclose(f);
                        char msg[1300]; snprintf(msg, sizeof msg, "Saved a problem report:\n%s\n\nPlease send this file to the developer.", sp);
                        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, TITLE, msg, win);
                    }
                }
                if (k == SDLK_F10) { sid_model = cfg.sid_model = sid_model == 6581 ? 8580 : 6581; resid_destroy(sid); sid = resid_create(PAL_CPU_HZ, SAMPLE_RATE, sid_model);
                    for (int r = 0; r < 25; r++) resid_write(sid, (u8)r, M.sid[r]); }
            }
            if (e.type == SDL_DROPFILE) SDL_free(e.drop.file);
        }
        platform_input_poll(!menu.open && !intro);
        const InputDevice *in = platform_input_last();
        if (intro && !menu.open) {   /* any of confirm / jump / shoot starts the game */
            static int was = 1;
            int now = in->btn_confirm || in->btn_jump || in->btn_shoot || (smoke_start && frames_run == smoke_start);
            if (now && !was) {
                intro = 0; machine_hooks_off = 0;
                boot(cfg.save_hiscores);
                vic_reset(); frame_start_cycle = M.cycles;
                resid_destroy(sid); sid = resid_create(PAL_CPU_HZ, SAMPLE_RATE, sid_model);
                for (int r = 0; r < 25; r++) resid_write(sid, (u8)r, M.sid[r]);
            }
            was = now;
        }
        if (!menu.open && in->btn_menu && !menu_was_held) { menu_open(&menu); menu.prev = *in; }
        else if (menu.open) {
            int r = menu_update(&menu, &cfg, in);
            if (r & MENU_CHANGED) {   /* apply at once */
                if (widescreen_on() != cfg.widescreen) { widescreen_set(cfg.widescreen); SDL_RenderSetLogicalSize(ren, cfg.widescreen ? 480 : 360, VIC_FB_H); }
                SDL_RenderSetIntegerScale(ren, cfg.integer_scale ? SDL_TRUE : SDL_FALSE);
                SDL_SetWindowFullscreen(win, cfg.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                input_cfg.up_jumps_in_play = cfg.up_jumps;
                if (cfg.music != hostio_music) hostio_set_music(cfg.music);
                if (cfg.sid_model != sid_model) { sid_model = cfg.sid_model; resid_destroy(sid); sid = resid_create(PAL_CPU_HZ, SAMPLE_RATE, sid_model);
                    for (int rr = 0; rr < 25; rr++) resid_write(sid, (u8)rr, M.sid[rr]); }
            }
            if (r & MENU_RESET) {
                if (!intro) hiscores_store(cfg.save_hiscores);
                boot(cfg.save_hiscores);
                intro = 0; machine_hooks_off = 0;
                vic_reset(); frame_start_cycle = M.cycles;
            }
            if (r & MENU_QUIT) running = 0;
            if (r & (MENU_CLOSED | MENU_QUIT)) settings_save(ini, &cfg);
        }
        menu_was_held = in->btn_menu;

        int na = 0;
        if (!menu.open) {
            nsidw = 0;
            if (!intro) hostio_frame(cfg.unlimited_lives);
            if (hostio_music >= 0 && hostio_music != cfg.music) { cfg.music = hostio_music; settings_save(ini, &cfg); }   /* left/right on "get ready" */
            if (machine_run_frame() < 0) break;
            if (!intro) { A.enabled = cfg.achievements; ach_frame(cfg.unlimited_lives); }
            if (!intro && M.frame % 50 == 0) hiscores_watch(cfg.save_hiscores);

            /* audio: replay this frame's SID writes at their cycle positions */
            uint64_t t = frame_start_cycle;
            for (int i = 0; i < nsidw; i++) {
                int dc = (int)(sidw[i].cyc - t);
                if (dc > 0) na += resid_clock(sid, dc, abuf + na, (int)(sizeof abuf / 2) - na);
                resid_write(sid, sidw[i].reg, sidw[i].val); t = sidw[i].cyc;
            }
            if (M.cycles > t) na += resid_clock(sid, (int)(M.cycles - t), abuf + na, (int)(sizeof abuf / 2) - na);
            frame_start_cycle = M.cycles;
            if (cfg.volume < 100) for (int i = 0; i < na; i++) abuf[i] = (int16_t)(abuf[i] * cfg.volume / 100);
        } else {
            na = SAMPLE_RATE / 50; memset(abuf, 0, (size_t)na * 2);   /* silence keeps the pacing steady */
        }
        if (dev) SDL_QueueAudio(dev, abuf, (Uint32)na * 2);

        /* video: the emulated picture, then the port's own text on top (never in the C64's own picture) */
        int w = vic_wide ? VIC_WFB_W : VIC_FB_W, x0 = vic_wide ? VIC_WIDE_EXT : 0;
        for (int y = 0; y < VIC_FB_H; y++) memcpy(shown[y], vic_wide ? vic_wfb[y] : vic_fb[y], (size_t)w);
        if (intro) {   /* the start prompt in the border under the loading picture */
            char msg[48]; snprintf(msg, sizeof msg, "PRESS %s TO PLAY", platform_confirm_label());
            int tw = font_text_width(msg), cx = x0 + VIC_FB_X0 + 160;
            for (int y = VIC_FB_H - 16; y < VIC_FB_H - 3; y++) for (int x = cx - tw / 2 - 4; x < cx + tw / 2 + 4; x++) shown[y][x] = 0;
            font_draw(&shown[0][0], VIC_WFB_W, w, VIC_FB_H, cx - tw / 2, VIC_FB_H - 13, msg, 13, -1);
        }
        if (!intro) ach_draw(&shown[0][0], VIC_WFB_W, w, VIC_FB_H, x0);
        if (menu.open) menu_draw(&menu, &cfg, &shown[0][0], VIC_WFB_W, w, VIC_FB_H, x0);
        SDL_Texture *use = cfg.crt && crt_tex ? crt_tex : tex;
        int lines = use == crt_tex ? VIC_FB_H * 3 : VIC_FB_H;
        if (use == crt_tex) {
            /* CRT: each line becomes two bright lines and a dark one; colours bleed a little sideways */
            static Uint32 mix[4096][2]; static int mix_ready;
            if (!mix_ready) {
                for (int i = 0; i < 4096; i++) {
                    Uint32 c = vic_palette[i >> 8], l = vic_palette[(i >> 4) & 15], r = vic_palette[i & 15], o = 0;
                    for (int sh = 0; sh < 24; sh += 8) o |= (Uint32)((((c >> sh) & 255) * 6 + ((l >> sh) & 255) + ((r >> sh) & 255)) / 8) << sh;
                    mix[i][0] = 0xFF000000u | o;
                    mix[i][1] = 0xFF000000u | (((o >> 1) & 0x7F7F7Fu) - ((o >> 3) & 0x1F1F1Fu));
                }
                mix_ready = 1;
            }
            for (int y = 0; y < VIC_FB_H; y++) {
                const uint8_t *row = shown[y];
                for (int x = 0; x < w; x++) {
                    int i = (row[x] & 15) << 8 | (row[x > 0 ? x - 1 : x] & 15) << 4 | (row[x + 1 < w ? x + 1 : x] & 15);
                    argb[y * 3][x] = argb[y * 3 + 1][x] = mix[i][0];
                    argb[y * 3 + 2][x] = mix[i][1];
                }
            }
        } else {
            for (int y = 0; y < VIC_FB_H; y++) for (int x = 0; x < w; x++) argb[y][x] = 0xFF000000u | vic_palette[shown[y][x] & 15];
        }
        SDL_Rect src = { 0, 0, w, lines };
        SDL_UpdateTexture(use, &src, argb, (int)sizeof argb[0]);
        SDL_RenderClear(ren); SDL_RenderCopy(ren, use, &src, NULL); SDL_RenderPresent(ren);

        /* pacing: the C64 runs at 50.12 Hz; keep about 3 frames of audio queued */
        if (dev) while (SDL_GetQueuedAudioSize(dev) > (Uint32)(SAMPLE_RATE / 50 * 2 * 3)) SDL_Delay(1);
        else {
            next_tick += frame_ticks;
            double now = (double)SDL_GetPerformanceCounter();
            if (next_tick > now) SDL_Delay((Uint32)((next_tick - now) * 1000.0 / (double)SDL_GetPerformanceFrequency()));
            else if (now - next_tick > frame_ticks * 5) next_tick = now;   /* fell far behind: don't race to catch up */
        }
        if (smoke_frames && ++frames_run >= smoke_frames) {
            const char *shot = SDL_getenv("CREATURES_SMOKE_SHOT");
            FILE *f = shot ? fopen(shot, "wb") : NULL;
            if (f) {
                fprintf(f, "P6\n%d %d\n255\n", w, VIC_FB_H);
                for (int y = 0; y < VIC_FB_H; y++) for (int x = 0; x < w; x++) {
                    u32 c = vic_palette[shown[y][x] & 15]; fputc((int)(c >> 16) & 255, f); fputc((int)(c >> 8) & 255, f); fputc((int)c & 255, f); }
                fclose(f);
            }
            fprintf(stderr, "smoke test: %ld frames, audio device %u (%d Hz), recompiled %.2f%%\n", frames_run, (unsigned)dev, have.freq,
                    100.0 * recomp_native_fraction());
            running = 0;
        }
    }
    if (!intro) hiscores_store(cfg.save_hiscores);
    settings_save(ini, &cfg);
    resid_destroy(sid);
    if (dev) SDL_CloseAudioDevice(dev);
    SDL_Quit();
    return 0;
}
