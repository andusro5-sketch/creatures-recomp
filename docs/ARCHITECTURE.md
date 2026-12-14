# How the port works

## Runtime
The game runs on a cycle-exact C64 core (`src/c64/machine.c`, shared with the Flimbo's Quest port). Every CPU bus
access takes one cycle, including the 6510's dummy accesses. Devices are clocked every cycle, interrupts are sampled
as on the real chip, and the CIA timers follow the pipeline measured by Wolfgang Lorenz's test programs. The VIC-II
halts the CPU during badlines and sprite fetches. The 6510 I/O port and a cassette deck are modelled too. A
line-based renderer draws the screen.

## VSP scrolling
Creatures scrolls with VSP (variable screen position, "DMA delay"). Each frame, on raster line 50, it writes
`$D011` so that the line becomes a badline after the VIC's character fetches would normally have begun. That
starts the fetches late, and the whole screen is shown shifted along the 1K video matrix (colour RAM too). So
the game only draws the one new column per character step instead of copying the screen. The cycle of that write
sets the shift: written at `line_cycle` c, the character shown at row r, column x is
`matrix[(40r + x + 53 - c) mod 1024]`, for c = 13..53 (shifts 40..0; the game uses all 41).

The authority is the game itself. Its collision code (`$2B62`-`$2BD2`) finds the screen cell under Clyde as his
screen column, (x - fine scroll - 24) / 8, plus `$120F` - 39, wrapping into the next row; its scroll timing
(`$237B`/`$23A5`) writes `$D011` at line_cycle 53 - `$0F`, and `$120F` - 39 is `$0F`. So the shift the game checks
ground against is 53 - c, and drawing anything else puts the ground somewhere other than where Clyde stands. With
53 the two agree in every scrolling frame of whole play-throughs, except the odd single frame where the game
updates its two counters a frame apart, and every visible column matches the level map at every fine-scroll
position.

What went wrong before, for the record. Matching the screen against the level map cannot catch a constant error,
and neither can the edges by themselves: the game keeps 40 matrix columns in step and only 39 are visible, so the
edges allow two shifts, and they only ruled out 55. 0.1.3 and earlier used 55 - c (2 characters off), 0.1.4 and
0.1.5 used 54 - c (1 off), chosen from a reading of the VIC timing and a "feet over drawn ground" count that, it
turned out, could not see a one-character error on slopes; a player's report (Clyde standing in the air on a
slope) showed it. 54 - c also left `$0F` = 40 (write at line_cycle 13) outside the range it accepted, so that scroll
position was drawn a whole row out, which made widescreen lose its match and drop to 4:3 for that moment.
The core records the shift (`machine_vsp_chars`) and the renderer applies it
(`tests/test_vsp.c`). The CPU's timing is unchanged: the badline started mid-line does not stall it in this core,
as before.

The write has to land on the same cycle every frame, and the game makes sure of that with a stable-raster trick:
a second raster interrupt on line `$30` while it waits in NOPs, then `LDA $D012 / CMP #$30 / BEQ` at `$239E` to
cancel the last cycle of jitter, then a NOP slide entered at `$1808 + $0F/2`. That only works if the raster
interrupt is raised in the line's second cycle (the third on line 0). The core raised it one cycle earlier, and
the write wandered by a cycle, so the screen jumped back and forth by a character on 741 of 1539 frames in a test
walk. With the corrected timing the write cycle is fixed for each scroll value and the scroll moves without a
single jump. The game itself is the check here: it was written to be steady on a real C64.

## Widescreen
The playfield is a window onto the level, so the columns either side of it can be drawn from the level the way the
game draws its new columns (`$2718-$28A0`; `src/game/widescreen.c`):

- **Level map:** 6 rows of tile numbers, row k at the address in `$8709 + 2k` (192 bytes per row), `$8B95`
  columns. A column whose entry in row 0 has bit 7 set is a trigger (enemy waves, colours). It takes no room on
  screen, so screen columns follow the other columns.
