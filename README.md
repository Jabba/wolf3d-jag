# wolf3d-jag: Wolfenstein 3D for the Atari Jaguar

An open-source port of Wolfenstein 3D to the Atari Jaguar, based on
[Wolf4SDL](https://github.com/fabiangreffrath/wolf4sdl) and licensed under
the GPL (version 2 or later). It is a non-commercial hobby project.

**No game data is included.** You need your own copy of the game files.
The build turns them into a cartridge image (`.j64`) for an emulator or a
flash cartridge. Never share ROM images built from game data.

This project is not affiliated with or endorsed by id Software, ZeniMax
Media, Bethesda or Atari. It is not based on, and does not reuse anything
from, the 1994 commercial Jaguar version.

## Supported data

| Data | Files | Status |
|---|---|---|
| Wolfenstein 3D shareware v1.4 (episode 1) | `*.WL1` | supported |
| Wolfenstein 3D full version (episodes 1-6) | `*.WL6` | not yet: does not fit in 6 MB as is |
| Spear of Destiny, demo | `*.SOD`, `*.SDM` | not yet |

The shareware episode was distributed freely as shareware (version 1.4,
often found as `WOLF3D14.ZIP` or `1wolf14.zip`). You need these eight
files, in any upper/lower case:

    AUDIOHED.WL1  AUDIOT.WL1  GAMEMAPS.WL1  MAPHEAD.WL1
    VGADICT.WL1   VGAGRAPH.WL1  VGAHEAD.WL1  VSWAP.WL1

## Building

On Linux (tested on Ubuntu 24.04), with the cross toolchain from
[docs/BUILDING.md](docs/BUILDING.md):

```sh
tools/toolchain/build-toolchain.sh        # once, ~30 minutes
make rom DATA=path/to/your/wolf3d/files   # -> build/wolf3d-wl1.j64
```

`make rom` finds the data files, checks their version (it warns about
unknown versions) and builds `build/wolf3d-wl1.j64`. Run it in
[BigPEmu](https://www.richwhitehouse.com/jaguar/) or copy it to a flash
cartridge.

## Controls

| Jaguar pad | |
|---|---|
| D-pad | move and turn |
| A / B / C | fire, open, strafe (three layouts in Options > Control) |
| 0 (hold) | run (or turn on Always Run) |
| 1 2 3 4 | knife, pistol, machine gun, gatling gun |
| Option | menu |
| Pause | pause |

In the menus: D-pad to move, A to select, C to go back.

## Differences from the PC version

- **Saving:** no save slots. The cartridge EEPROM (128 bytes) keeps your
  settings, the high scores and a checkpoint at the start of the current
  level; **Continue** in the main menu restarts that level with the score,
  lives, health, ammo and weapons you had when you entered it.
- **Sound:** AdLib sound effects and music are rendered on the PC at build
  time (with the DOSBox OPL emulator) and played back as samples by the
  Jaguar's DSP, together with the digitized sounds. The music is stored as
  4-bit ADPCM to fit in the cartridge, so it is a little grainier than on a
  PC. PC-speaker sounds are not played.
- **Options:** the keyboard, mouse and sound-card menus are replaced by pad
  layouts, Always Run, a crosshair, and volume sliders. Save Game and Quit
  are gone.
- **High-score names** are up to 8 characters (A-Z, 0-9, `.`).
- The game logic is unchanged: the built-in demos play exactly as on the
  PC (this is checked automatically, also on the Jaguar).

## Status

Episode 1 plays at about 30 frames per second at full view size in
Virtual Jaguar; JagMCP, which models the chips at the gate level, gives
about 100 ms per frame. Tested in BigPEmu, Virtual Jaguar and JagMCP; the
textured-floors build (`FLOORS=1`) has been played on real hardware. Still
to do: the full checklist on hardware, PAL timing and the full versions. See
[docs/test-checklist.md](docs/test-checklist.md) for the test plan and
[docs/plans/](docs/plans/README.md) for the development plan.

## Documentation

- [docs/BUILDING.md](docs/BUILDING.md): toolchain, emulators, every build target
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): how the port works
- [docs/JAGUAR.md](docs/JAGUAR.md): hardware facts the port relies on
- [docs/PAKFORMAT.md](docs/PAKFORMAT.md), [docs/SAVEDATA.md](docs/SAVEDATA.md): data formats
- [docs/UPSTREAM.md](docs/UPSTREAM.md): the Wolf4SDL version the port is based on
- [docs/FLOORS.md](docs/FLOORS.md): textured floors and ceilings (`make rom FLOORS=1`)

## License and credits

GPL-2.0-or-later, see [LICENSE](LICENSE).

- Wolfenstein 3D by id Software (1992); Wolf4SDL offers id's source code
  under the GPL, the license this port uses.
- Wolf4SDL by Moritz "Ripper" Kroll and contributors, maintained by
  Fabian Greffrath; see `docs/wolf4sdl/README.txt` (credits) and
  `docs/UPSTREAM.md`.
- The DOSBox OPL emulator (`tools/adlib2pcm/dbopl.cpp`, GPL-2.0-or-later)
  by the DOSBox Team, used on the PC to render the AdLib sound.
- The Jaguar port (platform layer, GPU and DSP code, tools) by the
  wolf3d-jag contributors.
