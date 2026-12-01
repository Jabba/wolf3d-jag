#!/usr/bin/env python3
# checkdata.py: find and check the user's Wolfenstein 3D data files for
# `make rom` (step 19).
#
#   checkdata.py DATADIR OUTDIR
#
# Finds the eight data files in DATADIR (any case), works out the game
# variant from their extension, compares them with the known versions and
# links them into OUTDIR with the lower-case names the build expects.
# Prints the variant (wl1, ...) on stdout; messages go to stderr.
# When the data differ from the previous run, the files built from them in
# OUTDIR/.. (pack, rendered sound and music) are removed so they are rebuilt.
#
# SPDX-License-Identifier: GPL-2.0-or-later

import hashlib
import os
import sys

NAMES = ('audiohed', 'audiot', 'gamemaps', 'maphead',
         'vgadict', 'vgagraph', 'vgahead', 'vswap')

VARIANTS = {
    'wl1': 'Wolfenstein 3D shareware (episode 1)',
    'wl6': 'Wolfenstein 3D full version (episodes 1-6)',
    'sod': 'Spear of Destiny',
    'sdm': 'Spear of Destiny demo',
}
SUPPORTED = ('wl1',)

# MD5 of the files of known data versions. The game is compiled for one
# version (src/version.h); other versions have different chunk numbers.
KNOWN = {
    'wl1': {
        'Wolfenstein 3D shareware v1.4': {
            'audiohed': '58aa1b9892d5adfa725fab343d9446f8',
            'audiot':   '4b6109e957b584e4ad7f376961f3887e',
            'gamemaps': '30fecd7cce6bc70402651ec922d2da3d',
            'maphead':  '7b6dd4e55c33c33a41d1600be5df3228',
            'vgadict':  '76a6128f3c0dd9b77939ce8313992746',
            'vgagraph': '74decb641b1a4faed173e10ab744bff0',
            'vgahead':  '61bf1616e78367853c91f2c04e2c1cb7',
            'vswap':    '6efa079414b817c97db779cecfb081c9',
        },
    },
}

# files built from the data (relative to the build directory)
DERIVED = ('assets-be.pak', 'assets-le.pak', 'adlibpcm.bin', 'musicpcm.bin')


def fail(msg):
    sys.stderr.write('checkdata: ' + msg + '\n')
    sys.exit(1)


def md5(path):
    h = hashlib.md5()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 16), b''):
            h.update(block)
    return h.hexdigest()


def main():
    if len(sys.argv) != 3:
        fail('usage: checkdata.py DATADIR OUTDIR')
    datadir, outdir = sys.argv[1], sys.argv[2]
    if not os.path.isdir(datadir):
        fail('%s: no such directory (set DATA=path/to/your/game/files)' % datadir)

    # name -> {ext: path}
    found = {}
    for f in os.listdir(datadir):
        base, dot, ext = f.lower().rpartition('.')
        if dot and base in NAMES and ext in VARIANTS:
            found.setdefault(ext, {})[base] = os.path.join(datadir, f)
    if not found:
        fail('%s: no game data found (VSWAP.WL1, GAMEMAPS.WL1, ...)' % datadir)
    complete = [v for v in found if len(found[v]) == len(NAMES)]
    if not complete:
        v = max(found, key=lambda e: len(found[e]))
        missing = [n.upper() + '.' + v.upper() for n in NAMES if n not in found[v]]
        fail('%s: missing %s' % (datadir, ', '.join(missing)))
    if len(complete) > 1:
        fail('%s: data of several games (%s); put each in its own directory'
             % (datadir, ', '.join(e.upper() for e in sorted(complete))))
    variant = complete[0]
    files = found[variant]

    if variant not in SUPPORTED:
        fail('%s data found: %s is not supported yet; only the shareware '
             'episode (WL1) builds so far' % (variant.upper(), VARIANTS[variant]))

    sums = {n: md5(files[n]) for n in NAMES}
    version = None
    for name, ref in KNOWN.get(variant, {}).items():
        if ref == sums:
            version = name
    if version:
        sys.stderr.write('checkdata: %s\n' % version)
    else:
        sys.stderr.write('checkdata: WARNING: unknown %s data version; the build '
                         'expects shareware v1.4 and may not work. Differing files: %s\n'
                         % (variant.upper(), ', '.join(
                             n.upper() + '.' + variant.upper() for n in NAMES
                             if all(r.get(n) != sums[n] for r in KNOWN.get(variant, {}).values()))))

    # link the files under lower-case names
    os.makedirs(outdir, exist_ok=True)
    for n in NAMES:
        link = os.path.join(outdir, n + '.' + variant)
        target = os.path.abspath(files[n])
        if os.path.islink(link) or os.path.exists(link):
            if os.path.islink(link) and os.readlink(link) == target:
                continue
            os.remove(link)
        os.symlink(target, link)
    for f in os.listdir(outdir):
        if f.rpartition('.')[2] in VARIANTS and not f.endswith('.' + variant):
            os.remove(os.path.join(outdir, f))      # another variant's links

    # rebuild what was made from other data
    manifest = os.path.join(outdir, 'manifest.txt')
    text = ''.join('%s %s\n' % (sums[n], n) for n in NAMES)
    old = open(manifest).read() if os.path.exists(manifest) else None
    if old != text:
        builddir = os.path.dirname(os.path.abspath(outdir))
        for f in DERIVED:
            p = os.path.join(builddir, f)
            if os.path.exists(p):
                os.remove(p)
        with open(manifest, 'w') as f:
            f.write(text)

    print(variant)


if __name__ == '__main__':
    main()
