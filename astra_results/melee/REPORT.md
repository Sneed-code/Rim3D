# Melee motion review • 14 December 2026

**49 windows revised out of 67 reviewed.** All eight live hand-keyed attacks were replaced by motion capture. The attack set now uses 18 prepared derivatives of existing takes. No new body poses were keyed. The old names of the moves, the weapon assignments, the stamina costs, poise, hit reactions, cancels and player controls are intact.

Open the [preview gallery](gallery.html) or pick a clip in the inventory. Start with the [zeushammer slam](previews/Hammer_SledgeSlam.jpg), [impale](previews/SS_Riposte.jpg), [left-hand cut](previews/Dual_Combo2.jpg), [two-handed heavy](previews/Heavy_TwoHand.jpg) and [low knife blow](previews/Knife_Stab_Low.jpg). The JPGs show the shared rig in Blender Workbench with simple proxies. They are evidence for the poses and contact frames. Unreal retargeting, collision, equipment IK, visual hit-stop and montage blends must still be judged on the PC.

## What changed on screen

| Area | Verdict and evidence |
| --- | --- |
| Bare hands | **Fixed** cross timing on a whole source frame. The in-place lead jab remained at 0 cm/s planted speed. Hook and stomp remain intact. Running and wheel punches have stepping legs when carried. |
| Knife | **Fixed** the low blow. Its point was high and behind the hips at the mark. The crouching cut puts it 102 cm ahead at 72 cm high before runtime down-aim. The separate kneeling finisher needs an in-game clearance check. |
| Gladius, plasma sword and axe | **Fixed** shared light strings and the high diagonal. The first cut's tip reaches 128 cm forward at the new mark, up from 2 cm. The low running capture leaves the shield arm free on the wheel attack. |
| Club, mace and warhammer | **Fixed** returning feet and the overhand lunge. On the blunt wheel blow the heel and head acceleration check fell from 16.1 to 7.4 cm. The warhammer uses the one-handed club hold in the actual defs. |
| Longsword and monosword | **Fixed** three-cut timing, heavy, guard counter, leap and return steps. The third cut's early contact put the tip behind the fighter. It now crosses 115 cm ahead. The sharp lunge's maximum measured foot drift fell from 35 to 5 cm. |
| Breach axe | **Fixed** same two-handed strings and strong diagonal. The weapon's lunge class is blunt. Its overhead uses the axe landing with the two-hand contact two frames after the passing hit. |
| Zeushammer | **Fixed** heavy, lunges and landing steps. The standing heavy steps 41 cm into contact on the capture alone. The proxy reaches 16 cm above ground at the low point. The game rolls the actual head onto the ground and places the burst. Raw arm overlap at the slam fell from 13.4 to 0.7 cm. |
| Spear / ikwa | **Fixed** missing standing spear and sideways impale. No separate pike def in this checkout. Both named polearms have SpearLunge. The standard spear has a named standing thrust and low stab. The ikwa has no named ordinary swing list and follows its TwoHand style outside lunges. |
| Dual wield | **Fixed**, still off by default. The right cut and its mirror join at the lead ankle. The off-hand strike scores with the second weapon. The third comes down with both hands. The heavy closes both arms high and then down, more diagonal than the reference clap. The heavy's pop proxy fell from 24.4 to 6.2 cm. |
| Shield plus sword / blunt | **Fixed** through the same OneHand set. A shield does not count as a second weapon. The sim tests include the worn shield. The PC run must check the forearm and actual shield rim, especially on the two-arm axe landing with a one-handed blunt weapon. |
| Pila | **Fixed** release as the hand passes the head, 68 cm ahead of the hips against 22 cm before. The draw ends on the last source frame. Its walk-under layer does not draw the raw lower-body scuff shown in the table. |
| Strings | **Fixed** all continuous cuts meet at the same source frame. Measured gaps are below 0.01 cm on the six tracked joints at those joins. Separate takes get a longer crossfade. The third overhead in the blade set rises from guard instead of delivering a pommel motion with the edge behind it. |
| Running, rolling, counters, jumping | **Fixed** stepping for added ground travel, preserved airborne legs, retained the charged/rolling branches and guard-counter cost. The club's first running step measured 4.06 m/s with a maximum wind-up change of 0.65 m/s. Chases recorded zero stops with club, gladius, longsword, spear and fists. |
| Riposte, backstab, execution, downed | **Fixed** impale drive, valid paused saves, critical alignment and the downward return. Riposte root error fell from 54.1 cm to 0.007 cm. Keep the execution spin and distance selection, downed stand-offs, separate finisher contact overrides and ground aiming. |
| Early cancel and blend | **Fixed in code**, on-screen verification pending. The next blow cannot leak out under an unchained fade. A same-time switch between slots now receives a real crossfade. Auto blend-out remains disabled before play. The sim still owns the position, with no return to the starting place. |

## Routing and timing

I followed the tool-set construction in Melee.cpp, moveset and lunge resolution in Souls.cpp, the fighter AI, low and finisher overrides in MeleeRules, and pila selection in Combat.cpp. All eleven sets are covered. The inventory shows the raw links too, including fallback entries shadowed by a full set.

- **OneHand** covers OneHand and Club styles with or without the shield, including knife. Light alternates two strings of three. **TwoHand** covers longsword, breach axe and monosword. **TwoHandHammer** covers zeushammer. Each cycles three strings of three. **DualWield** overrides the main weapon only with a valid off hand. Its single triple is contiguous.
- The full set's Running or Thrust wins if present. Otherwise use **OneHandBluntLunge**, **OneHandSharpLunge**, **TwoHandBluntLunge**, **TwoHandSharpLunge**, **DualWieldLunge**, **SpearLunge** or **FistsLunge**. Named spears take priority over the polearm class. TwoHand uses its own Running opener, while the zeushammer falls back to the blunt set. Unarmed and spear running heavies reduce to Running. Their normal attacks stay in the old style system.
- A heavy after a block takes GuardCounter. Otherwise a jumping press, recent roll or run picks the corresponding kind. A held heavy can become Charged only on a set permitting charge. All four current full sets suppress it. For a missing list the sim falls back to Heavy or Light. Reeling, rear or knocked-down live targets can select Riposte, Backstab or GroundStab when available. The hammer can execute a lethal attack on a standing foe, choosing spin or overhead by distance. Incapacitated, prone and dead targets use low lists and finishers. The AI approaches with aiLunge, can use aiLeap and selects ordinary chains and counters through aiSoulsTurn.
- **Numbers retained.** Light 20, heavy 30, wheel 50 with a 60-step cooldown. No functional SoulsRules changes. Player and AI still step, collide, keep fighting room, pay for blocks and take the opening after a string. The measured empty gladius swing moved 0.985 m and the heavy 1.20 m. The two-handed heavy and sledge travelled 1.17 and 1.10 m in the sim test.
- **Clock defect.** A chained attack gets its first motion sample on the step that starts it, before the new wind-up countdown. The sim now includes that sample. It also refits light recovery once at contact so a six-step crossfade allowance does not slow the whole remainder. For the new 15-frame wind-up and 28-frame tail of LowCut at nominal speed, holding the old 15/21 rate would leave eight source frames unplayed in 28 steps. The regression test checks contact, the last sample and removal at ready. The unmodified last-step chain gate still permits one sample of overlap.
- **Added travel.** The sim subtracts the clip's own travel before adding a step. Actual ground carries above 15 cm remaining, short grounded thrusts, running carries above the existing flee threshold and large critical corrections use locomotion under the chest. The sim retains steering authority. The captured follow-through returns when the added advance is spent. The existing collision sweep still discards blocked travel. The flight and execution spin keep their full-body motion. Steering, collision, target-relative warping and retargeting can still introduce residual drift and need the PC checks below.

## Files and local commits

The original checkout started at `fe76a04aed8d8ff92deda39eb3ebae01bc99668c` on `astra-melee`. Its .git directory is read-only in this session. Git denied creation of .git/index.lock. The tracked edits remain in the checkout, ready for the runner's documented final commit. I created the following commits on the same-named branch in a separate local repository at that base, verified that its tree matches the edited checkout, and packaged a [Git bundle](astra-melee.bundle) and [plain diff](review.diff). The bundle requires the starting commit. Nothing was pushed. I cannot verify a commit the runner will make after exit.

| Local commit | Contents |
| --- | --- |
| 8477faf16 | Mocap derivatives, attack data, manifest and continuity checks |
| b6bcbca25 | Added travel, light-chain timing and locomotion tests |
| 78924539f | Paused attack save validation and resume test |
| 4ab1dbde0 | Attack playback, duel instrumentation and design notes |

| File | Reason |
| --- | --- |
| tools/makehuman/melee_clips.py | Replace the pose generator with captured cuts, mirroring, guard and ankle alignment, retiming, wrist roll, foot clearance and measured ground paths. |
| tools/art_steps.json | Register 18 products, source preparation dependencies, four Blender threads and the exact Unreal import list. |
| assets/motion_clips.json | Keep commandlet input consistent with the revised windows. Restore three missing heavy entries and remove the old forced-straight riposte. |
| data/defs/MotionClips/MotionClips.json | Update only reviewed attack and pila entries, their sources, contact times and sampled roots. |
| data/defs/Rules/SoulsRules.json | Correct outdated moveset comments. No tuning or source-history edits. |
| game/Plugins/ColonySim/Source/ColonySim/Private/Souls.cpp | Time the chain start and recovery separately. Animate extra travel with walking legs. |
| game/Plugins/ColonySim/Source/ColonySim/Private/Save.cpp | Narrow compatibility fix for a held melee clip. A paused motion needs a clip name and a resumable impale or charge. Negative and nonfinite rates remain invalid. No format change. |
| game/Plugins/ColonySim/Tests/DualWieldTests.cpp | Check complete roots, same-source contiguous windows and forward travel for all replacements. |
| game/Plugins/ColonySim/Tests/TwoHandStringTests.cpp | Check impact and end of a crossfaded swing, walking legs and return to whole-body recovery. |
| game/Plugins/ColonySim/Tests/LungeTests.cpp | Prove a carried runner uses moving legs with the sim retaining control. |
| game/Plugins/ColonySim/Tests/SoulsTests.cpp | Save on the paused impale and compare state hashes on every step through release. |
| game/Source/Rim3D/PawnActor.cpp | Honour attack windows and paused rates, blend real slot changes and allow the walk's foot locks. |
| game/Source/Rim3D/SmokeTestDuelRecord.h and .cpp | Measure low, sustained sole drift and enforce coverage. Wait for the second blow before queuing the third. Exercise the off hand only in the recording and restore the flag. |
| game/Source/Rim3D/SmokeTestDuel.cpp | Allow time for expanded recordings and surface failures. |
| docs/design/souls-combat.md | Explain new captures, correction and clocks. |
| docs/design/melee-draw.md | Distinguish the current slot and fade rules from the procedural fallback. |
| docs/design/smoke-tests.md | Specify the new checks, units and failure criteria. |
| STATUS.md | Record the change and the outstanding PC run. |


## Verification and strict review

- **42 of 42 CTest entries passed** in 1,548.58 seconds, including the raid soak, colony and house scenarios, replay comparisons and save round trips. See [full.log](full.log). The first unit run began before the last fixes. The scenario executable was relinked with the save change before the scenario phase. Final wrist and guard adjustments kept the same sim paths and relative contact frames. I rebuilt, repeated all enabled unit cases in three disjoint ranges (1–683, 684–1366, 1367–2049) and separately reran [204 focused cases](verified.log) with 8,668 assertions on the final build. All passed. The two opt-out battlefield diagnostics stayed skipped. Doctest prints the total matching count in every shard, so the result is **2,047 enabled tests**, not three times that number. See [first](suite1.log), [middle](suite2.log) and [last](suite3.log) logs.
- **Data:** 2,406 defs checked, zero problems. All 61 art steps validate. The script generated 18 FBXs from the local prepared takes and Rig.blend. Their names, categories, import list, declared products, commandlet windows, hit offsets and 30 Hz sample counts agree. Blender re-import reproduced the exported paths to under 0.01 cm. Every revised path fits its window to within 0.02 cm. This is consistency against the calibrated rig. The Unreal import is still to come.
- **Measured outcomes.** Across the 49 revised entries, median root error went from 1.129 to 0.007 cm, median reconstructed plant speed from 7.04 to 5.04 cm/s and median worst plant excursion from 5.71 to 2.86 cm. Before statistics exclude the absent standing spear take. The largest 30 Hz joint prediction miss among these entries went from 24.40 to 9.67 cm. The 30 Hz PopGuard limit is 10.78 cm. These source measurements do not certify a rendered frame, especially at high skill, non-unit time scales or a hard collision.
- **Regressions found and fixed.** The first replacement heavies struck at 0.63 and 0.57 s. Trimmed to hit at 0.50 s. The first lunge revision missed the wheel timing test. The final sharp lunge uses the low running take. A broader run caught a 30-step retarget delay and a brawl save rejected at a paused impale. I reproduced both with old and new code and swapped the data independently. Preserving SS_Attack3's original 0.67 s mark and path restored one-step targeting. The pause was a real save validation defect exposed by the changed impale. A new test reloads the held frame and checks every hash through the release. See [held.log](held.log).
- **Animation review.** The first mirrored join skated about half a metre. Aligning the lead ankle and lifting the passing shoe brought the two dual cuts' longest detected drifts to 1.2 and 0.5 cm. A direct arm blend crossed the ribs. Blending in chest space brought the slam down to 0.7 cm estimated overlap. A fully blended guard entry looked cleaner at frame zero but dragged the feet 19.4 cm. I kept the captured stepping legs and blended the arms instead. The hand mismatch fell from 78–79 cm on the trial cut to 1.8 cm, with 2.6 cm drift. The other full-pose trial into the low cut also increased drift, so I kept its captured crouch and the longer montage crossfade.
- **Static review.** Re-read the changes against the branch base. Checked the two montage slots, outgoing pelvis offset, true rate-zero holds, unchanged auto-blend-out ordering, controller handoff, data consumers including the remeasurement manifest, C++20 types, MSVC shadowing and Unreal unity naming. The sim compiled in Release under MSVC with warnings treated as errors. No RNG, save fields, weapon defaults, reaction defs or unrelated engine paths changed. Git whitespace checks passed. The bundle was fetched into another local repository and its tree compared cleanly against the edited worktree. The bare test repository and intermediate files are excluded from delivery.
- **Known limits.** The one-handed sharp wheel blow is a low leaping cut rather than a straight fencing thrust. It frees the shield arm and reduced the acceleration miss from 21.9 to 7.4 cm, at the cost of higher source foot drift, 5.4 to 9.8 cm. The dual close finishes lower than the old clap. The two-hand and dual heavy recoveries are moving captures instead of still end keys. Blade angle, edge contact, shield clipping and ground effects must be checked on the real bodies. There is no claim of zero sliding. The 20.8 cm raw Pila_Draw scuff is on feet the game does not play. The slowest mismatched joins and spin are priorities below.

