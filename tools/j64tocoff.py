#!/usr/bin/env python3
"""j64tocoff.py: a minimal Atari-style COFF program at $4000 that jumps to a
cartridge's entry point. For emulators that start COFF programs without a
BIOS (JagMCP): run it with the cartridge given separately, e.g.
    jagmcp-cli start.cof --cart build/wolf3d.j64 --ntsc

usage: j64tocoff.py OUT.cof ENTRY   (ENTRY e.g. 0x802000 = _start)

SPDX-License-Identifier: GPL-2.0-or-later"""
import struct
import sys

dst, entry = sys.argv[1], int(sys.argv[2], 0)
base = 0x4000
# as the BIOS leaves it for a cartridge: MEMCON1 = $1865 (32-bit ROM),
# MEMCON2 = $35CC; then jmp entry.l
data = struct.pack('>HHI', 0x33FC, 0x1865, 0xF00000) \
     + struct.pack('>HHI', 0x33FC, 0x35CC, 0xF00002) \
     + struct.pack('>HI', 0x4EF9, entry)
hdr_size = 20 + 28 + 40
# file header: magic, 1 section, time, symptr, nsyms, optional header size, flags
fh = struct.pack('>HHIIIHH', 0x0150, 1, 0, 0, 0, 28, 0)
# a.out header: magic, version, tsize, dsize, bsize, entry, text_start, data_start
ah = struct.pack('>HHIIIIII', 0x0107, 0, len(data), 0, 0, base, base, base + len(data))
# section header: name, paddr, vaddr, size, file offset, relptr, lnnoptr, nreloc, nlnno, flags
sh = struct.pack('>8sIIIIIIHHI', b'.text', base, base, len(data), hdr_size, 0, 0, 0, 0, 0x20)
open(dst, 'wb').write(fh + ah + sh + data)
