// savedata.c: settings, high scores and a level-start checkpoint in 128
// bytes of non-volatile memory (the cartridge EEPROM, step 16) - the console
// build's replacement (CONSOLE_UI) for CONFIG.* and the SAVEGAM?.* files.
//
// Layout (bytes; words are big-endian pairs; docs/SAVEDATA.md):
//     0  u16  magic 'WJ'
//     2  u8   version
//     3  u8   flags: bit 0 = checkpoint valid
//     4  u32  settings (bit fields, see pack_settings)
//     8  7 x 10 high scores: name (8 chars x 6 bits), score (24 bits),
//                            episode << 5 | completed
//    78  48   checkpoint (see pack_checkpoint)
//   126  u16  checksum (Fletcher-16 over bytes 0..125)
// Only words that changed are written (EEPROM writes are slow and finite).
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "wl_def.h"

#ifdef CONSOLE_UI

#include "savedata.h"

#define SD_BYTES        (PLAT_NVRAM_WORDS * 2)
#define SD_MAGIC        0x574a      // 'WJ'
#define SD_VERSION      1
#define OFS_SETTINGS    4
#define OFS_SCORES      8
#define SCORE_BYTES     10
#define OFS_CHECKPOINT  (OFS_SCORES + MaxScores * SCORE_BYTES)
#define CHECKPOINT_BYTES 48
#define OFS_SUM         (SD_BYTES - 2)

#if OFS_CHECKPOINT + CHECKPOINT_BYTES > OFS_SUM
#error "save data does not fit in the EEPROM"
#endif

static uint8_t  image[SD_BYTES];        // what the EEPROM holds
static uint8_t  checkpoint[CHECKPOINT_BYTES];
static boolean  havecheckpoint;

// 64 characters for 6-bit names; others are stored as '.'
static const char namechars[] =
    " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.";

// ---- bits ---------------------------------------------------------------

static void put(uint8_t *p, int bytes, uint32_t v)
{
    while (bytes--)
        p[bytes] = (uint8_t) v, v >>= 8;
}

static uint32_t get(const uint8_t *p, int bytes)
{
    uint32_t v = 0;
    while (bytes--)
        v = v << 8 | *p++;
    return v;
}

static uint32_t clampu(int32_t v, uint32_t max)
{
    return v < 0 ? 0 : (uint32_t) v > max ? max : (uint32_t) v;
}

static uint16_t checksum(const uint8_t *p, int n)
{
    uint16_t a = 0, b = 0;
    while (n--)
    {
        a = (uint16_t) ((a + *p++) % 255);
        b = (uint16_t) ((b + a) % 255);
    }
    return (uint16_t) (b << 8 | a);
}

// ---- settings -----------------------------------------------------------
// bits 0-1 pad layout, 2 always run, 3 crosshair, 4-7 sfx volume,
// 8-11 music volume, 12 sound effects, 13 digitized, 14 music,
// 15-19 view size

static uint32_t pack_settings(void)
{
    return clampu(padlayout, 3)
         | (always_run ? 1u : 0) << 2
         | (crosshair ? 1u : 0) << 3
         | clampu(SD_SfxVolume, 15) << 4
         | clampu(SD_MusicVolume, 15) << 8
         | (SoundMode != sdm_Off ? 1u : 0) << 12
         | (DigiMode != sds_Off ? 1u : 0) << 13
         | (MusicMode != smm_Off ? 1u : 0) << 14
         | clampu(viewsize, 31) << 15;
}

static void unpack_settings(uint32_t v, SDMode *sd, SMMode *sm, SDSMode *sds)
{
    padlayout = v & 3;
    always_run = (v >> 2) & 1;
    crosshair = (v >> 3) & 1;
    SD_SfxVolume = (v >> 4) & 15;
    SD_MusicVolume = (v >> 8) & 15;
    *sd = (v >> 12) & 1 ? sdm_AdLib : sdm_Off;
    *sds = (v >> 13) & 1 ? sds_SoundBlaster : sds_Off;
    *sm = (v >> 14) & 1 ? smm_AdLib : smm_Off;
    viewsize = (v >> 15) & 31;
    if (viewsize < 4 || viewsize > 21)
        viewsize = 19;
    if (SD_SfxVolume > SD_MAXVOLUME)
        SD_SfxVolume = SD_MAXVOLUME;
    if (SD_MusicVolume > SD_MAXVOLUME)
        SD_MusicVolume = SD_MAXVOLUME;
}

