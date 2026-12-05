/* plat_sdl.c: SDL2 platform backend for Linux (see plat.h).
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include <SDL.h>
#include <stdio.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>

#include "../plat.h"
#include "plat_host.h"

#define W PLAT_SCREENWIDTH
#define H PLAT_SCREENHEIGHT

static SDL_Window   *window;
static SDL_Renderer *renderer;
static SDL_Texture  *texture;
static uint32_t      rgbpal[256];
static uint32_t      rgbbuf[W * H];
static Uint32        start_ms;

/* ---- lifecycle --------------------------------------------------------- */

static void audio_init(void);

void plat_init(void)
{
    static char nvpath[512];
    const char *home = getenv("HOME");
    if (home && *home)
    {
        snprintf(nvpath, sizeof(nvpath), "%s/.wolf3d-jag", home);
        mkdir(nvpath, 0755);
        snprintf(nvpath, sizeof(nvpath), "%s/.wolf3d-jag/nvram.bin", home);
        host_nvram_default = nvpath;
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER) < 0)
    {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        exit(1);
    }

    int scale = host_opt_scale > 0 ? host_opt_scale : 3;
    /* 320x200 shown at 4:3 like on a VGA monitor: 200 lines -> 240 */
    window = SDL_CreateWindow("Wolfenstein 3D",
                              SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                              W * scale, H * 6 / 5 * scale,
                              SDL_WINDOW_RESIZABLE |
                              (host_opt_fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    if (!window)
    {
        fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        exit(1);
    }
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_PRESENTVSYNC);
    if (!renderer)
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    if (!renderer)
    {
        fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError());
        exit(1);
    }
    SDL_RenderSetLogicalSize(renderer, W, H * 6 / 5);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                SDL_TEXTUREACCESS_STREAMING, W, H);
    if (!texture)
    {
        fprintf(stderr, "SDL_CreateTexture: %s\n", SDL_GetError());
        exit(1);
    }

    audio_init();
    start_ms = SDL_GetTicks();
}

void plat_early_init(void) {}

uint32_t plat_free_ram(void) { return 0; }

void plat_demotest_report(const char *text)
{
    fputs(text, stdout);
    exit(0);
}

void plat_exit(int code, const char *msg)
{
    if (msg && *msg)
        puts(msg);
    exit(code);
}

void plat_shutdown(void)
{
    SDL_CloseAudio();
    SDL_Quit();
}

void plat_debug_print(const char *s)
{
    fputs(s, stderr);
}

/* ---- video ------------------------------------------------------------- */

void plat_set_palette(const wlcolor_t *pal)
{
    for (int i = 0; i < 256; i++)
        rgbpal[i] = 0xff000000u | (uint32_t)pal[i].r << 16
                  | (uint32_t)pal[i].g << 8 | pal[i].b;
}

static uint8_t shown[W * H];

uint8_t *plat_view_begin(const uint8_t *screen, int x, int y, int w, int h)
{
    (void) screen; (void) x; (void) y; (void) w; (void) h;
    return NULL;
}

void plat_view_end(void) { }
void plat_view_show(void) { }
void plat_screen_lock(const uint8_t *p, int x, int y, int w, int h)
{ (void) p; (void) x; (void) y; (void) w; (void) h; plat_gpu_sync(); }

void plat_read_screen(uint8_t *pixels)
{
    memcpy(pixels, shown, sizeof(shown));
}

void plat_present(const uint8_t *pixels)
{
    memcpy(shown, pixels, sizeof(shown));
    for (int i = 0; i < W * H; i++)
        rgbbuf[i] = rgbpal[pixels[i]];
    SDL_UpdateTexture(texture, NULL, rgbbuf, W * 4);
    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, texture, NULL, NULL);
    SDL_RenderPresent(renderer);
}

/* ---- time -------------------------------------------------------------- */

uint32_t plat_time_ms(void)
{
    return SDL_GetTicks() - start_ms;
}

uint32_t plat_timecount(void)
{
    return plat_time_ms() * 7 / 100;
}

uint32_t plat_prof_us(void)
{
    return (uint32_t)(SDL_GetPerformanceCounter() * 1000000 / SDL_GetPerformanceFrequency());
}

void plat_delay_ms(int ms)
{
    if (ms > 0)
        SDL_Delay(ms);
}

/* ---- input ------------------------------------------------------------- */

