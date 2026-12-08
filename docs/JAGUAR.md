# Jaguar hardware notes

Facts the port relies on, with where they were checked. "VJ" = Virtual
Jaguar Rx, "BPE" = BigPEmu. Register names as in Atari's `jaguar.inc`.

## Boot and memory

- The boot ROM jumps to the longword at `$800404`; `$800400` holds the ROM
  bus configuration (`$04040404` = 32-bit, slowest). Code starts at
  `$802000` (`src/jag/rom.ld`).
- 2 MB DRAM at `$000000`; 68000 vectors at `$0`–`$3FF`, installed at run
  time by `jag_init()`. Stack at the top of DRAM (64 KB), heap below it.
- The boot ROM (or the emulators' HLE boot) sets the video timing (HP, VP,
  ...). The port only sets VMODE and the display window.

## Video

- 320x200 window, 4 pixel clocks per pixel (`PWIDTH4`): `HDB1/HDB2 =
  HMID - 640 - 16`, end = HDB + 1280, `VDB = VMID - 200`, `VDE = VDB + 400`
  (half-lines). HMID/VMID: NTSC 823/266, PAL 843/322 (`jaguar.inc`).
- The horizontal counter counts each half-line 0..HP separately; bit 10
  (`$400`) marks the second half. `HDE` (in the second half) is written as
  `(end - (HP+1)) | $400`, HP = 844 NTSC / 850 PAL. VJ treats it linearly
  (and showed the whole width with the wrong value); BigPEmu cut the picture
  at ~255 pixels until this was fixed.
- BigPEmu shows slightly less than 320 pixels; the image is shifted 4 pixels
  left (`JAG_HSHIFT`) so the overscan loss is even (`make jag-align`).
- NTSC/PAL: `JOYBUTS` bit 4 set = NTSC.
- Object list: one 8 bpp bitmap object (2 phrases) + stop object. The OP
  modifies the list while displaying, so the VBL interrupt copies it from a
  template every field. `OLP` takes the address with its halves swapped.
- 8 bpp bitmaps index the CLUT at `$F00400`; in RGB16 mode each entry is
  `RRRRR BBBBB GGGGGG`.

## Interrupts and timer

- All Tom interrupts reach the 68000 through vector 64 (`$100`).
- `INT1` (`$F000E0`): low byte enables, high byte clears pending; reading
  gives pending bits. After handling: write `INT1 = enables | pending<<8`,
  then `INT2 = 0` to resume the bus.
