// wl_menu_console.c: the options menus of the console build (CONSOLE_UI,
// step 15) - the sound and control menus of wl_menu.c without PC devices
// (sound cards, mouse, joystick, key customisation):
//
//   Sound:    Sound Effects, Digitized Sounds, Music (on/off), Volume
//   Controls: Pad Layout (three presets), Always Run, Crosshair, Pad Controls
//             (a help page with every button)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "wl_def.h"

#ifdef CONSOLE_UI

// ---- pad layouts ------------------------------------------------------------
// The pad sends PC keys (src/jag/plat_jag.c): A = Ctrl, B = Space, C = Alt,
// keypad 0 = Shift. A layout chooses which of them fire, open and strafe;
// the menus always take A/B = select, C/Option = back.

typedef struct { ScanCode attack, use, strafe; const char *name; } padlayout_t;

static const padlayout_t padlayouts[] = {
    { sc_Control, sc_Space,   sc_Alt,     "A: Fire   B: Open   C: Strafe" },
    { sc_Space,   sc_Control, sc_Alt,     "A: Open   B: Fire   C: Strafe" },
    { sc_Space,   sc_Alt,     sc_Control, "A: Strafe   B: Fire   C: Open" },
};

int padlayout = 0;

void
SetPadLayout(int layout)
{
    if (layout < 0 || layout >= (int) lengthof(padlayouts))
        layout = 0;
    padlayout = layout;
    buttonscan[bt_attack] = padlayouts[layout].attack;
    buttonscan[bt_use] = padlayouts[layout].use;
    buttonscan[bt_strafe] = padlayouts[layout].strafe;
    buttonscan[bt_run] = sc_LShift;
}

// ---- sound menu --------------------------------------------------------------

enum { SND_FX, SND_DIGI, SND_MUSIC, SND_VOLUME };

static int VolumeMenu(int);

CP_itemtype SndMenu[] = {
    {1, "Sound Effects", 0},
    {1, "Digitized Sounds", 0},
    {1, "Music", 0},
    {1, "Volume", VolumeMenu},
};

#define CSM_Y   80
#define CSM_W   SM_W
#define CSM_H   (4 * 13 + 6)

CP_iteminfo SndItems = { SM_X, CSM_Y, lengthof(SndMenu), 0, 52 };

static void
DrawTitle(const char *title)
{
    WindowX = 0;
    WindowW = 320;
    PrintY = CSM_Y - 30;
    fontnumber = 1;
    SETFONTCOLOR (READHCOLOR, BORDCOLOR);
    US_CPrint (title);
}

void
DrawSoundMenu (void)
{
    int i, on;

    ClearMScreen ();
    DrawStripes (10);
    DrawTitle ("Sound");
    DrawMenuHint ();
    DrawWindow (SM_X - 8, CSM_Y - 3, CSM_W, CSM_H, BKGDCOLOR);
    DrawMenu (&SndItems, &SndMenu[0]);

    for (i = SND_FX; i <= SND_MUSIC; i++)
    {
        switch (i)
        {
            case SND_FX:    on = SoundMode != sdm_Off; break;
            case SND_DIGI:  on = DigiMode != sds_Off; break;
            default:        on = MusicMode != smm_Off; break;
        }
        VWB_DrawPic (SM_X + 24, CSM_Y + i * 13 + 2, on ? C_SELECTEDPIC : C_NOTSELECTEDPIC);
    }

    DrawMenuGun (&SndItems);
    VW_UpdateScreen ();
}

int
CP_Sound (int)
{
    int which;

    DrawSoundMenu ();
    MenuFadeIn ();
    WaitKeyUp ();

    do
    {
        which = HandleMenu (&SndItems, &SndMenu[0], NULL);
        switch (which)
        {
            case SND_FX:
                SD_WaitSoundDone ();
                if (SoundMode != sdm_Off)
                    SD_SetSoundMode (sdm_Off);
                else
                {
                    SD_SetSoundMode (sdm_AdLib);
                    CA_LoadAllSounds ();
                }
                DrawSoundMenu ();
                ShootSnd ();
                break;

            case SND_DIGI:
                SD_SetDigiDevice (DigiMode != sds_Off ? sds_Off : sds_SoundBlaster);
                DrawSoundMenu ();
                ShootSnd ();
                break;

            case SND_MUSIC:
                if (MusicMode != smm_Off)
                {
                    SD_SetMusicMode (smm_Off);
                    DrawSoundMenu ();
                    ShootSnd ();
                }
                else
                {
                    SD_SetMusicMode (smm_AdLib);
                    DrawSoundMenu ();
                    ShootSnd ();
                    StartCPMusic (MENUSONG);
                }
                break;

            case SND_VOLUME:
                DrawSoundMenu ();
                MenuFadeIn ();
                WaitKeyUp ();
                break;
        }
    }
    while (which >= 0);

    MenuFadeOut ();
    return 0;
}

