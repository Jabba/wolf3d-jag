// ID_CA.C

// this has been customized for WOLF

/*
=============================================================================

Id Software Caching Manager
---------------------------

Must be started BEFORE the memory manager, because it needs to get the headers
loaded into the data segment

=============================================================================
*/

#include <sys/types.h>
#if defined _WIN32
    #include <io.h>
#else
    #include <unistd.h>
#endif

#include "wl_def.h"

#define THREEBYTEGRSTARTS

/*
=============================================================================

                             LOCAL CONSTANTS

=============================================================================
*/

typedef PACKED_STRUCT(
{
    word bit0,bit1;       // 0-255 is a character, > is a pointer to a node
}) huffnode;


typedef PACKED_STRUCT(
{
    word RLEWtag;
    int32_t headeroffsets[100];
}) mapfiletype;


/*
=============================================================================

                             GLOBAL VARIABLES

=============================================================================
*/

#define BUFFERSIZE 0x1000
static int32_t bufferseg[BUFFERSIZE/4];

int     mapon;

word    *mapsegs[MAPPLANES];
static maptype* mapheaderseg[NUMMAPS];
byte    *audiosegs[NUMSNDCHUNKS];
byte    *grsegs[NUMCHUNKS];

word    RLEWtag;

int     numEpisodesMissing = 0;

/*
=============================================================================

                             LOCAL VARIABLES

=============================================================================
*/

char extension[5]; // Need a string, not constant to change cache files
char graphext[5];
char audioext[5];
static const char gheadname[] = "vgahead.";
static const char gfilename[] = "vgagraph.";
static const char gdictname[] = "vgadict.";
static const char mheadname[] = "maphead.";
static const char aheadname[] = "audiohed.";
static const char afilename[] = "audiot.";

void CA_CannotOpen(const char *string);

static int32_t  grstarts[NUMCHUNKS + 1];
static int32_t* audiostarts; // array of offsets in audio / audiot

#ifdef GRHEADERLINKED
huffnode *grhuffman;
#else
huffnode grhuffman[255];
#endif

int    grhandle = -1;               // handle to EGAGRAPH
int    maphandle = -1;              // handle to MAPTEMP / GAMEMAPS
int    audiohandle = -1;            // handle to AUDIOT / AUDIO

int32_t   chunkcomplen,chunkexplen;

SDMode oldsoundmode;


static int32_t GRFILEPOS(const size_t idx)
{
	assert(idx < lengthof(grstarts));
	return grstarts[idx];
}

/*
=============================================================================

                            LOW LEVEL ROUTINES

=============================================================================
*/

/*
============================
=
= CAL_GetGrChunkLength
=
= Gets the length of an explicit length chunk (not tiles)
= The file pointer is positioned so the compressed data can be read in next.
=
============================
*/

void CAL_GetGrChunkLength (int chunk)
{
    plat_fseek(grhandle,GRFILEPOS(chunk));
    if (plat_fread(grhandle,&chunkexplen,sizeof(chunkexplen)) < 0)
    {
        return;
    }
    chunkexplen = LE32(chunkexplen);
    chunkcomplen = GRFILEPOS(chunk+1)-GRFILEPOS(chunk)-4;
}


/*
==========================
=
= CA_WriteFile
=
= Writes a file from a memory buffer
=
==========================
*/

boolean CA_WriteFile (const char *filename, void *ptr, int32_t length)
{
    const int handle = open(filename, O_CREAT | O_WRONLY | O_BINARY, 0644);
    if (handle == -1)
        return false;

    if (!write (handle,ptr,length))
    {
        close (handle);
        return false;
    }
    close (handle);
    return true;
}



/*
==========================
=
= CA_LoadFile
=
= Allocate space for and load a file
=
==========================
*/

boolean CA_LoadFile (const char *filename, memptr *ptr)
{
    int32_t size;

    const int handle = plat_fopen(filename);
    if (handle == -1)
        return false;

    size = plat_fsize(handle);
    *ptr=malloc(size);
    CHECKMALLOCRESULT(*ptr);
    if (!plat_fread(handle,*ptr,size))
    {
        plat_fclose(handle);
        return false;
    }
    plat_fclose(handle);
    return true;
}

