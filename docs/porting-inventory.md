# Porting inventory

What in the imported Wolf4SDL tree (`src/`, upstream tag `20251124`) depends
on SDL, little-endian byte order, unaligned access or desktop features, and
which plan step deals with it. Line numbers refer to the import as of step 02;
they drift as the code changes, so search by name.

## 1. SDL usage

Counts are lines mentioning `SDL_`/`Mix_`.

| File | Lines | What | Step |
|---|---|---|---|
| `id_sd.cpp` | 90 | SDL_mixer channels, `Mix_HookMusic` music callback, `SDL_AudioCVT` sample conversion, OPL emulator feed | 03 (host), 13/14 (Jaguar) |
| `id_vl.cpp` | 70 | window/renderer/texture, `screenBuffer`/`curSurface` 8-bit surfaces, palette, fades, `VL_*` drawing on surfaces | 03, 07 |
| `id_in.cpp` | 67 | event loop, keyboard (`std::unordered_map<ScanCode,boolean> Keyboard`), mouse, joystick (`SDL_Joystick`) | 03, 08 |
| `id_vh.cpp` | 19 | latch pics as `SDL_Surface` (`LatchesCache`, `VH_MemToScreen…`), `SDL_BlitSurface` | 03, 07 |
| `id_vl.h` | 17 | **API leak:** `SDL_Color` in `VL_SetPalette`/`VL_GetPalette`/`VL_FadeIn/Out`; `SDL_Surface*` in `VL_LockSurface`, `VL_MemToScreenScaledCoord`, latch functions; `VL_WaitVBL` = `SDL_Delay` | 03 |
| `id_sd.h` | 2 | **API leak:** `GetTimeCount()` = `SDL_GetTicks()*7/100`; `Delay()` = `SDL_Delay` | 03 (plat timer), 06 (Jaguar 70 Hz timer) |
| `wl_def.h` | 2 | `GetTicks()` = `SDL_GetTicks()*7/100` (1322); `SDL_Surface *` in a prototype (967) | 03 |
| `wl_main.cpp` | 10 | `SDL_Init`, joystick count, `SDL_syswm` window info (1231–1256); `SDL_GetTicks` RNG/timing (1148); `SDL_Color` palette (1576) | 03 |
| `wl_menu.cpp` | 15 | `SDL_Delay` (×10), `SDL_GetRelativeMouseState` (3969), `SDL_Color` (459) | 03, 15 |
| `wl_play.cpp` | 6 | mouse (337), frame limiter `SDL_GetTicks`/`SDL_Delay` (401–405), `SDL_Color` palette shifts (939–955) | 03 |
| `wl_draw.cpp` | 3 | frame timing (1098–1103), `SDL_BlitSurface` for the status bar (1655) | 03, 10 |
| `wl_inter.cpp` | 3 | `SDL_Color` (43, 59), `SDL_Delay` (384) | 03 |
| `id_us_1.cpp` | 2 | `SDL_Delay` (747), `SDL_GetTicks` seeds the RNG (778) | 03 |
| `wl_text.cpp` | 1 | `SDL_Delay` (615) | 03 |
| `wl_game.cpp` | 1 | `#include <SDL_mixer.h>` (5) | 03 |
| `wl_debug.cpp` | 1 | `SDL_SaveBMP` screenshot (140) | 03 (host only) |
| `wl_shade.cpp` | 4 | `SDL_Color` (optional `USE_SHADING`, not built) | — |

**Plan for step 03:** a `plat.h` with: palette as `byte[768]` (6-bit or
8-bit RGB triples) instead of `SDL_Color`; an 8-bit `screen` buffer
(320×200) plus `plat_present()`; latches as plain byte buffers; `plat_ticks()`
(70 Hz) and `plat_delay()`; input events; an audio mixer callback.

## 2. Byte order (raw reads of little-endian data)

Wolf4SDL does no byte swapping. `READWORD`/`READLONGWORD` in `wl_def.h`
(1349–1361) are already endian-safe (byte-wise little-endian) — use them as
the model. Everything else reads multi-byte values directly into native
integers or structs.

