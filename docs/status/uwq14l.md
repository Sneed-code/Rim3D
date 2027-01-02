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

## Second round (2026-12-29)

sneed on the first film: the stream goes on long after it has landed, it is smoke, so it should stop and drift up; the hollow looks basic, the hot parts should fade until only damaged ground is left; near it the ground should shake.

- The broken ground: `MeteorGround.h` (the skin), `MeteorSoil` and `MeteorEmbers` in `MeteorLook.ush`, material `M_MeteorGround` (art step `meteor-art`, needs the terrain's mud scan). The shake runs out from the strike.
- **Fixed: a meteor on a house left no hollow**, because ground levelled for a house counts as firm. Only ground that carries something else that is firm holds now (`MeteorSystem::dig`).
- New in the sim: `Fire::scorch`, `MeteorSystem::scars` (saved in section "meteors").
- Look at first on the PC: the colour of the skin's edge against the terrain round it, grass that stands through it, `meteorGroundTriangles` (about 62,000 for one hollow, no LOD), and how long the hitch is when the skin is handed over.
- Film: `meteor-3.mp4` in the project files. The smoke that rises from the hollow and the dust that jumps up as the shake goes by are not in it.
- Checks 2026-12-29: unit test files, the long runs, check_defs, uecheck, simcheck of the 12 files that see the changed headers and the shader compile check pass.

## Third round (2026-12-29)

sneed: the smoke still streams down like a geyser; it should stay in its trail and disperse slowly, also seen from far.

- Cause: the noise in the smoke was read at `place * stretch(age)`. Hundreds of metres along the way that is a pattern racing down the trail. The whole model is new: puffs that stay in the air (`MtDrift`, `MtRise`, `MtWide`, `MtStir`), noise that hangs on the birthplace only, sizes that fade over instead of being stretched.
- The burning lumps' smoke no longer flies along with them, and the soil that falls back is clods only, no curtain.
- `tools/meteor/puffs.cpp` fails if any puff goes down once it is half a second old.
- Look at first on the PC: the trail's box is far larger now (up to some 250 m wide late on), so watch its cost (`meteorWorstMs`).
- Film: `meteor-4.mp4`.
- Checks: uecheck, simcheck of MeteorSubsystem.cpp and the shader compile check pass; nothing in the sim changed since the full run of the second round.

## Fourth step (2026-12-29)

- The dark smoke over the hollow went within 2 seconds, because the burst's live gas ends there. New `MeteorPall` (material `M_MeteorPall`, made by the art step meteor-art) takes over from it and thins over some 20 seconds. The other fire spells are unchanged.
- The trail goes from the top down: a puff lives longer the later it was born, and low down it is thicker and darker. Thickness above the hollow by quarters of the picture, top to bottom: 5.8, 10.5, 11.5, 11.8 at 4 s; 0.8, 3.3, 7.4, 7.1 at 13 s; 0, 0, 0.6, 2.5 at 23 s.
- The films now fade the live gas as the game does (`comp.py`; no `GASEND` any more).
- To look at on the PC: the change from live gas to `MeteorPall` 3 to 6 seconds after the strike, what it costs when the eye stands inside it, and a strike inside a big building (the cloud doesn't know walls).
