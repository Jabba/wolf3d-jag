# Step 17 — Performance Tuning

## Goal

Reach the target frame rate (≥ 20 fps at full view size on NTSC, ideally
30 fps at a slightly reduced view) with stable timing, using measurements
rather than guesses.

## Tasks

- [ ] Instrumentation:
  - [x] frame timer using a Jerry timer or the VBL/line counter (`VC`);
        record per-phase times (game logic, raycast, wall draw, sprite list,
        sprite draw, HUD, wait-for-flip)
      *Done:* `make jag-profile` overlay (G V C W S P T, 0.1 ms units).
  - [ ] on-screen perf overlay toggled by a keypad combo; optional console
        log on Skunkboard
      *Open:* the overlay is a build option, not toggled at run time.
- [ ] Benchmark scenes: fixed set of map positions (save as debug
      "teleport" presets) + the four demos in timedemo mode (run demos as
      fast as possible and report average fps).
- [ ] Optimisation candidates (apply in order of measured benefit):
  - [x] overlap: 68000 runs game logic for frame N+1 while GPU renders N
        (requires double-buffered render input struct)
  - [x] wall textures in DRAM instead of ROM (step 09 cache)
  - [ ] Blitter vs GPU for wall columns / floor+ceiling fill (step 11 B)
  - [ ] column doubling ("low detail") option: cast 160 rays, draw 2-pixel
        columns
  - [x] GPU code layout to avoid overlay reloads; keep hot tables in GPU
        local RAM
      *Done:* everything fits in GPU RAM; hot state in GPU-local variables.
  - [ ] reduce 68000 bus traffic during GPU passes (68000 cycles steal bus
        time); move `DrawScaleds` visibility calc to the GPU if the 68000 is
        the bottleneck
      *Partly:* the sprite column loop moved to the GPU (cmd 4); `DrawScaleds` visibility still on the 68000.
  - [ ] status bar: only redraw changed elements; copy into both buffers
  - [ ] compiler: `-O2` vs `-Os` per file, hand-written 68000 asm for the
        few remaining hot C routines (`MoveObj`, `ClipMove`, `T_Chase`
        only if the profiler says so)
- [ ] Frame pacing: lock to 30/20 fps on NTSC (every 2nd/3rd VBL) to avoid
      uneven motion; game logic stays on 70 Hz tics regardless.
- [ ] PAL: confirm 25/16.7 fps lock behaviour and correct game speed.

## Deliverables

- `docs/perf-report.md` with before/after numbers per optimisation.
  *Done as* `docs/perf-baseline.md` (results) and `docs/plans/17a-optimization-strategies.md` (plans, status).

## Done when

Target frame rate is met in the benchmark scenes on BigPEmu **and** real
hardware (if available), with demos still in sync.

## Risks

- Emulators are not cycle-exact for bus contention; final numbers must come
  from hardware.
