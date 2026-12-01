//
//      ID Engine
//      ID_SD.c - Sound Manager for Wolfenstein 3D
//      v1.2
//      By Jason Blochowiak
//

//
//      This module handles dealing with generating sound on the appropriate
//              hardware
//
//      Depends on: User Mgr (for parm checking)
//
//      Globals:
//              For User Mgr:
//                      SoundBlasterPresent - SoundBlaster card present?
//                      AdLibPresent - AdLib card present?
//                      SoundMode - What device is used for sound effects
//                              (Use SM_SetSoundMode() to set)
//                      MusicMode - What device is used for music
//                              (Use SM_SetMusicMode() to set)
//                      DigiMode - What device is used for digitized sound effects
//                              (Use SM_SetDigiDevice() to set)
//
//              For Cache Mgr:
//                      NeedsDigitized - load digitized sounds?
//                      NeedsMusic - load music?
//

#include "wl_def.h"
#include "pak.h"

// Port note: this is Wolf4SDL's sound manager with the SDL_mixer and OPL
// emulator code removed. Digitized sounds go to plat_sfx_*() channels 0-3.
// AdLib sound effects are played as PCM rendered offline (tools/adlib2pcm,
// pack section ADLIBPCM) on channel 4, and AdLib music as ADPCM rendered the
// same way (MUSICPCM) on plat_music_*(), when the pack has them. PC speaker
// sounds are not played. SD_SoundPlaying
// still always returns 0, as in the reference demo hashes: it feeds game
// logic (UpdateFace calls US_RndT depending on it), so it must not depend
// on audio timing.

#define ORIGSAMPLERATE 7042

typedef struct
{
    uint32_t startpage;
    uint32_t length;
} digiinfo;

// Channels 0 and 1 are reserved (player and boss weapons, see DigiChannel),
// the others are allocated on demand.
#define FIRSTFREECHANNEL 2
#define DIGICHANNELS (PLAT_SFX_CHANNELS - 1)
#define ADLIBCHANNEL (PLAT_SFX_CHANNELS - 1)

// AdLib sound effects as PCM (pack section ADLIBPCM): u32 count,
// u32 offset[count + 1] in samples, then signed 16-bit PCM at ORIGSAMPLERATE
static const uint8_t *adlibpcm;

// Music as IMA ADPCM (pack section MUSICPCM, docs/PAKFORMAT.md): u32 count,
// u32 offset[count + 1], per track u32 nsamples, u32 nkeys, u32 key[nkeys]
// (predictor << 16 | index every MUSICKEYINTERVAL samples), ADPCM. The music
// offset (SD_MusicOff, SD_ContinueMusic) is a sample position.
#define MUSICKEYINTERVAL 4096
static const uint8_t *musicpcm;

// Volumes 0..SD_MAXVOLUME (the console options menu; the PC game has none)
int SD_SfxVolume = SD_MAXVOLUME, SD_MusicVolume = SD_MAXVOLUME;
static int SfxVol(int v) { return (v * SD_SfxVolume + SD_MAXVOLUME / 2) / SD_MAXVOLUME; }

void
SD_SetVolumes(int sfx, int music)
{
    SD_SfxVolume = sfx < 0 ? 0 : sfx > SD_MAXVOLUME ? SD_MAXVOLUME : sfx;
    SD_MusicVolume = music < 0 ? 0 : music > SD_MAXVOLUME ? SD_MAXVOLUME : music;
    plat_music_volume((SD_MusicVolume * 16 + SD_MAXVOLUME / 2) / SD_MAXVOLUME);
}
static int            musictrack = -1;     // the current track, -1 = none

globalsoundpos channelSoundPos[PLAT_SFX_CHANNELS];
static uint32_t channelStart[PLAT_SFX_CHANNELS];
static uint32_t channelSerial;

//      Global variables
        boolean         AdLibPresent,
                        SoundBlasterPresent,SBProPresent,
                        SoundPositioned;
        SDMode          SoundMode;
        SMMode          MusicMode;
        SDSMode         DigiMode;
static  byte          **SoundTable;
        int             DigiMap[LASTSOUND];
        int             DigiChannel[STARTMUSIC - STARTDIGISOUNDS];

//      Internal variables
static  boolean                 SD_Started;
static  boolean                 nextsoundpos;
static  soundnames              SoundNumber;
static  soundnames              DigiNumber;
static  word                    SoundPriority;
static  word                    DigiPriority;
static  int                     LeftPosition;
static  int                     RightPosition;

        word                    NumDigi;
static  digiinfo               *DigiList;
static  boolean                 DigiPlaying;

//      Sequencer variables
static  boolean                 sqActive;
static  int                     sqOffset;