/*
============================================================================

                COMPRESSION routines, see JHUFF.C for more

============================================================================
*/

static void CAL_HuffExpand(byte *source, byte *dest, int32_t length, huffnode *hufftable)
{
    byte *end;
    huffnode *headptr, *huffptr;

    if(!length || !dest)
    {
        Quit("length or dest is null!");
        return;
    }

    headptr = hufftable+254;        // head node is always node 254

    end=dest+length;

    byte val = *source++;
    byte mask = 1;
    word nodeval;
    huffptr = headptr;
    while(1)
    {
        if(!(val & mask))
            nodeval = huffptr->bit0;
        else
            nodeval = huffptr->bit1;
        if(mask==0x80)
        {
            val = *source++;
            mask = 1;
        }
        else mask <<= 1;

        if(nodeval<256)
        {
            *dest++ = (byte) nodeval;
            huffptr = headptr;
            if(dest>=end) break;
        }
        else
        {
            huffptr = hufftable + (nodeval - 256);
        }
    }
}

/*
======================
=
= CAL_CarmackExpand
=
= Length is the length of the EXPANDED data
=
======================
*/

#define NEARTAG 0xa7
#define FARTAG  0xa8

void CAL_CarmackExpand (byte *source, word *dest, int length)
{
    word ch,chhigh,count,offset;
    byte *inptr;
    word *copyptr, *outptr;

    length/=2;

    inptr = (byte *) source;
    outptr = dest;

    while (length>0)
    {
        ch = READWORD(inptr);
        chhigh = ch>>8;
        if (chhigh == NEARTAG)
        {
            count = ch&0xff;
            if (!count)
            {                               // have to insert a word containing the tag byte
                ch |= *inptr++;
                *outptr++ = ch;
                length--;
            }
            else
            {
                offset = *inptr++;
                copyptr = outptr - offset;
                length -= count;
                if(length<0) return;
                while (count--)
                    *outptr++ = *copyptr++;
            }
        }
        else if (chhigh == FARTAG)
        {
            count = ch&0xff;
            if (!count)
            {                               // have to insert a word containing the tag byte
                ch |= *inptr++;
                *outptr++ = ch;
                length --;
            }
            else
            {
                offset = READWORD(inptr);
                copyptr = dest + offset;
                length -= count;
                if(length<0) return;
                while (count--)
                    *outptr++ = *copyptr++;
            }
        }
        else
        {
            *outptr++ = ch;
            length --;
        }
    }
}

/*
======================
=
= CA_RLEWcompress
=
======================
*/

int32_t CA_RLEWCompress (word *source, int32_t length, word *dest, word rlewtag)
{
    word value,count;
    unsigned i;
    word *start,*end;

    start = dest;

    end = source + (length+1)/2;

    //
    // compress it
    //
    do
    {
        count = 1;
        value = *source++;
        while (*source == value && source<end)
        {
            count++;
            source++;
        }
        if (count>3 || value == rlewtag)
        {
            //
            // send a tag / count / value string
            //
            *dest++ = rlewtag;
            *dest++ = count;
            *dest++ = value;
        }
        else
        {
            //
            // send word without compressing
            //
            for (i=1;i<=count;i++)
                *dest++ = value;
        }

    } while (source<end);

    return (int32_t)(2*(dest-start));
}


/*
======================
=
= CA_RLEWexpand
= length is EXPANDED length
=
======================
*/

void CA_RLEWexpand (word *source, word *dest, int32_t length, word rlewtag)
{
    word value,count,i;
    word *end=dest+length/2;

//
// expand it
//
    do
    {
        value = *source++;
        if (value != rlewtag)
            //
            // uncompressed
            //
            *dest++=value;
        else
        {
            //
            // compressed string
            //
            count = *source++;
            value = *source++;
            for (i=1;i<=count;i++)
                *dest++ = value;
        }
    } while (dest<end);
}



