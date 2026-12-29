# Rim3D

A private, single-player 3D colony game in Unreal Engine 5, closely based on RimWorld and its
expansions. The owner, sneed, does not program: Claude does all the work, sneed gives ideas and playtests.

## Read first

- `docs/status/`: where we are, one note per branch (`docs/status/README.md` says how to read the newest).
  Never edit `STATUS.md`; it is only a pointer.
- `docs/game-design.md`: what the game is. `docs/architecture.md`: how it is built.
- `docs/plans/stage-<N>.md`: the current stage's task list. Read your task's row and its rules.
- `docs/design/<system>.md`: read only the one your task needs.
- `docs/design/naming.md`: our names for RimWorld's proper names (setting in `lore.md`). Use them
  in data, code and docs; plain words like steel or rifle stay.
- `docs/decisions/`: decisions made after the two main docs; newer ones win.

## Ground rules

1. **The sim decides, Unreal shows.** All game state lives in the sim. Unreal sends commands and
   draws what the sim says. Physics, particles and animation are cosmetic.
2. **The sim has no Unreal code.** Everything in `game/Plugins/ColonySim/Source/ColonySim/` except
   `ColonySimModule.cpp` is plain C++20 that also builds with CMake.
3. **Content is data.** Items, buildings, creatures, recipes and numbers live in `data/defs/*.json`.
4. **Text over binary.** Logic and UI in C++; Blueprints only as unavoidable glue. Editor work by
   Python editor scripts where possible.
5. **RimWorld numbers are the baseline.** Never invent a number RimWorld has; tune with
   `data/tuning.json` multipliers.
6. **Deterministic sim.** All randomness through `colony::Rng`. Same seed plus same commands gives
   the same game.
