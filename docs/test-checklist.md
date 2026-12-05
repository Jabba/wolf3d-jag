# Test checklist

## Automated (host, every change)

| Command | Checks |
|---|---|
| `make test` | everything below |
| `make test-unit` | save-data format: 200 random round trips, blank/corrupt EEPROM, minimal writes |
| `make test-demos` (`demo-check`) | built-in demos: per-tic game state and per-frame image hashes (x86) |
| `make host-be-test` (`demo-check-be`) | the same, big-endian m68k under QEMU |
| `make test-pak` | the demos with data from the asset packs only (x86 and m68k) |
| `make test-raycast` | the raycaster (`plat_raycast`) against the original `AsmRefresh` around moving pushwalls |
| `make test-ui` | console menus, volume, pad layouts, help page, Continue, corrupt EEPROM (scripted pad input, screenshot hashes in `tests/ui-hashes-wl1.txt`; `UPDATE=1` re-records, `KEEP=dir` keeps the images) |

## Automated (Jaguar, in JagMCP; slow)

| Command | Checks |
|---|---|
| `make jag-demotest` | every frame of the demos against the x86 hashes, on the Jaguar build |
| `make jag-raytest` | GPU raycaster against `AsmRefresh` (pushwalls) |
| `make jag-eetest` | EEPROM driver: write, read back, restore all 64 words |

## Manual playthrough (per variant: WL1 first)

Record the emulator/hardware, date and build (git hash) for each pass.

- [ ] every level reachable, including the secret level (E1M10)
- [ ] doors, locked doors and keys, pushwalls, elevators, secret exits
- [ ] boss (Hans Grösse) and the episode end: end text, victory screen
- [ ] high-score entry with the pad (letters, delete, done), kept after a power cycle
- [ ] all four difficulty levels start
- [ ] death and lives, game over, extra life at 40000 points
- [ ] Continue: restarts the level entered last, with its stats; after a power cycle; New Game asks before replacing it
- [ ] menus: Sound (each switch, volumes), Control (3 layouts in game, always run, crosshair, Pad Controls), Change View (every size), View Scores, End Game, Back to Game/Demo
- [ ] settings kept after a power cycle
- [ ] music: menu, every level's song, intermission, high scores; loops cleanly
- [ ] sound: digitized and AdLib effects, stereo position, no clicks
- [ ] pause (Pause button) and the menu during play
- [ ] demo loop left running for an hour (soak): no crash, music keeps going, the EEPROM is not written (no Continue appears)

## Platform matrix

| Platform | Status |
|---|---|
| BigPEmu | menus, music, sound, Continue checked (2026-11-29/30) |
| Virtual Jaguar | performance measurements (step 17) |
| JagMCP (netlist-accurate) | demo sync: full pass 2026-11-30 (all 3740 frames); raycast, EEPROM, sound; frame profiles and PC sampling (2026-12) |
| Real hardware (region not recorded) | branch `mod/floor-ceiling` played: floors, half resolution, HUD, menus and fades (2026-12-03..05); the full checklist is still to do |
| Real hardware NTSC | not yet |
| Real hardware PAL | not yet (also check game speed and frame rate) |
| CRT TV (safe area) | not yet |

## Issue labels

`game-logic`, `renderer`, `audio`, `platform`, `hardware-only`.

## Known issues

- Saves are only at level start (by design: 128-byte EEPROM).
- WL6 (27 music tracks) does not fit the music approach (step 14).
- `SD_SoundPlaying()` always answers no (demo sync); the face does not grin
  while the gatling-gun pickup sound plays.
