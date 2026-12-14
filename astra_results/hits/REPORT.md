# Area C · Reactions, recovery and footwork

**2026-12-14 · astra-hits · starting at 9632afcdc69cf221463fec5f55d84a00d2c9b9fd**

Light hits now bend the upper body while a swing plays on. An unbroken heavy hit uses a bigger reaction above the push. A poise or guard break takes a single full-body step. Normal impact no longer pauses both fighters. The blade hold and execution remain deliberate exceptions. The largest extra translation removed from a full-body stagger was 1.2 m for a regular heavy hit.

**Delivery.** The checkout's Git metadata is read-only. Git rejected creation of .git/index.lock. All changes are in tracked files here, so the job's diff from the starting commit contains the complete change. The same changes are committed on the astra-hits branch of a separate local Git repository in this output folder. [Local commit bundle](astra-hits.bundle) · [Patch from the start](astra-hits.patch) · [Preview index](review.png). No push, update or Unreal launch.

**Verification.** MSVC Release with CMake and Ninja, four jobs. [Focused run](focused.log) passed 116 cases and 30,091 assertions. [Full CTest run](full.log) passed all 42 targets in 911.71 s. The [unit log](evidence/LastTest.log) records 2,048 passed, 2 skipped and 1,275,097 successful assertions. [Definition checker](defs.log) checked 2,406 definitions with zero problems. No new asset or build step, no new saved fields or RNG calls. Unreal compilation, GPU smokes, actual world-space foot speeds and PopGuard scores remain **unverified**. The brief reserves them for a later PC run.

## What was measured

- Headless Blender 5.3 with four threads sampled the prepared Mixamo FBX armatures at 30 Hz. These clips are already on the shared skeleton. Ground axes are minus Y forward and minus X right. The 1.1633 scale reproduces all four pre-existing commandlet fall paths within 0.01 cm. For the six swing-only clips measured separately, raw scale differs slightly. Their original paths now have zero weight during an idle flinch.
- **Path error** is the maximum planar hips difference against the sim samples, in cm. **Pose** is RMS distance in cm of head, hands and ankles relative to hips at entry and exit against the one-hand standing idle. It measures the source pose, before montage blending and arm retention. A fall should end far from standing. No side-specific Game Animation Sample FBX was supplied, so those four use the numerical root data only.
- **Toe speed** is median horizontal cm/s over adjacent frames with toe below 3.5 cm, ankle below 11 cm and toe height changing by less than 0.5 cm. Stagger before includes a 60 cm nine-step shove. Rear hits push forwards. Side staggers model a frontal sweeping hit. Other upper-body rows show *source* foot quality only, since the runtime replaces the legs. This is a planting proxy, not a runtime slide score.
- [Measurements](metrics.json) · [Original samples](old-metrics.json). Sheets use Workbench renders of joint positions with gold hands and feet. They illustrate the paths or layers on a fixed camera, without the engine's retargeting, IK, settle, full pose blending or collisions. Upper-body examples use measured proxy legs or a stationary stance. The four get-up sheets plot the actual stored paths. Measurements below separate simulation results from illustrations.

## Clip review

All names except Small are prefixed Motion_ in the definitions. Small denotes the additional ProMagicStandingReactSmallFrom clips in PawnActor. Each linked name opens the before/after sheet.

