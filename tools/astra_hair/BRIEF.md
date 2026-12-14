# Rim3D hair: one universal rule, every style, for good (Astra job brief)

You work alone, start to finish. Nobody will answer questions: read, measure, decide, fix, verify, report. A careful,
complete job matters more than speed, but do not waste effort: read only the parts of files you need, send long build
and Blender logs to files and look only at errors.

## The game and the owner

Rim3D ("CRASHLANDED") is a private single-player 3D colony game in Unreal Engine 5.8, closely based on RimWorld. The
owner, sneed, does not program; he plays and judges by eye. Every pawn (the player's character, colonists, raiders,
traders) is a MakeHuman body (bases `CreatorFemale` / `CreatorMale`) with **Unreal groom strand hair** near the camera
and hair cards further away.

## sneed's words (2026-12-15), and why this job exists

"Again and again and again I have asked you to fix the hair without it going spastic, flicking around everywhere etc or
clipping body and just being natural ... it's gotta be a universal rule to fix hair once and for all ... so any and all
hair, long, short etc, works."

`tools/astra_hair/sneed_hair_over_face.jpg` is his latest screenshot: in normal play a woman's long dark straight
hair hangs in a curtain over her whole face, eyes hidden. That must never happen.

His complaints over a month, each "fixed" piecemeal and each come back in another form (the history is in
`docs/design/hair-physics.md`, 530 lines; read its headings and the sections you need):

| When | What sneed saw |
|---|---|
| 11-19 | long hair clips through her body: "how hard is it to have natural hair that obeys laws of physics?" |
| 11-20 | hair "touches the body and freaks out to pulse off it", flops as if gusty, never rests |
| 11-22 | hair through body and clothes; dips into the back on quick turns; ends stuck at the shoulder blades after a turn; dark streaks on chest |
| 11-25 | "stop hair clipping for good"; short hair sinks into the scalp; bald patches at the hairline |
| 11-30 | braid explodes |
| 12-03, 12-09, 12-10 | bangs/fringe over the eyes; pigtail styles put hair on the face ("no hair on the face") |
| 12-04 | hair snaps back to its rest shape (visible reset) on fast turns, a hand near the head, hitches, rolls, landings |
| 12-07/08 | thin strands pulse/shimmer at rest (collision push vs springs; Unreal world keeps ticking while the game is paused, idle breathing goes on); "hair pulse" still there since 11-20 |
| 12-10 | hair pulses/refits when face shapes change |
| 12-15 | **spastic, flicks wildly, clips the body, not natural; hangs over the face** (screenshot) |

The result he wants, in plain words: **hair that looks calm and real**. It hangs by gravity and rests on the head,
shoulders, back and clothes. It follows the head with a little natural lag and settles quickly, with no whip, flick,
jitter, shimmer, bounce or pulse. It never snaps or resets visibly, whatever the body does (animation changes, rolls,
jumps and landings, sprint starts and stops, fast turns, combat hits, ragdolls and get-ups, being carried, teleports,
spawning, outfit or face changes, LOD or distance changes, pause). It never goes through the scalp, face, neck,
shoulders, back, chest, arms or clothes. **The face is always visible**: fringes stop above the brows, and side locks
and long front hair hang beside the face or behind the shoulders, never across the eyes, nose or mouth, also when the
head bows or the body leans forward. This must be **one rule that holds for every style and length**: the 12 grown
styles (`LongStraight`, `LongWavy`, `Ponytail`, `Bob`, `Short`, `Buzz`, `Braid`, `Afro`, `Messy`, `NaturalCurls`,
`ShoulderWavy`, `Twintails`) and the 38 MetaHuman grooms (`Hair_L_*`, `Hair_M_*`, `Hair_S_*`), both bases, with and
without hats (`*Hat`) and undercoats (`*Under`), "still" styles included, women and men, every head/face shape slider.
No per-style hand tweaks as the main fix: per-style data only as inputs to the universal rule.

## What exists (read these; do not trust them blindly, measure)

- `CLAUDE.md` (code rules: obey all), top of `STATUS.md`, `docs/design/hair-physics.md` (how hair works now and every
  past fix with its measured cause), `docs/design/smoke-tests.md` (how PC smoke tests work).
- Runtime: `game/Source/Rim3D/StrandHair.h/.cpp` (~1700 lines: `UStrandHairSubsystem` picks wearers, attaches
  `UGroomComponent`s to the head, builds a transient physics asset per mesh + outfit from the style's collision shapes
  grown out to the garments, drives simulation settings per frame: rest/move damping and friction, spin ease, hitch
  handling, still-detection settle, ForcedLOD 0, ResetSimulation on stalls, cvars `Pawns.StrandHair*`). Callers:
  `PawnActor.cpp`, `SeveredPieceActor.cpp`, `ColonyHudNewGame.cpp`, `SmokeTestCreator.cpp`, `SmokeTestFeel.cpp`
  (feel_roll_locked counts hair resets: keep it passing).