| Where | What is read | Step |
|---|---|---|
| `id_pm.cpp:27–56` `PM_Startup` | `VSWAP` header: `ChunksInFile`, `PMSpriteStart`, `PMSoundStart` (words), `pageOffsets[]` (longs), `pageLengths[]` (words) | 04 |
| `id_pm.cpp:132` | page data; sprite pages (`t_compshape`: `leftpix`, `rightpix`, `dataofs[]` words) and wall pages (bytes, OK) | 04 (swap sprite headers/posts at load, or in `mkpak`) |
| `id_sd.cpp:423` | sound info page (`word *soundInfoPage`) — digi sound start/length table | 04 |
| `id_ca.cpp:496–510` | 3-byte `VGAHEAD` offsets — already parsed byte-wise, OK | — |
| `id_ca.cpp:138, 466, 498` | `chunkexplen` (long), `grhuffman` (huffnode words), `VGADICT` | 04 |
| `id_ca.cpp:528–533` | `pictable` (`pictabletype`: width/height words) | 04 |
| `id_ca.cpp:573` | `MAPHEAD`: `RLEWtag` word + `headeroffsets[]` longs | 04 |
| `id_ca.cpp:614` | map headers (`maptype`: plane offsets/lengths, width, height, name) | 04 |
| `id_ca.cpp:658` | `AUDIOHED`: `audiostarts[]` longs | 04 |
| `id_ca.cpp:783–814` | AdLib sound header (`common.length` uses `READLONGWORD`, OK; instrument bytes OK) | 04 |
| `id_ca.cpp:978–1043, 1115–1140` | compressed chunk lengths (`int32_t` first long), Carmack/RLEW expansion works on `word` units | 04 |
| `id_ca.cpp:283, 315` `CAL_CarmackExpand` | uses `READWORD` — OK | — |
| `id_sd.cpp:1124, 1147` | music chunks (`MusicGroup`: `length` word + IMF `word` pairs via `sqHack`) | 04, 14 |
| `wl_game.cpp` demo playback | demo stream: 4-byte header (map, length word), then 3 bytes/tic | 04 |
| `wl_main.cpp:128–178` config, `423–515` save game, `539+` load | raw struct dumps (`gamestate`, `objtype`, `statobj`, door arrays…) | 16 (EEPROM format replaces these on Jaguar); host keeps files |
| `wl_menu.cpp:1525, 1590, 3533` | save-game names | 16 |

**Approach (step 04):** read data through `READWORD`/`READLONGWORD`-style
helpers (or swap once after loading, for `mapsegs`, sprite headers, sound
tables). For the Jaguar, `mkpak` (step 05) can pre-swap everything that is
only read, so the ROM holds big-endian data.

## 3. Alignment (68000 faults on odd word/long access)

| Where | Risk | Step |
|---|---|---|
| `id_pm.cpp:88–132` | page data packed into `PMPageData` with `alignPadding`; pages start at even offsets? check that each sprite page is word-aligned | 04, 09 |
| `id_pm.h:50` `PM_GetSprite` | casts page to `uint16_t *` | 04 |
| `wl_draw.cpp:722–744, 819` `ScaleShape`/`SimpleScaleShape` | `cmdptr=(word*)shape->dataofs`; posts read with `READWORD` (OK) | 04 |
| `id_sd.cpp:423, 712, 1124, 1147` | `word*` / `int16_t*` casts of page and chunk buffers ("alignment is correct" comments rely on `malloc`) | 04 |
| `id_ca.cpp:658, 986, 1043, 1115–1120` | `int32_t*`/`word*` casts of `malloc`'d or file buffers (aligned as long as the buffer comes from `malloc`; ROM data must be laid out even-aligned by `mkpak`) | 04, 05 |
| `wl_dir3dspr.cpp:57` | optional, not built | — |
| demo stream (`wl_game.cpp`) | read byte-wise (OK) | — |

Test: the QEMU m68k build in step 04 traps on misaligned access only for
68000 CPU models; also run the Jaguar build in BigPEmu (developer builds
enable 68000 address exceptions).

## 4. Resolution scaling

`scaleFactor`, `screenWidth`, `screenHeight`, `screenBits` and the
`*ScaledCoord` functions appear on 166 lines across `id_vl`, `id_vh`,
`wl_draw`, `wl_menu`, `wl_play`, `wl_inter`, `wl_text`, `wl_main`. The
Jaguar build is fixed at 320×200, 8 bpp: make these compile-time constants
(`scaleFactor = 1`) in step 03 so the compiler removes the scaling code, but
keep the host able to run at 320×200 for identical output.

## 5. Desktop features

| Feature | Where | Plan |
|---|---|---|
| Command line (`--tedlevel`, `--res`, `--windowed`, `--nowait`, `--demotest`, `--samplerate`, `--joystick`, `--configdir`, …) | `wl_main.cpp` `CheckParameters` | host keeps a subset (needs `--demotest`, `--tedlevel`, `--nowait` for tests); Jaguar: none (step 10) |
| Config file | `wl_main.cpp:128–276` `ReadConfig`/`WriteConfig` | step 16 (EEPROM) |
| Save games (files) | `wl_main.cpp:423–600` `SaveTheGame`/`LoadTheGame`, `wl_menu.cpp` | step 16 (level checkpoints in EEPROM) |
| Fullscreen toggle, window, mouse grab | `id_vl.cpp`, `id_in.cpp` | host only |
| Mouse control & sensitivity menus | `wl_menu.cpp:3969`, `wl_play.cpp:337` | remove on Jaguar (step 15) |
| Keyboard/joystick customisation menus (`std::unordered_map ScanNames`) | `wl_menu.cpp:242, 4184` | step 15 (joypad mapping) |
| Boss key, crosshair, always-run options | `wl_play.cpp`, `wl_menu.cpp` | keep always-run; drop boss key on Jaguar |
| Screenshot (`SDL_SaveBMP`) | `wl_debug.cpp:140` | host only |
| `DEBUGKEYS` (Tab + keys) | `wl_debug.cpp`, `version.h` | host only; map a few to the keypad in debug ROMs |

