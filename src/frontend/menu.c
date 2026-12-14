#include "menu.h"
#include "hud/font.h"
#include <stdio.h>
#include <string.h>

enum { IT_RESUME, IT_LIVES, IT_UPJUMP, IT_WIDE, IT_CRT, IT_INTSCALE, IT_FULLSCREEN, IT_SID, IT_VOLUME, IT_MUSIC, IT_INTRO, IT_HISCORE, IT_ACH,
       IT_RESET, IT_QUIT, IT_COUNT };
static const char *const labels[IT_COUNT] = { "RESUME", "UNLIMITED LIVES", "UP ON STICK JUMPS", "WIDESCREEN", "CRT FILTER", "INTEGER SCALING",
    "FULLSCREEN", "SID CHIP", "VOLUME", "MUSIC", "LOADING SCREEN", "KEEP HIGH SCORES", "ACHIEVEMENTS", "RESTART GAME", "QUIT" };

void menu_open(Menu *m) { m->open = 1; m->sel = 0; m->repeat = 0; m->armed = -1; }

static void value(const Settings *s, int i, char *o, int n) {
    o[0] = 0;
    switch (i) {
    case IT_LIVES: snprintf(o, (size_t)n, "%s", s->unlimited_lives ? "ON" : "OFF"); break;
    case IT_UPJUMP: snprintf(o, (size_t)n, "%s", s->up_jumps ? "ON" : "OFF"); break;
    case IT_WIDE: snprintf(o, (size_t)n, "%s", s->widescreen ? "ON" : "OFF"); break;
    case IT_CRT: snprintf(o, (size_t)n, "%s", s->crt ? "ON" : "OFF"); break;
    case IT_INTSCALE: snprintf(o, (size_t)n, "%s", s->integer_scale ? "ON" : "OFF"); break;
    case IT_FULLSCREEN: snprintf(o, (size_t)n, "%s", s->fullscreen ? "ON" : "OFF"); break;
    case IT_SID: snprintf(o, (size_t)n, "%d", s->sid_model); break;
    case IT_MUSIC: snprintf(o, (size_t)n, "%s", s->music ? "ON" : "OFF"); break;
    case IT_VOLUME: snprintf(o, (size_t)n, "%d%%", s->volume); break;
    case IT_INTRO: snprintf(o, (size_t)n, "%s", s->intro ? "ON" : "OFF"); break;
    case IT_HISCORE: snprintf(o, (size_t)n, "%s", s->save_hiscores ? "ON" : "OFF"); break;
    case IT_ACH: snprintf(o, (size_t)n, "%s", s->achievements ? "ON" : "OFF"); break;
    }
}

/* change item i by dir (-1/+1; 0 = confirm) */
static int change(Settings *s, int i, int dir) {
    switch (i) {
    case IT_LIVES: s->unlimited_lives ^= 1; return MENU_CHANGED;
    case IT_UPJUMP: s->up_jumps ^= 1; return MENU_CHANGED;
    case IT_WIDE: s->widescreen ^= 1; return MENU_CHANGED;
    case IT_CRT: s->crt ^= 1; return MENU_CHANGED;
    case IT_INTSCALE: s->integer_scale ^= 1; return MENU_CHANGED;
    case IT_FULLSCREEN: s->fullscreen ^= 1; return MENU_CHANGED;
    case IT_SID: s->sid_model = s->sid_model == 6581 ? 8580 : 6581; return MENU_CHANGED;
    case IT_MUSIC: s->music ^= 1; return MENU_CHANGED;
    case IT_VOLUME: s->volume += (dir ? dir : 1) * 10; if (s->volume > 100) s->volume = dir ? 100 : 0; if (s->volume < 0) s->volume = 0; return MENU_CHANGED;
    case IT_INTRO: s->intro ^= 1; return MENU_CHANGED;
    case IT_HISCORE: s->save_hiscores ^= 1; return MENU_CHANGED;
    case IT_ACH: s->achievements ^= 1; return MENU_CHANGED;
    }
    return 0;
}

