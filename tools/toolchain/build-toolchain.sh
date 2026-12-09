#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build the wolf3d-jag cross toolchain into $PREFIX (default ~/jaguar/toolchain):
#   m68k-elf binutils + gcc (C only, default CPU 68000) + newlib, rmac, rln.
# No root needed. GMP/MPFR/MPC are built in-tree via gcc's download_prerequisites.
# Usage: tools/toolchain/build-toolchain.sh [PREFIX]
# Environment: JOBS, WORK (build directory), RMAC_URL / RLN_URL (another git
# remote or a local clone; the pinned revisions are checked out either way),
# JRISC_TOOLS (default "rmac rln"; the build only needs rmac; empty: neither).
set -euo pipefail

PREFIX="${1:-$HOME/jaguar/toolchain}"
WORK="${WORK:-$HOME/jaguar/toolchain-build}"
JOBS="${JOBS:-$(nproc)}"
TARGET=m68k-elf

BINUTILS_VER=2.46.1
GCC_VER=15.3.0
NEWLIB_VER=4.6.0.20260123
RMAC_URL=${RMAC_URL:-http://tiddly.mooo.com:5000/rmac/rmac.git}
RMAC_REV=4ec500c724c2a63a25de142c08f909cc306493cc   # rmac 2.4.4
RLN_URL=${RLN_URL:-http://tiddly.mooo.com:5000/rln/rln.git}
RLN_REV=f9a03fe338b3b9c60503edae76ee40d84fc17355    # rln 1.7.x
JRISC_TOOLS=${JRISC_TOOLS-rmac rln}

mkdir -p "$WORK" "$PREFIX"
cd "$WORK"
export PATH="$PREFIX/bin:$PATH"

fetch() { [ -f "$(basename "$1")" ] || wget -q "$1"; }
fetch "https://ftp.gnu.org/gnu/binutils/binutils-$BINUTILS_VER.tar.xz"
fetch "https://ftp.gnu.org/gnu/gcc/gcc-$GCC_VER/gcc-$GCC_VER.tar.xz"
fetch "https://sourceware.org/pub/newlib/newlib-$NEWLIB_VER.tar.gz"

[ -d "binutils-$BINUTILS_VER" ] || tar xf "binutils-$BINUTILS_VER.tar.xz"
[ -d "gcc-$GCC_VER" ] || tar xf "gcc-$GCC_VER.tar.xz"
[ -d "newlib-$NEWLIB_VER" ] || tar xf "newlib-$NEWLIB_VER.tar.gz"
(cd "gcc-$GCC_VER" && [ -e gmp ] || ./contrib/download_prerequisites)

echo "== binutils"
mkdir -p build-binutils && cd build-binutils
[ -f Makefile ] || "../binutils-$BINUTILS_VER/configure" --prefix="$PREFIX" \
    --target=$TARGET --disable-nls --disable-werror --disable-gdb --disable-sim
make -j"$JOBS" && make install
cd ..

echo "== gcc (stage 1, no libc)"
mkdir -p build-gcc && cd build-gcc
[ -f Makefile ] || "../gcc-$GCC_VER/configure" --prefix="$PREFIX" \
    --target=$TARGET --with-cpu=68000 --disable-multilib \
    --enable-languages=c --with-newlib --without-headers \
    --disable-nls --disable-libssp --disable-threads --disable-shared \
    --disable-libquadmath --disable-libgomp --disable-libatomic
make -j"$JOBS" all-gcc all-target-libgcc
make install-gcc install-target-libgcc
cd ..

echo "== newlib"
mkdir -p build-newlib && cd build-newlib
[ -f Makefile ] || "../newlib-$NEWLIB_VER/configure" --prefix="$PREFIX" \
    --target=$TARGET --disable-multilib --disable-nls \
    --disable-newlib-supplied-syscalls --enable-newlib-reent-small \
    --disable-newlib-fvwrite-in-streamio --disable-newlib-wide-orient \
    --enable-newlib-nano-malloc --enable-lite-exit \
    CFLAGS_FOR_TARGET="-O2 -m68000"
make -j"$JOBS" && make install
cd ..

echo "== $JRISC_TOOLS"
for t in $JRISC_TOOLS; do
    url_var="${t^^}_URL"; rev_var="${t^^}_REV"
    [ -d "$t" ] || git clone -q "${!url_var}" "$t"
    (cd "$t" && git checkout -q "${!rev_var}" && make -s -j"$JOBS" && install -m755 "$t" "$PREFIX/bin/")
done

echo "== done: $PREFIX"
"$PREFIX/bin/$TARGET-gcc" --version | head -1
"$PREFIX/bin/$TARGET-ld" --version | head -1
