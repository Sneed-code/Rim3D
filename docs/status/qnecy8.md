# Four more spells, and mana (branch qnecy8, 2026-12-26)

On top of 4h55sp (cone of cold; holds fireball, thunderbolt, telekinesis). sneed asked for it on 2026-12-26. How it works: [abilities.md](../design/abilities.md), "Knell, Frostbolt, Starless maw, Blink".

- Done: knell (10 mana, key -), frostbolt (15, key =), starless maw (20, key [), blink (10, key 6): rules, keys, bar, aim guides, slowed time to mark three targets, casting motions on the move, live
  looks, sound cues, icons, developer tick boxes, four smoke phases in `spells`.
- **Mana, not psy, as a rule for the whole game**: every text, def, stat and name in the code. Old saves load (their keys stay `psy`, `freePsy`). The talent tree **Psy** keeps its name: it is a school, not the resource.
- New rule for everybody's eyes: dark balls in `Cover` (`setDarks`). Turrets, mechs and raiders go through it with no code of their own.
- Second round (sneed, 2026-12-26, after the first clips). Knell: Baldur's Gate 3's look and light; the same target up to three times, every pulse shoves on. Starless maw: its own side sees the black
  too, with outlines (enemies red, allies green, structures yellow); 12 s; enemies walk 60% slower, own side doesn't. Look taken from the preview pictures of the video sneed sent.
  New: `SpellSightSubsystem`, `M_MawOutline` (stencils 45 to 48 in `MindArtData.h`). `Sim::setAloft` now lifts a thrown body's hitboxes to where it flies: shots passed under it before.
- Shared files changed: `Spells`, `SpellsMore.cpp` (new), `SimSpells`, `Abilities`, `Commands` (`AbilityAction::Mark`), `Cover`, `Snapshot`, `Save` (section `spells` at 4), `CastMotion`, `LiveGasFire`, `LiveGasPlan.h`,
  `LiveGasKernels.ush`, `LiveGasLook.ush`, `SpellArtCommandlet`, `SpellGuideShader.h`, `SpellGuideSubsystem`, `SpellGasSubsystem`, `SpellSubsystem`, `ProtagonistPawn` (`BlinkTo`), `KeyBindings`, `SoundCues/Cues.json`, `check_defs.py`.
  New: `ArcaneFxSubsystem`, `FrostShard.h`, `SpellStreak.ush`.
- **Never compiled or seen in Unreal.** Look at first: how black the maw is from inside and out, by day and by night; whether the outlines read well over it; whether the knell's green lights (48 to 95 cd) are right by day; the camera's glide after a blink; whether slowed time feels right; the ice material on the splinter.
- 2026-12-26: all 3,516 unit tests that run (4 are switched off) and the 48 other tests pass in the cloud, check_defs, uecheck, shader check, 180 casting runs; sim halves of the four smoke phases on seeds 42, 7, 3 (mks6fz-tools/sim-halves/spells4.cpp).
- Second round, same day: whole unit suite and the 48 other tests pass again, check_defs, uecheck, `KInk` shader check, sim half with three pulses on one body (seeds 42, 7, 3: thrown 9.6, 8.5, 2.3 m).
- To measure on the PC: GPU stat `LiveGas` with a maw open at 4K and the camera inside it.
- Sounds are stand-in tones for all 17 new cues, for the sound trial with Astra.
- On the PC: art steps `spell-art` and `mind-art` once. Smokes: `spells`, `mind`, `profile`, `feel`.
- Shield belts (branch pw44lf): a field takes a pulse or splinter whole, push and cold too. When the two meet, the one clash is `setDomes` in `SimSpells.cpp`: pass `bolt ? FieldFlyer::Shot : FieldFlyer::Burst`.
- Films without the game: `tools/spellfilm` (needs `pip install mujoco scipy OpenEXR`); who a knell throws is a stand-in there, the push is the game's.
