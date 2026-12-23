# Combined branch 6, empire: imperial ship, real animals, Thalassa district, motion captures, riding, janissaries (2026-12-22)

In it: `bhmdtz` (imperial cruiser with working guns and rooms), `f103ru` (real animals, animal ways, dogs and cats) and
`dhl24z` (one real district of Thalassa, walkable; its plan: `docs/setup/district-pc-test.md`), `bc2w0h` (73 motion capture clips play for everyday actions; holds
`58ea81` and `sqqub6`), `7n9xzd` (riding, shooting from mounts, saddles)
and `v4wpke` (the Concord's janissaries: worn suits, weapons locked to their owner, the Warden robot).

Added 2026-12-23: `dqshvn` (first combat talent trees, moves on keys 1 to 4), the raptors' leaps and attack clips (`7n9xzd`), background
crows (`f103ru`, art steps `bird-prep` and `bird-art`), the lab buildings without warning stripes (`qkc8rh`, in `story`). All files for the PC are there.

- **Files for the PC first:** `bhmdtz/kit/imperial_ship_kit.tar.xz` (project files) unpacked to `Rim3D_Codex\ImperialShip`; the 38 downloads and
  the `pets` folder of `Desktop\Rim3D_animals_3` into `assets\raw\sketchfab\rim3d-animals-3` of the tested folder (details in `f103ru.md`).
  Project files `dhl24z/city-district-pack/` (0.9 GB) as `district-pc-test.md` says; it also needs the plant library's art step (in `land`).
  Motion captures (project files): every `Mocap/clean/<Name>/<Name>.fbx` and the eight `7n9xzd/clips/*Mirror` to
  `game\Saved\Mocap\<Name>\<Name>.fbx`; `bc2w0h/Tool_Broom`, `Tool_FishingRod`, `Tool_Ukulele` to `assets\raw\codex\`. Without them the old
  motions play. Riding: the horse, T-rex and raptor files listed in `7n9xzd.md`, from `C:\Dev\Rim3D\assets\raw`.
  Janissaries (project files, about 1.8 GB): `v4wpke/models/concord` to `Rim3D_Codex\_claude_concord\models`, `v4wpke/suits` to
  `_claude_concord\suits`, `v4wpke/SHA256SUMS.txt` to `_claude_concord`; the robots' pack from `bases` too.
  New art steps: `concord-pack`, `concord-models`, `suit-art`, `concord-art`, `animal-body`, `animal-coat`, `animal-tack`, `district-art`, `animal-wild-prep`, `animal-pet-prep`, `imperial-art`; `animal-art` runs again.
- **Smokes:** load, parkour, animals, imperial, hud, devtravel, screens, district, saves, profile, riding, aircraft, motion, melee, gunrange, jump, roads, suits, holsters.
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
they are in. **Nothing here has been compiled or seen in Unreal.**
