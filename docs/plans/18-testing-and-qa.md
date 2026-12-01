# Step 18 — Testing & QA

## Goal

Confidence that the port behaves like the original and runs reliably on
emulators and real hardware, with automated checks where possible.

## Test layers

1. **Host unit tests** (`make test`): asset decoders (Huffman, Carmack, RLEW),
   `mkpak` round trips, fixed-point helpers, save-data pack/unpack.
2. **Demo determinism**: the built-in demos are recorded input streams; game
   state must evolve identically. Per-tic checksum of key state (player
   x/y/angle, actor list, RNG index) compared between:
   - host x86 build (reference),
   - big-endian QEMU build (step 04),
   - Jaguar build (checksums dumped to console / RAM).
   Run on every change to game logic.
3. **Renderer comparison**: C renderer vs GPU renderer, same view params,
   pixel diff (step 11/12 harness). Run a sweep of positions per map.
4. **Manual playthrough checklist** per episode/variant (WL1, then WL6, SOD):
   - every level reachable, including secret levels
   - all doors, keys, pushwalls, elevators, secret exits
   - all bosses and end sequences, episode end text, high-score entry
   - difficulty levels, death and lives, game over, continue from checkpoint
   - all menus and options, sound/music on/off, view sizes
5. **Platform matrix**:
   - BigPEmu (reference emulator), Virtual Jaguar
   - real hardware NTSC and PAL (via Skunkboard or GameDrive)
   - Jaguar + CRT TV (safe area), and modern displays via composite/RGB
6. **Soak tests**: leave demo loop running for hours (memory leaks, timer
   wrap of `TimeCount`, EEPROM not written repeatedly).

## Progress (2026-11-30)

- `make test` runs every host check: `test-unit` (save-data format),
  `test-demos`/`demo-check`, `host-be-test`/`demo-check-be`, `test-pak`,
  `test-raycast` and `test-ui` (console menus and Continue with scripted pad
  input and screenshot hashes, `tests/ui-check.sh`).
- `docs/test-checklist.md`: automated checks, the manual playthrough list,
  platform matrix, issue labels, known issues.
- Jaguar demo sync (`make jag-demotest`) in JagMCP: the per-frame hash was
  far too slow on the 68000 (a library call per 32-bit multiply); it now
  uses shifts and adds (same values), and the image is checked on every
  32nd frame there (game state on every frame).
  **Full pass on 2026-11-30**: all four demos (1152, 1284, 671, 633
  frames) match the x86 reference in game state on every frame and in
  pixels on every checked frame (JagMCP, NTSC; ~33 min of console time,
  ~3 h host time).
- CI: not set up - it needs the shareware data downloaded at test time
  (to be decided). Issue labels are listed in the checklist; not created
  on GitHub.

## Tasks

- [x] Add `make test`, `make demo-check` (host), `make demo-check-be` (QEMU).
- [ ] Add a CI workflow (GitHub Actions or similar) running host builds,
      unit tests and demo checks with the shareware data — only if the data
      can be legally obtained in CI (download from the original shareware
      distribution at test time; never store it in the repo). Otherwise run
      locally only.
- [x] Write `docs/test-checklist.md` from section 4 above.
- [ ] Bug tracker labels: `game-logic`, `renderer`, `audio`, `platform`,
      `hardware-only`.

## Done when

All automated checks pass, the manual checklist is complete for WL1 on
emulator and hardware, and known issues are documented.

## Risks

- Hardware-only bugs (GPU errata, bus timing) — schedule hardware testing
  from step 11 onward, not only at the end.
