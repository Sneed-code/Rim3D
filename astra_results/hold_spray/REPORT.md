# Area B  /  Holds and firing patterns

14 December 2026 · `astra-hold_spray` · base `9632afcdc69cf221463fec5f55d84a00d2c9b9fd`

[Browse all 134 images offline](index.html) / [Bundle recovery check](recover.log) / [Delivery checks](verify.log)

**The working files are changed. The original checkout could not be committed.** Git could not create `.git/index.lock` because the sandbox mounts that directory read-only. I made three commits on the same branch name and base using [local Git metadata](branch.git), and verified that their combined binary diff matches the checkout byte for byte. [Verified Git bundle](astra-hold_spray.bundle) · [three mail patches](astra-hold_spray.patch) · [single diff](changes.diff) · [verification log](package.log). Nothing pushed. The changes are already present in the working files, so applying a patch on top of them would duplicate them.

| Commit | Purpose |
|---|---|
| c12c95bbb | Fit holds and change sustained fire, with sim tests |
| a6f6fb8eb | Arm motion, holster path and drawing smoke |
| 4bd323906 | Camera, tracers and range checks |

## What the measurements say

- Across 198 static pose and rig pairs, 334 hand samples per version, the worst estimated palm miss fell from **19.62 to 1.51 cm**. Samples over 3 cm fell from 55 to 0. The largest wrist shortfall fell from 17.51 to 0.43 cm. Negative weapon to body clearances fell from 65 poses to 0. The smallest final margin was only 0.06 cm.
- In the 15-sample raises and blocks, the largest elbow step fell from **45.03 to 8.72 cm**. The samples are evenly spaced in transition time. They are not captured game frames and the elbow is outside PopGuard's pelvis, head and foot test.
- At 25 m the LMG's 90% radius fell from **4.56 to 0.78 m**. The heavy blaster fell from 9.01 to 1.77 m. Minigun stayed at 0.15 m with zero simulated lift. The pump now fires nine pellets sharing the original damage. Armour and individual wound outcomes can therefore change.
- **Open risk** — some arms still touch or cross the conservative weapon shapes, particularly during the raise. Unreal was deliberately left closed. No claim here about live PopGuard, animated hair, fingers, scopes, clothing or passing PC smoke. The C++ and Blender checks below are independent measurements.

## Verification

- [MSVC Release build](resume.log) with Ninja at four jobs. A first attempt caught a compound doctest expression that MSVC rejected. I split the assertion and rebuilt. [Full CTest](full.log) passed **42/42** in 1,150.55 seconds including unit, scenarios, replay, save/load and performance. The last minigun carry adjustment was made during this run. [Final focused rerun](finaltests.log) passed **79/79**, 165,747 assertions, after the data edits. `python tools/check_defs.py` checked 2,406 defs with zero problems. `git diff --check` passed.
- [Key audit](audit.log) compared changed JSON against the base, including duplicate keys and unaltered accuracy, timings, damage totals, stores and projectile speeds. No changes to hit reactions, melee attacks, stamina, saves, input, asset builds, animation windows or root paths. The 97 MotionClips and SoulsRules were checked for scope. Only the two existing pila clips participate in this area's throw and redraw. Their windows stay at 1.85 + 1.4 s and 0 + 1.7 s, with events at 0.55 s and 0.85 s.
- Blender 5.3 Beta ran headless with four threads. Its shared Mixamo rig is a skeleton. I used the actual creator male and female FBXs for the arm lengths and knuckles, and the source models under the main checkout's read-only raw asset tree. All 43 rack FBXs loaded. No generated assets or Unreal packages changed. The local game-dev adapter was absent. Workbench emitted file cleanup warnings on exit, but the contact sheets were written and inspected.

## Hold inventory and results

[Every grip and place](inventory.csv) lists before and after points in model cm, support mode and rotations. [Per-hand solver readings](arms.csv) give wrist flex and deviation, forearm twist, elbow angle, reach, swivel, hand roll, grip error and clearances. [Transition samples](transitions.csv) give the two-body sweeps. [Blender studies](previews) use the creator torso, the real weapon mesh and simplified arms with hand markers. [Draw studies](draws) isolate the weapon path against the torso. They show neither skinned fingers nor in-engine animation.

The table combines the two rigs. Gap is the worst palm-to-grip distance. Body and draw are minimum weapon-to-body clearances. Negative means overlap. Arm is the worst arm-to-weapon tube score after the change, summed over upper and lower arm per hand. All in cm. The paired cuffs are meant to enclose the forearms. The **review** flag marks residual arm scores over 2.5 cm, not a waiver of the live check.

