# Step 13 — Sound Effects (Jerry DSP)

## Goal

All in-game sound effects play through the Jaguar's DSP-driven 16-bit
stereo DACs, through the existing `id_sd` API (`SD_PlaySound`,
`SD_StopSound`, `SD_SoundPlaying`, `SD_PositionSound`, `SD_WaitSoundDone`).

## Background

The PC version has three kinds of sound effects:

1. **Digitized** (VSWAP sound pages) — 8-bit unsigned PCM at ~7 kHz;
   used for most combat sounds when a SoundBlaster is present
   (`DigiMap` maps sound names to digitized chunks).
2. **AdLib SFX** (AUDIOT) — OPL2 instrument + note sequences.
3. **PC speaker** (AUDIOT) — frequency sequences.

The Jaguar has no FM chip. The DSP has 8 KB local RAM and is clocked at
26.6 MHz; it can mix several PCM channels into the I2S DAC with an interrupt
per sample.

## Tasks

- [x] DSP sound driver (`src/jag/dsp_sound.das`):
  - [x] I2S output at a fixed rate (e.g. ~16 kHz or the DAC rate closest to
        a multiple of 7 kHz) with interrupt-driven sample output
  - [x] 4–8 mixing channels: pointer, length, step (16.16 resample from
        7 kHz), left/right volume
  - [x] command mailbox from the 68000 (play/stop/volume/pan per channel)
  - [x] reads sample data from ROM or RAM — mind the DSP's slow external
        bus: buffer chunks into DSP local RAM if needed
  - Or evaluate an existing driver (Removers' sound engine, U-235 SE) if
    the license is compatible — saves significant time.
  *Done:* `src/jag/dsp_sound.s` - I2S at 7042 Hz (SCLK 58, the sounds' own
  rate), one interrupt per stereo sample, 4 channels (16.16 step, volumes
  0..15), channel table in DSP RAM written by the 68000 (`plat_sfx_*` in
  `plat_jag.c`), samples read straight from ROM. Checked in JagMCP with
  `--wav`: digitized sounds play in the demos, stereo positioning works.
- [x] Finish `id_sd.c` (started in step 03) on top of the driver:
  - [x] no SDL_mixer, no runtime OPL emulator, no PC-speaker emulation left
        (Wolf4SDL emulates all three on the CPU — far too expensive here)
  - [x] `SD_PlaySound` keeps the original priority logic
  - [x] `SD_PositionSound` / `SetSoundLoc` stereo panning → channel volumes
        (the PC version did this for SB Pro; keep the same tables)
- [x] AdLib SFX: convert to PCM offline in `mkpak` (run the GPL DOSBox OPL2
      emulator, `dbopl.cpp`, over each AdLib SFX and store the result as
      8-bit PCM). Wolf4SDL's `SDL_ALPlaySound`/`SDL_DoFX` logic shows exactly
      how the instrument and note stream drive the OPL — reuse it in the tool.
      This makes all sounds digitized and avoids FM synthesis at runtime.
      *Done:* `tools/adlib2pcm` (dbopl copied to `tools/adlib2pcm/`, host
      only) renders all 87 AdLib effects to 7042 Hz PCM; pack section
      `ADLIBPCM`; played on mixer channel 4 with the original priority rule.
      `SD_SoundPlaying` still returns 0: it feeds game logic (`UpdateFace`
      draws a random number depending on it), so it must not depend on
      audio timing - the gatling pickup grin is not shown.
- [ ] PC-speaker sounds: drop (or render offline as square-wave PCM for an
      optional "retro" setting).
- [ ] Sound options menu: remove card selection; keep SFX on/off and volume.
      *Moved to step 15 (menus).*

## Deliverables

- All sound effects audible with correct priorities and stereo positioning.

## Done when

Every sound in the game plays (doors, weapons, enemies, pickups, bosses,
menu sounds), no clicks/pops at start/end, no slowdown of the renderer
attributable to the DSP (measure bus usage).

## Risks

- DSP bus access bugs and contention with the GPU/Blitter during rendering;
  keep DSP main-RAM reads small and burst them.
- Licensing: only the GPL DOSBox OPL emulator may be used; the MAME
  `fmopl` is excluded from the build in step 02, deleted in step 20, and
  must never be used.
