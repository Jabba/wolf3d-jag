# Wolfenstein 3D → Atari Jaguar Port — Master Plan

This directory holds the step-by-step plan for porting Wolfenstein 3D to the
Atari Jaguar as an open-source (GPL-2.0-or-later) project. The code base is
**Wolf4SDL** — a 32-bit C port of id Software's original source that offers
the id code under the GPL; the port uses only that GPL code. Each step lives in its own numbered file.
Steps are ordered so that every one ends in something you can build and test.

## Goals

- Run the original game logic (`wl_*.c`, from Wolf4SDL) on the Jaguar with as few gameplay
  changes as possible: same maps, same AI, same timing (70 Hz tics).
- Render the 3D view at a playable frame rate (target: 20+ fps full view on
  NTSC, using the Tom GPU and Blitter).
- Digitized sound effects and music through the Jerry DSP.
- Fully playable with the standard Jaguar controller (D-pad, A/B/C, Pause,
  Option, 12-key keypad).
- Build reproducibly on Linux into a cartridge ROM image that runs in
  emulators (BigPEmu, Virtual Jaguar) and on real hardware (Skunkboard,
  Jaguar GameDrive).

## Non-goals

- Recreating the 1994 commercial Jaguar version (its art, levels, or code).
  This is a port of the PC source release only.
- Distributing game data. The ROM is assembled locally from data files the
  user owns (shareware `*.WL1` for development; registered `*.WL6`/`*.SOD`
  if owned). See [19-packaging-and-release.md](19-packaging-and-release.md).

## Key constraints of the target

| Resource | Jaguar | Original PC target |
|---|---|---|
| Resource | Jaguar | Wolf4SDL (desktop) |
|---|---|---|
| Main CPU | Motorola 68000 @ 13.3 MHz, **big-endian**, no unaligned access | x86/ARM, little-endian, unaligned OK |
| Coprocessors | Tom: GPU RISC @ 26.6 MHz (4 KB local RAM), Object Processor, Blitter. Jerry: DSP RISC @ 26.6 MHz (8 KB local RAM), audio DACs, timers | SDL video/audio, OPL emulator |
| RAM | 2 MB shared DRAM | Plenty (loads all of `VSWAP`) |
| Storage | Cartridge ROM, memory-mapped, up to 6 MB | Files on disk |
| Save storage | 128-byte serial EEPROM on cart | Files |
| Video | Object-list display, 8bpp CLUT / 16bpp RGB / CRY bitmaps | SDL surfaces |
| Input | Joypad + keypad | Keyboard, mouse, joystick |

## Architecture in one picture

```
        wl_*.c game logic from Wolf4SDL (mostly unchanged, made endian-clean)
                                  |
   id_ca / id_pm  (adapted: assets read straight from cartridge ROM)
                                  |
   id_vl/id_vh  id_in   id_sd   timer   save       <- id "manager" APIs kept
       |          |       |       |       |
   +------------- platform interface: src/plat.h --------------+
   |                 Jaguar backend: src/jag/                   |
   | jag_video   jag_input  jag_sound  jag_timer  jag_eeprom    |
   +------------------------------------------------------------+
       |          |       |       |
   Object Proc  joypad   DSP     Jerry PIT / VBL
   + GPU raycaster + Blitter
```

A second backend, `src/host/` (SDL2 + a headless variant), implements the same
interface on Linux. It replaces Wolf4SDL's built-in SDL code, is used to make
the code endian-clean before ever touching Jaguar hardware, and stays useful
for debugging game logic later.

## Steps