| Model and preview | Style | Verdict | Gap old / new | Body old / new | Draw old / new | Arm |
|---|---|---|---:|---:|---:|---:|
|[BoltActionRifle](previews/Gun_BoltActionRifle.jpg)|Rifle|Fixed / review|10.28 / 0.02|-2.86 / 2.07|[-12.07 / 2.08](draws/Gun_BoltActionRifle.jpg)|4.30|
|[AssaultRifle](previews/Gun_AssaultRifle.jpg)|Rifle|Fixed|5.18 / 0.25|-2.22 / 1.98|[-12.17 / 2.18](draws/Gun_AssaultRifle.jpg)|1.11|
|[Autopistol](previews/Gun_Autopistol.jpg) · [single](previews/Gun_Autopistol__single.jpg)|Pistol|Fixed / check stow|2.73 / 1.26|7.25 / 19.20|[-2.43 / -0.41](draws/Gun_Autopistol.jpg)|0.00|
|[PumpShotgun](previews/Gun_PumpShotgun.jpg)|Rifle|Fixed / review|2.95 / 0.00|-1.21 / 2.39|[-12.16 / 0.75](draws/Gun_PumpShotgun.jpg)|4.07|
|[GrenadeLauncher](previews/Gun_GrenadeLauncher.jpg)|Rifle|Fixed|4.28 / 1.51|-4.54 / 0.47|[-12.15 / 4.04](draws/Gun_GrenadeLauncher.jpg)|1.89|
|[TripleRocketLauncher](previews/Gun_TripleRocketLauncher.jpg)|Rifle|Fixed / check stow|4.95 / 1.00|-12.28 / 1.01|[-13.19 / -0.08](draws/Gun_TripleRocketLauncher.jpg)|0.05|
|[Minigun](previews/Gun_Minigun.jpg)|Rifle|Fixed / check stow|2.15 / 0.00|-3.62 / 2.23|[-12.05 / -0.91](draws/Gun_Minigun.jpg)|0.42|
|[LMG](previews/Gun_LMG.jpg)|Rifle|Fixed|4.34 / 0.08|0.28 / 2.64|[-12.08 / 2.67](draws/Gun_LMG.jpg)|1.26|
|[ChainShotgun](previews/Gun_ChainShotgun.jpg)|Rifle|Fixed|8.78 / 0.48|-1.63 / 3.97|[-11.87 / 3.21](draws/Gun_ChainShotgun.jpg)|1.21|
|[ChargeRifle](previews/Gun_ChargeRifle.jpg)|Rifle|Fixed|3.58 / 0.00|-5.06 / 1.57|[-12.08 / 2.12](draws/Gun_ChargeRifle.jpg)|2.10|
|[HeavySMG](previews/Gun_HeavySMG.jpg)|Rifle|Fixed|2.26 / 0.00|-1.63 / 0.06|[-12.04 / 3.83](draws/Gun_HeavySMG.jpg)|1.49|
|[MachinePistol](previews/Gun_MachinePistol.jpg) · [single](previews/Gun_MachinePistol__single.jpg)|Pistol|Fixed / check stow|2.35 / 0.97|-4.17 / 13.00|[-7.54 / -1.43](draws/Gun_MachinePistol.jpg)|0.00|
|[Revolver](previews/Gun_Revolver.jpg) · [single](previews/Gun_Revolver__single.jpg)|Pistol|Fixed / check stow|2.39 / 0.99|2.48 / 17.90|[-4.44 / -1.45](draws/Gun_Revolver.jpg)|0.00|
|[SniperRifle](previews/Gun_SniperRifle.jpg)|Rifle|Fixed|3.10 / 0.01|-3.57 / 0.93|[-12.16 / 0.22](draws/Gun_SniperRifle.jpg)|1.67|
|[ChargeLance](previews/Gun_ChargeLance.jpg)|Rifle|Fixed / review|14.46 / 0.43|-4.25 / 1.18|[-12.03 / 2.30](draws/Gun_ChargeLance.jpg)|3.61|
|[HeavyChargeBlaster](previews/Gun_HeavyChargeBlaster.jpg)|Rifle|Fixed / review|6.84 / 0.00|-8.45 / 0.50|[-12.58 / 2.10](draws/Gun_HeavyChargeBlaster.jpg)|6.43|
|[NeedleGun](previews/Gun_NeedleGun.jpg)|Rifle|Fixed|14.71 / 0.35|-4.13 / 3.67|[-12.14 / 2.36](draws/Gun_NeedleGun.jpg)|2.44|
|[IncendiaryLauncher](previews/Gun_IncendiaryLauncher.jpg)|Rifle|Fixed|4.07 / 1.51|-3.67 / 0.47|[-12.15 / 4.04](draws/Gun_IncendiaryLauncher.jpg)|1.89|
|[SmokeLauncher](previews/Gun_SmokeLauncher.jpg)|Rifle|Fixed|4.28 / 1.51|-4.54 / 0.47|[-12.15 / 4.04](draws/Gun_SmokeLauncher.jpg)|1.89|
|[EMPLauncher](previews/Gun_EMPLauncher.jpg)|Rifle|Fixed|2.60 / 0.00|-3.64 / 0.47|[-12.17 / 2.94](draws/Gun_EMPLauncher.jpg)|0.00|
|[DoomsdayLauncher](previews/Gun_DoomsdayLauncher.jpg)|Rifle|Fixed|2.70 / 0.00|-11.69 / 2.72|[-12.63 / 2.63](draws/Gun_DoomsdayLauncher.jpg)|0.79|
|ShortBow|Bow|Fine, clip-driven|0 by attachment|stave 115.0 cm|back|see clips|
|RecurveBow|Bow|Fine, clip-driven|0 by attachment|stave 145.3 cm|back|see clips|
|Greatbow|Bow|Fine, clip-driven|0 by attachment|stave 185.0 cm|back|see clips|
|[Pila](previews/Gun_Pila.jpg)|OneHandBlade|Fixed|0.00 / 0.00|-1.98 / 1.50|[-9.47 / 1.50](draws/Gun_Pila.jpg)|0.00|
|[TechShotgun](previews/Gun_TechShotgun.jpg)|Rifle|Fixed|11.26 / 0.01|-0.23 / 1.28|[-12.15 / 0.87](draws/Gun_TechShotgun.jpg)|1.33|
|[HellcatRifle](previews/Gun_HellcatRifle.jpg)|Rifle|Fixed|3.74 / 0.00|-5.28 / 1.24|[-12.13 / 3.09](draws/Gun_HellcatRifle.jpg)|2.12|
|[ToxbombLauncher](previews/Gun_ToxbombLauncher.jpg)|Rifle|Fixed|19.44 / 0.00|-3.76 / 3.83|[-12.62 / 1.94](draws/Gun_ToxbombLauncher.jpg)|1.58|
|[Incinerator](previews/Gun_Incinerator.jpg)|Rifle|Fixed|19.62 / 0.01|-3.32 / 3.42|[-12.15 / 1.78](draws/Gun_Incinerator.jpg)|2.00|
|[MagnetGauntlets](previews/Gun_MagnetGauntlets.jpg)|Magnet|Fixed / check stow|10.36 / 0.00|-9.18 / 0.65|[-12.44 / -0.82](draws/Gun_MagnetGauntlets.jpg)|cuff|
|[Knife](previews/Melee_Knife.jpg) · [shield](previews/Melee_Knife__shield.jpg)|OneHandBlade|Fixed|0.20 / 0.00|14.43 / 14.43|[-9.71 / 1.47](draws/Melee_Knife.jpg)|0.00|
|[Club](previews/Melee_Club.jpg) · [shield](previews/Melee_Club__shield.jpg)|Club|Fixed|0.00 / 0.00|13.60 / 13.23|[-11.54 / 5.54](draws/Melee_Club.jpg)|0.00|
|[Gladius](previews/Melee_Gladius.jpg) · [shield](previews/Melee_Gladius__shield.jpg)|OneHandBlade|Fixed|0.20 / 0.00|10.83 / 10.83|[-9.81 / 4.29](draws/Melee_Gladius.jpg)|0.00|
|[Mace](previews/Melee_Mace.jpg) · [shield](previews/Melee_Mace__shield.jpg)|Club|Fixed|0.00 / 0.00|10.86 / 9.65|[-9.69 / 2.78](draws/Melee_Mace.jpg)|0.00|
|[Longsword](previews/Melee_Longsword.jpg)|TwoHandBlade|Fixed|6.09 / 0.71|6.06 / 6.06|[-10.82 / 5.19](draws/Melee_Longsword.jpg)|0.00|
|[Spear](previews/Melee_Spear.jpg)|Spear|Fixed|0.00 / 0.16|-5.62 / 1.38|[-6.87 / 1.38](draws/Melee_Spear.jpg)|0.00|
|[Monosword](previews/Melee_Monosword.jpg)|TwoHandBlade|Fixed|4.43 / 0.02|13.18 / 13.18|[-11.90 / 4.98](draws/Melee_Monosword.jpg)|0.00|
|[Plasmasword](previews/Melee_Plasmasword.jpg) · [shield](previews/Melee_Plasmasword__shield.jpg)|OneHandBlade|Fixed|0.20 / 0.00|8.21 / 8.21|[-11.98 / 3.18](draws/Melee_Plasmasword.jpg)|0.00|
|[Zeushammer](previews/Melee_Zeushammer.jpg)|TwoHandBlade|Fixed|10.10 / 1.36|-6.66 / 0.91|[-12.53 / 3.47](draws/Melee_Zeushammer.jpg)|0.00|
|[BreachAxe](previews/Melee_BreachAxe.jpg)|TwoHandBlade|Fixed|9.64 / 0.84|-5.36 / 3.10|[-12.08 / 3.79](draws/Melee_BreachAxe.jpg)|0.00|
|[Ikwa](previews/Melee_Ikwa.jpg)|Spear|Fixed|0.00 / 1.49|-4.96 / 1.73|[-11.88 / 1.73](draws/Melee_Ikwa.jpg)|0.00|
|[Axe](previews/Melee_Axe.jpg) · [shield](previews/Melee_Axe__shield.jpg)|Club|Fixed|0.00 / 0.00|12.66 / 10.33|[-11.82 / 1.94](draws/Melee_Axe.jpg)|0.00|
|[Warhammer](previews/Melee_Warhammer.jpg) · [shield](previews/Melee_Warhammer__shield.jpg)|Club|Fixed|0.00 / 0.00|11.27 / 11.01|[-11.74 / 5.53](draws/Melee_Warhammer.jpg)|0.00|

