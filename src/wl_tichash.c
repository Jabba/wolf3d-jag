// wl_tichash: per-frame checksum of the game-logic state during demo
// playback. Used to check that the port keeps demos in sync (host vs.
// big-endian vs. Jaguar). Only values are hashed, never raw memory, so the
// result does not depend on byte order, struct padding or pointer values.
//
// Host: set WOLF_TICLOG=<file> to write one line per frame and to quit after
// the fourth demo.
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include <stdio.h>
#include <stdlib.h>
#include "wl_def.h"

extern int rndindex;

static FILE    *ticlog;
static int      ticverbose;     // WOLF_TICLOG_VERBOSE=1: hash per section, 2: + actor fields
static uint32_t tichash;
static int      demoframe;
static int      tichash_enabled = -1;

// h * 16777619 (the FNV prime, 2^24 + 403) with shifts and adds: the 68000
// has no 32-bit multiply, and a library call per byte made the Jaguar demo
// test take hours. The result is the same as the multiplication.
static inline uint32_t fnv_mul(uint32_t h)
{
    // successive small shifts (the 68000 shifts by n in 8 + 2n cycles)
    uint32_t t = h << 1, r = h + t;     // h + 2h
    t <<= 3; r += t;                    // + 16h
    t <<= 3; r += t;                    // + 128h
    t <<= 1; r += t;                    // + 256h
    return r + (uint32_t) ((uint16_t) t << 16);    // + (256h << 16) = 2^24 h
}

static inline void H(int32_t v)
{
    // FNV-1a over the four bytes of the value, least significant first
    uint32_t u = (uint32_t)v, h = tichash;
    h = fnv_mul(h ^ (u & 0xff));
    h = fnv_mul(h ^ ((u >> 8) & 0xff));
    h = fnv_mul(h ^ ((u >> 16) & 0xff));
    h = fnv_mul(h ^ (u >> 24));
    tichash = h;
}

#ifdef JAG_DEMOTEST
// Jaguar demo test ROM: compare with the reference hashes compiled in
// (generated from tests/demo-hashes-wl1.txt) instead of writing a file.
extern const uint32_t demoref[], demoref_view[];
extern const uint32_t demoref_start[4], demoref_frames[4];
static int curdemo;
static uint32_t mismatches[4], firstbad[4], viewbad[4], firstviewbad[4];
#endif

int TicHash_Enabled(void)
{
#ifdef JAG_DEMOTEST
    return 1;
#endif
    if (tichash_enabled < 0)
    {
        const char *path = getenv("WOLF_TICLOG");
        tichash_enabled = path && *path;
        ticverbose = getenv("WOLF_TICLOG_VERBOSE") ? atoi(getenv("WOLF_TICLOG_VERBOSE")) : 0;
        if (tichash_enabled)
        {
            ticlog = fopen(path, "w");
            if (!ticlog)
                Quit("Cannot open WOLF_TICLOG file");
        }
    }
    return tichash_enabled;
}

void TicHash_StartDemo(int demonumber)
{
    if (!TicHash_Enabled())
        return;
    demoframe = 0;
#ifdef JAG_DEMOTEST
    curdemo = demonumber & 3;
    firstbad[curdemo] = firstviewbad[curdemo] = 0xffffffff;
    return;
#endif
    fprintf(ticlog, "demo %d\n", demonumber);
}

