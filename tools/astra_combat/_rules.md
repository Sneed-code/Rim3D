# Rim3D combat motion pass: rules for every Astra job

You are working alone, start to finish, on one area of a game's combat motion. Nobody will answer questions: decide,
measure, fix, verify, report. Take the time you need to do it well; a careful, complete job matters more than speed.

## The game and the owner

Rim3D ("CRASHLANDED") is a private single-player 3D colony game in Unreal Engine 5.8, closely based on RimWorld, with
Souls-like real-time combat for the player's character and AI fighters. The owner, sneed, does not program; he plays
and judges by eye. His words for this job (2026-12-14): every melee attack, for every weapon, must look **fluid and
natural**; "at its core when it moves I want to avoid any yanky resets, and the actual animations need work"; people hit
in combat react and stagger naturally, "but it doesn't prevent fluid attack movement recovery"; "sometimes when a pawn
interacts or is hit and they move, they slide: fix this too"; "I don't want it breaking anything".

## Read first (in this repo)

- `CLAUDE.md` (code rules; obey them all), `STATUS.md` (top entries), `docs/architecture.md` (skim).
- `docs/design/body-motion.md`, `souls-combat.md`, `melee.md`, `melee-draw.md`, `smoke-tests.md`, plus the area files
  your brief names. `docs/decisions/` newest wins.
- `data/defs/MotionClips/MotionClips.json` (every clip the game plays: Unreal asset, `from`/`seconds` window into it,
  `hitSeconds`, and `root` = the measured ground path of the hips that the SIM moves the body along while it plays).
- `data/defs/Rules/SoulsRules.json` (stamina, poise, movesets: which clip each weapon kind plays, strings, pace, chain
  and cancel shares, reactions). Its long `source` text is sneed's history of asks: read it, keep what he asked for.

## How motion works here (do not break this)

1. **The sim decides, Unreal shows.** Positions, timing, hits and reactions live in the plain C++20 sim
   (`game/Plugins/ColonySim/Source/ColonySim/`, builds with CMake). Unreal (`game/Source/Rim3D/`) draws what the sim
   says. While a clip plays, the sim carries the body along the clip's `root` path, so **the drawn feet stay planted
   only if `root` matches the clip's real hips travel and the clip itself has planted feet**. A mismatch is foot
   sliding. A sim move that is not a clip's root (a shove, a push-back, a warp to the target, an interaction walk-in)
   shows as sliding unless the body is animated stepping for it.
2. **No resets, ever** (sneed's universal rule): when a clip ends or is cut, the body stays where it is in real space
   and blends on from its current pose. `game/Source/Rim3D/PawnSettle.cpp` (FSimPawnSettleNode, dead blending on every
   montage start/end, catches joint and hips jumps) and the montage rules in `PawnActor.cpp`/`PawnAnimInstance.cpp`
   exist for this. Known causes already fixed (keep them fixed): UE's auto blend-out must be disabled BEFORE
   Montage_Play (CreateSlotAnimationAsDynamicMontage, flag off, then play; hold rate 0 at the end); the protagonist must
   not send its lerped place as a DirectMove while a clip holds the body (that cut every attack at cancelShare). The
   smoke tests' PopGuard (`SmokeTest.cpp`, `SmokePopMeter.h`) fails any frame where pelvis/head/feet jump more than
   8 cm + 2500*dt^2: every change must keep it passing.
3. **Clip boundaries must meet.** A clip's first frame should match the pose it is entered from (the hold style's stance
   idle, or the previous blow of a string) and its last frame the pose it leaves to, or the blend shows as a yank.
   String clips cut from one long mocap take (ComboA1/A2/A3 etc.) already meet; hand-keyed clips start and end on
   measured stance poses (`tools/makehuman/melee_clips.py` TWO_STANCE etc.).
4. **Arms never through the body** (sneed, universal): colony::arm `bodyCapsules`/`clearArmOfBody` (sim) and the
   Unreal FMakeHumanArmsNode keep arms out of the chest/head/hips; `melee_clips.py` swings poles to keep hand-keyed
   clips clear (<= 1.5 cm). Held weapons should not pass through the wielder's own body either.
5. **Weapon kinds** (`SoulsRules.json` movesets, `HoldStyles.json`): fists, knife, one-hand blunt (club, mace),
   one-hand sharp (sword, axe), two-hand sharp (longsword, great sword), two-hand blunt (warhammer, zeushammer = sledge
   slam), spear/pike (thrust and impale), pila (throw), dual wield (code kept, OFF by default), shields (one-handed melee
   gets a shield by default in raids), bows and guns. Light attack = quick string, Heavy = strong attack, mouse-wheel
   Thrust, running lunges, jump attacks, guard counters, executions/ripostes. Stamina: quick 20, strong 30 (sneed);
   keep every number sneed set.
6. **Third person only**; the free hand (J) is the one first-person mode.
7. **RimWorld numbers are the baseline**; never invent a number RimWorld has; ours are tuned in data. All randomness
   through `colony::Rng`; the sim stays deterministic.

## Tools you have on this PC

- This folder is a fresh git clone on its own branch. Work and commit here (small, clear commits; message = what and
  why in plain words). Do not push. Write nothing outside this folder (the sandbox blocks it anyway).