### Measurement limits and special holds

[Pose reconstruction](pose.py) calls the actual compiled `colony::arm` functions through [a local measurement wrapper](arm.cpp). It uses creator rest bones at 1.0 and 0.9 placement scale, half-follow equipment sizing, the in-game elbow, twist, wrist and reach limits, stock estimate, hand frames, clavicle arc, chest search, roll, support slide and surface seating. The probes are measurement records from this checkout and depend on the local build and extracted geometry. The large scratch inputs, temporary model copies and helper binaries are kept out of the review folder in the ignored build/astra-probe-work directory. These files document the method and are not a standalone runtime. The model surface uses the game's 2.5 cm voxel rows, enlarged for large models. Both exported bodies stop at spine_03. Baseline therefore models the missing spine_05 checks as inactive. The new ribcage uses the shoulder midpoint. Body clearance is scored against the two ribcage tubes, neck, skull, hips and thighs. A zero wrist shortfall does not imply zero palm gap after clamping the turn.

These are level, square reference poses, with no retargeted upper stance, camera pitch, packs or previous-frame feedback from a turned shoulder. The [draw sweep](home.py) uses the male reference, first slot, default 14 cm back and 17 cm hip offsets, no armour, 31 samples. Negative stow margins warrant a PC check with the actual physics asset. The 15 samples of each raise or block use one 60 Hz rate limit per sample, starting settled. The club support hand is evaluated at full target weight even before its block finishes. In the game its weight eases in. Blade rest is clip-driven once released. No second-hand constraint was scored on an intentionally released hand.

