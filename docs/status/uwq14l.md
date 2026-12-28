# Meteor spell (branch uwq14l, 2026-12-28)

On top of h7utny (singularity, the shared cooldown rule, 25 bar slots). sneed asked for it on 2026-12-28. How it works: [abilities.md](../design/abilities.md), "Meteor".

- Done: rules, bar place 25 (Num 9), body motion (`Haul`: reach up, take hold, haul it down), look, crater, lumps, icon `ability_meteor`, one smoke phase (`spells_meteor`, it only records).
- **Never compiled or seen in Unreal.** simcheck, uecheck, the shader compile check and the casting check (`casting.py check haul`, 45 runs, 7 bodies) pass.
- sneed's numbers: 70 mana, 7 seconds, 2 minutes. All others are ours.
- **Fixed on the way:** the list of spell slots in `SpellSubsystem.cpp` ended before the singularity, so its key did nothing. It is a range now (`SpellSlotFirst` to `SpellSlotLast`), the same as on wlaftr. The meteor's own slot is 23, its place on the bar 25.
- New: `Meteors`, `MeteorFall.h`, `MeteorSubsystem`, `MeteorLook.ush`, `Rules/MeteorRules.json`, tests `MeteorTests`, `tools/meteor`.
- Shared files changed: `Abilities`, `Spells`, `SpellsMore`, `SimSpells`, `SimCyclones`, `Sim`, `Save` (section "meteors"), `Snapshot` (`meteors`), `Map`, `RoofCollapse`, `CastMotion`, `CycloneSubsystem`, `SpellSubsystem`,
  `SpellFxData.h`, `SpellArtCommandlet`, `SmokeTestSpells`, `Cues.json`, `DamageTypesMore.json`, `check_defs.py`, `install_sounds.py`.
- On the PC: new art step `meteor-art` (after `terrain-materials`).
- Look at first on the PC: the cost of the trail when the camera stands in it (`meteorWorstMs`, `Meteor.Steps`), the trail's far end against the clouds, the glow in the cracks at noon, roof boards flying outwards.
- Burning chunks: one that lay on a floor or roof that is gone, or struck a wall, falls on down to what is under it (`meteorSettle`, tested).
- Sounds: Astra's `Meteor_Sounds_1` (10 cues, 28 files, project files `uwq14l/`), not on the PC yet: unpack into `Rim3D_Codex\_backlog`, then art step `astra-gun-sounds`. Nobody has heard them in the game; `Spell_MeteorCrackle` is quiet, so it is held at 1.9 times.
- Films: `tools/meteor` (`film_sim`, `film.py`, `comp.py`, `mix.py` for the sound; `rock` in place of the point looked at follows it down).
- Checks 2026-12-28: all 397 unit test files, the 50 long runs, check_defs, uecheck, simcheck (395 files) and the shader compile check pass.
