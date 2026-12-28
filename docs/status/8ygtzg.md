# Time stop (branch 8ygtzg, 2026-12-28)

On top of h7utny (the singularity, the cooldown rule and the frontier pack 5bbb3984). No PR: for a later pack. How it works: [abilities.md](../design/abilities.md), "Time stop".

- Done: rules, key (Num 4, bar 20), body motion (`Halt`: an open hand that shuts on time; the weapon stays in the other hand), look with its tick box in the settings, bent sound, five cues, painted icon, one smoke phase (`spells_time_stop`, it only records).
- **Never compiled or seen in Unreal.**
- sneed's numbers: 50 mana, 90 s, 5 s. All others are ours.
- New: `SimTimeStop.cpp`, `TimeStopSpellTests.cpp`, `TimeStopSubsystem`, `TimeStopLook.ush`, `tools/timestop`.
- Shared files changed: nearly every sim system by a line or two (who is stopped), `Clock.h`, `Things.h`, `Save` (section "timestop"), `Snapshot` (`timeStop`, `held`), `CastMotion`, `SlowTime`, `SoundSubsystem`, every effect subsystem (`EffectSeconds`), `SpellSubsystem`
  (slots are a range now), `SpellArtCommandlet`, `GraphicsOptionsSubsystem`, `Cues.json`, `art_steps.json`.
- **A branch joined with this one** that adds a system which moves things or draws an effect by itself (shockwave, roots, meteor) must follow the two rules in abilities.md, or its thing goes on in stopped time.
- On the PC: new art step `time-stop-art`.
- Look at first on the PC: whether physics bears a world clock at a thousandth of its pace; cloth and hair of the caster (their own clock is a thousand times the world's); the grey picture's edge round the caster; motion blur and
  upscaling in the still picture.
