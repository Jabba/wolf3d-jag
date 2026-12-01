#!/usr/bin/env python3
# mkpak: convert the original Wolfenstein 3D data files into one asset pack
# for the port (format: docs/PAKFORMAT.md).
#
#   mkpak.py --info info.json --data data/wl1 --endian big -o build/assets-be.pak
#
# info.json comes from tools/mkpak/gfxinfo.c (chunk constants of the game
# variant the port is built for). No dependencies besides Python 3.
#
# SPDX-License-Identifier: GPL-2.0-or-later

import argparse
import json
import os
import array
import struct
import sys

PAK_VERSION = 1


def align(n, a):
    return (n + a - 1) & ~(a - 1)


class Out:
    """Byte buffer with endian-aware integer writers."""

    def __init__(self, endian):
        self.e = '>' if endian == 'big' else '<'
        self.b = bytearray()

    def u16(self, v):
        self.b += struct.pack(self.e + 'H', v & 0xffff)

    def u32(self, v):
        self.b += struct.pack(self.e + 'I', v & 0xffffffff)

    def i32(self, v):
        self.b += struct.pack(self.e + 'i', v)

    def raw(self, data):
        self.b += data

    def pad(self, a):
        self.b += bytes(align(len(self.b), a) - len(self.b))

    def put_u32(self, pos, v):
        struct.pack_into(self.e + 'I', self.b, pos, v & 0xffffffff)


def le16(b, o):
    return struct.unpack_from('<H', b, o)[0]


def le32(b, o):
    return struct.unpack_from('<I', b, o)[0]


def swap_words(data, start, count, endian):
    """Rewrite `count` little-endian words at `start` in the target order."""
    if endian == 'little':
        return
    for i in range(count):
        o = start + 2 * i
        data[o], data[o + 1] = data[o + 1], data[o]


# ---------------------------------------------------------------------------
# VSWAP: same layout as PM_Startup() builds in memory (src/id_pm.c)

def read_wall(path, page):
    """Wall texture `page` (64x64 bytes) of another VSWAP file."""
    f = open(path, 'rb').read()
    chunks, spritestart, _ = struct.unpack_from('<HHH', f, 0)
    if not 0 <= page < spritestart:
        sys.exit('mkpak: %s: page %d is not a wall texture (0..%d)'
                 % (path, page, spritestart - 1))
    off = struct.unpack_from('<I', f, 6 + 4 * page)[0]
    size = struct.unpack_from('<H', f, 6 + 4 * chunks + 2 * page)[0]
    if not off or size != 4096:
        sys.exit('mkpak: %s: wall page %d is empty' % (path, page))
    return f[off:off + 4096]


