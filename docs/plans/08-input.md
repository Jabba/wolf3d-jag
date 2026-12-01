# Step 08 — Input

## Goal

The Jaguar joypad drives the game through id's existing input API
(`IN_ReadControl`, `buttonstate[]`, `Keyboard[]`, `LastScan`, `IN_Ack`), so
menus and gameplay code need minimal changes.

## Background

The Jaguar pad has D-pad, **A B C**, **Pause**, **Option**, and a 12-key
keypad (0–9, *, #). It is read by writing a row select to `JOYSTICK`
(`$F14000`) and reading `JOYSTICK`/`JOYBUTS` for four rows. Two ports;
use port 1 (optionally support Team Tap later — not needed).

## Default control mapping (gameplay)

| Pad | Action (`buttonstate`) |
|---|---|
| D-pad up/down | move forward/back |
| D-pad left/right | turn |
| C + left/right | strafe (`bt_strafe`) |
| A | fire (`bt_attack`) |
| B | use / open door (`bt_use`) |
| C (held, moving) | run (`bt_run`) — or make run default with option |
| keypad 1–4 | select knife / pistol / machine gun / chain gun |
| keypad * / # | previous / next weapon |
| Option | open menu (`Esc`) |
| Pause | pause |

Allow choosing between 2–3 presets in the options menu (e.g. A/B/C swapped,
"always run").

## Tasks

- [x] `src/jag/jag_input.c`: read both pads once per VBL in the interrupt
      handler (debounced bitmask `paddown`, `padpressed` edges).
- [x] Finish `id_in.c` (started in step 03):
  - [x] no SDL events, mouse or joystick code left
  - [x] `IN_ReadControl` fills `ControlInfo` from the pad (dx/dy, buttons)
  - [x] synthesise `Keyboard[sc_*]` and `LastScan` for code that checks
        keys directly (menus: `sc_UpArrow`, `sc_Enter`, `sc_Escape`, `sc_Y`,
        `sc_N`; debug keys)
  - [x] `IN_Ack`, `IN_CheckAck`, `IN_UserInput`: any button
- [x] `wl_play.c` `PollControls` / `PollKeyboard*` / `PollJoystick*` /
      `PollMouse*`: route all to a single `PollJaguarPad`; remove mouse
      paths. Wolf4SDL's joystick-hat and button-mapping code can serve as a
      model for digital D-pad handling.
- [~] Text entry (high-score name, save names): replace with a pad-driven
      character picker (D-pad to change letter, A to accept) — shared helper
      used by step 15/16.
- [~] Debug cheats: map the original key combos (e.g. `sc_Tab`+ keys) to
      keypad sequences behind a `DEBUG` define.
- [x] Host backend: map keyboard to the same pad bitmask so both builds share
      `PollJaguarPad`.

## Outcome (2026-11-28)

- Approach from step 03: the game keeps its keyboard input model; the
  Jaguar backend turns pad buttons into PC key events (`plat_jag.c`), the
  pad is read every VBL (`jag_input.c`). Menus, gameplay and `IN_Ack` work
  unchanged; no `PollJaguarPad` needed. Mapping: D-pad = arrows, A = Ctrl
  (fire/select/yes), B = Space (open/select), C = Alt (strafe/back/no),
  Option = Esc, Pause, keypad 1-9, 0 = Shift (run), # = Enter, * = Tab.
- Verified in BigPEmu: menus navigable, new game, movement, doors, firing.
- `[~]` Text entry (high-score names, save names) → step 15/16; debug key
  combos → step 15. Presets / "always run" exist in the upstream menus.

## Deliverables

- Menus navigable and gameplay controllable with the pad (on host via keys,
  on Jaguar via real pad in emulator/hardware).

## Done when

Every menu and in-game action can be performed with the pad alone; demo
recording (`bt_` state stream) still works.

## Risks

- Original movement uses analog-ish mouse/joystick deltas; tune D-pad turn
  speed and acceleration so the game feels right at 60 Hz input sampling.