- **Residuals.** With the cuffs excluded, 2,190 moving hand samples per version give 346 → 5 palm misses over 3 cm, 212 → 3 arm-to-body scores over 1.5 cm and 202 → 186 arm-to-model scores over 2.5 cm. The last count overweights transitions and includes melee. It is not the range's full-frame statistic. Five residual palm misses are on the club-style support hand entering block. Three launcher variants graze the body proxy by up to 0.05 cm mid-raise. The live skin, body shapes, gripped hand roll and frame timing require the PC pass. I rejected a trial that moved the whole lift sideways because it traded fewer forearm overlaps for more torso intersections.
- **Hair.** Using the creator female long01 hair vertices, minimum distance to the camera-to-stock and camera-to-support segments changed from 2.1 / 11.9 to 5.9 / 14.6 cm on the assault rifle. The minigun changed from 5.6 / 0.9 to 7.7 / 6.1 cm with its own 68 / 15 cm camera. [Static ray results](hair.log) list old, new at default, new at configured offset. This proxy cannot certify strand visibility. The model's side handle is within 0.9 cm of the minigun support point by triangle distance. Its original point and 10 degree freedom stay.
- **Shield small, medium, tower.** Fine by attachment. The plain offsets remain (-4, 0, -25), (-4, 0, -37), (-5, 0, -60) cm. Real models use the back-face centre on a strap at 55% of the forearm plus 5.5 cm outward. The upper guard clip lifts that arm. Weapon-side guards now keep the shield arm available. Shield previews show only the weapon-side pose.
- **Bows, pila, fists and dual wield.** The three bows use the animated left hand and right nock, the cheek anchor and the draw's own timing. No numerical claim for the live nock. Pila keeps its one-handed throw and redraw. Boxing guard remains unarmed. Dual wield remains off by default and keeps the second blade on the left fist. A club no longer requests that hand while it is occupied. Walk, run and sprint share the same body-relative places. Crouch and prone retain the hand-riding fallback.

### Shoulder motion stress test

I also applied the shoulder orientations from nine samples per source clip to the two creator arm chains. The [motion samples](motion_anchors.csv) give the per-frame estimates. These are independent solves, with the pelvis, head and chest obstacles stationary. They deliberately test larger turns than the upper stance blend may allow. The game overlays its upper stance on the locomotion. I kept the model grip positions chosen from the actual meshes and the steady poses. Shortening the assault rifle support position to the edge of the magazine still missed in the hardest raw sprint and would move the displayed hand off its intended fore-end.