/*
=============================================================================

                                         CACHE MANAGER ROUTINES

=============================================================================
*/


/*
======================
=
= CAL_SetupGrFile
=
======================
*/

void CAL_SetupGrFile (void)
{
    char fname[13];
    int handle;
    byte *compseg;

    if (pak_data)
    {
        uint32_t size;
        const uint8_t *pt = pak_grchunk(STRUCTPIC, &size);
        if (!pt || size < NUMPICS * sizeof(pictabletype))
            Quit("Asset pack has no picture table");
        pictable = (pictabletype *) malloc(NUMPICS * sizeof(pictabletype));
        CHECKMALLOCRESULT(pictable);
        memcpy(pictable, pt, NUMPICS * sizeof(pictabletype));
        return;
    }

#ifdef GRHEADERLINKED

    grhuffman = (huffnode *)&EGAdict;
    grstarts = (int32_t _seg *)FP_SEG(&EGAhead);

#else

//
// load ???dict.ext (huffman dictionary for graphics files)
//

    strcpy(fname,gdictname);
    strcat(fname,graphext);

    handle = plat_fopen(fname);
    if (handle == -1)
        CA_CannotOpen(fname);

    if (plat_fread(handle, grhuffman, sizeof(grhuffman)) < 0)
    {
        plat_fclose(handle);
        return;
    }
    plat_fclose(handle);
    LE16_array(grhuffman, sizeof(grhuffman) / (sizeof(word)));

    // load the data offsets from ???head.ext
    strcpy(fname,gheadname);
    strcat(fname,graphext);

    handle = plat_fopen(fname);
    if (handle == -1)
        CA_CannotOpen(fname);

    long headersize = plat_fsize(handle);

#ifndef APOGEE_1_0
	int expectedsize = lengthof(grstarts) - numEpisodesMissing;
#else
	int expectedsize = lengthof(grstarts);
#endif

    if(!param_ignorenumchunks && headersize / 3 != (long) expectedsize)
        Quit("Wolf4SDL was not compiled for these data files:\n"
            "%s contains a wrong number of offsets (%i instead of %i)!\n\n"
            "Please check whether you are using the right executable!\n"
            "(For mod developers: perhaps you forgot to update NUMCHUNKS?)",
            fname, headersize / 3, expectedsize);

    byte data[lengthof(grstarts) * 3];
    if (plat_fread(handle, data, sizeof(data)) < 0)
    {
        plat_fclose(handle);
        return;
    }
    plat_fclose(handle);

    const byte* d = data;
    for (int32_t* i = grstarts; i != endof(grstarts); ++i)
    {
        const int32_t val = d[0] | d[1] << 8 | d[2] << 16;
        *i = (val == 0x00FFFFFF ? -1 : val);
        d += 3;
    }
#endif

//
// Open the graphics file, leaving it open until the game is finished
//
    strcpy(fname,gfilename);
    strcat(fname,graphext);

    grhandle = plat_fopen(fname);
    if (grhandle == -1)
        CA_CannotOpen(fname);


//
// load the pic and sprite headers into the arrays in the data segment
//
    pictable=(pictabletype *) malloc(NUMPICS*sizeof(pictabletype));
    CHECKMALLOCRESULT(pictable);
    CAL_GetGrChunkLength(STRUCTPIC);                // position file pointer
    compseg=(byte *) malloc(chunkcomplen);
    CHECKMALLOCRESULT(compseg);
    if (plat_fread(grhandle,compseg,chunkcomplen) < 0)
    {
        free(compseg);
        return;
    }
    CAL_HuffExpand(compseg, (byte*)pictable, NUMPICS * sizeof(pictabletype), grhuffman);
    free(compseg);
    LE16_array(pictable, NUMPICS * 2);      // width, height
}

//==========================================================================


/*
======================
=
= CAL_SetupMapFile
=
======================
*/

