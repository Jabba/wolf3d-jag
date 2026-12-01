#!/usr/bin/env bash
# Console UI check (CONSOLE_UI headless build): scripted pad input through the
# menus and a save/continue cycle; screenshots are compared with reference
# hashes (tests/ui-hashes-<variant>.txt) and with each other.
#
# Usage: tests/ui-check.sh [binary] [datadir] [reference]
#        UPDATE=1 tests/ui-check.sh ...   (re-record the reference)
#        KEEP=dir tests/ui-check.sh ...   (keep the screenshots)
# Keys are PC scan codes as the Jaguar pad sends them (src/jag/plat_jag.c):
# 0x01 Option(Esc) 0x1d A(Ctrl) 0x38 C(Alt) 0x48/0x50/0x4b/0x4d D-pad.
#
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
bin="$(realpath "${1:-$root/build/console/wolf3d-headless}")"
data="${2:-$root/data/wl1}"
ref="${3:-$root/tests/ui-hashes-wl1.txt}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
fail=0

# script helpers: key NAME at time T (down for 100 ms)
press() { echo "$1 key $2 1" >> "$3"; echo "$(( $1 + 100 )) key $2 0" >> "$3"; }
shot()  { echo "$1 shot $tmp/$2.ppm" >> "$3"; }
run()   { # run SCRIPT NVRAM ARGS...
    local script="$1" nv="$2"; shift 2
    (cd "$data" && WOLF_NVRAM="$nv" WOLF_INPUT="$script" timeout 30 "$bin" --configdir "$tmp/" "$@" \
        > "$tmp/run.log" 2>&1) || true
}
same() { # same A B MESSAGE
    if cmp -s "$tmp/$1.ppm" "$tmp/$2.ppm"; then echo "  ok: $3"; else echo "  FAIL: $3"; fail=1; fi
}
differ() {
    if cmp -s "$tmp/$1.ppm" "$tmp/$2.ppm"; then echo "  FAIL: $3"; fail=1; else echo "  ok: $3"; fi
}

# 1. the menus, blank EEPROM
s="$tmp/menus.txt"; : > "$s"
press 3000 0x01 "$s";  shot 6000 main "$s"
press 7000 0x50 "$s";  press 8000 0x1d "$s";  shot 11000 sound "$s"
press 12000 0x48 "$s"; press 13000 0x1d "$s"; shot 17000 volume "$s"     # Volume (up wraps)
press 18000 0x4b "$s"; shot 19000 volume2 "$s"
press 19500 0x01 "$s"; press 21000 0x01 "$s"
press 23000 0x50 "$s"; press 24000 0x1d "$s"; shot 27000 control "$s"
press 28000 0x1d "$s"; shot 30000 control2 "$s"                          # next pad layout
press 31000 0x48 "$s"; press 32000 0x1d "$s"; shot 35000 padhelp "$s"     # Pad Controls
press 36000 0x1d "$s"; press 39000 0x38 "$s"; shot 42000 back "$s"        # C = back
run "$s" "$tmp/nv-menus.bin" --nowait
differ volume volume2 "volume slider moves"
differ control control2 "pad layout changes"

# 2. save data: a level start writes the checkpoint; a new run continues it
s="$tmp/level.txt"; : > "$s"; shot 8000 level "$s"
run "$s" "$tmp/nv.bin" --tedlevel 3 --hard
s="$tmp/cont.txt"; : > "$s"
press 3000 0x01 "$s"; shot 6000 main-saved "$s"
press 7000 0x50 "$s"; press 7300 0x50 "$s"; press 7600 0x50 "$s"
press 8500 0x1d "$s"; shot 16000 continued "$s"
run "$s" "$tmp/nv.bin" --nowait
differ main main-saved "Continue enabled with a checkpoint"
same level continued "Continue restarts the saved level"

# 3. a corrupt EEPROM gives the defaults (no Continue)
cp "$tmp/nv.bin" "$tmp/nv-bad.bin"
printf '\x00' | dd of="$tmp/nv-bad.bin" bs=1 seek=40 conv=notrunc status=none
s="$tmp/bad.txt"; : > "$s"; press 3000 0x01 "$s"; shot 6000 main-bad "$s"
run "$s" "$tmp/nv-bad.bin" --nowait
same main main-bad "corrupt EEPROM: defaults"

# reference hashes of every screenshot
(cd "$tmp" && md5sum *.ppm | awk '{print $2, $1}' | sort) > "$tmp/hashes.txt"
if [ "${UPDATE:-}" = 1 ] || [ ! -f "$ref" ]; then
    cp "$tmp/hashes.txt" "$ref"
    echo "  recorded $(basename "$ref")"
elif ! diff -u "$ref" "$tmp/hashes.txt"; then
    echo "  FAIL: screenshots differ from $(basename "$ref") (UPDATE=1 to accept)"
    fail=1
fi
# KEEP=dir: keep the screenshots
if [ -n "${KEEP:-}" ]; then mkdir -p "$KEEP"; cp "$tmp"/*.ppm "$KEEP"/; fi

if [ "$fail" = 0 ]; then echo "OK: console UI"; else echo "FAIL: console UI"; exit 1; fi
