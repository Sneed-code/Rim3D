# Magazines and reloading (2026-12-23)

sneed asked again on 12-23 for the magazines and reloads approved on 12-15. Every gun people hold now has a magazine that
is saved, runs out and is reloaded, instead of the hidden cooldown. How it works: `docs/design/reloading.md`. On top of
`mks6fz-empire`, with Astra's rigged guns (`e0y45k`) merged in. **No PR until the line is clear.**

**What is in it.** Sim: rounds, tactical and empty reloads, shells one at a time, fighters reloading behind cover and taking
turns, enemies rushing someone caught at it. Unreal: `GunReloads`, `WeaponDrawReload`: the gun's parts, the hands, the
fallen magazine, the captured body motion, Astra's sounds, the count and bar on screen. Keys: R reloads, Y rescues and
captures (a saved R for rescue moves by itself), R picks the grenade only while one is held. Art step `astra-guns` makes
the `RL_` pieces.

**Fights, before and after** (10 with the gun against 10 greatbows, 40 fights each; enemies put out of action per fight,
and shots a second with the trigger held for 90 s):

| Gun | Put out before | after | Shots/s before | after | Damage |
| --- | --- | --- | --- | --- | --- |
| revolver | 4.9 | 5.0 | 1.26 | 0.68 | x1.2 |
| autopistol (and Concord pistol) | 5.1 | 5.8 | 2.0 | 1.53 | x1.1 |
| pump shotgun | 4.3 | 4.7 | 1.59 | 0.97 | x1.3 |
| LMG (and Concord machine gun) | 8.4 | 9.1 | 11.3 | 6.0 | x1.2 |

The rest kept their damage and came out within what chance gives (12 fights each): assault, charge, hellcat, bolt-action
and sniper rifles, SMGs, chain shotgun, minigun, launchers. The incinerator's burst shots are 3 steps apart, not 1: with a
200 round tank it would have fired nearly three times as fast (now 8.6 a second, was 6.7). 40 against 40 battles: 62 and 66
fallen, was 67 and 58, as long and with as many shots.

**Also changed:** a crouched fighter who sees only an enemy's head over a rise stands up when that shows more of it (it
shot into the rise). Shooting over the combat system's `combatGunOf` no longer takes a def. Save section `combat` is 9.

**Not seen in Unreal yet.** On the PC, after `astra-guns` and the build: the `gunrange` smoke (a picture of each gun
reloading). Look at: the hand on the magazine of each gun, the gun riding in the reload's hand (`Weapons.ReloadRide 0` to
compare), the bolt hand of both bolt rifles, a magazine on the ground, lying down. The guns' places in the hands were
measured on the old models (see `e0y45k`). `tools/clipping` (branch uqvyde) is not on this branch: run its check on the
eight motions once both are together.
