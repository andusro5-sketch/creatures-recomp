/* Native stand-ins for the few KERNAL routines that Creatures' cassette boot uses.
 *
 * The core has no ROM images. Side A's boot (Cyberload) starts inside the KERNAL's tape load, clears the screen
 * through the KERNAL once, and at the end resets the machine through IOINIT/CINT and the BASIC init routines
 * before it starts the game; the decruncher then runs briefly with the KERNAL banked in, so one KERNAL interrupt
 * is taken. Each routine here does to the machine what the C64 KERNAL routine does to it.
 *
 * The interrupt entries and exits ($FF48, $EA7E, $FE43, $FEBC), the hardware vectors and the default vector table
 * are code and data in the core's KERNAL area, run by the interpreter like the real ROM; longer routines are
 * native hooks. Every hook first checks that the KERNAL is banked in ($01 bit 1, HIRAM): the same addresses are ordinary RAM
 * holding the game's own code once it runs with $01 = $35, and there the hook steps aside. */
#ifndef CREATURES_KERNAL_H
#define CREATURES_KERNAL_H
#include "../c64/machine.h"

void kernal_install(void);   /* fill the KERNAL area (machine_kernal) and add the hooks (leaves other hooks alone) */
#endif
