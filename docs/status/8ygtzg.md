# Time stop (branch 8ygtzg, 2026-12-28)

On top of h7utny (the singularity, the cooldown rule and the frontier pack 5bbb3984). No PR: for a later pack. How it works: [abilities.md](../design/abilities.md), "Time stop".

- Done: rules, key (Num 4, bar 20), body motion (`Halt`, second round, as sneed asked: arms flung wide, off the ground, a shout, down again), a huge ball of bent space, the grey at once, with its tick box in the settings, bent sound, five cues, painted icon, one smoke phase (`spells_time_stop`, it only records).
- **Never compiled or seen in Unreal.**
- sneed's numbers: 50 mana, 90 s, 5 s. All others are ours.
- New: `SimTimeStop.cpp`, `TimeStopSpellTests.cpp`, `TimeStopSubsystem`, `TimeStopLook.ush`, `tools/timestop`.
- Shared files changed: nearly every sim system by a line or two (who is stopped), `Clock.h`, `Things.h`, `Save` (section "timestop"), `Snapshot` (`timeStop`, `held`), `CastMotion`, `SlowTime`, `SoundSubsystem`, every effect subsystem (`EffectSeconds`), `SpellSubsystem`
  (slots are a range now), `SpellArtCommandlet`, `GraphicsOptionsSubsystem`, `Cues.json`, `art_steps.json`.
- **A branch joined with this one** that adds a system which moves things or draws an effect by itself (shockwave, roots, meteor) must follow the two rules in abilities.md, or its thing goes on in stopped time.
- Sounds: set `Spell_Sounds_TimeStop` (14 files by Astra, project files 8ygtzg/Spell_Sounds_TimeStop.tar.gz) into `Rim3D_Codex\_backlog`, then art step `astra-gun-sounds`.
- On the PC: new art step `time-stop-art`.
- Rewinding time was looked at too; sneed chose on 2026-12-28 to leave it out. (Going back needs a save every second, 20 ms and 3 MB on a 512 map, and loading one takes 2 to 3 s.)
- Look at first on the PC: whether physics bears a world clock at a thousandth of its pace; cloth and hair of the caster (their own clock is a thousand times the world's); the grey picture's edge round the caster; motion blur and
  upscaling in the still picture.