static const uint8_t *pakmaps;      // MAPS section of the asset pack

void CAL_SetupMapFile (void)
{
    int     i;
    int handle;
    int32_t length,pos;
    char fname[13];

    if (pak_data)
    {
        pakmaps = pak_section("MAPS", NULL);
        if (!pakmaps)
            Quit("Asset pack has no MAPS section");
        RLEWtag = (word) pak_u32(pakmaps);
        for (i = 0; i < NUMMAPS && i < (int) pak_u32(pakmaps + 4); i++)
        {
            uint32_t off = pak_u32(pakmaps + 8 + 4 * i);
            if (off == 0xffffffff)
                continue;
            mapheaderseg[i] = (maptype *) malloc(sizeof(maptype));
            CHECKMALLOCRESULT(mapheaderseg[i]);
            memcpy(mapheaderseg[i], pakmaps + off, sizeof(maptype));
        }
        for (i = 0; i < MAPPLANES; i++)
        {
            mapsegs[i] = (word *) malloc(maparea*2);
            CHECKMALLOCRESULT(mapsegs[i]);
        }
        return;
    }

//
// load maphead.ext (offsets and tileinfo for map file)
//
    strcpy(fname,mheadname);
    strcat(fname,extension);

    handle = plat_fopen(fname);
    if (handle == -1)
        CA_CannotOpen(fname);

    length = NUMMAPS*4+2; // used to be "filelength(handle);"
    mapfiletype *tinf=(mapfiletype *) malloc(sizeof(mapfiletype));
    CHECKMALLOCRESULT(tinf);
    if (plat_fread(handle, tinf, length) < 0)
    {
        plat_fclose(handle);
        free(tinf);
        return;
    }
    plat_fclose(handle);

    RLEWtag=LE16(tinf->RLEWtag);
    for (i=0;i<NUMMAPS;i++)
        tinf->headeroffsets[i] = LE32(tinf->headeroffsets[i]);

//
// open the data file
//
#ifdef CARMACIZED
    strcpy(fname, "gamemaps.");
    strcat(fname, extension);

    maphandle = plat_fopen(fname);
    if (maphandle == -1)
        CA_CannotOpen(fname);
#else
    strcpy(fname,"maptemp.");
    strcat(fname,extension);

    maphandle = plat_fopen(fname);
    if (maphandle == -1)
        CA_CannotOpen(fname);
#endif

//
// load all map header
//
    for (i=0;i<NUMMAPS;i++)
    {
        pos = tinf->headeroffsets[i];
        if (pos<0)                          // $FFFFFFFF start is a sparse map
            continue;

        mapheaderseg[i]=(maptype *) malloc(sizeof(maptype));
        CHECKMALLOCRESULT(mapheaderseg[i]);
        plat_fseek(maphandle,pos);
        if (plat_fread(maphandle,(memptr)mapheaderseg[i],sizeof(maptype)) < 0)
        {
            free(tinf);
            return;
        }
        maptype *mh = mapheaderseg[i];
        for (int pl = 0; pl < 3; pl++)
        {
            mh->planestart[pl] = LE32(mh->planestart[pl]);
            mh->planelength[pl] = LE16(mh->planelength[pl]);
        }
        mh->width = LE16(mh->width);
        mh->height = LE16(mh->height);
    }

    free(tinf);

//
// allocate space for 3 64*64 planes
//
    for (i=0;i<MAPPLANES;i++)
    {
        mapsegs[i]=(word *) malloc(maparea*2);
        CHECKMALLOCRESULT(mapsegs[i]);
    }
}


//==========================================================================


/*
======================
=
= CAL_SetupAudioFile
=
======================
*/

static const uint8_t *pakaudio;     // AUDIOT data in the asset pack

