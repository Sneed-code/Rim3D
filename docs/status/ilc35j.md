# Shockwave, blast wave, dragon's breath (branch ilc35j, 2026-12-28)

On top of the frontier pack with the gravity spell. sneed asked for them on 2026-12-28. How they work: [abilities.md](../design/abilities.md), "Shockwave, Blast wave, Dragon's breath".

- Done: rules, keys (Num 5, 6, 7; slots 20, 18, 19), body motions (`Shock`, `Ring`, `Breath`) with an open mouth, looks, live fire, wind, save, icons, three smoke phases that only record.
- **Never compiled or seen in Unreal.**
- sneed's numbers: 20 mana and "weakens the further it goes" for the shockwave, 5 m for the blast wave, 30 mana for the breath, waits of 10 and 20 seconds. All others are ours, the blast wave's 30 mana too.
- The blast wave hits everyone until told to spare his own: Ctrl and its key, or the tick box on the action bar page.
- New: `Surge`, `SurgeFront.h`, `WindMeets.h` (what wind breaks, taken out of `Cyclone.cpp`: both ask it), `SurgeSubsystem`, `SurgeLook.ush`, tests `SurgeTests`, `tools/surge`.
- Shared files changed: `Abilities`, `Commands`, `Spells`, `SimSpells`, `SimAbilities`, `SimCyclones`, `Sim`, `Snapshot` (`surges`, `spareOwn`), `Save` (section "surges"), `Frost` (its breath takes any burden), `CastMotion`, `ActionBar.h`,
  `SpellSubsystem`, `SpellGasSubsystem` (`Flame`), LiveGas (`FLiveGasFlame`, driven fire in `KBurn`), `PawnActor`, `MakeHumanAnimInstance`, `ColonyHudSubsystem`, `SpellArtCommandlet`, `Cues.json`, `check_defs.py`, `install_sounds.py`.
- Mended on the way: `SpellSubsystem` handled keys only up to slot 15, so the singularity's key did nothing.
- On the PC: new art step `surge-art`; the LiveGas shaders compile again. Sounds: set `Spell_Sounds_Surge` (Astra) into `Rim3D_Codex\_backlog`, then art step `astra-gun-sounds`.
- Look at first on the PC: how strongly the shockwave bends the picture, brightness of the fires at noon, whether the breath starts just in front of the lips on small, huge and muzzled heads (only a person's was filmed), the light at people close by, cost of the breath's gas.
- **When it meets the time stop branch (8ygtzg):** `SurgeSystem::step` has to stand still while time does (its age counts steps of its own), and `USurgeSubsystem::Tick` has to take its frame from `Rim3DSlowTime::EffectSeconds`.
- sneed on the first breath clip (12-28): fire in front of the lips, fists forward, crouch, arms flung back, smooth recovery. Done, second clip shown, no answer yet. Fists now close the thumb for every spell (`Rig` in `CastMotion.cpp`).
- Sounds made: project file `ilc35j/sounds/out/Spell_Sounds_Surge.tar.gz` (21 files, 6 cues; take the tar, not the loose files). Not on the PC yet. The roar may sound like a man's on a woman.
