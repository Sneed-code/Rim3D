# Magazines and reloading

sneed, 2026-12-15: real magazines and reloads instead of the hidden cooldown between bursts. The gun-by-gun times are the
approved table in [the plan](../plans/gun-remake.md); this page is how it works. Shooting itself: [aiming.md](aiming.md).

## The rules (sim)

A gun with `magazineSize` in its def, in the hands of a person, holds that many rounds and reloads. Spare magazines are
free and never run out. In the def:

| Key | What |
| --- | --- |
| `magazineSize` | rounds it holds |
| `reloadTime` | steps to reload when it has run dry (30 a second) |
| `reloadTactical` | steps with rounds still in it |
| `reloadPerRound` | loaded one at a time: steps for each round (pump shotgun, bolt-action rifle) |
| `reloadClip` | from empty a clip loads them all at once (bolt-action rifle) |
| `reloadFamily` | which body motion it uses (below) |

- **The pace of fire stayed what the bursts gave.** `CombatRules.cooldownBursts` still makes a burst three times as long
  with half the gap. The player's gun fires at that gap for as long as the trigger is held and there are rounds; a
  fighter fires a volley of one burst and waits the cooldown from its first shot.
- **Run dry,** it reloads by itself after `reloading.settleSteps` (at most the gun's own gap).
- **R** (`ReloadCommand`) reloads early. A magazine counts from 65% of the time (`reloading.magazineIn`): stopped before
  that, the old one is still in. Single rounds count one by one, and pulling the trigger ends the loading.
- Shooting skill, worn parts, tiredness and the "more rounds" talent change the time and the size as before
  (`combatGunOf`). A roll, a knock-down or a stun pauses a reload. Switching weapon drops it; each gun keeps its rounds.
- **No magazine:** turrets, bows, the pila, the tech shotgun, and anything a machine carries (its race is not humanlike:
  it feeds from its own body) keep the store of shots that refills by the cooldown.
- State: `Magazine` on the gun, `Shooter::reloadFrom` and `reloadHad` (save section `combat` version 9).

**Fighters** (`FighterSystem::tacticalReload`, `FighterRules`): behind their cover between shots they reload below half a
magazine (`reloadBelow`) when there is no shot to take, and below 0.15 (`reloadDry`) even when there is. While a friend
within 8 m (`reloadCoverRadius`) reloads, the others wait unless as good as dry. With nobody about they fill up. A tube
half full is enough to shoot at someone in sight. Enemies rush someone they catch reloading (`pushReason`).

## What you see (Unreal)

`assets/gun_reloads.json` holds, for each of the 25 rigged guns, how its loose parts and marked hand points move and the
steps of its reload. `tools/astra_guns/gun_reloads.py` makes it from Astra's rigs; never edit it by hand. The art step
`astra-guns` cuts each model the same way into `RL_Core` and one `RL_<Part>_P` for each part.

`WeaponDrawReload.cpp` plays it over the sim's own reload time, however long that is on this pawn:

1. **The gun** becomes its pieces while it reloads and is one model again after, so guns at rest cost nothing more. Past
   45 m only the body moves. A pump or a bolt is worked after each shot too (`cycle`).
2. **The other hand** goes to the gun's marked points by the arm solver. At the pouch it follows the body motion, and the
   magazine is in it. The hand on the grip works the bolt of the two bolt rifles.
3. **An empty magazine falls** and clatters by what it is and what it lands on; one with rounds left goes back to the pouch.
4. **The body** plays a captured reload, timed so its hand is at the pouch, the well and the bolt when the gun's is.
5. **A gun comes to the hand that loads it.** Rifles and shotguns ride in the hands of the captured motion. Guns with
   `reloadHeld` in their def (break-open, tube, belt, box and revolver) stay at their own place, but come back along their barrel (30 cm at most) and a little towards
   the shoulder until every marked point is within the arm's reach. If that isn't enough for all of them (rocket launcher, heavy
   charge blaster), or if they all lie within 25 cm of the grip (break-open launchers), the gun stays where it is held, and the hand lets go of what is too far instead of pointing at it with a stiff
   arm. A rifle whose hand can't reach its grip while riding is held at its place from then on.
6. **Sounds** are Astra's, on the moments in the gun's own motion.

| Family | Captured motion | Guns |
| --- | --- | --- |
| Pistol | Firearms/A_Reload | autopistol, machine pistol |
| RifleMag | Firearms/A_Reload2 | rifles, SMGs, energy rifles, chain shotgun, incinerator, sniper rifle |
| BullpupMag | Firearms/A_Reloading1 | hellcat rifle, charge lance |
| Revolver, BreakOpen | Firearms/A_Reloading | revolver; grenade, smoke, EMP and toxbomb launchers |
| BeltFed, MinigunBox, RocketTube | Firearms/A_Reload1 | LMG; minigun; rocket launchers |
| BoltClip, ShotgunTube | ShotgunReload/A_ShotgunReload, repeated | bolt-action rifle; pump shotgun |
| Prone | Firearms/A_ProneReloading | any gun, lying down |

All are real motion capture (Mixamo), none posed by hand. A motion of its own for a family is one line in `BODIES`.

Concord guns have one-piece models and no reload of their own: they get the body motion and the plain sound.

Console: `Weapons.Reloads 0` body only; `Weapons.ReloadRide 0` keeps the gun at its place on the body instead of in the
hand of the motion. On screen: rounds and magazine size, a pip for each round, and a bar that fills over the reload.

## A new gun

Put `magazineSize`, the times and `reloadFamily` in its def, its rig in `GUNS` of `gun_reloads.py` (which clips, which bones,
which hand points), its `RL_` names in `assets/codex_art.json`, and run the script. `tools/check_defs.py` checks the names.

Tests: "Reloading: ..." in `AimingTests.cpp`, `FighterReloadTests.cpp`. The `gunrange` smoke reloads every gun and takes a
picture of each.

Launchers do run out: `launcher-ammo.md`.