/* SDL scancode -> PC set-1 scan code */
static int set1_code(SDL_Scancode sc, int numlock)
{
    if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z)
    {
        static const uint8_t letters[26] = {
            0x1e,0x30,0x2e,0x20,0x12,0x21,0x22,0x23,0x17,0x24,0x25,0x26,0x32,
            0x31,0x18,0x19,0x10,0x13,0x1f,0x14,0x16,0x2f,0x11,0x2d,0x15,0x2c };
        return letters[sc - SDL_SCANCODE_A];
    }
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_0)
        return 0x02 + (sc - SDL_SCANCODE_1);
    if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F10)
        return 0x3b + (sc - SDL_SCANCODE_F1);

    switch (sc)
    {
        case SDL_SCANCODE_ESCAPE:       return 0x01;
        case SDL_SCANCODE_MINUS:        return 0x0c;
        case SDL_SCANCODE_EQUALS:       return 0x0d;
        case SDL_SCANCODE_BACKSPACE:    return 0x0e;
        case SDL_SCANCODE_TAB:          return 0x0f;
        case SDL_SCANCODE_LEFTBRACKET:  return 0x1a;
        case SDL_SCANCODE_RIGHTBRACKET: return 0x1b;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER:     return 0x1c;
        case SDL_SCANCODE_LCTRL:
        case SDL_SCANCODE_RCTRL:        return 0x1d;
        case SDL_SCANCODE_SEMICOLON:    return 0x27;
        case SDL_SCANCODE_APOSTROPHE:   return 0x28;
        case SDL_SCANCODE_GRAVE:        return 0x29;
        case SDL_SCANCODE_LSHIFT:       return 0x2a;
        case SDL_SCANCODE_BACKSLASH:    return 0x2b;
        case SDL_SCANCODE_COMMA:        return 0x33;
        case SDL_SCANCODE_PERIOD:       return 0x34;
        case SDL_SCANCODE_SLASH:        return 0x35;
        case SDL_SCANCODE_RSHIFT:       return 0x36;
        case SDL_SCANCODE_PRINTSCREEN:  return 0x37;
        case SDL_SCANCODE_LALT:
        case SDL_SCANCODE_RALT:         return 0x38;
        case SDL_SCANCODE_SPACE:        return 0x39;
        case SDL_SCANCODE_CAPSLOCK:     return 0x3a;
        case SDL_SCANCODE_SCROLLLOCK:   return 0x46;
        case SDL_SCANCODE_HOME:         return 0x47;
        case SDL_SCANCODE_UP:           return 0x48;
        case SDL_SCANCODE_PAGEUP:       return 0x49;
        case SDL_SCANCODE_LEFT:         return 0x4b;
        case SDL_SCANCODE_RIGHT:        return 0x4d;
        case SDL_SCANCODE_END:          return 0x4f;
        case SDL_SCANCODE_DOWN:         return 0x50;
        case SDL_SCANCODE_PAGEDOWN:     return 0x51;
        case SDL_SCANCODE_INSERT:       return 0x52;
        case SDL_SCANCODE_DELETE:       return 0x53;
        case SDL_SCANCODE_F11:          return 0x57;
        case SDL_SCANCODE_F12:          return 0x58;
        case SDL_SCANCODE_PAUSE:        return 0x61;
        default: break;
    }

    /* keypad: arrows when NumLock is off, as in upstream */
    if (!numlock)
    {
        switch (sc)
        {
            case SDL_SCANCODE_KP_8: return 0x48;
            case SDL_SCANCODE_KP_2: return 0x50;
            case SDL_SCANCODE_KP_4: return 0x4b;
            case SDL_SCANCODE_KP_6: return 0x4d;
            case SDL_SCANCODE_KP_7: return 0x47;
            case SDL_SCANCODE_KP_9: return 0x49;
            case SDL_SCANCODE_KP_1: return 0x4f;
            case SDL_SCANCODE_KP_3: return 0x51;
            default: break;
        }
    }
    return 0;
}

/* Character for a key press (US layout), as the DOS keyboard handler did. */
static int key_ascii(SDL_Keycode sym, int shift)
{
    static const char shifted_digits[] = ")!@#$%^&*(";
    if (sym >= 'a' && sym <= 'z')
        return shift ? sym - 32 : sym;
    if (sym >= '0' && sym <= '9')
        return shift ? shifted_digits[sym - '0'] : sym;
    switch (sym)
    {
        case SDLK_RETURN: case SDLK_KP_ENTER: return 13;
        case SDLK_ESCAPE:    return 27;
        case SDLK_BACKSPACE: return 8;
        case SDLK_TAB:       return 9;
        case SDLK_SPACE:     return ' ';
        case '-':  return shift ? '_' : '-';
        case '=':  return shift ? '+' : '=';
        case '[':  return shift ? '{' : '[';
        case ']':  return shift ? '}' : ']';
        case ';':  return shift ? ':' : ';';
        case '\'': return shift ? '"' : '\'';
        case '`':  return shift ? '~' : '`';
        case '\\': return shift ? '|' : '\\';
        case ',':  return shift ? '<' : ',';
        case '.':  return shift ? '>' : '.';
        case '/':  return shift ? '?' : '/';
        default:   return 0;
    }
}

