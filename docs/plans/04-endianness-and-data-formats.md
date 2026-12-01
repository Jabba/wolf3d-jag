# Step 04 — Endianness & Data Formats

## Goal

The portable core runs correctly on a **big-endian** CPU, like the 68000.
All data read from the original little-endian files is byte-swapped (or
pre-swapped by the asset tool in step 05), and no code depends on in-memory
byte order.

## Background

The data files were written by x86 code: every 16/32-bit field is
little-endian. Wolf4SDL only targets little-endian machines and reads headers
and data with raw `fread` into `word`/`int32_t` variables and structs (about 50
sites in `id_ca.cpp`, `id_pm.cpp`, `wl_main.cpp`, `wl_game.cpp`; see the step
02 inventory), with no byte swapping. The code also contains tricks that read a `word` as two
`byte`s or vice versa (e.g. tile/door values, `tilemap`, `spotvis`, palette
packing, Carmack compression "near/far" tags, `RLEWtag`).

## Tasks

- [x] Add `src/endian.h` with `LE16()`, `LE32()` (no-ops on little-endian,
      swaps on big-endian) chosen by `__BYTE_ORDER__`.
- [x] Audit and fix each file format reader:
  - [x] `MAPHEAD` (`RLEWtag`, `headeroffsets[]`) and map headers in `GAMEMAPS`
        (`planestart[3]`, `planelength[3]`, `width`, `height`, `name`)
  - [x] `CAL_CarmackExpand` and `CA_RLEWexpand` — operate on 16-bit words
        from file; swap on read, not after
  - [x] `VGAHEAD` (3-byte offsets), `VGADICT` (Huffman nodes, 16-bit),
        `CAL_HuffExpand`
  - [x] `pictable` (`pictabletype` width/height words), fonts
        (`fontstruct`: height, location[], width[])
  - [x] `VSWAP` header (`ChunksInFile`, `PMSpriteStart`, `PMSoundStart`,
        offsets, lengths) and sprite pages (`t_compshape`: `leftpix`,
        `rightpix`, `dataofs[]`, post commands)
  - [x] `AUDIOHED` offsets; `AUDIOT` chunks (`SoundCommon` length/priority,
        AdLib instrument structs, IMF music: `word` length + reg/val/delay)
  - [x] digitized sound list at the end of `VSWAP` (start page + length pairs)
  - [x] demo lumps (`DEMO0..3`): header + byte stream
  - [x] `CONFIG.*` and `SAVEGAM?.*` — replaced anyway in step 16; just make
        sure nothing still reads them raw
- [x] Audit code for type punning: unions, `*(word*)&bytearray[i]`,
      `(byte)` truncation that assumed low byte first. Notable spots:
      `actorat` (Wolf4SDL stores either an `objtype*` or a small tile number
      cast to a pointer — fine on 32-bit, but check comparisons),
      `spotvis`, door/pushwall bookkeeping, `PMPageData` treated as
      `uint32_t*`.
- [x] Audit alignment: Wolf4SDL reads `word`s out of byte buffers at
      arbitrary offsets in places (sprite `dataofs`/posts, map chunks, audio
      chunks). The 68000 faults on odd-address word access; either align the
      data in `mkpak` or read byte-wise. QEMU user mode does **not** catch
      this reliably, so add a debug macro that asserts alignment.
- [x] Check struct packing for anything mapped directly onto file data; use
      explicit byte-wise parsing instead of `fread` into structs.
- [x] Verification build: run the host build big-endian.
  - Preferred: cross-compile with `m68k-linux-gnu-gcc` and run under
    `qemu-m68k` user mode with the headless backend from step 03
    (`plat_headless.c`) that runs demos and dumps a checksum per tic.
  - Compare checksums against the little-endian host build.

## Outcome (2026-11-27)

- `src/endian.h`: `LE16/LE32`, `LE16_array/LE32_array`, `GET_LE16/32`,
  `ASSERT_ALIGNED`. Rule: what the code reads as native words/longs is
  converted at load time (step 05's `mkpak` does it offline for the Jaguar);
  what it reads byte-wise (`READWORD`: sprite posts, Carmack data, demos,
  AdLib sound headers) stays little-endian.
- Converted at load: VSWAP header, page offsets/lengths, sprite headers
  (`leftpix`, `rightpix`, `dataofs[]`), the digitized-sound info page;
  `VGADICT`, chunk lengths, `pictable`, fonts; `MAPHEAD`, map headers, the
  Carmack expanded length; `AUDIOHED`; PC-speaker `SoundCommon` headers.
  `VGAHEAD` and Carmack/RLEW expansion were already byte-order safe.
  Music chunks stay little-endian until the music player (step 14).
- Type punning: only the save-game checksum (`wl_main.c`), self-consistent
  on one machine; save games are replaced in step 16. Config/save files
  are not portable between little- and big-endian hosts (host only).
- Alignment: compiler checks are useless here (upstream casts via `void *`);
  manual audit found native word/long reads only on `malloc`'d or padded
  page data. `ASSERT_ALIGNED` guards page/chunk starts; `mkpak` must keep
  sprite pages, the sound info page and chunks even-aligned.
- **Floating point:** game code uses `float`/`double` (`BuildTables`,
  `CalcProjection`, `atan2` for aiming in `wl_act2.c`, `wl_game.c`). The
  68881 in m68k Linux computes in extended precision and desynced demo 0 at
  frame 420; `-fexcess-precision=standard` (BEFLAGS) fixes that. The Jaguar
  uses soft-float (IEEE single/double, like x86-64), but newlib's
  `sin`/`tan`/`atan`/`atan2` may round differently from glibc's in rare
  cases. Decide in step 09/10: precompute the startup tables on the host,
  and/or an integer `atan2` — verified against the demo hashes.
- `make host-be` / `make host-be-test`: big-endian m68k build under
  `qemu-m68k`; all four demos match `tests/demo-hashes-wl1.txt`.
- `WOLF_TICLOG_VERBOSE=2` dumps every actor's fields per frame (how the
  float problem was found).

## Deliverables

- `src/endian.h`, fixed readers.
- `make host-be-test`: runs the demos under QEMU m68k and diffs per-tic
  checksums against the x86 build.

## Done when

All demos produce identical per-tic state/frame checksums on little-endian
x86 and big-endian m68k.

## Risks

- Mixed swap strategy (some in tool, some at runtime) causes double swaps.
  Decide now: **runtime code expects native (big-endian) data; the asset tool
  in step 05 pre-swaps everything.** The host build reading original files
  swaps at load time through the same `LE16()` helpers.
