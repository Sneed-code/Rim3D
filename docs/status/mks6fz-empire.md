# Combined branch 6, empire: imperial ship, real animals, Thalassa district, motion captures, riding, janissaries (2026-12-22)

In it: `bhmdtz` (imperial cruiser with working guns and rooms), `f103ru` (real animals, animal ways, dogs and cats) and
`dhl24z` (one real district of Thalassa, walkable; its plan: `docs/setup/district-pc-test.md`), `bc2w0h` (73 motion capture clips play for everyday actions; holds
`58ea81` and `sqqub6`), `7n9xzd` (riding, shooting from mounts, saddles)
and `v4wpke` (the Concord's janissaries: worn suits, weapons locked to their owner, the Warden robot).

Added 2026-12-23: `dqshvn` (first combat talent trees, moves on keys 1 to 4), the raptors' leaps and attack clips (`7n9xzd`), background
crows (`f103ru`, art steps `bird-prep` and `bird-art`), the lab buildings without warning stripes (`qkc8rh`, in `story`). All files for the PC are there.

Added 2026-12-23, second round: the T-rex grab and thrown bodies (`7n9xzd` c15107bf, with the fixed grab and mouth; new save section `thrown`), the slave market, finer
windows and weathering of the district (`dhl24z` 4a1d14d8), going aboard the imperial ship, its real materials and sashes (`bhmdtz` 254c8ac4),
close-up grain on every material (`g39irc`), skin rules on every pawn (`d1hzwd`), long-run fixes (`fznncp-empire` cbfac40d), and main with 716 and 726.

Third round (12-23): faction towns (`sodt7p` 3985d3c18) and the Concord shuttle (`gv5x58` 8784a309). The shuttle is built on the
starship, so the starship came in with it, now in its final state (`epkn8q` 26a5d8cb). `check_sources.py` now also
fails when a section of the starship can't be built.

Fourth round (12-23): the stadium and the garrison (`380k98` 4297acef3: live matches in the pit, live screens, real spectators; art step `mixamo-motions` before `district-art`; smoke phase `devtravel_arena`). The city district's file list was made again
with them and with real lamps fitted to all its models, so only the new district pack below passes the check in `district-art`.
Fifth round (12-23 evening): the district again (`dhl24z` 408d8a09c: the far city as real houses with lit windows, ground plants). Empire 75cbfc362 (the state just before it)
compiled and linked in Unreal without errors; what came in since has not been compiled.

- **New packs for the PC:** `sodt7p/town-kit.tar.gz` into `Rim3D_Codex`; `gv5x58/kit/` into `Rim3D_Codex\ConcordShuttle`; `epkn8q/kit/` into
  `Rim3D_Codex\Starship`. New art steps `concord-shuttle-art`, `starship-art`. More smokes: `landers`, `starship`, `buildings`.
- **Mech clusters** (`r1vdkm` 25712dd0) are in too: `r1vdkm/RemnantCluster.tar.gz` and `r1vdkm/RemnantMechs.tar` (third version) into `Rim3D_Codex`;
  smokes `clusters mechs`. Joined on purpose: flying machines and landed shuttles leave a sleeping cluster alone.
- **Lamps** (`23sno8` 933514d9) are in too: `23sno8/RimLamp/` into `Rim3D_Codex\RimLamp`; art step `lamp-art` runs first. The packs with their own
  import (towns, mech clusters, Concord shuttle, starship) go through `tools/lamps/fit.py <pack> <same pack>` once before their art step; do it in the cloud, before copying.
- **All of these packs lie ready in project files `mks6fz-pc3/`** (12-23), lamps already fitted: `a/` = new folders for `Rim3D_Codex` (towns, mech clusters,
  Concord shuttle, starship, lamp kit), `b/` = newer versions of three folders the PC has, `district/` = the city district with stadium and garrison
  (`pack.py --unpack`); `A.sums` and `B.sums` check every file. **Use `mks6fz-pc3/district-2/`, not `district/`**: it is `dhl24z/city-district-pack-2` (far city's houses, ground plants) with the real lamps fitted, and the only one that passes the check.
- **Not going in here:** body builds, harpies and the kin; they become a third pull request, `bodies`, with the one long body and garment rebuild.
- **Newer packs than the PC holds (12-23), all four before the PR:** rename the PC's copy to `<name>_old1222` and put the new one in its place,
  so nothing is overwritten. (1) `mks6fz-pc3/district-2` to `Rim3D_Codex\CityDistrict` (`pack.py --unpack`). (2) `bhmdtz/kit/imperial_ship_kit.tar.xz`
  to `ImperialShip`. (3) `v4wpke/` models, suits, the new folder `micro/` and SHA256SUMS.txt to `_claude_concord`. (4) `g39irc/Mech_Tunneler` to `_claude_workers\Mech_Tunneler`.
- **Art steps that are new or must run again:** `micro-surfaces`, `skin-rules`, `animal-wild-prep` (clip AttackGrab), `wet-look` (every material once).
- `newgame` gets 600 s instead of 480: on 727 it ran out of time at its last step while the PC was busy, then passed in 408 s.
- **More smokes:** `aboard`, `newgame`. Compiled and linked in Unreal without errors on 12-24 (c47c7ca37); since then only main came in (PR 729).
- The slave market is a second visit with the same settlement at range 0: code that looks for "a settlement on this map" must skip `range == 0`.
- **Files for the PC first (first round, already there):** `bhmdtz/kit/imperial_ship_kit.tar.xz` (project files) unpacked to `Rim3D_Codex\ImperialShip`; the 38 downloads and
  the `pets` folder of `Desktop\Rim3D_animals_3` into `assets\raw\sketchfab\rim3d-animals-3` of the tested folder (details in `f103ru.md`).
  Project files `dhl24z/city-district-pack/` (0.9 GB) as `district-pc-test.md` says; it also needs the plant library's art step (in `land`).
  Motion captures (project files): every `Mocap/clean/<Name>/<Name>.fbx` and the eight `7n9xzd/clips/*Mirror` to
  `game\Saved\Mocap\<Name>\<Name>.fbx`; `bc2w0h/Tool_Broom`, `Tool_FishingRod`, `Tool_Ukulele` to `assets\raw\codex\`. Without them the old
  motions play. Riding: the horse, T-rex and raptor files listed in `7n9xzd.md`, from `C:\Dev\Rim3D\assets\raw`.
  Janissaries (project files, about 1.8 GB): `v4wpke/models/concord` to `Rim3D_Codex\_claude_concord\models`, `v4wpke/suits` to
  `_claude_concord\suits`, `v4wpke/SHA256SUMS.txt` to `_claude_concord`; the robots' pack from `bases` too.
  New art steps: `concord-pack`, `concord-models`, `suit-art`, `concord-art`, `animal-body`, `animal-coat`, `animal-tack`, `district-art`, `animal-wild-prep`, `animal-pet-prep`, `imperial-art`; `animal-art` runs again.
- **Smokes:** load, parkour, animals, imperial, hud, devtravel, screens, district, saves, profile, riding, aircraft, motion, melee, "gunrange -GunRangeScript", jump, roads, suits, holsters. (`sites` is no smoke; `creator`, `showcase` and `duel` are play modes that never end: `backlog.py add` refuses such names now.)
- **Merged on purpose:** both events of tame animals coming in stay (farm animals from `eetunu`, stray dogs and cats from here); an animal
  going round an enemy, drinking or watching doesn't fall asleep; the AI-made sphynx cat stays out. Save section `animals` is version 4. Thalassa's tile
  is always the district, even when the town rules would give that settlement one of the town layouts; ruins still show as ruins.
  A T-rex keeps its taming tier (15% at Animals 10) and gets 2% more for each meal it took, so about four meals. Save section
  `husbandry` is version 5. Nobody sits down on a sofa that isn't the colony's to watch TV or play.

**How to test on the PC (recommended):** compile this branch once first, without art or smokes, which shows the compile faults of all six.
Then two pull requests: `bases` (holds `colony`, `story`, `war`) after 723, and `empire` (holds `land`) after 665. That is about 48 smoke
runs instead of 68 for six pull requests, and one bad smoke doesn't hold back everything. If the first one fails in several unrelated
places, go one branch at a time in the order below.

These combined branches replace the separate ones: open no PR from a branch named here. Each group holds the one before
it, so they go in one at a time in this order: PR 723, `colony`, `story`, `war`, `bases`, `land`, `empire` (all named
`claude/project-thread-mks6fz-<group>`). The original branches are untouched; every merge is a merge commit, so git knows
they are in. **Compiled in Unreal on 12-23 at ab08e8f2c; no smoke has run yet.**

Added 2026-12-24: the steady test clock (`m1ldco` b3141c487, `docs/setup/steady-clock.md`): a frozen or slow frame counts as one normal step of
play, so timed checks can't be missed in it. Off until this group's test copy has proved it on the PC (`-SteadyClock` on mechs, feel, levels, newgame),
then on for every test by `SmokeSwitches.json`. `bigbase` keeps real time: it measures frames.

## First PC test, 12-25: 65 of 68 art steps passed, 3 failed

- animal-pet-prep and animal-art: the dogs' movements lie in `labrador_glb.zip`, which only `pet_rigs.json` names, so it was on no file list. It is on
  `assets/pc_files.txt` now, `pack_files.py` also looks for every raw file a step's JSON list names, and the step stops when its script does.
- suit-art: a piece with no lamps (cloth, two torsos) has no glow picture. It gets a black one now instead of being refused.

## Second PC test, 12-25: all art steps passed, 7 of 39 smokes failed

- `riding`: the test took the rider over in the same phase that started the game, so the player's view took the horse and stopped it. A phase of its own now.
- `sites`, `creator`, `gunrange`: wrong names on the list (see above).
- `suits`: a small person's supporting hand didn't reach the weapon; it slides back along it now, just as far as needed.
- `animals`: three rows stood off the map's edge; an elk's body part flew 76 m off, so a carcass part's speed has a limit and a burst one lies in its dead pose.
- `buildings`: five town doors of only a leaf and a frame came out of Blender without a body. The step also stops now when a new model can't be made.
- Found in the pictures and logs: the towns were plain grey (their surface pictures, `tools/towns/sheets.py`, had never been sent: `{codex}/TN_Textures`, there now),
  a crash when the game closes after a fire, a black anteater (a model saved without lighting), cat ears and a tail on people without generated looks.
- New checks: `control-at-start` in `check_lessons.py`, smoke names in `backlog.py` (version 10), surfaces a kit only names in `pack_files.py`, animals and doors without a model in `tools/tests/test_models_named.py`.

## Third PC test, 12-25: 1 smoke failed (`animals`)

- The dead doe again: the deer, doe and bear models are a centimetre long and their clips blow them up a hundred times, so the ragdoll's joints (made for the small
  mesh) tear the body apart. Animals like that fall by their own death clip now. A carcass's parts are measured against its own size when it went limp, not against the
  mesh's (which is 1 cm there, so the first guard never fired).

## Fourth PC test, 12-25: 1 smoke failed (`fire`, a crash)

- Something still burned when a new game started. The fire asked the terrain for a burnt tree's look before the terrain had noticed the new game, and the terrain read
  the old game's freed map. Older than this group, and it only crashed when the freed memory happened to be gone; loading a save during a fire could do it too.
- The replaced game now stays in memory for two frames more (`USimSubsystem::RetireSim`), and the terrain and the buildings answer only for the map that is shown
  (`BuiltSimIsShown`). New check: `stale-sim` in `check_lessons.py`.

## Fifth PC test, 12-25: 2 of 38 smokes failed

- `mechs`: one of the reaper's blows measured 1.2 s off. Animals and machines told the beginning of a blow, a leap, a flinch or a shot from the sim one step back, but
  a slow or frozen frame runs several steps (up to 90): the beginning was missed and the old clip went on through the new blow. A frame without a step began the clip
  twice. They compare with the view they were last drawn from now (`Since` in `AnimalActor.cpp`). The test measured blows it had only seen before a frozen frame: only
  blows seen in their stroke count now. Copied in the cloud with the sim's own blows and frames of 60 to 8 a second, with and without stalls of 0.3 to 9.3 s: 26% of the
  runs with stalls failed before, none of 33,600 now.
- `levels`: a crash inside Unreal's renderer as the player's view came on: a rendering task waited for a list of other tasks that was already gone. No code of ours is on
  the call stack, and it is the only one of its kind in 163 crash reports on this PC. Not explained further, nothing changed for it.
- New check: `step-edge` in `check_lessons.py`. The wider half (a frozen frame uses up at most half a second of ANY smoke's phase) is in the pack progress.
