# Upstream provenance

The game code in `src/` (everything except `src/jag/`, `src/host/` and
`src/plat.h`) is imported from Wolf4SDL.

| | |
|---|---|
| Repository | https://github.com/fabiangreffrath/wolf4sdl (since renamed *Intenseflow*) |
| Tag | `20251124`, the last release under the Wolf4SDL name |
| Commit | `c475308d4a52d1ef4d6df4e049561d57c9dabd83` (2025-11-24) |
| Imported | 2026-11-27, verbatim (`git archive 20251124`), commit "Import Wolf4SDL 20251124 verbatim" |

## License

Wolf4SDL offers the id Software code under the id license (`license-id.txt`)
**or** the GPL (`license-gpl.txt`). This project uses the **GPL**
(GPL-2.0-or-later). The bundled OPL emulator at this tag is Nuked-OPL3
(`opl3.c`, LGPL-2.1-or-later, GPL-compatible); it may be used only in
host-side tools, never in the Jaguar build. `README.txt` at this tag still
mentions `dbopl.cpp`, which upstream replaced with `opl3.c` in commit
`ea05224`.

`signon.cpp` (embedded id sign-on artwork) was imported but never built; it
was deleted from the tree and the whole git history in step 20
(2026-12-01).

## Candidates considered

- **`lazd/wolf4sdl` @ `3d41ccce`** (2013, SDL 1.2): the copy in `wolf4sdl/`.
  It contains the non-GPL MAME OPL emulator and Dreamcast/GP2X/Mac/Windows
  code. Not used; the copy (`wolf4sdl/`) was removed from the tree and the
  git history in step 20, except the GPL DOSBox OPL emulator, which
  `tools/adlib2pcm/` uses.
- **`fabiangreffrath/wolf4sdl` @ `20251124`**: **chosen.** SDL2, MAME
  removed (`27cfdb5`, `e1fe31c`), other platforms removed, compiler and
  cppcheck warnings fixed, compile-time game variants via `version.h`, very
  little C++ (`std::unordered_map` in the `id_in`/`wl_menu` input binding).
- **`fabiangreffrath/wolf4sdl` @ `20261121`** (renamed Intenseflow): not
  used. It detects the game version at run time (more RAM, tables built at
  startup), uses CMake and adds desktop features, all further from what the
  Jaguar needs.

## Upstream changes that may affect behaviour vs the original game

From `git log upstream..20251124` in the fork; to be checked against demo
playback in step 03:

- `f7e2b2c`: statetype variables collected in a `states[]` array (changes
  the save-game format, not gameplay)
- `3065d00`: AdLib sound fixes backported from k1n9_duk3
- `0c52e4f`: non-critical `GOODTIMES` uses removed; `d74e2f5` / `8341418`:
  Japanese and Spanish localisation removed
- `778193c`: the `DEMOTEST` macro became a command-line option
- crosshair, always-run and menu-default options added (off by default)
