#include "wl_def.h"

int ChunksInFile;
int PMSpriteStart;
int PMSoundStart;

bool PMSoundInfoPagePadded = false;

// holds the whole VSWAP
uint32_t *PMPageData;
size_t PMPageDataSize;

// ChunksInFile+1 pointers to page starts.
// The last pointer points one byte after the last page.
uint8_t **PMPages;

// Pages straight from the asset pack: the pack holds the same memory image
// that the file loader below builds (see tools/mkpak/mkpak.py).
static void PM_StartupPak(void)
{
    const uint8_t *vswap = pak_section("VSWAP", NULL);
    if (!vswap)
        Quit("Asset pack has no VSWAP section");

    ChunksInFile = pak_u32(vswap);
    PMSpriteStart = pak_u32(vswap + 4);
    PMSoundStart = pak_u32(vswap + 8);
    PMSoundInfoPagePadded = pak_u32(vswap + 12) != 0;

    const uint8_t *offs = vswap + 16;
    const uint8_t *data = vswap + ((16 + 4 * (ChunksInFile + 1) + 7) & ~7u);

    PMPageData = NULL;
    PMPages = (uint8_t **) malloc((ChunksInFile + 1) * sizeof(uint8_t *));
    CHECKMALLOCRESULT(PMPages);
    for (int i = 0; i <= ChunksInFile; i++)
        PMPages[i] = (uint8_t *) data + pak_u32(offs + 4 * i);

#ifdef JAGUAR
    // Wall textures are read for every wall column: copy them from cartridge
    // ROM to (faster) DRAM. Sprites and sounds stay in ROM.
    uint32_t wallbytes = (uint32_t) (PMPages[PMSpriteStart] - PMPages[0]);
    PMPageData = (uint32_t *) malloc(wallbytes);
    if (PMPageData)
    {
        memcpy(PMPageData, PMPages[0], wallbytes);
        uint8_t *base = PMPages[0];
        for (int i = 0; i < PMSpriteStart; i++)
            PMPages[i] = (uint8_t *) PMPageData + (PMPages[i] - base);
    }
#endif
}

void PM_Startup()
{
    if (pak_data)
    {
        PM_StartupPak();
        return;
    }

    char fname[13] = "vswap.";
    strcat(fname,extension);

    int file = plat_fopen(fname);
    if(file < 0)
        CA_CannotOpen(fname);

    word header[3];
    if (plat_fread(file, header, sizeof(header)) <= 0)
    {
        plat_fclose(file);
        return;
    }
    ChunksInFile = LE16(header[0]);
    PMSpriteStart = LE16(header[1]);
    PMSoundStart = LE16(header[2]);

    uint32_t* pageOffsets = (uint32_t *) malloc((ChunksInFile + 1) * sizeof(int32_t));
    CHECKMALLOCRESULT(pageOffsets);
    if (plat_fread(file, pageOffsets, sizeof(uint32_t) * ChunksInFile) <= 0)
    {
        free(pageOffsets);
        plat_fclose(file);
        return;
    }
    LE32_array(pageOffsets, ChunksInFile);

    word *pageLengths = (word *) malloc(ChunksInFile * sizeof(word));
    CHECKMALLOCRESULT(pageLengths);
    if (plat_fread(file, pageLengths, sizeof(word) * ChunksInFile) <= 0)
    {
        free(pageLengths);
        free(pageOffsets);
        plat_fclose(file);
        return;
    }
    LE16_array(pageLengths, ChunksInFile);

    long fileSize = plat_fsize(file);
    size_t pageDataSize = fileSize - pageOffsets[0];
    if(pageDataSize > (size_t) -1)
        Quit("The page file \"%s\" is too large!", fname);

    pageOffsets[ChunksInFile] = fileSize;

    uint32_t dataStart = pageOffsets[0];
    int i;

    // Check that all pageOffsets are valid
    for(i = 0; i < ChunksInFile; i++)
    {
        if(!pageOffsets[i]) continue;   // sparse page
        if(pageOffsets[i] < dataStart || pageOffsets[i] >= (size_t) fileSize)
            Quit("Illegal page offset for page %i: %u (filesize: %u)",
                    i, pageOffsets[i], fileSize);
    }

    // Calculate total amount of padding needed for sprites and sound info page
    int alignPadding = 0;
    for(i = PMSpriteStart; i < PMSoundStart; i++)
    {
        if(!pageOffsets[i]) continue;   // sparse page
        uint32_t offs = pageOffsets[i] - dataStart + alignPadding;
        if(offs & 1)
            alignPadding++;
    }

    if((pageOffsets[ChunksInFile - 1] - dataStart + alignPadding) & 1)
        alignPadding++;

    PMPageDataSize = (size_t) pageDataSize + alignPadding;
    PMPageData = (uint32_t *) malloc(PMPageDataSize);
    CHECKMALLOCRESULT(PMPageData);

    PMPages = (uint8_t **) malloc((ChunksInFile + 1) * sizeof(uint8_t *));
    CHECKMALLOCRESULT(PMPages);

    // Load pages and initialize PMPages pointers
    uint8_t *ptr = (uint8_t *) PMPageData;
    for(i = 0; i < ChunksInFile; i++)
    {
        if((i >= PMSpriteStart && i < PMSoundStart) || i == ChunksInFile - 1)
        {
            size_t offs = ptr - (uint8_t *) PMPageData;

            // pad with zeros to make it 2-byte aligned
            if(offs & 1)
            {
                *ptr++ = 0;
                if(i == ChunksInFile - 1) PMSoundInfoPagePadded = true;
            }
        }

        PMPages[i] = ptr;

        if(!pageOffsets[i])
            continue;               // sparse page

        // Use specified page length, when next page is sparse page.
        // Otherwise, calculate size from the offset difference between this and the next page.
        uint32_t size;
        if(!pageOffsets[i + 1]) size = pageLengths[i];
        else size = pageOffsets[i + 1] - pageOffsets[i];

        plat_fseek(file, pageOffsets[i]);
        if (plat_fread(file, ptr, size) <= 0)
        {
            free(pageLengths);
            free(pageOffsets);
            plat_fclose(file);
            return;
        }
        ptr += size;
    }

    // last page points after page buffer
    PMPages[ChunksInFile] = ptr;

    // Convert the word fields the code reads natively: sprite headers
    // (leftpix, rightpix, dataofs[]) and the digitized sound info page.
    // Sprite posts stay little-endian (read with READWORD).
#if WOLF_BIG_ENDIAN
    for(i = PMSpriteStart; i < PMSoundStart; i++)
    {
        if(PMPages[i + 1] - PMPages[i] < 4)
            continue;               // sparse page
        t_compshape *shape = (t_compshape *) (void *) PMPages[i];
        LE16_array(shape, 2);
        if(shape->rightpix >= shape->leftpix && shape->rightpix - shape->leftpix < 64)
            LE16_array(shape->dataofs, shape->rightpix - shape->leftpix + 1);
    }
    LE16_array(PMPages[ChunksInFile - 1],
               (PMPages[ChunksInFile] - PMPages[ChunksInFile - 1]) / 2);
#endif

    free(pageLengths);
    free(pageOffsets);
    plat_fclose(file);
}

void PM_Shutdown()
{
    free(PMPages);
    free(PMPageData);
}
