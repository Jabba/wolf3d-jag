# wolf3d-jag — Wolfenstein 3D for the Atari Jaguar

Open-source (GPL-2.0-or-later) port of Wolfenstein 3D to the Atari Jaguar,
based on **Wolf4SDL**. Non-commercial hobby project.

## Current status

- Step 01 (toolchain) is done: `make jag-hello` builds `build/hello.j64`
  (red screen = OK); verified in BigPEmu and Virtual Jaguar Rx. Toolchain is in `~/jaguar/toolchain`, see `docs/BUILDING.md`.
- The full plan is in `docs/plans/` — start with `docs/plans/README.md`, then
  the numbered step files (01–20). Each step has Goal / Background / Tasks
  (checkboxes) / Deliverables / Done when / Risks.
- Step 02 is done: Wolf4SDL `20251124` imported into `src/` (see
  `docs/UPSTREAM.md`, `docs/porting-inventory.md`); the upstream SDL2 build
  (`make -C src`) plays the demo loop with data from `data/wl1/`.
- Step 03 (platform layer, C99, host build) is done: game code uses only
  `src/plat.h`; backends in `src/host/`. `make host`, `make host-headless`,
  `make test-demos` (demo hashes must match `tests/demo-hashes-wl1.txt`).
  Run `make test-demos` after any change to game code.
- Step 04 (endianness) is done: `make host-be-test` runs the demos big-endian
  under qemu-m68k and they match. Load-time byte swapping via `src/endian.h`.
- Step 05 (asset pack) is done: `tools/mkpak/`, `docs/PAKFORMAT.md`,
  `src/pak.c`, `--pak` option, `src/jag/rom.ld`; `make test-pak` and
  `make romtest`. Tests also compare per-frame image checksums
  (`tests/frame-hashes-wl1.txt`).
- Step 06 (Jaguar bootstrap, `src/jag/`) is done: verified in Virtual Jaguar
  and BigPEmu (`make jag-boot`, `make jag-crashtest`). Hardware
  facts and emulator quirks: `docs/JAGUAR.md`.
- Step 07 (video) is done in Virtual Jaguar: `make jag` builds the whole
  game as `build/wolf3d.j64`; it runs the demo loop (2D screens + slow 3D).
  Trig/projection tables are generated on the host (`tools/mktables.c`).
- Step 08 (joypad) is done: pad buttons become key events; verified in
  BigPEmu.
- Step 09 (memory) is done: assets used in place from ROM; every WL1 level
  loads with ~1.58 MB free (`make jag-memtest`).
- Steps 10-12 and 17 (optimisation) are largely done: the GPU does the
  raycast (pushwalls included), walls and sprites; the 68000 runs the game
  logic in parallel. ~31 ms per frame (~32 fps) at full view in Virtual
  Jaguar (`docs/perf-baseline.md`, `docs/plans/17a-optimization-strategies.md`).
  Open items are noted in the step files (episode 1 playthrough, PAL).
  `make jag-demotest` passes in full in JagMCP (2026-11-30). GPU RAM is full (4084 of 4092 bytes; more code goes in overlays, docs/FLOORS.md).
- Debugging on a netlist-accurate emulator: JagMCP (`../JagMCP`), see
  `docs/JAGUAR.md`; `make jag-fast` skips the intro screens. Host tests:
  `make test-demos test-raycast host-be-test`.
- Steps 13-14 (sound) are done: the DSP mixes 4 digitized channels, the
  AdLib effects and the music, both pre-rendered from the OPL data on the
  host (`tools/adlib2pcm`, GPL DOSBox OPL; pack sections ADLIBPCM, MUSICPCM).
- Step 15 (console menus, `CONSOLE_UI`, `src/wl_menu_console.c`) and step 16
  (EEPROM save data, `docs/SAVEDATA.md`) are done; BigPEmu checks noted in
  the step files. Headless UI tests: `WOLF_INPUT`/`WOLF_NVRAM`
  (`src/host/plat_headless.c`).
- Step 18: `make test` runs every host check; `docs/test-checklist.md`.
- Step 19 (packaging) is done for WL1: `make rom DATA=...`
  (`tools/checkdata.py`), README.md, `docs/ARCHITECTURE.md`. WL6/SOD are
  refused for now (WL6 needs ~9 MB; open item in the step file).
- Step 20 is done: non-GPL files removed; the history was squashed into a
  single commit and pushed (2026-12-01).
