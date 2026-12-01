# Step 03 — Platform Layer & Host Build

## Goal

Separate Wolf4SDL's game code from SDL behind a small platform interface
(`src/plat.h`), with an SDL2 backend for Linux. After this step, the game
code has no `#include <SDL.h>` anywhere, and the Jaguar backend (steps 06–08,
13) only has to implement `plat.h`.

## Background

Wolf4SDL already solved the 16-bit → 32-bit problem, but SDL is woven
through `id_vl`, `id_in`, `id_sd` and a few other files, and SDL types appear
in APIs the game calls (`SDL_Color` palettes, `SDL_Surface` latches,
`SDL_GetTicks` timing).

## Tasks

### Define the platform interface
- [x] `src/plat.h`:
  ```c
  void      plat_init(void);
  void      plat_shutdown(void);
  byte     *plat_backbuffer(void);                    // 320x200 8bpp
  void      plat_present(void);                       // flip at next VBL
  void      plat_set_palette(const byte *rgb6x3);     // 256 x 6-bit RGB
  void      plat_wait_vbl(int n);
  longword  plat_timecount(void);                     // 70 Hz tics
  word      plat_read_pad(void);                      // Jaguar-style bits
  void      plat_sfx_play(int chan, const void *pcm, int len, int rate,
                          int lvol, int rvol);
  void      plat_sfx_stop(int chan);
  int       plat_sfx_playing(int chan);
  void      plat_music_start(int track);              // see step 14
  void      plat_music_stop(void);
  int       plat_save_read(void *buf, int len);       // see step 16
  int       plat_save_write(const void *buf, int len);
  void      plat_debug_print(const char *s);
  ```
- [x] Replace SDL types in game-facing APIs:
  - `SDL_Color` palettes → `byte pal[768]` (6-bit RGB, like the original)
  - latch `SDL_Surface*` → plain `byte*` buffers with width/height
  - `GetTimeCount()` → `plat_timecount()`; `US_InitRndT` seed no longer
    from `SDL_GetTicks` (use `plat_timecount()`, or fixed when demos run)

### Rewrite the manager modules against `plat.h`
- [x] `id_vl.c`: draw into `plat_backbuffer()`; fades via
      `plat_set_palette`; drop `screenBits`, `fullscreen`, double-buffer
      options; fix `scaleFactor = 1`, 320x200 (remove `--res` paths).
- [x] `id_in.c`: build `Keyboard[]`, `LastScan`, `buttonstate` from
      `plat_read_pad()`; remove mouse/joystick-calibration code (the full
      control mapping is done in step 08).
- [x] `id_sd.c`: keep the priority/positioning logic, call `plat_sfx_*`;
      remove SDL_mixer and the runtime OPL emulator (AdLib SFX and music are
      converted offline in steps 13–14). On host, temporarily allow the
      digitized sounds only.
- [~] `wl_main.c`: remove command-line parsing (keep a few debug options as
      compile-time defines), config file I/O moves to step 16's save layer.
- [x] File I/O: route all data access through a small `fs_*` abstraction
      (`fs_open/read/seek/size`) so step 09 can swap in a ROM backend.

### Backends
- [x] `src/host/plat_sdl.c` (SDL2): window with 4:3 scaling, 70 Hz timer,
      keyboard mapped **to the Jaguar pad bitmask** (so input code is shared),
      SDL audio mixing for `plat_sfx_*`, a file for `plat_save_*`.
- [x] `src/host/plat_headless.c`: no window/audio; runs demos as fast as
      possible and prints per-tic checksums (used in step 04 and step 18).
- [x] Makefile targets `host` and `host-headless`; debug flavour with
      `-fsanitize=address,undefined`.

## Outcome (2026-11-27)

Done differently from the task list above, on purpose:

- **Interface** (`src/plat.h`): video (`plat_present`, `plat_set_palette`),
  time (`plat_time_ms`, `plat_timecount`, `plat_delay_ms`), input as
  key events (`plat_poll_event`), digitized sound (`plat_sfx_*`, 4
  channels), read-only data files (`plat_fopen/fread/fseek/fsize/fclose`).
  Not added yet, because nothing uses them before their step: pad bits
  (step 08), music (14), save data (16).
- **Input:** the game keeps its keyboard model; scan codes are the original
  PC set-1 codes again (`id_in.h`), and backends send key events. The SDL
  backend translates SDL keys; the Jaguar backend will turn pad buttons into
  keys (step 08). Mouse and joystick report "not present".
- **Palette:** `wlcolor_t` (8-bit RGB, same layout as `SDL_Color`) instead
  of 6-bit triples, to keep the fade code unchanged.
- **Screen:** fixed 320x200 (`screenWidth`, `screenHeight`, `scaleFactor`
  are constants in `id_vl.h`); `--res`, `--resf`, `--fullscreen`,
  `--joystick*`, `--samplerate`, `--audiobuffer` removed. Alt+Enter toggles
  fullscreen in the SDL backend. The rest of the command line stays for the
  host (`--demotest`, `--tedlevel`, `--configdir`, ...); config and save
  files still use POSIX I/O on the host (step 16 replaces them).
- **Sound:** digitized sounds play through `plat_sfx_*` from the page data
  (no conversion buffers). AdLib/PC speaker sounds and music are silent
  until steps 13/14. `AdLibPresent`/`SoundBlasterPresent` stay true and the
  sound modes are unchanged, because they influence game logic (boss death
  timings depend on `DigiMode`, `wl_act2.c`).
- **C99:** all game code is C (`.cpp` → `.c`); C++ features replaced
  (`std::unordered_map`, reference parameters, overloads, `bool`).

- Verified 2026-11-27: two levels of episode 1 played with the ASan/UBSan
  host build, no reports; `make test-demos` matches all four demos.

### Demo reference and what it showed

- `src/wl_tichash.c` hashes the game-logic state every play-loop frame
  during demos (`WOLF_TICLOG=<file>`, `WOLF_TICLOG_VERBOSE=1` for per-section
  hashes). Reference: `tests/demo-hashes-wl1.txt`, produced by upstream
  Wolf4SDL (commit `b7daeaa`) **at 320x200**; `make test-demos` compares.
- **Rendering affects game logic**: at upstream's default 640x400 the demos
  diverge from 320x200 (frame 189 of demo 0, actors), because the renderer
  sets `FL_VISABLE` on visible actors and the AI uses it. The port renders at
  320x200, so the reference must too — and the GPU raycaster (step 11) must
  produce exactly the same visibility as the C renderer.
- In all four shareware demos the player dies before the demo data ends
  (`ex_died`). This is upstream behaviour on v1.4 data; compare with the DOS
  original in DOSBox in step 18.
- UBSan: upstream left-shifts negative values (`wl_state.c`); GCC defines
  this, so `shift-base` is excluded in `SANITIZE=1` builds.

## Deliverables

- `src/plat.h`, `src/host/plat_sdl.c`, `src/host/plat_headless.c`.
- `make host` builds `build/wolf3d-host`; plays shareware WL1 from `data/`.

## Done when

- `grep -rn SDL src/ --exclude-dir=host` finds nothing.
- Episode 1 playable on Linux, no ASan/UBSan reports.
- Built-in demos play back without desync; headless per-tic checksums are
  stable across runs (this becomes the reference for later steps).

## Risks

- Demo desyncs after refactoring are bugs — fix before moving on.
- Don't "improve" game logic; only change what the platform split requires.