| Source | Item | Worst estimated gap before / after, cm | Verdict |
|---|---|---:|---|
| Rifle walk | Assault rifle | 1.8 / 0.0 | Fine |
| Rifle run | Assault rifle | 3.9 / 0.0 | Fixed in test |
| Rifle sprint | Assault rifle | 14.7 / 4.7 | Improved, verify blended carry |
| Rifle idle | Assault rifle | 3.2 / 0.0 | Fixed in test |
| Rifle aimed | Assault rifle | 5.9 / 1.1 | Fixed in test |
| Pistol idle | Autopistol | 1.3 / 0.0 | Fine |
| Great sword idle | Longsword | 0.0 / 0.4 | Fine |
| Great sword block | Longsword | 6.5 / 3.6 | Improved, verify animated guard |
| Sword and shield block | Gladius | 0.0 / 0.0 | Fine |

### Source clips

Nine frames per FBX in Blender, before retargeting or IK. Each row was reviewed and left unchanged, so the ranges apply to both versions. [More readings](mocap.csv) include wrist direction and reach. These source ranges do not substitute for final wrist limits.

| Source | Verdict | Right elbow degrees | Left elbow degrees | Left reach % | Wrist separation cm |
|---|---|---:|---:|---:|---:|
|ProLongbowStandingAimOverdraw|Fine|129.8 - 140.5|11.3 - 13.3|99.3 - 99.5|62.1 - 73.0|
|ProLongbowStandingDrawArrow|Fine|39.9 - 130.4|15.8 - 76.2|78.8 - 99.0|30.6 - 80.4|
|ProLongbowStandingIdle01|Fine|39.9 - 44.3|46.7 - 48.6|91.2 - 91.9|77.0 - 77.5|
|ProSwordAndShieldSwordAndShieldBlockIdle|Fine|13.1 - 13.2|85.4 - 85.7|73.5 - 73.6|83.6 - 84.1|
|ProSwordAndShieldSwordAndShieldIdle|Fine|59.0 - 81.7|79.2 - 102.5|62.7 - 77.2|54.8 - 65.5|
|ProRifleIdle|Fine|93.6 - 94.0|86.1 - 87.4|72.4 - 73.2|29.9 - 30.1|
|ProRifleIdleAiming|Fine|127.8 - 129.2|121.9 - 122.5|48.4 - 48.8|30.4 - 30.6|
|ProRifleWalkForward|Fine|118.0 - 123.0|66.1 - 74.9|79.5 - 83.9|29.1 - 29.3|
|ProRifleRunForward|Fine|100.3 - 111.6|82.5 - 98.9|65.1 - 75.3|29.9 - 30.4|
|ProRifleSprintForward|Fine|94.4 - 109.3|53.5 - 78.5|77.5 - 89.3|39.9 - 40.5|
|PistolHandgunLocomotionPistolIdle|Fine|28.3 - 30.5|81.9 - 82.6|75.2 - 75.7|13.1 - 13.2|
|ProMeleeAxeStandingBlockIdle|Fine|38.7 - 53.7|99.6 - 104.9|61.1 - 64.7|40.4 - 41.0|
|ProMeleeAxeStandingIdle|Fine|48.2 - 59.5|26.0 - 30.0|96.6 - 97.4|73.2 - 79.0|
|GreatSwordGreatSwordIdle|Fine|58.3 - 59.5|42.2 - 43.3|93.0 - 93.3|18.1 - 18.3|
|GreatSwordGreatSwordBlocking|Fine|58.3 - 78.1|43.2 - 73.0|80.5 - 93.0|13.4 - 18.4|
|BoxingGuard|Fine|64.1 - 110.1|90.0 - 127.4|44.6 - 70.8|18.0 - 33.5|

## Shot patterns

[Raw definition numbers](gun_numbers.csv) · [sim harness](pattern.cpp) · [before](before.csv) · [after](after.csv) · [plots](patterns)

24 full stores at each distance, skill 4, flat map, direct player orders as soon as ready, 320 combat steps of recovery between strings. The three non-portable single-use systems get a fresh fixture per string. Sim settings seed 146, `colony::Rng` seed 314159. Player aim is fixed, without compensation. The harness runs the real combat step and projects each surviving first-step projectile through the perpendicular plane with its own remaining velocity and gravity. It removes that projectile after measurement. These are unobstructed projections, not damage or live hit rates. Beyond practical reach, red samples would already be below the ground. The fixture does not model fuses, intervening scenery, bounces, animation-dependent releases or the actual turret AI. A plus means full charge. Extra mounted and mech entries are controls in the same artificial player fixture. Magnet gauntlets use a held payload, with no ordinary spray to plot.

Every row has 24 strings at all three distances. The table shows effective store size, step gap, refill duration and the 90th percentile radius from the unshifted aim point in **metres**, before / after. Peak kick is the largest stored upward angle, including the final shot, in degrees. Width includes recoil and drop. Warmup, cooldown, raw burst size, touch/short/medium/long accuracy and skill tiers are unchanged.

