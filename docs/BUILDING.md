# Building wolf3d-jag

Tested on Ubuntu 24.04 (x86_64). Toolchain versions verified 2026-11-27.

## Toolchain overview

| Tool | Version | Purpose |
|---|---|---|
| `m68k-elf-gcc` | GCC 15.3.0, default CPU 68000, C only | 68000 game code |
| `m68k-elf` binutils | 2.46.1 | GNU as / ld / objcopy |
| newlib | 4.6.0.20260123 (built for 68000) | C library (string, stdio formatting, malloc) |
| `rmac` | 2.4.4 (`4ec500c7`) | JRISC (GPU/DSP) assembler, ELF output (`-fe`) |
| `rln` | 1.7.x (`f9a03fe3`) | Atari linker; **not used** by our build (it only reads a.out objects), kept for reference |
| BigPEmu | 1.221 (Linux64) | reference emulator |
| Virtual Jaguar Rx | git `087e9e38` | debugging emulator |

### Why not the jaguar-sdk toolchain?

`github.com/cubanismo/jaguar-sdk` builds GCC 3.4.6 targeting a.out so its
objects can be linked by `rln`/`aln`. We use a current GCC instead (better
code, C99/C11, modern warnings) and link with GNU `ld` and our own linker
script (`src/jag/rom.ld`). `rmac -fe` emits ELF objects that GNU `ld` links
directly, so GPU/DSP code fits into the same pipeline. The jaguar-sdk is
still useful for its documentation (`jaguar/docs/dev/`, the scanned Atari
manuals) and register definitions.

## 1. Host packages

```sh
sudo apt install build-essential git wget texinfo cmake libsdl2-dev \
    qtbase5-dev libdwarf-dev libelf-dev zlib1g-dev \
    qemu-user gcc-m68k-linux-gnu python3
```

- `libsdl2-dev` — host backend (step 03)
- `qemu-user`, `gcc-m68k-linux-gnu` — big-endian test build (step 04)
- `qtbase5-dev`, `libdwarf-dev`, `libelf-dev` — Virtual Jaguar Rx

## 2. Cross toolchain (no root needed)

```sh
tools/toolchain/build-toolchain.sh            # installs to ~/jaguar/toolchain
# or: tools/toolchain/build-toolchain.sh /opt/jaguar
```

Takes ~20–40 minutes. Versions are pinned at the top of the script
(`RMAC_URL`/`RLN_URL` select another remote or a local clone; the default
server asked for a login as of 2026-12-09, see "Docker build" below). The
Makefile looks for the toolchain in `~/jaguar/toolchain`; override with
`make JAGTC=/path/to/prefix`.

## 3. Emulators

**BigPEmu** (reference — "does it work" is decided here or on hardware):

```sh
mkdir -p ~/jaguar/emulators/bigpemu && cd ~/jaguar/emulators
wget https://www.richwhitehouse.com/jaguar/builds/BigPEmu_Linux64_v1221.tar.gz
tar xzf BigPEmu_Linux64_v1221.tar.gz -C bigpemu
~/jaguar/emulators/bigpemu/bigpemu/bigpemu build/hello.j64
```

(Also on Flathub as `com.richwhitehouse.BigPEmu`.)

**Virtual Jaguar Rx** (debugger: 68000/GPU/DSP disassembly, memory views):

```sh
cd ~/jaguar/emulators
git clone https://github.com/djipi/Virtual-Jaguar-Rx.git vjrx
cd vjrx && mkdir build && cd build
# Ubuntu's libdwarf has no CMake config; pass its paths by hand:
CXXFLAGS=-I/usr/include/libdwarf cmake .. -DCMAKE_BUILD_TYPE=Release \
    "-DCMAKE_CXX_STANDARD_LIBRARIES=-ldwarf -lelf -lz"
cmake --build . -j"$(nproc)"
./virtualjaguar /path/to/build/hello.j64 --no-bios --gpu
```

On a Wayland desktop run it with `QT_QPA_PLATFORM=xcb` if the window
misbehaves.

Virtual Jaguar is less accurate: confirm anything timing-sensitive
(GPU/Blitter/DSP) on BigPEmu or real hardware.

## 4. Build

The short way, from your own game data:

```sh
make rom DATA=path/to/your/wolf3d/files    # -> build/wolf3d-wl1.j64
```

`tools/checkdata.py` finds the eight data files (any case), checks their
version against the known checksums (shareware v1.4; it warns about other
versions) and links them into `build/data/`. Only WL1 builds so far; WL6 and
Spear of Destiny data are recognised and refused with a message.

### Docker build (no local toolchain)

Everything in one container, from your shareware data to the ROM:

```sh
tools/docker-rom.sh path/to/your/wolf3d/files [outdir]   # -> build/docker/wolf3d-wl1.j64
```

The first run builds the cross toolchain inside the image (a few minutes to
half an hour depending on the CPU, cached afterwards). The data directory
is mounted read-only when the container runs and never copied into the image (`.dockerignore` also keeps
`data/`, game files and ROMs out of the build context). Only the shareware
episode (WL1) is accepted, and textured floors/ceilings are not built
(`FLOORS` is forced off).