| Clip | Verdict and change | Path error before → after, cm | Source pose in/out, cm | Toe speed before → after, cm/s |
|---|---|---:|---:|---:|
| [StaggerBack](StaggerBack.jpg) | Fixed · single step (-0.94, -0.07) m forward/right | 0.01 → 0.01 | 19.6/18.8 | 13.8 → 9.2 |
| [StaggerForward](StaggerForward.jpg) | Fixed · single step (+1.22, +0.03) m forward/right | 0.01 → 0.01 | 17.6/25.3 | 24.2 → 9.8 |
| [StaggerLeft](StaggerLeft.jpg) | Fixed · single step (-0.12, -0.90) m forward/right | 2.93 → 0.01 | 18.6/20.5 → 19.3/20.5 | 19.8 → 7.2 |
| [StaggerRight](StaggerRight.jpg) | Fixed · single step (-0.06, +0.99) m forward/right | 1.66 → 0.01 | 21.7/13.5 → 23.6/13.5 | 12.1 → 7.1 |
| [FlinchBack](FlinchBack.jpg) | Fixed · 0.30 s directional accent, no takeover during attacks | 0.01 → 0.01 | 19.6/26.8 | 8.2 → 8.2 |
| [FlinchForward](FlinchForward.jpg) | Fixed · 0.30 s directional accent, no takeover during attacks | 0.01 → 0.01 | 17.6/44.2 | 6.2 → 6.2 |
| [FlinchLeft](FlinchLeft.jpg) | Fixed · 0.30 s directional accent, no takeover during attacks | 2.93 → 0.01 | 18.6/35.8 → 19.3/36.3 | 6.9 → 7.8 |
| [FlinchRight](FlinchRight.jpg) | Fixed · 0.30 s directional accent, no takeover during attacks | 1.63 → 0.00 | 21.7/31.6 → 23.6/30.7 | 20.2 → 18.0 |
| KnockdownBack | Fine · 2.5 s fall, 0.88 m to lying | 0.01 → 0.01 | 29.2/113.3 | 2.6 → 2.6 |
| KnockdownForward | Fine · 2.5 s fall, 1.20 m to lying | 0.01 → 0.01 | 26.9/98.5 | 7.7 → 7.7 |
| KnockdownLeft | Fine · 2.2 s fall, 0.97 m to lying | 0.01 → 0.01 | 31.6/99.2 | 5.1 → 5.1 |
| KnockdownRight | Fine · 2.4 s fall, 1.20 m to lying | 0.01 → 0.01 | 33.7/86.8 | 4.9 → 4.9 |
| GetUp | Fine as fallback · 5.6 s played over 4.2 s | 0.01 → 0.01 | 84.4/32.3 | 2.2 → 2.2 |
| [Executed](Executed.jpg) | Fixed · maximum 70 cm pull walked, then dazed stance | 0.01 → 0.01 | 29.3/29.3 | 1.2 source, see pull below |
| [FlinchForehand](FlinchForehand.jpg) | Fixed · 0.95 → 0.40 s, 14.7 → 0 cm extra travel | 0.99 → unused | 0.0/2.8 | 2.0 → 2.0 |
| [FlinchBackhand](FlinchBackhand.jpg) | Fixed · 1.10 → 0.40 s, 8.4 → 0 cm extra travel | 0.57 → unused | 0.0/9.3 | 3.9 → 3.9 |
| [FlinchOverhead](FlinchOverhead.jpg) | Fixed · 1.15 → 0.40 s, 24.8 → 0 cm extra travel | 1.66 → unused | 32.1/31.9 | 2.1 → 2.1 |
| [FlinchRising](FlinchRising.jpg) | Fixed · 1.10 → 0.40 s, 9.7 → 0 cm extra travel | 0.65 → unused | 32.1/30.5 | 2.3 → 2.3 |
| [FlinchThrust](FlinchThrust.jpg) | Fixed · 1.25 → 0.40 s, 10.4 → 0 cm extra travel | 0.69 → unused | 0.0/8.4 | 2.1 → 2.1 |
| [FlinchLow](FlinchLow.jpg) | Fixed · 1.20 → 0.40 s, 13.4 → 0 cm extra travel | 0.89 → unused | 28.4/25.4 | 4.0 → 4.0 |
| [SmallFront](SmallFront.jpg) | Fixed · release begins at 0.25 s instead of 0.70 s | cosmetic only | 17.6/18.2 | 1.3 → 1.3 |
| [SmallBack](SmallBack.jpg) | Fixed · release begins at 0.25 s instead of 0.70 s | cosmetic only | 17.6/18.8 | 2.9 → 2.9 |
| [SmallRight](SmallRight.jpg) | Fixed · release begins at 0.25 s instead of 0.70 s | cosmetic only | 17.6/18.3 | 0.9 → 0.9 |
| [SmallLeft](SmallLeft.jpg) | Fixed · release begins at 0.25 s instead of 0.70 s | cosmetic only | 17.6/16.9 | 1.9 → 1.9 |
| [GetUpBack](GetUpBack.jpg) | Fixed · lock side at entry, match remaining travel | 18.1 → 0 model | UE only | UE only |
| [GetUpFront](GetUpFront.jpg) | Fixed · lock side at entry, match remaining travel | 22.5 → 0 model | UE only | UE only |
| [GetUpLeft](GetUpLeft.jpg) | Fixed · lock side at entry, match remaining travel | 15.9 → 0 model | UE only | UE only |
| [GetUpRight](GetUpRight.jpg) | Fixed · lock side at entry, match remaining travel | 11.7 → 0 model | UE only | UE only |