def build_vswap(path, endian, imports=None):
    """imports: {page: 4096 bytes} replacing empty wall pages."""
    imports = imports or {}
    f = open(path, 'rb').read()
    chunks, spritestart, soundstart = struct.unpack_from('<HHH', f, 0)
    offs = list(struct.unpack_from('<%dI' % chunks, f, 6))
    lens = list(struct.unpack_from('<%dH' % chunks, f, 6 + 4 * chunks))
    filesize = len(f)
    offs.append(filesize)
    datastart = offs[0]

    data = bytearray()
    pageoffs = []
    infopadded = 0
    for i in range(chunks):
        if (spritestart <= i < soundstart) or i == chunks - 1:
            if len(data) & 1:                       # 2-byte align, as upstream
                data.append(0)
                if i == chunks - 1:
                    infopadded = 1
        pageoffs.append(len(data))
        if i in imports:
            if offs[i] or i >= spritestart:
                sys.exit('mkpak: --import-wall: page %d is not an empty wall page' % i)
            data += imports[i]
            continue
        if not offs[i]:
            continue                                # sparse page
        size = lens[i] if not offs[i + 1] else offs[i + 1] - offs[i]
        start = len(data)
        data += f[offs[i]:offs[i] + size]
        if spritestart <= i < soundstart and size >= 4:
            # sprite header: leftpix, rightpix, dataofs[]
            left, right = le16(data, start), le16(data, start + 2)
            n = 2 + (right - left + 1 if 0 <= right - left < 64 else 0)
            swap_words(data, start, n, endian)
    pageoffs.append(len(data))
    # digitized sound info page: (start page, length) word pairs
    info = pageoffs[chunks - 1]
    swap_words(data, info, (pageoffs[chunks] - info) // 2, endian)

    o = Out(endian)
    o.u32(chunks); o.u32(spritestart); o.u32(soundstart); o.u32(infopadded)
    for p in pageoffs:
        o.u32(p)
    o.pad(8)
    o.raw(data)
    assert datastart > 0
    return o.b


# ---------------------------------------------------------------------------
# VGAGRAPH: Huffman-decoded chunks (CAL_HuffExpand / CAL_ExpandGrChunk)

def huff_expand(src, length, nodes):
    out = bytearray()
    head = 254
    node = head
    i = 0
    val = src[i]; i += 1
    mask = 1
    while True:
        nodeval = nodes[node][1] if val & mask else nodes[node][0]
        if mask == 0x80:
            val = src[i] if i < len(src) else 0     # upstream reads one past
            i += 1
            mask = 1
        else:
            mask <<= 1
        if nodeval < 256:
            out.append(nodeval)
            node = head
            if len(out) >= length:
                break
        else:
            node = nodeval - 256
    return out


def build_graph(dir_, ext, info, endian):
    head = open(os.path.join(dir_, 'vgahead.' + ext), 'rb').read()
    dict_ = open(os.path.join(dir_, 'vgadict.' + ext), 'rb').read()
    graph = open(os.path.join(dir_, 'vgagraph.' + ext), 'rb').read()

    nodes = [struct.unpack_from('<HH', dict_, 4 * n) for n in range(255)]
    nstarts = len(head) // 3
    starts = []
    for n in range(info['NUMCHUNKS'] + 1):
        if n < nstarts:
            v = head[3 * n] | head[3 * n + 1] << 8 | head[3 * n + 2] << 16
            starts.append(-1 if v == 0xffffff else v)
        else:
            starts.append(0)            # as upstream: array is zero-filled

    def implicit_size(c):
        BLOCK, MASKBLOCK = 64, 128
        if c < info['STARTTILE8M']:
            return BLOCK * info['NUMTILE8']
        if c < info['STARTTILE16']:
            return MASKBLOCK * info.get('NUMTILE8M', 0)
        if c < info['STARTTILE16M']:
            return BLOCK * 4
        if c < info['STARTTILE32']:
            return MASKBLOCK * 4
        if c < info['STARTTILE32M']:
            return BLOCK * 16
        return MASKBLOCK * 16

    nch = info['NUMCHUNKS']
    chunks = []
    for c in range(nch):
        pos = starts[c]
        if pos < 0 or c + 1 >= nstarts:
            chunks.append(None)
            continue
        nxt = c + 1
        while nxt < nch and starts[nxt] == -1:
            nxt += 1
        comp = graph[pos:starts[nxt]] if nxt < len(starts) else graph[pos:]
        if info['STARTTILE8'] <= c < info['STARTEXTERNS']:
            expanded = implicit_size(c)
            src = comp
        else:
            expanded = le32(comp, 0)
            src = comp[4:]
        data = huff_expand(src, expanded, nodes)
        assert len(data) == expanded, (c, len(data), expanded)
        if c == info['STRUCTPIC']:
            swap_words(data, 0, len(data) // 2, endian)       # pictable
        elif info['STARTFONT'] <= c < info['STARTFONT'] + info['NUMFONT']:
            swap_words(data, 0, 257, endian)                  # height, location[]
        chunks.append(data)

    o = Out(endian)
    o.u32(nch)
    table = len(o.b)
    for _ in range(nch):
        o.u32(0); o.u32(0)
    o.pad(8)
    base = len(o.b)
    for c, data in enumerate(chunks):
        if data is None:
            o.put_u32(table + 8 * c, 0xffffffff)
            o.put_u32(table + 8 * c + 4, 0)
            continue
        o.pad(8)
        o.put_u32(table + 8 * c, len(o.b) - base)
        o.put_u32(table + 8 * c + 4, len(data))
        o.raw(data)
    return o.b


# ---------------------------------------------------------------------------
# Maps: headers in target order, plane data as in the file (Carmack/RLEW)

def read_floorceil(path, nmaps):
    """floorceil.txt: one line per level, 'LEVEL FLOOR CEILING' (level from 1,
    VSWAP wall page numbers, 0 = plain colour). '#' starts a comment."""
    table = {}
    for n, line in enumerate(open(path), 1):
        f = line.split('#')[0].split()
        if not f:
            continue
        if len(f) != 3 or not all(x.isdigit() for x in f):
            sys.exit('mkpak: %s:%d: expected LEVEL FLOOR CEILING' % (path, n))
        lvl, fl, ce = map(int, f)
        if not 1 <= lvl <= nmaps or fl > 255 or ce > 255:
            sys.exit('mkpak: %s:%d: level 1..%d, textures 0..255' % (path, n, nmaps))
        table[lvl - 1] = (fl, ce)
    return table


def flat_plane(value, rlewtag, words=64 * 64):
    """A map plane with one value everywhere, compressed as id_ca expects
    (Carmack around RLEW; plain words only, so no Carmack codes)."""
    assert value >> 8 not in (0xA7, 0xA8)
    rlew = struct.pack('<4H', words * 2, rlewtag, words, value)
    return struct.pack('<H', len(rlew)) + rlew


def build_maps(dir_, ext, info, endian, floorceil=None):
    mhead = open(os.path.join(dir_, 'maphead.' + ext), 'rb').read()
    gmaps = open(os.path.join(dir_, 'gamemaps.' + ext), 'rb').read()
    rlewtag = le16(mhead, 0)
    nmaps = info['NUMMAPS']
    o = Out(endian)
    o.u32(rlewtag); o.u32(nmaps)
    table = len(o.b)
    for _ in range(nmaps):
        o.u32(0)
    for m in range(nmaps):
        pos = struct.unpack_from('<i', mhead, 2 + 4 * m)[0]
        if pos < 0:
            o.put_u32(table + 4 * m, 0xffffffff)
            continue
        starts = struct.unpack_from('<3i', gmaps, pos)
        lengths = struct.unpack_from('<3H', gmaps, pos + 12)
        width, height = struct.unpack_from('<HH', gmaps, pos + 18)
        name = gmaps[pos + 22:pos + 38]
        o.pad(4)
        o.put_u32(table + 4 * m, len(o.b))
        hdr = len(o.b)
        for _ in range(3):
            o.i32(0)                    # plane offsets, patched below
        for l in lengths:
            o.u16(l)
        o.u16(width); o.u16(height)
        o.raw(name)
        assert len(o.b) - hdr == info['sizeof_maptype']
        planes = [gmaps[starts[p]:starts[p] + lengths[p]] if starts[p] > 0 else None
                  for p in range(3)]
        if floorceil and m in floorceil:
            # textured floor/ceiling (USE_FLOORCEILINGTEX): plane 2 holds
            # ceiling << 8 | floor for every tile
            fl, ce = floorceil[m]
            planes[2] = flat_plane(ce << 8 | fl, rlewtag)
            starts = (starts[0], starts[1], 1)
            lengths = (lengths[0], lengths[1], len(planes[2]))
            struct.pack_into(o.e + 'H', o.b, hdr + 12 + 4, len(planes[2]))
        for p in range(3):
            # maps the data doesn't have point at offset 0 / garbage; upstream
            # reads their header but never their planes
            if (p >= info['MAPPLANES'] or planes[p] is None
                    or (starts[p] > 1 and starts[p] + lengths[p] > len(gmaps))):
                continue
            o.pad(2)
            struct.pack_into(o.e + 'i', o.b, hdr + 4 * p, len(o.b))
            o.raw(planes[p])
    return o.b


# ---------------------------------------------------------------------------
# Audio: AUDIOHED offsets + AUDIOT chunks as in the file

def build_audio(dir_, ext, info, endian):
    ahead = open(os.path.join(dir_, 'audiohed.' + ext), 'rb').read()
    audiot = open(os.path.join(dir_, 'audiot.' + ext), 'rb').read()
    n = len(ahead) // 4
    starts = struct.unpack_from('<%dI' % n, ahead, 0)
    o = Out(endian)
    o.u32(n)
    for s in starts:
        o.u32(s)
    o.pad(8)
    o.raw(audiot)
    return o.b


# ---------------------------------------------------------------------------
# AdLib sound effects rendered to signed 16-bit PCM by tools/adlib2pcm
# (little-endian file: u32 count, u32 offset[count+1] in samples, PCM) -
# stored in the pack's endian

def build_adlibpcm(path, endian):
    d = open(path, 'rb').read()
    n = struct.unpack_from('<I', d, 0)[0]
    offs = struct.unpack_from('<%dI' % (n + 1), d, 4)
    o = Out(endian)
    o.u32(n)
    for v in offs:
        o.u32(v)
    pcm = d[4 + 4 * (n + 1):]
    if endian == 'big':
        a = array.array('h', pcm)
        a.byteswap()
        pcm = a.tobytes()
    o.raw(pcm)
    return o.b


# ---------------------------------------------------------------------------
# Music rendered to IMA ADPCM by `adlib2pcm music` (little-endian file:
# u32 count, u32 offset[count+1], then per track u32 nsamples, u32 nkeys,
# u32 key[nkeys], ADPCM bytes padded to 4) - the u32s in the pack's endian

def build_musicpcm(path, endian):
    d = open(path, 'rb').read()
    n = struct.unpack_from('<I', d, 0)[0]
    offs = struct.unpack_from('<%dI' % (n + 1), d, 4)
    base = 4 + 4 * (n + 1)
    o = Out(endian)
    o.u32(n)
    for v in offs:
        o.u32(v)
    for t in range(n):
        a, b = base + offs[t], base + offs[t + 1]
        if a == b:
            continue
        ns, nk = struct.unpack_from('<II', d, a)
        for v in struct.unpack_from('<%dI' % (2 + nk), d, a):
            o.u32(v)
        o.raw(d[a + 8 + 4 * nk:b])
    return o.b


# ---------------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--info', required=True, help='JSON from gfxinfo')
    ap.add_argument('--data', required=True, help='directory with the data files')
    ap.add_argument('--endian', choices=('big', 'little'), default='big')
    ap.add_argument('--adlibpcm', help='AdLib sounds as PCM (tools/adlib2pcm)')
    ap.add_argument('--musicpcm', help='music as ADPCM (adlib2pcm music)')
    ap.add_argument('-o', '--output', required=True)
    ap.add_argument('--import-wall', action='append', default=[],
                    metavar='VSWAP:FROM=TO',
                    help='copy wall texture FROM of another VSWAP file into the '
                         'empty wall page TO (repeatable)')
    ap.add_argument('--floorceil', help='floor/ceiling textures per level (floorceil.txt)')
    args = ap.parse_args()

    info = json.load(open(args.info))
    ext = info['variant']
    d = args.data
    for name in ('vswap', 'vgahead', 'vgadict', 'vgagraph', 'maphead',
                 'gamemaps', 'audiohed', 'audiot'):
        if not os.path.exists(os.path.join(d, name + '.' + ext)):
            sys.exit('mkpak: missing %s.%s in %s (lower-case names expected)'
                     % (name, ext, d))

    imports = {}
    for spec in args.import_wall:
        try:
            src, pages = spec.rsplit(':', 1)
            fr, to = (int(x) for x in pages.split('='))
        except ValueError:
            sys.exit('mkpak: --import-wall %s: expected VSWAP:FROM=TO' % spec)
        imports[to] = read_wall(src, fr)
    floorceil = None
    if args.floorceil:
        if info['MAPPLANES'] < 3:
            sys.exit('mkpak: --floorceil needs a build with USE_FLOORCEILINGTEX (FLOORS=1)')
        floorceil = read_floorceil(args.floorceil, info['NUMMAPS'])
    sections = [
        (b'VSWAP', build_vswap(os.path.join(d, 'vswap.' + ext), args.endian, imports)),
        (b'GRAPH', build_graph(d, ext, info, args.endian)),
        (b'MAPS', build_maps(d, ext, info, args.endian, floorceil)),
        (b'AUDIO', build_audio(d, ext, info, args.endian)),
    ]
    if args.adlibpcm:
        sections.append((b'ADLIBPCM', build_adlibpcm(args.adlibpcm, args.endian)))
    if args.musicpcm:
        sections.append((b'MUSICPCM', build_musicpcm(args.musicpcm, args.endian)))

    o = Out(args.endian)
    o.raw(b'WPAK')
    o.u32(PAK_VERSION)
    o.u32(1 if args.endian == 'big' else 0)
    o.u32(len(sections))
    o.raw(ext.encode().ljust(4, b'\0'))
    o.u32(0)                            # total size, patched below
    toc = len(o.b)
    for _ in sections:
        o.raw(bytes(16))
    for i, (name, blob) in enumerate(sections):
        o.pad(8)
        e = toc + 16 * i
        o.b[e:e + 8] = name.ljust(8, b'\0')
        o.put_u32(e + 8, len(o.b))
        o.put_u32(e + 12, len(blob))
        o.raw(blob)
    o.pad(8)
    o.put_u32(20, len(o.b))

    with open(args.output, 'wb') as f:
        f.write(o.b)
    for name, blob in sections:
        print('  %-6s %8d bytes' % (name.decode(), len(blob)))
    print('%s: %d bytes (%s endian, %s)' % (args.output, len(o.b), args.endian, ext))


if __name__ == '__main__':
    main()
