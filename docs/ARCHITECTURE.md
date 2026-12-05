# Architecture

How the Jaguar port is put together. Hardware details are in
[JAGUAR.md](JAGUAR.md), data formats in [PAKFORMAT.md](PAKFORMAT.md) and
[SAVEDATA.md](SAVEDATA.md), and the reasons behind each part in the step
files in [plans/](plans/README.md).

## Overview

```
              PC (build time)                          Jaguar (run time)
 game data ──> tools/mkpak  ──> asset pack ──┐
 (*.WL1)       tools/adlib2pcm (OPL -> PCM) ─┤──> cartridge ROM (.j64, 6 MB)
               tools/mktables (trig tables)  │      68000: game logic, 2D screens
 src/*.c (Wolf4SDL game code) ───────────────┤      GPU:   raycast, walls, sprites
 src/jag/ (platform layer, GPU/DSP code) ────┘      DSP:   sound mixer, music
```

The game code in `src/` is Wolf4SDL's, changed only where the port needs it.
It talks to the machine only through `src/plat.h` (video, input, timer,
sound, files, non-volatile memory). There are three backends:

| Backend | Files | Used for |
|---|---|---|
| Jaguar | `src/jag/` | the cartridge |
| SDL2 | `src/host/plat_sdl.c` | playing and debugging on Linux |
| headless | `src/host/plat_headless.c` | automated tests (virtual clock, scripted input, screenshots) |

The same game code also builds big-endian for m68k Linux and runs under
QEMU (`make host-be-test`), so byte-order bugs show up on the PC.

## Build-time asset processing

Everything the Jaguar would be slow at, or could not hold in 2 MB of RAM, is
done on the PC:

- `tools/mkpak/mkpak.py` converts the data files into one **asset pack**
  in the Jaguar's byte order: maps, graphics and the VSWAP pages,
  decompressed and aligned so the game uses them **in place from ROM**
  (`src/pak.c`, `src/id_ca.c`, `src/id_pm.c`). Wall textures are copied to
  RAM at start-up because the renderer reads them for every column.
- `tools/adlib2pcm` plays the AdLib sound effects and music through the
  GPL DOSBox OPL emulator, exactly as Wolf4SDL drives the chip. Effects
  are stored as 16-bit PCM at 7042 Hz, music as 4-bit IMA ADPCM with
  keyframes for resuming.
- `tools/mktables.c` generates the trigonometry and projection tables
  (`build/gen/wl_tables.c`), so the 68000 needs no floating point.
- `tools/checkdata.py` (`make rom`) finds the user's files and checks their
  version.

## Run time: who does what

**68000 (13.3 MHz)** runs the game: Wolf4SDL's logic at 70 Hz tics, the
2D screens and menus, input and the save data. For the 3D view it builds
the wall and sprite tables for the GPU, then runs the next tic's game logic
while the GPU draws.

GPU commands go through a small queue (`jag_gpu_post` in
`src/jag/jag_sys.c`): the raycast runs at once (the 68000 needs its
results), the floor, walls and sprites are queued, and the GPU-idle
interrupt starts the next one. When the GPU raises its CPU interrupt on
going idle (`gpu_walls.s` writes `G_CTRL`), the 68000, if it has nothing
else to do, waits with `STOP` instead of polling the mailbox, which would
take the bus from the GPU and the Blitter (`jag_gpu_wait`,
`jag_gpu_idle_wait`; `JAG_GPU_POLL` builds the old loop). Everything a
queued command reads stays unchanged until the next `plat_gpu_sync`.

**GPU (Tom, 26.6 MHz, 4 KB local RAM)** runs `src/jag/gpu_walls.s`, which
waits for commands in a mailbox in DRAM (`jag_mailbox`, address at
`$F03FFC`):

| cmd | job | C reference |
|---|---|---|
| 3 | raycast: one ray per column, doors and pushwalls included | `src/host/plat_raycast.c` |
| 1 | textured wall columns | `src/host/plat_walls.c` |
| 4 | scaled sprites and the weapon, clipped against the walls | `src/host/plat_walls.c` |
| 5 | textured floor and ceiling (`FLOORS=1`; an overlay loaded over the raycast code, see [FLOORS.md](FLOORS.md)) | `src/host/plat_floor.c` |