| # | Step | Outcome |
|---|---|---|
| 01 | [Toolchain & environment](01-toolchain-and-environment.md) | Cross compiler, assembler, linker, emulators, hardware loader working |
| 02 | [Import Wolf4SDL & audit](02-import-and-audit.md) | GPL-only Wolf4SDL in `src/`, inventory of SDL/endian/desktop dependencies |
| 03 | [Platform layer & host build](03-platform-layer-and-host-build.md) | SDL isolated behind `plat.h`; game runs on Linux via the new backend |
| 04 | [Endianness & data formats](04-endianness-and-data-formats.md) | Game runs on a big-endian build (QEMU m68k / byte-swap test) |
| 05 | [Asset pipeline & ROM layout](05-asset-pipeline-and-rom-layout.md) | Host tool converts data files into a ROM-ready asset pack |
| 06 | [Jaguar bootstrap](06-jaguar-bootstrap.md) | "Hello world" ROM: startup, interrupts, 70 Hz timer, debug output |
| 07 | [Video output](07-video-output.md) | Framebuffer, palette, fades, 2D drawing (title screens show) |
| 08 | [Input](08-input.md) | Joypad mapped onto id's input API |
| 09 | [Memory & caching](09-memory-and-caching.md) | id_pm/id_ca ROM-backed; fits in 2 MB |
| 10 | [First playable (68000 renderer)](10-first-playable-68k-renderer.md) | Whole game playable on Jaguar, slow |
| 11 | [GPU raycaster & walls](11-gpu-raycaster.md) | 3D walls drawn by GPU/Blitter |
| 12 | [Sprites & weapons](12-sprites-and-weapons.md) | Scaled actors, statics, player weapon on GPU/Blitter |
| 13 | [Sound effects](13-sound-effects.md) | Digitized + converted AdLib SFX via DSP mixer |
| 14 | [Music](14-music.md) | In-game music |
| 15 | [Menus & UI](15-menus-and-ui.md) | Menus, intermissions, HUD adapted to joypad and TV |
| 16 | [Save data (EEPROM)](16-save-data-eeprom.md) | Settings, high scores, level checkpoints persist |
| 17 | [Performance](17-performance.md) ([strategies](17a-optimization-strategies.md)) | Profiling and target frame rate reached |
| 18 | [Testing & QA](18-testing-and-qa.md) | Demo-playback regression, NTSC/PAL, real hardware |
| 19 | [Packaging & release](19-packaging-and-release.md) | Reproducible ROM build, docs, legal notes |
| 20 | [License cleanup & history rewrite](20-license-cleanup-and-history.md) | Non-GPL files gone from tree and git history; repo safe to publish |

Steps 01–05 can be done without any Jaguar knowledge; 06–09 can be developed in
parallel once 05 exists; 10 is the first big integration milestone; 11–17 are
iterative.

## Conventions for the work

- Ported code lives in `src/`, imported from Wolf4SDL in step 02 as one
  verbatim commit (upstream URL + hash in `docs/UPSTREAM.md`) so later diffs
  against upstream stay readable.
- Target the shareware episode (`WL1`) first; it is the smallest and freely
  available for testing. Add `WL6` and Spear of Destiny later via the existing
  `version.h` defines.
- Each step file has: **Goal**, **Background**, **Tasks** (checklist),
  **Deliverables**, **Done when**, **Risks**. Tick tasks off in the files as
  work progresses.

## License

- The port is licensed **GPL-2.0-or-later**, based on Wolf4SDL's GPL option
  for the id code (`license-gpl.txt`).
- Non-GPL parts of Wolf4SDL — the MAME OPL2 emulator (`mame/`,
  `GP2X/fmopl.cpp`, non-commercial licence) and `signon.cpp` (embedded id
  artwork) — were excluded from every build from step 02 on, and **removed
  from the tree and the whole git history in step 20** (2026-12-01), together
  with the unused 2013 `wolf4sdl/` copy. The GPL DOSBox OPL emulator (`dbopl.cpp`) is kept
  only for the offline audio tools.
- Only Wolf4SDL's GPL code is used; no other copy of id's source.
- Game data stays copyrighted by id/ZeniMax and must never be committed or
  distributed with the port. Users supply their own data files.
