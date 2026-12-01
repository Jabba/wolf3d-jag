# Step 02 — Code Base Import & Audit (Wolf4SDL)

## Goal

Import Wolf4SDL as the project's code base under a clean GPL-2.0-or-later
license, strip everything that isn't needed or isn't GPL-compatible, and write
down every remaining dependency on SDL, little-endian byte order and desktop
features, so later steps have a checklist.

## Why Wolf4SDL

- Licensing: Wolf4SDL offers the original id code under the GPL
  (`license-gpl.txt`), which allows an open-source project.
- Technically, most of the "16-bit DOS → 32-bit C" work is already done:
  no x86 assembly, no segmented pointers, no compiled scalers, C raycaster
  (`AsmRefresh` in `wl_draw.cpp`), no `ID_MM`, `VSWAP` loaded into one block.

The port uses only Wolf4SDL's GPL code; no other copy of id's source is used.

## Background — what Wolf4SDL looks like

~37k lines of C-style C++ (`.cpp`, no STL/classes/templates/`new`).

| Module | Role | Port impact |
|---|---|---|
| `wl_main.cpp` | startup, command line, config, save/load | heavy: files, args, SDL init |
| `wl_game.cpp`, `wl_play.cpp` | game loop, level setup, demos | light |
| `wl_act1/2.cpp`, `wl_state.cpp`, `wl_agent.cpp` | actors, AI, player | light (endianness of data only) |
| `wl_draw.cpp` | raycaster `AsmRefresh`, `ScalePost`, `ScaleShape`, `SimpleScaleShape`, `ThreeDRefresh` | reference for GPU code; keep C path |
| `wl_menu.cpp`, `wl_inter.cpp`, `wl_text.cpp` | menus, intermissions, help | adapt to joypad/EEPROM |
| `wl_debug.cpp` | debug keys | keep under `#ifdef` |
| `id_vl.cpp` | SDL surfaces, palette, fades, latches (`SDL_Surface`, `SDL_Color` in its API) | replace |
| `id_vh.cpp` | pics, fonts, tile8, scaled-coordinate drawing | adapt |
| `id_in.cpp` | SDL events, keyboard, mouse, joystick | replace |
| `id_sd.cpp` | SDL_mixer, OPL emulator, PC speaker | replace |
| `id_ca.cpp` | file loading, Huffman, Carmack/RLEW (raw `fread`) | adapt |
| `id_pm.cpp` | loads whole `VSWAP` into `malloc`'d block | replace with ROM pointers |
| `id_us_1.cpp` | user utilities, RNG, printing | adapt (`SDL_GetTicks` in RNG seed) |
| `wl_atmos/cloudsky/parallax/shade/floorceiling/dir3dspr.cpp` | optional extras behind `USE_*` | exclude from the build |
| `signon.cpp` | 650 KB of id sign-on screen art | exclude from the build; delete in step 20 |
| `mame/`, `GP2X/fmopl.*` | MAME OPL2 emulator, **non-GPL** | exclude from the build; delete in step 20 |
| `dosbox/dbopl.cpp` | DOSBox OPL2 emulator, GPL | move to `tools/` (offline audio conversion only) |
| `sdl_winmain.cpp`, `dc/`, `GP2X/`, `macosx/`, `win/`, IDE project files | other platforms | delete |

## Tasks

### Import
- [x] Decide the upstream: the cloned `lazd/wolf4sdl` (2013 snapshot) or the
      maintained `fabiangreffrath/wolf4sdl` fork (SDL2, bug fixes). Check
      that the chosen fork still offers the GPL option for the id code and
      that its later contributions are GPL-compatible. Recommendation:
      maintained fork, unless it pulled in non-GPL code.
- [x] Import into `src/` as one commit, recording the upstream URL and commit
      hash in `docs/UPSTREAM.md` (this keeps the GPL provenance traceable).
      The source for the import is the `wolf4sdl/` directory in this repo (a
      copy of `lazd/wolf4sdl` at commit
      `3d41ccce8f8fecbed83aa9d8d42734c2c7e62374`, without its `.git`); remove it
      once `src/` exists.
- [x] Second commit: delete `sdl_winmain.cpp`, `dc/`, `macosx/`, `win/`,
      the rest of `GP2X/`, IDE files and `license-id.txt`; keep
      `license-gpl.txt` as the root `LICENSE`.
