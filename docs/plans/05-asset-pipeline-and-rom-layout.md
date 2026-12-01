# Step 05 — Asset Pipeline & ROM Layout

## Goal

A host-side tool (`tools/mkpak`) that turns the user's original data files
into one big-endian, Jaguar-friendly asset pack, plus a ROM layout that puts
code and the pack into a cartridge image.

## Background

- Cartridge ROM is memory-mapped at `$800000` (up to 6 MB). Data in ROM needs
  no "loading" — the CPU, GPU and Blitter can read it in place (slower than
  DRAM, so hot data is copied to RAM).
- RAM is only 2 MB, shared by code, framebuffers, GPU/DSP buffers and game
  state, so nothing large should be decompressed into RAM unless it is used
  right now.
- Approximate data sizes (WL6): `VSWAP` ~1.5 MB, `VGAGRAPH` ~280 KB
  compressed, `AUDIOT` ~320 KB, `GAMEMAPS` ~150 KB compressed. Shareware WL1
  is much smaller. Everything fits in a 4 MB ROM; Spear fits in 6 MB.

## Tasks

- [x] Write `tools/mkpak` (Python 3, no dependencies) that reads
      `data/*.WL1` (and later `.WL6`, `.SOD`) and writes `build/assets.pak`:
  - [x] header: magic, version, game variant, table of contents
        (id, offset, length, flags) — all big-endian, 4-byte aligned entries
  - [x] **walls**: 64x64 column-major 8bpp pages from `VSWAP`, stored raw,
        aligned to 8 bytes (phrase) for Blitter/GPU access
  - [x] **sprites**: `t_compshape` posts from `VSWAP`, fields byte-swapped;
        optionally re-encoded into a GPU-friendlier post format (decide in
        step 12; keep a format version field)
  - [~] **digitized sounds**: 8-bit unsigned PCM from `VSWAP`, converted to
        signed 8-bit (or 16-bit) as needed by the DSP mixer, with the
        sound-index table
  - [x] **graphics** (`VGAGRAPH`): Huffman-decoded offline; pics stored as
        linear 8bpp (the PC format is 4-plane interleaved — de-plane it),
        fonts, tile8, end-screens/help text; `pictable` swapped
  - [x] **maps**: keep Carmack+RLEW compressed (decompressed at level start,
        as the original does) but pre-swap words; or store uncompressed if ROM
        space allows (~8 KB × 2 planes × levels) — measure and decide
  - [~] **audio** (`AUDIOT`): PC-speaker sounds (dropped or converted),
        AdLib SFX and IMF music rendered to PCM / converted offline for step
        13/14, using the GPL DOSBox OPL emulator (`dbopl.cpp`, moved to
        `tools/` in step 02) through a small C helper the Python tool calls
  - [~] **palette**: game palette (Wolf4SDL's `wolfpal.inc` / `sodpal.inc`)
        converted to Jaguar 16-bit CLUT format (RGB16: R5 B5 G6) — also keep
        the 6-bit source for fades
  - [x] **demos**: raw
- [x] Generate `build/assets.h` with chunk ids that replace the `gfxv_*.h`,
      `audio*.h` indices where needed (or keep id's indices and map them).
      Note Wolf4SDL has no separate `gfxv_wl1.h`; WL1 uses `gfxv_wl6.h`
      with `UPLOAD` — verify the chunk numbers against the shareware data.
- [x] Define the ROM memory map (`src/jag/rom.ld` linker script):
  ```
  $800000  cart header / boot vectors (universal header expected by BIOS)
  $802000  68000 code + rodata (incl. GPU/DSP code blobs)
  ...      assets.pak (8-byte aligned)
  ```
  and the RAM map:
  ```
  $000000-$003FFF  vectors / BIOS-reserved
  $004000-...      .data/.bss, heap
  ...              2 framebuffers (320x200 8bpp = 64 KB each)
  ...              level cache (maps, hot textures), sound buffers
  $1FFFFF          stack top
  ```
- [~] Makefile: `make rom` = compile + link + `mkpak` + concatenate into
      `build/wolf3d.j64` (padded to 2/4/6 MB), plus `.abs` for Skunkboard.
- [x] Unit test the tool: round-trip a pic and a map back to PNG/text on the
      host and compare with the host build's output.

## Outcome (2026-11-27)

`[~]` = deferred on purpose, see below.

- Format: `docs/PAKFORMAT.md` (version 1). The pack holds the in-memory
  form of VSWAP and the graphics chunks (decoded, target byte order), so the
  Jaguar can use them in place from ROM (step 09); maps and audio keep their
  file payload with converted headers.
- `tools/mkpak/mkpak.py` (Python 3, no dependencies) + `gfxinfo.c`, which
  prints the chunk constants of the variant in `src/version.h` (instead of
  a generated `assets.h`: the game keeps id's chunk numbers).
  `make pak` (big-endian, Jaguar), `make pak-host` (little-endian).
- Host: `--pak <file>` loads a pack; `id_pm`/`id_ca` take everything from
  it. `make test-pak` runs the demos **with no data files present**, from
  the little-endian pack on x86 and the big-endian pack on m68k (QEMU): all
  demo hashes and all 4082 frame images match. This replaces the PNG
  round-trip test: `WOLF_FRAMELOG` (headless) checksums every presented
  image, reference `tests/frame-hashes-wl1.txt`, checked by `demo-check.sh`.
- ROM: `src/jag/rom.ld` (was `jag.ld`) with the memory map and a `.pak`
  section; `make romtest` builds a ROM with the pack that checks it from the
  68000 (green = valid; red with a little-endian pack — verified in Virtual
  Jaguar). ROM images are padded to 1/2/4/6 MB.
- Deferred: digitized sounds stay unsigned 8-bit in VSWAP pages (the DSP
  mixer format is decided in step 13); AdLib/music → PCM rendering (step
  13/14); palette conversion to the Jaguar CLUT and linear pics (step 07);
  `make rom` for the game and `.abs` output (step 10, when there is a game
  to link; no Skunkboard yet).

## Deliverables

- `tools/mkpak`, `build/assets.pak`, `src/jag/rom.ld`, `make rom`.

## Done when

`assets.pak` is generated for WL1, the host build can load it as an
alternative to the original files (`-pak` option), and the host game plays
identically from the pack. This proves the pack format before it ever runs on
a Jaguar.

## Risks

- Cartridge bus width / ROM speed settings in the header affect GPU/Blitter
  read speed from ROM; use 32-bit ROM width.
- Never commit generated packs or ROMs that contain game data.
