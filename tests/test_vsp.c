/* VSP: a $D011 write that starts a badline late shifts the shown screen along the video matrix; the renderer reads
 * screen and colour memory from the shifted start. Needs no game data. */
#include "c64/machine.h"
#include "c64/vic.h"
#include <stdio.h>
#include <string.h>
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } else printf("ok:   %s\n", #c); } while (0)
static void at(int raster, int cycle) { M.raster = raster; M.line_cycle = cycle; }
int main(void) {
    machine_reset(); bus_write(0, 0x2F); bus_write(1, 0x35);
    M.den_latch = 1; M.vic[0x11] = 0x1B;                       /* yscroll 3 */
    at(50, 39); bus_write(0xD011, 0x12);                       /* line 50 & 7 = 2: shift 53 - 39 */
    CHECK(machine_vsp_chars == 14);
    at(50, 43); bus_write(0xD011, 0x1B);                       /* back: not a new badline, shift kept */
    CHECK(machine_vsp_chars == 14);
    machine_vsp_chars = 0; M.vic[0x11] = 0x1B;
    at(50, 10); bus_write(0xD011, 0x12);                       /* before the fetches would begin: no shift */
    CHECK(machine_vsp_chars == 0);
    M.vic[0x11] = 0x1B; at(50, 60); bus_write(0xD011, 0x12);   /* after them: no shift */
    CHECK(machine_vsp_chars == 0);
    M.vic[0x11] = 0x1A; at(50, 30); bus_write(0xD011, 0x12);   /* already a badline: no shift */
    CHECK(machine_vsp_chars == 0);
    M.vic[0x11] = 0x1B; at(50, 30); bus_write(0xD011, 0x12);
    CHECK(machine_vsp_chars == 23);
    M.vic[0x11] = 0x1B; at(50, 15); bus_write(0xD011, 0x12);
    CHECK(machine_vsp_chars == 38);
    M.vic[0x11] = 0x1B; at(50, 13); bus_write(0xD011, 0x12);   /* the earliest the game uses ($0F = 40): a whole row */
    CHECK(machine_vsp_chars == 40);
    /* the next frame starts unshifted */
    at(PAL_LINES - 1, PAL_CYCLES_PER_LINE - 1); M.vic[0x11] = 0x1B;
    machine_tick();
    CHECK(M.raster == 0 && machine_vsp_chars == 0);
    /* the renderer: screen at $0400, character 1 solid in the charset at $2000; matrix cell 16 holds it */
    machine_reset(); bus_write(0, 0x2F); bus_write(1, 0x35); vic_reset();
    M.vic[0x11] = 0x1B; M.vic[0x16] = 0x08; M.vic[0x18] = 0x18; M.vic[0x20] = 0; M.vic[0x21] = 0;
    M.cia2.pra = 3; M.cia2.ddra = 3;                           /* bank 0 */
    memset(M.ram + 0x400, 0, 1000); M.ram[0x400 + 16] = 1;
    memset(M.ram + 0x2008, 0xFF, 8); for (int i = 0; i < 1024; i++) M.colram[i] = 1;
    M.den_latch = 1; machine_vsp_chars = 16;
    for (int r = 0; r < 60; r++) vic_end_of_line(r);           /* rows up to the first character row */
    int y = 51 - VIC_FB_FIRST_LINE, lit0 = vic_fb[y][VIC_FB_X0], lit16 = vic_fb[y][VIC_FB_X0 + 16 * 8];
    CHECK(lit0 == 1 && lit16 == 0);                            /* cell 16 is shown in column 0 */
    /* raster interrupt timing: raised in line_cycle 1 of the line (2 of line 0), which Creatures' stable-raster code
     * needs to cancel its jitter */
    machine_reset(); bus_write(0, 0x2F); bus_write(1, 0x35);
    M.vic[0x1A] = 1; bus_write(0xD012, 0x30); M.vic[0x11] = 0x1B;
    M.raster = 0x2F; M.line_cycle = PAL_CYCLES_PER_LINE - 1; M.vic_irr = 0;
    machine_tick(); CHECK(M.raster == 0x30 && M.line_cycle == 0 && !(M.vic_irr & 1));
    machine_tick(); CHECK(M.line_cycle == 1 && (M.vic_irr & 1));
    bus_write(0xD012, 0x00); M.raster = PAL_LINES - 1; M.line_cycle = PAL_CYCLES_PER_LINE - 1; M.vic_irr = 0;
    machine_tick(); machine_tick(); CHECK(M.raster == 0 && M.line_cycle == 1 && !(M.vic_irr & 1));
    machine_tick(); CHECK(M.line_cycle == 2 && (M.vic_irr & 1));
    printf("%d failures\n", fails);
    return fails != 0;
}