## PC smoke acceptance

Unreal was deliberately kept off this PC for the job. No engine compile, commandlet import or game smoke is claimed. After the normal update has built the editor and run the melee-clips art step, verify the 18 new animations under Mixamo/Melee and no missing attacks in the import log. Run the following through the normal PC smoke route when the GPU is free. Preserve each duel recording before the next one reuses its folder.

```powershell
.\tools\smoke.ps1 -Test melee
.\tools\smoke.ps1 -Test duel -ExtraArgs @('-DuelClips','-BENCHMARK','-FPS=30')
.\tools\smoke.ps1 -Test duel -ExtraArgs @('-DuelLunges','-BENCHMARK','-FPS=30')
.\tools\smoke.ps1 -Test duel -ExtraArgs @('-DuelRecord','-BENCHMARK','-FPS=30')
```

1. Keep PopGuard enabled. No frame may exceed 8 + 2500 × dt² cm on pelvis, head or either foot. Check the end of each window and the first two frames of the next. A real slot change can add a montage start. A rate-zero hold must not repeatedly start a copy, lose pelvis set-back or jump to guard. Check the melee hit clock within the existing 0.13 s stop and 2.5-step live tolerances.
2. In Saved/Smoke/duel/rec/frames.csv inspect plant_l_cm and plant_r_cm alongside the JPGs, clip, layer, rate progression, position and set-back. Negative means no sustained plant. Either dedicated run fails on no plants, a sustained drift of 18 cm or more, or no actual dual attack. Clips also needs a third light. Inspect smaller excursions visually, especially a sliding lead foot while the hips turn. A toe pivot is allowed. The detector can mistake a low scuff for a plant.
3. Clips should show all three blows with the jump pack, then the heavy and the wheel attack for each set. Both weapons must be present on dual, alternating right and left then coming down together. Check the measured arm overlap after the arm solver against 1.5 cm and visually inspect the grip, toes, blade and pack. Confirm a normal session still starts with dual disabled.
4. Lunges should cover the four weapon classes, spear, fists and dual, from standing and walking. Walking on cancels only after the gate. Stop after each blow and check no glide back. Check a close target, a clear run, a wall and a retreating opponent. For the zeushammer the head should land face down ahead of the hands, burst once at ground contact and rise without twisting through the body.
5. For the regular duel and additional play inspection, look at run-to-attack, roll, jump landing, shield counter, knockdown and low strikes, riposte held for 12 steps then withdrawn, both hammer executions and a death mid-swing. Try stagger and dodge cuts and a single light press without a follow-up. Test shield plus one-handed attacks, the third string after the pause, the overhead-to-low-cut change, the overhead ending of the blade string, and a bare-handed chain. Check that the pila leaves at the marked forward hand pass and the next draw does not replace the walking legs. Repeat at normal display speed and a higher frame rate.

## How to read the tables

- See [measurements.csv](measurements.csv) for unrounded comparisons and [paths-before-after.json](paths-before-after.json) for full root arrays in forward metres, right metres and yaw degrees. A single number means the rounded figures agree. A dash marks absent or inapplicable data. All IDs omit the Motion_ prefix. Each named take is the FBX basename. The first timeline column gives source start plus duration and then contact **relative to the start**. Pila_Draw marks pickup. The commandlet uses absolute source contact.
- Blender 5.3.1 ran headlessly at four threads. Prepared clips were evaluated on the shared skeleton at 30 Hz. For the missing LeadJabInPlace export I ran the existing in-place recipe locally. SpearStab had neither a prepared FBX nor an imported file at the nominated location. Its before panel is explicitly empty. It was replaced by the measured forward bayonet motion. No .uasset contents were used.
- Fit the FBX horizontal hip delta (−Y, −X) to existing commandlet traces including Club_Downward, TwoHand_Slash1 and SS_Attack3. They independently gave 1.1633. Root error is the maximum norm of the difference from the sim path. Plant speed and drift reconstruct the sim path over the take by adding this difference to each joint, without extra carry, collision or animation-layer blending. A plant needs at least four 30 Hz intervals with low ankle and toe (13 and 7 cm) and each height staying within 1.5 cm. Speed averages the smaller ankle or toe displacement over elapsed plant time. Drift is the maximum such displacement. A low moving shoe can be counted. Pop miss is the largest second position difference on the four raw rig joints, in cm. End speed is the faster wrist's final frame relative to the horizontal hip motion. An active cut in a shared string should retain velocity.
- Hit versus peak gives frame indices from zero. Peak is the fastest proxy tip over the full window, which can be a backswing, draw or release. Marks favour the passing target line, point extension or landing as appropriate. Reach is forward from hip and Z is above the rig floor at the marked frame. The grip approximation follows HoldDraw's index, pinky and middle finger axes and forearm guard. The probes use 0.24 m for knife, 0.78 m for one-hand, 1 m for two-hand and 1.15 m through the fists for spear. Fists, stomp and pila use the active hand or ankle. Arm and tool columns estimate maximum penetration, zero meaning clear, with chest, neck, skull and pelvic tubes based on the measured 33.57 cm shoulder span. The weapon probe starts 12 cm out from the hand and uses a 2 cm radius. These are conservative proxies, not the skinned mesh or the final equipment transform. Edge dot compares the grip's edge direction with tip velocity. Positive values lead, a negative backhand can use the opposite edge. At the same revised contact, wrist correction improved the two follow-up sword cuts from 0.14 and 0.23 to 0.58 and 0.65.
- Stances use the first frame of each relevant idle as a repeatable reference. Blade includes shield, Club is shieldless axe idle, Two is great sword, Pole is rifle idle, Bare and Box are unarmed idle and boxing guard. Run, FistRun and PoleRun are the axe, bare and rifle forward cycles sampled at frame zero. Dual uses one-hand proxies. Runtime holds layer over variable legs and IK. All pose tuples in cm are **right wrist / left wrist / right ankle / left ankle / pelvis / head** with horizontal hip translation removed. These are unblended pose distances, not measured in-game snaps.
- ¹ The kneeling knife's short proxy grazed a tube by 1.8 cm during withdrawal. Its separate finisher bend and targeting can change that result. Check the real mesh before changing the existing finisher.
- ² Spare or filtered. No live selection was found for the older fencing, jump and shield alternatives marked spare. OneHand_Attack2 exceeds the legacy 0.8 m travel limit. The legacy selector also filters any attack over 1.6 s or with contact after 0.8 s. The named Souls routes bypass this filter. Old takes with severe misses or pole overlap should stay out of rotation.

## Clip inventory and use

