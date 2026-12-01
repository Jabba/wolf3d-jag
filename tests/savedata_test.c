// savedata_test.c: unit test of the EEPROM save-data format (src/savedata.c)
// - round trips of settings, high scores and the checkpoint, blank and
// corrupt EEPROMs, and that a commit only writes words that changed.
// Built and run by `make test-unit` (host, CONSOLE_UI).
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../src/savedata.c"

#include <stdio.h>
#include <stdlib.h>

// ---- the globals savedata.c uses (normally in the game) -----------------

gametype gamestate;
HighScore Scores[MaxScores];
LRstruct LevelRatios[LRpack];
int padlayout, viewsize;
boolean always_run, crosshair, startgame;
SDMode SoundMode;
SMMode MusicMode;
SDSMode DigiMode;
int SD_SfxVolume, SD_MusicVolume;

// ---- a fake EEPROM -------------------------------------------------------

static uint16_t eeprom[PLAT_NVRAM_WORDS];
static int writes;

int plat_nvram_read(uint16_t *words)
{
    memcpy(words, eeprom, sizeof(eeprom));
    return 1;
}

int plat_nvram_write(int index, uint16_t w)
{
    eeprom[index] = w;
    writes++;
    return 1;
}

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static void set_state(int seed)
{
    int i;
    srand(seed);
    padlayout = rand() % 3;
    always_run = rand() & 1;
    crosshair = rand() & 1;
    SD_SfxVolume = rand() % (SD_MAXVOLUME + 1);
    SD_MusicVolume = rand() % (SD_MAXVOLUME + 1);
    SoundMode = rand() & 1 ? sdm_AdLib : sdm_Off;
    DigiMode = rand() & 1 ? sds_SoundBlaster : sds_Off;
    MusicMode = rand() & 1 ? smm_AdLib : smm_Off;
    viewsize = 4 + rand() % 18;
    for (i = 0; i < MaxScores; i++)
    {
        static const char set[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.";
        int len = 1 + rand() % SAVEDATA_NAMELEN, k;
        for (k = 0; k < len; k++)
            Scores[i].name[k] = set[1 + rand() % (sizeof(set) - 2)];   // no blanks at the end
        Scores[i].name[len] = 0;
        Scores[i].score = rand() % 1000000;
        Scores[i].episode = rand() % 6;
        Scores[i].completed = rand() % 11;
    }
    memset(&gamestate, 0, sizeof(gamestate));
    gamestate.difficulty = rand() % 4;
    gamestate.episode = rand() % 6;
    gamestate.mapon = rand() % 10;
    gamestate.score = gamestate.oldscore = rand() % 1000000;
    gamestate.nextextra = 40000 + rand() % 1000000;
    gamestate.lives = rand() % 10;
    gamestate.health = 1 + rand() % 100;
    gamestate.ammo = rand() % 100;
    gamestate.bestweapon = (weapontype) (rand() % 4);
    gamestate.weapon = (weapontype) (rand() % 4);
    gamestate.chosenweapon = (weapontype) (rand() % 4);
    gamestate.keys = rand() % 4;
    gamestate.TimeCount = rand() % 2000000;
    for (i = 0; i < LRpack; i++)
    {
        LevelRatios[i].kill = rand() % 101;
        LevelRatios[i].secret = rand() % 101;
        LevelRatios[i].treasure = rand() % 101;
        LevelRatios[i].time = rand() % 2048;
    }
}

int main(void)
{
    int seed, i;

    // a blank EEPROM: defaults, no checkpoint, nothing written by loading
    memset(eeprom, 0xff, sizeof(eeprom));
    {
        SDMode sd = sdm_AdLib; SMMode sm = smm_AdLib; SDSMode sds = sds_SoundBlaster;
        viewsize = 19;
        writes = 0;
        SaveData_Load(&sd, &sm, &sds);
        CHECK(!SaveData_HasCheckpoint());
        CHECK(viewsize == 19 && sd == sdm_AdLib && sm == smm_AdLib);
        CHECK(writes == 0);
    }

    for (seed = 1; seed <= 200; i = 0, seed++)
    {
        // save a random state, then load it back into cleared globals
        set_state(seed);
        gametype gs = gamestate;
        HighScore sc[MaxScores];
        LRstruct lr[LRpack];
        memcpy(sc, Scores, sizeof(sc));
        memcpy(lr, LevelRatios, sizeof(lr));
        int pl = padlayout, ar = always_run, ch = crosshair, sv = SD_SfxVolume, mv = SD_MusicVolume, vs = viewsize;
        SDMode sd0 = SoundMode; SMMode sm0 = MusicMode; SDSMode ds0 = DigiMode;

        SaveData_Checkpoint();

        memset(&gamestate, 0, sizeof(gamestate));
        memset(Scores, 0, sizeof(Scores));
        memset(LevelRatios, 0, sizeof(LevelRatios));
        padlayout = always_run = crosshair = SD_SfxVolume = SD_MusicVolume = viewsize = 0;
        SDMode sd; SMMode sm; SDSMode sds;
        SaveData_Load(&sd, &sm, &sds);

        CHECK(pl == padlayout && ar == always_run && ch == crosshair);
        CHECK(sv == SD_SfxVolume && mv == SD_MusicVolume && vs == viewsize);
        CHECK(sd == sd0 && sm == sm0 && sds == ds0);
        for (i = 0; i < MaxScores; i++)
        {
            CHECK(!strcmp(sc[i].name, Scores[i].name));
            CHECK(sc[i].score == Scores[i].score);
            CHECK(sc[i].episode == Scores[i].episode && sc[i].completed == Scores[i].completed);
        }
        CHECK(SaveData_HasCheckpoint());
        startgame = false;
        CHECK(SaveData_Continue() && startgame);
        CHECK(gamestate.difficulty == gs.difficulty && gamestate.episode == gs.episode);
        CHECK(gamestate.mapon == gs.mapon && gamestate.score == gs.score && gamestate.oldscore == gs.score);
        CHECK(gamestate.nextextra == gs.nextextra && gamestate.lives == gs.lives);
        CHECK(gamestate.health == gs.health && gamestate.ammo == gs.ammo && gamestate.keys == gs.keys);
        CHECK(gamestate.bestweapon == gs.bestweapon && gamestate.weapon == gs.weapon
              && gamestate.chosenweapon == gs.chosenweapon);
        CHECK(gamestate.TimeCount == gs.TimeCount);
        CHECK(!memcmp(lr, LevelRatios, sizeof(lr)));
        if (failures)
        {
            printf("(seed %d)\n", seed);
            return 1;
        }
    }

    // a commit with nothing changed writes nothing; one setting: its word
    // and the checksum word
    writes = 0;
    SaveData_Commit();
    CHECK(writes == 0);
    always_run = !always_run;
    SaveData_Commit();
    CHECK(writes == 2);

    // a corrupt image (one bit) is ignored: defaults, no checkpoint
    eeprom[20] ^= 0x0100;
    {
        SDMode sd = sdm_AdLib; SMMode sm = smm_AdLib; SDSMode sds = sds_SoundBlaster;
        viewsize = 19;
        SaveData_Load(&sd, &sm, &sds);
        CHECK(!SaveData_HasCheckpoint());
        CHECK(viewsize == 19);
    }

    // clearing the checkpoint
    set_state(7);
    SaveData_Checkpoint();
    SaveData_ClearCheckpoint();
    {
        SDMode sd; SMMode sm; SDSMode sds;
        SaveData_Load(&sd, &sm, &sds);
        CHECK(!SaveData_HasCheckpoint());
        CHECK(!SaveData_Continue());
    }

    if (failures)
        return 1;
    printf("OK: save data (200 random round trips, blank, corrupt, minimal writes)\n");
    return 0;
}