- **Tiles:** 4×4 characters, row by row; tile t at `($B000 + t) | ($B060 + t) << 8`.
- **Colours:** the per-character table at `$8609`.
- **Rows:** the playfield is character rows 0..21.

Which level column is in screen column 0 is found by matching the screen as shown (with the VSP shift) against
the level, near last frame's answer. If nothing matches (title, "get ready", the shop, between levels) the sides
stay border, as they do before the level's first column. In 38-column mode the game never finishes columns 38
and 39 behind the border, so from column 38 on the picture comes from the map. Objects keep their sprite x as a 9-bit screen position, moved one pixel left per scroll step (`$1D51`).
On a 4:3 screen, objects to the right (x 344 and up, behind the border) and objects wrapped past the left
edge (x near 511) are both hidden, so the 9-bit value does not say which side an object is on. The multiplexer
writes each object's x in three bands (`$C02A`, `$C07E`, `$C0CD`: `STA $D006,Y` after `$D010`). Each write is
followed back to its object (band × 5 + Y/2) and placed on the side it came from: the value closest to where that
object was last frame, and a new object goes to the right unless it is within a sprite's width left of the
screen. Objects appear where the game creates them, so one that the game only creates as it reaches the old right
edge still appears there.

## No Commodore ROMs
Creatures leans on the KERNAL more than most games, so the core has a KERNAL *area* ($E000-$FFFF, visible while the
6510 port's HIRAM bit is set) that the port fills itself (`src/assets/kernal.c`):

- **As code, run by the interpreter like the real ROM:** the IRQ/BRK entry at `$FF48` (save registers, `JMP ($0314)`
  or `($0316)`), the exit at `$EA7E`/`$EA81` (acknowledge CIA 1, restore registers, `RTI`), the NMI entry `$FE43` and
  exit `$FEBC`/`$FEC1`, the hardware vectors, and the table of default vectors at `$FD30`. These are the documented
  entry points doing the documented thing, written as the plainest 6502 code for it. They make the same bus cycles
  as the C64's own, so raster timing is unchanged. The game runs with the KERNAL banked in (`$01 = $36`) and ends its
  raster interrupts with `JMP $EA7E`.
- **As native routines:** the longer routines used once during the boot: clear screen (`$E544`), `IOINIT` (`$FDA3`),
  `CINT` (`$FF5B`), BASIC's vector and RAM set-up (`$E453`, `$E3BF`), the default IRQ (`$EA31`) and NMI (`$FE47`).
  Each checks that the KERNAL is banked in and otherwise steps aside, because once the game runs with `$01 = $35`
  the same addresses are its own RAM code.
- Executing anything else in the KERNAL area is a trap ("KERNAL routine not provided").

The VIC-II sees the character ROM at `$1000-$1FFF` of banks 0 and 2. The game never shows anything from there, but
side A's loading picture is PETSCII art, so that one screen needs a `chargen` image from the player (optional).

## The cassette
**Side A** begins with a standard KERNAL file, `FLUFFY THANGS`, which loads over the KERNAL's vectors
(`$029F-$033B`). When the KERNAL's load ends it restores the IRQ vector from `$029F`, which the load has replaced,
so the next timer interrupt enters the boot at `$02A6`. Extraction starts there with the state the KERNAL leaves.
From then on everything is the tape's own code:

1. a first stage decrypts itself (`$0350-$03FB`, keyed by `$02EE`) and reads the next part with its own pulse
   loader, then loads over the stack so that an `RTS` starts it;
2. a zero-page stage decrypts more code using CIA 2 timer NMIs (the result depends on the exact cycle of the NMI, so
   it only decrypts on a cycle-exact machine), checks that the RAM under the KERNAL is not all one value (the RAM
   starts with the usual power-on pattern of 64-byte blocks of `$00`/`$FF`), and loads Cyberload's last stage to
   `$C000`;
3. that stage puts up the loading picture and loads the game under IRQ, then resets the machine through the KERNAL
   (`$01A0`) and starts it at `$080B`. A decruncher unpacks it, briefly with the KERNAL banked in.

The game then shows "REWIND SIDE B AND PRESS PLAY" and enters its own loader: **`$14D3` with X = file number**
(also in `$12A2`). The loader searches side B for the file by its name byte and loads it under IRQ (`$48EC`, CIA 1
FLAG) while the loading screen animates. When the file is in, the game continues at `$1566`. Side B holds 11 files:

| File | Name byte | Load | Contents (as seen in testing) |
|---|---|---|---|
| 0 | `T` | `$5800-$69FF` | title, attract mode |
| 1 | `1` | `$5800-$ABFF` | world 1 (Lilly Lakes) |
| 2 | `2` | `$8700-$ABFF` | the witch's potion shop |
| 3, 4, 6, 9 | `3`, `4`, `6`, `9` | `$5800-$ABFF` | further worlds and torture screens |
| 5, 8 | `5`, `8` | `$8700-$99FF` | small between-world files |
| 7 | `7` | `$5800-$ABFF` | world 3 (Gruesome Graveyard) |
| 10 | `C` | `$5800-$8CFF` | the last file |

`tape_extract` (`src/assets/tape.c`) plays side A until the game first reaches `$14D3`, keeps that machine, then
runs the original loader on side B from that state for each file and records every byte it writes, plus the
registers, stack pointer, colour RAM, VIC, SID and CIA set-up at `$1566`. The result is `creatures_tape.bin`.

## Native cassette loader
`$14D3` is a native hook (`src/game/boot_tape.c`). It applies exactly what the original loader writes for file X,
instantly, and continues at `$1566`. The CIA set-up is applied too, but not the free-running counters and
time-of-day clocks: they only measure elapsed time, and a native load takes none. `tests/lockstep_tape.c` checks
this against the original loader playing the real tape, for every file: identical RAM, colour RAM, VIC, SID,
registers and CIA set-up. Everything else, including the code that picks the next file and the code that runs after
each load, is the original program.

## Recompiled code (static recompiler)
**Not in the public repository.** `src/game/recomp_gen.c` is the game's own code, translated, so it is generated
locally from your own copy (commands below) and ignored by git. Without it the build uses `recomp_none.c` and the
game runs on the cycle-exact 6502 core with identical results, far faster than real time. Release builds do not
need it.

`tools/recomp.py` translates the game's 6502 code into C: every known instruction becomes a labelled C block that
performs exactly the bus cycles the 6502 performs (fetches, dummy accesses, reads, writes, the double write of
read-modify-write), through the same machine functions the core uses.

Safety rules:
- Each instruction checks its opcode byte (for self-modified code and level code loaded at the same address).
- Operands are read from memory when executed.
- Branch, JSR and JMP targets must match. If the game rewrote one, the instruction is executed with the operand
  found in memory.
- JSR keeps the real return address on the C64 stack, and stack tricks hand control back to the emulator.
- Code at `$E000-$FFFF` hands over to the emulator while the KERNAL area is banked in.
- Unknown code is emulated.
- `-verify` replays every native chunk on the emulator and compares the whole machine.

Two fixes came from this port: the core resets its per-instruction cycle count before a native routine (after an
interrupt it used to sample the interrupt line from the interrupt's own cycles), and an untaken branch continues at
the next instruction rather than at the next label in the text, which can belong to a different level's code at an
overlapping address.

Collect coverage and code images of many situations, generate, and check:

    MODE=cov OUT=cov tools/identity_check.sh build/creatures-headless creatures_tape.bin 4
    python3 tools/recomp.py src/game/recomp_gen.c cov/world1_1.img cov/world1_1.cov cov/world1_2.img ...
    cmake --build build
    OUT=check tools/identity_check.sh build/creatures-headless creatures_tape.bin 4

The check runs each situation twice, once pure 6502 and once recompiled, and compares the whole 64K RAM afterwards.
The situations are the title and high scores, the first world with several random players, long games with unlimited
lives, game over, the game's own pause, the third world, the last file, and two full play-throughs from the first
world to the ending (`allparts_*`). Every line must say `0 diff`. With the coverage above, about 97.5% of executed
instructions run natively in the first world and 82-83% over a whole game. `-verify` over a full play-through:
0 mismatches.

### How the game moves through its parts
The side B file number at `$12A2` is the game's progress: 1 on a new game (`$186B`), one more after each part
(`INC $12A2` at `$14B5`), and back to the title after the last one. Each world is two levels, with visits to the
witch's shop between parts, then a torture screen: files 1-3 are world 1 (Lilly Lakes, then the Caves of Slime, then the first
torture screen), 4-6 world 2 (ending in the saw mill), 7-9 world 3, and file 10 is the ending (the walk home to the
cottage). Seen by playing through with `-skip` (below); every part draws correctly, in widescreen too (the shop and
torture screens stay at the original width).

- A level ends at `$1490`: when the scroll position `$1273` reaches the end of the level map (`$8B95` - 3) and
  `$8F0C` is 1, it sets a 60-frame timer at `$1266`. When the timer runs out (`$1C86`) the game jumps to `$14AF`,
  which loads the next part.
- A torture screen runs its own loop (at `$8260` on the first, `$8313` on the saw mill). Rescuing Fuzzy sets a
  "rescued" flag (`$8054` on the first, `$8081` on the saw mill), the loop's end flag takes it to a "well done"
  sequence (`$9E69`), and a fire press there (`$9ED1`) moves on to the next part, or to game over with no lives left.

Testing options in `creatures-headless` (none of them change the game):
- `-skip N`: N frames into each part, end it the way the game does: the level timer in play, the rescue flags on a
  torture screen (found by their code, so every torture screen works). With `-lives` this plays the whole game.
- `-file N`: start from side B file N (files 1 to N-1 are loaded first, as playing would have). Files that expect
  what the parts before them did (the shop, the torture screens) crash this way on both cores; use `-skip` for those.
- `-watch ADDR`: print every write to ADDR with the instruction after it (exact with `-noport`).
- `-press FRAME`: fire for 10 frames from FRAME, over scripted or random play.

## Input
The game reads the joystick in several places. The runtime picks the input context from the address of the reading
instruction (`src/game/hostio.c`): `$11AF` is the player's control (jump = up), and everything else is a screen read
(fire, left/right). RUN/STOP, the game's pause, is read at `$2639`. See `docs/CONTROLS.md`.

## Extras and the game's memory
- Lives: `$B7BF` (4 at a new game, `$18A3`; one less per life, `$1CA0`/`$E76E`; game over below 0). Unlimited lives
  gives a lost life back before the next frame.
- Today's top heroes: eight 4-digit scores at `$FAF3`, then eight 4-letter names at `$FB17`. They're kept in
  `creatures_save.txt` when they change, checked on the way back in, and put into memory at start.
- Score: four digits (0-9, one per byte) at `$B7E4`, cleared at a new game (`$1875`); the table insert at `$FAC3`
  copies it in.
- Lives also go up by one after each part's load (`INC $B7BF` at `$15A9`).

### Achievements (`src/game/achievements.c`)
They are worked out from the game's memory each frame and from a second write hook (`machine_write_watch`); nothing
is written into the game. A new game is the score being cleared and then 4 lives set while in file 1; a game ends at
`$1CBE` (out of lives or quit; it stores to `$1CD8`) or, from a torture screen, at `$14A9` (`$FF` to `$12A2`). Both
happen within a frame, which is why they are caught as written rather than polled. A part is completed when `$12A2`
goes from n to n+1; file 10 is the ending. A life is lost when `$B7BF` goes down. A game where unlimited lives was
on at any point unlocks nothing and sends no leaderboard entries. Today's top heroes changing after a game, with
that game's score in it, is Top Hero (first place: Number One).

Checked with `creatures-headless -ach`: full games with `-skip` unlock the part achievements in order (Iron Clyde
only without deaths); game over with 5005, 2505 and 1005 points gives first place, fourth place and no entry; an
idle title screen and games with `-lives` unlock nothing.

## Sound
SID register writes are recorded with their exact CPU cycle and replayed into reSID once per frame.