| Clip and preview | Verdict | Before → after source, start + length @ contact in s | End root F,R (m) | Entry and exit | Selection |
| --- | --- | --- | --- | --- | --- |
| [Club_Downward](previews/Club_Downward.jpg) | fine | ProMeleeAxeStandingMeleeAttackDownward 0.300 + 1.000 @ 0.530 | 0.007, -0.008 | Club, Blade | Club styleAttacks, Club lowAttacks, Club finishers |
| [Club_Horizontal](previews/Club_Horizontal.jpg) | fixed | ProMeleeAxeStandingMeleeAttackHorizontal 0.400 + 1.400 @ 0.570 → ClubSweep 0.567 + 1.567 @ 0.400 | 0.065, -0.078 → 0.013, 0.050 | Club, Blade | Club styleAttacks |
| [Club_Backhand](previews/Club_Backhand.jpg) | fixed | ProMeleeAxeStandingMeleeAttackBackhand 0.500 + 1.500 @ 0.530 → ClubReturn 0.600 + 1.600 @ 0.433 | 0.304, -0.081 → 0.214, -0.049 | Club, Blade | Club styleAttacks |
| [OneHand_Slash1](previews/OneHand_Slash1.jpg) | fine | ProSwordAndShieldSwordAndShieldSlash 0.100 + 1.400 @ 0.500 | 0.001, 0.014 | Blade, Club | OneHand styleAttacks |
| [OneHand_Slash3](previews/OneHand_Slash3.jpg) | fixed | ProSwordAndShieldSwordAndShieldSlash3 0.200 + 1.300 @ 0.630 → BladeSweep 0.200 + 1.300 @ 0.633 | -0.052, 0.023 | Blade, Club | OneHand styleAttacks |
| [OneHand_Slash5](previews/OneHand_Slash5.jpg) | fine | ProSwordAndShieldSwordAndShieldSlash5 0.000 + 1.367 @ 0.600 | 0.000, 0.000 | Blade, Club | OneHand styleAttacks |
| [OneHand_Attack2](previews/OneHand_Attack2.jpg) | not fixable here² | ProSwordAndShieldSwordAndShieldAttack2 0.000 + 1.300 @ 0.630 | 2.369, -1.023 | Blade, Club | OneHand styleAttacks |
| [TwoHand_Slash1](previews/TwoHand_Slash1.jpg) | fixed | GreatSwordGreatSwordSlash 0.000 + 1.267 @ 0.570 → SwordStep 0.000 + 1.267 @ 0.667 | 0.000, 0.000 | Two, Pole | TwoHand styleAttacks |
| [TwoHand_Slash2](previews/TwoHand_Slash2.jpg) | fixed | GreatSwordGreatSwordSlash2 0.100 + 1.100 @ 0.600 → SwordCuts 0.100 + 1.100 @ 0.733 | 0.770, 0.074 | Two, Run, Pole | TwoHandBluntLunge Running, TwoHandSharpLunge Running, TwoHand styleAttacks |
| [TwoHand_Slash3](previews/TwoHand_Slash3.jpg) | fixed | GreatSwordGreatSwordSlash3 0.200 + 1.500 @ 0.600 → LowSweep 0.233 + 1.600 @ 0.700 | -0.154, -0.011 → -0.190, -0.003 | Two, Pole | TwoHand styleAttacks |
| [TwoHand_Attack](previews/TwoHand_Attack.jpg) | fixed | GreatSwordGreatSwordAttack 0.000 + 1.200 @ 0.470 → GuardChop 0.000 + 0.833 @ 0.533 | 0.000, 0.000 → 0.335, -0.150 | Two, Pole | TwoHand Light9, TwoHand styleAttacks |
| [Unarmed_Jab](previews/Unarmed_Jab.jpg) | fine | LeadJabInPlace 0.100 + 0.800 @ 0.370 | 0.000, 0.000 | Bare, Box, FistRun | FistsLunge Running, FistsLunge Thrust, Unarmed styleAttacks |
| [Unarmed_Cross](previews/Unarmed_Cross.jpg) | fixed | CrossPunch 0.650 + 0.800 @ 0.370 → CrossPunch 0.633 + 0.833 @ 0.400 | -0.016, -0.042 → -0.004, -0.040 | Bare, Box | Unarmed styleAttacks |
| [Unarmed_Hook](previews/Unarmed_Hook.jpg) | fine | HookPunch 0.700 + 0.800 @ 0.320 | 0.091, -0.014 | Bare, Box | Unarmed styleAttacks |
| [Knife_Stab_Low](previews/Knife_Stab_Low.jpg) | fixed | KnifeStabLow 0.600 + 1.400 @ 0.750 → ProSwordAndShieldSwordAndShieldSlash5 0.000 + 1.367 @ 0.600 | -0.129, -0.017 → 0.000, 0.000 | Blade, Club | OneHand GroundStab, DualWield GroundStab, Melee_Knife lowAttacks |
| [Knife_Kneel](previews/Knife_Kneel.jpg) | not fixable here¹ | FarmingPlantAPlant 1.600 + 1.700 @ 0.800 | 0.048, 0.029 | Blade, Club | Melee_Knife finishers |
| [Spear_Stab_Low](previews/Spear_Stab_Low.jpg) | fixed | SpearStabLow 0.500 + 1.600 @ 0.750 → SpearStep 0.500 + 1.600 @ 0.767 | 0.075, 0.094 | Pole | Melee_Spear lowAttacks |
| [Spear_Stab](previews/Spear_Stab.jpg) | fixed | SpearStab 0.350 + 1.500 @ 0.730 → SpearStep 0.500 + 1.600 @ 0.800 | 0.106, 0.092 → 0.075, 0.094 | Pole | Melee_Spear styleAttacks |
| [Spear_Thrust](previews/Spear_Thrust.jpg) | not fixable here² | FencingAttacks 4.400 + 1.200 @ 0.400 | 0.222, 0.536 | Pole | spare |
| [Spear_Lunge](previews/Spear_Lunge.jpg) | not fixable here² | SwordLunge 0.100 + 1.300 @ 0.530 | 0.263, 0.525 | Pole | spare |
| [OneHand_Hack_Low](previews/OneHand_Hack_Low.jpg) | fixed | OneHandHackLow 0.000 + 1.400 @ 0.600 → OneHandHackLow 0.000 + 1.500 @ 0.600 | 0.055, -0.008 → 0.000, 0.000 | Blade, Club | OneHand lowAttacks, OneHand finishers, OneHandImpale finishers |
| [TwoHand_Hack_Low](previews/TwoHand_Hack_Low.jpg) | fixed | TwoHandHackLow 0.000 + 1.250 @ 0.570 → SwordStep 0.000 + 1.267 @ 0.733 | 0.000, 0.000 | Two, Pole | TwoHand lowAttacks, Melee_Spear finishers, TwoHand finishers |
| [Unarmed_Stomp](previews/Unarmed_Stomp.jpg) | fine | UnarmedStomp 0.200 + 1.300 @ 0.430 | 0.001, -0.016 | Bare, Box | Unarmed lowAttacks |
| [SS_Attack4](previews/SS_Attack4.jpg) | not fixable here² | ProSwordAndShieldSwordAndShieldAttack4 0.000 + 1.000 @ 0.430 | 0.000, 0.000 | Blade, Club | spare |
| [SS_Attack3](previews/SS_Attack3.jpg) | fixed | ProSwordAndShieldSwordAndShieldAttack3 0.100 + 1.600 @ 0.670 → RunCut 0.100 + 1.600 @ 0.670 | 2.170, 0.009 | Blade, Club, Run | OneHand Running, OneHand Jump, DualWield Running, DualWield Jump, DualWieldLunge Running, OneHandBluntLunge Running, OneHandSharpLunge Running |
| [SS_Jump](previews/SS_Jump.jpg) | not fixable here² | ProSwordAndShieldSwordAndShieldJump 0.250 + 0.583 @ 0.450 | 1.639, 0.009 | Blade, Club | spare |
| [SS_JumpHeavy](previews/SS_JumpHeavy.jpg) | fixed | GreatSwordGreatSwordJumpAttack 0.400 + 1.700 @ 0.800 → SwordLanding 0.400 + 1.700 @ 0.733 | 1.916, -0.025 | Blade, Club | spare |
| [SS_Overhead](previews/SS_Overhead.jpg) | not fixable here² | ProSwordAndShieldSwordAndShieldAttack 0.800 + 1.200 @ 0.467 | 1.525, -0.059 | Blade, Club | spare |
| [SS_Slash4](previews/SS_Slash4.jpg) | not fixable here² | ProSwordAndShieldSwordAndShieldSlash4 0.400 + 1.600 @ 0.900 | 0.626, -0.109 | Blade, Club | spare |
| [SS_Riposte](previews/SS_Riposte.jpg) | fixed | SwordLunge 0.100 + 1.500 @ 0.530 → SpearStep 0.733 + 1.500 @ 0.533 | 0.242, 0.000 → 0.027, 0.068 | Blade, Two, Pole, Club, PoleRun | TwoHand Riposte, TwoHand Backstab, OneHand Riposte, OneHand Backstab, DualWield Riposte, DualWield Backstab, SpearLunge Running, SpearLunge Thrust |
| [SS_HeavyDown](previews/SS_HeavyDown.jpg) | fine | ProMeleeAxeStandingMeleeAttackDownward 0.100 + 1.800 @ 0.750 | -0.042, 0.019 | Blade, Club | OneHand JumpHeavy |
| [Hammer_GroundSlam](previews/Hammer_GroundSlam.jpg) | not fixable here² | ProMeleeAxeStandingMeleeAttackDownward 0.100 + 1.800 @ 0.750 | -0.042, 0.019 | Two | spare |
| [SS_Leap](previews/SS_Leap.jpg) | not fixable here² | ProSwordAndShieldSwordAndShieldAttack 0.000 + 2.300 @ 1.250 | 3.257, -0.013 | Blade, Club | spare |
| [Hammer_Sweep](previews/Hammer_Sweep.jpg) | fixed | GreatSwordGreatSwordSlash4 0.000 + 0.933 @ 0.760 → RisingCut 0.000 + 0.933 @ 0.760 | 0.655, 0.174 | Two | TwoHandHammer Light4, TwoHandHammer Roll, TwoHand Light4, TwoHand Roll |
| [Hammer_Overhead](previews/Hammer_Overhead.jpg) | fixed | GreatSwordGreatSwordSlash4 0.950 + 0.867 @ 0.530 → RisingCut 0.933 + 0.867 @ 0.567 | 0.374, -0.174 | Two | TwoHandHammer Light5, TwoHand Light5 |
| [Hammer_LowSweep](previews/Hammer_LowSweep.jpg) | fixed | GreatSwordGreatSwordSlash3 0.100 + 1.733 @ 0.820 → LowSweep 0.100 + 1.733 @ 0.820 | -0.074, -0.007 | Two | TwoHandHammer Light7, TwoHand Light7 |
| [Hammer_Heavy](previews/Hammer_Heavy.jpg) | fixed | GreatSwordGreatSwordSlash 0.000 + 1.267 @ 0.640 → SwordStep 0.000 + 1.267 @ 0.667 | -0.000, -0.000 → 0.000, 0.000 | Two | TwoHandHammer Light8, TwoHandHammer GuardCounter, TwoHandHammer Riposte, TwoHandHammer Backstab, TwoHand Light8, TwoHand GuardCounter |
| [Hammer_LeapSlam](previews/Hammer_LeapSlam.jpg) | fixed | GreatSwordGreatSwordJumpAttack 0.200 + 1.967 @ 0.900 → SwordLanding 0.200 + 1.967 @ 0.933 | 2.424, 0.035 → 2.425, 0.036 | Two, Run | TwoHandHammer RunningHeavy, TwoHand RunningHeavy |
| [Hammer_JumpSlam](previews/Hammer_JumpSlam.jpg) | fixed | GreatSwordGreatSwordJumpAttack 0.750 + 1.433 @ 0.350 → SwordLanding 0.733 + 1.433 @ 0.400 | 1.494, 0.042 | Two | TwoHandHammer Jump, TwoHandHammer JumpHeavy, TwoHand Jump, TwoHand JumpHeavy |
| [Hammer_ExecuteSpin](previews/Hammer_ExecuteSpin.jpg) | fine | GreatSwordGreatSwordHighSpinAttack 0.000 + 1.867 @ 1.110 | 2.131, 0.004 | Two | TwoHandHammer Light9, TwoHandHammer Execution1 |
| [Hammer_ExecuteOverhead](previews/Hammer_ExecuteOverhead.jpg) | fixed | GreatSwordGreatSwordSlash 0.000 + 1.267 @ 0.630 → SwordStep 0.000 + 1.267 @ 0.633 | -0.000, -0.000 → 0.000, 0.000 | Two | TwoHandHammer Execution2 |
| [Hammer_DownSmash](previews/Hammer_DownSmash.jpg) | fixed | GreatSwordGreatSwordSlash 0.000 + 1.267 @ 0.720 → SwordStep 0.000 + 1.267 @ 0.733 | -0.000, -0.000 → 0.000, 0.000 | Two | TwoHandHammer GroundStab, TwoHand GroundStab, Melee_Zeushammer finishers, ZeusHeadSmash finishers |
| [Heavy_OneHand](previews/Heavy_OneHand.jpg) | fixed | ProMeleeAxeStandingMeleeAttackHorizontal 0.400 + 1.400 @ 0.570 → ProSwordAndShieldSwordAndShieldSlash 0.100 + 1.400 @ 0.500 | 0.065, -0.078 → 0.001, 0.014 | Blade, Club | OneHand Heavy |
| [Heavy_Dual](previews/Heavy_Dual.jpg) | fixed | HeavyDual 0.000 + 1.300 @ 0.500 → DualClap 0.133 + 1.733 @ 0.500 | 1.040, 0.000 → -0.194, -0.110 | Blade, Club | DualWield Heavy |
| [Heavy_TwoHand](previews/Heavy_TwoHand.jpg) | fixed | HeavyTwoHand 0.000 + 1.350 @ 0.500 → SwordStep 0.167 + 1.100 @ 0.500 | 0.960, 0.000 → -0.032, 0.026 | Two | TwoHand Heavy |
| [Hammer_SledgeSlam](previews/Hammer_SledgeSlam.jpg) | fixed | HammerSledgeSlam 0.000 + 2.000 @ 1.000 → StepSlam 0.000 + 2.800 @ 1.067 | 0.500, 0.000 → -0.097, -0.092 | Two | TwoHandHammer Heavy |
| [TwoHand_ComboA1](previews/TwoHand_ComboA1.jpg) | fixed | GreatSwordGreatSwordSlash2 0.000 + 1.330 @ 0.730 → SwordCuts 0.000 + 1.333 @ 0.833 | 0.989, 0.097 → 0.923, 0.090 | Two, Run | TwoHandHammer Light1, TwoHand Light1, TwoHand Running |
| [TwoHand_ComboA2](previews/TwoHand_ComboA2.jpg) | fixed | GreatSwordGreatSwordSlash2 1.330 + 0.940 @ 0.340 → SwordCuts 1.333 + 0.900 @ 0.433 | 1.235, -0.012 → 1.113, -0.037 | Two | TwoHandHammer Light2, TwoHand Light2 |
| [TwoHand_ComboA3](previews/TwoHand_ComboA3.jpg) | fixed | GreatSwordGreatSwordSlash2 2.270 + 1.230 @ 0.260 → SwordCuts 2.233 + 1.300 @ 0.400 | 0.803, -0.085 → 0.796, -0.053 | Two | TwoHandHammer Light3, TwoHand Light3 |
| [TwoHand_LowCut](previews/TwoHand_LowCut.jpg) | fixed | GreatSwordGreatSwordSlash5 0.000 + 1.400 @ 0.400 → LowCut 0.000 + 1.433 @ 0.500 | 0.015, 0.004 → 0.014, 0.004 | Two | TwoHandHammer Light6, TwoHand Light6 |
| [OneHand_ComboA1](previews/OneHand_ComboA1.jpg) | fixed | ProMeleeAxeStandingMeleeComboAttackVer2 0.250 + 1.020 @ 0.670 → AxeCuts 0.233 + 1.033 @ 0.800 | 0.093, -0.083 → 0.085, -0.076 | Blade, Club | OneHand Light1, OneHand Roll |
| [OneHand_ComboA2](previews/OneHand_ComboA2.jpg) | fixed | ProMeleeAxeStandingMeleeComboAttackVer2 1.270 + 0.800 @ 0.380 → AxeCuts 1.267 + 0.967 @ 0.367 | 0.019, 0.072 → 0.129, 0.115 | Blade, Club | OneHand Light2 |
| [OneHand_ComboA3](previews/OneHand_ComboA3.jpg) | fixed | ProMeleeAxeStandingMeleeComboAttackVer2 2.070 + 1.530 @ 0.530 → AxeCuts 2.233 + 1.600 @ 0.400 | 0.115, -0.014 → -0.146, -0.051 | Blade, Club | OneHand Light3 |
| [OneHand_ComboB1](previews/OneHand_ComboB1.jpg) | fixed | ProSwordAndShieldSwordAndShieldSlash2 0.200 + 0.700 @ 0.430 → BladeCuts 0.200 + 0.700 @ 0.500 | 0.627, -0.182 → 0.585, -0.170 | Blade, Club | OneHand Light4 |
| [OneHand_ComboB2](previews/OneHand_ComboB2.jpg) | fixed | ProSwordAndShieldSwordAndShieldSlash2 0.900 + 1.170 @ 0.300 → BladeCuts 0.900 + 1.200 @ 0.333 | 1.339, 0.096 → 1.264, 0.081 | Blade, Club | OneHand Light5 |
| [OneHand_ComboB3](previews/OneHand_ComboB3.jpg) | fixed | ProSwordAndShieldSwordAndShieldSlash2 2.070 + 1.230 @ 0.330 → BladeCuts 2.100 + 1.433 @ 0.367 | 0.388, 0.097 → 0.358, 0.139 | Blade, Club | OneHand Light6 |
| [OneHand_HeavyDiagonal](previews/OneHand_HeavyDiagonal.jpg) | fixed | ProSwordAndShieldSwordAndShieldSlash 0.000 + 1.500 @ 0.600 | -0.000, -0.000 → 0.000, 0.000 | Blade, Club | OneHand RunningHeavy, OneHand GuardCounter |
| [Pila_Throw](previews/Pila_Throw.jpg) | fixed | ThrowObject 1.850 + 1.400 @ 0.550 → ThrowObject 1.833 + 1.433 @ 0.600 | 0.498, 0.002 → 0.487, 0.002 | Blade | Gun_Pila |
| [Pila_Draw](previews/Pila_Draw.jpg) | fixed | ProMeleeAxeUnarmedEquipOverShoulder 0.000 + 1.700 @ 0.850 → ProMeleeAxeUnarmedEquipOverShoulder 0.000 + 1.667 @ 0.867 | -0.197, 0.001 → -0.184, 0.001 | Blade | Gun_Pila |
| [Lunge_TwoHandBlunt](previews/Lunge_TwoHandBlunt.jpg) | fixed | LungeTwoHandBlunt 0.000 + 1.900 @ 0.860 → AxeLeap 0.567 + 2.567 @ 1.267 | 2.500, 0.000 → 1.151, -0.029 | Two | TwoHandBluntLunge Thrust |
| [Lunge_TwoHandSharp](previews/Lunge_TwoHandSharp.jpg) | fixed | GreatSwordGreatSwordJumpAttack 0.000 + 2.100 @ 1.120 → SwordLanding 0.000 + 2.100 @ 1.133 | 2.884, 0.054 | Two | TwoHandSharpLunge Thrust |
| [Lunge_OneHandBlunt](previews/Lunge_OneHandBlunt.jpg) | fixed | LungeOneHandBlunt 0.000 + 1.700 @ 0.780 → AxeLeap 0.567 + 2.567 @ 1.200 | 2.040, 0.000 → 1.151, -0.029 | Blade, Club | OneHandBluntLunge Thrust |
| [Lunge_OneHandSharp](previews/Lunge_OneHandSharp.jpg) | fixed | ProMeleeAxeStandingMeleeRunJumpAttack 0.500 + 2.800 @ 1.230 → RunCut 0.000 + 1.733 @ 0.767 | 2.163, -0.073 → 2.161, -0.001 | Blade, Club | OneHandSharpLunge Thrust |
| [Lunge_DualWield](previews/Lunge_DualWield.jpg) | fixed | ProMeleeAxeStandingMeleeRunJumpAttack 0.500 + 2.800 @ 1.230 → AxeLeap 0.567 + 2.567 @ 1.200 | 2.163, -0.073 → 1.151, -0.029 | Blade, Club | DualWieldLunge Thrust |
| [Dual_Combo1](previews/Dual_Combo1.jpg) | fixed | DualCombo1 0.000 + 1.000 @ 0.420 → DualString 0.000 + 0.933 @ 0.700 | 0.350, 0.000 → 0.980, -0.342 | Blade, Club | DualWield Light1, DualWield Roll |
| [Dual_Combo2](previews/Dual_Combo2.jpg) | fixed | DualCombo2 0.000 + 0.950 @ 0.380 → DualString 0.933 + 0.667 @ 0.533 | 0.300, 0.000 → 0.703, 0.099 | Blade, Club | DualWield Light2 |
| [Dual_Combo3](previews/Dual_Combo3.jpg) | fixed | DualCombo3 0.000 + 1.250 @ 0.550 → DualString 1.600 + 1.833 @ 0.533 | 0.450, 0.000 → -0.300, -0.107 | Blade, Club | DualWield Light3, DualWield RunningHeavy, DualWield JumpHeavy, DualWield GuardCounter |