int menu_update(Menu *m, Settings *s, const InputDevice *d) {
    int r = MENU_NONE;
    #define EDGE(f) (d->f && !m->prev.f)
    int up = d->dpad_up || d->stick_y < -16000, down = d->dpad_down || d->stick_y > 16000;
    int left = d->dpad_left || d->stick_x < -16000, right = d->dpad_right || d->stick_x > 16000;
    int pup = m->prev.dpad_up || m->prev.stick_y < -16000, pdown = m->prev.dpad_down || m->prev.stick_y > 16000;
    int pleft = m->prev.dpad_left || m->prev.stick_x < -16000, pright = m->prev.dpad_right || m->prev.stick_x > 16000;
    /* held directions repeat after a short delay */
    int held = up || down || left || right;
    m->repeat = held ? m->repeat + 1 : 0;
    int rep = m->repeat > 20 && m->repeat % 5 == 0;
    int eu = (up && !pup) || (up && rep), ed = (down && !pdown) || (down && rep);
    int el = (left && !pleft) || (left && rep), er = (right && !pright) || (right && rep);
    /* confirm only: jump is W/Up on the keyboard, so it would also move the selection. A key bound to both confirm
     * and shoot (Space) confirms. */
    int ok = EDGE(btn_confirm), back = EDGE(btn_menu) || (EDGE(btn_shoot) && !d->btn_confirm);
    if (eu) m->sel = (m->sel + IT_COUNT - 1) % IT_COUNT;
    if (ed) m->sel = (m->sel + 1) % IT_COUNT;
    if (m->armed != m->sel) m->armed = -1;      /* moving away cancels "press again" */
    if (el) r |= change(s, m->sel, -1);
    if (er) r |= change(s, m->sel, +1);
    if (ok) {
        if (m->sel == IT_RESUME) { m->open = 0; r |= MENU_CLOSED; }
        else if ((m->sel == IT_QUIT || m->sel == IT_RESET) && m->armed != m->sel) m->armed = m->sel;   /* ask once more */
        else if (m->sel == IT_QUIT) r |= MENU_QUIT;
        else if (m->sel == IT_RESET) { m->open = 0; r |= MENU_CLOSED | MENU_RESET; }
        else r |= change(s, m->sel, 0);
    }
    if (back) { m->open = 0; r |= MENU_CLOSED; }
    m->prev = *d;
    return r;
    #undef EDGE
}

static void px(uint8_t *fb, int pitch, int w, int h, int x, int y, uint8_t c) {
    if (x >= 0 && y >= 0 && x < w && y < h) fb[y * pitch + x] = c;
}

/* a panel in the game's own colours: black, a light green edge with darker green outside it, rounded corners */
static void panel(uint8_t *fb, int pitch, int w, int h, int x, int y, int bw, int bh) {
    for (int yy = 0; yy < bh; yy++) for (int xx = 0; xx < bw; xx++) {
        int d = xx < yy ? xx : yy, e = bw - 1 - xx, f = bh - 1 - yy;
        if (e < d) d = e;
        if (f < d) d = f;
        int corner = (xx < 3 || xx > bw - 4) && (yy < 3 || yy > bh - 4);
        int cx = xx < 3 ? 3 - xx : xx > bw - 4 ? xx - (bw - 4) : 0, cy = yy < 3 ? 3 - yy : yy > bh - 4 ? yy - (bh - 4) : 0;
        if (corner && cx * cx + cy * cy > 9) continue;
        uint8_t c = d < 1 ? 5 : d < 3 ? 13 : d < 4 ? 5 : 0;
        px(fb, pitch, w, h, x + xx, y + yy, c);
    }
}

void menu_draw(const Menu *m, const Settings *s, uint8_t *fb, int pitch, int w, int h, int x0) {
    /* dim the picture: every colour to a darker one */
    static const uint8_t dim[16] = { 0, 11, 9, 11, 9, 9, 0, 8, 9, 0, 2, 0, 11, 5, 6, 12 };
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) fb[y * pitch + x] = dim[fb[y * pitch + x] & 15];
    int cx = x0 + 192, bw = 236, bx = cx - bw / 2;
    int bh = IT_COUNT * 12 + 44, by = 136 - bh / 2;
    char v[32];
    panel(fb, pitch, w, h, bx, by, bw, bh);
    const char *title = "PAUSED";
    font_draw(fb, pitch, w, h, cx - font_text_width(title) / 2, by + 12, title, 7, 9);
    for (int i = 0; i < IT_COUNT; i++) {
        int y = by + 30 + i * 12, sel = i == m->sel;
        if (sel) for (int yy = y - 2; yy < y + 9; yy++) for (int xx = bx + 6; xx < bx + bw - 6; xx++) px(fb, pitch, w, h, xx, yy, 4);
        font_draw(fb, pitch, w, h, bx + 12, y, labels[i], sel ? 1 : 15, -1);
        value(s, i, v, sizeof v);
        if (i == m->armed) snprintf(v, sizeof v, "PRESS AGAIN");
        if (v[0]) font_draw(fb, pitch, w, h, bx + bw - 12 - font_text_width(v), y, v, i == m->armed ? 10 : sel ? 7 : 13, -1);
    }
}