The C references are what the host builds use; the GPU output must match
them pixel for pixel (`make jag-raycheck`, `make jag-demotest`). The
raycast also sets the visibility flags the enemy AI reads, which is why it
must match exactly.

**DSP (Jerry, 26.6 MHz)** runs `src/jag/dsp_sound.s`: an I2S interrupt at
20774 Hz mixes five channels (four digitized sounds, one AdLib effect) and
the ADPCM music, with linear interpolation from 7042 Hz and per-channel
left/right volume. The 68000 controls it through tables in DSP RAM
(`$F1BF00` channels, `$F1BF80` music).

**Object Processor** shows 320x200 8-bit bitmaps with a 256-colour
palette (CLUT), from three framebuffers (one shown, one waiting for the
VBL, one being drawn: drawing never waits for the VBL). 2D screens are
copied from the game's screen buffer into a framebuffer. During play the
3D view is drawn straight into a framebuffer (`plat_view_begin` in
`src/jag/plat_jag.c`) and the object list shows it with the screen buffer
(border, status bar) around it in four strips, so there is no per-frame
copy. When the game draws into the screen buffer between frames,
`plat_screen_lock` (called by `VL_LockSurface` with the rectangle about to
be drawn) waits for the GPU only if the GPU draws into that buffer, and
copies the last view into the screen buffer only if the rectangle overlaps
the view. So the status bar can change while the GPU draws. The VBL
interrupt rewrites the object list every field.

**Jerry timer 1** gives the 70 Hz tic clock (NTSC and PAL values).

## 68000 code: what is slow

The 68000 multiplies and divides only 16-bit numbers in hardware. GCC turns
every 32-bit `*`, `/` and `%` into a library call (`__mulsi3`, `__divsi3`,
`__udivsi3`), and an `int` index like `y * pitch` is 32-bit. Worse, a store
through a `byte *` may alias any global, so in a pixel loop GCC reloads
globals like `curPitch` and redoes the multiply for every pixel. The port
fixes the hot ones with row pointers (`VL_PlanarToLinear`, the latch and
font copies in `src/id_vl.c` and `src/id_vh.c`) and the fades with a table
built by additions (`FadeTable`), all giving the same pixels and colours
as before. For a profile, `WOLF_PROFILE` builds export `prof_frames`,
`prof_time`, `prof_logic` and `prof_in3d` for emulator scripts, and
`WOLF_PROFILE_QUIET` hides the overlay (PC sampling in JagMCP:
`cpu.get_state` between short `emu.run_cycles` steps).

## Memory map

```
ROM  $800000  cartridge header ($800400 bus config, $800404 entry point)
     $802000  68000 code and constants (GPU/DSP programs included)
     ...      asset pack (most of the ROM), .data image
RAM  $000000  68000 vectors
     $004000  .data, .bss, then the heap: framebuffers, wall textures,
              level data, game state
     $1F0000  stack (64 KB, grows down from $200000)
GPU  $F03000  gpu_walls.s (4 KB, nearly full); $F03FFC mailbox pointer
DSP  $F1B000  dsp_sound.s; $F1BF00 channel table, $F1BF80 music state
```

## Correctness checks

Wolfenstein's built-in demos replay recorded input, so any difference in
game logic makes them drift. `src/wl_tichash.c` hashes the game state
every tic (and the screen every frame) and the tests compare these hashes
with the PC reference in `tests/`:

- `make test`: all host checks (x86, big-endian m68k under QEMU, the asset
  pack only, the raycaster, the save-data format, the console menus).
- `make jag-demotest`: the same demo check on the Jaguar itself (in JagMCP
  it takes about half an hour of console time, about 1.5 hours of host
  time; the frame hash reads the screen through `VL_LockSurface`, so it
  sees the 3D view drawn in its own framebuffer).

See [test-checklist.md](test-checklist.md) for the manual checks.

## Save data

The console menus (`CONSOLE_UI`, `src/wl_menu_console.c`) replace the PC's
configuration files and save games with 128 bytes in the cartridge EEPROM
(`src/savedata.c`, driver `src/jag/jag_eeprom.c`): settings, seven high
scores and a level-start checkpoint, with a checksum. Only changed words
are written.
