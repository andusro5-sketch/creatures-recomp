![Creatures - unofficial PC port](art/readme_banner.png)

# Creatures — native PC port

An unofficial native Windows/Linux port of **Creatures** (Thalamus, 1990; by John and Steve Rowlands — Apex Computer
Productions).

> **This repository contains no game data.** You need your own copy of the original cassette.
> The port reads what it needs from your two `.tap` images the first time you run it.

- **Exact:** the game runs on a cycle-exact C64 core, so it plays exactly like the 1990 tape. Even the tape's
  Cyberload copy protection runs as it would on a real C64 (encrypted stages, timer-driven decryption). A static
  recompiler can also turn the game's 6502 code into C that makes every bus cycle the original makes (checked byte for
  byte against the emulator). That generated code is made from your own copy and is not published here.
- **No Commodore ROMs:** the few KERNAL routines the tape and the game use are the port's own (see
  [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md)).
- **Instant loading:** the game's tape loader is replaced by a native one that writes exactly what the original
  writes, so levels load instantly. There's no rewinding and no side B prompts.
- **Sound:** reSID, the reference SID chip emulation (6581 or 8580). Music in the levels is on from the start (the
  original starts each stage with it off); right / left on a "get ready" screen or MUSIC in the pause menu switch it.
- **Modern controls:** any controller or keyboard, with jump and shoot on buttons, all remappable in
  `creatures.ini` (see [`docs/CONTROLS.md`](docs/CONTROLS.md)).
- **Widescreen** 16:9 (on/off): more of the level at the sides, drawn from the game's own level map. The game
  itself is unchanged.
- **Achievements** (on/off): 18 of them, from finishing Lilly Lakes to getting home without losing a life, plus
  high-score and fastest-game leaderboards in RecompLauncher (see below).
- **Extras** (all optional): unlimited lives, today's top heroes kept between sessions, a pause menu, a CRT filter,
  integer scaling, and the cassette's loading screen (see below).
- **The game's "LOADING" screens** (the island map before each stage) stay up for 3 seconds, as they did while the
  tape loaded, instead of flashing past; fire skips one. `loading_seconds` under `[extras]` sets it (0 = at once).

## Playing (Windows)

1. Download `Creatures-<version>-Windows-x64.zip` from the [Releases](../../releases) page and unzip it.
2. Put **your own images of the original Thalamus cassette** (the two `.tap` files, side A and side B, any names) in
   the same folder as `Creatures.exe`, and start `Creatures.exe`. The first time, the port plays the tape internally
   (a progress bar shows; about half a minute) and creates `creatures_tape.bin` and `creatures_loader.bin`.
   Dragging the two files onto `Creatures.exe`, running `Creatures.exe side_a.tap side_b.tap`, or `--game <folder>`
   pointing at a folder that holds both, also works.
3. After that, just run `Creatures.exe`. Controls, sound and window options are in `creatures.ini` (created on first
   start) and in the pause menu (Esc / Start).

You can also extract separately: `creatures-extract-tape side_a.tap side_b.tap [folder]`.

### The loading screen
Side A's loading picture is PETSCII art drawn with the C64's own character ROM, and this port contains no Commodore
ROM. If you have the C64 character ROM, e.g. from a VICE installation (`C64/chargen`), put it next to the program or
in the data folder as `chargen`. The program then opens on the loading screen until you press a button. Without it
the game starts straight away.