void CAL_SetupAudioFile (void)
{
    char fname[13];

    if (pak_data)
    {
        const uint8_t *a = pak_section("AUDIO", NULL);
        if (!a)
            Quit("Asset pack has no AUDIO section");
        uint32_t n = pak_u32(a);
        audiostarts = (int32_t *) malloc(n * sizeof(int32_t));
        CHECKMALLOCRESULT(audiostarts);
        memcpy(audiostarts, a + 4, n * sizeof(int32_t));
        pakaudio = a + ((4 + 4 * n + 7) & ~7u);
        return;
    }

//
// load audiohed.ext (offsets for audio file)
//
    strcpy(fname,aheadname);
    strcat(fname,audioext);

    void* ptr;
    if (!CA_LoadFile(fname, &ptr))
        CA_CannotOpen(fname);
    audiostarts = (int32_t*)ptr;
    LE32_array(audiostarts, NUMSNDCHUNKS + 1);

//
// open the data file
//
    strcpy(fname,afilename);
    strcat(fname,audioext);

    audiohandle = plat_fopen(fname);
    if (audiohandle == -1)
        CA_CannotOpen(fname);
}

//==========================================================================


/*
======================
=
= CA_Startup
=
= Open all files and load in headers
=
======================
*/

void CA_Startup (void)
{
#ifdef PROFILE
    unlink ("PROFILE.TXT");
    profilehandle = open("PROFILE.TXT", O_CREAT | O_WRONLY | O_TEXT);
#endif

    CAL_SetupMapFile ();
    CAL_SetupGrFile ();
    CAL_SetupAudioFile ();

    mapon = -1;
}

//==========================================================================


/*
======================
=
= CA_Shutdown
=
= Closes all files
=
======================
*/

void CA_Shutdown (void)
{
    int i,start = STARTPCSOUNDS;

    if(maphandle != -1)
        plat_fclose(maphandle);
    if(grhandle != -1)
        plat_fclose(grhandle);
    if(audiohandle != -1)
        plat_fclose(audiohandle);

    for(i=0; i<NUMCHUNKS; i++)
        UNCACHEGRCHUNK(i);
    free(pictable);

    switch(oldsoundmode)
    {
        case sdm_Off:
            return;
        case sdm_PC:
            start = STARTPCSOUNDS;
            break;
        case sdm_AdLib:
            start = STARTADLIBSOUNDS;
            break;
    }

    for(i=0; i<NUMSOUNDS; i++,start++)
        UNCACHEAUDIOCHUNK(start);
}

//===========================================================================

/*
======================
=
= CA_CacheAudioChunk
=
======================
*/

// Read audio data at file offset `pos` from AUDIOT or the asset pack.
static int32_t CAL_ReadAudio (int32_t pos, void *dest, int32_t size)
{
    if (pakaudio)
    {
        memcpy(dest, pakaudio + pos, size);
        return size;
    }
    plat_fseek(audiohandle, pos);
    return plat_fread(audiohandle, dest, size);
}

int32_t CA_CacheAudioChunk (int chunk)
{
    int32_t pos = audiostarts[chunk];
    int32_t size = audiostarts[chunk+1]-pos;

    if (audiosegs[chunk])
        return size;                        // already in memory

    if (pakaudio && !(chunk >= STARTPCSOUNDS && chunk < STARTADLIBSOUNDS))
    {
        audiosegs[chunk] = (byte *) pakaudio + pos;     // used in place
        return size;
    }

    audiosegs[chunk]=(byte *) malloc(size);
    CHECKMALLOCRESULT(audiosegs[chunk]);

    if (CAL_ReadAudio(pos,audiosegs[chunk],size) < 0)
    {
        free(audiosegs[chunk]);
        audiosegs[chunk] = NULL;
        return 0;
    }

    // PC speaker sounds: the SoundCommon header is read natively.
    // (Music chunks stay little-endian until the music player, step 14.)
    if (chunk >= STARTPCSOUNDS && chunk < STARTADLIBSOUNDS && size >= ORIG_SOUNDCOMMON_SIZE)
    {
        SoundCommon *sc = (SoundCommon *) (void *) audiosegs[chunk];
        sc->length = LE32(sc->length);
        sc->priority = LE16(sc->priority);
    }

    return size;
}

