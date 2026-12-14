#include "settings.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

const char *const settings_action_names[ACT_COUNT] = { "left", "right", "up", "down", "jump", "shoot", "confirm", "pause", "menu" };

static const char *const default_keys[ACT_COUNT] = {
    "A, Left", "D, Right", "W, Up", "S, Down", "W, Up", "Space, Left Ctrl, Right Ctrl", "Return, Space", "P", "Escape" };
static const char *const default_pad[ACT_COUNT] = {
    "dpleft", "dpright", "dpup", "dpdown", "a", "x, b", "a", "back", "start" };

void settings_default(Settings *s) {
    memset(s, 0, sizeof *s);
    for (int i = 0; i < ACT_COUNT; i++) {
        snprintf(s->keys[i], SETTINGS_LIST, "%s", default_keys[i]);
        snprintf(s->pad[i], SETTINGS_LIST, "%s", default_pad[i]);
    }
    s->stick_deadzone = 8000; s->up_jumps = 1; s->unlimited_lives = 0; s->sid_model = 6581; s->volume = 100; s->music = 1;
    s->fullscreen = 0; s->scale = 3; s->crt = 0; s->integer_scale = 0; s->widescreen = 0; s->intro = 1; s->loading_seconds = 3; s->save_hiscores = 1; s->achievements = 1;
}

static char *trim(char *p) {
    while (isspace((unsigned char)*p)) p++;
    char *e = p + strlen(p);
    while (e > p && isspace((unsigned char)e[-1])) *--e = 0;
    return p;
}
static int clampi(long v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : (int)v; }
static int flag(const char *v) { return atoi(v) != 0 || !strcmp(v, "on") || !strcmp(v, "true") || !strcmp(v, "yes"); }

int settings_load(const char *path, Settings *s, int *bad) {
    FILE *f = fopen(path, "r");
    if (bad) *bad = 0;
    if (!f) return -1;
    char line[512], section[32] = "";
    while (fgets(line, sizeof line, f)) {
        for (char *c = line; *c; c++) if (*c == ';' || *c == '#') { *c = 0; break; }
        char *p = trim(line);
        if (!*p) continue;
        if (*p == '[') {
            char *e = strchr(p, ']');
            if (!e) { if (bad) (*bad)++; continue; }
            *e = 0; snprintf(section, sizeof section, "%s", trim(p + 1));
            for (char *c = section; *c; c++) *c = (char)tolower((unsigned char)*c);
            continue;
        }
        char *eq = strchr(p, '=');
        if (!eq) { if (bad) (*bad)++; continue; }
        *eq = 0;
        char *k = trim(p), *v = trim(eq + 1);
        for (char *c = k; *c; c++) *c = (char)tolower((unsigned char)*c);
        int known = 0;
        if (!strcmp(section, "keyboard") || !strcmp(section, "controller")) {
            for (int i = 0; i < ACT_COUNT; i++) if (!strcmp(k, settings_action_names[i])) {
                snprintf(section[0] == 'k' ? s->keys[i] : s->pad[i], SETTINGS_LIST, "%s", v); known = 1; }
            if (!strcmp(section, "controller") && !strcmp(k, "stick_deadzone")) { s->stick_deadzone = clampi(strtol(v, 0, 10), 0, 32767); known = 1; }
        } else if (!strcmp(section, "game")) {
            if (!strcmp(k, "up_jumps")) { s->up_jumps = flag(v); known = 1; }
            if (!strcmp(k, "unlimited_lives")) { s->unlimited_lives = flag(v); known = 1; }
        } else if (!strcmp(section, "sound")) {
            if (!strcmp(k, "sid_model")) { s->sid_model = atoi(v) == 8580 ? 8580 : 6581; known = 1; }
            if (!strcmp(k, "volume")) { s->volume = clampi(strtol(v, 0, 10), 0, 100); known = 1; }
            if (!strcmp(k, "music")) { s->music = flag(v); known = 1; }
        } else if (!strcmp(section, "extras")) {
            if (!strcmp(k, "intro")) { s->intro = flag(v); known = 1; }
            if (!strcmp(k, "loading_seconds")) { s->loading_seconds = clampi(strtol(v, 0, 10), 0, 10); known = 1; }
            if (!strcmp(k, "save_hiscores")) { s->save_hiscores = flag(v); known = 1; }
            if (!strcmp(k, "achievements")) { s->achievements = flag(v); known = 1; }
        } else if (!strcmp(section, "window")) {
            if (!strcmp(k, "fullscreen")) { s->fullscreen = flag(v); known = 1; }
            if (!strcmp(k, "scale")) { s->scale = clampi(strtol(v, 0, 10), 1, 8); known = 1; }
            if (!strcmp(k, "crt")) { s->crt = flag(v); known = 1; }
            if (!strcmp(k, "integer_scale")) { s->integer_scale = flag(v); known = 1; }
            if (!strcmp(k, "widescreen")) { s->widescreen = flag(v); known = 1; }
        }
        if (!known && bad) (*bad)++;
    }
    fclose(f);
    return 0;
}

