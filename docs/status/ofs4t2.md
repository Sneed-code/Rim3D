# Crushing wave spell (branch ofs4t2, 2026-12-31)

On top of mks6fz-small (1aa0646af). sneed asked for it on 2026-12-31. How it works: [abilities.md](../design/abilities.md), "Crushing wave".

- Done: water that flows (`WaveWater`), rules (`Waves`), breaking walls by the storm's own rule, casting move (`cast::Kind::Tide`), look, mist, drops, wet ground and bodies, floating planks, sound cues, master menu names, icon, two smoke phases (`spells_wave`, `spells_wave_drains`; they only record).
- **Never compiled or seen in Unreal.**
- sneed's: 25 mana, a big surf wave, small damage, great force by weight and strength, fires go out, gone in about 15 s, wet as after rain. All other numbers are ours.
- **Joining:** spell slot 34, bar place 36. This branch adds ActionSlot32 to 36 (Num *, Num -, Num +, Pause, Scroll Lock) and `kBarSlots` 36: keep one copy. Slots 30, 31 are shadowbolt and frost nova, 32, 33 flurry and guard. New kinds stand before `Dash` in `AbilityKind`.
- **Joining the guard:** `CombatSystem::guards(pawn, x, y)` stops a shove at somebody who holds a guard up; `WaveSystem::people` should ask it too.
- Save section "waves"; Snapshot has `waves`.
- On the PC: art step `wave-art`, then `astra-gun-sounds` once `Spell_Sounds_Wave.tar.gz` (project files `ofs4t2/`) is in `_backlog`; smoke `spells`.
- Sounds: Astra's `Spell_Sounds_Wave` (6 cues, 17 files). Strikes are layered out of other takes; `Spell_WaveStrike_02` and `Spell_WaveCall_01` are the weakest. The runoff is recorded quietly and held at 1.8 times.
- Look at first on the PC: the crest's lean seen from the side, water against walls, the mist's cost with the camera inside it, how wet ground meets walls.
- Known: no AI casts it (none casts any spell of this list yet); vehicles take the shove as `Push.h` gives it; planks (screen only) don't hurt anybody.
- Films: `crushing-wave-2.mp4` in the project files. sneed 2026-12-31: good, likes the clear water; wanted it a little more real, so foam is torn into streaks and the spray has drops of many sizes.
- Checks 2026-12-31: 4,121 of 4,122 unit tests (LooseJointTests' stopwatch misses its limit on the cloud machine, code not touched here), the 50 long runs, check_defs, uecheck, simcheck of the changed files, the shader compile check and the casting check pass on Linux. No Windows build, no online run.
