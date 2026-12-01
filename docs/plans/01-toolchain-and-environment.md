# Step 01 — Toolchain & Development Environment

## Goal

A Linux machine that can build a 68000 + Jaguar RISC (GPU/DSP) program into a
cartridge/ABS image and run it in an emulator and on real hardware.

## Background

The Jaguar has three programmable processors with two instruction sets:

- **68000** — standard GCC target (`m68k-elf`), used for the game logic.
- **Tom GPU / Jerry DSP** — Atari's custom 32-bit RISC ("JRISC"). No C
  compiler worth using; written in assembly with `rmac` (Reboot's macro
  assembler, which also assembles 68000 code). Linked with `rln`.

## Tasks

- [x] Install a cross GCC for `m68k-elf` (binutils + gcc + newlib). Options:
  - the `jaguar-sdk` project (github.com/cubanismo/jaguar-sdk), which bundles
    build scripts for gcc, rmac, rln, jcp and Atari's original docs/headers;
  - or build `m68k-elf-gcc` yourself (crosstool-ng) and add rmac/rln.
- [x] Build `rmac` and `rln` from the Reboot sources; verify `rmac -fr` can
      assemble a trivial `.gpu` block.
- [x] Decide on a support library:
  - **Removers library (rmvlib + jlibc)** — C-callable display lists, sprites,
    sound driver; fastest path to something on screen.
  - **Bare metal** with Atari's `jaguar.inc` register definitions — more work,
    full control.
  - Recommendation: start bare metal for startup/video (small, well
    understood), borrow ideas from rmvlib for the sound driver in step 13.
- [x] Install emulators:
  - **BigPEmu** — most accurate; use as the reference "does it work" target.
  - **Virtual Jaguar Rx** — less accurate but has a built-in debugger
    (68000 + GPU/DSP disassembly, memory views). Use for debugging.
- [ ] Real hardware loader (optional but strongly recommended before step 11):
  - Skunkboard + `jcp` (USB upload, console output via `skunkCONSOLEWRITE`), or
  - Jaguar GameDrive (copy ROM to SD card).
- [x] Gather reference documentation: *Jaguar Technical Reference Manual*
      (Tom & Jerry), *Jaguar Software Reference*, hardware bug list (GPU jump
      bugs in main RAM, DSP external bus quirks), and the publicly released
      Jaguar DOOM source as a reference for GPU column rendering (verify its
      license before copying anything).
- [x] Create the project skeleton (`src/jag/`, `tools/`, `Makefile`; `src/host/`
      follows in step 03):
  ```
  src/            game sources, imported from Wolf4SDL (step 02)
  src/jag/        Jaguar platform layer (68000 C + .s, GPU/DSP .gas/.das)
  src/host/       SDL2 platform layer (step 03)
  tools/          host-side asset tools (step 05)
  data/           user-supplied game data (gitignored)
  build/          outputs (gitignored)
  Makefile
  ```
- [x] Add `.gitignore` entries for `data/`, `build/`, `*.WL1 *.WL6 *.SOD *.SDM`
      (case-insensitive variants too), and keep `wolf4sdl/` out of builds
      until step 02 imports it into `src/`.
- [x] Host build dependencies: `gcc`, `make`, SDL2 dev package (for the host
      backend in step 03), `qemu-user` + `m68k-linux-gnu-gcc` (big-endian
      test in step 04), Python 3 (asset tools).
- [x] Write `docs/BUILDING.md` with exact versions and install commands.

## Outcome (2026-11-27)

- Done: hello ROM shows red in BigPEmu 1.221 and Virtual Jaguar Rx.

- Toolchain: GCC 15.3.0 / binutils 2.46.1 / newlib 4.6 for `m68k-elf`
  (68000 default), built by `tools/toolchain/build-toolchain.sh`; rmac 2.4.4
  with ELF output, linked by GNU ld (rln can't read ELF; not used).
- Support library: **bare metal** (own `crt0.S`, `jag.ld`, `jagregs.h`).
- Emulators: BigPEmu 1.221 (Linux), Virtual Jaguar Rx (built from git).
- Real hardware loader: none yet (optional; revisit before step 11).
- Reference docs: Atari's scanned manuals in jaguar-sdk `jaguar/docs/dev/`.
  The Jaguar DOOM source is not gathered yet (needed in step 11).

## Deliverables

- Makefile target `make jag-hello` producing `build/hello.j64` (or `.abs` /
  `.rom`) that sets a background colour.
- `docs/BUILDING.md`.

## Done when

The hello ROM boots in BigPEmu and Virtual Jaguar (and on hardware, if
available) and shows a solid colour.

## Risks

- Toolchain drift: pin versions (gcc, rmac, rln) in `BUILDING.md`, and
  consider a Dockerfile so the build is reproducible.
- Emulator differences: anything timing-sensitive (GPU/Blitter races) must be
  confirmed on BigPEmu or hardware, never only on Virtual Jaguar.