int settings_save_default(const char *path) { Settings d; settings_default(&d); return settings_save(path, &d); }

int settings_save(const char *path, const Settings *d) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f,
        "; Creatures - settings. Delete this file to get the defaults back.\n"
        "; The pause menu (Esc / Start) changes most of these while playing.\n"
        ";\n"
        "; Keyboard: SDL key names, several separated by commas, e.g. \"Left Shift\", \"Keypad 8\", \"Right Alt\".\n"
        ";   Full list: https://wiki.libsdl.org/SDL2/SDL_Scancode (names as in SDL_GetScancodeName)\n"
        "; Controller: a b x y back start guide leftshoulder rightshoulder leftstick rightstick\n"
        ";   dpup dpdown dpleft dpright, lt rt (also Cross Circle Square Triangle LB RB LT RT). Buttons are named by position on an Xbox pad:\n"
        ";   a = bottom (Cross), b = right (Circle), x = left (Square), y = top (Triangle).\n"
        "; The left stick always moves.\n"
        ";\n"
        "; jump = up on the C64 joystick; shoot = fire. pause = the game's own pause (was RUN/STOP); menu = the port's pause menu.\n\n"
        "[keyboard]\n");
    for (int i = 0; i < ACT_COUNT; i++) fprintf(f, "%-8s = %s\n", settings_action_names[i], d->keys[i]);
    fprintf(f, "\n[controller]\n");
    for (int i = 0; i < ACT_COUNT; i++) fprintf(f, "%-8s = %s\n", settings_action_names[i], d->pad[i]);
    /* comments sit on their own lines, never after a value, so launchers that edit single lines read values cleanly */
    fprintf(f, "; 0..32767\nstick_deadzone = %d\n\n", d->stick_deadzone);
    fprintf(f, "[game]\n"
               "; 1 = up on the stick or D-pad also jumps, as on the original joystick (the jump button always does)\nup_jumps = %d\n"
               "; 1 = a lost life is given back\nunlimited_lives = %d\n\n",
               d->up_jumps, d->unlimited_lives);
    fprintf(f, "[sound]\n"
               "; 6581 (original C64, what the music was written for) or 8580 (C64C). F10 switches.\nsid_model = %d\n"
               "; 0..100\nvolume = %d\n"
               "; music in the levels (1) or sound effects only (0). Left/right on a \"get ready\" screen also switches it.\nmusic = %d\n\n",
               d->sid_model, d->volume, d->music);
    fprintf(f, "[window]\n"
               "; F11 or Alt+Enter switches\nfullscreen = %d\n"
               "; window size at start\nscale = %d\n"
               "; 1 = scanlines and a soft glow, like a TV of the time\ncrt = %d\n"
               "; 1 = only whole-number scaling (sharpest pixels, black edges)\ninteger_scale = %d\n"
               "; 1 = 16:9 with more of the level at the sides (the game itself runs exactly as the original). F9 switches.\nwidescreen = %d\n\n",
               d->fullscreen, d->scale, d->crt, d->integer_scale, d->widescreen);
    fprintf(f, "; additions of this port; the game itself is not changed by them\n[extras]\n"
               "; the cassette's loading screen and music when the program starts\nintro = %d\n"
               "; seconds the game's own \"LOADING\" screen (the island) stays up before each stage; fire skips it.\n"
               "; The original showed it while the tape loaded; 0 = load at once.\nloading_seconds = %d\n"
               "; keep the table of today's top heroes between sessions (creatures_save.txt)\nsave_hiscores = %d\n"
               "; achievements (kept in creatures_achievements.txt, and in RecompLauncher when started from it).\n"
               "; Games with unlimited lives unlock none.\nachievements = %d\n",
               d->intro, d->loading_seconds, d->save_hiscores, d->achievements);
    fclose(f);
    return 0;
}
