# Step 14 — Music

## Goal

In-game and menu music (the IMF tracks in `AUDIOT`) plays on the Jaguar.

## Background

Music is stored as IMF: a stream of (OPL2 register, value, delay) at 700 Hz
(Wolf4SDL plays it by feeding the OPL emulator from `SDL_IMFMusicPlayer` in
the audio callback). The Jaguar has no OPL2. Options:

| Option | Runtime cost | ROM cost | Fidelity | Effort |
|---|---|---|---|---|
| A. OPL2 emulation on the DSP | very high (9 FM channels in 8 KB / 26.6 MHz, shared with SFX) | tiny | exact | high, risky |
| B. Pre-render to compressed PCM (e.g. 4-bit ADPCM, 11 kHz mono) | low (decode on DSP) | ~0.5–1 MB per track; WL6 has ~27 tracks → too big for 6 MB | exact | low |
| C. Convert IMF → sample-based sequence (sample each OPL instrument offline, play notes as resampled PCM on DSP channels) | medium | small (~100–300 KB) | close, not exact | medium |
| D. Pre-render a subset of tracks to PCM | low | fits | exact for subset | low |

**Recommendation:** start with **D** to unblock (title + a few in-game
tracks), then implement **C** as the real solution. Keep **A** as a
research spike only if C sounds unacceptable.

## Result

Option **D for every track**: `tools/adlib2pcm` (`music` mode) renders each
IMF track with the GPL DOSBox OPL emulator, exactly as Wolf4SDL plays it,
and stores it as 4-bit IMA ADPCM at 7042 Hz (pack section `MUSICPCM`,
`docs/PAKFORMAT.md`). The DSP mixer decodes one music sample per output
sample next to the 5 sound-effect channels. WL1 (11 tracks, ~11 minutes)
takes 2.2 MB; the ROM is 4.5 MB of a 6 MB cartridge. WL6 (27 tracks)
would need option C (or a lower rate) and is left for later.

## Tasks

- [ ] *(not needed: option A dropped, D fits WL1)* Spike (1–2 days): measure DSP headroom with the SFX mixer running
      during a heavy GPU frame; decides whether A is even possible.
- [ ] `mkpak` music stage:
  - [x] parse IMF; run through the GPL DOSBox OPL2 emulator offline
  - [x] D: render selected tracks to ADPCM, loop points from track length
  - [ ] C: extract per-channel note on/off + instrument, sample each used
        instrument at a few pitches, emit a compact event stream
- [x] DSP: add a music voice set (ADPCM decoder for D; N extra mixer
      channels + sequencer tick at the IMF rate for C).
- [x] `id_sd.c`: `SD_StartMusic`, `SD_MusicOn/Off`, `SD_FadeOutMusic`,
      `SD_MusicPlaying` mapped to the driver; menu music switching
      (`StartCPMusic`) works.
- [ ] Music volume / on-off option. *Moved to step 15* (the sound menu);
      `plat_music_volume()` exists. On/off works through `MusicMode`.

## Deliverables

- Music during menus, gameplay, intermissions and end screens.

## Done when

All tracks used by the selected game variant play, loop correctly and
switch on level change, without reducing frame rate measurably.

## Risks

- ROM budget for Spear of Destiny (more tracks) — option C is the only one
  that scales.
- Faithfulness: instrument sampling loses OPL modulation details; tune by ear
  against the host OPL rendering.