- Video interrupt when the half-line counter equals `VI` (VJ: also needs
  `VI > 0`). **`VI` must be odd**: in JagMCP (Tom's netlist) an even `VI`
  never interrupts; BigPEmu and VJ accept it. The port uses `VI = VDE | 1`.
- Jerry timer 1 (`JPIT1` prescaler, `JPIT2` divider): period =
  `(JPIT1+1) * (JPIT2+1)` system clocks (NTSC 26.590906 MHz, PAL
  26.593900 MHz). 70 Hz: NTSC 9/37986, PAL 7/47488.
- `J_INT` (`$F10020`): write high byte = clear pending, low byte = enable
  (`$0404` = clear + enable timer 1); read = pending latches. Forwarded to Tom
  as the Jerry interrupt (`C_JERENA`).
- **VJ quirk:** the Jerry timer interrupt does not set Tom's Jerry-pending
  bit in `INT1`; the handler checks `J_INT` itself.

## Exceptions

- **VJ quirk:** address errors push the short 3-word frame (SR, PC) instead
  of the 68000's 7-word bus/address error frame; the crash screen detects
  which one it got.

## GPU

- GPU local RAM `$F03000`–`$F03FFF`, written with 32-bit accesses only.
  Start: `G_PC = $F03000`, `G_CTRL = 1`.
- `movei` stores its two 16-bit halves swapped, so GPU code can't use
  ELF-relocated 68000 addresses. The port passes the mailbox address in the
  last GPU RAM longword (`$F03FFC`).

- **m68k GCC aligns `int32_t` and pointers to 2 bytes.** Every table the
  GPU reads with `load`/`store` must be `__attribute__((aligned(4)))`.

- **Division:** two `div` instructions back to back (the second dividing
  the first's quotient) gave results off by one in JagMCP; the floor code
  avoids GPU divisions (`docs/FLOORS.md`).
- GPU RAM is full (4084 of 4092 bytes): further GPU code is loaded as an
  overlay over the raycast code (`gpu_floor`).
- **GPU -> 68000 interrupt:** the GPU writes `G_CTRL` (`$F02114`) = 3
  (GPUGO | CPUINT) to raise Tom's GPU interrupt (`C_GPUENA` in `INT1`).
  The port does this when the GPU goes idle; the 68000 waits with
  `move #$2700,sr` / test / `stop #$2000`, so the interrupt cannot slip in
  between the test and the STOP. Polling a DRAM mailbox from the 68000
  instead cost about 40 ms per frame of GPU and Blitter time in JagMCP
  (bus traffic); the GPU also pauses between its own mailbox reads.

## 68000

- Only 16-bit `muls`/`mulu`/`divs`/`divu`: GCC turns 32-bit `*`, `/`, `%`
  into library calls (hundreds of cycles). Cast to `uint16_t` where the
  values fit, or use row pointers.
- A store through `byte *` may alias any global: in pixel loops, copy
  globals such as `curPitch` into locals, or GCC reloads them (and redoes
  the multiply) for every pixel.

## JagMCP (netlist-level emulator)

`../JagMCP` (built with g++ 14: `cmake --preset release -DJAG_BUILD_APP=OFF
-DCMAKE_CXX_COMPILER=g++-14`). No BIOS needed: `tools/j64tocoff.py` makes a
COFF stub that sets `MEMCON1 = $1865`, `MEMCON2 = $35CC` and jumps to the
cartridge's `_start`; run `jagmcp-cli start.cof --cart ROM.j64 --m68k --ntsc`
(or `--server`/`--batch` with `emu.load` for screenshots, breakpoints and
watchpoints). About 20 s of console time per minute of host time; use
`make jag-fast` (no intro/title screens, demos at once) for debugging runs.
JagMCP found two bugs that BigPEmu/VJ hid: the even `VI`, and GPU cmd 4
reading `wallheight` from the wrong mailbox slot (VJ's low RAM happened to
hold small values, so every sprite passed the wall test there). It also
showed where the GPU raycast ran off into main RAM (crashing BigPEmu):
with the player in the back tile of a north/south moving pushwall, `bt_sn`
jumped through r31 after the `MULN` macro had overwritten it (E1M1, the
wall to the secret elevator; the raycast test now always covers that tile).

## Verified

| | VJ | BPE | Hardware |
|---|---|---|---|
| boot ROM, console, VBL interrupt | yes | yes | |
| 320x200 window, colours, fades (`make jag`, `make jag-align`) | yes | yes | |
| 70 Hz timer, NTSC (1.166 tics/VBL over 21 s; BPE 1.167, seconds match a stopwatch) | yes | yes | |
| 70 Hz timer, PAL (1.398 tics/VBL) | yes | | |
| GPU mailbox round trip (BPE: 1082 OK, 0 failed) | yes | yes | |
| address error crash screen | yes | n/a ¹ | |

¹ BigPEmu only traps 68000 address errors in its developer build
(Windows-only download); the normal build executes the odd access.

## Cartridge EEPROM

128 bytes (64 x 16-bit words, 93C46-type serial EEPROM), from Atari's
register notes: any access to GPIO_0 `$F14800` clocks the chip (a write's
bit 0 is DI), any access to GPIO_1 `$F15000` ends a command (CS pulse), DO
is bit 0 of a JOYSTICK `$F14000` read. Commands are 9 bits: READ `1 10 a5..a0`,
EWEN `1 00 11xxxx`, WRITE `1 01 a5..a0` + 16 data bits, EWDS `1 00 00xxxx`;
data MSB first. After a write DO stays low while the chip programs (up to
~10 ms). Driver: `src/jag/jag_eeprom.c` (interrupts off during the bit
sequences); format: `docs/SAVEDATA.md`.