## Measurements before → after

| Clip | Plant cm/s | Max drift cm | Root error cm | Pop miss cm | End cm/s | Hit vs peak frame | Reach / Z cm | Arm / tool cm | Edge dot |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| [Club_Downward](previews/Club_Downward.jpg) | 2.6 | 1.6 | 0.006 | 3.0 | 138 | 16 / 16 | 140 / 153 | 0.0 / 0.0 | 0.94 |
| [Club_Horizontal](previews/Club_Horizontal.jpg) | 3.9 → 4.0 | 2.6 → 2.2 | 0.007 | 2.9 | 329 → 58 | 17 / 17 → 12 / 12 | 131 / 113 | 0.0 / 0.0 | 0.92 |
| [Club_Backhand](previews/Club_Backhand.jpg) | 8.7 → 5.2 | 9.9 → 5.9 | 0.008 → 0.006 | 12.7 → 9.3 | 369 → 235 | 16 / 15 → 13 / 12 | 132 / 156 | 0.0 / 0.0 | -0.95 |
| [OneHand_Slash1](previews/OneHand_Slash1.jpg) | 5.5 | 2.8 | 0.007 | 5.8 | 148 | 15 / 15 | 122 / 124 | 0.0 / 0.0 | 0.98 |
| [OneHand_Slash3](previews/OneHand_Slash3.jpg) | 6.8 → 7.2 | 2.9 → 3.3 | 0.007 | 15.9 → 6.8 | 105 | 19 / 18 | 136 / 166 | 0.0 / 0.0 | 0.99 |
| [OneHand_Slash5](previews/OneHand_Slash5.jpg) | 4.8 | 3.2 | 0.007 | 6.7 | 53 | 18 / 17 | 153 / 57 | 0.0 / 0.0 | 1.00 |
| [OneHand_Attack2](previews/OneHand_Attack2.jpg) | 18.0 | 5.2 | 0.011 | 10.8 | 32 | 19 / 17 | 87 / 118 | 0.0 / 0.0 | 0.98 |
| [TwoHand_Slash1](previews/TwoHand_Slash1.jpg) | 8.1 → 4.2 | 29.3 → 1.6 | 0.007 | 3.9 → 3.5 | 95 | 17 / 19 → 20 / 19 | -8 / 211 → 154 / 102 | 0.0 / 0.0 | 0.54 → 0.75 |
| [TwoHand_Slash2](previews/TwoHand_Slash2.jpg) | 8.8 → 9.2 | 5.8 → 8.1 | 0.007 | 5.4 | 224 | 18 / 21 → 22 / 21 | -63 / 215 → 145 / 160 | 0.0 / 0.0 | 0.66 → 0.73 |
| [TwoHand_Slash3](previews/TwoHand_Slash3.jpg) | 8.7 → 9.1 | 5.8 → 11.2 | 0.007 → 0.006 | 6.5 → 6.6 | 73 → 41 | 18 / 19 → 21 / 18 | -53 / 104 → 151 / 108 | 0.0 / 0.0 | 0.77 → 0.61 |
| [TwoHand_Attack](previews/TwoHand_Attack.jpg) | 3.0 → 4.7 | 2.9 → 2.6 | 0.006 | 2.0 → 5.0 | 39 → 19 | 14 / 4 → 16 / 4 | -32 / 187 → 123 / 157 | 0.0 / 0.0 | 0.76 → 0.89 |
| [Unarmed_Jab](previews/Unarmed_Jab.jpg) | 0.0 | 0.0 | 0.000 | 1.1 | 62 | 11 / 9 | 74 / 93 | 0.0 / 0.0 | — |
| [Unarmed_Cross](previews/Unarmed_Cross.jpg) | 3.1 → 3.0 | 1.2 → 1.3 | 1.137 → 0.005 | 2.8 → 3.2 | 72 → 68 | 11 / 10 → 12 / 10 | 66 / 131 → 72 / 129 | 0.0 / 0.0 | — |
| [Unarmed_Hook](previews/Unarmed_Hook.jpg) | 2.7 | 1.2 | 0.007 | 1.9 | 92 | 10 / 7 | 65 / 133 | 0.0 / 0.0 | — |
| [Knife_Stab_Low](previews/Knife_Stab_Low.jpg) | 1.7 → 4.8 | 1.2 → 3.2 | 0.006 → 0.007 | 2.0 → 6.7 | 62 → 53 | 22 / 22 → 18 / 17 | -20 / 125 → 102 / 72 | 0.0 / 0.0 | -0.55 → 0.99 |
| [Knife_Kneel](previews/Knife_Kneel.jpg) | — | — | 0.007 | 2.2 | 99 | 24 / 3 | 78 / 29 | 0.0 / 1.8 | 0.56 |
| [Spear_Stab_Low](previews/Spear_Stab_Low.jpg) | 4.9 → 3.6 | 32.1 → 1.8 | 0.007 | 4.3 | 66 | 22 / 41 → 23 / 41 | 137 / 104 → 142 / 101 | 0.0 / 0.0 | — |
| [Spear_Stab](previews/Spear_Stab.jpg) | — → 3.6 | — → 1.8 | — → 0.007 | — → 4.3 | — → 66 | — → 24 / 41 | — → 146 / 98 | — → 0.0 / 0.0 | — |
| [Spear_Thrust](previews/Spear_Thrust.jpg) | 17.4 | 15.8 | 0.007 | 3.5 | 108 | 12 / 12 | 15 / 105 | 0.0 / 10.9 | — |
| [Spear_Lunge](previews/Spear_Lunge.jpg) | 11.4 | 24.2 | 0.007 | 3.1 | 118 | 16 / 16 | 22 / 147 | 0.0 / 10.5 | — |
| [OneHand_Hack_Low](previews/OneHand_Hack_Low.jpg) | 5.0 | 2.8 | 0.007 → 0.006 | 5.8 | 201 → 148 | 18 / 18 | 122 / 124 | 0.0 / 0.0 | 0.98 |
| [TwoHand_Hack_Low](previews/TwoHand_Hack_Low.jpg) | 8.3 → 4.2 | 29.3 → 1.6 | 0.007 | 3.9 → 3.5 | 95 | 17 / 19 → 22 / 19 | -8 / 211 → 108 / 22 | 0.0 / 0.0 | 0.54 → 0.93 |
| [Unarmed_Stomp](previews/Unarmed_Stomp.jpg) | 2.5 | 2.5 | 0.007 | 9.5 | 126 | 13 / 12 | 36 / 14 | 0.0 / 0.0 | — |
| [SS_Attack4](previews/SS_Attack4.jpg) | 4.5 | 5.1 | 0.006 | 3.2 | 100 | 13 / 13 | -18 / 186 | 0.0 / 0.0 | 0.63 |
| [SS_Attack3](previews/SS_Attack3.jpg) | 13.5 | 10.1 → 9.8 | 0.010 | 10.5 → 7.4 | 151 | 20 / 20 | 142 / 91 | 0.0 / 0.0 | 1.00 |
| [SS_Jump](previews/SS_Jump.jpg) | — | — | 2.937 | 7.2 | 256 | 14 / 15 | 101 / 160 | 0.0 / 0.0 | 0.70 |
| [SS_JumpHeavy](previews/SS_JumpHeavy.jpg) | 53.3 → 14.4 | 35.0 → 5.0 | 0.010 → 0.007 | 9.7 | 82 | 24 / 23 → 22 / 23 | 29 / 43 → 129 / 114 | 0.0 / 0.0 | 0.73 → 0.93 |
| [SS_Overhead](previews/SS_Overhead.jpg) | 12.3 | 4.5 | 0.010 | 25.4 | 367 | 14 / 10 | 54 / 33 | 0.3 / 0.0 | 0.81 |
| [SS_Slash4](previews/SS_Slash4.jpg) | 6.6 | 2.9 | 0.012 | 11.5 | 190 | 27 / 29 | -7 / 186 | 0.0 / 0.0 | 0.58 |
| [SS_Riposte](previews/SS_Riposte.jpg) | 33.5 → 4.0 | 36.4 → 1.9 | 54.106 → 0.007 | 3.1 → 4.3 | 162 → 38 | 16 / 18 → 16 / 10 | 47 / 188 → 92 / 139 | 0.0 / 0.0 | 0.99 → 0.76 |
| [SS_HeavyDown](previews/SS_HeavyDown.jpg) | 2.2 | 1.9 | 0.034 | 3.0 | 95 | 22 / 22 | 140 / 153 | 0.0 / 0.0 | 0.94 |
| [Hammer_GroundSlam](previews/Hammer_GroundSlam.jpg) | 2.2 | 1.9 | 0.034 | 3.0 | 95 | 22 / 22 | 156 / 165 | 0.0 / 0.0 | 0.96 |
| [SS_Leap](previews/SS_Leap.jpg) | 11.0 | 4.0 | 1.144 | 25.4 | 90 | 38 / 34 | 54 / 33 | 0.3 / 0.0 | 0.81 |
| [Hammer_Sweep](previews/Hammer_Sweep.jpg) | 18.8 → 12.5 | 8.1 → 3.9 | 0.019 | 8.8 | 333 | 23 / 21 | 112 / 161 → 113 / 164 | 0.0 / 0.0 | 0.31 → 0.69 |
| [Hammer_Overhead](previews/Hammer_Overhead.jpg) | 2.9 → 5.6 | 1.5 → 3.1 | 2.310 → 0.006 | 4.4 → 5.0 | 10 → 19 | 16 / 12 → 17 / 0 | 117 / 169 → 123 / 157 | 0.0 / 0.0 | 0.90 → 0.89 |
| [Hammer_LowSweep](previews/Hammer_LowSweep.jpg) | 10.3 → 9.7 | 11.2 | 0.016 | 6.5 → 6.6 | 41 | 25 / 22 | 153 / 105 → 151 / 108 | 0.0 / 0.0 | 0.17 → 0.61 |
| [Hammer_Heavy](previews/Hammer_Heavy.jpg) | 8.1 → 4.2 | 29.3 → 1.6 | 0.012 → 0.007 | 3.9 → 3.5 | 95 | 19 / 19 → 20 / 19 | 129 / 170 → 154 / 102 | 0.0 / 0.0 | 0.70 → 0.75 |
| [Hammer_LeapSlam](previews/Hammer_LeapSlam.jpg) | 48.0 → 12.8 | 35.0 → 5.0 | 0.052 → 0.007 | 9.7 | 150 | 27 / 29 → 28 / 29 | 152 / 156 → 150 / 121 | 0.0 / 0.0 | 0.75 → 0.94 |
| [Hammer_JumpSlam](previews/Hammer_JumpSlam.jpg) | 21.4 → 10.6 | 42.1 → 3.5 | 2.317 → 0.006 | 7.1 → 9.7 | 75 → 150 | 10 / 13 → 12 / 13 | 138 / 171 → 150 / 121 | 0.0 / 0.0 | 0.62 → 0.94 |
| [Hammer_ExecuteSpin](previews/Hammer_ExecuteSpin.jpg) | 18.7 | 11.7 | 0.097 | 8.9 | 211 | 33 / 32 | 122 / 189 | 0.0 / 0.0 | 0.83 |
| [Hammer_ExecuteOverhead](previews/Hammer_ExecuteOverhead.jpg) | 8.1 → 4.2 | 29.3 → 1.6 | 0.012 → 0.007 | 3.9 → 3.5 | 95 | 19 / 19 | 129 / 170 | 0.0 / 0.0 | 0.70 |
| [Hammer_DownSmash](previews/Hammer_DownSmash.jpg) | 8.1 → 4.2 | 29.3 → 1.6 | 0.012 → 0.007 | 3.9 → 3.5 | 95 | 22 / 19 | 108 / 22 | 0.0 / 0.0 | 0.93 |
| [Heavy_OneHand](previews/Heavy_OneHand.jpg) | 3.9 → 5.6 | 2.6 → 2.8 | 0.007 | 2.9 → 5.8 | 329 → 148 | 17 / 17 → 15 / 15 | 131 / 113 → 122 / 124 | 0.0 / 0.0 | 0.92 → 0.98 |
| [Heavy_Dual](previews/Heavy_Dual.jpg) | 6.9 → 4.1 | 6.5 → 3.2 | 16.982 → 0.007 | 24.4 → 6.2 | 3 → 100 | 15 / 12 → 15 / 15 | 124 / 130 → 139 / 109 | 0.0 / 0.0 | 0.88 → 0.91 |
| [Heavy_TwoHand](previews/Heavy_TwoHand.jpg) | 5.9 → 5.0 | 5.6 → 1.6 | 15.675 → 0.007 | 23.6 → 3.5 | 4 → 95 | 15 / 14 | 123 / 71 → 154 / 102 | 11.8 / 0.0 → 0.0 / 0.0 | 0.74 → 0.75 |
| [Hammer_SledgeSlam](previews/Hammer_SledgeSlam.jpg) | 4.3 → 2.9 | 3.4 → 6.0 | 8.164 → 0.007 | 11.0 → 4.5 | 9 → 74 | 30 / 28 → 32 / 30 | 141 / -6 → 172 / 16 | 13.4 / 0.0 → 0.7 / 0.0 | 0.71 → 1.00 |
| [TwoHand_ComboA1](previews/TwoHand_ComboA1.jpg) | 5.0 → 8.4 | 4.3 → 9.0 | 6.644 → 0.006 | 5.4 | 141 | 22 / 24 → 25 / 24 | -57 / 211 → 145 / 160 | 0.0 / 0.0 | 0.35 → 0.73 |
| [TwoHand_ComboA2](previews/TwoHand_ComboA2.jpg) | 18.1 → 12.5 | 6.8 → 4.2 | 8.263 → 0.006 | 6.8 → 7.1 | 335 → 330 | 10 / 11 → 13 / 11 | -54 / 83 → 156 / 126 | 0.0 / 0.0 | 0.61 → 0.58 |
| [TwoHand_ComboA3](previews/TwoHand_ComboA3.jpg) | 25.7 → 11.4 | 19.2 → 5.5 | 5.629 → 0.007 | 3.8 → 4.1 | 112 → 98 | 8 / 9 → 12 / 10 | -127 / 111 → 115 / 111 | 0.0 / 0.0 | 0.72 → 0.65 |
| [TwoHand_LowCut](previews/TwoHand_LowCut.jpg) | 5.5 → 5.6 | 19.4 → 2.6 | 4.374 → 0.007 | 11.3 → 5.8 | 143 → 1 | 12 / 15 → 15 / 15 | 119 / 80 → 162 / 79 | 0.0 / 0.0 | 0.75 → 0.99 |
| [OneHand_ComboA1](previews/OneHand_ComboA1.jpg) | 10.6 → 4.7 | 18.4 → 2.9 | 1.578 → 0.006 | 3.5 → 6.7 | 96 → 118 | 20 / 23 → 24 / 23 | 2 / 90 → 128 / 81 | 0.0 / 0.0 | 0.84 → 0.95 |
| [OneHand_ComboA2](previews/OneHand_ComboA2.jpg) | 7.3 → 8.1 | 3.7 | 1.122 → 0.006 | 3.5 → 4.2 | 544 → 336 | 11 / 11 | 114 / 113 | 0.0 / 0.0 | 0.99 |
| [OneHand_ComboA3](previews/OneHand_ComboA3.jpg) | 10.0 → 9.3 | 6.5 → 10.2 | 3.150 → 0.006 | 7.2 → 7.7 | 117 → 17 | 16 / 17 → 12 / 12 | 95 / 190 → 153 / 133 | 0.0 / 0.0 | 0.81 → 0.96 |
| [OneHand_ComboB1](previews/OneHand_ComboB1.jpg) | 5.0 → 11.4 | 1.9 → 2.0 | 4.363 → 0.006 | 7.2 → 6.2 | 264 | 13 / 14 → 15 / 14 | -4 / 180 → 150 / 112 | 0.0 / 0.0 | 0.87 → 1.00 |
| [OneHand_ComboB2](previews/OneHand_ComboB2.jpg) | 9.2 → 12.1 | 3.1 → 5.8 | 8.956 → 0.006 | 11.7 → 9.1 | 164 → 116 | 9 / 10 → 10 / 10 | 67 / 72 → 138 / 101 | 0.0 / 0.0 | 0.89 → 0.97 |
| [OneHand_ComboB3](previews/OneHand_ComboB3.jpg) | 6.3 → 7.0 | 2.9 → 5.6 | 2.732 → 0.007 | 11.6 → 5.9 | 98 → 78 | 10 / 11 → 11 / 10 | 16 / 197 → 109 / 101 | 0.0 / 0.0 | 0.85 → 0.99 |
| [OneHand_HeavyDiagonal](previews/OneHand_HeavyDiagonal.jpg) | 3.0 → 5.0 | 1.4 → 2.8 | 3.259 → 0.006 | 5.8 | 148 | 18 / 18 | 122 / 124 | 0.0 / 0.0 | 0.98 |
| [Pila_Throw](previews/Pila_Throw.jpg) | 4.8 → 4.0 | 3.0 → 2.1 | 3.596 → 0.007 | 2.9 → 3.6 | 124 → 129 | 16 / 20 → 18 / 21 | 22 / 165 → 68 / 159 | 0.0 / 0.0 | — |
| [Pila_Draw](previews/Pila_Draw.jpg) | 13.3 → 13.2 | 21.1 → 20.8 | 1.316 → 0.006 | 1.4 | 0 → 27 | 26 / 41 | -6 / 162 | 0.0 / 0.0 | — |
| [Lunge_TwoHandBlunt](previews/Lunge_TwoHandBlunt.jpg) | 3.9 → 2.1 | 3.6 → 2.1 | 40.822 → 0.007 | 10.5 → 7.4 | 5 → 90 | 26 / 4 → 38 / 36 | 141 / -7 → 172 / 16 | 5.5 / 0.0 → 0.7 / 0.0 | 0.73 → 1.00 |
| [Lunge_TwoHandSharp](previews/Lunge_TwoHandSharp.jpg) | 53.3 → 14.4 | 35.0 → 5.0 | 0.063 → 0.006 | 9.7 | 82 | 34 / 35 | 150 / 121 | 0.0 / 0.0 | 0.94 |
| [Lunge_OneHandBlunt](previews/Lunge_OneHandBlunt.jpg) | 6.2 → 2.1 | 3.0 → 2.1 | 33.311 → 0.007 | 16.1 → 7.4 | 7 → 90 | 23 / 3 → 36 / 36 | 132 / 51 → 139 / 109 | 0.0 / 0.0 → 0.7 / 0.0 | -0.70 → 0.91 |
| [Lunge_OneHandSharp](previews/Lunge_OneHandSharp.jpg) | 3.3 → 13.5 | 5.4 → 9.8 | 0.064 → 0.007 | 21.9 → 7.4 | 169 → 146 | 37 / 36 → 23 / 23 | 139 / 108 → 142 / 91 | 0.8 / 0.0 → 0.0 / 0.0 | 0.98 → 1.00 |
| [Lunge_DualWield](previews/Lunge_DualWield.jpg) | 3.3 → 2.1 | 5.4 → 2.1 | 0.064 → 0.007 | 21.9 → 7.4 | 169 → 90 | 37 / 36 → 36 / 36 | 139 / 108 → 139 / 109 | 0.8 / 0.0 → 0.7 / 0.0 | 0.98 → 0.91 |
| [Dual_Combo1](previews/Dual_Combo1.jpg) | 7.1 → 1.6 | 4.9 → 1.2 | 5.694 → 0.006 | 4.3 → 8.2 | 21 → 365 | 13 / 9 → 21 / 20 | 98 / 75 → 150 / 112 | 0.0 / 0.0 | -0.56 → 1.00 |
| [Dual_Combo2](previews/Dual_Combo2.jpg) | 3.8 → 3.4 | 2.2 → 0.5 | 4.894 → 0.006 | 3.0 → 8.8 | 67 → 358 | 11 / 8 → 16 / 15 | 98 / 82 → 150 / 111 | 0.0 / 0.0 | -0.23 → 1.00 |
| [Dual_Combo3](previews/Dual_Combo3.jpg) | 1.3 → 1.7 | 0.8 → 1.6 | 7.378 → 0.006 | 15.3 → 5.6 | 2 → 95 | 16 / 12 → 16 / 16 | 121 / 22 → 139 / 109 | 0.0 / 0.0 → 0.7 / 0.0 | 0.30 → 0.91 |

