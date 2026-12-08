#include "kernal.h"
#include <string.h>

/* not KERNAL ROM: the hook steps aside and the instruction there runs on the interpreter */
static int step_aside(void) {
    machine_hooks_off = 1; cpu_step(); machine_hooks_off = 0;
    return 0;
}
#define NEED_KERNAL() do { if (!machine_kernal_visible()) return step_aside(); } while (0)

static void set_p(u8 p) { M.fn = p >> 7 & 1; M.fv = p >> 6 & 1; M.fd = p >> 3 & 1; M.fi = p >> 2 & 1; M.fz = p >> 1 & 1; M.fc = p & 1; }

/* $FD30: the default $0314-$0333 vectors */
static const u8 vectors_fd30[32] = {
    0x31,0xEA, 0x66,0xFE, 0x47,0xFE, 0x4A,0xF3, 0x91,0xF2, 0x0E,0xF2, 0x50,0xF2, 0x33,0xF3,
    0x57,0xF1, 0xCA,0xF1, 0xED,0xF6, 0x3E,0xF1, 0x2F,0xF3, 0x66,0xFE, 0xA5,0xF4, 0xED,0xF5 };
/* $ECB9: the VIC-II registers CINT writes ($D000-$D02E) */
static const u8 vic_ecb9[47] = {
    0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0, 0, 0x9B,0x37,0,0,0,0x08,0,0x14,0x0F,0,0,0,0,0,0,
    0x0E,0x06,0x01,0x02,0x03,0x04,0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07, 0x4C };

/* $E544: clear the screen (spaces in the cursor colour), cursor home */
static int k_e544(void) {
    NEED_KERNAL();
    for (int i = 0; i < 1000; i++) { M.ram[0x400 + i] = 0x20; M.colram[i] = M.ram[0x286] & 15; }
    for (int r = 0; r < 25; r++) M.ram[0xD9 + r] = (u8)(0x84 + ((r * 40) >> 8));
    M.ram[0xD1] = 0x00; M.ram[0xD2] = 0x04; M.ram[0xD3] = 0; M.ram[0xD6] = 0;
    machine_rts(); return 2500;
}
/* $FDA3 IOINIT: CIAs, SID volume, processor port, PAL timer A for the 60 Hz interrupt */
static int k_ioinit(void) {
    NEED_KERNAL();
    bus_write(0xDC0D, 0x7F); bus_write(0xDD0D, 0x7F); bus_write(0xDC00, 0x7F);
    bus_write(0xDC0E, 0x08); bus_write(0xDD0E, 0x08); bus_write(0xDC0F, 0x08); bus_write(0xDD0F, 0x08);
    bus_write(0xDC03, 0x00); bus_write(0xDD03, 0x00); bus_write(0xD418, 0x00);
    bus_write(0xDC02, 0xFF); bus_write(0xDD00, 0x07); bus_write(0xDD02, 0x3F);
    bus_write(0x0001, 0xE7); bus_write(0x0000, 0x2F);
    bus_write(0xDC04, 0x25); bus_write(0xDC05, 0x40); bus_write(0xDC0D, 0x81);
    bus_write(0xDC0E, (u8)((bus_read(0xDC0E) & 0x80) | 0x11));
    bus_write(0xDD00, (u8)(bus_read(0xDD00) & ~0x10));
    M.a = 0x00; M.x = 0x07; machine_rts(); return 120;
}
/* $FF5B CINT: VIC registers, screen editor variables, clear screen, PAL flag */
static int k_cint(void) {
    NEED_KERNAL();
    for (int i = 0; i < 47; i++) bus_write((u16)(0xD000 + i), vic_ecb9[i]);
    M.ram[0x0286] = 0x0E; M.ram[0x0287] = 0;
    M.ram[0x0289] = 10; M.ram[0x028A] = 0; M.ram[0x028B] = 4; M.ram[0x028C] = 4;
    M.ram[0x028F] = 0x48; M.ram[0x0290] = 0xEB; M.ram[0x0291] = 0; M.ram[0x0292] = 0; M.ram[0x0293] = 0; M.ram[0x0294] = 0;
    M.ram[0x0099] = 0; M.ram[0x009A] = 3; M.ram[0x00C6] = 0; M.ram[0x00D4] = 0; M.ram[0x00D8] = 0;
    for (int i = 0; i < 1000; i++) { M.ram[0x0400 + i] = 0x20; M.colram[i] = 0x0E; }
    for (int r = 0; r < 25; r++) M.ram[0xD9 + r] = (u8)(0x84 + ((r * 40) >> 8));
    M.ram[0xD1] = 0x00; M.ram[0xD2] = 0x04; M.ram[0xD3] = 0; M.ram[0xD6] = 0; M.ram[0xF3] = 0x00; M.ram[0xF4] = 0xD8;
    M.ram[0x02A6] = 1;                       /* PAL */
    bus_write(0xDC04, 0x25); bus_write(0xDC05, 0x40);
    M.a = 0; machine_rts(); return 4000;
}
/* $E453: BASIC vectors $0300-$030B */
static int k_e453(void) {
    NEED_KERNAL();
    static const u8 v[12] = { 0x8B,0xE3, 0x83,0xA4, 0x7C,0xA5, 0x1A,0xA7, 0xE4,0xA7, 0x86,0xAE };
    memcpy(M.ram + 0x300, v, 12); M.x = 0xFF; machine_rts(); return 80;
}
/* $E3BF: BASIC's zero-page workspace (CHRGET, USR jump, memory pointers) */
static int k_e3bf(void) {
    NEED_KERNAL();
    static const u8 chrget[24] = { 0xE6,0x7A,0xD0,0x02,0xE6,0x7B,0xAD,0x60,0xEA,0xC9,0x3A,0xB0,0x0A,0xC9,0x20,0xF0,0xEF,0x38,0xE9,0x30,0x38,0xE9,0xD0,0x60 };
    M.ram[0x54] = 0x4C; M.ram[0x0310] = 0x4C; M.ram[0x0311] = 0x48; M.ram[0x0312] = 0xB2;
    M.ram[0x03] = 0xAA; M.ram[0x04] = 0xB1; M.ram[0x05] = 0x91; M.ram[0x06] = 0xB3;
    memcpy(M.ram + 0x73, chrget, 24);
    M.ram[0x8B] = 0x80; M.ram[0x8C] = 0x4F; M.ram[0x8D] = 0xC7; M.ram[0x8E] = 0x52; M.ram[0x8F] = 0x58;
    M.ram[0x16] = 0x19; M.ram[0x18] = 0x00; M.ram[0x68] = 0x00; M.ram[0x13] = 0x00;
    M.ram[0x2B] = 0x01; M.ram[0x2C] = 0x08; M.ram[0x37] = 0x00; M.ram[0x38] = 0xA0; M.ram[0x33] = 0x00; M.ram[0x34] = 0xA0;
    M.ram[0x0800] = 0;
    machine_rts(); return 300;
}
/* $EA31: the default IRQ: jiffy clock, cassette motor, keyboard (nothing held); continues at $EA7E (acknowledge,
 * restore registers, RTI), which runs as code */