// ---- volume: two sliders (the mouse sensitivity screen's look) --------------

#define VOL_Y   80
#define VOL_GAP (3 * 13)

static void
DrawSlider (int y, int value)
{
    VWB_Bar (60, y, 200, 10, TEXTCOLOR);
    DrawOutline (60, y, 200, 10, 0, HIGHLIGHT);
    DrawOutline (60 + 20 * value, y, 20, 10, 0, READCOLOR);
    VWB_Bar (61 + 20 * value, y + 1, 19, 9, READHCOLOR);
}

static void
DrawVolume (void)
{
    int i;
    static const char *const names[2] = { "Sound Volume", "Music Volume" };

    ClearMScreen ();
    DrawStripes (10);
    DrawWindow (10, VOL_Y, 300, 30 + VOL_GAP, BKGDCOLOR);
    WindowX = 0;
    WindowW = 320;
    for (i = 0; i < 2; i++)
    {
        PrintY = VOL_Y + 2 + i * VOL_GAP;
        SETFONTCOLOR (READCOLOR, BKGDCOLOR);
        US_CPrint (names[i]);
        SETFONTCOLOR (TEXTCOLOR, BKGDCOLOR);
        PrintX = 14;
        PrintY = VOL_Y + 15 + i * VOL_GAP;
        US_Print ("Low");
        PrintX = 269;
        US_Print ("High");
    }
    DrawSlider (VOL_Y + 17, SD_SfxVolume);
    DrawSlider (VOL_Y + 17 + VOL_GAP, SD_MusicVolume);
    VW_UpdateScreen ();
    MenuFadeIn ();
}

static int
VolumeMenu (int)
{
    ControlInfo ci;
    int exit = 0, sel = 0;
    int oldsfx = SD_SfxVolume, oldmusic = SD_MusicVolume;
    int shape = C_CURSOR1PIC;
    int32_t lastBlinkTime = GetTimeCount (), timer = 8;

    DrawVolume ();
    do
    {
        VWB_Bar (30, VOL_Y + 1 + (sel ? 0 : VOL_GAP), 25, 16, BKGDCOLOR);
        if ((int32_t) GetTimeCount () - lastBlinkTime > timer)
        {
            lastBlinkTime = GetTimeCount ();
            shape = shape == C_CURSOR1PIC ? C_CURSOR2PIC : C_CURSOR1PIC;
            timer = shape == C_CURSOR1PIC ? 70 : 8;
        }
        VWB_DrawPic (33, VOL_Y + 1 + sel * VOL_GAP, shape);
        VW_UpdateScreen ();

        plat_delay_ms (5);
        ReadAnyControl (&ci);
        int sfx = SD_SfxVolume, music = SD_MusicVolume;
        int *v = sel ? &music : &sfx;
        switch (ci.dir)
        {
            case dir_North:
            case dir_South:
                sel = ci.dir == dir_South;
                SD_PlaySound (MOVEGUN1SND);
                break;
            case dir_West:
            case dir_East:
                *v += ci.dir == dir_East ? 1 : -1;
                if (*v < 0 || *v > SD_MAXVOLUME)
                    break;
                SD_SetVolumes (sfx, music);
                DrawSlider (VOL_Y + 17, SD_SfxVolume);
                DrawSlider (VOL_Y + 17 + VOL_GAP, SD_MusicVolume);
                VW_UpdateScreen ();
                SD_PlaySound (MOVEGUN1SND);
                TicDelay (20);
                break;
            default:
                break;
        }

        if (ci.button0 || Keyboard[sc_Space] || Keyboard[sc_Enter])
            exit = 1;
        else if (ci.button1 || Keyboard[sc_Escape])
            exit = 2;
    }
    while (!exit);

    if (exit == 2)
    {
        SD_SetVolumes (oldsfx, oldmusic);
        SD_PlaySound (ESCPRESSEDSND);
    }
    else
        SD_PlaySound (SHOOTSND);

    WaitKeyUp ();
    MenuFadeOut ();
    return 0;
}