## Exact string handovers and independent follow-ups

| String | Join | Before (cm) | After (cm) | Handover |
| --- | --- | --- | --- | --- |
| TwoHandHammer | TwoHand_ComboA1 → TwoHand_ComboA2 | 0.5 / 0.4 / 0.3 / 0.4 / 0.1 / 0.4 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | same take, 80 ms |
| TwoHandHammer | TwoHand_ComboA2 → TwoHand_ComboA3 | 1.2 / 2.3 / 2.4 / 0.8 / 0.0 / 1.0 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | same take, 80 ms |
| TwoHandHammer | Hammer_Sweep → Hammer_Overhead | 2.6 / 5.7 / 2.2 / 1.7 / 0.2 / 2.3 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | same take, 80 ms |
| TwoHandHammer | Hammer_Overhead → TwoHand_LowCut | 36.7 / 54.8 / 11.1 / 37.3 / 43.5 / 45.8 | 36.7 / 54.8 / 11.1 / 37.3 / 43.5 / 45.8 | different takes, 240 ms |
| TwoHandHammer | Hammer_LowSweep → Hammer_Heavy | 4.5 / 4.6 / 2.9 / 2.5 / 0.3 / 3.2 | 4.5 / 4.6 / 2.9 / 2.5 / 0.3 / 3.2 | different takes, 240 ms |
| TwoHandHammer | Hammer_Heavy → Hammer_ExecuteSpin | 19.1 / 23.2 / 19.7 / 23.5 / 0.1 / 11.2 | 19.1 / 23.2 / 19.7 / 23.5 / 0.1 / 11.2 | different takes, 240 ms |
| TwoHand | TwoHand_ComboA1 → TwoHand_ComboA2 | 0.5 / 0.4 / 0.3 / 0.4 / 0.1 / 0.4 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | same take, 80 ms |
| TwoHand | TwoHand_ComboA2 → TwoHand_ComboA3 | 1.2 / 2.3 / 2.4 / 0.8 / 0.0 / 1.0 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | same take, 80 ms |
| TwoHand | Hammer_Sweep → Hammer_Overhead | 2.6 / 5.7 / 2.2 / 1.7 / 0.2 / 2.3 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | same take, 80 ms |
| TwoHand | Hammer_Overhead → TwoHand_LowCut | 36.7 / 54.8 / 11.1 / 37.3 / 43.5 / 45.8 | 36.7 / 54.8 / 11.1 / 37.3 / 43.5 / 45.8 | different takes, 240 ms |
| TwoHand | Hammer_LowSweep → Hammer_Heavy | 4.5 / 4.6 / 2.9 / 2.5 / 0.3 / 3.2 | 4.5 / 4.6 / 2.9 / 2.5 / 0.3 / 3.2 | different takes, 240 ms |
| TwoHand | Hammer_Heavy → TwoHand_Attack | 4.3 / 5.1 / 0.0 / 0.0 / 0.0 / 0.0 | 1.8 / 1.8 / 32.8 / 61.0 / 0.2 / 1.8 | different takes, 240 ms |
| OneHand | OneHand_ComboA1 → OneHand_ComboA2 | 1.1 / 1.0 / 0.4 / 0.2 / 0.1 / 0.2 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | same take, 80 ms |
| OneHand | OneHand_ComboA2 → OneHand_ComboA3 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | same take, 80 ms |
| OneHand | OneHand_ComboB1 → OneHand_ComboB2 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | same take, 80 ms |
| OneHand | OneHand_ComboB2 → OneHand_ComboB3 | 0.4 / 0.2 / 2.1 / 0.9 / 0.1 / 0.1 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | same take, 80 ms |
| DualWield | Dual_Combo1 → Dual_Combo2 | 0.2 / 0.2 / 0.2 / 0.2 / 0.2 / 0.2 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | same take, 80 ms |
| DualWield | Dual_Combo2 → Dual_Combo3 | 0.2 / 0.4 / 0.2 / 0.2 / 0.2 / 0.2 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | same take, 80 ms |
| Pila | Pila_Throw → Pila_Draw | 63.1 / 30.6 / 43.9 / 27.6 / 12.8 / 41.5 | 62.3 / 30.6 / 44.0 / 28.1 / 12.9 / 40.5 | draw uses upper slot |
| Pila | Pila_Draw → Pila_Throw | 18.3 / 48.0 / 20.4 / 30.4 / 5.2 / 9.8 | 19.8 / 47.0 / 21.2 / 31.0 / 5.3 / 9.0 | draw uses upper slot |
| Fists | Unarmed_Jab → Unarmed_Jab | 7.1 / 15.8 / 0.0 / 0.0 / 0.0 / 3.8 | 7.1 / 15.8 / 0.0 / 0.0 / 0.0 / 3.8 | independent attacks |
| Fists | Unarmed_Jab → Unarmed_Cross | 51.6 / 14.5 / 8.0 / 6.0 / 0.6 / 15.6 | 49.8 / 14.4 / 7.7 / 6.3 / 0.9 / 16.0 | independent attacks |
| Fists | Unarmed_Jab → Unarmed_Hook | 71.7 / 32.5 / 9.3 / 9.0 / 3.1 / 3.4 | 71.7 / 32.5 / 9.3 / 9.0 / 3.1 / 3.4 | independent attacks |
| Fists | Unarmed_Cross → Unarmed_Jab | 7.6 / 19.5 / 1.8 / 9.3 / 6.0 / 15.4 | 8.1 / 20.1 / 1.6 / 9.4 / 5.8 / 15.0 | independent attacks |
| Fists | Unarmed_Cross → Unarmed_Cross | 54.7 / 12.0 / 7.4 / 3.5 / 5.3 / 28.3 | 52.1 / 12.5 / 6.9 / 3.3 / 4.9 / 28.0 | independent attacks |
| Fists | Unarmed_Cross → Unarmed_Hook | 76.6 / 45.6 / 10.5 / 4.8 / 9.0 / 16.0 | 76.2 / 45.1 / 10.0 / 4.1 / 8.8 / 15.5 | independent attacks |
| Fists | Unarmed_Hook → Unarmed_Jab | 28.7 / 7.8 / 8.1 / 10.3 / 8.8 / 23.6 | 28.7 / 7.8 / 8.1 / 10.3 / 8.8 / 23.6 | independent attacks |
| Fists | Unarmed_Hook → Unarmed_Cross | 82.1 / 17.2 / 14.6 / 7.5 / 8.2 / 37.2 | 80.5 / 17.3 / 14.4 / 7.8 / 7.9 / 37.8 | independent attacks |
| Fists | Unarmed_Hook → Unarmed_Hook | 96.8 / 50.9 / 16.0 / 11.8 / 11.9 / 25.3 | 96.8 / 50.9 / 16.0 / 11.8 / 11.9 / 25.3 | independent attacks |