Side staggers and side bullet flinches had a half-frame error. The commandlet rounded the trim to sample 2 while playback started at 1.5. The windows now start at 0.066667 s. The same source samples still match, so no root rewrite is necessary. The last four rows compare remaining root displacement over the final 30% of a generic wake versus the selected 3 s get-up, on flat ground at full weight. They compare paths, not measured foot motion. The side decision previously expired after three seconds during a 4.2 s rise. It now persists, and the relative offset eases in during 40–70% of the rise and ends at zero.

## Reaction and movement inventory

| Path | Verdict | Evidence and behaviour |
|---|---|---|
| Melee hit → soulsPoise → FightSubsystem → KickZone and PlayHitReaction | Fixed | [Mid-swing trade](Trade.jpg). Previously replaced an unarmoured swing and cleared its queue. Tests now preserve the same attack ID, queued press and 3 steps of clip time on both fighters. Idle guard stun stays 12 steps. A 2-step hit uses the [larger stagger](Strong.jpg) with walking legs. |
| Armour and guard → sparks and recoil | Fixed | Victim and attacker hit-stop 40 ms on deflection, 80 ms on block, 50–120 ms on a hit → 0. Guard timings and five-step blocked delay stay. The shield test measured 0.594 m of push. |
| Poise and hyper armour | Fixed | Light/strong still cost 20/30 stamina and take 2/6 poise. A break still opens a 60-step riposte window. A protected wind-up takes half poise. At zero it finishes rather than breaking that swing. Next unprotected hit can break it. Tests exercise the 0.5-poise case, guard gate, dodge and attack after recovery. |
| Projectiles, bows, pila, guns → Combat::jolt or stopping power → directional flinch | Fixed | The 0.3 s clip still moves an idle body 0.36–0.45 m. During an attack the slowdown and zone reaction remain but no competing montage starts. The hit lean now rotates the waist instead of the whole mesh, up to 14° normally and 5.6° during a timed attack. Local arm guard remains active. |
| Blast and hard fall → knockdown → rise | Fine with recovery fix | Four directional falls, blast travel scaled up to 4×, prone hold until the fall and down timer end. Actual incapacitation uses crawl or ragdoll. Parkour decides landing versus knockdown. A wake uses the measured lying side. Full-body collision losses stay lost. |
| Attack advance and pursuit | Fixed | [90 cm alignment example](Advance.jpg). Gladius no-target light 0.993 m and heavy 1.200 m. With a target the heavy followed 1.148 m. Unmodified distances, added travel now drives gait. Recoil no longer counts as a fleeing target in the stagger and flinch paths. |
| Shove and thrust drag | Fixed | Sim light 0.594 m, heavy 1.168 m, close thrust 0.827 m, far thrust plus stagger 2.155 m. A surviving swing is protected from a delayed stumble. Only one full stagger root applies on a break. |
| Impale | Fixed | [Fixed hips](Impale.jpg). Victim previously moved about 6.6 cm even on the blade. Hit step 14, stagger 26, exactly 12 steps apart. Loaded mid-hold, same hash, stationary victim then stagger. No save version change. |
| Execution pulls | Fixed | Attacker up to +0.8/−0.6 m, target up to 0.7 m. Walk during alignment, whole body at the finish. Execution freeze remains 192 ms. |
| Fight and shield separation | Fixed | [Fight](Separation.jpg) and [shield](Shield.jpg) room remain 0.9/0.8 m. At equal share, 2.5/3 cm per step, doubled when only one gives ground. Previously direct position edits could show zero gait speed. Exact coincidence now separates using facing rather than treating the gap as 1 m. |
| Sweep into wall or body | Fixed | Sweep pieces ≤5 cm. Animation now measures the distance drawn, including secondary shoves and stops. Sim velocity remains unchanged because shot prediction reads it. |
| [Work](Work.jpg), hands-on tasks, chair, AI bed | Fixed for moving work, ordinary approach fine | Path walking brakes within 0.25 m or finishes in the goal cell. No new snap onto a work spot or chair. Hands-on work checks reach, no forced walk. A push or motion clip now yields the work loop to the legs without stopping a replacement attack. |
| [Hands-on sleep](Bed.jpg) | Fixed visually | Preserve the immediate sim reservation and night skip. If visible, show the final approach at 1.8 m/s. For a 1 m gap that is 0.56 s instead of one sim update. |
| Carry and drop | Fine | 1.4 s stationary lift, 1.1 s lay, 1.8 m pickup reach. Carrier walks at 0.6 pace. Carried downed body follows the carrier with feet off the ground. A drop into a bed moves the patient, not the worker. |
| Turning, locking on and backing up | Fine for existing turn, fixed travel matching | Existing 30° idle step with 5 cm lift and high-rate pivot retained. Plain pushes now keep facing. The walk uses planar speed in any direction and skips stale waypoints during forced travel. |
| DrawnHit and body clearance | Fine | DrawnHit traces capsules, never changes position. No changes to arm clearance, held assets, attack clip sources, settle or pop thresholds. |