- Grooms are generated, not in Git: `tools/makehuman/grow_hair.py` (Blender; grows the 12 styles from
  `tools/makehuman/hair_styles.json`, imports + retargets the 38 MetaHuman grooms via `mh_hair_import.py` with
  `assets/metahuman_hair.json`, fringe rules `fringe_part` / `trim_fringe`, innermost guides, undercoats, collision
  shapes greedy-fitted to the skin) -> `game/Saved/Grooms/<base>/<Style>.abc` + collision data;
  `game/Source/Rim3DEditor/HairGroomsCommandlet.cpp` imports them (`assets/hair_grooms.json`: styles, still list, bend
  curves, guide counts, solver settings) -> `GA_<base>_<Style>` groom assets. Art steps `hair-grow` and `hair-grooms` in
  `tools/art_steps.json` rerun on sneed's update when their inputs change (hair-grow takes ~1.7 h on the PC).
- Engine source (read-only): `C:\Program Files\Epic Games\UE_5.8\Engine\Plugins\Runtime\HairStrands` (groom
  component, Niagara strand solver, physics-asset collision, simulation setup, reset/teleport rules) and
  `...\Engine\Plugins\Importers\AlembicHairImporter`. Read the solver before you change settings: know what each knob
  really does.
- Sneed's live game `C:\Dev\Rim3D` (read-only for you): `game\Saved\Grooms\`, `game\Saved\MakeHuman\` (base body
  FBXs incl. eyes, garments), `game\Saved\MetaHumanHair\`. Your clone already has copies of `game\Saved` and
  `game\Content` (see "Tools").
- A parallel change (PR #639, not merged yet) adds weather wind to hair (`AirVelocity += Wind.Hair` share outdoors in
  `StrandHair.cpp`). Keep a clean single place where an external air velocity can be added, so it merges.

### Engine facts already learned the hard way (save yourself the time)

- `UGroomComponent` reads `SimulationSettings.SimulationSetup` (local simulation, velocity scales, local bone,
  teleport distance) even with `bOverrideSettings=false`. With `bOverrideSettings=true` it replaces bend/stretch/
  collision/solver settings with the component's defaults unless you copy the asset's values first, and you must set
  `SolverSettings.bEnableSimulation=true` or the override kills the sim.
- The engine resets the strand sim by itself on: `SetPhysicsAsset` (outfit or slider change), hidden -> visible, an
  auto LOD swap (hence ForcedLOD 0), and the root bone moving more than `TeleportDistance` in a frame.
- Unreal keeps ticking while the game is paused (idle breathing continues under paused hair).
- Tried and failed before: local simulation with linear velocity scale 0.25 (stiff, sank into the back), turn rate
  360 deg/s, keeping collision push as velocity (bounce/pulse), Unreal's default tiny strand collision radius (tips sank),
  random generated guides (strands under a guide sank by layer). Collision shapes slightly inside the skin let hair sink;
  shapes too far outside make it puff.

## The job

1. **Find the real causes, measured, for each symptom class**: (a) spastic/flicking/whipping/jitter and pulse,
   (b) visible snaps/resets, (c) body/face/clothes penetration, (d) hair over the face. Use the engine source and our
   code to explain exactly why each happens with today's settings (for example: is the solver under-damped or
   overshooting, are external velocities/accelerations from root motion, sim-carried moves, ragdoll/carry attach or
   animation pops fed straight in, does the collision set miss the face and front of neck, does the rest shape put
   strands in front of the face, does bowing the head let gravity swing them over it, are guides too few/too soft).
2. **Design one universal rule** that removes all four classes for every style and write it down in
   `docs/design/hair-physics.md` (a new top section "The universal rule (2026-12-15)": what, why, numbers, and which old
   pieces it replaces). Simplify: remove special cases the rule makes unnecessary rather than stacking more on top.
   Ideas to weigh (your call, justify by measurement): drive the sim in head/neck space with a capped, smoothed share
   of world motion (limit velocity and acceleration fed to the hair, never pass pops/teleports/hitches through, blend
   across discontinuities instead of resetting); critically damped settings with a stiff root-to-mid bend profile so
   nothing overshoots; collision shapes that include the face, eyes, jaw and front of the neck as a keep-out (with
   strand radius accounted for), and a rest shape where every front strand already lies beside the face; strand
   counts/guide density/substeps that keep thin strands from shimmering; a "settle" that never freezes visibly.
3. **Fix the rest shapes for the face rule** in the generators (`grow_hair.py`, `mh_hair_import.py`, their json) so
   that at rest, for every style and both bases, no strand crosses the face region (in front of the face below the brow
   line, between the outer eye corners plus a margin, down to the chin), with the scalp still fully covered at the
   hairline (no bald strips). Measure every style offline in Blender with the real body FBXs (eyes included) and the
   grown `.abc` files: count strands/points in the face zone before and after, and penetration depth into skin and
   clothes at rest. Write the check as a script (`tools/makehuman/check_hair.py` or inside `grow_hair.py --check`) so
   it runs after every hair-grow and fails loudly.
4. **Fix the runtime** (`StrandHair.cpp`, `HairGroomsCommandlet.cpp`, `assets/hair_grooms.json`) to apply the rule.
   Keep it cheap: today 4 strand wearers cost ~15 ms GPU at full detail; do not make it worse. Keep everything that
   works (hats, undercoats, colours/dyes, head-slider refit, severed heads, creator, cards far away).
5. **Prove it on the PC with a new smoke test `hair`** (`game/Source/Rim3D/SmokeTestHair.cpp`, registered like the
   others, documented in `docs/design/smoke-tests.md`, run as
   `powershell -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test hair -NoBuild -Force -TimeoutSeconds 900`, output
   `game\Saved\Smoke\hair.json` + `game\Saved\Smoke\hair\*.png`). A later job runs it after the art is rebuilt; you
   may not get to run it yourself, so write it carefully. It must:
   - Cover at least: women with LongStraight, Hair_L_StraightBangs, Twintails, Braid, Bob, Hair_S_Pixie, Messy; men
     with Short, Hair_S_LowPonytail, Hair_M_Layered; one dressed (shirt + armour vest) and one nude long-haired woman.
   - Stress scenes, each on the long-haired women at least: idle 10 s; walk, run, sprint start and sudden stop; three
     fast on-the-spot 180 degree turns; dodge roll; jump and landing; a melee light string and a heavy attack; being
     hit (stagger); fall to ragdoll and get up; carried over a shoulder and carrying; head bowed forward / looking down
     and leaning forward (the screenshot case); teleport/spawn and a 30 m warp; an outfit change; pause 3 s and unpause;
     camera moving from 20 m to 1 m (cards -> strands handover).
   - Measure and fail on: (1) **resets**: `GetHairResets()` must not grow during any scene except spawn; (2) **face**:
     from a front camera at head height, render each pawn with hair shown and hidden (or use custom stencil) and fail if
     hair covers more than 5% of the eye/nose/mouth box in any scene, including head bowed; (3) **flicker/pulse**: at
     rest (still pose, 3 s) the hair pixels' mean frame-to-frame change must be near the no-hair baseline (TSR noise);
     (4) **spastic**: during each stress scene, the frame-to-frame motion of the hair (from the guides if you can read
     them back, else from screen-space hair masks) must have no spikes above a threshold you set from a calm reference
     walk, and must settle within 1.5 s of the body stopping; (5) **penetration**: if guide positions can be read back,
     no guide point deeper than 0.5 cm inside the collision body; otherwise side/back close-ups for review.
   - Save one contact sheet per scene (`hair\<scene>.png`, several frames) and a `hair.json` with every metric.
   - Must also keep `feel` (feel_roll_locked: zero hair resets) passing.
6. Sim code (`game/Plugins/ColonySim/`) is plain C++20 and normally untouched by hair; if you do touch it, add doctest
   tests. Unreal code rules: Unreal style, MSVC /W4 warnings are errors (no shadowed locals or members C4456/C4458),
   unity builds (anonymous-namespace helper names must be unique across files, e.g. prefix `hairRule...`), never name
   anything `check`/`verify`/`ensure`/`TEXT`. Keep save compatibility.
7. Update `docs/design/hair-physics.md`, add a short top entry in `STATUS.md`, and if the art steps' inputs changed,
   make sure `tools/art_steps.json` lists the new inputs (e.g. the check script) so sneed's update regrows the hair.

## Tools on this PC

- This folder is a git clone of sneed's game on its own branch, with `game\Content`, `game\Saved` (grooms, bodies,
  MetaHuman hair) and the non-Git plugins copied in, so it can build. Commit your work in small, clear commits if git
  lets you (if the sandbox blocks `.git`, just leave the files; the job takes the diff). Do not push. Write nothing
  outside this folder.
- Blender: newest `C:\Program Files\Blender Foundation\Blender*\blender.exe`, run as
  `blender.exe -b -noaudio -t 4 --python <script> -- <args>`. Python 3 on PATH. You may regrow one or two styles to
  test your generator changes (`grow_hair.py` has per-style options; read its argparse), not the full set (that is
  1.7 h; the later job does it).
- Compile check of the Unreal code (CPU only, low priority; do it at least once at the end, and fix every error and
  warning): `powershell -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test hair -BuildOnly -Force -Threads 6`, log to a
  file. If the sandbox stops Unreal Build Tool from running at all, say so in the report and be extra careful.
- Do not start the game or the editor yourself (sneed uses the PC's GPU); the follow-up job runs the art rebuild and
  the smoke test.

## Deliver

1. Your changes in this clone (committed if possible).
2. `astra_out/REPORT.md`, terse (under ~120 lines): the measured cause of each symptom class; the universal rule in a
   few lines with its numbers; per-style table from the offline check (face-zone strands and rest penetration, before ->
   after, all 50 styles x 2 bases if feasible, else the ones you grew plus the analysis of the rest); files changed and
   why; what the `hair` smoke test checks and its thresholds; what is left and why.
3. `astra_out/` before/after pictures of a few styles' rest shapes from the front and side (small JPGs, one sheet).
4. Before finishing, re-read your whole diff as a strict reviewer (compile errors, MSVC warnings, unity-build clashes,
   broken data references, things other files read, art step inputs) and fix what you find.
