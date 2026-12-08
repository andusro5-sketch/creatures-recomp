/* The port's own KERNAL area (no Commodore ROM): interrupts with the KERNAL banked in go through $FF48 / ($0314) and
 * come back through $EA7E exactly as on a C64; with it banked out the RAM vectors are used; the native stand-ins step
 * aside when the same addresses are the game's RAM; anything else in the KERNAL area traps. Needs no game data. */
#include "c64/machine.h"
#include "assets/kernal.h"
#include <stdio.h>
#include <string.h>
static int fails, trapped; static u16 trap_pc;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } else printf("ok:   %s\n", #c); } while (0)
static void on_trap(const char *w, u16 pc) { (void)w; trapped = 1; trap_pc = pc; }
static void poke(u16 a, const u8 *b, int n) { memcpy(M.ram + a, b, (size_t)n); }
static void setup(u8 port) {
    machine_reset(); memset(machine_hooks, 0, sizeof machine_hooks); kernal_install();
    H.trap = on_trap; trapped = 0;
    bus_write(0, 0x2F); bus_write(1, port);
    M.sp = 0xFF; M.fi = 0;
}
static void run(long n) { for (long i = 0; i < n && !trapped; i++) if (cpu_step() < 0) break; }

int main(void) {
    /* 1. KERNAL banked in ($36): timer IRQ -> $FF48 -> ($0314) handler -> JMP $EA7E -> back, registers kept */
    setup(0x36);
    static const u8 loop[] = { 0xA9, 0x11, 0xA2, 0x22, 0xA0, 0x33, 0x4C, 0x06, 0x10 };   /* LDA/LDX/LDY; JMP $1006 */
    static const u8 handler[] = { 0xEE, 0x00, 0x30, 0xA9, 0x99, 0xA2, 0x98, 0xA0, 0x97, 0x4C, 0x7E, 0xEA };   /* INC $3000, trash A X Y, JMP $EA7E */
    poke(0x1000, loop, sizeof loop); poke(0x2000, handler, sizeof handler);
    M.ram[0x314] = 0x00; M.ram[0x315] = 0x20; M.ram[0xFFFE] = 0x34; M.ram[0xFFFF] = 0x12;   /* RAM vector must not be used */
    bus_write(0xDC04, 0x00); bus_write(0xDC05, 0x10); bus_write(0xDC0D, 0x81); bus_write(0xDC0E, 0x11);
    M.pc = 0x1000;
    run(20000);
    CHECK(!trapped);
    CHECK(M.ram[0x3000] >= 2);                                  /* the handler ran, more than once */
    CHECK(M.pc == 0x1006 && M.a == 0x11 && M.x == 0x22 && M.y == 0x33 && M.sp == 0xFF);
    CHECK(bus_read(0xFFFE) == 0x48 && bus_read(0xFFFF) == 0xFF); /* the KERNAL's IRQ vector is visible */

    /* 2. KERNAL banked out ($35): the same IRQ uses the RAM vector at $FFFE */
    setup(0x35);
    static const u8 rti_handler[] = { 0xEE, 0x01, 0x30, 0xAD, 0x0D, 0xDC, 0x40 };          /* INC $3001, LDA $DC0D, RTI */
    poke(0x1000, loop, sizeof loop); poke(0x2100, rti_handler, sizeof rti_handler);
    M.ram[0xFFFE] = 0x00; M.ram[0xFFFF] = 0x21;
    bus_write(0xDC04, 0x00); bus_write(0xDC05, 0x10); bus_write(0xDC0D, 0x81); bus_write(0xDC0E, 0x11);
    M.pc = 0x1000;
    run(20000);
    CHECK(!trapped && M.ram[0x3001] >= 2 && M.sp == 0xFF);

    /* 3. BRK with the KERNAL in goes through ($0316) */
    setup(0x36); M.fi = 1;
    static const u8 brk[] = { 0x00, 0xEA };
    static const u8 brk_handler[] = { 0xEE, 0x02, 0x30, 0x4C, 0x81, 0xEA };                 /* INC $3002, JMP $EA81 */
    poke(0x1000, brk, sizeof brk); poke(0x2200, brk_handler, sizeof brk_handler);
    M.ram[0x316] = 0x00; M.ram[0x317] = 0x22; M.pc = 0x1000;
    for (int i = 0; i < 40 && !trapped && (i == 0 || M.pc != 0x1002); i++) cpu_step();   /* BRK, $FF48, handler, $EA81 */
    CHECK(!trapped && M.ram[0x3002] == 1 && M.pc == 0x1002 && M.sp == 0xFF);

    /* 4. a native stand-in steps aside when its address is the game's RAM ($35), and works when the KERNAL is in */
    setup(0x35); M.fi = 1;
    static const u8 call[] = { 0x20, 0x44, 0xE5, 0x4C, 0x03, 0x10 };                        /* JSR $E544; JMP $1003 */
    static const u8 ram_code[] = { 0xEE, 0x03, 0x30, 0x60 };                                /* INC $3003; RTS */
    poke(0x1000, call, sizeof call); poke(0xE544, ram_code, sizeof ram_code);
    memset(M.ram + 0x400, 0x41, 1000); M.pc = 0x1000;
    run(6);
    CHECK(!trapped && M.ram[0x3003] == 1 && M.ram[0x400] == 0x41 && M.pc == 0x1003);
    setup(0x36); M.fi = 1; poke(0x1000, call, sizeof call); poke(0xE544, ram_code, sizeof ram_code);
    memset(M.ram + 0x400, 0x41, 1000); M.ram[0x286] = 5; M.pc = 0x1000;
    run(3);
    CHECK(!trapped && M.ram[0x3003] == 0 && M.ram[0x400] == 0x20 && M.ram[0x7E7] == 0x20 && M.colram[999] == 5 && M.pc == 0x1003);

    /* 5. KERNAL code the port does not provide traps instead of running whatever is in the RAM below */
    setup(0x36); M.fi = 1;
    static const u8 jmp[] = { 0x4C, 0xD2, 0xFF };                                           /* JMP $FFD2 (CHROUT) */
    poke(0x1000, jmp, sizeof jmp); M.pc = 0x1000;
    run(5);
    CHECK(trapped && trap_pc == 0xFFD2);

    /* 6. the default vector table is readable where the boot copies it from */
    setup(0x36);
    CHECK(bus_read(0xFD30) == 0x31 && bus_read(0xFD31) == 0xEA);
    bus_write(0xFD30, 0x77); CHECK(bus_read(0xFD30) == 0x31 && M.ram[0xFD30] == 0x77);       /* writes go to the RAM below */

    printf("%d failures\n", fails);
    return fails != 0;
}
