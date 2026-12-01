# Step 15 — Menus, HUD & Screens

## Goal

All non-3D screens (control panel, intermissions, help/text pages, high
scores, status bar) work with the joypad, on a TV, and without PC-specific
options.

## Progress (2026-11-29)

Console menus are behind `CONSOLE_UI` (on for the Jaguar; `make
host-console` builds the host game with them); the code is in
`src/wl_menu_console.c`, with small `#ifdef`s in `wl_menu.c`.

- Main menu without "Quit"; Option/C on the main menu returns to the game
  or the demos.
- Sound: Sound Effects / Digitized Sounds / Music on-off, Volume (two
  sliders, 0..9; `SD_SetVolumes`, music via `plat_music_volume`).
- Control: Pad Layout (3 presets for fire/open/strafe, via `buttonscan`),
  Always Run, Crosshair, Pad Controls (a help page with every button).
- Menus: A/B select, C/Option back; the bottom hint picture (PC keys) is
  replaced by "D-pad Move  A Select  C Back"; Yes/No prompts name A and C;
  the view-size screen names the pad buttons.
- Name entry (high scores): Wolf4SDL's D-pad picker (up/down letter,
  left/right move, A done); B deletes, C cancels; keypad digits type.
- The keyboard help pages (`wl_text.c`) only open with F1, which the pad
  does not have: the Pad Controls page replaces them. Sign-on art is not
  built, the order screen is never shown (no Quit), and `Quit()` errors go
  to the on-screen error (`jag_fatal`).
- Headless test tool: `WOLF_INPUT=<script>` feeds keys and saves screenshots
  (`src/host/plat_headless.c`), used to check every menu screen.
- Not yet persistent: layout, volumes, always-run (EEPROM: step 16).
- Still to check on BigPEmu/hardware: status bar, TV safe area, view size
  default, intermission timing (the items below).

## Tasks

- [ ] **Control panel (`wl_menu.c`)**:
  - [x] remove: sound card selection (AdLib/SB/SoundSource/PC speaker),
        mouse/joystick enable & sensitivity, keyboard/mouse/joystick
        customisation, "Quit" (or turn into "Reset" → title), and any
        Wolf4SDL desktop additions (resolution, fullscreen, etc.)
  - [x] add: control preset selection (step 08), always-run toggle,
        music/SFX volume
  - [ ] Save/Load Game menus: rework for the EEPROM model (step 16) — *in step 16* —
        "Continue from level start" instead of 10 free save slots
  - [x] confirm dialogs: map Y/N to A/B
  - [x] navigation entirely via D-pad + A (select) + B/Option (back)
- [x] **Text entry**: high-score names via the pad character picker
      (step 08).
- [ ] **Help/text screens (`wl_text.c`)**: the help pages describe keyboard
      controls; replace the controls page text with a Jaguar pad layout
      (text lives in the game data; override the relevant page in
      `mkpak`, or render a custom page in code). Also review the "order
      info" text in shareware — consider skipping those pages.
- [ ] **Status bar & HUD**: verify `DrawFace`, `DrawHealth`, ammo, keys,
      weapon pics render in the 8bpp framebuffer every frame (or only on
      change — with full-frame double buffering, redraw into both buffers on
      change).
- [ ] **TV safe area**: check the status bar and menu edges aren't cut off on
      CRTs (the view is 320x200 inside a 320x240 NTSC raster — borders give
      some room; add a vertical offset option if needed).
- [ ] **View size**: keep the in-game view size option (it doubles as a
      performance setting); pick a sensible default after step 17.
- [ ] **Intermission & end screens (`wl_inter.c`)**: verify timing,
      `IN_UserInput` waits, ratio counting sounds.
- [x] Remove the sign-on screen (its art, `signon.cpp`, is excluded from
      the build in step 02 and deleted in step 20 — go straight to the title pic), the `UPLOAD` "order now" exit
      screen, and route `Quit()` error messages to the on-screen error.

## Deliverables

- Every menu path reachable and usable with the pad.

## Done when

A tester who never saw the PC version can start a game, change options,
see help, enter a high score and resume from a checkpoint using only the
pad.

## Risks

- Menu code checks raw scancodes in many places; the synthesised
  `Keyboard[]` from step 08 should cover them — grep for `sc_` to find any
  missed paths.