### With RecompLauncher
The release ships a [`recomplauncher.json`](recomplauncher.json), so [RecompLauncher](https://recomplauncher.com) can
install it, ask for the two `.tap` files (with a "verified" badge for the known dumps below), and show every setting
on the game's page. Under the launcher, settings, saves and the prepared game data live in the launcher's
`recompdata` folder (`--data <folder>` or `RECOMPLAUNCHER_DATA`). The launcher reads the cassette once during setup
(`--prepare --data <folder> <side A> <side B>`, no window), so the first start is instant.

### Achievements
| | |
|---|---|
| Lilly Lakes, Caves of Slime, Manic Meadows, Piranha Ponds, Gruesome Graveyard, Creepy Castle | Complete each level |
| Fuzzy Freed, Saw Mill Escape, Last Rescue | Rescue Fuzzy from each torture screen |
| Home at Last | Reach the ending |
| Untouchable / First Try | Complete a level / rescue Fuzzy without losing a life |
| Clean Sweep / Iron Clyde | A whole world / the whole game without losing a life |
| By a Whisker | Complete a level or torture screen on your last life |
| Top Hero / Number One | Get onto / top today's top heroes |
| Persistence | Play 10 games |

A message comes up at the top of the screen when you unlock one; they are kept in `creatures_achievements.txt`
(delete it to start afresh). Games with unlimited lives unlock none. Started from RecompLauncher, they are also
reported to its Recomp Achievements, with two leaderboards (high score, fastest game), using the
[RecompAchievements](https://github.com/elripalda/RecompAchievements) library (fetched at build time, pinned to one
commit). The list it uses is [`docs/recomp-achievements-list.json`](docs/recomp-achievements-list.json). Outside the
launcher the library does nothing; build with `-DCREATURES_RECOMP_ACHIEVEMENTS=OFF` to leave it out.

### Requirements
- Windows 10 or 11, 64-bit, or a current 64-bit Linux (AppImage; it runs on the Steam Deck too).
- Graphics: any GPU with Direct3D 11 or OpenGL 2.1 (SDL2 picks automatically).
- Any XInput / DirectInput / PlayStation / Switch Pro controller supported by SDL2, or keyboard.
- A sound device is optional (without one the game runs silently at the correct speed).

## Supported game images

The port is built on the **original 1990 Thalamus cassette**. It runs that tape's own boot code, loaders and copy
protection to obtain the game, so no cracked copy is needed. After reading the tapes, the extractor prints a
fingerprint of the game it found (memory and level files, without the bytes that depend on tape timing).

| Image | Size | SHA-1 | CRC32 | Fingerprint |
|---|---|---|---|---|
| Side A | 636264 | `2b6369995dc17db0001e8c18236972d94f61d7c9` | `1ce5f2d6` | reference |
| Side A [a] | 385027 | `54f28442bbf18545db15ea2876fa77db8063440e` | `133c7e87` | same as reference |
| Side A [a2] | 385029 | `c954d63db0706d0f61dbb9110ff0f648328bda7d` | `9e1ef402` | same as reference |
| Side A [a3] | 636691 | `2cf4af2377ddff737826ab85d38adf84c7cbd1ff` | `89033ea3` | same as reference |
| Side A [f] | 385029 | `fc38d830fa1fb158677c152f91ce883cc9a2760c` | `2031a7eb` | same as reference |
| Side B | 1406280 | `7e6916a0581bd5a869e6a5f4cae205b2778d7abd` | `cdef5fca` | `8c34e6e3` (with side A) |
| Side B [a] | 1658081 | `6f3448e09bbd831f04a5dd445be38175c2d1f53e` | `222c5302` | `6d2ba0df` |
| Side B [a3] | 1406284 | `edeec990b4fbeb1f53a64c6c15e0d4f0c6c9f375` | `877dbf20` | `6d2ba0df` |

Side B [a] and [a3] differ from side B in one byte of the third world's level data (`$625C` in file 7: `$04`
instead of `$00`). It isn't known which is the original. Both play.

**Not usable:** side B [a2] (`32f20041…`) is damaged: its third world and file 9 load thousands of wrong bytes,
and the game's own loader has no checksum to notice. The [u] images are incomplete, and side B [f] is a different
(reworked) tape. A single `.tap` holding both sides is not read either, so split it into its two sides.

## Building

Requirements: CMake 3.16+, a C11/C++11 compiler (Visual Studio 2019+, GCC, Clang), Git.

```sh
git clone <this repo> && cd creatures-recomp
cmake -S . -B build -DCREATURES_FETCH_SDL=ON     # on Windows SDL2 is fetched automatically
cmake --build build --config Release
```

- **SDL2**: found via `find_package`, or downloaded and built with `-DCREATURES_FETCH_SDL=ON` (default on Windows).
- **reSID** (SID sound emulation, GPL): downloaded from `github.com/daglem/reSID` by default, or point
  `-DCREATURES_RESID_DIR=<dir>` at any reSID source folder containing `sid.cc` (for example VICE's `src/resid`).
- Without SDL2, only `creatures-extract-tape` and `creatures-headless` are built (useful for tests and CI).

### Tests
```sh
ctest --test-dir build -C Release
```
`test_input`, `test_settings`, `test_menu` and `test_kernal` always run. The lockstep test, which checks the native
tape loader against the original playing the real tape for every file of side B, needs your own cassette: set
`CREATURES_TEST_SIDE_A` and `CREATURES_TEST_SIDE_B` to the two `.tap` files before configuring.

### Recompiled code and the identity check
See [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md). In short:

```sh
MODE=cov OUT=cov tools/identity_check.sh build/creatures-headless creatures_tape.bin 4   # coverage of many situations
python3 tools/recomp.py src/game/recomp_gen.c cov/world1_1.img cov/world1_1.cov ...     # every .img/.cov pair
cmake --build build && tools/identity_check.sh build/creatures-headless creatures_tape.bin 4   # every line: 0 diff
```

### Headless runs
`creatures-headless creatures_tape.bin 3000 -i input.txt -shot 1500:frame.ppm -sidlog sid.txt` runs the game without
a window, with scripted input, saving frames and SID register logs. The options are listed at the top of
`src/main_headless.c`; `-ach` prints each achievement and leaderboard entry as it happens.

## Contributing
Never commit game data, memory dumps, the generated `recomp_gen.c` or disassembly listings containing the game's
bytes. `.gitignore` blocks the common file types.

## Licence
GPL-3.0-or-later (see `LICENSE`); reSID is GPL as well. Creatures itself is © Thalamus / Apex Computer Productions.
This project is not affiliated with or endorsed by any rights holder, and distributes none of their data.