static void SD_SoundFinished(void)
{
    SoundNumber = (soundnames) 0;
    SoundPriority = 0;
}

static void SD_UpdateChannels(void)
{
    for (int i = 0; i < DIGICHANNELS; i++)
        if (channelSoundPos[i].valid && !plat_sfx_playing(i))
            channelSoundPos[i].valid = 0;
}

void
SD_StopDigitized(void)
{
    DigiPlaying = false;
    DigiNumber = (soundnames) 0;
    DigiPriority = 0;
    SoundPositioned = false;

    if (DigiMode == sds_SoundBlaster)
    {
        for (int i = 0; i < DIGICHANNELS; i++)
        {
            plat_sfx_stop(i);
            channelSoundPos[i].valid = 0;
        }
    }
}

int SD_GetChannelForDigi(int which)
{
    if(DigiChannel[which] != -1) return DigiChannel[which];

    SD_UpdateChannels();

    int oldest = FIRSTFREECHANNEL;
    for (int i = FIRSTFREECHANNEL; i < DIGICHANNELS; i++)
    {
        if (!plat_sfx_playing(i))
            return i;
        if (channelStart[i] < channelStart[oldest])
            oldest = i;
    }
    return oldest;
}

void SD_SetPosition(int channel, int leftpos, int rightpos)
{
    if((leftpos < 0) || (leftpos > 15) || (rightpos < 0) || (rightpos > 15)
            || ((leftpos == 15) && (rightpos == 15)))
        Quit("SD_SetPosition: Illegal position");

    if (DigiMode == sds_SoundBlaster)
        plat_sfx_set_volume(channel, SfxVol(15 - leftpos), SfxVol(15 - rightpos));
}

void SD_PrepareSound(int which)
{
    // Sounds are played straight from the page data; only check them here.
    if(DigiList == NULL)
        Quit("SD_PrepareSound(%i): DigiList not initialized!\n", which);

    byte *origsamples = PM_GetSound(DigiList[which].startpage);
    if(origsamples + DigiList[which].length > PM_GetEnd())
        Quit("SD_PrepareSound(%i): Sound reaches out of page file!\n", which);
}

int SD_PlayDigitized(word which,int leftpos,int rightpos)
{
    if (!DigiMode)
        return 0;

    if (which >= NumDigi)
        Quit("SD_PlayDigitized: bad sound number %i", which);

    int channel = SD_GetChannelForDigi(which);

    DigiPlaying = true;

    plat_sfx_play(channel, PM_GetSound(DigiList[which].startpage),
                  DigiList[which].length, ORIGSAMPLERATE,
                  SfxVol(15 - leftpos), SfxVol(15 - rightpos));
    channelStart[channel] = ++channelSerial;
    channelSoundPos[channel].valid = 0;

    return channel;
}

void
SD_SetDigiDevice(SDSMode mode)
{
    boolean devicenotpresent;

    if (mode == DigiMode)
        return;

    SD_StopDigitized();

    devicenotpresent = false;
    switch (mode)
    {
        case sds_SoundBlaster:
            if (!SoundBlasterPresent)
                devicenotpresent = true;
            break;
        default:
            break;
    }

    if (!devicenotpresent)
        DigiMode = mode;
}

static void
SD_SetupDigi(void)
{
    // Correct padding enforced by PM_Startup()
    word *soundInfoPage = (word *) (void *) PM_GetPage(ChunksInFile-1);
    ASSERT_ALIGNED(soundInfoPage, 2);
    NumDigi = (word) PM_GetPageSize(ChunksInFile - 1) / 4;

    DigiList = (digiinfo *) malloc(NumDigi * sizeof(digiinfo));
    int i;
    for(i = 0; i < NumDigi; i++)
    {
        // Calculate the size of the digi from the sizes of the pages between
        // the start page and the start page of the next sound

        DigiList[i].startpage = soundInfoPage[i * 2];
        if((int) DigiList[i].startpage >= ChunksInFile - 1)
        {
            NumDigi = i;
            break;
        }

        int lastPage;
        if(i < NumDigi - 1)
        {
            lastPage = soundInfoPage[i * 2 + 2];
            if(lastPage == 0 || lastPage + PMSoundStart > ChunksInFile - 1) lastPage = ChunksInFile - 1;
            else lastPage += PMSoundStart;
        }
        else lastPage = ChunksInFile - 1;

        int size = 0;
        for(int page = PMSoundStart + DigiList[i].startpage; page < lastPage; page++)
            size += PM_GetPageSize(page);

        // Don't include padding of sound info page, if padding was added
        if(lastPage == ChunksInFile - 1 && PMSoundInfoPagePadded) size--;

        // Patch lower 16-bit of size with size from sound info page.
        // The original VSWAP contains padding which is included in the page size,
        // but not included in the 16-bit size. So we use the more precise value.
        if((size & 0xffff0000) != 0 && (size & 0xffff) < soundInfoPage[i * 2 + 1])
            size -= 0x10000;
        size = (size & 0xffff0000) | soundInfoPage[i * 2 + 1];

        DigiList[i].length = size;
    }

    for(i = 0; i < LASTSOUND; i++)
    {
        DigiMap[i] = -1;
        DigiChannel[i] = -1;
    }
}