- Textured floor/ceiling (developed on `mod/floor-ceiling`, merged into
  `main` and pushed 2026-12-05): `FLOORS=1`, GPU cmd 5 overlay, half
  horizontal resolution by default (`docs/FLOORS.md`), played on hardware.
  Also merged with it (2026-12-03..05):
  3D view shown straight from one of three framebuffers, the 68000 waits
  with STOP on a GPU-idle interrupt, a GPU command queue, faster status
  bar, fades, full-screen pictures and menu text (numbers in
  `docs/perf-baseline.md`). JagMCP ~96 ms per frame with floors; the GPU is
  the limit, next idea: the DSP draws part of the floor. `make jag-demotest`
  still to be rerun on this code. The user's mod data (`Wolf3d_MOD/`,
  git-excluded) is only read, never committed. The death/level-start
  fizzle stays as upstream (user's decision).
- **Next work:** make the repo public (user's decision), manual checklist
  passes (BigPEmu, hardware), then a release tag.
  Tick checkboxes in the step files as tasks are completed, and update this
  "Current status" section when a step is finished.

## Repository layout

```
CLAUDE.md          this file
README.md          user guide (build, controls, differences, legal)
docs/              plans/ (the port plan, 01..20), BUILDING, ARCHITECTURE,
                   JAGUAR (hardware facts), PAKFORMAT, SAVEDATA, UPSTREAM
src/               game code (Wolf4SDL 20251124) + plat.h (platform interface)
src/jag/           Jaguar backend (68000 C, GPU and DSP assembly)
src/host/          SDL2 and headless Linux backends (C references for the GPU)
tools/             mkpak (asset pack), adlib2pcm (OPL -> PCM), checkdata, toolchain
tests/             reference hashes and test scripts (make test)
data/, build/      user game data and build output (gitignored)
```

## Upstream provenance

The game code is Wolf4SDL `20251124` (`github.com/fabiangreffrath/wolf4sdl`),
see `docs/UPSTREAM.md`.

Git remote: `github.com/Jabba/wolf3d-jag` (private). Keep the verbatim
import into `src/` and the cleanup as separate, reviewable commits in step 02.

## Licensing rules — follow strictly

- Wolf4SDL offers the id code under the id license **or** GPL; this project
  uses the **GPL** (root `LICENSE`).
- **Never use or reintroduce** non-GPL code: the MAME OPL emulator
  (`mame/`, `GP2X/fmopl.cpp`) must never be compiled, linked or called. Only
  the GPL DOSBox OPL emulator (`tools/adlib2pcm/dbopl.cpp`) may be used, and
  only in host-side tools.
  The imported upstream uses Nuked-OPL3 (`src/opl3.c`, LGPL-2.1+): host only.
- `signon.cpp` (embedded id artwork) is never built either.
- Step 20 (2026-12-01) removed these files and the old `wolf4sdl/` copy
  from the tree and the whole git history. Never add them back.
- Work only from the GPL code base (Wolf4SDL's GPL option). **Never use any
  other copy of id's source** (no reading, comparing or copying); check
  original behaviour against Wolf4SDL itself.
- **Never commit game data** (`*.WL1`, `*.WL6`, `*.SOD`, `*.SDM`, any case) or
  ROM images built from it. Users supply their own data; develop against the
  shareware episode (WL1).
- Don't recreate assets or code from the 1994 commercial Jaguar version.

## Key technical facts (details in the plan)

- Target: 68000 @ 13.3 MHz (big-endian, faults on odd-address word/long
  access), Tom GPU + Blitter + Object Processor, Jerry DSP, 2 MB RAM,
  memory-mapped cartridge ROM (up to 6 MB), 128-byte EEPROM.
- Wolf4SDL is little-endian only (raw `fread`, no byte swapping) and calls SDL
  directly from `id_vl`, `id_in`, `id_sd` and others. Steps 03–04 fix both.
- Game logic runs on 70 Hz tics (`TimeCount`); built-in demo playback must stay
  in sync across host, big-endian QEMU and Jaguar builds — it is the main
  correctness test (`make test-demos`, `src/wl_tichash.c`).
- Rendering affects game logic: the renderer sets `FL_VISABLE` on actors and
  the AI reads it. Keep 320x200 and identical visibility in any new renderer.
- Some source files contain DOS code-page bytes (not UTF-8): edit them
  byte-preserving (e.g. as latin-1).
- GPU code must run from its 4 KB local RAM; the C renderer in
  `wl_draw.cpp` (`AsmRefresh`, `ScalePost`, `ScaleShape`) is the reference for
  the GPU versions (steps 11–12).

## Working conventions

- Change game logic only where the port requires it; keep diffs against
  upstream readable.
- Every step should end in something that builds and runs (host or Jaguar).
- Confirm GPU/Blitter/DSP behaviour on BigPEmu or real hardware, not only
  Virtual Jaguar.
- Toolchain details (gcc `m68k-elf`, `rmac`, `rln`, emulators) come from the
  plan and were not verified online; check current versions in step 01 and
  record them in `docs/BUILDING.md`.
