# Singularity, the gravity spell (branch h7utny, 2026-12-27)

On top of amxbhh. sneed asked for it on 2026-12-27. How it works: [abilities.md](../design/abilities.md), "Singularity".

- Done: rules, key (Delete, slot 18; the bar has 19 slots, End is kept for the psychic scream), developer tick box, body motion (`Crush`), look, leaning walls and roofs, debris, plants and wind, one smoke phase
  (`spells_singularity`, it only records).
- **Never compiled or seen in Unreal.** simcheck, uecheck, the shader compile check and the casting check (`casting.py check crush`, 45 runs, 7 bodies) pass; so do the
  gravity, cyclone, spell, ability, action bar, save and defs tests. Icon `ability_singularity` is painted.
- sneed's numbers: 30 mana, 8 seconds. All others are ours.
- New: `Gravity`, `GravityWell.h`, `GravitySubsystem`, `GravityFlex`, `SingularityLook.ush`, `Rules/GravityRules.json`, tests `GravitySpellTests`, `tools/singularity`.
- Shared files changed: `Abilities`, `Spells`, `SimSpells`, `SimCyclones`, `Sim`, `Save` (section "singularities"), `Snapshot` (`wells`), `CastMotion`, `CycloneDebris.h`, `CycloneSubsystem`, `WindSubsystem`, `LooseSubsystem`, `SpellSubsystem`,
  `RoofLookSubsystem`, `WallKitSubsystem.h`, `BuildingSubsystem.h`, `IsmDiff.h`, `FoliageMaterialsCommandlet`, `SpellArtCommandlet`, `Cues.json`, `check_defs.py`, `install_sounds.py`.
- On the PC: new art step `singularity-art`; `foliage-materials` and `cyclone-art` run again.
- Look at first on the PC: the material (it reads the finished picture through `SceneColor` with its own coordinates; that was never tried), the cost of `FGravityFlex` in a big base (`wellWorstMs`), whether plants lean in.
- Sounds: set `Spell_Sounds_4` (26 files by Astra, project files h7utny/Spell_Sounds_4.tar.gz) into `Rim3D_Codex\_backlog`, then art step `astra-gun-sounds`. `Spell_WellShut` begins half a second before the hole shuts, so its crack falls on the moment.
- 2026-12-28, sneed: no light round it. Disc, glow, dust and lamp are gone; a pure black ball stays, with space drawn in, dragged round and rippling round it (no true lensing: its mirrored rings look like glass).
- 2026-12-28: every slot from 6 to 24 answers to its key (`SpellSlotFirst`, `SpellSlotLast`); before, the singularity (16) had none.
- 2026-12-28, sneed: every spell waits. One rule by mana in `Rules/AbilityRules.json` (10 s under 25 mana, 20 s from 25 on); a def names `cooldown` only where sneed gave one or it was set before (telekinesis, fireball, thunderbolt).
  The bar has 25 slots now, 20 to 25 for the spells still to come. This branch holds the frontier pack (5bbb3984) and is the base of those spells.
- Full round 2026-12-28 on e643f35a: all test groups pass here on Linux.
- Full round 2026-12-27: all tests pass here on Linux; simcheck over all 382 files clean.