void TicHash_Frame(void)
{
    if (!TicHash_Enabled() || !demoplayback)
        return;

    uint32_t part[6];
    int np = 0;
#define SECTION() do { part[np++] = tichash; tichash = 2166136261u; } while (0)

    tichash = 2166136261u;

    H(tics);
    H(rndindex);
    SECTION();

    H(gamestate.difficulty); H(gamestate.mapon); H(gamestate.score);
    H(gamestate.nextextra); H(gamestate.lives); H(gamestate.health);
    H(gamestate.ammo); H(gamestate.keys); H(gamestate.bestweapon);
    H(gamestate.weapon); H(gamestate.chosenweapon); H(gamestate.faceframe);
    H(gamestate.attackframe); H(gamestate.attackcount);
    H(gamestate.weaponframe); H(gamestate.episode);
    H(gamestate.secretcount); H(gamestate.treasurecount);
    H(gamestate.killcount); H(gamestate.TimeCount);
    SECTION();

    for (objtype *o = player; o; o = o->next)
    {
        H(o->active); H(o->ticcount); H(o->obclass);
        H(o->state ? (int32_t)(o->state - states) : -1);
        H((int32_t)o->flags); H(o->distance); H(o->dir);
        H(o->x); H(o->y); H(o->tilex); H(o->tiley); H(o->areanumber);
        H(o->angle); H(o->hitpoints); H(o->speed);
        H(o->temp1); H(o->temp2); H(o->hidden);
    }
    SECTION();

    for (statobj_t *s = statobjlist; s != laststatobj; s++)
    {
        H(s->tilex); H(s->tiley); H(s->shapenum);
        H((int32_t)s->flags); H(s->itemnumber);
    }
    SECTION();

    for (doorobj_t *d = doorobjlist; d != lastdoorobj; d++)
    {
        H(d->action); H(d->ticcount); H(d->lock);
        H(doorposition[d - doorobjlist]);
    }
    SECTION();

    H(pwallstate); H(pwallpos); H(pwallx); H(pwally); H(pwalldir);
    SECTION();
#undef SECTION

    // final hash over the section hashes
    tichash = 2166136261u;
    for (int i = 0; i < np; i++)
        H((int32_t)part[i]);

    // the rendered screen of this frame (3D view, status bar, overlays):
    // checks that renderers on other targets (Jaguar GPU) draw the same
    uint32_t viewhash = 2166136261u;
#ifdef JAG_DEMOTEST
    // on the Jaguar the image is checked on every 32nd frame (hashing 64000
    // bytes on the 68000 takes far longer than the frame); the game state
    // above on every frame
    int checkview = (demoframe & 31) == 0;
    if (checkview)
#endif
    {
        // (locking also gives the screen the newest 3D view, see plat.h)
        const byte *p = VL_LockSurface(screenBuffer);
        for (int i = 0; i < screenWidth * screenHeight; i++)
            viewhash = fnv_mul(viewhash ^ p[i]);
    }

#ifdef JAG_DEMOTEST
    if ((uint32_t) demoframe >= demoref_frames[curdemo]
        || demoref[demoref_start[curdemo] + demoframe] != tichash)
    {
        if (!mismatches[curdemo]++)
            firstbad[curdemo] = demoframe;
    }
    if (checkview && (uint32_t) demoframe < demoref_frames[curdemo]
        && demoref_view[demoref_start[curdemo] + demoframe] != viewhash)
    {
        if (!viewbad[curdemo]++)
            firstviewbad[curdemo] = demoframe;
    }
    demoframe++;
    return;
#endif
    if (ticverbose)
        fprintf(ticlog, "%d %08x rnd/tics %08x game %08x actors %08x statics %08x doors %08x pwall %08x rnd=%d\n",
                demoframe++, (unsigned)tichash, (unsigned)part[0], (unsigned)part[1],
                (unsigned)part[2], (unsigned)part[3], (unsigned)part[4], (unsigned)part[5],
                rndindex);
    else
        fprintf(ticlog, "%d %08x %08x\n", demoframe++, (unsigned)tichash, (unsigned)viewhash);

    if (ticverbose >= 2)
    {
        for (objtype *o = player; o; o = o->next)
            fprintf(ticlog, "  obj %d act %d tc %d cls %d st %d fl %x dist %d dir %d "
                    "x %d y %d t %d,%d area %d ang %d hp %d spd %d tmp %d,%d,%d\n",
                    (int)(o - objlist), o->active, o->ticcount, o->obclass,
                    o->state ? (int)(o->state - states) : -1, (unsigned)o->flags,
                    o->distance, o->dir, o->x, o->y, o->tilex, o->tiley,
                    o->areanumber, o->angle, o->hitpoints, o->speed,
                    o->temp1, o->temp2, o->hidden);
    }
}

void TicHash_EndDemo(int demonumber)
{
    if (!TicHash_Enabled())
        return;
#ifdef JAG_DEMOTEST
    {
        static char report[400];
        static int len;
        int d = demonumber & 3;
        if ((uint32_t) demoframe != demoref_frames[d] && !mismatches[d])
        {
            mismatches[d]++;
            firstbad[d] = demoframe;
        }
        len += snprintf(report + len, sizeof(report) - len,
                        "DEMO %d: %d FRAMES, %s", d, demoframe,
                        mismatches[d] ? "MISMATCH" : "OK\n");
        if (mismatches[d])
            len += snprintf(report + len, sizeof(report) - len,
                            " (%lu BAD, FIRST AT %lu)\n",
                            (unsigned long) mismatches[d], (unsigned long) firstbad[d]);
        len += snprintf(report + len, sizeof(report) - len,
                        "  PIXELS: %s", viewbad[d] ? "DIFFER" : "OK\n");
        if (viewbad[d])
            len += snprintf(report + len, sizeof(report) - len,
                            " (%lu FRAMES, FIRST AT %lu)\n",
                            (unsigned long) viewbad[d], (unsigned long) firstviewbad[d]);
        if (d == 3)
        {
            int allok = !mismatches[0] && !mismatches[1] && !mismatches[2] && !mismatches[3]
                     && !viewbad[0] && !viewbad[1] && !viewbad[2] && !viewbad[3];
            len += snprintf(report + len, sizeof(report) - len,
                            "\nDEMO TEST %s\n", allok ? "PASSED" : "FAILED");
            plat_demotest_report(report);       // does not return
        }
        return;
    }
#endif
    fprintf(ticlog, "end %d frames %d playstate %d\n",
            demonumber, demoframe, (int)playstate);
    fflush(ticlog);
    if (demonumber == 3)
    {
        fclose(ticlog);
        ticlog = NULL;
        Quit(NULL);
    }
}
