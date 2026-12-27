# Psychic scream (branch vfyhgz, 2026-12-27)

On top of amxbhh (chain lightning and flight), with the gravity thread's 19-slot action bar picked in. How it works: [abilities.md](../design/abilities.md), "Psychic scream".

- Done: rules, key (End, slot 19), developer tick box, body motion, look, three sound cues, icon, one smoke phase (`spells_scream`, only records, see record-only-checks.md).
- **Never compiled or seen in Unreal.** simcheck, uecheck and check_defs pass; whole suite online on commit 1feeb9cc (Linux and Windows); after it only the sound set was added.
- sneed's: 25 mana, cone, living enemies only, cower or flee a bit, 4.5 s. Ours: 12 m, 35 degrees to each side, 25 s wait, 0.55 s to cast, who cowers and who runs, 14 m at most.
- New: `Dread` (sim, saved in section "dread"), `PsychicScreamTests`, kind 5 in `SpellStreak.ush`.
- Shared files changed: `Abilities`, `Spells`, `SimSpells`, `Sim`, `Save`, `Snapshot`, `Fighters` (`shaken`, `bolt`), `Animals`/`AnimalFights` (`frighten`), `SimMotions`, `CastMotion`, `ArcaneFxSubsystem`,
  `SpellSubsystem`, `PawnActor`, `AnimalActor`, `SmokeTestSpells`, `SoundCues/Cues.json`, `check_defs.py`.
- With the gravity branch: both add to `SpellSlots`, the ability kinds (11 is theirs, 12 ours) and `SpellStreak`/`ArcaneFx` lists. Keep both sides.
- On the PC: sound set `Psychic_Sounds_1` (12 files by Astra, project files vfyhgz/Psychic_Sounds_1.tar.gz) into `Rim3D_Codex\_backlog`, then art step `astra-gun-sounds`; `spell-art` runs again by itself (the shader changed). Smoke `spells`.
- Look at first on the PC: how bright it is at noon and at night, the change from standing to cowering, animals lying down, frames while the box fills the screen.
- Film without the game: `tools/spellfilm` (`scream`).
