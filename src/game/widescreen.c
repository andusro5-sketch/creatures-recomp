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
 * Objects (sprites) are only drawn where the original shows them: the game parks those outside the 4:3 window. */
#include "widescreen.h"
#include "c64/machine.h"
#include "c64/vic.h"
#include <string.h>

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

void widescreen_set(int o) {
    on = o;
    vic_wide = o;
    vic_ext_cell = o ? ext_cell : 0;
    vic_ext_row_ok = o ? row_ok : 0;
    vic_ext_cols = o ? 38 : 40;   /* 38-column mode: columns 38 and 39 are (partly) behind the border, and the game
                                    * does not finish them there; the level is drawn from the map from column 38 on */
    vic_wide_line_fix = 0;
    cache_frame = ~0ull; last_col = -1;
}
int widescreen_on(void) { return on; }
