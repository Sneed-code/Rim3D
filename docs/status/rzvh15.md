# Big animals keep apart and move like big animals (branch `claude/project-thread-rzvh15`, 2026-12-25)

sneed's playtest: elephants too close, clipping, walking like dogs. Built on `mks6fz-empire` f04a92f1. No own PR: for the small
playtest pack. How it works: `docs/design/big-animals.md`.

What changed: every animal has its own body length and width, by weight, and keeps it free of the others standing, grazing,
walking, fleeing and meeting; heavy ones turn, start and stop slowly; pace goes by leg length and very heavy ones never trot;
herds stand by kind (elephants a loose family round the calves, sheep and musk oxen tight); elephant and rhinoceros get their own heavy walk.

## Looked at

- Sim tests `BigAnimalTests`, `HeavyWalkTests`; `check_defs.py`, `uecheck.py`, `tools/animal_paces.py` clean.
- The heavy walk on another, real elephant model in Blender (a free one for private use, not in Git). **The game's own
  elephant and anything here inside Unreal: not seen yet.**

- The whole sim test set passes (292 test files, cloud). It found two mistakes, fixed: people kept further from trunks, ridden
  horses braked for trees beside their way (a ridden horse keeps the old rule there).
- Elephant family film (stand-in model, real herd traces from the sim): 150 of 150 frames without two bodies touching.
- Known limits: fighters still overlap a little when they bite; people tending a big animal stand about 1 m from its middle.

## On the PC

1. Compile (new commandlet `HeavyWalk`, first use of `RemoveAllBoneTracks`/`AddBoneCurve`/`SetNumberOfFrames` on a duplicated clip here).
2. Art step `heavy-walk` (no new files needed: it uses `AfricanAnimalsPack`). Read its log: feet must be the four foot bones, slide under 3 cm.
   If it says "keeps its pack's own walk", the game still runs, with the old clip at the right pace.
3. Smokes `animals`, `riding`. Then look at an elephant family: feet, trunk above the ground, knees bending the right way.

## Merging with the later packs

- `mks6fz-more` has a body-room system for hive insects with the same names (`BodySpan`, `setFootprint`, `bodyTowards`, `kMoveBig*`). Keep
  THIS side of `MovementSystem.{h,cpp}` and give its `setFootprint` callback in `Sim.cpp` both: the insect's span (with `calm = false`), else the animal's.
- `python3 /mnt/project-files/rzvh15/merge/resolve_more.py` in the middle of the merge with `mks6fz-more` does all of this (`--swapped` when this branch is merged into `more`).
- `mks6fz-progress`: only `Sim.cpp`, keep both. `mks6fz-sky`: `MovementSystem.{h,cpp}`, `Sim.cpp`, `Animals.h`.
- `mks6fz-sky` (`h4cfdf`, herds that walk in and out) calls `walkPace`/`herdPlace`: they moved to `AnimalBodies.cpp`; `herdPlace` now returns how many are in the herd.
- `mks6fz-more` (`ise5x4`) gives more animals their own bodies: run `tools/animal_paces.py` after merging; a changed `walkCm` is all it needs.

## pr-lessons, what applies

2 no new smoke scene. 3 no wall-clock checks. 8 the step has a neutral fall-back (the pack's walk). 9 `uecheck` clean, engine
headers used elsewhere already. 10 clips kept in the model's UPROPERTY. 11 the walk works in component space from the rest pose.
27, 28 facing is taken between the two snapshots like the place.