//      Public routines

///////////////////////////////////////////////////////////////////////////
//
//      SD_SetSoundMode() - Sets which sound hardware to use for sound effects
//
///////////////////////////////////////////////////////////////////////////
boolean
SD_SetSoundMode(SDMode mode)
{
    boolean result = false;
    word    tableoffset;

    SD_StopSound();

    if ((mode == sdm_AdLib) && !AdLibPresent)
        mode = sdm_PC;

    switch (mode)
    {
        case sdm_Off:
            tableoffset = STARTADLIBSOUNDS;
            result = true;
            break;
        case sdm_PC:
            tableoffset = STARTPCSOUNDS;
            result = true;
            break;
        case sdm_AdLib:
            tableoffset = STARTADLIBSOUNDS;
            if (AdLibPresent)
                result = true;
            break;
        default:
            Quit("SD_SetSoundMode: Invalid sound mode %i", mode);
            return false;
    }
    SoundTable = &audiosegs[tableoffset];

    if (result && (mode != SoundMode))
    {
        SoundMode = mode;
        SD_SoundFinished();
    }

    return(result);
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_SetMusicMode() - sets the device to use for background music
//
///////////////////////////////////////////////////////////////////////////
boolean
SD_SetMusicMode(SMMode mode)
{
    boolean result = false;

    SD_FadeOutMusic();

    switch (mode)
    {
        case smm_Off:
            result = true;
            break;
        case smm_AdLib:
            if (AdLibPresent)
                result = true;
            break;
    }

    if (result)
        MusicMode = mode;

    return(result);
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_Startup() - starts up the Sound Mgr
//
///////////////////////////////////////////////////////////////////////////
void
SD_Startup(void)
{
    if (SD_Started)
        return;

    // Keep the device flags of the original/upstream setup: they select
    // menu entries, config defaults and (via DigiMode) boss death timings.
    AdLibPresent = true;
    SoundBlasterPresent = true;

    SD_SetSoundMode(sdm_Off);
    SD_SetMusicMode(smm_Off);

    SD_SetupDigi();

    adlibpcm = pak_data ? pak_section("ADLIBPCM", NULL) : NULL;
    musicpcm = pak_data ? pak_section("MUSICPCM", NULL) : NULL;
    SD_Started = true;
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_Shutdown() - shuts down the Sound Mgr
//
///////////////////////////////////////////////////////////////////////////
void
SD_Shutdown(void)
{
    if (!SD_Started)
        return;

    SD_MusicOff();
    SD_StopSound();

    free(DigiList);
    DigiList = NULL;

    SD_Started = false;
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_PositionSound() - Sets up a stereo imaging location for the next
//              sound to be played. Each channel ranges from 0 to 15.
//
///////////////////////////////////////////////////////////////////////////
void
SD_PositionSound(int leftvol,int rightvol)
{
    LeftPosition = leftvol;
    RightPosition = rightvol;
    nextsoundpos = true;
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_PlaySound() - plays the specified sound on the appropriate hardware
//
///////////////////////////////////////////////////////////////////////////
boolean
SD_PlaySound(soundnames sound)
{
    boolean         ispos;
    SoundCommon     *s;
    int             lp,rp;

    lp = LeftPosition;
    rp = RightPosition;
    LeftPosition = 0;
    RightPosition = 0;

    ispos = nextsoundpos;
    nextsoundpos = false;

    if (sound == (soundnames)-1 || (DigiMode == sds_Off && SoundMode == sdm_Off))
        return 0;

    void *p = SoundTable[sound];
    s = (SoundCommon *) p;

    if ((SoundMode != sdm_Off) && !s)
            Quit("SD_PlaySound() - Uncached sound");

    if ((DigiMode != sds_Off) && (DigiMap[sound] != -1))
    {
        if ((DigiMode == sds_PC) && (SoundMode == sdm_PC))
        {
            // PC speaker digitized sound: not supported by the port
            return 0;
        }
        else
        {
            int channel = SD_PlayDigitized(DigiMap[sound], lp, rp);
            SoundPositioned = ispos;
            DigiNumber = sound;
            DigiPriority = s ? s->priority : 0;
            return channel + 1;
        }
    }

    if (SoundMode == sdm_Off)
        return 0;

    if (!s->length)
        Quit("SD_PlaySound() - Zero length sound");
    if (SoundPriority && !plat_sfx_playing(ADLIBCHANNEL))
        SD_SoundFinished();             // the last AdLib sound has ended
    if (s->priority < SoundPriority)
        return 0;

    // AdLib sound effects: the offline-rendered PCM (PC speaker: not played)
    if (SoundMode == sdm_AdLib && adlibpcm && (uint32_t) sound < pak_u32(adlibpcm))
    {
        uint32_t n = pak_u32(adlibpcm);
        uint32_t a = pak_u32(adlibpcm + 4 + 4 * sound);
        uint32_t b = pak_u32(adlibpcm + 8 + 4 * sound);
        if (b > a)
        {
            plat_sfx_play16(ADLIBCHANNEL, (const int16_t *) (const void *) (adlibpcm + 4 + 4 * (n + 1)) + a, (int) (b - a),
                          ORIGSAMPLERATE, SfxVol(15), SfxVol(15));
            SoundNumber = sound;
            SoundPriority = s->priority;
        }
    }

    return 0;
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_SoundPlaying() - returns the sound number that's playing, or 0 if
//              no sound is playing
//
///////////////////////////////////////////////////////////////////////////
word
SD_SoundPlaying(void)
{
    // No AdLib/PC speaker sound is ever playing (see SD_PlaySound).
    return(false);
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_StopSound() - if a sound is playing, stops it
//
///////////////////////////////////////////////////////////////////////////
void
SD_StopSound(void)
{
    if (DigiPlaying)
        SD_StopDigitized();

    SoundPositioned = false;

    plat_sfx_stop(ADLIBCHANNEL);
    SD_SoundFinished();
}

///////////////////////////////////////////////////////////////////////////
//
//      SD_WaitSoundDone() - waits until the current sound is done playing
//
///////////////////////////////////////////////////////////////////////////
void
SD_WaitSoundDone(void)
{
    while (SD_SoundPlaying())
        plat_delay_ms(5);
}

///////////////////////////////////////////////////////////////////////////
//
//      Music: tracks pre-rendered from the IMF data (tools/adlib2pcm),
//      played by the platform's music voice from a sample position.
//
///////////////////////////////////////////////////////////////////////////
static void
SD_PlayTrack(int track, int pos)
{
    uint32_t n;
    const uint8_t *blk;

    if (!musicpcm || track < 0 || (uint32_t) track >= (n = pak_u32(musicpcm)))
        return;
    uint32_t a = pak_u32(musicpcm + 4 + 4 * track), b = pak_u32(musicpcm + 8 + 4 * track);
    if (a == b)
        return;                                 // not in this game's data
    blk = musicpcm + 4 + 4 * (n + 1) + a;
    uint32_t nsamples = pak_u32(blk), nkeys = pak_u32(blk + 4);
    uint32_t k = ((uint32_t) (pos < 0 ? 0 : pos) % nsamples) / MUSICKEYINTERVAL;
    if (k >= nkeys)
        k = 0;
    uint32_t key = pak_u32(blk + 8 + 4 * k);
    plat_music_play(blk + 8 + 4 * nkeys, nsamples, k * MUSICKEYINTERVAL,
                    (int16_t) (key >> 16), (int) (key & 0xffff));
}

void
SD_MusicOn(void)
{
    if (!sqActive && musictrack >= 0)
        SD_PlayTrack(musictrack, sqOffset);
    sqActive = true;
}

int
SD_MusicOff(void)
{
    if (sqActive)
        sqOffset = (int) plat_music_stop();
    sqActive = false;
    return sqOffset;
}

void
SD_StartMusic(int chunk)
{
    SD_ContinueMusic(chunk, 0);
}

void
SD_ContinueMusic(int chunk, int startoffs)
{
    SD_MusicOff();

    if (MusicMode == smm_AdLib)
    {
        CA_CacheAudioChunk(chunk);
        musictrack = chunk - STARTMUSIC;
        sqOffset = startoffs;
        SD_MusicOn();
    }
}

void
SD_FadeOutMusic(void)
{
    switch (MusicMode)
    {
        case smm_AdLib:
            SD_MusicOff();
            break;
        default:
            break;
    }
}

boolean
SD_MusicPlaying(void)
{
    boolean result;

    switch (MusicMode)
    {
        case smm_AdLib:
            result = sqActive;
            break;
        default:
            result = false;
            break;
    }

    return(result);
}