| Pattern | Verdict | Store / gap / refill | 10 m | 25 m | 50 m | Peak kick |
|---|---|---|---:|---:|---:|---:|
|[BoltActionRifle](patterns/Gun_BoltActionRifle.png)|Fine|1 / - / 45|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|2.70 / 2.70|
|[AssaultRifle](patterns/Gun_AssaultRifle.png)|Fixed|9 / 3 / 51|0.97 / 0.51|2.42 / 1.26|4.84 / 2.53|6.57 / 2.83|
|[Autopistol](patterns/Gun_Autopistol.png)|Fine|3 / 15 / 30|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|1.08 / 1.08|
|[PumpShotgun](patterns/Gun_PumpShotgun.png)|Fixed|3 / 19 / 38|0.92 / 1.21|2.30 / 3.02|4.59 / 6.04|8.85 / 8.85|
|[GrenadeLauncher](patterns/Gun_GrenadeLauncher.png)|Fine|1 / - / 105|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|1.91 / 1.91|
|[TripleRocketLauncher](patterns/Gun_TripleRocketLauncher.png)|Fine|3 / 10 / 135|0.76 / 0.76|1.90 / 1.90|3.81 / 3.81|7.72 / 7.72|
|[Minigun](patterns/Gun_Minigun.png)|Fine|75 / 2 / 225|0.06 / 0.06|0.15 / 0.15|0.29 / 0.29|0.00 / 0.00|
|[LMG](patterns/Gun_LMG.png)|Fixed|18 / 2 / 48|1.82 / 0.31|4.56 / 0.78|9.12 / 1.56|9.99 / 1.62|
|[ChainShotgun](patterns/Gun_ChainShotgun.png)|Fine|3 / 8 / 61|1.27 / 1.27|3.18 / 3.18|6.35 / 6.35|7.55 / 7.55|
|[ChargeRifle](patterns/Gun_ChargeRifle.png)|Fixed|9 / 3 / 60|1.34 / 0.44|3.34 / 1.10|6.68 / 2.21|9.07 / 2.33|
|[HeavySMG](patterns/Gun_HeavySMG.png)|Fixed|9 / 3 / 50|1.58 / 0.65|3.95 / 1.62|7.90 / 3.24|9.94 / 3.42|
|[MachinePistol](patterns/Gun_MachinePistol.png)|Fixed|5 / 2 / 27|0.89 / 0.55|2.24 / 1.38|4.47 / 2.76|6.62 / 3.40|
|[Revolver](patterns/Gun_Revolver.png)|Fine|3 / 24 / 48|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|2.52 / 2.52|
|[SniperRifle](patterns/Gun_SniperRifle.png)|Fine|1 / - / 45|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|2.45 / 2.45|
|[ChargeLance](patterns/Gun_ChargeLance.png)|Fine|1 / - / 81|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|0.45 / 0.45|
|[HeavyChargeBlaster](patterns/Gun_HeavyChargeBlaster.png)|Fixed|72 / 2 / 222|3.60 / 0.71|9.01 / 1.77|18.01 / 3.53|9.95 / 2.89|
|[NeedleGun](patterns/Gun_NeedleGun.png)|Fine|1 / - / 63|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|0.45 / 0.45|
|[IncendiaryLauncher](patterns/Gun_IncendiaryLauncher.png)|Fine|1 / - / 105|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|1.91 / 1.91|
|[SmokeLauncher](patterns/Gun_SmokeLauncher.png)|Fine|1 / - / 105|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|1.91 / 1.91|
|[EMPLauncher](patterns/Gun_EMPLauncher.png)|Fine|1 / - / 105|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|1.91 / 1.91|
|[DoomsdayLauncher](patterns/Gun_DoomsdayLauncher.png)|Fine|1 / - / 135|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|3.06 / 3.06|
|[ShortBow](patterns/Gun_ShortBow.png)|Fine|1 / - / 50|0.01 / 0.01|1.52 / 1.52|6.07 / 6.07|0.15 / 0.15|
|[RecurveBow](patterns/Gun_RecurveBow.png)|Fine|1 / - / 50|0.01 / 0.01|0.02 / 0.02|3.66 / 3.66|0.19 / 0.19|
|[Greatbow](patterns/Gun_Greatbow.png)|Fine|1 / - / 45|0.01 / 0.01|0.02 / 0.02|4.07 / 4.07|0.23 / 0.23|
|[Pila](patterns/Gun_Pila.png)|Fine|1 / - / 75|0.01 / 0.01|5.34 / 5.34|30.19 / 30.19|0.31 / 0.31|
|[TechShotgun](patterns/Gun_TechShotgun.png)|Fine|1 / - / 75|1.53 / 1.53|3.82 / 3.82|7.65 / 7.65|6.30 / 6.30|
|[HellcatRifle](patterns/Gun_HellcatRifle.png)|Fixed|9 / 2 / 45|1.09 / 0.59|2.73 / 1.47|5.47 / 2.94|7.20 / 3.11|
|[ToxbombLauncher](patterns/Gun_ToxbombLauncher.png)|Fine|1 / - / 105|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|1.91 / 1.91|
|[Incinerator](patterns/Gun_Incinerator.png)|Fine|20 / 1 / 90|0.82 / 0.82|2.04 / 2.04|4.08 / 4.08|5.40 / 5.40|
|[TechShotgun+](patterns/Gun_TechShotgun+.png)|Fine|1 / - / 75|0.77 / 0.77|1.91 / 1.91|3.82 / 3.82|6.30 / 6.30|
|[ChargeLance+](patterns/Gun_ChargeLance+.png)|Fine|1 / - / 81|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|0.45 / 0.45|
|[PulseLaser](patterns/Gun_PulseLaser.png)|Fine|9 / 3 / 90|0.12 / 0.12|0.31 / 0.31|0.62 / 0.62|0.81 / 0.81|
|[AutoChargeTurret](patterns/Gun_AutoChargeTurret.png)|Fine|9 / 3 / 120|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|0.00 / 0.00|
|[CruiseMissile](patterns/Gun_CruiseMissile.png)|Fine|1 / - / 1800|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|0.00 / 0.00|
|[MiniTurret](patterns/Gun_MiniTurret.png)|Fine|6 / 2 / 144|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|0.00 / 0.00|
|[Mortar](patterns/Gun_Mortar.png)|Fine|1 / - / 840|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|0.00 / 0.00|
|[RocketswarmLauncher](patterns/Gun_RocketswarmLauncher.png)|Fine|12 / 5 / 3600|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|0.00 / 0.00|
|[AutocannonTurret](patterns/Gun_AutocannonTurret.png)|Fine|9 / 5 / 105|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|0.00 / 0.00|
|[UraniumSlugTurret](patterns/Gun_UraniumSlugTurret.png)|Fine|1 / - / 120|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|0.00 / 0.00|
|[MiniShotgun](patterns/Gun_MiniShotgun.png)|Fine|3 / 26 / 51|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|3.60 / 3.60|
|[MiniFlameblaster](patterns/Gun_MiniFlameblaster.png)|Fine|10 / 2 / 120|0.35 / 0.35|0.86 / 0.86|1.73 / 1.73|1.80 / 1.80|
|[ThumpCannon](patterns/Gun_ThumpCannon.png)|Fine|1 / - / 120|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|0.54 / 0.54|
|[NeedleLauncher](patterns/Gun_NeedleLauncher.png)|Fine|1 / - / 126|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|0.45 / 0.45|
|[ChargeBlasterTurret](patterns/Gun_ChargeBlasterTurret.png)|Fine|3 / 75 / 150|0.01 / 0.01|0.02 / 0.02|0.04 / 0.04|0.45 / 0.45|

