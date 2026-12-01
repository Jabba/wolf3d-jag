# Step 16 — Save Data (Cartridge EEPROM)

## Goal

Persist settings, high scores and progress on the cartridge's serial EEPROM,
replacing `CONFIG.*` and `SAVEGAM?.*` files.

## Background

- Standard Jaguar carts have a 93C46 serial EEPROM: **128 bytes**
  (64 × 16-bit words), bit-banged through the cart's GPIO lines. Some
  modern carts/flash devices offer more (e.g. 2 KB 93C86), but don't rely
  on it.
- The PC save game (`SaveTheGame` in `wl_main.c`) dumps `gamestate`,
  `levelratios`, the full level state (tilemap, actorat, area connections,
  all actors, statics, doors, pushwall) — tens of KB. It cannot fit.

## Design

Store **checkpoints at level start** (like the console versions of the era):

| Field | Bytes |
|---|---|
| magic + version + checksum | 4 |
| settings: control preset, always-run, SFX/music volume, view size, difficulty last used | 4 |
| high scores: 7 entries × (3-char name + score 24-bit + episode/level byte) | ~49 |
| checkpoint: episode, map, difficulty, score, lives, health, ammo, weapons owned, best weapon, keys cleared, `gamestate.TimeCount`-related totals and `levelratios` needed for the episode end screen | ~40 |
| spare | rest |

Write the checkpoint when a level is entered (after `SetupGameLevel`), so
"Continue" restarts the current level with the stats the player had on
entry.

## Result (2026-11-30)

Done as designed; format and behaviour in `docs/SAVEDATA.md`. High-score
names keep 8 characters (6 bits each). The driver passes `make jag-eetest`
in JagMCP; BigPEmu and real hardware still to confirm (power cycle).
The optional larger-EEPROM slots are not done (the format has a version
byte to grow).

## Tasks

- [x] `src/jag/jag_eeprom.c`: 93C46 read word / write word / erase, with
      write-enable handling and timing per datasheet (test in BigPEmu and on
      hardware — emulators persist EEPROM to a file).
- [x] Serialisation layer `src/savedata.c`: pack/unpack the struct above,
      checksum, versioning; host backend stores the same 128 bytes in a file.
- [x] Replace `ReadConfig`/`WriteConfig` (`wl_main.c`) with the settings
      part.
- [x] High-score table (`Scores[]`, `CheckHighScore`) persists to EEPROM;
      shorten names to 3 characters (or keep the original length if the
      budget allows — compute exactly).
- [x] Menus: "Save Game" removed; "Load Game" becomes "Continue" (greyed out
      without a valid checkpoint); new game overwrites the checkpoint after
      confirmation.
- [x] Minimise writes (EEPROM has limited write cycles): only write changed
      words.
- [ ] Optional: if a larger EEPROM/flash is detected, allow 1–3 full
      checkpoint slots — design the format so it can grow.

## Deliverables

- Settings, high scores and level checkpoint survive power-off.

## Done when

Power-cycle tests in emulator and on hardware restore all saved data; a
corrupted/blank EEPROM is detected and reset to defaults safely.

## Risks

- Gameplay change: no mid-level saves. Document it clearly; it matches the
  era's console ports.
