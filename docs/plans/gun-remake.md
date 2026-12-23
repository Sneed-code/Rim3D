# Gun remake: every gun photoreal, with real reloads (plan for sneed to approve)

sneed, 2026-12-15: remake all guns with Astra at extreme photorealism, with moving parts, gun animations, swappable
magazines, visible rounds, ejected casings and strong layered sounds; then real reloads (ammo, magazines, tactical
and empty reloads) instead of the hidden cooldown (`docs/design/aiming.md` "Cooldown bursts"). This file is the plan
and the numbers. **sneed approved it 2026-12-15; the nine jobs started that evening** (`tools/astra_backlog/guns_launch.py`:
three at a time beside the PC queue, the rest handed to the queue's side lane at bedtime).

**Built 2026-12-23:** the reloads themselves, [docs/design/reloading.md](../design/reloading.md).

## How it fits together

1. **Job 1 (Astra, this plan): the guns themselves.** Each gun is a rigged model whose moving parts (slide, bolt,
   magazine, hammer, cylinder, pump, belt, barrels) are bones with their own clips (fire, last round lock-back, mag
   out, mag in, chamber, check, jam, clear jam). Each gun also marks **hand points** (mag well, charging handle,
   pump, foregrip...) and lists **events** in its clips (mag free, mag seated, handle released...).
2. **Job 2 (later): the body reloads from mocap.** One real motion-capture body clip per *kind* of reload (not per
   gun). In game the arms are bent by IK so the hands land on that gun's own hand points, and the gun's clip and
   sounds fire on the events. Same body clip, any rifle; the hands still meet the right handle.
3. **Game side (later):** ammo, magazines you carry, reload logic, AI reloading in cover, the ammo UI.

## Astra jobs (Codex Astra 6.3 HIGH, final quality, one gun per job, PC queue side lane)

Briefs: `tools/astra_backlog/briefs/`. Each job's `BRIEF.md` = `_shared.md` + `_guns_shared.md` (models) or
`_guns_sounds.md` (sounds) + the job file. Model jobs get `old/<Def>/` (old model and contact sheet); sound jobs get
`sounds_in/` (the game's current gun recordings and `sources.json`).

| Job | Guns | Why grouped |
| --- | --- | --- |
| Guns_Pistols | autopistol, machine pistol, revolver | one-handed |
| Guns_Rifles | assault rifle, heavy SMG, hellcat rifle, bolt-action rifle, sniper rifle | shoulder guns with box mags or bolts |
| Guns_Shotguns | pump shotgun, chain shotgun, tech shotgun | shotguns |
| Guns_Heavies | LMG, minigun, incinerator | belts, boxes, tanks (replaces the gun half of `NeonRemake_GunsCore`) |
| Guns_Launchers | grenade, incendiary, smoke, EMP, toxbomb, triple rocket, doomsday | single-shot and tube launchers |
| Guns_Energy | charge rifle, charge lance, pulse laser (new model), needle gun, heavy charge blaster | power cells |
| Guns_Sounds_A | the pistol, rifle and shotgun sounds | 11 guns |
| Guns_Sounds_B | the heavy, launcher and energy sounds | 15 guns |
| Guns_Sounds_Shared | casings and mags by surface, handling, bullet impacts by surface, near misses | every gun |

Not remade: bows, pila, magnet gauntlets (not firearms; their own work), and the mech-only weapons (mini-shotgun,
mini-flameblaster, thump cannon, needle launcher, charge blaster turret: part of the mech models) and turrets.
Each landed job is wired in its own small PR (import, guns.json points from the sockets, cue files), PC test, merge,
update; the old models stay until a gun's new one passes. **2026-12-21 (branch e0y45k): all 26 guns and the three
sound jobs wired at once** (`tools/astra_guns/`, art steps `astra-guns` and `astra-gun-sounds`; status note
`docs/status/e0y45k.md`): rigid parts posed ready to fire, shots with distant layer and outdoor tail. The rigs and
clips wait in `Rim3D_Codex\_backlog\Gun_*` for Job 2.

## Magazines and reload times (sneed to approve)

Times are real seconds at normal speed for a pawn with Shooting 10 (skill 0 takes 1.3x, skill 20 takes 0.7x).
**Tactical** = a round still in the chamber (just swap the mag); **empty** = the gun ran dry (swap plus rack, bolt
release or the like). The "now" column is the game's current `reloadTime` (unused today). Starred numbers are new:
those guns never reloaded before.

| Gun | Feeds from | Rounds | Now | Tactical | Empty | Body reload family |
| --- | --- | --- | --- | --- | --- | --- |
| Autopistol | box mag | 15 | 2.0 s | 1.8 s | 2.2 s | Pistol |
| Machine pistol | stick mag | 20 | 2.0 s | 1.9 s | 2.3 s | Pistol |
| Revolver | 6-shot cylinder | 6 | 4.0 s | 4.0 s (all six out, speed strip) | 4.0 s | Revolver |
| Assault rifle | curved mag | 30 | 2.5 s | 2.2 s | 2.8 s | Rifle mag |
| Heavy SMG | straight mag | 30 | 2.2 s | 2.0 s | 2.6 s | Rifle mag |
| Hellcat rifle | bullpup mag | 30 | 2.5 s | 2.3 s | 2.8 s | Bullpup mag |
| Bolt-action rifle | internal, stripper clip | 5 | 3.5 s | 0.6 s per round | 3.5 s (clip) | Bolt clip |
| Sniper rifle | detachable mag, bolt | 5 | 3.5 s | 3.0 s | 3.5 s | Rifle mag + bolt |
| Pump shotgun | tube, one shell at a time | 6 | 5.0 s | 0.7 s per shell | 5.0 s (6 shells + pump) | Shotgun tube |
| Chain shotgun | drum | 10 | 4.5 s | 3.8 s | 4.5 s | Rifle mag (drum) |
| Tech shotgun | charges per shot | 1 | 2.5 s | keeps its charge-up | | none |
| LMG | belt box | 60 | 5.0 s | 5.0 s | 5.5 s | Belt-fed |
| Minigun | belt box | 250 | 8.0 s | 7.0 s | 8.0 s | Minigun box |
| Incinerator | fuel canister | 200* (10 bursts) | never | 3.5 s* | 3.5 s* | Rifle mag (canister) |
| Grenade, incendiary, smoke launcher | break-open | 1 | 5.0 s | | 3.0 s* | Break-open |
| EMP, toxbomb launcher | side breech | 1 | 5.0 s | | 3.0 s* | Break-open |
| Triple rocket launcher | 3 tubes | 3 | 6.7 s | 2.2 s per rocket | 6.7 s | Rocket tube |
| Doomsday launcher | muzzle-loaded rocket | 1 | 5.0 s | | 5.0 s | Rocket tube |
| Charge rifle | power cell | 24 | 2.5 s | 2.2 s | 2.6 s | Rifle mag (cell) |
| Charge lance | power cell | 8* | never | 2.8 s* | 3.2 s* | Bullpup mag (cell) |
| Pulse laser | power cell | 36* (12 bursts) | never | 2.4 s* | 2.8 s* | Rifle mag (cell) |
| Needle gun | needle cassette | 20* | never | 2.4 s* | 2.8 s* | Rifle mag |
| Heavy charge blaster | cell pack | 120* (5 bursts) | never | 5.0 s* | 5.5 s* | Minigun box |

Launcher reloads drop from 5.0 s to 3.0 s because with real reloads you load after every shot (today the 5.0 s was
never used). Magazine sizes are otherwise the ones already in the game's data.

## Job 2: body reloads from mocap (later, after Job 1 lands)

Hand-keyed body clips looked wrong before, so every body reload is **real motion capture**, one clip set per family:

| Family | Guns | Clips |
| --- | --- | --- |
| Pistol | autopistol, machine pistol | tactical, empty (slide release), check, tap-rack jam clear |
| Revolver | revolver | open, eject, load all, load one, close, check |
| Rifle mag | assault rifle, heavy SMG, sniper, chain shotgun, incinerator, charge rifle, pulse laser, needle gun | tactical, empty (handle or bolt release; the heavy SMG's slap), check, jam clear |
| Bullpup mag | hellcat rifle, charge lance | tactical, empty, check, jam clear (the mag is behind the grip) |
| Bolt clip | bolt-action rifle (sniper uses its bolt cycle) | bolt cycle, clip load, load one |
| Shotgun tube | pump shotgun | load one (loops), shell to port, pump, check |
| Belt-fed | LMG | cover open, box swap, lay belt, cover close, charge |
| Minigun box | minigun, heavy charge blaster | box/pack swap, feed |
| Break-open | grenade, incendiary, smoke, EMP, toxbomb | open, load, close |
| Rocket tube | triple rocket, doomsday | load per tube, shoulder |

Sources, in this order: Lyra (Epic's free sample, real mocap pistol, rifle and shotgun reloads, free for Unreal
projects), Mixamo's reload clips (some already in the game), and for the rest the video-to-mocap pipeline on the PC
(`mocap-pipeline`: stock video of a real reload turned into motion). Each clip is retargeted to our bodies, the hand
contacts get time marks, and a small tool lines the gun's events up to the body clip per gun and stretches it to the
gun's reload time. Standing, crouched and in-cover variants come from the same clips with the lower body swapped.

## Game side (later, its own threads)

- Turn `reloads` back on and retire the shot store; mag sizes and times from the table.
- Ammo types per calibre as items, stockpiles, crafting; pawns carry a number of mags (by gear: bandolier, vest).
- Tactical vs empty reload chosen by rounds left; the player reloads on **R** (sneed 2026-12-15: rescue moves to the
  capture key Y: Y on a hostile captures, Y on a downed friendly rescues);
  partial mags kept and topped up later.
- AI reloads in cover, covers each other, and counts a target's empty gun as a chance to push.
- UI: rounds in the mag, mags carried, a reload bar; casings and dropped mags left on the ground for a while.
- Gun visuals: hide spent rounds, follower, lock-back on empty, jams on worn guns (quality and HP), heat shimmer.
