# adlib2pcm

Renders Wolfenstein 3D's AdLib sound effects (AUDIOT) to 8-bit PCM at
7042 Hz, the rate of the digitized sounds, for the Jaguar build (step 13),
which has no FM synthesis. `tools/mkpak/mkpak.py` stores the result in the
asset pack (section `ADLIBPCM`, see `docs/PAKFORMAT.md`).

`dbopl.cpp`/`dbopl.h` are the DOSBox OPL emulator (GPL-2.0-or-later),
copied from Wolf4SDL's `dosbox/` directory (the `lazd/wolf4sdl` @
`3d41ccce` copy that was in `wolf4sdl/` until step 20, see
`docs/UPSTREAM.md`); the only changes: `<SDL.h>` replaced by `<stdint.h>` in
`dbopl.h`, and `#include "../version.h"` replaced by `#define USE_GPL` in
`dbopl.cpp`. Host tool only - never linked into the Jaguar build.

`adlib2pcm music AUDIOHED AUDIOT STARTMUSIC NUMMUSIC OUT` renders the IMF
music tracks (step 14) to 4-bit IMA ADPCM at 7042 Hz (section `MUSICPCM`).
The DSP (`src/jag/dsp_sound.s`) and the host mixer (`src/host/plat_sdl.c`)
use the same decoder as the encoder. WL1's 11 tracks take 2.2 MB.