// ---- control menu ------------------------------------------------------------

enum { CTL_LAYOUT, CTL_ALWAYSRUN, CTL_CROSSHAIR, CTL_HELP };

static int PadHelp(int);

CP_itemtype CtlMenu[] = {
    {1, "Pad Layout", 0},
    {1, "Always Run", 0},
    {1, "Crosshair", 0},
    {1, "Pad Controls", PadHelp},
};

// the help page: every pad button in the game
static int
PadHelp (int)
{
    static const char *const lines[][2] = {
        { "D-pad",          "move and turn" },
        { NULL,             NULL },            // the layout's A/B/C
        { "0 (hold)",       "run" },
        { "1  2",           "knife, pistol" },
        { "3  4",           "machine gun, gatling" },
        { "Option",         "menu" },
        { "Pause",          "pause" },
    };
    int i;

    ClearMScreen ();
    DrawStripes (10);
    VWB_DrawPic (80, 0, C_CONTROLPIC);
    DrawWindow (16, 56, 288, (int) lengthof(lines) * 13 + 18, BKGDCOLOR);
    fontnumber = 1;
    for (i = 0; i < (int) lengthof(lines); i++)
    {
        PrintY = 64 + i * 13;
        if (!lines[i][0])
        {
            WindowX = 16;
            WindowW = 288;
            SETFONTCOLOR (READHCOLOR, BKGDCOLOR);
            US_CPrint (padlayouts[padlayout].name);
            continue;
        }
        SETFONTCOLOR (READCOLOR, BKGDCOLOR);
        PrintX = 26;
        US_Print (lines[i][0]);
        SETFONTCOLOR (TEXTCOLOR, BKGDCOLOR);
        PrintX = 112;
        PrintY = 64 + i * 13;
        US_Print (lines[i][1]);
    }
    DrawMenuHint ();
    VW_UpdateScreen ();
    MenuFadeIn ();
    IN_ClearKeysDown ();
    IN_Ack ();
    MenuFadeOut ();
    return 0;
}

CP_iteminfo CtlItems = { CTL_X, CTL_Y, lengthof(CtlMenu), 0, 56 };

void
DrawCtlScreen (void)
{
    int x, y;

    ClearMScreen ();
    DrawStripes (10);
    VWB_DrawPic (80, 0, C_CONTROLPIC);
    DrawMenuHint ();
    DrawWindow (CTL_X - 8, CTL_Y - 5, CTL_W, 4 * 13 + 10, BKGDCOLOR);
    WindowX = 0;
    WindowW = 320;
    DrawMenu (&CtlItems, CtlMenu);

    x = CTL_X + CtlItems.indent - 24;
    SETFONTCOLOR (READHCOLOR, BORDCOLOR);
    WindowX = 0;
    WindowW = 320;
    PrintY = CTL_Y + 4 * 13 + 14;
    US_CPrint (padlayouts[padlayout].name);

    y = CTL_Y + 3 + CTL_ALWAYSRUN * 13;
    VWB_DrawPic (x, y, always_run ? C_SELECTEDPIC : C_NOTSELECTEDPIC);
    y = CTL_Y + 3 + CTL_CROSSHAIR * 13;
    VWB_DrawPic (x, y, crosshair ? C_SELECTEDPIC : C_NOTSELECTEDPIC);

    DrawMenuGun (&CtlItems);
    VW_UpdateScreen ();
}

int
CP_Control (int)
{
    int which;

    DrawCtlScreen ();
    MenuFadeIn ();
    WaitKeyUp ();

    do
    {
        which = HandleMenu (&CtlItems, CtlMenu, NULL);
        switch (which)
        {
            case CTL_LAYOUT:
                SetPadLayout ((padlayout + 1) % (int) lengthof(padlayouts));
                break;
            case CTL_ALWAYSRUN:
                always_run ^= 1;
                break;
            case CTL_CROSSHAIR:
                crosshair ^= 1;
                break;
            case CTL_HELP:
                DrawCtlScreen ();
                MenuFadeIn ();
                WaitKeyUp ();
                continue;
            default:
                continue;
        }
        DrawCtlScreen ();
        ShootSnd ();
    }
    while (which >= 0);

    MenuFadeOut ();
    return 0;
}

#endif // CONSOLE_UI