void CA_CacheAdlibSoundChunk (int chunk)
{
    int32_t pos = audiostarts[chunk];
    int32_t size = audiostarts[chunk+1]-pos;

    if (audiosegs[chunk])
        return;                        // already in memory

    if (CAL_ReadAudio(pos, bufferseg, ORIG_ADLIBSOUND_SIZE - 1) < 0) // without data[1]
    {
        return;
    }

    audiosegs[chunk] = (byte *) malloc(size + sizeof(AdLibSound) - ORIG_ADLIBSOUND_SIZE);
    CHECKMALLOCRESULT(audiosegs[chunk]);
    void *p = audiosegs[chunk];
    AdLibSound *sound = (AdLibSound *) p;

    byte *ptr = (byte *) bufferseg;
    sound->common.length = READLONGWORD(ptr);
    sound->common.priority = READWORD(ptr);
    sound->inst.mChar = *ptr++;
    sound->inst.cChar = *ptr++;
    sound->inst.mScale = *ptr++;
    sound->inst.cScale = *ptr++;
    sound->inst.mAttack = *ptr++;
    sound->inst.cAttack = *ptr++;
    sound->inst.mSus = *ptr++;
    sound->inst.cSus = *ptr++;
    sound->inst.mWave = *ptr++;
    sound->inst.cWave = *ptr++;
    sound->inst.nConn = *ptr++;
    sound->inst.voice = *ptr++;
    sound->inst.mode = *ptr++;
    sound->inst.unused[0] = *ptr++;
    sound->inst.unused[1] = *ptr++;
    sound->inst.unused[2] = *ptr++;
    sound->block = *ptr++;

    if (CAL_ReadAudio(pos + ORIG_ADLIBSOUND_SIZE - 1, sound->data, size - ORIG_ADLIBSOUND_SIZE + 1) < 0) // + 1 because of byte data[1]
    {
        free(audiosegs[chunk]);
        audiosegs[chunk] = NULL;
        return;
    }

    audiosegs[chunk]=(byte *) sound;
}

//===========================================================================

/*
======================
=
= CA_LoadAllSounds
=
= Purges all sounds, then loads all new ones (mode switch)
=
======================
*/

void CA_LoadAllSounds (void)
{
    unsigned start = STARTPCSOUNDS,i;

    switch (oldsoundmode)
    {
        case sdm_Off:
            goto cachein;
        case sdm_PC:
            start = STARTPCSOUNDS;
            break;
        case sdm_AdLib:
            start = STARTADLIBSOUNDS;
            break;
    }

    for (i=0;i<NUMSOUNDS;i++,start++)
        UNCACHEAUDIOCHUNK(start);

cachein:

    oldsoundmode = SoundMode;

    switch (SoundMode)
    {
        case sdm_Off:
            start = STARTADLIBSOUNDS;   // needed for priorities...
            break;
        case sdm_PC:
            start = STARTPCSOUNDS;
            break;
        case sdm_AdLib:
            start = STARTADLIBSOUNDS;
            break;
    }

    if(start == STARTADLIBSOUNDS)
    {
        for (i=0;i<NUMSOUNDS;i++,start++)
            CA_CacheAdlibSoundChunk(start);
    }
    else
    {
        for (i=0;i<NUMSOUNDS;i++,start++)
            CA_CacheAudioChunk(start);
    }
}

//===========================================================================


/*
======================
=
= CAL_ExpandGrChunk
=
= Does whatever is needed with a pointer to a compressed chunk
=
======================
*/

