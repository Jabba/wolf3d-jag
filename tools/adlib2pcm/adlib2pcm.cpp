// adlib2pcm: render the AdLib sound effects of AUDIOT to 8-bit PCM.
//
// usage: adlib2pcm AUDIOHED AUDIOT STARTADLIBSOUNDS NUMSOUNDS OUT
//        adlib2pcm music AUDIOHED AUDIOT STARTMUSIC NUMMUSIC OUT  (see below)
//
// The OPL is driven exactly as Wolf4SDL's SDL_ALPlaySound / sound service
// do it (id_sd.cpp): the sound's instrument on channel 0, then at 140 Hz
// each data byte either sets the frequency (key on, with the sound's block)
// or, if 0, keys the note off; after `length` bytes the note is keyed off.
// We render at 7 x 7042 Hz, average groups of 7 samples down to 7042 Hz,
// keep the release until it is silent and store unsigned 8-bit PCM.
//
// OUT (little-endian): u32 count, u32 offset[count + 1] (from the start of
// the data), then the PCM bytes. A sound without AdLib data has length 0.
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dbopl.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static const int OUTRATE = 7042;
static const int OVERSAMPLE = 7;
static const int OPLRATE = OUTRATE * OVERSAMPLE;
static const int TICKRATE = 140;            // 700 Hz / 5, as in Wolf4SDL
static const int GAIN = 6;                  // OPL level -> 8-bit; see below

static std::vector<unsigned char> readfile(const char *name)
{
    FILE *f = fopen(name, "rb");
    if (!f) { perror(name); exit(1); }
    std::vector<unsigned char> d;
    unsigned char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0)
        d.insert(d.end(), buf, buf + n);
    fclose(f);
    return d;
}

static unsigned rd32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned) p[3] << 24; }

// render one AdLib sound (the AUDIOT chunk) to signed 16-bit PCM at OUTRATE
// (8 bits are too coarse for the clean FM tones)
static std::vector<short> render(const unsigned char *s, size_t size)
{
    std::vector<short> pcm;
    if (size < 24)
        return pcm;
    unsigned length = rd32(s);
    const unsigned char *inst = s + 6;      // Instrument: mChar cChar mScale cScale ...
    unsigned char block = s[22];
    const unsigned char *data = s + 23;
    if (23 + length > size)
        length = (unsigned) (size - 23);

    DBOPL::Chip chip;
    chip.Setup(OPLRATE);
    chip.WriteReg(1, 0x20);                 // WSE = 1 (SD_Startup)
    chip.WriteReg(0xbd, 0);                 // alEffects (SDL_StartAL)
    // SDL_AlSetFXInst: modulator cell 0, carrier cell 3
    chip.WriteReg(0x20 + 0, inst[0]);  chip.WriteReg(0x40 + 0, inst[2]);
    chip.WriteReg(0x60 + 0, inst[4]);  chip.WriteReg(0x80 + 0, inst[6]);
    chip.WriteReg(0xe0 + 0, inst[8]);
    chip.WriteReg(0x20 + 3, inst[1]);  chip.WriteReg(0x40 + 3, inst[3]);
    chip.WriteReg(0x60 + 3, inst[5]);  chip.WriteReg(0x80 + 3, inst[7]);
    chip.WriteReg(0xe0 + 3, inst[9]);
    chip.WriteReg(0xc0, 0);                 // alFeedCon
    unsigned char fh = (unsigned char) (((block & 7) << 2) | 0x20);

    std::vector<int> out;                   // at OPLRATE
    Bit32s buf[1024];
    double acc = 0;
    auto gen = [&](int n) {
        while (n > 0)
        {
            int k = n > 512 ? 512 : n;
            chip.GenerateBlock2(k, buf);
            for (int i = 0; i < k; i++)
                out.push_back(buf[i]);
            n -= k;
        }
    };
    auto tick = [&]() {
        acc += (double) OPLRATE / TICKRATE;
        int n = (int) acc;
        acc -= n;
        gen(n);
    };
    for (unsigned i = 0; i < length; i++)
    {
        if (data[i])
        {
            chip.WriteReg(0xa0, data[i]);
            chip.WriteReg(0xb0, fh);
        }
        else
            chip.WriteReg(0xb0, 0);
        tick();
    }
    chip.WriteReg(0xb0, 0);                 // key off at the end
    // the release: up to 1 s, stop when a 50 ms window is silent
    for (int t = 0; t < TICKRATE; t++)
    {
        size_t from = out.size();
        tick();
        int peak = 0;
        for (size_t i = from; i < out.size(); i++)
            peak = abs(out[i]) > peak ? abs(out[i]) : peak;
        if (peak < 64 && t > 2)
            break;
    }

    // down to OUTRATE: average OVERSAMPLE samples, then 16 bits (the level of
    // an 8-bit sample x 256).
    // GenerateBlock2 gives about +-8192 for a full-level note (Wolf4SDL
    // multiplies by 4 for 16-bit output); GAIN brings the usual peaks (~+-5000) to about +-120,
    // like the digitized sounds' typical peaks.
    for (size_t i = 0; i + OVERSAMPLE <= out.size(); i += OVERSAMPLE)
    {
        long sum = 0;
        for (int k = 0; k < OVERSAMPLE; k++)
            sum += out[i + k];
        long v = sum * GAIN / OVERSAMPLE;
        if (v > 32767) v = 32767;
        if (v < -32768) v = -32768;
        pcm.push_back((short) v);
    }
    while (!pcm.empty() && abs((int) pcm.back()) <= 256)
        pcm.pop_back();                     // trailing silence
    return pcm;
}