static int k_ea31(void) {
    NEED_KERNAL();
    if (++M.ram[0xA2] == 0 && ++M.ram[0xA1] == 0) M.ram[0xA0]++;
    if (M.ram[0xA0] == 0x4F && M.ram[0xA1] == 0x1A && M.ram[0xA2] == 0x01) M.ram[0xA0] = M.ram[0xA1] = M.ram[0xA2] = 0;
    if (bus_read(1) & 0x10) { M.ram[0xC0] = 0; bus_write(1, (u8)(M.ram[1] | 0x20)); }
    else if (!M.ram[0xC0]) bus_write(1, (u8)(M.ram[1] & 0x1F));
    M.ram[0xCB] = 0x40; M.ram[0xC5] = 0x40;
    bus_write(0xDC00, 0x7F);
    M.pc = 0xEA7E; return 120;
}
/* $FE47: the default NMI handler (RESTORE key / CIA2): acknowledge and return */
static int k_fe47(void) {
    NEED_KERNAL();
    bus_write(0xDD0D, 0x7F); (void)bus_read(0xDD0D);
    set_p(cpu_pop());
    u8 lo = cpu_pop(), hi = cpu_pop(); M.pc = (u16)(lo | hi << 8); return 40;
}

/* The KERNAL area's code, as the interpreter runs it: the interrupt entries and exits the game goes through
 * (it runs with the KERNAL banked in and ends its raster interrupts with JMP $EA7E), the hardware vectors, and
 * the table of default vectors the boot copies. These are the KERNAL's documented entry points doing the
 * documented thing, written for this port as the plainest 6502 code for it; every bus cycle they make is the
 * same as the C64's own, so raster timing is unchanged. */
static void rom(u16 at, const u8 *code, int n) {
    for (int i = 0; i < n; i++) { machine_kernal[at - 0xE000 + i] = code[i]; machine_kernal_defined[at - 0xE000 + i] = 1; }
}
static void kernal_rom_build(void) {
    static const u8 irq_entry[] = { 0x48, 0x8A, 0x48, 0x98, 0x48, 0xBA, 0xBD, 0x04, 0x01, 0x29, 0x10, 0xF0, 0x03,
                                    0x6C, 0x16, 0x03, 0x6C, 0x14, 0x03 };          /* $FF48 */
    static const u8 irq_exit[] = { 0xAD, 0x0D, 0xDC, 0x68, 0xA8, 0x68, 0xAA, 0x68, 0x40 };   /* $EA7E, $EA81 */
    static const u8 nmi_exit[] = { 0x68, 0xA8, 0x68, 0xAA, 0x68, 0x40 };             /* $FEBC, RTI at $FEC1 */
    static const u8 nmi_entry[] = { 0x78, 0x6C, 0x18, 0x03 };                         /* $FE43 */
    static const u8 hw_vectors[] = { 0x43, 0xFE, 0xE2, 0xFC, 0x48, 0xFF };            /* $FFFA NMI, RESET, IRQ */
    memset(machine_kernal, 0, sizeof machine_kernal); memset(machine_kernal_defined, 0, sizeof machine_kernal_defined);
    rom(0xFF48, irq_entry, sizeof irq_entry);
    rom(0xEA7E, irq_exit, sizeof irq_exit);
    rom(0xFEBC, nmi_exit, sizeof nmi_exit);
    rom(0xFE43, nmi_entry, sizeof nmi_entry);
    rom(0xFFFA, hw_vectors, sizeof hw_vectors);
    rom(0xFD30, vectors_fd30, sizeof vectors_fd30);
}

void kernal_install(void) {
    static const struct { u16 at; NativeHook fn; } h[] = {
        { 0xE544, k_e544 }, { 0xFDA3, k_ioinit }, { 0xFF5B, k_cint }, { 0xE453, k_e453 }, { 0xE3BF, k_e3bf },
        { 0xEA31, k_ea31 }, { 0xFE47, k_fe47 } };
    kernal_rom_build();
    for (unsigned i = 0; i < sizeof h / sizeof h[0]; i++) machine_set_hook(h[i].at, h[i].fn);
}