## Entry and exit against stance

| Clip | Stance | Entry before → after (cm) | Exit before → after (cm) |
| --- | --- | --- | --- |
| Club_Downward | Club | 68.5 / 28.0 / 8.4 / 8.0 / 2.1 / 23.1 | 87.7 / 75.9 / 10.6 / 10.9 / 1.9 / 33.5 |
| Club_Downward | Blade | 54.1 / 24.8 / 4.9 / 10.8 / 2.3 / 20.4 | 84.7 / 74.2 / 14.0 / 13.0 / 2.1 / 35.4 |
| Club_Horizontal | Club | 67.0 / 36.4 / 5.6 / 9.3 / 1.8 / 14.5 → 60.9 / 25.2 / 4.5 / 21.2 / 0.3 / 21.3 | 29.8 / 38.8 / 9.6 / 18.2 / 1.7 / 5.4 → 12.9 / 8.3 / 1.7 / 1.7 / 1.3 / 3.3 |
| Club_Horizontal | Blade | 52.7 / 19.9 / 15.9 / 12.2 / 2.0 / 12.8 → 49.1 / 26.8 / 14.5 / 25.3 / 0.5 / 20.4 | 36.0 / 57.5 / 16.8 / 22.4 / 1.9 / 5.4 → 17.4 / 25.5 / 10.8 / 5.4 / 1.5 / 2.7 |
| Club_Backhand | Club | 64.2 / 48.4 / 4.1 / 16.0 / 3.1 / 40.0 → 65.7 / 46.4 / 1.9 / 21.8 / 3.4 / 42.7 | 88.0 / 72.1 / 67.5 / 42.4 / 7.6 / 34.9 → 54.8 / 40.9 / 24.3 / 36.6 / 6.6 / 17.4 |
| Club_Backhand | Blade | 49.8 / 36.4 / 14.2 / 17.5 / 3.3 / 38.7 → 51.3 / 30.2 / 11.6 / 23.1 / 3.6 / 41.6 | 84.2 / 88.2 / 78.1 / 43.5 / 7.7 / 34.3 → 56.2 / 60.6 / 32.8 / 37.8 / 6.8 / 17.0 |
| OneHand_Slash1 | Blade | 16.7 / 17.7 / 1.5 / 1.2 / 0.1 / 6.5 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 |
| OneHand_Slash1 | Club | 20.4 / 36.4 / 10.4 / 5.4 / 0.3 / 9.1 | 15.0 / 33.0 / 10.9 / 4.2 / 0.2 / 3.0 |
| OneHand_Slash3 | Blade | 35.8 / 29.0 / 7.7 / 9.2 / 1.1 / 1.8 → 35.8 / 29.0 / 7.9 / 9.2 / 1.1 / 1.8 | 6.9 / 4.5 / 3.1 / 3.3 / 1.3 / 1.4 |
| OneHand_Slash3 | Club | 30.0 / 20.1 / 16.6 / 8.3 / 1.3 / 2.8 → 30.0 / 20.1 / 16.7 / 8.4 / 1.3 / 2.8 | 15.1 / 34.2 / 13.9 / 3.2 / 1.5 / 2.3 |
| OneHand_Slash5 | Blade | 48.0 / 53.2 / 27.9 / 15.9 / 38.0 / 49.9 | 48.0 / 53.2 / 27.9 / 15.9 / 38.0 / 49.9 |
| OneHand_Slash5 | Club | 41.7 / 39.9 / 17.7 / 15.6 / 38.2 / 48.4 | 41.7 / 39.9 / 17.7 / 15.6 / 38.2 / 48.4 |
| OneHand_Attack2 | Blade | 68.5 / 51.5 / 11.2 / 61.9 / 4.9 / 31.2 | 16.6 / 12.2 / 3.5 / 18.9 / 3.5 / 8.2 |
| OneHand_Attack2 | Club | 61.5 / 32.1 / 3.2 / 59.7 / 4.7 / 28.2 | 15.3 / 30.0 / 8.1 / 22.9 / 3.7 / 8.4 |
| TwoHand_Slash1 | Two | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 |
| TwoHand_Slash1 | Pole | 41.8 / 27.8 / 7.2 / 15.1 / 0.8 / 24.6 | 41.8 / 27.8 / 7.2 / 15.1 / 0.8 / 24.6 |
| TwoHand_Slash2 | Two | 7.4 / 9.5 / 1.4 / 1.1 / 0.2 / 8.1 | 99.4 / 90.4 / 56.9 / 41.4 / 0.0 / 64.0 |
| TwoHand_Slash2 | Run | 54.2 / 16.9 / 7.2 / 26.7 / 3.0 / 2.8 | 102.3 / 98.5 / 62.2 / 33.0 / 3.2 / 64.3 |
| TwoHand_Slash2 | Pole | 37.6 / 18.4 / 5.8 / 16.1 / 0.6 / 18.0 | 94.9 / 102.9 / 62.4 / 50.3 / 0.8 / 57.1 |
| TwoHand_Slash3 | Two | 35.0 / 35.1 / 10.0 / 21.7 / 0.7 / 18.4 → 44.6 / 42.9 / 10.9 / 25.0 / 0.4 / 21.5 | 7.0 / 7.3 / 1.8 / 4.6 / 0.7 / 2.9 → 4.5 / 4.6 / 2.9 / 2.5 / 0.3 / 3.2 |
| TwoHand_Slash3 | Pole | 59.5 / 41.1 / 8.5 / 33.7 / 1.5 / 11.7 → 64.2 / 46.4 / 12.2 / 36.9 / 1.2 / 10.2 | 41.1 / 21.6 / 8.4 / 19.7 / 1.5 / 25.0 → 41.2 / 24.1 / 7.4 / 14.2 / 1.1 / 24.6 |
| TwoHand_Attack | Two | 4.3 / 5.1 / 0.0 / 0.0 / 0.0 / 0.0 → 1.8 / 1.8 / 32.8 / 61.0 / 0.2 / 1.8 | 4.3 / 5.1 / 0.0 / 0.0 / 0.0 / 0.0 → 0.1 / 0.1 / 0.1 / 0.0 / 0.0 / 0.0 |
| TwoHand_Attack | Pole | 45.0 / 25.4 / 7.2 / 15.1 / 0.8 / 24.6 → 41.1 / 28.8 / 36.9 / 70.5 / 0.6 / 23.3 | 45.0 / 25.4 / 7.2 / 15.1 / 0.8 / 24.6 → 41.9 / 27.8 / 7.2 / 15.1 / 0.8 / 24.6 |
| Unarmed_Jab | Bare | 36.1 / 40.3 / 26.1 / 15.1 / 12.9 / 15.0 | 31.3 / 46.6 / 26.1 / 15.1 / 12.9 / 15.9 |
| Unarmed_Jab | Box | 3.5 / 10.4 / 3.9 / 3.9 / 1.9 / 2.3 | 9.1 / 23.5 / 3.9 / 3.9 / 1.9 / 4.8 |
| Unarmed_Jab | FistRun | 26.6 / 40.1 / 5.5 / 47.6 / 9.3 / 19.4 | 25.6 / 47.0 / 5.5 / 47.6 / 9.3 / 17.9 |
| Unarmed_Cross | Bare | 49.4 / 41.0 / 31.8 / 18.4 / 12.3 / 24.7 → 48.1 / 40.8 / 31.1 / 18.8 / 12.1 / 25.2 | 37.8 / 51.5 / 27.9 / 20.5 / 7.0 / 15.7 → 37.2 / 52.0 / 27.6 / 21.1 / 7.2 / 16.0 |
| Unarmed_Cross | Box | 55.1 / 26.4 / 10.0 / 7.3 / 1.3 / 14.6 → 53.4 / 26.5 / 9.5 / 7.4 / 1.1 / 15.1 | 6.6 / 23.1 / 5.7 / 10.0 / 4.1 / 14.8 → 7.4 / 23.8 / 5.4 / 10.0 / 3.8 / 14.5 |
| Unarmed_Hook | Bare | 59.2 / 66.8 / 24.5 / 22.8 / 16.0 / 18.7 | 57.7 / 38.6 / 27.3 / 14.9 / 4.1 / 19.6 |
| Unarmed_Hook | Box | 74.2 / 49.8 / 7.5 / 9.1 / 5.0 / 6.3 | 27.1 / 12.1 / 9.7 / 11.9 / 6.9 / 22.7 |
| Knife_Stab_Low | Blade | 60.4 / 58.3 / 16.2 / 22.9 / 11.2 / 23.2 → 48.0 / 53.2 / 27.9 / 15.9 / 38.0 / 49.9 | 27.0 / 16.6 / 20.7 / 9.7 / 1.3 / 7.6 → 48.0 / 53.2 / 27.9 / 15.9 / 38.0 / 49.9 |
| Knife_Stab_Low | Club | 63.0 / 60.4 / 8.2 / 20.8 / 11.1 / 26.0 → 41.7 / 39.9 / 17.7 / 15.6 / 38.2 / 48.4 | 38.6 / 38.0 / 10.5 / 9.1 / 1.1 / 8.9 → 41.7 / 39.9 / 17.7 / 15.6 / 38.2 / 48.4 |
| Knife_Kneel | Blade | 110.4 / 89.4 / 22.0 / 67.4 / 36.1 / 83.3 | 117.0 / 103.6 / 16.7 / 70.9 / 36.0 / 97.4 |
| Knife_Kneel | Club | 110.2 / 72.0 / 13.1 / 65.1 / 36.3 / 81.8 | 109.5 / 81.8 / 9.2 / 68.5 / 36.2 / 95.5 |
| Spear_Stab_Low | Pole | 26.7 / 21.8 / 28.8 / 22.9 / 7.0 / 18.6 | 30.1 / 16.2 / 17.3 / 32.2 / 8.2 / 24.5 → 30.1 / 16.2 / 17.3 / 32.5 / 8.2 / 24.5 |
| Spear_Stab | Pole | — → 26.7 / 21.8 / 28.8 / 22.9 / 7.0 / 18.6 | — → 30.1 / 16.2 / 17.3 / 32.5 / 8.2 / 24.5 |
| Spear_Thrust | Pole | 23.0 / 35.4 / 40.1 / 50.3 / 9.4 / 10.1 | 49.7 / 74.0 / 52.5 / 78.7 / 18.8 / 20.9 |
| Spear_Lunge | Pole | 27.8 / 38.8 / 42.2 / 47.0 / 12.0 / 15.5 | 51.7 / 75.5 / 44.8 / 78.8 / 22.6 / 26.5 |
| OneHand_Hack_Low | Blade | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 16.9 / 6.1 / 5.7 / 1.4 / 1.0 / 7.0 → 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 |
| OneHand_Hack_Low | Club | 15.0 / 33.0 / 10.9 / 4.2 / 0.2 / 3.0 | 17.4 / 27.0 / 15.9 / 3.7 / 1.2 / 4.2 → 15.0 / 33.0 / 10.9 / 4.2 / 0.2 / 3.0 |
| TwoHand_Hack_Low | Two | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 |
| TwoHand_Hack_Low | Pole | 41.8 / 27.8 / 7.2 / 15.1 / 0.8 / 24.6 | 41.8 / 27.8 / 7.2 / 15.1 / 0.8 / 24.6 |
| Unarmed_Stomp | Bare | 21.6 / 3.1 / 10.5 / 8.1 / 1.7 / 4.2 | 10.6 / 7.2 / 9.2 / 8.9 / 1.4 / 4.9 |
| Unarmed_Stomp | Box | 35.2 / 48.1 / 28.8 / 16.1 / 12.7 / 15.6 | 35.7 / 52.8 / 28.2 / 16.3 / 12.4 / 14.7 |
| SS_Attack4 | Blade | 1.0 / 1.0 / 0.1 / 0.1 / 0.0 / 1.5 | 1.0 / 1.0 / 0.1 / 0.1 / 0.0 / 1.5 |
| SS_Attack4 | Club | 15.3 / 32.2 / 10.9 / 4.2 / 0.2 / 1.7 | 15.3 / 32.2 / 10.9 / 4.2 / 0.2 / 1.7 |
| SS_Attack3 | Blade | 88.3 / 43.1 / 12.0 / 27.0 / 3.3 / 23.5 → 88.3 / 43.1 / 11.8 / 27.6 / 3.3 / 23.5 | 10.2 / 7.6 / 6.9 / 5.1 / 0.9 / 2.9 |
| SS_Attack3 | Club | 82.5 / 14.7 / 2.9 / 25.4 / 3.5 / 20.7 → 82.5 / 14.7 / 2.0 / 25.8 / 3.5 / 20.7 | 8.6 / 26.8 / 7.8 / 1.6 / 1.1 / 1.0 |
| SS_Attack3 | Run | 81.4 / 21.5 / 11.6 / 17.9 / 9.4 / 21.6 → 81.4 / 21.5 / 11.8 / 17.1 / 9.4 / 21.6 | 4.3 / 17.5 / 20.9 / 43.3 / 7.0 / 7.3 |
| SS_Jump | Blade | 88.1 / 84.7 / 96.1 / 96.0 / 54.3 / 49.2 | 67.3 / 51.5 / 14.4 / 61.4 / 5.0 / 30.2 |
| SS_Jump | Club | 86.3 / 89.6 / 92.2 / 96.0 / 54.1 / 48.8 | 60.3 / 32.5 / 5.3 / 59.2 / 4.8 / 27.2 |
| SS_JumpHeavy | Blade | 73.3 / 89.7 / 89.2 / 61.7 / 9.4 / 42.1 | 68.1 / 19.1 / 32.7 / 21.0 / 7.8 / 15.9 |
| SS_JumpHeavy | Club | 82.6 / 82.6 / 81.5 / 60.1 / 9.2 / 43.1 | 64.9 / 18.2 / 22.1 / 18.0 / 7.6 / 13.5 |
| SS_Overhead | Blade | 163.3 / 165.6 / 127.3 / 148.6 / 81.8 / 85.7 | 31.1 / 32.0 / 25.5 / 19.0 / 9.4 / 20.6 |
| SS_Overhead | Club | 172.3 / 182.6 / 128.9 / 147.0 / 81.6 / 86.8 | 16.5 / 21.1 / 15.6 / 16.7 / 9.6 / 18.4 |
| SS_Slash4 | Blade | 35.8 / 52.8 / 18.2 / 20.9 / 0.5 / 23.3 | 43.4 / 31.6 / 30.4 / 51.6 / 11.4 / 26.5 |
| SS_Slash4 | Club | 24.0 / 44.2 / 12.0 / 21.3 / 0.3 / 25.9 | 33.6 / 36.1 / 19.6 / 47.4 / 11.5 / 26.4 |
| SS_Riposte | Blade | 42.2 / 39.2 / 61.2 / 52.9 / 3.6 / 6.8 → 14.6 / 14.6 / 39.4 / 24.2 / 2.7 / 7.4 | 63.8 / 69.5 / 68.8 / 75.0 / 10.4 / 12.5 → 48.1 / 19.7 / 32.7 / 30.5 / 0.1 / 12.9 |
| SS_Riposte | Two | 34.5 / 19.6 / 35.0 / 32.0 / 12.8 / 19.0 → 55.2 / 22.0 / 20.2 / 15.4 / 6.5 / 10.3 | 52.9 / 47.8 / 42.4 / 57.3 / 19.6 / 20.1 → 25.7 / 23.6 / 12.8 / 20.4 / 9.2 / 9.7 |
| SS_Riposte | Pole | 27.8 / 38.8 / 42.2 / 47.0 / 12.0 / 15.5 → 25.7 / 9.3 / 26.2 / 25.4 / 5.7 / 21.1 | 48.7 / 69.0 / 49.5 / 72.2 / 18.8 / 22.6 → 34.1 / 19.0 / 18.4 / 31.8 / 8.4 / 26.2 |
| SS_Riposte | Club | 34.6 / 25.4 / 50.3 / 49.4 / 3.8 / 7.7 → 7.1 / 36.8 / 29.2 / 20.0 / 2.5 / 4.6 | 56.5 / 47.8 / 58.0 / 71.0 / 10.6 / 11.8 → 40.8 / 27.2 / 22.1 / 26.3 / 0.1 / 9.9 |
| SS_Riposte | PoleRun | 14.4 / 46.8 / 38.3 / 25.4 / 1.5 / 10.4 → 35.3 / 25.9 / 37.6 / 31.1 / 4.8 / 6.4 | 37.3 / 76.6 / 43.3 / 51.8 / 8.3 / 9.9 → 17.4 / 23.3 / 32.3 / 32.6 / 2.2 / 7.0 |
| SS_HeavyDown | Blade | 5.8 / 28.4 / 9.6 / 5.0 / 0.8 / 3.8 | 19.8 / 42.6 / 13.3 / 4.8 / 2.2 / 3.1 |
| SS_HeavyDown | Club | 14.8 / 5.4 / 1.4 / 1.2 / 0.6 / 6.4 | 10.8 / 16.0 / 3.7 / 3.4 / 2.1 / 4.8 |
| Hammer_GroundSlam | Two | 69.2 / 16.4 / 18.5 / 18.5 / 8.4 / 18.1 | 51.7 / 22.9 / 14.3 / 22.9 / 7.0 / 15.9 |
| SS_Leap | Blade | 68.4 / 49.9 / 11.2 / 62.4 / 5.0 / 31.1 | 1.3 / 2.2 / 0.5 / 1.3 / 0.5 / 1.8 |
| SS_Leap | Club | 61.4 / 30.0 / 3.2 / 60.2 / 4.8 / 28.2 | 13.8 / 32.6 / 10.7 / 5.5 / 0.7 / 2.2 |
| Hammer_Sweep | Two | 0.0 / 0.0 / 0.1 / 0.0 / 0.0 / 0.0 | 73.4 / 70.0 / 37.2 / 61.7 / 0.6 / 29.2 |
| Hammer_Overhead | Two | 75.8 / 74.6 / 35.0 / 61.4 / 0.4 / 28.7 → 73.4 / 70.0 / 37.2 / 61.7 / 0.6 / 29.2 | 0.1 / 0.1 / 0.1 / 0.0 / 0.0 / 0.0 |
| Hammer_LowSweep | Two | 13.3 / 15.3 / 4.9 / 10.0 / 1.0 / 7.6 → 13.3 / 15.3 / 4.9 / 10.1 / 1.0 / 7.6 | 4.5 / 4.6 / 2.9 / 2.5 / 0.3 / 3.2 |
| Hammer_Heavy | Two | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 |
| Hammer_LeapSlam | Two | 47.5 / 48.1 / 40.1 / 16.5 / 5.0 / 26.4 | 1.4 / 1.1 / 2.2 / 2.3 / 0.0 / 0.6 |
| Hammer_LeapSlam | Run | 79.9 / 51.8 / 45.6 / 32.4 / 1.8 / 25.5 | 59.7 / 15.9 / 10.7 / 26.8 / 3.2 / 9.4 |
| Hammer_JumpSlam | Two | 110.7 / 107.2 / 25.4 / 50.0 / 19.5 / 40.6 → 110.6 / 106.5 / 23.2 / 53.1 / 19.1 / 40.3 | 1.4 / 1.1 / 2.2 / 2.3 / 0.0 / 0.6 |
| Hammer_ExecuteSpin | Two | 19.1 / 23.2 / 19.7 / 23.5 / 0.1 / 11.2 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 |
| Hammer_ExecuteOverhead | Two | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 |
| Hammer_DownSmash | Two | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 |
| Heavy_OneHand | Blade | 52.7 / 19.9 / 15.9 / 12.2 / 2.0 / 12.8 → 16.7 / 17.7 / 1.5 / 1.2 / 0.1 / 6.5 | 36.0 / 57.5 / 16.8 / 22.4 / 1.9 / 5.4 → 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 |
| Heavy_OneHand | Club | 67.0 / 36.4 / 5.6 / 9.3 / 1.8 / 14.5 → 20.4 / 36.4 / 10.4 / 5.4 / 0.3 / 9.1 | 29.8 / 38.8 / 9.6 / 18.2 / 1.7 / 5.4 → 15.0 / 33.0 / 10.9 / 4.2 / 0.2 / 3.0 |
| Heavy_Dual | Blade | 48.1 / 50.9 / 41.2 / 37.7 / 1.1 / 11.2 → 19.8 / 58.8 / 2.3 / 4.0 / 0.1 / 8.2 | 48.2 / 51.0 / 41.2 / 37.7 / 0.6 / 11.1 → 15.0 / 33.0 / 10.9 / 4.2 / 0.2 / 3.0 |
| Heavy_Dual | Club | 40.1 / 28.0 / 30.6 / 33.6 / 1.0 / 11.6 → 23.4 / 57.4 / 11.2 / 6.7 / 0.3 / 10.7 | 40.1 / 27.8 / 30.7 / 33.6 / 0.4 / 11.5 → 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 |
| Heavy_TwoHand | Two | 10.5 / 7.9 / 5.1 / 6.3 / 0.1 / 16.1 → 21.8 / 15.3 / 4.7 / 9.1 / 2.1 / 17.7 | 10.3 / 7.5 / 5.1 / 6.3 / 0.4 / 16.0 → 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 |
| Hammer_SledgeSlam | Two | 10.5 / 7.9 / 5.1 / 6.3 / 0.1 / 16.1 → 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 10.4 / 7.7 / 5.1 / 6.3 / 0.2 / 16.1 → 61.7 / 17.9 / 17.1 / 19.7 / 9.0 / 13.6 |
| TwoHand_ComboA1 | Two | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 116.9 / 103.4 / 74.8 / 54.4 / 3.3 / 75.8 |
| TwoHand_ComboA1 | Run | 58.7 / 16.1 / 8.5 / 27.4 / 3.2 / 8.8 | 109.0 / 112.8 / 78.8 / 43.4 / 0.1 / 75.3 → 109.0 / 112.8 / 78.9 / 43.4 / 0.1 / 75.3 |
| TwoHand_ComboA2 | Two | 116.6 / 103.2 / 74.7 / 54.0 / 3.2 / 75.5 → 116.9 / 103.4 / 74.8 / 54.4 / 3.3 / 75.8 | 120.8 / 117.7 / 43.3 / 27.9 / 4.2 / 60.6 → 117.4 / 114.6 / 39.1 / 29.9 / 4.2 / 57.2 |
| TwoHand_ComboA3 | Two | 121.5 / 118.2 / 44.3 / 27.6 / 4.1 / 61.2 → 117.4 / 114.6 / 39.1 / 29.9 / 4.2 / 57.2 | 2.6 / 2.9 / 0.7 / 0.7 / 0.6 / 1.1 → 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 |
| TwoHand_LowCut | Two | 36.7 / 54.9 / 11.0 / 37.3 / 43.5 / 45.8 | 33.3 / 52.4 / 11.0 / 35.7 / 43.6 / 45.2 → 33.3 / 52.4 / 10.9 / 35.7 / 43.6 / 45.1 |
| OneHand_ComboA1 | Blade | 14.3 / 26.3 / 11.9 / 4.1 / 1.0 / 2.0 → 13.1 / 26.7 / 11.8 / 4.1 / 1.0 / 2.1 | 63.2 / 57.4 / 30.9 / 33.7 / 6.9 / 22.4 → 62.6 / 56.1 / 31.0 / 33.8 / 7.0 / 22.2 |
| OneHand_ComboA1 | Club | 19.9 / 8.5 / 1.7 / 1.8 / 0.8 / 2.2 → 18.1 / 7.8 / 1.6 / 1.6 / 0.8 / 2.2 | 71.1 / 47.0 / 23.1 / 29.9 / 7.1 / 21.2 → 70.6 / 46.1 / 23.2 / 30.0 / 7.2 / 21.1 |
| OneHand_ComboA2 | Blade | 62.7 / 56.4 / 31.0 / 33.8 / 7.0 / 22.3 → 62.6 / 56.1 / 31.0 / 33.8 / 7.0 / 22.2 | 81.4 / 61.9 / 4.3 / 42.5 / 2.5 / 17.8 → 88.5 / 95.6 / 6.6 / 57.0 / 4.5 / 25.5 |
| OneHand_ComboA2 | Club | 70.7 / 46.3 / 23.2 / 30.0 / 7.2 / 21.1 → 70.6 / 46.1 / 23.2 / 30.0 / 7.2 / 21.1 | 96.1 / 94.0 / 10.6 / 39.6 / 2.3 / 20.4 → 103.4 / 113.1 / 12.4 / 53.8 / 4.4 / 27.3 |
| OneHand_ComboA3 | Blade | 81.4 / 61.9 / 4.3 / 42.5 / 2.5 / 17.8 → 88.5 / 95.6 / 6.6 / 57.0 / 4.5 / 25.5 | 28.5 / 42.7 / 13.1 / 24.5 / 1.1 / 18.4 → 21.0 / 39.0 / 6.9 / 9.0 / 1.2 / 12.2 |
| OneHand_ComboA3 | Club | 96.1 / 94.0 / 10.6 / 39.6 / 2.3 / 20.4 → 103.4 / 113.1 / 12.4 / 53.8 / 4.4 / 27.3 | 15.1 / 11.7 / 16.1 / 22.3 / 0.9 / 15.5 → 6.7 / 6.6 / 5.6 / 6.2 / 1.3 / 9.9 |
| OneHand_ComboB1 | Blade | 33.9 / 21.5 / 4.8 / 50.5 / 0.8 / 9.9 → 33.9 / 21.5 / 4.7 / 47.1 / 0.8 / 9.9 | 91.7 / 84.8 / 20.2 / 37.5 / 7.0 / 40.2 → 91.7 / 84.8 / 20.8 / 37.5 / 7.0 / 40.2 |
| OneHand_ComboB1 | Club | 43.5 / 47.0 / 8.5 / 49.5 / 1.0 / 12.1 → 43.5 / 47.0 / 9.1 / 46.0 / 1.0 / 12.1 | 97.0 / 81.0 / 17.5 / 33.4 / 7.1 / 39.0 → 97.0 / 81.0 / 17.0 / 33.4 / 7.1 / 39.0 |
| OneHand_ComboB2 | Blade | 91.7 / 84.8 / 20.2 / 37.5 / 7.0 / 40.2 → 91.7 / 84.8 / 20.8 / 37.5 / 7.0 / 40.2 | 102.4 / 73.4 / 157.7 / 83.1 / 43.2 / 46.0 → 104.2 / 73.5 / 150.4 / 90.9 / 44.0 / 46.6 |
| OneHand_ComboB2 | Club | 97.0 / 81.0 / 17.5 / 33.4 / 7.1 / 39.0 → 97.0 / 81.0 / 17.0 / 33.4 / 7.1 / 39.0 | 114.0 / 102.8 / 151.3 / 80.3 / 43.0 / 47.7 → 115.4 / 102.5 / 142.9 / 87.9 / 43.8 / 48.2 |
| OneHand_ComboB3 | Blade | 102.6 / 73.4 / 156.9 / 83.8 / 43.3 / 46.1 → 104.2 / 73.5 / 150.4 / 90.9 / 44.0 / 46.6 | 12.5 / 9.3 / 4.9 / 10.0 / 4.4 / 8.2 → 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 |
| OneHand_ComboB3 | Club | 114.1 / 102.8 / 150.4 / 81.0 / 43.1 / 47.8 → 115.4 / 102.5 / 142.9 / 87.9 / 43.8 / 48.2 | 6.7 / 39.4 / 7.7 / 8.3 / 4.2 / 9.8 → 15.0 / 33.0 / 10.9 / 4.2 / 0.2 / 3.0 |
| OneHand_HeavyDiagonal | Blade | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 |
| OneHand_HeavyDiagonal | Club | 15.0 / 33.0 / 10.9 / 4.2 / 0.2 / 3.0 | 15.0 / 33.0 / 10.9 / 4.2 / 0.2 / 3.0 |
| Pila_Throw | Blade | 22.0 / 23.8 / 27.0 / 30.2 / 5.4 / 7.1 → 24.1 / 23.4 / 28.0 / 31.0 / 5.5 / 6.6 | 83.8 / 72.7 / 12.6 / 9.0 / 1.4 / 38.0 → 83.3 / 71.7 / 12.7 / 8.5 / 1.5 / 36.9 |
| Pila_Draw | Blade | 24.6 / 51.6 / 34.5 / 35.6 / 11.4 / 16.9 | 15.0 / 33.0 / 10.9 / 4.2 / 0.2 / 3.0 |
| Lunge_TwoHandBlunt | Two | 10.5 / 7.9 / 5.1 / 6.3 / 0.1 / 16.1 → 77.4 / 78.6 / 9.8 / 3.6 / 4.5 / 33.0 | 10.0 / 7.0 / 5.3 / 6.4 / 1.2 / 15.8 → 61.7 / 17.9 / 17.1 / 19.7 / 9.0 / 13.6 |
| Lunge_TwoHandSharp | Two | 19.1 / 23.2 / 19.7 / 23.5 / 0.1 / 11.2 | 4.4 / 7.4 / 5.1 / 3.1 / 1.4 / 1.8 |
| Lunge_OneHandBlunt | Blade | 48.1 / 59.5 / 41.2 / 37.7 / 1.1 / 11.2 → 46.6 / 64.9 / 28.9 / 20.4 / 4.7 / 21.2 | 48.2 / 59.7 / 41.2 / 35.4 / 0.1 / 11.0 → 15.0 / 33.0 / 10.9 / 4.2 / 0.2 / 3.0 |
| Lunge_OneHandBlunt | Club | 40.1 / 37.3 / 30.6 / 33.6 / 1.0 / 11.6 → 48.7 / 82.3 / 20.4 / 17.9 / 4.6 / 23.8 | 40.1 / 37.2 / 30.7 / 31.4 / 0.1 / 11.4 → 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 |
| Lunge_OneHandSharp | Blade | 21.1 / 75.2 / 79.9 / 66.9 / 0.2 / 5.6 → 69.0 / 51.9 / 11.5 / 62.6 / 5.0 / 31.3 | 27.4 / 33.8 / 14.8 / 1.9 / 4.3 / 21.5 → 5.6 / 5.8 / 6.3 / 5.7 / 0.0 / 2.1 |
| Lunge_OneHandSharp | Club | 35.3 / 59.0 / 70.2 / 64.2 / 0.4 / 6.7 → 62.1 / 32.6 / 2.9 / 60.5 / 4.8 / 28.4 | 13.6 / 18.9 / 3.9 / 4.6 / 4.4 / 21.1 → 11.2 / 28.2 / 8.0 / 1.9 / 0.2 / 1.7 |
| Lunge_DualWield | Blade | 21.1 / 75.2 / 79.9 / 66.9 / 0.2 / 5.6 → 46.6 / 64.9 / 28.9 / 20.4 / 4.7 / 21.2 | 27.4 / 33.8 / 14.8 / 1.9 / 4.3 / 21.5 → 15.0 / 33.0 / 10.9 / 4.2 / 0.2 / 3.0 |
| Lunge_DualWield | Club | 35.3 / 59.0 / 70.2 / 64.2 / 0.4 / 6.7 → 48.7 / 82.3 / 20.4 / 17.9 / 4.6 / 23.8 | 13.6 / 18.9 / 3.9 / 4.6 / 4.4 / 21.1 → 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 |
| Dual_Combo1 | Blade | 48.1 / 50.9 / 41.2 / 37.7 / 1.1 / 11.2 → 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 55.8 / 82.3 / 41.2 / 37.7 / 3.7 / 11.1 → 98.5 / 93.2 / 46.0 / 69.4 / 2.8 / 32.7 |
| Dual_Combo1 | Club | 40.1 / 28.0 / 30.6 / 33.6 / 1.0 / 11.6 → 15.0 / 33.0 / 10.9 / 4.2 / 0.2 / 3.0 | 54.8 / 76.0 / 30.7 / 33.5 / 3.9 / 10.4 → 101.2 / 88.3 / 37.1 / 66.3 / 2.9 / 32.0 |
| Dual_Combo2 | Blade | 55.8 / 82.4 / 41.2 / 37.7 / 3.5 / 11.0 → 98.5 / 93.2 / 46.0 / 69.4 / 2.8 / 32.7 | 46.6 / 52.4 / 41.2 / 37.7 / 4.8 / 12.8 → 21.5 / 39.5 / 66.5 / 83.1 / 3.5 / 10.9 |
| Dual_Combo2 | Club | 54.9 / 76.2 / 30.7 / 33.5 / 3.7 / 10.3 → 101.2 / 88.3 / 37.1 / 66.3 / 2.9 / 32.0 | 46.6 / 46.5 / 30.7 / 33.5 / 5.0 / 13.8 → 32.3 / 62.2 / 55.6 / 80.1 / 3.7 / 10.0 |
| Dual_Combo3 | Blade | 46.7 / 52.7 / 41.2 / 37.7 / 4.7 / 12.8 → 21.5 / 39.5 / 66.5 / 83.1 / 3.5 / 10.9 | 48.1 / 50.9 / 41.2 / 37.7 / 0.9 / 11.2 → 15.0 / 33.0 / 10.9 / 4.2 / 0.2 / 3.0 |
| Dual_Combo3 | Club | 46.8 / 46.9 / 30.7 / 33.5 / 4.8 / 13.8 → 32.3 / 62.2 / 55.6 / 80.1 / 3.7 / 10.0 | 40.1 / 27.9 / 30.6 / 33.6 / 0.7 / 11.6 → 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 |