### Weapon coverage

| Family | Verdict | Measured or inspected |
|---|---|---|
| Fists | Fixed | Jab root 0 m at contact, walking legs take the short-clip lunge. Chase test 7 blows, 0 stops. |
| Knife, one-hand sword/axe, club/mace | Fixed | Shared OneHand advance 0.9 m for light, 1.2 m for heavy. Gladius and club chase each landed 7 blows, 0 stops. |
| Longsword and two-hand sharp | Fixed | 1.2 m string step. Longsword chase 8 blows, 0 stops. |
| Two-hand blunt, warhammer and zeushammer | Fixed | Shared reactions and 1.2 m heavy. Sledge clip has 0.50 m net travel. Stagger follows the mapped swing. |
| Spear, ikwa and thrust styles | Fixed | Straight thrust 0.16 m at contact versus 2.2 m nominal lunge. Steps carry the gap. Spear chase 6 blows, 0 stops. Airborne lunges keep the leap. |
| Dual wield | Fixed in shared path | 0.72 m string step, off by default. No toggle change. |
| Shield | Fixed | 0.594 m blocked push in the test. Guard break uses one root. |
| Pila, bows, firearms | Fixed in shared path | Projectile reaction, including head and armour, follows incoming direction. No throw, aim or hold modifications. |
| Animals and large bodies | Fine | Human clips remain restricted to people. Push limit stays 1.6 body size. Elephant test gap 1.174 m. |

## Slide estimates

These are **controlled motion studies**. Frozen feet translate at actor speed. The rightmost column uses the measured ProLongbow walk as a distance-sampled proxy, without IK. Real UE cycles, blends and terrain differ. Values are not claims about measured UE frames. The proxy exposes residual slip, particularly if a heavy push is drawn with a walk. The live gait changes to a run at 2.6 m/s during forced travel.

