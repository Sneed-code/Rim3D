# Four more spells, and mana (branch qnecy8, 2026-12-26)

On top of 4h55sp (cone of cold; holds fireball, thunderbolt, telekinesis). sneed asked for it on 2026-12-26. How it works: [abilities.md](../design/abilities.md), "Knell, Frostbolt, Starless maw, Blink".

- Done: knell (10 mana, key -), frostbolt (15, key =), starless maw (20, key [), blink (10, key 6): rules, keys, bar, aim guides, slowed time to mark three targets, casting motions on the move, live
  looks, sound cues, icons, developer tick boxes, four smoke phases in `spells`.
- **Mana, not psy, as a rule for the whole game**: every text, def, stat and name in the code. Old saves load (their keys stay `psy`, `freePsy`). The talent tree **Psy** keeps its name: it is a school, not the resource.
- New rule for everybody's eyes: dark balls in `Cover` (`setDarks`). Turrets, mechs and raiders go through it with no code of their own.
- Shared files changed: `Spells`, `SpellsMore.cpp` (new), `SimSpells`, `Abilities`, `Commands` (`AbilityAction::Mark`), `Cover`, `Snapshot`, `Save` (section `spells` at 3), `CastMotion`, `LiveGasFire`, `LiveGasPlan.h`,
  `LiveGasKernels.ush`, `LiveGasLook.ush`, `SpellArtCommandlet`, `SpellGuideShader.h`, `SpellGuideSubsystem`, `SpellGasSubsystem`, `SpellSubsystem`, `ProtagonistPawn` (`BlinkTo`), `KeyBindings`, `SoundCues/Cues.json`, `check_defs.py`.
  New: `ArcaneFxSubsystem`, `FrostShard.h`, `SpellStreak.ush`.
- **Never compiled or seen in Unreal.** Look at first: how black the maw is from inside and out, by day and by night; the camera's glide after a blink; whether slowed time feels right; the ice material on the splinter.
- 2026-12-26: all 3,516 unit tests that run (4 are switched off) and the 48 other tests pass in the cloud, check_defs, uecheck, shader check, 180 casting runs; sim halves of the four smoke phases on seeds 42, 7, 3 (mks6fz-tools/sim-halves/spells4.cpp).
- To measure on the PC: GPU stat `LiveGas` with a maw open at 4K and the camera inside it.
- Sounds are stand-in tones for all 17 new cues, for the sound trial with Astra.
- On the PC: art steps `spell-art` and `mind-art` once. Smokes: `spells`, `mind`, `profile`, `feel`.
- Shield belts (branch pw44lf): a field takes a pulse or splinter whole, push and cold too. When the two meet, the one clash is `setDomes` in `SimSpells.cpp`: pass `bolt ? FieldFlyer::Shot : FieldFlyer::Burst`.
- Films without the game: `tools/spellfilm` (needs `pip install mujoco scipy OpenEXR`); who a knell throws is a stand-in there, the push is the game's.