7. **No plain materials (sneed's rule).** Everything drawn, down to bolts, has real grain, bumps and slight variation. Clean
   and dirty are separate: clean things stay clean but rich in detail, dirt needs a cause. Run
   `python3 tools/check_surfaces.py <model>`, `check_edges.py` and `check_doubles.py` on every new model (`docs/design/micro-surfaces.md`).
8. **No clipping, by rule, never by hand** (`docs/design/no-clipping.md`): new clips must pass `tools/clipping/check.py`.
9. **Keep this file under 150 lines.** Put detail in `docs/`.

## Layout

```
game/Rim3D.uproject            Unreal project
game/Source/Rim3D/             Unreal-side C++ (USimSubsystem bridge, rendering, UI, input)
game/Source/Rim3DEditor/       editor-only commandlets that make generated assets (not in Git)
game/Plugins/ColonySim/        the sim: Source/ (plugin module), Tests/, Tools/simrun/, ThirdParty/
data/defs/<Kind>/*.json        content defs, one folder per def kind
tools/                         Python: check_defs.py, the unused RimWorld importer, later editor scripts
assets/manifest.json           every third-party asset pack (packs themselves are not in Git)
```

## Build and test (cloud, no Unreal needed)

```
cmake -S game/Plugins/ColonySim -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/simrun --seed 42 --size 512 --days 1 --png map.png   # then look at map.png
python3 tools/check_defs.py
python3 tools/simcheck/simcheck.py --only A.cpp,B.cpp   # Unreal-side C++ against the real sim headers (all files: 6 min)
python3 tools/uecheck.py     # Unreal-side C++: the usual PC build breakers (pip install tree-sitter==0.25.2 tree-sitter-cpp==0.23.4)
```

**Before pushing any change to `game/Source` or opening a game PR, `python3 tools/uecheck.py` must pass (sneed's rule)** (shadowed
names, sim headers not included, unity name clashes). Include every header you use; never rely on a unity blob.

GitHub Actions (`.github/workflows/sim.yml`) runs all of this on Linux and Windows (MSVC), plus the
Linux/Windows replay compare, for every PR. The repo is public, so minutes are free.
Unreal-side code compiles only on sneed's PC, through a Remote Control session.

## Sim code conventions

- Namespace `colony`. Types `PascalCase`, functions `camelCase`, members `trailing_`, constants `kName`.
- Units: metres, game seconds. One sim step = one game second; 30 steps per real second at 1x.
- No exceptions, no RTTI, warnings are errors (GCC/Clang and MSVC /W4).
- Mark classes used from Unreal with `COLONY_API` (from `ColonySim/Api.h`).
- Unreal uses unity builds: helper names in anonymous namespaces must be unique across files
  (prefix them, e.g. `mapGen...`). Don't name anything `check`, `verify`, `ensure` or `TEXT`.
- Every sim change comes with doctest tests in `Tests/`. Behaviour across many steps gets a
  scenario test or a `simrun` check.
- **No-pop rule** (sneed 2026-12-14): bodies never reset or pop. Every smoke test fails if the controlled colonist's body
  jumps in a frame; any new move or transition gets a smoke phase (docs/design/body-motion.md "The no-pop rule").
- Unreal-side code follows Unreal style (`F`/`U`/`A` prefixes, `PascalCase`).

## Workflow

- One task per thread, under about 2 hours. Branch, commit, open a PR.
- **Merge your own PR once CI is green** (sneed's standing decision), then tell sneed in plain
  words what changed.
- Online runs of a branch without a PR: only `python3 tools/online_run.py start <branch>` (PRs get the machines first).
- CI is free (public repo), but still: run the full build and tests locally first and push once; a
  newer push cancels the older run, docs-only PRs skip CI. If Actions ever says minutes are used up
  (the repo went private again), merge on a full local pass (all ctest tests and `check_defs.py`) and
  write "merged on local test pass, CI out of minutes" in the PR.
- After merging, update sneed's game headlessly: `python tools\update.py` in `C:\Dev\Rim3D` (no game launch, no
  pop-ups). PC jobs (updates, PC builds, smokes) go through the PC job queue (`tools/pcqueue`,
  `docs/setup/pcqueue.md`); wait with its `wait` command, never with timed check-ins. Never leave `C:\Dev\Rim3D` off `main`; test PRs with `python C:\Dev\Rim3D-backlog\backlog.py add <PR number> [smokes]` (one at a time; it merges and updates by itself, `docs/setup/pcqueue.md`).
- **Number tweaks get their own PR** that changes only existing `data/defs/<Kind>/*.json` or `data/tuning.json` files
  (plus your status note): that PR takes the fast lane (short CI check, no PC build, game updated in minutes,
  `docs/setup/fastlane.md`). Never mix a tweak into a code PR.
- Write your status note in `docs/status/<branch-suffix>.md` in the same PR (never `STATUS.md`). New ideas from sneed go in `BACKLOG.md`.
- One game: sneed plays only `C:\Dev\Rim3D` via `tools\update-and-play.bat` (no test scenes on the
  title: they are for the checks only). Any new one-off art step (commandlet, Blender or download script) goes in `tools/art_steps.json` in the same
  PR (`docs/setup/update.md`); never ask sneed to run one by hand.
- Routine work: Sonnet, medium effort. Architecture, combat AI, hard bugs: Opus, high effort.

## Working with sneed

- Plain language, no jargon. Never ask sneed to edit code.
- Anything sneed has to do comes with copy-paste text or exact click-by-click steps.
- At the end of each step, say which model and effort level to use for the next thread.

## sneed's PC (Windows, RTX 5080 16 GB, 32 GB RAM)

- Don't get in the way: sneed games, runs local AI tools and keeps many browser tabs open.
- Run Unreal only when sneed says the PC is free. Never alongside VRAM-heavy tools (they crash).
- Keep Unreal sessions short and batched. Builds run at low priority with limited cores.
- Project lives at `C:\Dev\Rim3D`. Disk budget for the project: 250 GB.
