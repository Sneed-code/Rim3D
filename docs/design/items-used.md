# Items somebody uses

An item with a `use` block can be used from the bag or the ground ("use" in `SpecialOrderCommand`, `SpecialWork.cpp`).
`use.seconds` is real seconds at normal speed, standing still. Resonant seeds, primers and binder links are in
[resonance.md](resonance.md) and [binders.md](binders.md); the rest:

| Item | `use.kind` | What it does |
| --- | --- | --- |
| Healer serum | `heal` | mends the worst thing: a lost limb without an artificial one, the worst sickness or blood loss, another lost part, the worst scar, the worst wound |
| Neurotrainer | `trainSkill` | 50,000 experience in the skill they care for most (then the one they are best at), no passion factor, no daily limit |
| Techprof core | `finishResearch` | the project under way is finished |
| Book | `read` | an hour's quiet recreation; `keep`: it can be read again |
| Shock lance | `shock` | the nearest enemy in sight within 41.9 m is out for 3 hours (hediff `PsychicShock`) |
| Insanity lance | `insanity` | that enemy attacks whoever is nearest for 16 hours |
| Animal pulser | `rageAnimals` | every calm wild animal on the map hunts people |

- `use.charges`: each use takes that share of its hit points; at nothing it is gone (lances: 2).
- Lances pick only enemies that stand, have a mind (no machines, no monsters) and aren't deaf to resonance.
- What needs the rest of the game comes through `SpecialWork::Links`, set in `SimBinders.cpp`.
- Left out: RimWorld's chance that a lance burns the brain. RimWorld has a trainer for each skill; ours picks one.

**Worn aids** (`equippedStatOffsets`, `ApparelStats::gunAids`): gunlink and cyberscope add to the shooting skill, the
cyberscope takes 10% off the aiming time, the bandolier 10% off the wait between shots. The foil helmet takes 0.9 off
resonance sensitivity (`ResonanceSystem::sensitivity`). `moveSpeed` is only shown: armour slows by weight (armour.md).

**Buildings** (facilities.md): tool cabinets and tool walls (`Tools`) make benches within 8 m 6% faster, two at most. The
resonance emanator (`Soother`) gives +5 mood within 15 m while it has power. The infinite chemreactor is a `WasteMaker`
that `makes` 75 chemfuel every 10 days.

Tests: `Tests/ItemUseTests.cpp`.