- [x] **Do not delete the non-GPL files yet** (`mame/`, `GP2X/fmopl.*`,
      `signon.cpp`, `license-mame.txt`): they stay in the tree but are never
      compiled or linked. Removing them from the tree *and* from git history
      is step 20 (decided 2026-11-27).
- [x] Hard-code `USE_GPL` and remove the `#ifdef` paths that reference
      `fmopl`.
- [x] Decide C vs C++: rename `.cpp` → `.c` and fix the few C++-isms
      (`bool`, declarations, `//` is fine in C99), **or** keep C++ and compile
      with `-fno-exceptions -fno-rtti -fno-threadsafe-statics`.
      Recommendation: convert to C99. Bare-metal 68000 C is the simpler
      toolchain story, and JRISC interop is easier from C.

### Audit (write results into `docs/porting-inventory.md`, file:line)
- [x] **SDL usage** per file (roughly 50–100 calls each in `id_vl`, `id_in`,
      `id_sd`; a few in `wl_main`, `wl_menu`, `wl_play`, `id_vh`,
      `id_us_1`). Mark where SDL types leak into game-facing APIs
      (`VL_SetPalette(SDL_Color*)`, latches as `SDL_Surface*`,
      `GetTimeCount()` = `SDL_GetTicks()*7/100` in `id_sd.h`).
- [x] **Byte order:** every `fread`/`read` of file data (~50 sites in
      `id_ca`, `id_pm`, `wl_main`, `wl_game`) and every struct read directly
      from a file. Wolf4SDL does no byte swapping anywhere.
- [x] **Alignment:** word/long reads from byte buffers at possibly odd
      addresses (fine on x86, crash on the 68000): map data, sprite posts,
      demo streams, audio chunks.
- [x] **Resolution scaling:** `scaleFactor`, `screenWidth/Height`,
      `*ScaledCoord` functions — the Jaguar build is fixed at 320x200, so
      these can be simplified (factor 1).
- [x] **Desktop features:** command-line parsing, config file, save files,
      `--res`, `--bits`, fullscreen, mouse grab, joystick mapping.
- [x] **Memory:** all `malloc` sites and sizes (`PMPageData` for the whole
      `VSWAP`, demo buffer, sound buffers, `wallheight`, screen buffers) —
      input for the RAM budget in step 09.
- [x] **Game-variant defines** (`version.h`: `GOODTIMES`, `CARMACIZED`,
      `UPLOAD`, `SPEAR`, `SPEARDEMO`, `JAPAN`, `APOGEE_1_0`, …): decide the
      supported set. Start with shareware WL1 (`UPLOAD`), then WL6, then SOD.
- [x] **Behaviour changes vs the original** worth knowing (from Wolf4SDL's
      history and notes): demo compatibility, RNG seeding, any gameplay fixes upstream
      added.

## Outcome (2026-11-27)

- Upstream: `fabiangreffrath/wolf4sdl` tag `20251124` (see `docs/UPSTREAM.md`).
  It already dropped MAME (`fmopl`) and `USE_GPL`, so there is no `USE_GPL`
  switch to hard-code; its OPL emulator is Nuked-OPL3 (LGPL-2.1+).
- Commits: verbatim import `59535eb`, trim `a6233d5`. `signon.cpp` stays in
  the tree but is not built (`USE_SIGNON` off).
- C vs C++: **C99**, conversion done in step 03 together with the SDL
  removal (see `docs/porting-inventory.md` §9).
- Inventory: `docs/porting-inventory.md`.
- [x] The trimmed tree builds warning-free with `src/Makefile` and plays the
      shareware demo loop on Linux (`--demotest`, data in `data/wl1/` with
      lowercase names).

## Deliverables

- `src/` containing the trimmed Wolf4SDL code base (only GPL code is built;
  the non-GPL files are still present until step 20), still building
  and running on Linux with SDL.
- `docs/UPSTREAM.md`, `docs/porting-inventory.md`, root `LICENSE` (GPL-2.0).

## Done when

- The trimmed tree builds and plays on Linux (with `USE_GPL`, no MAME code compiled or linked).
- Every SDL, byte-order, alignment and desktop dependency is listed with the
  step that handles it.

## Risks

- Provenance gaps: if a fork mixes in code under unclear licenses, stay on an
  older, clearly-GPL commit.
- Upstream bug fixes may change behaviour relative to the original game (e.g.
  demo playback); note them, don't revert blindly.
