# Step 09 — Memory Management & Caching

## Goal

Adapt Wolf4SDL's asset managers (`id_pm`, `id_ca`) so they read assets
directly from cartridge ROM, and fit the game into 2 MB of RAM.

## Background

- Wolf4SDL already removed id's DOS memory manager (`ID_MM`); memory comes
  from `malloc`. `MM_GetPtr`/`MM_FreePtr` remain as thin wrappers in places.
- `id_pm.cpp` reads the **entire** `VSWAP` (~1.5 MB for WL6) into one
  `malloc`'d block (`PMPageData`) and builds a page pointer table — that
  alone would use most of the Jaguar's RAM.
- `id_ca.cpp` loads/decompresses graphics, maps and audio chunks from files
  with `fread`.
- On the Jaguar, all of these are already in ROM, memory-mapped. Most
  "caching" becomes "return a pointer".

## RAM budget (first estimate, refine with real numbers)

| Item | Size |
|---|---|
| 68000 code + data + bss (game state, actors, `tilemap`, `actorat`, `spotvis`) | ~250–350 KB |
| 2 × framebuffer 320x200x8 | 128 KB |
| current map planes (2 × 64×64×2) | 16 KB |
| wall textures copied to RAM for speed (optional, per level) | up to ~500 KB |
| decompressed pics in use (menus, status bar, fonts) | ~100 KB |
| sound mixing buffers / music | ~50–100 KB |
| GPU/DSP shared buffers, OP list, stack | ~32 KB |
| **Headroom** | rest of 2 MB |

## Tasks

- [x] `id_pm` ROM backend: `PMPages[n]` points into `assets.pak` in ROM
      instead of a `malloc`'d copy of `VSWAP`; `PM_GetPage`,
      `PM_GetSpritePage`, `PM_GetSoundPage` keep working unchanged. Host build
      keeps the file-loading path behind the `fs_*` abstraction.
- [~] Optional texture cache: at level start, copy the wall pages the level
      uses into RAM (the original `PM_Preload` already knows which pages a
      level needs via `CA_CacheMarks`-style marking). Measure whether ROM
      reads are fast enough first.
- [~] Allocator: newlib `malloc` on a heap bounded below the framebuffers,
      plus a level arena reset in `SetupGameLevel`. Audit every `malloc` from
      the step 02 inventory (sound buffers, demo buffer, `wallheight`,
      screen/latch buffers) and size them for 320x200 only. Provide a
      "free RAM" figure for debug screens.
- [x] `id_ca` adaptation:
  - [x] `CA_CacheGrChunk` → pointer to pre-decoded pic in ROM (Huffman
        removed by `mkpak`); `UNCACHEGRCHUNK` no-op
  - [x] `CA_CacheMap` → decompress Carmack+RLEW from ROM into the RAM map
        planes (keep `CAL_CarmackExpand`, now on native-endian words)
  - [x] `CA_CacheAudioChunk` → pointer into ROM
  - [~] remove `CA_WriteFile`, `CA_LoadFile`, file handles (`grhandle`,
        `maphandle`, `audiohandle`) from the Jaguar build
  - [~] `CA_LoadAllSounds` / `CA_CacheAdlibSoundChunk`: point at the
        pre-converted PCM in ROM (step 13) instead of building OPL data
- [x] `fs_*` abstraction from step 03 gets a ROM backend; the host build keeps
      the file backend so both stay in sync.
- [x] Add a debug overlay (or console dump) showing heap usage per level.

## Outcome (2026-11-28)

- VSWAP pages, graphics chunks and audio chunks are used **in place** from
  the pack (ROM on the Jaguar); `UNCACHE*` skip pack pointers (`pak_owns`).
  Only PC-speaker sounds (header swapped in place), AdLib sounds (rebuilt
  struct), map planes (decompressed) and latches are in RAM.
- `make jag-memtest`: loads every map and prints free RAM
  (`plat_free_ram()` = unused heap + free malloc blocks). WL1 in Virtual
  Jaguar: 1 598 108 bytes free after startup, **1 585 932** with any level
  loaded - far above the 200 KB target.
- `[~]` Texture cache: decide with the GPU renderer (step 11) after
  measuring ROM read speed. Level arena: not needed (no growth across
  levels). `CA_WriteFile`/`CA_LoadFile` stay (unused on the Jaguar).
  AdLib sounds → PCM in ROM: step 13.
- WL6 (more maps, bigger VSWAP) fits the 4 MB ROM; RAM use per level does
  not depend on the episode count. To be measured when WL6 data is used.

## Deliverables

- Game boots on Jaguar to the main menu with assets served from ROM and a
  reported free-RAM figure.

## Done when

Loading every level in WL1 (and later WL6) succeeds with ≥ 200 KB RAM
headroom and no allocation failures.

## Risks

- ROM reads by the Blitter/GPU are slower than DRAM; if texture fetch is the
  bottleneck in step 11, enable the per-level RAM texture cache.
- Fragmentation if the heap is used carelessly across level loads — reset the
  level arena on every `SetupGameLevel`.
