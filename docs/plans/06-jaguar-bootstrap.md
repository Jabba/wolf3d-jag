# Step 06 — Jaguar Bootstrap

## Goal

A minimal Jaguar program with all the system plumbing the game needs:
startup code, C runtime, interrupts, a 70 Hz tick counter, debug output and a
crash handler.

## Tasks

- [x] `src/jag/crt0.s` (68000, rmac or GAS syntax):
  - set stack pointer to top of RAM, disable interrupts
  - initialise Tom/Jerry to a known state (stop GPU/DSP, stop Blitter,
    set `MEMCON`, video registers for NTSC or PAL — read the BIOS-provided
    region bit)
  - copy `.data` from ROM to RAM, clear `.bss`
  - call `main`
- [x] Minimal libc: use newlib (or jlibc) for `memcpy/memset/strlen/sprintf`;
      no file I/O. Provide `_sbrk` for a simple heap up to the framebuffer
      area.
- [x] Interrupt setup (Tom `INT1`/`INT2`, 68000 level-2 autovector):
  - **VBL interrupt** — rebuilds the Object Processor list each frame
    (required: the OP modifies the list while displaying it), swaps
    framebuffers when requested, counts `vblcount`
  - **70 Hz `TimeCount`** — the game logic is tied to 70 Hz tics. Options:
    1. Jerry programmable timer (PIT) configured for 70 Hz, interrupt
       forwarded to the 68000 — exact, preferred
    2. Derive from VBL with a fractional accumulator (NTSC 60 Hz: +7/6 per
       VBL; PAL 50 Hz: +7/5) — simpler, slightly jittery
  - Acknowledge interrupts correctly (`INT1` / `INT2` write-back) to avoid
    lockups.
- [~] Debug output:
  - Skunkboard console (`skunkCONSOLEWRITE`) when present
  - fallback: on-screen text overlay (8x8 font into a small bitmap object)
  - `Quit()` / `Error()` in the game route here (the original prints to DOS)
- [x] Crash handler for bus/address/illegal-instruction exceptions: dump
      registers and PC on screen. Address errors (odd word access) will be
      common at first — x86 allowed unaligned access, the 68000 does not.
- [x] GPU/DSP loader helper: copy a code blob into GPU (`$F03000`) or DSP
      (`$F1B000`) local RAM, set PC, start, and a mailbox convention
      (shared RAM struct + semaphore) for 68000 ↔ GPU/DSP communication.
- [~] Cartridge EEPROM driver stub (read/write 16-bit words) — filled in
      in step 16, but test basic access now.

## Outcome (2026-11-27)

- `src/jag/`: `crt0.S` (startup), `vectors.S` (exception and interrupt
  entry), `jag_sys.c` (video window, OP list rebuilt every VBL, Jerry timer
  1 at 70 Hz, GPU loader + mailbox), `jag_con.c` (debug console and crash
  screen), `jag_syscalls.c` (newlib: heap via `sbrk`, stdout to the
  console), `jag_font.c` (original 5x7 font, `tools/mkfont.py`).
- `make jag-boot`: tic and VBL counters, `malloc`, GPU round trip.
  `make jag-crashtest`: address error after 3 s → crash screen.
- Verified in Virtual Jaguar: NTSC 1.166 tics/VBL (expected 70/60), PAL
  1.398 (70/50), GPU round trips without failures, crash screen with the
  faulting PC. Hardware facts and emulator quirks: `docs/JAGUAR.md`.
- BigPEmu 1.221 (NTSC): seconds match a stopwatch, 1.167 tics/VBL, GPU
  round trips 1082 OK / 0 failed. The crash screen can't be checked there
  (address errors are only trapped by BigPEmu's developer build).
- 70 Hz from Jerry timer 1 (the exact option), not derived from VBL.
- `[~]` Debug output: on-screen console only; no Skunkboard (no hardware).
  `Quit()` is routed to `jag_fatal()` when the game is linked (step 10).
- `[~]` EEPROM: moved to step 16 entirely (no guessing at the serial
  protocol without being able to test persistence).

## Deliverables

- `make jag-boot` ROM that shows a counter of `TimeCount` and `vblcount` on
  screen, prints to the Skunkboard console, and runs a trivial GPU program
  that writes a value back to RAM.

## Done when

- `TimeCount` advances at 70/s on both NTSC and PAL (check over 60 s).
- Triggering an address error shows the crash screen instead of hanging.
- GPU round-trip works in BigPEmu and on hardware.

## Risks

- GPU hardware bugs: executing GPU code from main RAM and jumps near
  long-word boundaries are unreliable — keep GPU code in local RAM and follow
  Atari's documented workarounds (e.g. NOPs after jumps, careful use of
  `MOVEI`/`JUMP`).
- The 68000 shares the bus with OP/Blitter/GPU; it slows down heavily while
  they are busy. Don't use 68000 busy loops for timing.