int plat_poll_event(plat_event_t *ev)
{
    SDL_Event e;

    while (SDL_PollEvent(&e))
    {
        switch (e.type)
        {
            case SDL_QUIT:
                ev->type = PLAT_EV_QUIT;
                return 1;

            case SDL_KEYDOWN:
            case SDL_KEYUP:
            {
                SDL_Keymod mod = SDL_GetModState();
                if (e.type == SDL_KEYDOWN && (mod & KMOD_ALT)
                    && (e.key.keysym.scancode == SDL_SCANCODE_RETURN
                        || e.key.keysym.scancode == SDL_SCANCODE_KP_ENTER))
                {
                    Uint32 fs = SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP;
                    SDL_SetWindowFullscreen(window, fs ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
                    break;
                }
                if (e.type == SDL_KEYDOWN && (mod & KMOD_ALT)
                    && e.key.keysym.scancode == SDL_SCANCODE_F4)
                {
                    ev->type = PLAT_EV_QUIT;
                    return 1;
                }

                int scan = set1_code(e.key.keysym.scancode, (mod & KMOD_NUM) != 0);
                if (!scan)
                    break;
                ev->type = e.type == SDL_KEYDOWN ? PLAT_EV_KEYDOWN : PLAT_EV_KEYUP;
                ev->scan = scan;
                ev->ascii = e.type == SDL_KEYDOWN
                          ? key_ascii(e.key.keysym.sym, (mod & (KMOD_SHIFT | KMOD_CAPS)) != 0)
                          : 0;
                return 1;
            }
        }
    }
    ev->type = PLAT_EV_NONE;
    return 0;
}

/* ---- sound: a small mixer for 8-bit mono samples -------------------------- */

#define MIX_RATE 44100

static struct
{
    const uint8_t *pcm;
    const int16_t *pcm16;    /* 16-bit data (pcm points to it as well) */
    int32_t        len;
    uint32_t       pos;      /* 16.16 fixed point position */
    uint32_t       step;
    int            lvol, rvol;
} chan[PLAT_SFX_CHANNELS];

static SDL_AudioDeviceID audiodev;

/* music: IMA ADPCM at PLAT_MUSIC_RATE (the same decoder as src/jag/dsp_sound.s) */
static struct
{
    const uint8_t *adpcm;    /* NULL = off */
    uint32_t       len, pos; /* in samples */
    int            pred, index, vol;
    uint32_t       frac, step;   /* 16.16 output samples -> music samples */
    int            cur;      /* the current decoded sample */
} mus = { NULL, 0, 0, 0, 0, 16, 0, 0, 0 };

static const int16_t ima_step[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230,
    253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
    3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442,
    11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767 };
static const int8_t ima_index[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

static void music_next(void)
{
    if (mus.pos >= mus.len)
        mus.pos = 0, mus.pred = 0, mus.index = 0;
    int b = mus.adpcm[mus.pos >> 1];
    int n = (mus.pos & 1) ? b & 15 : b >> 4;
    int step = ima_step[mus.index];
    int diff = step >> 3;
    if (n & 4) diff += step;
    if (n & 2) diff += step >> 1;
    if (n & 1) diff += step >> 2;
    mus.pred += (n & 8) ? -diff : diff;
    if (mus.pred > 32767) mus.pred = 32767;
    if (mus.pred < -32768) mus.pred = -32768;
    mus.index += ima_index[n & 7];
    if (mus.index < 0) mus.index = 0;
    if (mus.index > 88) mus.index = 88;
    mus.pos++;
    mus.cur = mus.pred;
}

static void audio_callback(void *udata, Uint8 *stream, int len)
{
    int16_t *out = (int16_t *)(void *)stream;
    int frames = len / 4;
    (void)udata;

    for (int f = 0; f < frames; f++)
    {
        int l = 0, r = 0;
        for (int c = 0; c < PLAT_SFX_CHANNELS; c++)
        {
            if (!chan[c].pcm)
                continue;
            uint32_t i = chan[c].pos >> 16;
            if (i >= (uint32_t)chan[c].len)
            {
                chan[c].pcm = NULL;
                continue;
            }
            int s = chan[c].pcm16 ? chan[c].pcm16[i] >> 4
                                  : ((int)chan[c].pcm[i] - 128) << 4;   /* x16 */
            l += s * chan[c].lvol;
            r += s * chan[c].rvol;
            chan[c].pos += chan[c].step;
        }
        if (mus.adpcm)
        {
            mus.frac += mus.step;
            while (mus.frac >= 0x10000)
            {
                mus.frac -= 0x10000;
                music_next();
            }
            int m = (mus.cur * mus.vol) >> 2;   /* as the DSP mixes it (x16) */
            l += m;
            r += m;
        }
        l = l * 3 / 4; r = r * 3 / 4;   /* 8-bit * 16 * vol(15) -> about 16 bit */
        if (l > 32767) l = 32767; else if (l < -32768) l = -32768;
        if (r > 32767) r = 32767; else if (r < -32768) r = -32768;
        out[f * 2] = (int16_t)l;
        out[f * 2 + 1] = (int16_t)r;
    }
}

static void audio_init(void)
{
    SDL_AudioSpec want, have;
    memset(&want, 0, sizeof(want));
    want.freq = MIX_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = audio_callback;
    audiodev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (!audiodev)
    {
        fprintf(stderr, "No audio: %s\n", SDL_GetError());
        return;
    }
    SDL_PauseAudioDevice(audiodev, 0);
}

void plat_sfx_play(int c, const uint8_t *pcm, int len, int rate, int lvol, int rvol)
{
    if (c < 0 || c >= PLAT_SFX_CHANNELS || !audiodev)
        return;
    SDL_LockAudioDevice(audiodev);
    chan[c].pcm = pcm;
    chan[c].pcm16 = NULL;
    chan[c].len = len;
    chan[c].pos = 0;
    chan[c].step = (uint32_t)(((uint64_t)rate << 16) / MIX_RATE);
    chan[c].lvol = lvol;
    chan[c].rvol = rvol;
    SDL_UnlockAudioDevice(audiodev);
}

void plat_sfx_play16(int c, const int16_t *pcm, int len, int rate, int lvol, int rvol)
{
    if (c < 0 || c >= PLAT_SFX_CHANNELS || !audiodev)
        return;
    plat_sfx_play(c, (const uint8_t *)pcm, len, rate, lvol, rvol);
    SDL_LockAudioDevice(audiodev);
    chan[c].pcm16 = pcm;
    SDL_UnlockAudioDevice(audiodev);
}

void plat_sfx_set_volume(int c, int lvol, int rvol)
{
    if (c < 0 || c >= PLAT_SFX_CHANNELS || !audiodev)
        return;
    SDL_LockAudioDevice(audiodev);
    chan[c].lvol = lvol;
    chan[c].rvol = rvol;
    SDL_UnlockAudioDevice(audiodev);
}

void plat_sfx_stop(int c)
{
    if (c < 0 || c >= PLAT_SFX_CHANNELS || !audiodev)
        return;
    SDL_LockAudioDevice(audiodev);
    chan[c].pcm = NULL;
    SDL_UnlockAudioDevice(audiodev);
}

int plat_sfx_playing(int c)
{
    if (c < 0 || c >= PLAT_SFX_CHANNELS || !audiodev)
        return 0;
    return chan[c].pcm != NULL;
}

void plat_music_play(const uint8_t *adpcm, uint32_t nsamples, uint32_t pos, int pred, int index)
{
    if (!audiodev)
        return;
    SDL_LockAudioDevice(audiodev);
    mus.adpcm = adpcm;
    mus.len = nsamples;
    mus.pos = pos;
    mus.pred = pred;
    mus.index = index;
    mus.frac = 0;
    mus.cur = 0;
    mus.step = (uint32_t)(((uint64_t)PLAT_MUSIC_RATE << 16) / MIX_RATE);
    SDL_UnlockAudioDevice(audiodev);
}

uint32_t plat_music_stop(void)
{
    if (!audiodev)
        return 0;
    SDL_LockAudioDevice(audiodev);
    mus.adpcm = NULL;
    uint32_t pos = mus.pos;
    SDL_UnlockAudioDevice(audiodev);
    return pos;
}

void plat_music_volume(int vol)
{
    mus.vol = vol;
}
