/* Widescreen: the playfield is a window onto the level, so the columns either side of it can be drawn from the
 * level the way the game draws its new columns ($2718-$28A0):
 *
 *   level map    6 rows of tile numbers, row k at the address in $8709 + 2k (192 bytes per row); $8B95 columns.
 *                A column whose entry in row 0 has bit 7 set is a trigger (enemy waves, colours): it takes no
 *                room on screen, so screen columns follow the other columns.
 *   tiles        4x4 characters, row by row; tile t at ($B000 + t) | ($B060 + t) << 8
 *   colour       per-character table at $8609
 *   rows         the playfield is character rows 0..21
 *
 * Which level column is in screen column 0 is found by matching the screen as shown (with the VSP shift, see
 * machine_vsp_chars) against the level. If nothing matches (title, "get ready", the shop, between levels) the
 * sides stay border. Nothing in the machine is changed: only what the extra columns show.
 *
 * Objects: the game keeps each object's sprite x as a 9-bit screen position and moves it one pixel left per scroll
 * step ($1D51). Off to the right (x 344 and up, behind the border) objects are on their way in; off to the left the
 * value wraps from 0 to 511. On a 4:3 screen both are simply hidden, so the 9-bit value does not say which side an
 * object is on. The multiplexer writes each object's x in three bands ($C02A, $C07E, $C0CD: STA $D006,Y after
 * $D010 is set), so each write is followed back to its object (band * 5 + Y/2) and placed on the side it came from
 * (the value closest to where that object was last frame; a new object is to the right unless it is within a
 * sprite's width left of the screen). The renderer gets that position for as long as the register holds the
 * value written. Nothing in the machine is changed. */
#include "widescreen.h"
#include "c64/machine.h"
#include "c64/vic.h"
#include <string.h>
#include <stdlib.h>

enum { MAPTAB = 0x8709, ROW0 = 0x8715, LEN = 0x8B95, TILE_LO = 0xB000, TILE_HI = 0xB060, COLTAB = 0x8609, ROWS = 22 };

static int on;
static int cols[192], ncols;
static uint64_t cache_frame = ~0ull; static int cache_col = -1, last_col = -1;

static void build_columns(void) {
    ncols = 0;
    int len = M.ram[LEN];
    if (len > 192) len = 192;
    for (int c = 0; c < len; c++) if (!(M.ram[ROW0 + c] & 0x80)) cols[ncols++] = c;
}
static int level_char(int r, int x) {
    if (r < 0 || r >= 24 || x < 0 || (x >> 2) >= ncols) return -1;
    int k = r >> 2;
    u16 base = (u16)(M.ram[MAPTAB + 2 * k] | M.ram[MAPTAB + 2 * k + 1] << 8);
    u8 t = M.ram[(u16)(base + cols[x >> 2])];
    u16 tp = (u16)(M.ram[TILE_LO + t] | M.ram[TILE_HI + t] << 8);
    return M.ram[(u16)(tp + (x & 3) + 4 * (r & 3))];
}
static u16 screen_base(void) {
    u16 bank = (u16)((3 - ((M.cia2.pra | ~M.cia2.ddra) & 3)) * 0x4000);
    return (u16)(bank + ((M.vic[0x18] >> 4) & 15) * 0x400);
}
/* how many sampled cells of the shown screen match the level at column s (objects drawn as characters differ) */
static int hits_at(u16 scr, int s, int step) {
    int h = 0;
    for (int r = 0; r < ROWS; r++) for (int x = 1; x < 39; x += step)
        if (level_char(r, s + x) == M.ram[(u16)(scr + ((r * 40 + x + machine_vsp_chars) & 0x3FF))]) h++;
    return h;
}
static int find_column(void) {
    u16 base0 = (u16)(M.ram[MAPTAB] | M.ram[MAPTAB + 1] << 8);
    if (base0 != ROW0 || M.ram[LEN] == 0) return -1;   /* no level in memory */
    build_columns();
    u16 scr = screen_base();
    int need = ROWS * 19 * 85 / 100, best = -1, bh = 0;   /* every other column sampled */
    if (last_col >= 0)
        for (int s = last_col - 8; s <= last_col + 8; s++) { int h = hits_at(scr, s, 2); if (h > bh) { bh = h; best = s; } }
    if (bh < need) {
        bh = 0;
        for (int s = 0; s + 39 <= ncols * 4; s++) { int h = hits_at(scr, s, 2); if (h > bh) { bh = h; best = s; } }
    }
    return bh >= need ? best : -1;
}
int widescreen_level_column(void) {
    if (M.frame != cache_frame) {
        cache_frame = M.frame; cache_col = find_column();
        if (cache_col >= 0) last_col = cache_col;
    }
    return cache_col;
}

static int row_ok(int row) { return row < ROWS && widescreen_level_column() >= 0; }
static int ext_cell(int row, int col, uint8_t *code, uint8_t *colour) {
    int s = widescreen_level_column();
    if (s < 0) return 0;
    int c = level_char(row, s + col);
    if (c < 0) return 0;
    *code = (uint8_t)c;
    *colour = M.ram[(u16)(COLTAB + c)];
    return 1;
}

/* ---- objects ---- */
enum { OBJECTS = 15 };
static int obj_x[OBJECTS]; static uint64_t obj_frame[OBJECTS];
static void observe_write(u16 a, u8 v) {
    if (a < 0xD006 || a > 0xD00F || (a & 1)) return;
    int band;
    switch (M.opc) { case 0xC02A: band = 0; break; case 0xC07E: band = 1; break; case 0xC0CD: band = 2; break; default: return; }
    int s = (a - 0xD000) >> 1, o = band * 5 + (M.y >> 1);
    if (o < 0 || o >= OBJECTS) return;
    int raw = v | (((M.vic[0x10] >> s) & 1) << 8), x;
    if (obj_frame[o] + 1 >= M.frame && obj_frame[o] != ~0ull) {           /* seen last frame (or this one): continue */
        int a1 = raw, a2 = raw - 512, p = obj_x[o];
        x = abs(a1 - p) <= abs(a2 - p) ? a1 : a2;
        if (abs(x - p) > 48) x = raw >= 488 ? raw - 512 : raw;             /* a different object took the slot */
    } else x = raw >= 488 ? raw - 512 : raw;                               /* new: right side, or just left of it */
    obj_x[o] = x; obj_frame[o] = M.frame;
    vic_spr_xreg[s] = raw; vic_spr_xfull[s] = x;
}

void widescreen_set(int o) {
    on = o;
    vic_wide = o;
    vic_ext_cell = o ? ext_cell : 0;
    vic_ext_row_ok = o ? row_ok : 0;
    vic_ext_cols = o ? 38 : 40;   /* 38-column mode: columns 38 and 39 are (partly) behind the border, and the game
                                    * does not finish them there; the level is drawn from the map from column 38 on */
    vic_wide_line_fix = 0;
    cache_frame = ~0ull; last_col = -1;
    for (int i = 0; i < OBJECTS; i++) obj_frame[i] = ~0ull;
    for (int i = 0; i < 8; i++) vic_spr_xreg[i] = -1;
    machine_write_observer = o ? observe_write : 0;
}
int widescreen_on(void) { return on; }
