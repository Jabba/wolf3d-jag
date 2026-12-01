# Save data (cartridge EEPROM)

The console build (`CONSOLE_UI`, always on for the Jaguar) keeps its
settings, the high scores and one level checkpoint in the cartridge's
128-byte serial EEPROM (64 x 16-bit words). Code: `src/savedata.c`
(format), `src/jag/jag_eeprom.c` (Jaguar driver), `src/host/plat_files.c`
(host: a 128-byte file, `WOLF_NVRAM` or `~/.wolf3d-jag/nvram.bin`).

## Layout (bytes, big-endian)

| Offset | Size | Contents |
|---|---|---|
| 0 | 2 | magic `WJ` |
| 2 | 1 | version (1) |
| 3 | 1 | flags: bit 0 = checkpoint valid |
| 4 | 4 | settings: bits 0-1 pad layout, 2 always run, 3 crosshair, 4-7 sound volume, 8-11 music volume, 12 sound effects on, 13 digitized on, 14 music on, 15-19 view size |
| 8 | 7 x 10 | high scores: name (8 chars x 6 bits, set ` A-Za-z0-9.`), score (24 bits), episode << 5 \| level |
| 78 | 48 | checkpoint (below) |
| 126 | 2 | Fletcher-16 checksum of bytes 0..125 |

Checkpoint: difficulty \| episode << 2, map, score (3), next extra life (3),
lives, health, ammo, best weapon \| weapon << 2 \| chosen weapon << 4 \|
keys << 6, episode time in tics (3), spare, then 8 level ratios of 32 bits
(kill 7, secret 7, treasure 7, time in seconds 11).

A blank (all `FFFF`) or corrupt image (wrong magic, version or checksum)
gives the defaults; nothing is written until something changes. Writes
only touch words that differ from what the EEPROM holds.

## When it is written

- leaving the options menus (settings);
- after a high-score name is entered;
- at the start of each level (not after a death): the checkpoint, so
  **Continue** in the main menu restarts that level with the stats the
  player had on entering it. There are no saves in the middle of a level.
- finishing the episode clears the checkpoint. **New Game** asks before it
  replaces a saved level.

## Tests

- `make jag-eetest`: ROM that writes, reads back and restores all 64 words
  (passes in JagMCP, whose EEPROM model is a 93C46).
- Headless host: `WOLF_NVRAM=file WOLF_INPUT=script` (see
  `src/host/plat_headless.c`) - start a level with `--tedlevel`, then
  Continue from the menu in a second run.