- Read-only on the PC: `C:\Dev\Rim3D` (sneed's game, on main): `game\Saved\Mocap\` (the clip library: 543 Mixamo FBX
  in `Mixamo\` listed in `Mixamo\mixamo.json`, category folders map to Unreal `Mixamo/<Category>/A_<Name>`, all already
  imported into Unreal; other mocap folders beside it; `MixamoNew\Rig.blend` is the shared clip rig the game measures
  roots on, see `tools/makehuman/mixamo_prep.py` and `melee_clips.py`), `game\Content\` (imported assets; do not
  depend on reading .uasset), `assets\raw\`.
- Blender: `C:\Program Files\Blender Foundation\Blender*\blender.exe` (pick the newest), run background:
  `blender.exe -b -noaudio --python <script> -- <args>`. Use it to load FBX clips on the rig, measure (hips path, foot
  world speed while planted, pose distance between clip ends and the poses they meet, hand/weapon paths, arm-vs-body
  clearance) and to render small preview contact sheets (Workbench engine, low resolution, few frames). Keep every
  Blender run at `-t 4` threads; sneed uses this PC at the same time.
- Python 3 is on PATH. Git Bash may be. CMake/MSVC (Visual Studio) are installed for Unreal; if you can configure the
  sim with CMake (`cmake -S game/Plugins/ColonySim -B build`), build with at most 4 parallel jobs and run the
  relevant doctest cases (`build\...\colonysim_tests.exe -tc="*Name*"`); the full suite takes over 10 minutes, run it
  once at the end if you changed sim code. If the build cannot be set up within ~10 minutes, skip it and be extra
  careful; it is built and tested again in the cloud and in CI.
- You cannot run Unreal (sneed's GPU is busy). Unreal C++ is compiled later on the PC. So Unreal edits must be
  careful and minimal: Unreal style, MSVC /W4 warnings are errors (no shadowed locals or members: C4456/C4458), unity
  builds (helper names in anonymous namespaces must be unique across files), no `check`/`verify`/`ensure` names.

## What a good result is

- Every change is **justified by a measurement or a clear reading of the code**, and verified after (numbers before vs
  after in the report). Prefer fixing data (clip choice, `from`/`seconds` windows, `hitSeconds`, `root` paths, moveset
  timings and shares) and the clip-making scripts over engine-side hacks. **Real mocap only** (sneed 2026-12-10:
  the hand-keyed melee clips made by `melee_clips.py` were judged failures): never make a new hand-keyed body clip.
  Allowed: picking takes and windows from the mocap library, trimming, re-timing, mirroring, joining two takes with a
  short crossfade, in-place or root-corrected versions of a take (`inplace_clip.py` pattern), and small IK touch-ups
  on a mocap take (keep hands on the weapon, arms clear of the body, feet planted).
- If you change a clip source or make a new one: the `root` path in MotionClips.json must be re-measured the same way
  the game measures it (see how `melee_clips.py --root` and `inplace_clip.py` write roots: hips ground path on the
  shared rig, metres, the game's frame), and `hitSeconds` re-timed to the frame the blow lands. New generated clips
  need their art step in `tools/art_steps.json` (inputs/makes) so sneed's update builds them; follow the existing
  `melee-clips` and `mixamo-inplace` steps.
- Sim changes come with doctest tests in `game/Plugins/ColonySim/Tests/`. Behaviour Unreal must show gets a check in
  the right smoke test (`SmokeTestDuel.cpp`/`SmokeTestDuelRecord.cpp`/`SmokeTestMelee.cpp`/`SmokeTestMotion.cpp`/
  `SmokeTestGunRange.cpp`, see `docs/design/smoke-tests.md`) so the PC run proves it: e.g. foot slide per planted foot,
  pops, clip-end pose jumps, reaction not cancelling the attacker.
- Nothing that works now may break. Keep save compatibility (bump versions the way `Save.cpp` does if you add saved
  state). Run `python tools/check_defs.py` after data edits.
- Stay in your area (your brief says what it owns). Where you must touch a shared file (`MotionClips.json`,
  `SoulsRules.json`, `PawnActor.cpp`, `PawnAnimInstance.cpp`), keep the edit small and local; two other Astra jobs work
  on the other areas in parallel and their changes are merged with yours afterwards.
- Update the area's design doc(s) in `docs/design/` with what changed and why (plain words), and add a short entry at
  the top of `STATUS.md`.

## Deliver

1. Your commits on this branch (the job takes `git diff` from the starting commit).
2. `astra_out/REPORT.md` (not committed; `astra_out/` is git-ignored by the job): a table of every clip / weapon / system
   you reviewed with its verdict (fine / fixed / not fixable here) and the measured numbers before and after; every
   file you changed and why; anything left for later with the reason; and exactly what the PC smoke run should look for.
3. `astra_out/` previews: a before/after contact sheet per fixed clip or hold (small JPGs) so a reviewer can see it.
4. A self-critique pass at the end: re-read your diff as a strict reviewer (compile errors, MSVC warnings, unity-build
   name clashes, broken data references, determinism, something you changed that another system reads), fix what you
   find, then finish.
