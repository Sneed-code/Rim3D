# Martial arts with focus (branch 6kkwun, 2026-12-30)

On frontier with the shockwave spells (ilc35j). sneed asked for it on 2026-12-29. How it works: [martial-arts.md](../design/martial-arts.md),
[pushing.md](../design/pushing.md), [ability-tuning.md](../design/ability-tuning.md), "Friends and buildings" in [abilities.md](../design/abilities.md).

- **2026-12-31, for the small pack at the very end (on `mks6fz-small` cbda8aa4c):** the master menu really holds everything. Mended: the scream, roots, meteor and psychic
  powers ignored what was changed; the rules of the meteor, storms and psychic powers, the void rift and each ability's own wait were not in it. New: a box to type in, a plain name
  for every number, a settings file that alone decides, `check_defs.py` and `AbilityMenuTests.cpp` that catch a new spell left out. Not compiled in Unreal; look at the page's width.
- Done: focus, dash, heroic leap, whirlwind, steel wind strike; one rule for shoving by weight; two switches for ALL spells and moves (spare friends, spare buildings);
  the master menu for every number of every spell and move, `tools/ability_defaults.py` makes the copied numbers the defaults; speed blur with a switch; icons; smoke phases that only record.
- **Never compiled or seen in Unreal.** uecheck and simcheck are clean. Whole test suite and all 50 simulated games pass on Linux here (2026-12-30), but for the time limit in "loose joints: a heap of limbs stays cheap" (68 ms against 60 in this slow container; code this branch does not touch); no Windows run yet, start one with `tools/online_run.py` when the machines are free.
- sneed's numbers: 10, 20 and 50 focus, two dash charges at 15 s, three times the thrust's distance, 3 s of whirling, five opponents. Ours: 30 focus for the whirl, all others.
- Defaults: friends are spared, buildings are not (so a dash breaks a wall). Whoever you are locked on to is always hit.
- Slots 24 to 27, bar places 26 to 29, keys Num 1, 2, 3, 0. Joining with the other spell branches: no two may share one.
- **Meeting the time stop branch (8ygtzg):** `MartialSystem::step` and the focus that comes back skip whoever is stopped; `UMartialSubsystem::Tick` takes its frame from `Rim3DSlowTime`.
- **sneed, 2026-12-30:** "looks good"; then done: a dash's wind blows loose things about, the leap lands in a crouch with a wave of air, whirl nine times round instead of six, steel wind about a fifth faster and not to be answered by a parry. His legs in the whirl are "ok for now".
- Holds the parry branch (kbs340, 2d1b30425): its numbers have a page in the master menu; save sections "commands" and "melee" are 17. The moves' blows can be parried.
- On the PC: five new clips, `Mocap/clean/Whirlwind`, `DashTwo`, `DashOne`, `LeapTwo`, `LeapOne` (`assets/pc_files.txt`), taken in by the art step that reads `assets/animations.json`. Smoke: `spells`.
- Look at first on the PC: the wave of air all round a landing (the shockwave's own look with no edge), the whirl's blade on small and huge bodies, the blur's strength, the camera in a leap and between the cuts of a steel wind strike.
- Films without Unreal: `tools/melee/arts.py` (needs the ragdolls of branch 0xse71, `tools/executions`, in `LIMP`).