## 6. Memory (`malloc` sites; input for step 09)

Sizes for shareware WL1 v1.4.

| Site | Size | Notes |
|---|---|---|
| `id_pm.cpp:98` `PMPageData` | ≈ 743 KB (whole `VSWAP.WL1`) | biggest; on Jaguar pages are used straight from ROM |
| `id_pm.cpp:45–101` page tables | ≈ 4 KB | ROM |
| `id_ca.cpp:935` `grsegs[]` | per cached pic/font; title pics 64 KB each | cache in RAM or decompress to a scratch buffer |
| `id_ca.cpp:1051` full-screen pic buffer | 64 000 B | transient |
| `id_ca.cpp:628` `mapsegs[]` | 2 planes × 64×64×2 = 16 KB | RAM (game modifies plane 0? read-only — check) |
| `id_ca.cpp:760, 788` `audiosegs[]` | AdLib sounds/music (`AUDIOT.WL1` ≈ 130 KB total) | ROM |
| `id_ca.cpp:986, 1036, 1118, 1140` decompression buffers | up to tens of KB | transient |
| `id_sd.cpp:336` `SDL_AudioCVT` sample buffers | per digi sound, converted to 44.1 kHz | replaced: DSP plays 7 kHz samples straight from ROM |
| `id_sd.cpp:426` `DigiList` | small | |
| `wl_game.cpp:1010` `demobuffer` | 8 KB (`MAXDEMOSIZE`) | demo recording only; playback reads from cache |
| `id_vl.cpp:198–200` `pixelangle`, `wallheight` | `screenWidth` × 2/4 B | static arrays at 320 |
| `id_vh.cpp:76`, `id_us_1.cpp`, `wl_text.cpp` | small | |
| `screenBuffer`/latch surfaces (SDL) | 64 000 B screen + latches (~ 100 KB) | step 07 |

Static arrays worth checking in step 09: `tilemap`, `actorat` (64×64
pointers = 16 KB), `spotvis`, `objlist[MAXACTORS]`, `statobjlist`,
`doorobjlist`, `areaconnect`.

## 7. Game variants (`version.h`)

Supported set, in order: **shareware v1.4 WL1** (`CARMACIZED` + `UPLOAD`,
set in step 02), then registered v1.4 WL6 (`CARMACIZED` + `GOODTIMES`), then
Spear of Destiny (`SPEAR`), SOD demo (`SPEARDEMO`). Not supported: Apogee
1.0/1.1/1.2 (`APOGEE_*`), Japanese version (removed upstream). Optional
features (`USE_SHADING`, `USE_DIR3DSPR`, `USE_FLOORCEILINGTEX`, `USE_HIRES`,
`USE_PARALLAX`, `USE_CLOUDSKY`, `USE_STARSKY/RAIN/SNOW`,
`USE_FEATUREFLAGS`) stay off and their files are not built.
`PLAYDEMOLIKEORIGINAL` stays on (needed for demo sync). `USE_SIGNON` stays
off.

## 8. Behaviour vs the original

- `PLAYDEMOLIKEORIGINAL` keeps upstream bug fixes from affecting demos;
  upstream claims the second demo plays *better* than in the original v1.4.
  Step 03 checks all demos play to the end on the host.
- RNG: `US_InitRndT` seeds from `SDL_GetTicks` (`id_us_1.cpp:778`) when not
  in a demo; demos reset the index. The table itself (`rndtable`) is the
  original.
- Fork changes listed in `docs/UPSTREAM.md` (AdLib fixes, `states[]` array,
  removed localisations).

## 9. C vs C++

The code is C-style C++. C++ features in use:

- `std::unordered_map` — `id_in.cpp:45` (`Keyboard`), `wl_menu.cpp:242`
  (`ScanNames`), `wl_def.h:13` include. Both are replaced by plain arrays
  indexed by key code in step 03 when input moves behind `plat.h`.
- References: `READWORD(byte *&ptr)`, `READLONGWORD` in `wl_def.h`.
- `inline` functions in headers, C++ casts/implicit conversions,
  declarations after statements (fine in C99).

Decision: **convert to C99** (`.cpp` → `.c`), as recommended in the plan —
done in step 03 together with removing SDL from the game code, since that
work touches the same lines. Until then the host build stays C++.