// ---- high scores --------------------------------------------------------

static int charcode(char c)
{
    const char *p = c ? strchr(namechars, c) : NULL;
    return p ? (int) (p - namechars) : 63;      // '.'
}

static void pack_score(uint8_t *p, const HighScore *s)
{
    uint64_t name = 0;
    int i, end = 0;
    for (i = 0; i < SAVEDATA_NAMELEN; i++)
    {
        if (!s->name[i])
            end = 1;
        name = name << 6 | (uint64_t) (end ? 0 : charcode(s->name[i]));
    }
    put(p, 3, (uint32_t) (name >> 24));
    put(p + 3, 3, (uint32_t) name & 0xffffff);
    put(p + 6, 3, clampu(s->score, 0xffffff));
    p[9] = (uint8_t) (clampu(s->episode, 7) << 5 | clampu(s->completed, 31));
}

static void unpack_score(const uint8_t *p, HighScore *s)
{
    uint64_t name = (uint64_t) get(p, 3) << 24 | get(p + 3, 3);
    int i;
    for (i = 0; i < SAVEDATA_NAMELEN; i++)
        s->name[i] = namechars[(name >> (6 * (SAVEDATA_NAMELEN - 1 - i))) & 63];
    s->name[SAVEDATA_NAMELEN] = 0;
    for (i = SAVEDATA_NAMELEN - 1; i >= 0 && s->name[i] == ' '; i--)
        s->name[i] = 0;                         // trailing blanks
    s->score = (int32_t) get(p + 6, 3);
    s->episode = p[9] >> 5;
    s->completed = p[9] & 31;
}

// ---- checkpoint ---------------------------------------------------------
//  0  difficulty | episode << 2       1  mapon
//  2  score (3)                       5  nextextra (3)
//  8  lives  9 health  10 ammo
// 11  bestweapon | weapon << 2 | chosenweapon << 4 | keys << 6
// 12  TimeCount (3)                  15 spare
// 16  LevelRatios[0..7]: kill 7 | secret 7 | treasure 7 | time 11 bits

static void pack_checkpoint(uint8_t *p)
{
    int i;
    memset(p, 0, CHECKPOINT_BYTES);
    p[0] = (uint8_t) (clampu(gamestate.difficulty, 3) | clampu(gamestate.episode, 63) << 2);
    p[1] = (uint8_t) clampu(gamestate.mapon, 255);
    put(p + 2, 3, clampu(gamestate.score, 0xffffff));
    put(p + 5, 3, clampu(gamestate.nextextra, 0xffffff));
    p[8] = (uint8_t) clampu(gamestate.lives, 255);
    p[9] = (uint8_t) clampu(gamestate.health, 255);
    p[10] = (uint8_t) clampu(gamestate.ammo, 255);
    p[11] = (uint8_t) (clampu(gamestate.bestweapon, 3) | clampu(gamestate.weapon, 3) << 2
                     | clampu(gamestate.chosenweapon, 3) << 4 | clampu(gamestate.keys, 3) << 6);
    put(p + 12, 3, clampu(gamestate.TimeCount, 0xffffff));
    for (i = 0; i < LRpack && 16 + 4 * i + 4 <= CHECKPOINT_BYTES; i++)
        put(p + 16 + 4 * i, 4, clampu(LevelRatios[i].kill, 127) << 25
                             | clampu(LevelRatios[i].secret, 127) << 18
                             | clampu(LevelRatios[i].treasure, 127) << 11
                             | clampu(LevelRatios[i].time, 2047));
}

