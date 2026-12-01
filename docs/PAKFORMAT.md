# Asset pack format (version 1)

`tools/mkpak/mkpak.py` converts the original data files into one pack. The
game reads it with `src/pak.c`: on the host with `--pak <file>`, on the
Jaguar from ROM (`.pak` section, `src/jag/rom.ld`). Packs contain game data:
**never commit or distribute them.**

All integers are in the **target's byte order** (`--endian big` for the
Jaguar and the m68k test build, `little` for x86 hosts); the pack refuses to
load on the wrong one. Offsets are in bytes.

## Header

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | magic `WPAK` |
| 4 | 4 | version (1) |
| 8 | 4 | byte order: 1 = big-endian, 0 = little-endian |
| 12 | 4 | number of sections |
| 16 | 4 | game variant, NUL-padded (`wl1`, `wl6`, `sod`, ...) |
| 20 | 4 | total pack size |
| 24 | 16 × n | sections: name (8 bytes, NUL-padded), offset from pack start (u32), size (u32) |

Sections start 8-byte aligned.

## Design rule

A pack holds data in the form the game keeps it **in memory**, so the
Jaguar can use it in place from ROM:

- `VSWAP` and `GRAPH`: exactly the memory image the file loaders
  (`PM_Startup`, `CAL_ExpandGrChunk`) build — decompressed, word fields the
  code reads natively already in target byte order.
- `MAPS` and `AUDIO`: headers in target order; the payload (Carmack/RLEW map
  planes, AdLib sounds, music) stays as in the files. Those are read
  byte-wise or converted by the same code as when loading from files.

## `VSWAP`

| Field | |
|---|---|
| u32 | `ChunksInFile` |
| u32 | `PMSpriteStart` |
| u32 | `PMSoundStart` |
| u32 | `PMSoundInfoPagePadded` (0/1) |
| u32 × (chunks + 1) | page offsets relative to the page data; page *i* is `[off[i], off[i+1])`, sparse pages are empty |
| pad | to 8 bytes |
| ... | page data, same layout as `PMPageData` in `id_pm.c` (sprite pages and the sound info page 2-byte aligned) |

Converted to target order: sprite headers (`leftpix`, `rightpix`,
`dataofs[]`) and the digitized-sound info page. Sprite posts stay
little-endian (read with `READWORD`). Wall pages start 8-byte aligned (they
come first, 4096 bytes each).

## `GRAPH`

| Field | |
|---|---|
| u32 | number of chunks (`NUMCHUNKS` of the variant) |
| (u32 offset, u32 size) × n | offset relative to the chunk data, `0xFFFFFFFF` = chunk not in the data |
| pad | to 8 bytes |
| ... | chunks, Huffman-decoded, each 8-byte aligned |

Converted: `STRUCTPIC` (pic width/height words) and fonts (`height`,
`location[256]`). Pics are still in the PC's 4-plane layout (a linear layout
may come with the Jaguar video code, step 07 — that would be version 2).

## `MAPS`

| Field | |
|---|---|
| u32 | `RLEWtag` |
| u32 | number of maps (`NUMMAPS`) |
| u32 × n | offset of each map header from the section start, `0xFFFFFFFF` = none |
| ... | per map: `maptype` (38 bytes, target order; `planestart[]` = offset from the section start), then the plane data as in `GAMEMAPS`, 2-byte aligned |

## `AUDIO`

| Field | |
|---|---|
| u32 | number of offsets (`NUMSNDCHUNKS` + 1) |
| u32 × n | `AUDIOHED` offsets into the data below |
| pad | to 8 bytes |
| ... | `AUDIOT` unchanged |

AdLib sound effects and music will get pre-rendered PCM sections in steps
13–14 (via an OPL emulator on the host).

## ADLIBPCM (optional, step 13)

AdLib sound effects rendered to PCM by `tools/adlib2pcm` (DOSBox OPL
emulator, driven like Wolf4SDL's `SDL_ALPlaySound`): `u32 count` (sounds,
= STARTDIGISOUNDS - STARTADLIBSOUNDS), `u32 offset[count + 1]` (from the
start of the PCM data, in samples), then signed 16-bit mono PCM at 7042 Hz. A sound
with offset[i] == offset[i+1] has no data. Integers in the pack's byte
order.

## MUSICPCM (optional, step 14)

The IMF music tracks rendered by `adlib2pcm music` (DOSBox OPL emulator,
driven like Wolf4SDL's `SDL_IMFMusicPlayer`, one pass from a reset chip)
and stored as IMA ADPCM: `u32 count` (tracks, = NUMSNDCHUNKS - STARTMUSIC),
`u32 offset[count + 1]` (from the end of the offset table), then per track:

    u32 nsamples                 mono samples at 7042 Hz
    u32 nkeys                    = ceil(nsamples / 4096)
    u32 key[nkeys]               decoder state at sample 4096 * i:
                                 predictor (s16) << 16 | step index
    u8  adpcm[(nsamples + 1) / 2] 4-bit IMA ADPCM, high nibble first
    padding to a multiple of 4

A track with offset[i] == offset[i+1] has no data (the shareware episode's
placeholders for registered songs). The track loops from sample 0 with
decoder state (0, 0). The keys let the game resume a track at a saved
position (`SD_ContinueMusic`). Integers in the pack's byte order.