The pump now has a tighter pellet cone than the chain, and the tech shotgun halves its cone when fully charged. The sniper, bolt rifle and charge lance stay single-shot. The revolver and pistol settle in their longer gaps. Machine pistol, SMG, LMG and rifle strings taper instead of repeating a large late kick. The charge blaster's old spread accumulated for 72 shots. Its smaller per-shot bloom still applies wherever the gun uses that spread calculation, including untiered AI. Minigun spin-up remains visual and audible with no new trigger delay. Its zero-lift request now also disables upward spring wander. The player's side-kick basis was reversed relative to Unreal yaw. The camera now uses the same sign in world space. A streak used to keep its muzzle offset until impact. It now uses its own interpolated projectile head throughout flight. The existing single ShotFired event represents the first pellet. The remaining pellets keep their own impact events.

A second run with the new data was byte-identical. SHA-256 of the 28,368 data rows and header is `2eea08f36a7380e099e14ad3ce075cfdc8ce9fc95d12861ed40dc5451d9e2c96`. All 26,640 baseline paths and 28,368 candidate paths are retained. The count difference is the additional pump pellets.

## Changed files

All paths below are relative to the checkout. The file list matches the verified diff. The ignored report, local probes, diagrams and portable commits are separate.

| File | Why |
|---|---|
|`STATUS.md`|Record this pass and outstanding PC validation.|
|`assets/guns.json`|Fit actual model grip and support points and move the minigun camera clear of hair.|
|`data/defs/HoldStyles/HoldStyles.json`|Pistol, rifle, pole, shield, two-hand and magnet places and hand turns.|
|`data/defs/Projectiles/Bullets.json`|Give the pump a nine-pellet cone using the existing shared damage path.|
|`data/defs/Things/Batch16.json`|Hellcat hold and tapered kicks.|
|`data/defs/Things/Batch20.json`|Incinerator support wrist and shoulder pose.|
|`data/defs/Things/CrashLanding.json`|Keep the second magnet cuff fixed.|
|`data/defs/Things/MechanoidWeapons.json`|Charge and needle holds, heavy charge burst and bloom.|
|`data/defs/Things/MeleeUltratech.json`|Wide zeushammer grip guard.|
|`data/defs/Things/MeleeWeapons.json`|Wide breach axe grip guard.|
|`data/defs/Things/Weapons.json`|Pump and bolt shoulder places and assault rifle kick tail.|
|`data/defs/Things/WeaponsMore.json`|Launchers, pila, minigun, long-gun places and automatic kick lists.|
|`docs/design/gun-range.md`|Range checks and expected counts.|
|`docs/design/shooter-feel-draw.md`|Camera sign, visual lift and interpolated tracers.|
|`docs/design/shooter-feel.md`|Describe the sustained patterns and pump tradeoff.|
|`docs/design/weapon-hold.md`|Rig fallback, grips, guards and draw paths.|
|`game/Plugins/ColonySim/Source/ColonySim/Public/ColonySim/GunRecoil.h`|Respect zero rise even while braced.|
|`game/Plugins/ColonySim/Tests/GunRecoilTests.cpp`|Zero lift with visible back motion.|
|`game/Plugins/ColonySim/Tests/GunTweakTests.cpp`|Both pellet loads and eight sustained fire recovery cases.|
|`game/Plugins/ColonySim/Tests/WeaponHoldTests.cpp`|Haft direction, occupied shield arm and pistol support.|
|`game/Source/Rim3D/FightSubsystem.cpp`|Use sorted snapshot IDs for interpolated streaks and keep final hit timing.|
|`game/Source/Rim3D/HoldDraw.cpp`|Chest fallback, mirrored cuffs, fixed grips and support-frame choice.|
|`game/Source/Rim3D/HoldDraw.h`|Pass elbow tuck weight.|
|`game/Source/Rim3D/MakeHumanAnimInstance.cpp`|Restore chest reach and obstacles, ease elbow changes and protect fixed grips.|
|`game/Source/Rim3D/MakeHumanAnimInstance.h`|Store grip, time and continuity flags.|
|`game/Source/Rim3D/ShooterFeelSubsystem.cpp`|Match side kick to world yaw.|
|`game/Source/Rim3D/SmokeTestGunRange.cpp`|Measure actual fixed grips, elbow movement, shot IDs, grouping, lift and recovery.|
|`game/Source/Rim3D/SmokeTestHolsters.cpp`|Draft and release the row and check primary movement.|
|`game/Source/Rim3D/WeaponDrawSubsystem.cpp`|Carry, work, support release, aim recovery and visual recoil.|
|`game/Source/Rim3D/WeaponDrawSubsystem.h`|Last held transform, draw path and range aim reading.|
|`game/Source/Rim3D/WeaponHolster.cpp`|Curve the rotation and movement around the body.|
|`game/Source/Rim3D/WeaponHolster.h`|Declare shared draw transform.|

