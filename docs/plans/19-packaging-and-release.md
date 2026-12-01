# Step 19 — Packaging & Release

## Goal

Anyone with their own copy of the game data can build and run the Jaguar
port; the repository itself contains no copyrighted game data.

## Tasks

- [x] **Build from user data**: `make rom DATA=path/to/wolf3d` detects the
      variant (`WL1`, `WL6`, `SOD`, `SDM`) from file extensions, selects the
      matching headers/defines, runs `mkpak`, and produces
      `build/wolf3d-<variant>.j64` (+ `.abs` / `.rom`).
      *Done for WL1 (2026-12-01): `make rom DATA=...`, `tools/checkdata.py`
      (any file-name case, links into `build/data/`, rebuilds the pack when
      the data change). Only `.j64` (emulators and flash carts take it).
      WL6/SOD/SDM are recognised and refused: decided to support WL1 now and
      the others later. Open: WL6 needs ~9 MB as is (2.3 MB data, 1.3 MB
      AdLib effects, ~5.4 MB for 27 music tracks), so the music must get
      smaller (lower rate, fewer bits) or be dropped; the variant defines in
      `src/version.h` must become build options.*
- [x] Verify file checksums of known data versions (shareware 1.4, registered
      1.4, SOD 1.0) and warn on unknown versions (the `gfxv_*.h` chunk
      indices differ between versions).
      *Shareware v1.4 MD5s are in `tools/checkdata.py` (the version the
      build is configured for; its demos sync). Other versions warn. Add
      registered 1.4 and SOD 1.0 when that data is supported.*
- [x] Cartridge header: correct boot vector, ROM width/speed flags, region
      independence; pad ROM to a standard size.
      *`src/jag/rom.ld`: `$800400` = `$04040404` (32-bit, slowest ROM
      timing, safe for any cart), entry at `$800404`; padded with `$FF` to
      1/2/4/6 MB. Nothing region-specific (NTSC/PAL is detected at run
      time). Faster ROM timing could help speed (sprites and sounds are read
      from ROM) but must be tried on hardware first.*
- [ ] Optional: build a cartridge-ready image (encryption/boot checksum
      handling as required by the target flash cart or the "universal
      header" approach used by homebrew).
      *Not done: the encrypted boot header is Atari-derived data, so it is
      not put in this GPL repository. The `.j64` is for emulators and flash
      carts/loaders that boot it (GameDrive, Skunkboard); documented in
      BUILDING.md.*
- [x] Documentation:
  - [x] `README.md` (repo root or `docs/`): what this is, controls, how to
        build, supported data versions, differences from the PC version
        (checkpoint saves, music implementation, removed options)
  - [x] `docs/BUILDING.md` (from step 01) up to date
  - [x] `docs/ARCHITECTURE.md`: platform layer, GPU/DSP responsibilities,
        memory map
- [ ] Legal:
  - [x] root `LICENSE` = GPL-2.0 (from Wolf4SDL's `license-gpl.txt`);
        `docs/UPSTREAM.md` records the Wolf4SDL upstream and commit the port
        is based on; keep Wolf4SDL's and id's copyright notices and credits
        *(credits in README.md and `docs/wolf4sdl/README.txt`)*
  - [x] only GPL code (Wolf4SDL) is used; removal of the non-GPL Wolf4SDL files from the tree and
        history is step 20, which must be done before the repo goes public
  - [x] state clearly that the project is unaffiliated with id
        Software/ZeniMax/Atari, and that game data must be supplied by the
        user
        *(README.md)*
  - [x] never publish ROM images containing game data
        *(`.gitignore` covers `*.j64`, `*.rom` and the data files; `make rom`
        and README.md say so)*
  - [x] check licenses of any other third-party code (Jaguar startup code,
        sound driver, support libraries) are GPL-compatible
        *Checked 2026-12-01: startup code, sound driver, GPU code, font and
        tools are this project's own (SPDX GPL-2.0-or-later headers); the
        DOSBox OPL emulator is GPL-2.0-or-later (host tool only); the ROM
        links newlib (BSD-style licenses) and libgcc (GPL with the runtime
        exception), both GPL-compatible. The non-GPL Wolf4SDL leftovers are
        removed in step 20.*
- [ ] After step 20: tag a release with the source and build instructions only.

## Done when

A clean checkout + user-supplied shareware data + documented toolchain
produces a working ROM on another machine, following only `BUILDING.md`.
