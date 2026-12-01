#!/usr/bin/env bash
# Run the built-in demos headless and compare the per-frame game-state hashes
# with the reference (tests/demo-hashes-<variant>.txt).
#
# Usage: [RUNNER=...] [GAMEARGS=...] tests/demo-check.sh [binary] [datadir] [reference]
# The reference was made with upstream Wolf4SDL 20251124 (commit b7daeaa in
# this repo, plus wl_tichash) running at 320x200: see docs/plans/03-*.md.
#
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
bin="$(realpath "${1:-$root/build/wolf3d-headless}")"
data="${2:-$root/data/wl1}"
ref="$(realpath "${3:-$root/tests/demo-hashes-wl1.txt}")"
# per-frame image checksums (headless backend), if a reference exists
fref="${ref/demo-hashes/frame-hashes}"

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

# fresh config dir: the defaults (not a user's config) must be used
# RUNNER: optional command prefix, e.g. "qemu-m68k -L /usr/m68k-linux-gnu"
# GAMEARGS: extra game options, e.g. "--pak /path/assets.pak"
(cd "$data" && WOLF_TICLOG="$tmp/hashes.txt" WOLF_FRAMELOG="$tmp/frames.txt" ${RUNNER:-} "$bin" --demotest --configdir "$tmp/" ${GAMEARGS:-} \
    > "$tmp/run.log" 2>&1) || { cat "$tmp/run.log"; echo "FAIL: game exited with an error"; exit 1; }

if cmp -s "$tmp/hashes.txt" "$ref"; then
    grep '^end' "$ref" | sed 's/^/  /'
    echo "OK: all demos match $(basename "$ref")"
else
    diff "$ref" "$tmp/hashes.txt" | head -5 || true
    echo "FAIL: demo hashes differ from $(basename "$ref")"
    exit 1
fi

if [ -f "$fref" ] && [ -s "$tmp/frames.txt" ]; then
    if cmp -s "$tmp/frames.txt" "$fref"; then
        echo "OK: all $(wc -l < "$fref") frames match $(basename "$fref")"
    else
        diff "$fref" "$tmp/frames.txt" | head -5 || true
        echo "FAIL: frame images differ from $(basename "$fref")"
        exit 1
    fi
fi
