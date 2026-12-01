/* gfxinfo: print the chunk layout constants of the game variant selected in
 * src/version.h as JSON, for tools/mkpak/mkpak.py. Built and run on the host.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdio.h>
#include "wl_def.h"

int main(void)
{
#define P(name) printf("  \"%s\": %ld,\n", #name, (long)(name))
    printf("{\n");
    P(NUMCHUNKS); P(STRUCTPIC); P(STARTFONT); P(NUMFONT); P(STARTPICS);
    P(NUMPICS); P(STARTTILE8); P(NUMTILE8); P(STARTTILE8M); P(STARTTILE16);
    P(STARTTILE16M); P(STARTTILE32); P(STARTTILE32M); P(STARTEXTERNS);
    P(NUMMAPS); P(MAPPLANES); P(NUMSNDCHUNKS); P(STARTPCSOUNDS);
    P(STARTADLIBSOUNDS); P(STARTDIGISOUNDS); P(STARTMUSIC);
    printf("  \"sizeof_maptype\": %d,\n", (int)sizeof(maptype));
#if defined(SPEAR)
    printf("  \"variant\": \"sod\"\n");
#elif defined(UPLOAD)
    printf("  \"variant\": \"wl1\"\n");
#else
    printf("  \"variant\": \"wl6\"\n");
#endif
    printf("}\n");
    return 0;
}
