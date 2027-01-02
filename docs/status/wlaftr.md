# Entangling roots (branch wlaftr, 2026-12-28)

On the shared spell base 4698e8cd. sneed asked for it on 2026-12-28. How it works: [abilities.md](../design/abilities.md), "Entangling roots".

- Done: rules, slot 22, developer tick box, body motion of the caster (`Roots`) and of whoever is bound (`Bound`), wrapping rule, look, ground that breaks, torn pieces, three smoke phases (`spells_roots`, `spells_roots_beast`,
  `spells_roots_torn`, they only record).
- **Never compiled or seen in Unreal.** simcheck and uecheck pass, the shader compile check and the casting check (`casting.py check roots bound`, 90 runs) too.
- sneed's numbers: 10 mana, 5 seconds, 10 seconds of cooldown. All others are ours.
- New: `Roots`, `RootShape`, `RootsSubsystem`, `BodySkin` (the drawn skin of any body as points; the ice uses it now too), `RootLook.ush`, tests `RootsSpellTests`, `tools/rootfx`.
- Mended on the way, for every spell: `SpellSubsystem` had a list of key slots that ended at 15, so later spells (the singularity too) answered to no key. It is a range now, 6 to 24.
- Shared files changed: `Abilities`, `Spells`, `SpellsChain`, `SimSpells`, `Sim`, `Save` (section for the roots), `Snapshot` (`rooted`), `CastMotion`, `SpellSubsystem`, `FrostSubsystem`, `IceHold.h`, `PawnActor`, `AnimalActor`,
  `SpellFxData.h`, `SpellArtCommandlet`, `Cues.json`, `check_defs.py`.
- On the PC: new art step `roots-art`. Icon `ability_entanglingroots` is painted. Sounds: set `Spell_Sounds_Roots` (24 files by Astra, project files wlaftr/Spell_Sounds_Roots.tar.gz) into `Rim3D_Codex\_backlog`, then art step `astra-gun-sounds`.
- Whole core test suite run in the cloud on 2026-12-28 (3947 cases). One failed only while the machine was also rendering, a stopwatch check in `LooseJointTests`; alone it passes.
- Merging with the meteor (branch uwq14l, slot 25): the key range in `SpellSubsystem` must then go up to 25.
- Look at first on the PC: how late the roots come after the word (`rootsLateSeconds`, about 0.3 to 0.5 s expected), the cost of a big beast (`rootsWorstMs`), somebody bound in bed (the strands may cut the bed).
