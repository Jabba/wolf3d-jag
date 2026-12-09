#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build the Jaguar ROM in Docker from Wolfenstein 3D shareware data.
#
#   tools/docker-rom.sh PATH/TO/WOLF3D [OUTDIR]
#
# PATH/TO/WOLF3D holds the eight shareware v1.4 files (*.WL1, any case).
# The ROM is written to OUTDIR (default: build/docker) as wolf3d-wl1.j64.
# Floors/ceilings are not built. The first run builds the cross toolchain in
# the image (a few minutes to half an hour); later runs reuse it.
#
# Environment:
#   RMAC_SRC  build rmac from this local git clone instead of taking the
#             binary from the jaguar-sdk image (cubanismo/jaguar-sdk)
#   IMAGE     image name (default wolf3d-jag-build)
set -euo pipefail

usage() { sed -n '3,15p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-1}"; }
[ $# -ge 1 ] && [ $# -le 2 ] || usage
case "$1" in -h|--help) usage 0;; esac

data=$1
[ -d "$data" ] || { echo "error: $data is not a directory" >&2; exit 1; }
data=$(cd "$data" && pwd)
repo=$(cd "$(dirname "$0")/.." && pwd)
out=${2:-$repo/build/docker}
mkdir -p "$out"
out=$(cd "$out" && pwd)
image=${IMAGE:-wolf3d-jag-build}

rmac=(--build-arg RMAC=sdk)
if [ -n "${RMAC_SRC:-}" ]; then
    [ -d "$RMAC_SRC/.git" ] || { echo "error: $RMAC_SRC is not a git clone" >&2; exit 1; }
    rmac=(--build-arg RMAC=src --build-context rmac-clone="$(cd "$RMAC_SRC" && pwd)")
fi

docker build -t "$image" "${rmac[@]}" "$repo"
docker run --rm --user "$(id -u):$(id -g)" \
    -v "$data":/data:ro -v "$out":/out "$image"
echo "ROM: $out/wolf3d-wl1.j64"