| Situation | Distance / duration | Frozen feet cm/s, mean | Stepping proxy cm/s, median |
|---|---|---:|---:|
| Light shove | 0.60 m / 0.30 s | 200 | 18.7 |
| Heavy shove | 1.20 m / 0.30 s | 400 | 60.0 |
| Blocked push | 0.60 m / 0.30 s eased | 200 | 23.8 |
| Close thrust | 0.83 m / 0.30 s | 277 | 37.8 |
| Long drag example | 1.46 m / 0.40 s | 365 | 51.9 |
| Ground advance | 0.90 m / 0.67 s | 134 | 17.2 |
| Fight / shield | 0.025 / 0.030 m each step | 75 / 90 | 10.4 / 13.3 |
| AI backpedal / defensive backstep | 0.80 m / 15 steps, 1.30 m / 8 steps | 160 / 488 | 23.3 / 46.0 |
| Alignment / execution pull | 0.50 / 0.70 m in 0.40 s | 125 / 175 | 25.4 / 17.4 |
| Hands-on bed | 1 m / 0.56 s | 180 | 19.7 |

At a constant 1.8 m/s, a control at rate 1 compared with distance matching gave [forward](WalkForward.jpg) 57.1 → 21.0 cm/s at 1.74×, [back](WalkBack.jpg) 101.9 → 23.2 at 2.13×, [left](WalkLeft.jpg) 43.3 → 23.1 at 1.35× and [right](WalkRight.jpg) 28.8 → 16.3 at 1.26×. Previously the engine used predicted rates and could keep an old result for 0.15 s. New repeating stride range 0.25–2.5×, response time 0.08 s or 0.035 s on forced steps. Starts and stops retain the search rate.

## Changed files and review

| Files | Purpose |
|---|---|
| assets/motion_clips.json, data/defs/MotionClips/MotionClips.json | Keep the four side trims aligned in both the generating list and the live defs. |
| ColonySim/Private/Combat.cpp | Preserve an attack when a projectile causes a short stagger. |
| ColonySim/Private/Souls.cpp | Separate partial reaction, walking push and full stagger. Protect active swings, chase timing, critical holds and the two-step recoil. Walk alignment corrections, running carries, short thrusts and drags. |
| ColonySim/Private/Save.cpp | Accept a deliberate stopped clock only with a clip and a valid restart condition. |
| Tests/SoulsTests.cpp | Save and reload a motionless impale, then verify release. |
| Tests/TwoHandStringTests.cpp | Check queue, clocks, poise, real root, flinch duration and guard, dodge and attack availability. |
| Rim3D/FightSubsystem.cpp | Check the current sim attack and the displayed clip before allocating a cosmetic flinch. |
| Rim3D/WeaponDrawSubsystem.cpp | Remove the shared animation freeze from ordinary impacts. |
| Rim3D/PawnActor.cpp, PawnActor.h | Derive actual travel, handle stationary work, bed approach, facing and montage handovers. Match an alternate rise to the body's endpoint. Pass mesh-space lean into the hit layer. |
| Rim3D/PawnAnimInstance.cpp, PawnAnimInstance.h | Apply partial chest motion and additive recoil over the pose. Match rolling stride rate to measured speed and body scale, including forced travel. |
| Rim3D/SmokeTest.cpp, SmokeTest.h | Per-pawn slide and pop measurements shared by six PC tests. |
| Rim3D/SmokeTestHurt.cpp | Include the spine lean in the six-zone kick test. |
| Rim3D/SmokeTestMotion.cpp | Exercise all four stagger and fall directions, both leg paths and the wake side. |
| Rim3D/SmokeTestMelee.cpp | Reject ordinary hit-stop. Let the single landed blow play to the end on camera before chaining. |
| docs/design/body-motion.md, fights.md, gait.md, melee-draw.md, smoke-tests.md, souls-combat.md, STATUS.md | Record the revised behaviour, steps and checks. |

### Self-critique

