# Performance baseline (step 10)

Reference for step 17. Measured with `make jag-profile` (overlay in the 3D
view, average over 16 frames), shareware demo 0, default view size, all
rendering on the 68000 in C (Wolf4SDL's renderer). Virtual Jaguar Rx,
NTSC, 2026-11-28. Virtual Jaguar's 68000 timing is approximate: repeat on
BigPEmu / hardware before drawing fine conclusions.

| Section | What | ms / frame | Share |
|---|---|---|---|
| C | clear ceiling/floor (`VGAClearScreen`) | 27 | ~3-4% |
| W | walls: raycast + texture columns (`WallRefresh`) | 480-580 | ~73% |
| S | sprites (`DrawScaleds`) | 16-43 | 2-6% |
| P | player weapon (`DrawPlayerWeapon`) | 70 | ~9% |
| F | flip: Blitter copy of the screen buffer to the display | 0.2 | ~0% |
| T | whole frame incl. game logic, input, status bar | 650-790 | |

About **1.3-1.5 fps** at full view size. Game logic and the rest take
roughly 70-100 ms per frame.

Notes:

- Before the Blitter copy, `plat_present()` copied 64 KB with the 68000
  (~24 ms per frame, estimated) and `VL_Present` copied another 64 KB for
  FizzleFade; both are gone (FizzleFade now reads the shown image once).
- Next: walls on the GPU (step 11), then sprites and the weapon (step 12);
  the clear is a candidate for a Blitter fill (step 17).

## Results after step 17 (2026-11-29)

Same conditions (Virtual Jaguar Rx, NTSC, demo 0, full view 304x152,
`make jag-profile`; overlay units 0.1 ms, the overlay's own drawing is not
counted). Earlier T values in this file included ~32 ms of overlay drawing.

| Field | What | ms / frame |
|---|---|---|
| G | waiting for the GPU at the start of the frame | 0.6-3.2 |
| V | flip (Blitter copy of the screen buffer) | 0.2 |
| C | clear ceiling/floor (Blitter) | 2.2 |
| W | raycast on the GPU (68000 waits) + posting the wall columns | 5.8-7.0 |
| S | sprite setup on the 68000 (statics ~2-3, actors ~2) | 3.0-6.0 |
| P | weapon + posting the shapes (mostly waiting for the walls) | 3.2-10 |
| T | whole frame | **30-32** |

About **31-33 fps** at full view (from ~2.6 fps at the start of step 17
and 1.3-1.5 fps at step 10). Moving pushwalls no longer use the 68000
raycast (they cost 100-240 ms per frame). Steps, each measured in Virtual
Jaguar (frame ms): 390 -> 92 (GPU raycast) -> 83 (unpacked structs) -> 66
(GPU/68000 overlap) -> 40 (overlay excluded from T; tighter GPU loops) ->
31 (GPU draws whole shapes). Details: `plans/17a-optimization-strategies.md`.

Still to do: confirm on BigPEmu/hardware (bus contention is approximate in
emulators), PAL, frame pacing.

## JagMCP, textured floors (2026-12-03 to 2026-12-05)

JagMCP models the chips at the gate level, including bus contention, so
its times are much higher than Virtual Jaguar's above and closer to the
real console. Measured with a `WOLF_PROFILE` + `JAG_FASTSTART` build
(`FLOORS=1`), reading `prof_time / prof_frames` over the same stretch of
the demos (frames 1700 to 2900 after power-on). The built-in demos run at
a fixed 4 tics per frame, so they never show more than 17.5 fps; normal
play has no such cap.

| step | ms / frame |
|---|---|
| 68000 polls the mailbox while the GPU works | 177 |
| 68000 sleeps with `STOP` until the GPU-idle interrupt | 130 |
| (same build, newer measuring window) | 103.1 |
| status bar copied by rows instead of pixel by pixel | 99.4 |
| GPU command queue: the 68000 overlaps floor, walls, sprites | 96.4 |

Without floors, the `STOP` change took the frame from 142 to 99.5 ms.

Where the 68000's time goes with floors (PC sampling, 2026-12-04, before
the queue): about 51 ms per frame asleep waiting for the GPU (walls +
floor 26, raycast 14, sprites 10), about 30 ms setting up the 3D view
(sprite setup `DrawScaleds` 12), about 19 ms of game logic (status bar 4.7,
actors 5, the rest spread thin). The GPU is now the limit.

2D screens: the fades did 768 32-bit multiplies and divisions per step and
took 2-3 s each; a full-screen picture took about 4 s to draw. Now a fade
takes about 0.5 s and a whole screen change (fade out, draw, fade in)
2-3 s instead of 6-8 s; power-on to the PG-13 screen 11 s -> 4.5 s.