rmac comes from the [jaguar-sdk](https://github.com/cubanismo/jaguar-sdk)
image (`cubanismo/jaguar-sdk`, pinned by digest in the `Dockerfile`): the
upstream rmac server (`tiddly.mooo.com`) asked for a login as of 2026-12-09,
and the SDK pins the same rmac revision (2.4.4, `4ec500c7`). Its binary
produces a byte-identical ROM (checked 2026-12-09). To build rmac from a
local clone instead: `RMAC_SRC=~/jaguar/toolchain-build/rmac
tools/docker-rom.sh ...`. rln is not in the image (the build doesn't use it).

The toolchain smoke test:

```sh
make jag-hello        # -> build/hello.j64
```

The hello ROM sets the background blue from C, then starts a GPU program
(`src/jag/hello/hello_gpu.s`) that turns it **red**. Red = 68000 C code,
rmac GPU code, linking and GPU start all work; blue = the GPU part failed.

### Notes on the toolchain

- `m68k-elf` symbols have **no leading underscore**: an assembly label
  `foo` is `foo` in C (not `_foo` as in a.out-based Jaguar sources).
- rmac: assemble with `rmac -fe`. Put GPU/DSP code in `.data` (it is copied
  to GPU/DSP RAM at run time) and switch back with `.68000` + `.data`.
  `.org $F03000` makes labels absolute GPU addresses.
- Cartridge images: `src/jag/rom.ld` places the 8 KB header at `$800000`
  (entry point at `$800404`) and code at `$802000`; `objcopy -O binary`
  produces the `.j64`, padded with `$FF` to 1, 2, 4 or 6 MB.

## 5. Host build (Linux)

Game data: copy your data files into `data/wl1/` with **lower-case** names
(`vswap.wl1`, `gamemaps.wl1`, ...). `data/` is gitignored; never commit it.

```sh
make host                # build/wolf3d-host (SDL2 window + sound)
make host-headless       # build/wolf3d-headless (no window, virtual clock)
make test-demos          # built-in demos must match tests/demo-hashes-wl1.txt
make SANITIZE=1 BUILD=build/asan host host-headless   # ASan + UBSan

cd data/wl1 && ../../build/wolf3d-host            # play
cd data/wl1 && ../../build/wolf3d-host --demotest # demo loop
```

Keys as in the PC version (arrows, Ctrl fire, Alt strafe, Space open,
Shift run, Esc menu); Alt+Enter toggles fullscreen. Config and save games go
to `~/.wolf3d-jag` (`--configdir` to change). The AdLib sound effects and
music play only from a pack (`--pak`, rendered PCM as on the Jaguar); without one they are silent.

`make host-console` builds the host game with the Jaguar's console menus
and EEPROM save data (`~/.wolf3d-jag/nvram.bin`).

```sh
make test                # every host check: unit, demos (x86 + m68k), pack, raycast, menus
```

## 6. Asset pack and ROM test

```sh
make pak         # build/assets-be.pak (Jaguar byte order) from $(DATA)
make pak-host    # build/assets-le.pak for x86 host builds
make test-pak    # demos from the packs only, x86 + m68k (QEMU)
make romtest     # build/romtest.j64: green screen = pack in ROM is valid
build/wolf3d-host --pak build/assets-le.pak       # play from a pack
```

`DATA=path` selects another data directory (default `data/wl1`). Packs and
ROMs contain game data: never commit or share them. Format:
`docs/PAKFORMAT.md`.

## 7. Jaguar game ROM

```sh
make jag          # build/wolf3d.j64: the game + the pack from $(DATA)
~/jaguar/emulators/bigpemu/bigpemu/bigpemu build/wolf3d.j64
```

The ROM contains the game data from `$(DATA)`: never share it.

Debug and test ROMs (each in its own build directory):

| Target | |
|---|---|
| `make jag-fast` | no intro screens, straight into the demos (for slow emulators) |
| `make jag-demotest` | checks every demo frame against `tests/demo-hashes-wl1.txt` |
| `make jag-raycheck` | GPU raycast vs the C reference every frame |
| `make jag-profile` | frame-time breakdown on screen |
| `make jag-memtest` | loads every map, shows free RAM |
| `make jag-eetest` | EEPROM write/read-back test |

## 8. Engine options

`make rom FLOORS=1 DATA=...` builds textured floors and ceilings in
`build/floors` (`FLOORCEIL` table, `IMPORT_WALLS` for textures from other
data): see [FLOORS.md](FLOORS.md).

## Real hardware (optional)

Not tested yet. Options: Skunkboard + `jcp` (in jaguar-sdk,
`tools/src/jcp`, needs `libusb-dev`), or a Jaguar GameDrive (copy the `.j64`
to its SD card). The `.j64` has no encrypted boot header: the Jaguar's boot
ROM only starts a cartridge with one, so it runs through a flash cartridge
or loader that boots it, not from a plain EPROM cartridge. Emulators skip
the check.
