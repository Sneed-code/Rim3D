# Martial arts with focus (branch 6kkwun, 2026-12-30)

On frontier with the shockwave spells (ilc35j). sneed asked for it on 2026-12-29. How it works: [martial-arts.md](../design/martial-arts.md),
[pushing.md](../design/pushing.md), [ability-tuning.md](../design/ability-tuning.md), "Friends and buildings" in [abilities.md](../design/abilities.md).

- Done: focus, dash, heroic leap, whirlwind, steel wind strike; one rule for shoving by weight; two switches for ALL spells and moves (spare friends, spare buildings);
  the master menu for every number of every spell and move, `tools/ability_defaults.py` makes the copied numbers the defaults; speed blur with a switch; icons; smoke phases that only record.
- **Never compiled or seen in Unreal.** uecheck and simcheck are clean.
- sneed's numbers: 10, 20 and 50 focus, two dash charges at 15 s, three times the thrust's distance, 3 s of whirling, five opponents. Ours: 30 focus for the whirl, all others.
- Defaults: friends are spared, buildings are not (so a dash breaks a wall). Whoever you are locked on to is always hit.
- Slots 24 to 27, bar places 26 to 29, keys Num 1, 2, 3, 0. Joining with the other spell branches: no two may share one.
- **Meeting the time stop branch (8ygtzg):** `MartialSystem::step` and the focus that comes back skip whoever is stopped; `UMartialSubsystem::Tick` takes its frame from `Rim3DSlowTime`.
- Holds the parry branch (kbs340, f6a4a9e99): its numbers have a page in the master menu; save sections "commands" and "melee" are 17. The moves' blows can be parried.
- On the PC: three new clips, `Mocap/clean/Whirlwind`, `DashTwo`, `DashOne` (`assets/pc_files.txt`), taken in by the art step that reads `assets/animations.json`. Smoke: `spells`.
- Look at first on the PC: the whirl's blade on small and huge bodies, the blur's strength, the camera in a leap and between the cuts of a steel wind strike.
- Films without Unreal: `tools/melee/arts.py` (needs the ragdolls of branch 0xse71, `tools/executions`, in `LIMP`).