- A second pass found the commandlet's half-frame rounding, the expired ragdoll-side timer, zero-rate save rejection, stale work slot stops, same-clip slot changes bypassing blend-in, the target's recoil being read as flight, a negative separation correction at exact overlap and the need to include body height in stride speed. Corrected each. The settle node and universal pop budget are unchanged.
- Checked for MSVC warnings, duplicate unity names, API signatures against installed UE 5.8 headers, clip references, net movement, save layout, player steering ownership and deterministic replay. First build caught three ignored nodiscard returns in test fixtures. First focused run used a victim who could no longer act. The replacement uses a gladius and checks that the target is still able before asserting the new attack. Existing combat thresholds and RNG are unchanged.
- All 25 changed files are tracked in the starting repository. The six local commits in the branch bundle are bd5cf4e59, ec771a9f6, b6f1cff25, 7890e170f, d05860723 and b8e20a8f4. Verified the bundle against the original checkout, checked whitespace, reverse-checked the patch against the working tree and compared SHA-256 of both diffs. They match byte for byte. No branch or index in the original checkout was changed.
- The [first full run](first-run.log) exposed an aiming regression in a 2 m revolver fight, 2/3 defending wins. Allowing the bullet recoil during a backstep alone still gave 2/3. Restoring the gameplay velocity while keeping travel measurement in the actor gave 3/3 in that case and all 18 defending wins across the original six groups. No changes to CloseFightTests.
- The broadest change is walking under extra attack travel. The upper slot limits twist. Check the deep sledge slam, long spin, two-handed string transitions and shield contacts visually. A sharp shove and the change from walking to running remain the hardest cases. A short lunge may end before the feet complete a cycle. A low, passing toe can be misidentified as planted. Review the named foot, speed, time and frame before changing a threshold. The source flinch to the left shows a slightly higher raw toe estimate after trim alignment, but that clip supplies no runtime legs.
- The bed walk is visual only, so reservation and night skipping still start immediately. Leaps preserve their own legs in the air. A blocked root can still lose distance against geometry. AI carry and prone ragdolls remain physics or attachment cases. Full game assets, nonlinear retargeting, occlusion, variable frame rates and live controller handovers need the PC checks below.

## PC acceptance pass

Run through the normal PC queue when the GPU is available, with the merged game and current content. The test names are arguments to tools/smoke.ps1 -Test. Run complete phases in order.

1. **hurt** — wobble each zone, settle, limp, patch and crawl. A torso hit should bend at the belt while the standing feet stay put. Watch for an arm crossing the chest.
2. **fights** and **gunrange** — fire_at_pawn, head shots and bursts while moving. Check that the struck side recoils, the gun stays in hand, and small repeated shots never restart the stance. A lethal hit should give way to the correct downed or ragdoll path.
3. **melee** — swing_windup, swing_blow, swing_follow and swing_flow. Only the test pauses the picture. Compare followShownSeconds with followExpectedSeconds. Allow one sim step and one 50 ms render frame at clip rate plus 0.02 s. Check for any mid-recovery freeze over 80 ms, rewind over 20 ms, missing follow-through, missed next press or lost guard.
4. **duel** — watch both fighters, then run the recorded clip and lunge variants. Check a block, active heavy trade, two-step hit, break from each side, long drag into recovery, execution pull, 12-step blade hold, roll and return to guard. Try backpedalling and strafing into a wall. Confirm a pushed target does not cut the attacker's chase.
5. **motion** and **jump** — upper-body back and left stumbles, full right and forward stumbles, all four knockdowns, wake from each lying side and a hard landing. No early switch to standing at 3 s. Check feet and hips at the transition onto the last planted step.
6. **handson** — mine, chop, pick up, deliver and build. In play also watch an AI worker arrive at a chair and bed, a direct bed approach, a carry lift and drop, and a worker pushed off a spot. Test slow turns and a quick lock-on reversal.
7. For each measured phase inspect reactionFrames, plantedSamples, plantedPeakCmPerSec, fastPlantDriftCm, reactionPopShare and the existing popWorstShare. No pop share may exceed 1. The existing limit is 8 cm + 2500 × frame seconds². A single foot drifting more than 7 cm at over 45 cm/s during a low 0.10–0.20 s contact fails. Wobble, fire_at_pawn and swing_follow also fail with no measurable plant. Pauses, ragdolls, teleports and frames over 50 ms break the history.

