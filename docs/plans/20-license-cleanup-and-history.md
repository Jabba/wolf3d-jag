# Step 20 — License Cleanup & History Rewrite

## Goal

Remove every non-GPL file from the working tree **and from the entire git
history**, so the repository can be made public under GPL-2.0-or-later.

## Background

Until this step the non-GPL Wolf4SDL files are kept in the tree (decided
2026-11-27) but are never compiled, linked or called:

- `mame/` and `GP2X/fmopl.*` — MAME OPL2 emulator, non-commercial licence
- `license-mame.txt`
- `signon.cpp` — embedded id Software sign-on artwork

They exist in history twice: under `wolf4sdl/` (initial commit) and under
`src/` (the verbatim import in step 02). Deleting them in a normal commit is
not enough; anyone could still check out an older commit.

The repository is private on GitHub (`github.com/Jabba/wolf3d-jag`) and must
stay private until this step is done.

## Tasks

- [x] Inventory: `git log --all --name-only --format= | sort -u` and list
      every path to purge (both `wolf4sdl/…` and `src/…` copies, plus any
      renamed `.c` versions). Also grep history for game data
      (`*.WL1/WL6/SOD/SDM`, ROM images).
      *2026-12-01: 290 paths ever committed. Purged: all of `wolf4sdl/`
      (the unused 2013 copy: `mame/`, `GP2X/fmopl*`, `license-mame.txt`,
      `signon.cpp`, Dreamcast/GP2X/Mac/Windows code), `src/signon.cpp`,
      `src/signon.c`. No game data or ROM images were ever
      committed (no paths, no blobs over 300 KB besides the purged ones).
      Kept: `src/opl3.c/h` (Nuked-OPL3, LGPL, not built; its header credits
      the MAME team as a reference), `src/license-id.txt` (upstream's
      alternative license text), `tools/adlib2pcm/dbopl.*` (GPL).*
- [x] Delete the files from the tree; remove any build-system references;
      confirm `grep -ri "fmopl\|mame\|signon"` finds nothing that matters.
- [x] Make a full backup mirror first: `git clone --mirror`.
      *A local mirror of the old history (54 commits) is kept offline and
      never pushed.*
- [x] Rewrite history with `git filter-repo --invert-paths --path … ` (or
      `--paths-from-file`), on a fresh clone.
      *`--path wolf4sdl/ --path src/signon.cpp --path src/signon.c`, checked
      in a fresh clone, then the working repo was reset onto it (identical
      tree), old reflogs expired and objects pruned.*
- [x] Verify: `git log --all -- <path>` is empty for every purged path;
      `git rev-list --all | xargs -n1 git ls-tree -r --name-only | grep -i
      "fmopl\|mame\|signon"` is empty; the tree still builds, demo playback
      still matches on host and Jaguar.
      *Every commit's tree checked: no purged path; content grep for the
      MAME/signon markers finds only Nuked-OPL3's credits. Final tree
      byte-identical to before; `make test-demos` and `make rom` pass. The
      Jaguar demo test was not rerun (the code did not change).*
- [ ] Force-push all branches and tags; tell any collaborators to re-clone.
      GitHub may keep unreachable objects (old PR refs, forks, caches): if
      any PRs referenced the old history, ask GitHub Support to purge cached
      views before making the repo public.
- [x] Update `CLAUDE.md` and `docs/plans/README.md` (licensing section) to
      say the cleanup is done.

## Deliverables

- Clean history, force-pushed; backup mirror kept offline.

## Done when

No commit reachable in the repository contains any non-GPL file or game
data, and the current tree builds and passes the demo tests.

## Risks

- History rewrite changes every commit hash: references to hashes in docs
  (e.g. `docs/UPSTREAM.md` records the *upstream* hash, which is fine) or
  issues will break. Do it once, at the end.
- Forgetting a path that was renamed (`.cpp` → `.c`) — inventory by name
  pattern, not just the original paths.
