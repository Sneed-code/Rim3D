# Chain lightning and flight (branch amxbhh, 2026-12-27)

On top of mks6fz-people. sneed asked for it on 2026-12-27. How it works: [abilities.md](../design/abilities.md), "Chain lightning" and "Flight".

- Done: both spells with rules, keys (`'` and Backspace, slots 16 and 17), developer tick boxes, body motion, look, sound cues, icons, three smoke phases (`spells_chain`, `spells_flight`, `spells_flight_land`; they only record, see record-only-checks.md).
- **Never compiled or seen in Unreal.** simcheck and uecheck pass.
- Ours, not sneed's: flight costs 25 mana and waits 40 s; damage 45, reach 25 m, wait 12 s of the lightning.
- New: `Levitate`, `FloatMotion`, `SpellsChain.cpp`, `LevitateSubsystem`, tests `ChainFlightSpellTests`, `FloatMotionTests`.
- Shared files changed: `Abilities`, `Spells`, `SpellsMore.cpp`, `SimSpells`, `SimAbilities`, `Sim`, `Save`, `Snapshot`, `Commands` (`AbilityAction::Fly`, `Land`), `Fighters`, `Flight`, `Riding`, `MovementSystem`, `SimWings`, `ActionBar.h` (17 slots),
  `Lightning`, `CastMotion`, `LightningBoltSubsystem`, `SpellSubsystem`, `PawnActor`, `PawnCastNode`, `MakeHumanAnimInstance`, `FightSubsystem`, `BodyLifeSubsystem`, `ProtagonistPawn`, `ProtagonistSubsystem`, `SimSubsystem`, `KeyBindings`, `SoundCues/Cues.json`, `check_defs.py`, `install_sounds.py`.
- Look at first on the PC: whether struck bodies keep their shape in the light; whether the leaps read by day; how strong the shimmer is at 4K; the camera when flying fast and over roofs; the feet at take-off and landing.
- On the PC: sound set `Spell_Sounds_3` (27 files by Astra, project files amxbhh/Spell_Sounds_3.tar.gz) into `Rim3D_Codex\_backlog`, then art step `astra-gun-sounds`; smoke `spells`. No new art steps.
- Films without the game: `tools/spellfilm` (`chain`, `flight`).
- Checked in the cloud 2026-12-27: the 99 spell, flight, bar, ability and casting-motion tests, sim halves of the three new smoke phases (seeds 42, 7, 3), 90 casting runs on seven bodies (no clipping, feet stay), check_defs, uecheck, simcheck. Whole suite online on commit 2c3066397.