## Self-critique and PC checks

I re-read the changed files for dependencies, shadowing, unity builds, frame spaces, stale state, asset overrides and deterministic inputs. The first pose sweep exposed a sharp elbow reversal even with both end poses in reach. The final sweep limits swivel and chest changes. The first holster arc cleared the weapon origin but swung blades through the stomach. The final version also guides the turn. The minigun's first revision still pointed up at rest in Blender. The low ready now uses a separate chest place. I corrected a repeated tracer scan to a binary search after confirming that Sim.cpp sorts projectiles by ID. The static audit cannot compile Unreal or prove real-frame motion.

1. Build the Unreal target on the PC. Run `-SmokeTest=gunrange -GunRangeScript -GunRangeOnly=holds -GunRangeMinutes=5`. Check ready, moving, aim, recovery and both side views. Focus on the support hand at full sprint and when the longsword reaches block. Check `arm_limit_fails=0`, no more than 1% short hands and 2% arms in solid guns, nonzero fixed grip frames with at most 1% misses. Inspect every ELBOW JUMP, HAND TURNED, PALM OFF FIXED GRIP and ARM IN GUN note. Pay special attention to the pump, bolt, charge lance, heavy charge blaster and long hair. The gauntlet sleeve is deliberately checked by palm contact. Do not count a forearm inside its own cuff as a solid-gun penetration.
2. Run `-SmokeTest=gunrange -GunRangeScript -GunRangeOnly=spray -GunRangeMinutes=0.5`. Require 12 fired, 12 matched impacts, at least 11 within 0.75 m on the inclined view of flat ground, measurable spread, zero climb, an intermediate lowering picture and return to ready. Check the motor, side grip and stock by eye. Also run `fights` head shots, `feel` and the full range tour. Watch lateral kicks, the scope, fast impacts, beams, pellet marks and the flight line under slow motion and pause.
3. Run `holsters`. All eight bodies must draw and stow in the new three-second phase, with no primary jumps. Watch crossed-slot draws, armour and work interruptions, the back-to-hand turn, the hips and head clearances, and the return to the exact bone. Run `melee` switches and blocks, `duel -DuelClips`, `finishers` and the separate `bows` and `pila` range filters. Test walking, running and sprinting, crouch, a shield, missing arm, the hammer at rest and an interrupted draw. Keep PopGuard active throughout.
4. No UE executable, editor or visible desktop app was started here. The final judgement on moving shoulders, hair, hands over grips, cover and very high or low aim belongs to those PC runs. No combat clips were reauthored or retimed.