void CAL_ExpandGrChunk (int chunk, int32_t *source)
{
    int32_t    expanded;

    if (chunk >= STARTTILE8 && chunk < STARTEXTERNS)
    {
        //
        // expanded sizes of tile8/16/32 are implicit
        //

#define BLOCK           64
#define MASKBLOCK       128

        if (chunk<STARTTILE8M)          // tile 8s are all in one chunk!
            expanded = BLOCK*NUMTILE8;
        else if (chunk<STARTTILE16)
            expanded = MASKBLOCK*NUMTILE8M;
        else if (chunk<STARTTILE16M)    // all other tiles are one/chunk
            expanded = BLOCK*4;
        else if (chunk<STARTTILE32)
            expanded = MASKBLOCK*4;
        else if (chunk<STARTTILE32M)
            expanded = BLOCK*16;
        else
            expanded = MASKBLOCK*16;
    }
    else
    {
        //
        // everything else has an explicit size longword
        //
        expanded = LE32(*source);
        source++;
    }

    //
    // allocate final space, decompress it, and free bigbuffer
    // Sprites need to have shifts made and various other junk
    //
    grsegs[chunk]=(byte *) malloc(expanded);
    CHECKMALLOCRESULT(grsegs[chunk]);
    ASSERT_ALIGNED(grsegs[chunk], 4);
    CAL_HuffExpand((byte *) source, grsegs[chunk], expanded, grhuffman);

    if (chunk >= STARTFONT && chunk < STARTFONT + NUMFONT)
    {
        fontstruct *font = (fontstruct *) (void *) grsegs[chunk];
        LE16_array(&font->height, 1 + 256);     // height, location[256]
    }
}


/*
======================
=
= CA_CacheGrChunk
=
= Makes sure a given chunk is in memory, loadiing it if needed
=
======================
*/

void CA_CacheGrChunk (int chunk)
{
    int32_t pos,compressed;
    int32_t *source;
    int  next;

    if (grsegs[chunk])
        return;                             // already in memory

    if (pak_data)
    {
        const uint8_t *data = pak_grchunk(chunk, NULL);
        if (!data)
            return;                         // sparse chunk
        grsegs[chunk] = (byte *) data;      // used in place, read-only
        return;
    }

//
// load the chunk into a buffer, either the miscbuffer if it fits, or allocate
// a larger buffer
//
    pos = GRFILEPOS(chunk);
    if (pos<0)                              // $FFFFFFFF start is a sparse tile
        return;

    next = chunk +1;
    while (GRFILEPOS(next) == -1)           // skip past any sparse tiles
        next++;

    compressed = GRFILEPOS(next)-pos;

    plat_fseek(grhandle,pos);

    if (compressed<=BUFFERSIZE)
    {
        if (plat_fread(grhandle,bufferseg,compressed) < 0)
        {
            return;
        }
        source = bufferseg;
    }
    else
    {
        source = (int32_t *) malloc(compressed);
        CHECKMALLOCRESULT(source);
        if (plat_fread(grhandle,source,compressed) < 0)
        {
            free(source);
            return;
        }
    }

    CAL_ExpandGrChunk (chunk,source);

    if (compressed>BUFFERSIZE)
        free(source);
}



//==========================================================================

/*
======================
=
= CA_CacheScreen
=
= Decompresses a chunk from disk straight onto the screen
=
======================
*/