// ---- music (step 14) --------------------------------------------------------
// An IMF track (AUDIOT music chunk: u16 length in bytes, or 0 = the whole chunk,
// then (reg, value, u16 delay) at 700 Hz) is played as Wolf4SDL's
// SDL_IMFMusicPlayer does it, rendered once from a reset chip and stored as
// IMA ADPCM (4 bits per sample, high nibble first) at OUTRATE. The decoded
// 16-bit samples are MUSICSCALE x the OPL output; the mixer adds them at 1/4
// so music and sound effects keep Wolf4SDL's balance (both from one OPL).
// Every KEYINTERVAL samples a key frame (predictor << 16 | step index)
// lets the game resume a track in the middle (SD_ContinueMusic).

static const int IMFRATE = 700;
static const double MUSICSCALE = GAIN * 15 * 4 / 256.0;   // = an AdLib sfx at full volume
static const int KEYINTERVAL = 4096;

static const int ima_step[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230,
    253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
    3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442,
    11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767 };
static const int ima_index[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

// one IMA ADPCM step - the same arithmetic as the DSP decoder (dsp_sound.s)
static void ima_decode(int n, int &pred, int &idx)
{
    int step = ima_step[idx];
    int diff = step >> 3;
    if (n & 4) diff += step;
    if (n & 2) diff += step >> 1;
    if (n & 1) diff += step >> 2;
    pred += (n & 8) ? -diff : diff;
    if (pred > 32767) pred = 32767;
    if (pred < -32768) pred = -32768;
    idx += ima_index[n & 7];
    if (idx < 0) idx = 0;
    if (idx > 88) idx = 88;
}

static int peak_all = 0, clipped_all = 0;

static void w32le(std::vector<unsigned char> &o, unsigned v)
{
    for (int i = 0; i < 4; i++)
        o.push_back((unsigned char) (v >> (8 * i)));
}

// render one track; returns the block (u32 nsamples, u32 nkeys, u32 key[], ADPCM), LE
static std::vector<unsigned char> render_music(const unsigned char *m, size_t size)
{
    std::vector<unsigned char> blk;
    // the shareware data has 88-byte placeholders (a name, no music) for the
    // registered episodes' songs; the game never plays them
    if (size < 256)
        return blk;
    size_t len = m[0] | m[1] << 8;
    const unsigned char *ev = m + 2;
    if (len == 0) { len = size; ev = m; }
    if (len > size - (ev - m)) len = size - (ev - m);
    len &= ~(size_t) 3;
    if (len == 0)
        return blk;

    DBOPL::Chip chip;
    chip.Setup(OPLRATE);
    for (int r = 0; r < 256; r++)
        chip.WriteReg(r, 0);
    chip.WriteReg(1, 0x20);
    std::vector<int> out;
    Bit32s buf[1024];
    double acc = 0;
    unsigned long t = 0, next = 0;
    size_t p = 0;
    while (p < len)
    {
        while (p < len && next <= t)
        {
            chip.WriteReg(ev[p], ev[p + 1]);
            next = t + (ev[p + 2] | ev[p + 3] << 8);
            p += 4;
        }
        t++;
        acc += (double) OPLRATE / IMFRATE;
        int n = (int) acc;
        acc -= n;
        while (n > 0)
        {
            int k = n > 512 ? 512 : n;
            chip.GenerateBlock2(k, buf);
            out.insert(out.end(), buf, buf + k);
            n -= k;
        }
    }
    // the loop restarts when the last event's delay has run out
    while (t < next)
    {
        t++;
        acc += (double) OPLRATE / IMFRATE;
        int n = (int) acc;
        acc -= n;
        while (n > 0)
        {
            int k = n > 512 ? 512 : n;
            chip.GenerateBlock2(k, buf);
            out.insert(out.end(), buf, buf + k);
            n -= k;
        }
    }

    std::vector<int> pcm;
    for (size_t i = 0; i + OVERSAMPLE <= out.size(); i += OVERSAMPLE)
    {
        long sum = 0;
        for (int k = 0; k < OVERSAMPLE; k++)
            sum += out[i + k];
        long v = (long) (sum / OVERSAMPLE * MUSICSCALE);
        if (labs(v) > peak_all) peak_all = (int) labs(v);
        if (v > 32767) { v = 32767; clipped_all++; }
        if (v < -32768) { v = -32768; clipped_all++; }
        pcm.push_back((int) v);
    }

    unsigned ns = (unsigned) pcm.size(), nkeys = (ns + KEYINTERVAL - 1) / KEYINTERVAL;
    w32le(blk, ns);
    w32le(blk, nkeys);
    size_t keyat = blk.size();
    blk.resize(blk.size() + 4 * nkeys);
    int pred = 0, idx = 0;
    unsigned char byte = 0;
    for (unsigned i = 0; i < ns; i++)
    {
        if (i % KEYINTERVAL == 0)
        {
            unsigned k = ((unsigned) (pred & 0xffff) << 16) | (unsigned) idx;
            for (int b = 0; b < 4; b++)
                blk[keyat + 4 * (i / KEYINTERVAL) + b] = (unsigned char) (k >> (8 * b));
        }
        // choose the nibble that decodes closest to the sample
        int best = 0, bestd = 1 << 30;
        for (int n = 0; n < 16; n++)
        {
            int p2 = pred, i2 = idx;
            ima_decode(n, p2, i2);
            int d = abs(p2 - pcm[i]);
            if (d < bestd) { bestd = d; best = n; }
        }
        ima_decode(best, pred, idx);
        if (i & 1)
            blk.push_back((unsigned char) (byte | best));
        else
            byte = (unsigned char) (best << 4);
    }
    if (ns & 1)
        blk.push_back(byte);
    while (blk.size() & 3)
        blk.push_back(0);
    return blk;
}

static int music_main(char **argv)
{
    std::vector<unsigned char> head = readfile(argv[2]), audiot = readfile(argv[3]);
    int start = atoi(argv[4]), count = atoi(argv[5]);
    if ((size_t) (start + count + 1) * 4 > head.size())
    {
        fprintf(stderr, "adlib2pcm: AUDIOHED too short\n");
        return 1;
    }
    std::vector<unsigned char> all;
    std::vector<unsigned> offs(1, 0);
    int rendered = 0;
    for (int i = 0; i < count; i++)
    {
        unsigned a = rd32(&head[(start + i) * 4]), b = rd32(&head[(start + i + 1) * 4]);
        std::vector<unsigned char> blk;
        if (b > a && b <= audiot.size())
            blk = render_music(&audiot[a], b - a);
        if (!blk.empty())
            rendered++;
        all.insert(all.end(), blk.begin(), blk.end());
        offs.push_back((unsigned) all.size());
    }
    FILE *f = fopen(argv[6], "wb");
    if (!f) { perror(argv[6]); return 1; }
    std::vector<unsigned char> hdr;
    w32le(hdr, (unsigned) count);
    for (unsigned o : offs)
        w32le(hdr, o);
    fwrite(hdr.data(), 1, hdr.size(), f);
    fwrite(all.data(), 1, all.size(), f);
    fclose(f);
    printf("adlib2pcm: %d of %d music tracks, %zu bytes of ADPCM (peak %d, %d samples clipped)\n",
           rendered, count, all.size(), peak_all, clipped_all);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 7 && !strcmp(argv[1], "music"))
        return music_main(argv);
    if (argc != 6)
    {
        fprintf(stderr, "usage: adlib2pcm AUDIOHED AUDIOT STARTADLIBSOUNDS NUMSOUNDS OUT\n"
                        "       adlib2pcm music AUDIOHED AUDIOT STARTMUSIC NUMMUSIC OUT\n");
        return 2;
    }
    std::vector<unsigned char> head = readfile(argv[1]), audiot = readfile(argv[2]);
    int start = atoi(argv[3]), count = atoi(argv[4]);
    if ((size_t) (start + count + 1) * 4 > head.size())
    {
        fprintf(stderr, "adlib2pcm: AUDIOHED too short\n");
        return 1;
    }
    std::vector<unsigned> offs(1, 0);
    std::vector<short> all;
    int rendered = 0;
    for (int i = 0; i < count; i++)
    {
        unsigned a = rd32(&head[(start + i) * 4]), b = rd32(&head[(start + i + 1) * 4]);
        std::vector<short> pcm;
        if (b > a && b <= audiot.size())
            pcm = render(&audiot[a], b - a);
        if (!pcm.empty())
            rendered++;
        all.insert(all.end(), pcm.begin(), pcm.end());
        offs.push_back((unsigned) all.size());
    }
    FILE *f = fopen(argv[5], "wb");
    if (!f) { perror(argv[5]); return 1; }
    auto w32 = [&](unsigned v) { unsigned char b[4] = { (unsigned char) v, (unsigned char) (v >> 8),
                                                        (unsigned char) (v >> 16), (unsigned char) (v >> 24) };
                                 fwrite(b, 1, 4, f); };
    w32((unsigned) count);
    for (unsigned o : offs)
        w32(o);
    for (short v : all)
    {
        unsigned char b[2] = { (unsigned char) v, (unsigned char) ((unsigned short) v >> 8) };
        fwrite(b, 1, 2, f);
    }
    fclose(f);
    printf("adlib2pcm: %d of %d sounds, %zu bytes of PCM\n", rendered, count, all.size() * 2);
    return 0;
}