static void unpack_checkpoint(const uint8_t *p)
{
    int i;
    memset(&gamestate, 0, sizeof(gamestate));
    gamestate.difficulty = p[0] & 3;
    gamestate.episode = p[0] >> 2;
    gamestate.mapon = p[1];
    gamestate.score = gamestate.oldscore = (int32_t) get(p + 2, 3);
    gamestate.nextextra = (int32_t) get(p + 5, 3);
    gamestate.lives = p[8];
    gamestate.health = p[9];
    gamestate.ammo = p[10];
    gamestate.bestweapon = (weapontype) (p[11] & 3);
    gamestate.weapon = (weapontype) ((p[11] >> 2) & 3);
    gamestate.chosenweapon = (weapontype) ((p[11] >> 4) & 3);
    gamestate.keys = p[11] >> 6;
    gamestate.TimeCount = (int32_t) get(p + 12, 3);
    for (i = 0; i < LRpack && 16 + 4 * i + 4 <= CHECKPOINT_BYTES; i++)
    {
        uint32_t v = get(p + 16 + 4 * i, 4);
        LevelRatios[i].kill = v >> 25;
        LevelRatios[i].secret = (v >> 18) & 127;
        LevelRatios[i].treasure = (v >> 11) & 127;
        LevelRatios[i].time = v & 2047;
    }
}

// ---- the image ----------------------------------------------------------

void
SaveData_Load(SDMode *sd, SMMode *sm, SDSMode *sds)
{
    uint16_t words[PLAT_NVRAM_WORDS];
    int i;

    memset(image, 0xff, sizeof(image));
    havecheckpoint = false;
    if (!plat_nvram_read(words))
        return;
    for (i = 0; i < PLAT_NVRAM_WORDS; i++)
        image[2 * i] = (uint8_t) (words[i] >> 8), image[2 * i + 1] = (uint8_t) words[i];

    if (get(image, 2) != SD_MAGIC || image[2] != SD_VERSION
        || get(image + OFS_SUM, 2) != checksum(image, OFS_SUM))
        return;                                 // blank or corrupt: defaults

    unpack_settings(get(image + OFS_SETTINGS, 4), sd, sm, sds);
    for (i = 0; i < MaxScores; i++)
        unpack_score(image + OFS_SCORES + i * SCORE_BYTES, &Scores[i]);
    havecheckpoint = image[3] & 1;
    memcpy(checkpoint, image + OFS_CHECKPOINT, CHECKPOINT_BYTES);
}

void
SaveData_Commit(void)
{
    uint8_t n[SD_BYTES];
    int i;

    memset(n, 0, sizeof(n));
    put(n, 2, SD_MAGIC);
    n[2] = SD_VERSION;
    n[3] = havecheckpoint ? 1 : 0;
    put(n + OFS_SETTINGS, 4, pack_settings());
    for (i = 0; i < MaxScores; i++)
        pack_score(n + OFS_SCORES + i * SCORE_BYTES, &Scores[i]);
    memcpy(n + OFS_CHECKPOINT, checkpoint, CHECKPOINT_BYTES);
    put(n + OFS_SUM, 2, checksum(n, OFS_SUM));

    for (i = 0; i < PLAT_NVRAM_WORDS; i++)
    {
        if (n[2 * i] == image[2 * i] && n[2 * i + 1] == image[2 * i + 1])
            continue;
        if (plat_nvram_write(i, (uint16_t) (n[2 * i] << 8 | n[2 * i + 1])))
        {
            image[2 * i] = n[2 * i];
            image[2 * i + 1] = n[2 * i + 1];
        }
    }
}

void
SaveData_Checkpoint(void)
{
    pack_checkpoint(checkpoint);
    havecheckpoint = true;
    SaveData_Commit();
}

void
SaveData_ClearCheckpoint(void)
{
    if (!havecheckpoint)
        return;
    havecheckpoint = false;
    SaveData_Commit();
}

boolean
SaveData_HasCheckpoint(void)
{
    return havecheckpoint;
}

boolean
SaveData_Continue(void)
{
    if (!havecheckpoint)
        return false;
    unpack_checkpoint(checkpoint);
    startgame = true;
    return true;
}

#endif // CONSOLE_UI
