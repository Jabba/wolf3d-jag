#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Container entry point (Dockerfile): build the ROM from the shareware data
# in /data and copy it to /out. Textured floors/ceilings are not built
# (FLOORS is forced off: they need wall textures the shareware data lacks).
set -eu

if [ ! -d /data ] || [ -z "$(ls -A /data 2>/dev/null)" ]; then
    echo "error: mount your Wolfenstein 3D shareware files at /data" >&2
    echo "       (use tools/docker-rom.sh PATH/TO/WOLF3D)" >&2
    exit 1
fi
if [ ! -d /out ] || [ ! -w /out ]; then
    echo "error: mount a writable output directory at /out" >&2
    exit 1
fi

# checkdata.py (via `make rom`) accepts only the shareware episode (WL1)
make -j"$(nproc)" rom DATA=/data JAGTC=/opt/jaguar FLOORS= IMPORT_WALLS=
cp build/wolf3d-wl1.j64 /out/
echo "Written: wolf3d-wl1.j64 (contains your game data: do not share it)"