void CA_CacheScreen (int chunk)
{
    int32_t    pos,compressed,expanded;
    memptr  bigbufferseg;
    int32_t    *source;
    int             next;
    byte *pic, *vbuf;
    int x, y, scx, scy;
    unsigned i, j;

    if (pak_data)
    {
        uint32_t size;
        const uint8_t *data = pak_grchunk(chunk, &size);
        if (!data || size < 64000)
            Quit("CA_CacheScreen: chunk %i missing from asset pack", chunk);
        // wolf3d-jag: drawn straight from the pack (no copy)
        vbuf = VL_LockSurface(curSurface);
        if(vbuf != NULL)
        {
            VL_PlanarToLinear(data, 320, 200, vbuf, curPitch);
            VL_UnlockSurface(curSurface);
        }
        return;
    }

//
// load the chunk into a buffer
//
    pos = GRFILEPOS(chunk);
    next = chunk +1;
    while (GRFILEPOS(next) == -1)           // skip past any sparse tiles
        next++;
    compressed = GRFILEPOS(next)-pos;

    plat_fseek(grhandle,pos);

    bigbufferseg=malloc(compressed);
    CHECKMALLOCRESULT(bigbufferseg);
    if (plat_fread(grhandle,bigbufferseg,compressed) < 0)
    {
        free(bigbufferseg);
        return;
    }
    source = (int32_t *) bigbufferseg;

    expanded = LE32(*source);
    source++;

//
// allocate final space, decompress it, and free bigbuffer
// Sprites need to have shifts made and various other junk
//
    pic = (byte *) malloc(64000);
    CHECKMALLOCRESULT(pic);
    CAL_HuffExpand((byte *) source, pic, expanded, grhuffman);
    free(bigbufferseg);

    vbuf = VL_LockSurface(curSurface);
    if(vbuf != NULL && scaleFactor == 1)
    {
        VL_PlanarToLinear(pic, 320, 200, vbuf, curPitch);
        VL_UnlockSurface(curSurface);
    }
    else if(vbuf != NULL)
    {
        for(y = 0, scy = 0; y < 200; y++, scy += scaleFactor)
        {
            for(x = 0, scx = 0; x < 320; x++, scx += scaleFactor)
            {
                byte col = pic[(y * 80 + (x >> 2)) + (x & 3) * 80 * 200];
                for(i = 0; i < scaleFactor; i++)
                    for(j = 0; j < scaleFactor; j++)
                        vbuf[(scy + i) * curPitch + scx + j] = col;
            }
        }
        VL_UnlockSurface(curSurface);
    }
    free(pic);
}

//==========================================================================

/*
======================
=
= CA_CacheMap
=
= WOLF: This is specialized for a 64*64 map size
=
======================
*/

void CA_CacheMap (int mapnum)
{
    int32_t   pos,compressed;
    int       plane;
    word     *dest;
    memptr    bigbufferseg = NULL;
    unsigned  size;
    word     *source;
#ifdef CARMACIZED
    word     *buffer2seg;
    int32_t   expanded;
#endif

    mapon = mapnum;

//
// load the planes into the allready allocated buffers
//
    size = maparea*2;

    for (plane = 0; plane<MAPPLANES; plane++)
    {
        pos = mapheaderseg[mapnum]->planestart[plane];
        compressed = mapheaderseg[mapnum]->planelength[plane];

        dest = mapsegs[plane];

        if (pakmaps)
        {
            // plane data straight from the pack (as in the file)
            source = (word *) (void *) (pakmaps + pos);
            ASSERT_ALIGNED(source, 2);
            bigbufferseg = NULL;
            goto expand;
        }

        plat_fseek(maphandle,pos);
        if (compressed<=BUFFERSIZE)
            source = (word *) bufferseg;
        else
        {
            bigbufferseg=malloc(compressed);
            CHECKMALLOCRESULT(bigbufferseg);
            source = (word *) bigbufferseg;
        }

        if (plat_fread(maphandle,source,compressed) < 0)
        {
            if (bigbufferseg)
            {
                free(bigbufferseg);
            }
            return;
        }
expand:
#ifdef CARMACIZED
        //
        // unhuffman, then unRLEW
        // The huffman'd chunk has a two byte expanded length first
        // The resulting RLEW chunk also does, even though it's not really
        // needed
        //
        expanded = LE16(*source);
        source++;
        buffer2seg = (word *) malloc(expanded);
        CHECKMALLOCRESULT(buffer2seg);
        CAL_CarmackExpand((byte *) source, buffer2seg,expanded);
        CA_RLEWexpand(buffer2seg+1,dest,size,RLEWtag);
        free(buffer2seg);

#else
        //
        // unRLEW, skipping expanded length
        //
        CA_RLEWexpand (source+1,dest,size,RLEWtag);
#endif

        if (!pakmaps && compressed>BUFFERSIZE)
            free(bigbufferseg);
    }
}

//===========================================================================

void CA_CannotOpen(const char *string)
{
    char str[30];

    strcpy(str,"Can't open ");
    strcat(str,string);
    strcat(str,"!\n");
    Quit (str);
}
