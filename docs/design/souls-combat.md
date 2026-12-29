# Elden Ring style melee (souls combat)

sneed, 2026-11-27: "capture elden ring combat to a T", starting with a one-handed sword and shield. Stamina, light and
heavy attacks, combos, attacks that carry you in, jumping attacks, guard, staggers and knockdowns from poise, a poise
guard (hyperarmour), all built for every creature, not only people. Damage numbers and hidden stats come later.

Numbers: `data/defs/Rules/SoulsRules.json`. Code: `Souls.h`, `Souls.cpp` (in `MeleeSystem`), hooks in `Melee.cpp`,
`Combat.cpp` (roll and guard gates), `Fighters.cpp` (AI). Tests: `Tests/SoulsTests.cpp`.

## Melee motion pass (2026-12-14)

This replaces the earlier descriptions of keyed lunges, strings and heavies below. Every attack now comes from
motion capture. The `melee-clips` art step reads the prepared takes and the shared rig, then imports the changed
versions under Mixamo/Melee. The attack names in saves and the moveset lists stay the same.

- The one-hand heavy uses the sword-and-shield diagonal and the two-hand heavy uses the great sword diagonal.
  The dual heavy mirrors the striking arm so both hands close together. All three hit at 0.5 seconds before pace modifiers.
  The zeushammer steps in with the great sword wind-up and finishes with the landing of the axe overhead.
- Dual light blows share one take. A right cut flows into its mirror, then into a double overhead. The mirror lines
  up on the planted left ankle. Blending the last join relative to the chest keeps the elbows outside the ribs.
  Dual wield remains off in normal play.
- The wheel thrust uses a low sword-and-shield lunge for one-handed blades, a great sword leap for two-handed
  blades and the retimed axe leap for blunt weapons and dual wield. The hammer's ground contact comes two frames
  after the passing blow. The spear and the impale use the available bayonet take, which drives both hands ahead
  and draws them back. The former standing spear file was missing. Fists keep the planted lead jab.
- On the rig the low knife stab swung high to the side. It now cuts from a crouch. The kneeling finisher keeps
  its own take and separate target alignment. The pila release is on the forward pass above the shoulder.

The paths are the pelvis sampled every 1/30 second, forward and right from the first frame of **each** window.
The prepared rig needs a factor of 1.1633 to match the commandlet's metre paths. A foot passing low over the
floor gets a small lift from two-bone IK when the opposite foot is supporting the body. The hips, hands and
impact time stay put. `assets/motion_clips.json` records the contact in the **source** timeline and
`MotionClips.json` records it relative to the cut.

An added step or a ground correction keeps the clip's whole body, on planted feet that step (2026-12-24,
`melee-feet.md`; it was walking legs under the attack). A running carry still runs. The sim still owns the feet. A blocked step cannot turn into player movement. On a light string the
next clip starts advancing on the tick that started it, before the new countdown. Include that tick when fitting
contact, then fit the remaining frames to the recovery steps. Extra wind-up for a crossfade used to slow the
recovery too, leaving part of the swing unplayed. A save during a held impale or charge can restore the paused
clip if the melee state has a valid way to resume it. No new saved fields.

## The switch

`SoulsRules.enabled` false turns all of it off: melee is exactly what it was before (the parry, jolts, auto-repeat
swings), the stamina bar goes, and the old tests run as before. Only pawns whose weapon (or race) has a **moveset** fight
the new way; everyone else keeps the old swing, and blows at a downed, lying or dead body keep the old low blows and
finishers.

## Stamina (every pawn)

A 100 bar (`Stamina` component, added on first use, removed when full again).

| Action | Cost |
| --- | --- |
| Light attack | 10 |
| Heavy attack | 20 |
| Charged, running, jump, counter | the kind's `stamina` |
| A hit taken on the guard | half the attack's cost (`blockShare`) |
| Roll | 30 |
| Bare fists / animals | 5 / 10 when no kind applies |

It refills over 2 s (`regenSeconds`) from empty, starting the moment you stop using it. A raised guard stops the refill
(sneed: "for now"). At 0 you can't attack; a hit on the guard that it can't pay for **breaks the guard**: the guard drops
and you stand stunned for `guardBreakSteps`. Only the player's bar is shown, green under a red health bar, top left.

## Attacks

Each press is one attack (no auto repeat). Kinds: Light (a click), Heavy (hold the attack button past
`Melee.HeavyHoldSeconds`, 0.22 s; sneed 2026-11-27, Shift + click is gone; its own clips, a big slash then an overhead blow),
Charged (keep holding the heavy:
the windup pauses at `chargeShare` until let go or `maxChargeSteps`; held `minChargeSteps` or more it is Charged),
Running (attack while sprinting), RunningHeavy, Jump and JumpHeavy (attack in the air: the jump gives way to the
attack's clip), Roll (attack within `rollAttackSteps` of a roll ending), GuardCounter (a heavy press within
`counterSteps` of blocking a hit).

- **Whole-body clips** from the moveset (`movesets.<key>.clips.<Kind>`, a list: the combo plays them in turn). The clip
  is timed so the blow lands at the clip's `hitSeconds`; its feet go where the clip takes them, so you don't walk freely
  while attacking (the slow-down sneed asked for).
- **Focus point**: the attacker turns with its target through the windup and is carried in (or back, `warpBack`) so
  that at the blow it stands at reach minus `idealInset`: the blade goes through the middle of the enemy instead of a
  free swing in its direction. The carry is at most the kind's `maxWarp` metres. The player swings at the locked-on
  enemy first, else the one in view; with nobody in reach the swing goes straight ahead at nothing.
- **Combos**: a press during an attack is kept (input buffer) and plays when the chain opens (`chainShare` into the
  recovery, 0.15 since sneed 2026-11-28: quick follow-ups); after `comboResetSteps` of no attack the combo starts over.
- **The opening** (sneed 2026-11-28: "fast attacks and quick follow ups, but a slight delay after you stop attacking that
  gives an opening"): when the recovery runs out with no next blow pressed, or a step walks out of it, the attacker is
  still committed for `openingSteps` (10, a third of a second): no attack, roll or guard. A press then is kept and plays
  when it is over. The fighter AI reads a foe in its opening as open (it attacks, and charges heavies).
- **Cancel**: past `cancelShare` (0.75) of the recovery a roll, a step or the guard ends the attack.
- **Smooth moves** (sneed 2026-11-28: "some attacks still jar and move weird, like the strong attack and the leap
  attack"): the clips were looked at frame by frame (Blender, the hips' path). The old second heavy began mid-air in a
  leap (a standing body shot off at 2.2 m/s) and the old leap drifted a metre sideways; now the heavy chain is a grounded
  overhead (`Motion_SS_HeavyDown`, the hips stay within 0.15 m) then the big slash, the running heavy and the AI's leap is
  the whole sword-and-shield leap from standing (`Motion_SS_Leap`: a crouch, up and 3 m straight ahead into the blow,
  from `aiLeapMin`-`aiLeapMax` 3.4-4.3 m), and the jumping heavy is the mid-air slam (it starts in the air, as the player
  is). The carry-in is at most 0.5 m for lights and heavies (was 0.8-1.2 m), spread over five sixths of the wind-up, so
  a blow leans in instead of gliding.

## Tactical, not spammy (sneed 2026-11-28)

sneed: "combat has to be more tactical where I time attacks right than spam click". All in `SoulsRules.json`:

- **Swings 25% slower** (the moveset's `speed` 0.75): "I can't even see the attacks".
- **A real recovery after every blow**: the next blow of a combo starts no sooner than `chainShare` (0.45) into the
  recovery, so three blows in a row are three separate commitments.
- **Timing**: a press during an attack's wind-up is too early (`earlyPressBreaksChain`): it is dropped and that attack
  won't chain (its recovery plays out, then the opening). A press from the moment the blow lands is kept and chains.
  Mashing the button gets one blow and an opening; clicking as each blow lands gets the combo.
- **Blocked**: a blow that meets a guard puts the attacker's next attack back `blockedDelaySteps` (5, 0.15 s) from when
  its combo would have opened, and the blocker's next attack 0.15 s past its block stun. Both sides, player and AI.
- **The shield's room** (sneed: "the shield can clip the enemy, make sure there's a barrier when you hold it up"): a
  raised shield keeps any body in front of it (within `guardCos`) `shieldRoom` (0.8 m) off, centre to centre, the two
  eased apart (half each, at most `shieldPushPerStep` 0.03 m each a step, never into a wall); an attack at a raised shield
  is lined up to stop at that distance too.

## Looked at frame by frame (sneed 2026-11-29)

sneed: "the animations are still jarring when I fight ... can you actually look at how it operates". The duel scene now
has a recorder (smoke `duel -DuelRecord`, run with `-BENCHMARK -FPS=30`; `SmokeTestDuelRecord.cpp`) that plays the duel
the way a player does, with real key and mouse presses into the player controller (lock on, walk in, a light combo,
guard, a charged heavy, a tapped heavy, running and running heavy attacks, jump attacks, a roll, the impale on a reeling
foe, the hack and the impale at the downed and a blow at the corpse), and keeps every frame as a JPEG plus a line of
numbers: both fighters' hips, head, hand and feet, the camera, the clips, the sim's state (stamina, stun, the press
kept, the attack delay) and every refused order. What the first recording showed, and what changed:

- **Running attacks never came from the player**: the player's speed (metres a step) was compared with 2.5 metres a
  second. Now the body's own speed in metres a second, so a sprint and a click is the running attack, a sprint and a
  hold the running heavy.
- **The fighters stood inside each other** (hips 0.4-0.9 m apart; the lock-on view swung round as they crossed): two
  fighters engaged with each other keep `fightRoom` (0.9 m) between centres. The one that isn't the player is eased off
  (`fightPushPerStep`); the player's own walk stops at that distance. Blows land `idealInset` 0.15 m inside the reach
  (was 0.4). Critical attacks, finishers and downed bodies are exempt. The shield's room never pushes the player (the
  drawn body ended up to 0.6 m off the sim's and slid back when the next clip began).
- **A heavy started from a sprint slid on at 5.5 m/s** under the swing: through its own sword attack the player's feet
  only shuffle (0.6 of the slow walk).
- **The sword hand leapt 0.4-1.2 m in a frame right after a hit**: the hit-stop froze the clip while the sim went on, and
  the picture jumped to catch up. Now it catches up by playing faster.
- **The camera sat high and looked down** (-19 degrees): the lock-on tilt is now -6 degrees, plus a third of the slope
  to the enemy's chest, no lower than -20.
- **The impale at a downed body** is Mixamo's downward stab (`Motion_Knife_Stab_Low`, the "Stabbing" clip) instead of
  the overhead chop, the blade still guided into the chest.

## Poise and the impale (sneed 2026-11-28)

"Hitting someone removes poise. Base is 10, a weak attack -2, a strong -6; at 0 it resets and can't drop again for 10 s;
when poise is down and you get an open hit you do the special attack, the impale: fast, the target stunned as you do it,
then staggering." `personPoise` 10; a hit takes `weaponPoise` (2) times the kind's `poise` (lights, running, rolling and
jumping 1; heavy, charged, running and jumping heavies and the guard counter 3). Broken, the meter refills and takes no
poise damage for `poiseImmuneSteps` (300, 10 s); the victim reels for `postureBreakSteps` (60, 2 s). **Any** press (light
or heavy) at a foe reeling from a poise or guard break within `criticalRange` is the **riposte** (the impale: the sword
thrust through the chest, `Motion_SS_Riposte`), at `kinds.Riposte.speed` 1.6: the victim is held through it, then
staggers on its feet for `staggerSteps` (no second riposte while it does). The charged and jumping heavies still knock
down when they break poise.

## Critical attacks (sneed 2026-11-27)

Elden Ring's crits (eldenring.wiki.gg "Critical Attack": a light attack on a stance- or guard-broken foe is a riposte, one
from behind a backstab; 2.5 to 4 times a normal blow, ripostes about 25% above backstabs; both lock the two together):

- **Riposte**: a light press at a foe reeling from a poise break or a guard break (`Melee.stunUntil`, not a block's own
  short stun), in front within `criticalRange`. The sword lunge (`Motion_SS_Riposte`) goes through the chest; damage
  `kinds.Riposte.damage` (3.2x).
- **Backstab**: a light press within `backstabRange` behind a foe (its facing and the way to you at a cosine under
  `backstabCos`, about 53 degrees either side of straight behind), not a big body. 2.6x.
- Both: the victim is caught for the wind-up and `criticalHoldSteps` (no guard, roll or swing), the blow can't be blocked or
  dodged and always meets the torso. A backstab throws the victim to the ground (a knockdown, no poise needed, no
  immunity); a riposte leaves it staggering on its feet (sneed 2026-11-28, above).
- **Ground stab**: any press at a foe knocked down but still in the fight: a stab down (`Motion_Knife_Stab_Low`), 1.8x.
- **At the downed: hack or impale** (sneed 2026-11-28: "one is to injure, that's a hack; the impale is when it's
  calculated the final attack kills them, a bit slower, not much"; "critical that the impale goes through the centre,
  the chest"). A downed (incapacitated) body gets the weapon's finisher (MeleeRules `finishers`): the sword's `OneHand`
  is the hack (the low slash clip). It names its impale in `lethal` (`OneHandImpale`): when the impale's blow (its stab,
  the weapon's quality, skill and traits, times its `damage` 2.0) would take what is left of the torso to 0
  (`MeleeSystem::impaleKills`), the impale plays instead: 0.95 s to the blow against the hack's 0.8, always in the torso,
  and it kills (armour can't save the body: it was chosen because it kills). Its body plays the overhead downward chop
  (`Motion_SS_HeavyDown`, standOff 0.7 m: raised high, bent over the body at the blow; the low stab clip stood upright at
  arm's length and the point stopped 25 cm short, PC round 1) while Unreal drives the blade point down along the Sword path into `spine_03` (the chest's centre) with the hand on it
  (`drawWeapon`); the path's blow is laid on the clip's. A corpse gets the hack. Smoke `finishers` has an impale phase
  (the point within 15 cm of the chest, the victim dead).
- The AI gets them the same way (its light press at an open or turned foe).

## Poise

`PoiseMeter`: a person has `personPoise`; creatures by body size (`poisePerBodySize`, at least `minPoise`; animals also by
melee power). Each hit takes the weapon's `weaponPoise` times the kind's `poise`. It refills fully `poiseRegenSteps`
(30 s) after the last hit.

- **Break**: a stagger (the attack under way is cut, `staggerSteps` stunned, the stagger animation on the whole body).
- **Knockdown** instead when the blow is a knockdown kind (Charged, JumpHeavy) or the second break within
  `doubleBreakSteps`; then `knockdownImmuneSteps` of no knockdowns (no chained knockdowns). Bodies of
  `noKnockdownBodySize` or more never fall (big creatures stagger only).
- **Hyperarmour** (Heavy, Charged, JumpHeavy, GuardCounter): during the windup hits take half poise
  (`hyperArmorTaken`) and leave the blow playing, even if the meter just reached zero (see Reactions and recovery).

## Guard

Right mouse with a shield (or a weapon): hits from the front (`guardCos`) are blocked. A shield stops all of the damage
(`shieldNegation` 1.0) and wears; a weapon lets 40% through. The blocker pays stamina and has a short blockstun; the
attacker's next heavy press after a block of its own is a counter. Bare fists against a blade fall back to the old
forearm block.

## Lock-on

An enemy who swings at you in melee while you are locked on to nobody and face them (within about 60 degrees of the view,
6 m) is locked on to by itself; so is (sneed 2026-11-28, "for now") a melee enemy within 5 m who is locked on to you while
you hold a melee weapon, whichever way you face. Settings > Controls "Automatic lock-on" turns both off (saved).

Locked on with melee (sneed 2026-11-28, docs/design/lock-on.md): every walk and run faces the target, even with the
sprint toggle on; holding the sprint key down runs off (Elden Ring). The lock no longer lets go when you turn and move
away, only when the enemy is beyond `focusBreakRange` (25 m), out of sight a while, or you let go.

## AI

`MeleeSystem::aiSoulsTurn`: under `aiStaminaFloor` the pawn backs off and lets its bar refill; it takes heavies against a
raised guard and as counters, charges at an open target, chains up to `aiComboMaxBySkill` swings by skill, and leaps in
with a running heavy from `aiLeapMin`-`aiLeapMax` metres. With a shield it raises the guard against a swing coming at it
(`aiGuardChance`).

## Adding a weapon or a creature

Add a moveset in SoulsRules.json: `weapons` (or a race defName for a creature), the clip lists per kind (MotionClips
defs, `assets/motion_clips.json`, made by `-run=MotionClips`), `weaponPoise`, `speed`. Nothing else changes: stamina,
poise, guard and AI are the same for everything.

## Testing

Command line only since 2026-12-29: `-SmokeTest=duel`, **Sword and shield duel** (a downed opponent stays 10 s before the next walks in; two women drawn as random creator people in daylight; Esc brings up the menu;
you against a mirrored hostile, healed before you go down, a new opponent
after each falls), and **Sword and shield duel (watch)** (both sides AI, screenshots, fails if nobody swings).

## PC round (2026-11-28): how it looks

Checked on the PC with close looks (smoke `duel -DuelLooks`: guard with and without the shield, the stance from three
sides, a knockdown each way and the get-up, the impale, a light and a heavy jump attack, several shots each).

- **Guard**: a drafted swordsman between blows crouched in cover like a rifleman (FighterSystem), and a crouched body
  draws no stance and no held weapon, so both guards were gone (arms hanging). Now a melee fighter waits standing. With
  a shield the sword is held up at the right side behind the shield's edge (`places.shieldBlock`), and beside it in the
  stance (`places.shieldReady`) instead of across it; alone, the guard is the blade across the body (`places.block`).
- **Get-ups** (MotionRules `getUpClips`, `getUpTurn`): each fall gets up from the pose it ends in, read off the
  `-run=MotionClips` POSE lines: back and left falls end on the back (the Game Animation Sample's up-from-the-back,
  turned 25 and 106 degrees), forward and right falls face down (up-from-the-front, 5 and 101). The clips are cut at 3 s
  (standing by 2.75 s). A clip that starts lying is set back by its hips' whole offset (`PawnActor`), so the hips stay
  on the spot the fall left them and the body doesn't slide 35 cm as it ends.
- **Jump attacks**: the attack's clip has its own jump in it (the heavy's mid-air slam starts with the hips 1.6 m up),
  so on top of the jump's height the body shot up 70 cm at once. The height left from the jump is now fitted so the hips
  go on from where they are and eased out by the moment the clip's feet land (`ASimPawnActor::JumpFitsClip`); the light
  jump attack starts its clip already in the air (`Motion_SS_Jump` from 0.25 s).
- **The impale** (riposte): its lunge clip stepped half a metre to the right and the thrust went past the victim; it is
  now measured `straight` (only its forward travel). The reeling victim turns to meet the blade and stands still
  through the thrust; the impaler is carried in to `impaleStandOff` (0.65 m) so the blade goes through; at the blow the
  thrust holds in the body for `impaleHoldSteps` (0.4 s) while the victim doubles over the blade, then it is drawn out
  and the victim staggers back. Unreal turns the blade about its grip so its line runs through the victim's chest
  (`UWeaponDrawSubsystem::ImpaleAim`; within about 10 cm of spine_03 in the looks).
- **The shield**: the steel medium shield is a real CC0 round shield (shields.md "Models").

## Running lunges (sneed 2026-11-28)

sneed: "enemies chasing you while you back pedal never melee you, they have to stop before attacking. Make it so they run
into you and add a lunging attack while running, all weapons; the key thing is they don't stop running until you do. A
lunging attack is -6 poise." Numbers: `SoulsRules` `lunge*`, `kinds.Running` (poise 3, so 6 with `weaponPoise` 2).

- **Every weapon kind has one.** The sword's moveset has its own `Running` clip; every weapon still on the old swing gets
  a `lungeOnly` moveset that gives it only the running attack (the rest stays the old swing): one hand and clubs the
  sword-and-shield running slash (`Motion_SS_Attack3`), two hand (not spear) the forward greatsword slash
  (`Motion_TwoHand_Slash2`), the spear the straight impale lunge (`Motion_SS_Riposte`), the bare fists a lunging lead jab
  (`Motion_Unarmed_Jab`, `unarmed`). A dual wielder runs in with the sword-and-shield slash (`DualWield`). The
  player gets the same by attacking while sprinting.
- **It runs into you** (`MeleeSystem::soulsLungeCarry`): the lunge starts at the pace the attacker ran at and, each step of
  its wind-up, is carried over its clip's own step at just the speed that brings it to stand right for the blow when it
  lands, on where the target will be by then (its speed away times the steps left); never faster than `lungeTopSpeed`,
  never changing by more than `lungeAccel`, never faster than it can still slow from (so it arrives instead of running
  through), stopping at a wall or trunk. After the line is fixed and through the recovery it only slows.
- **The AI** (`MeleeSystem::aiLunge`, from `FighterSystem::meleeAct` before any stop): at a target moving away faster than
  `lungeFleeSpeed`, or when running in itself (faster than `lungeRunSpeed`), from no further than its reach, the clip's step
  and the carry it can make (`aiLungeCarryShare` of the top speed) less the target's lead, with a clear straight line. A
  chaser now runs (not walks) the last 3 m after a target getting away (`FighterSystem::sprinting`), and after a lunge
  whose target is still getting away it cuts its recovery at `lungeChaseShare` and runs on (no opening). The leap
  (running heavy) is not used at one getting away: its step is fixed. Tests: `Tests/LungeTests.cpp` (a colonist backing
  off at 2.5 m/s took 2 to 4 blows in 20 s before, 6 or 7 now, with every weapon kind and fists).
- **Backpedalling at a full run** (sneed 2026-12-02: "they run up to me, stop and prepare to attack. They are to keep
  running into me, a running attack, so they actually hit me as I run backwards"). The player backs off at its run (4.6
  m/s times `GaitRules` `runFactor` 1.4: 6.44 m/s), faster than `lungeTopSpeed`, so the lunge fell behind and `aiLunge`'s
  reach (the carry less the target's lead) went below the plain reach: the chaser stopped in reach and wound up a standing
  blow. Now the lunge's top speed is the target's speed away plus `lungeCatchSpeed` (2.5), at most `lungeMaxSpeed` (10, a
  sprint) (`MeleeSystem::soulsLungeTop`), a sprinting chaser keeps its pace into the lunge, after the line is fixed it keeps
  pace with the target instead of slowing, the AI lunges from as far as half the speed it gains over the wind-up, with any
  stamina left at one running off, and `FighterSystem::meleeAct` never stops at a target running off faster than
  `lungeRunSpeed` (the chase runs on until the lunge). `FighterSystem::runDown` runs straight at where the target will be
  in 0.5 s (within 15 m, clear line) instead of along a path that ran out under it. With the two-handers' long flowing
  swings (#523) the AI also lets go of a standing blow still being wound up once the target runs off more than
  `aiDropWindupBeyond` past its reach, and cuts any blow's follow-through at `lungeChaseShare` once it is out of reach.
  Test: a player with a rifle backing off at 6.44 m/s from 8 m (0 blows in 20 s before, 7 to 9 now).

## The jump's landing (sneed 2026-11-28)

"Whenever I jump the landing is messed up, I float then it glitches." Unreal only (`ASimPawnActor::StartJump`,
`AdvanceJump`, `StartJumpLanding`): the jump's clips are measured on the fly from their foot and hip bones. The body
leaves the ground when the take-off clip's feet push off, and the landing plays out standing or briefly when moving.

**The hips never snap (2026-12-22).** The GASP jump clips fall 4.7 to 7.7 m on their root, which is locked and so never
drawn. The old measuring read "the feet touch down" with that fall missing and started the landing clip a tenth of a
second too late in itself, with the knees already deep: the hips dropped 6 to 9 cm (walking 37 cm) in one frame just after
touch-down, at any frame rate. Now:

- `PawnLandingOf(Clip)` finds the touch-down with the root's fall put back, and where in the clip the knees begin to fold.
- The clip blends in over 0.15 s, begun 0.2 s before the ground (`PawnJumpLandLead`), so it reaches that fold as the feet
  arrive.
- `JumpFeetWanted` puts the drawn feet on the ground at touch-down (at most 60 cm of a leg still tucked) and lets go over
  0.25 s while the clip's own feet take over; the last pose's bones are corrected in the same frame (`OnBonesFinal`).
- A landing on the move keeps its last 0.3 s instead of being cut off before the knees fold.
- The landing clip starts one frame earlier in itself: the mesh ticks after the actor and plays the new clip on by that
  same frame, so the knees used to give a frame before the ground was there (fall and fold in one frame, 469 cm/s).
- The take-off starts on the foot the body is on. There is a clip for each foot; of both, over their first 0.2 s, the
  moment whose feet lie nearest to the drawn feet is taken (`PawnJumpStartFor`), and it blends in over 0.08 s from
  standing, 0.2 s out of a stride. Always the left foot's clip from its start (as before 2026-12-22) made the legs swap
  over in the air at about half of all strides: a foot 45 cm off its line in one frame on the PC. The landing stays the
  left foot's clip: the right one sinks too late.

Smoke `jump` measures the feet against the ground and every joint's speed, each step counted against the frame that made
it: hips at most 4.5 m/s, no joint off its line by more than the clips' own hardest step (`SmokePopMeter.h`), and at least
0.08 s for the first half of the knees' fold.

## Combos, feet, jumps and gore (sneed 2026-11-28, third round)

- **Combos for fast attacks**: "you attack and if you attack again you attack fast after, right after the breadth of
  the swing, then again for the 3rd". A press during a swing (wind-up included: `earlyPressBreaksChain` false) is kept
  and the next blow of the chain starts `chainShare` 0.1 into the recovery, just after the blade has gone through.
  The opening after the chain ends stays.
- **Attacks don't move you** (moveset `playerStaysPut`, the sword for now; turned off again 2026-11-29, see "Advance and push-back"): the player's light, heavy, charged, roll and
  guard-counter attacks carry nobody in and play where the body stands (`BodyMotion.freeFeet`); walking goes on under
  them and the swing is then drawn on the upper body (`BodyMotionSystem::walkUnder`). Running, jumping and critical
  attacks still lunge. The AI keeps the whole-body clips.
- **Jumps**: the jumping heavy has no air time (the grounded downward chop `Motion_SS_HeavyDown`, speed 1.6); the jump
  attack is the lunging slash (`Motion_SS_Attack3`). The jump goes on until the attack's clip really starts
  (`ASimPawnActor::MarkJumpAttack`; it was cut at the press, and when the sim held the press back the body dropped with
  nothing playing), then its height eases down to the clip's feet over at least 0.25 s.
- **No flicker**: a flinch clip is no longer laid over a clip the sim plays on the whole body (an attack, its own stagger,
  a get-up); each hit restarted it. The hit's lean still shows.
- **Downward blows don't move the body** (impale, hack, ground stab, any melee blow at a body that is down, dead or knocked
  down): no ragdoll jolt and no death throw; the ragdoll is pinned (`ASimPawnActor::PinRagdoll`, motion damped for 1.5 s)
  and the blood sprays at full force with a second spray up out of the wound.
- **Blows land on the drawn body**: corpses are steered over their sim spot like the downed (not ones a blast threw), so
  reach is measured to the body you see; a blow at a ragdoll is drawn at its chest or head bone
  (`GetRagdollStrikePoint`); and every blow at a body on the ground or reeling turns the blade about its grip so its line
  runs through the drawn chest as it lands (`UWeaponDrawSubsystem::ImpaleAim`, which did only the standing impale).
- **Sounds**: a light blade (knife, gladius, the remnant reaper's arms) in flesh or plain clothes plays one of sneed's
  files at random (`Hit_Blade_Flesh`, folder `game/Content/Rim3D/Sounds/cues/Hit_Blade_Flesh`, swap files freely; a weapon
  joins with `visual.sound.flesh`). The colony alarm siren is gone (it was the "school drill ring" in the duel, whose
  practice foe counts as a raid), and the game has no music: no tracks or stingers, and the samples' level ambient sound
  actor (Starter Content `BackgroundMix`, with `Starter_Music01`) is removed at load.
- **Keys**: the mouse wheel click rolls; T locks on. (2026-11-29: the wheel click is the thrust; the roll and the jump move in the movement thread.)

## Advance and push-back (sneed 2026-11-29)

sneed: "all melee attacks now advance you forward ... every light attack is a step forward, a strong attack is two.
Enemies hit are pushed back the same ... only humanoid or humanoid-like entities, or things of a similar size; the large
won't move when hit, and the attacker still moves forward but gets blocked by the collision of the larger thing ...
attacking downed enemies, corpses or resources doesn't make you move; with no target you still do. Make sure the attack
hits as you move, a larger area for a more organic attack." Numbers: `SoulsRules` `advance*`, `push*`, `shoveSteps`,
`moveArcHalfDegrees`, the kinds' `advance` and `push` (in steps of `advanceStep`, 0.6 m). Code: `Souls.cpp`
`soulsAdvanceCarry`, `soulsPushBack`, `soulsShoves`; the sweep in `Melee.cpp` `strike`. Tests: `Tests/ThrustPushTests.cpp`.

- **How the motion is split (footwork and the top).** The sim decides how far every body goes and stops it against
  walls, trunks and other bodies; Unreal only draws it. The attack is one whole-body clip (Mixamo or the Game Animation
  Sample's sword-and-shield set): its own feet step forward, and whatever distance is left to make one step (light) or
  two (strong) is laid over the clip's root path a little each step, from the start of the wind-up to `advanceShare` of
  the recovery. So the legs do the footwork the clip has, the upper body does the swing, and the extra few centimetres a
  step are carried, never snapped. The player's grounded attacks no longer stay put (`playerStaysPut` off): they step
  like everyone else's. A body driven back is moved by the sim the same way: standing or guarding with nothing playing,
  a plain eased push. During a swing or flinch the planted feet step after the push (`melee-feet.md`). A full stagger
  uses only its own step.
  A raised shield stays up and a swing goes on.
- **Never into a body.** The step stops at the room its blow needs (`melee-feet.md`), at least `fightRoom`, plus a bigger body's girth; what it
  couldn't go is kept, so when the blow drives the target back the attacker follows it in. The clip's own step is held
  at that room too. A big body (body size over `pushMaxBodySize`, 1.6: an elephant, a rhino, a T-rex, a centipede) isn't
  pushed at all, so the attacker ends its step against it.
- **No step** at a downed body, a corpse (the old low blows and finishers play as before), or at nothing when a wall or
  a trunk stands right ahead (chopping at a tree); against nothing in the open the step still comes.
- **Push-back**: every blow that meets a person-sized body drives it back the kind's `push` steps over `shoveSteps`
  (0.3 s), eased: landed, turned by armour or taken on a shield alike. Light, rolling, running and jumping attacks one
  step, heavies, charged, guard counters, running and jumping heavies two; critical attacks none (they have their own
  hold and stagger). The old swings of weapons without a moveset push one step. Rules about distance come later.
- **The hit as the body moves**: an attack that carries its body strikes from where it is, then from half way back and
  from where the attack began, so the swing sweeps along its path; a sweeping blow's arc is `moveArcHalfDegrees` (70)
  either side instead of 30. From back along the path only a body counts.

## The thrust (sneed 2026-11-29)

"The mouse scroll wheel key is now a Thrust ability: with a melee weapon you thrust forward with a quick attack that's
-6 poise if it lands, a hidden 2 s cooldown, 50 stamina. The lunge forward is quick and fast and counts as a strong
attack. The push-back for thrust is a moderate amount plus a bit more depending on distance: if close it shoves them,
medium to small closing distance it drags them along with the attacker, plus the end stagger." Kind `Thrust`
(`kinds.Thrust`: stamina 50, poise 3 so 6 with the gladius' `weaponPoise` 2, speed 1.4, hyper-armoured, part of the heavy
chain), `thrust*` rules, the press `MeleeCommand.thrust`, key `ERim3DAction::Thrust` (mouse wheel click).

- Every melee weapon thrusts: the gladius and plasma sword with the impale's straight thrust (`Motion_SS_Riposte`), the
  other one-handers and clubs and the spear the same, two-handers their forward slash, through their `lungeOnly` sets.
  It strikes with the weapon's point (its stab). Refused for 2 s after the last one (hidden); at a body on the ground the
  press is the usual low blow or finisher.
- The lunge carries the attacker up to `thrustLunge` (2.2 m, the clip's own step included) toward its target, stopping
  `thrustRoom` (0.7 m) off it; with nobody in reach it lunges straight ahead.
- The push: `thrustPushBase` 0.8 m plus `thrustPushPerMetre` 0.3 for each metre the lunge closed, at most 1.6. Started
  close (closed less than `thrustDragFrom`, 0.6 m): a quick shove over `shoveSteps`. From further: the body is carried
  back with the attacker over `thrustDragSteps` (0.4 s), held so it can't walk off, the attacker following at its room,
  then it staggers (`CombatSystem::stagger`).
- The fighter AI doesn't thrust yet.

## Stepping in at the downed (sneed 2026-11-30)

sneed: "move my pawn into position to hit downed pawns and corpses, so the feet will move quickly as the strike is made to
ensure the graphic is good. The down animation is still so bad: the arm jitters, it's offset; it needs to be a set thing
that works." Rules `MeleeRules` `down*`, `lowStandOff`; code `MeleeSystem::downPlace`, `BodyMotionSystem::shiftClip`
(forward and right, `upperWhileShift`); tests "Downed blows" in `Tests/MeleeFeelTests.cpp`.

- **One place, every time.** Any blow at a body on the ground (a finisher, the impale, a hack, a plain low blow, the same
  at a corpse) is struck from one place: beside the body, square to the line it lies along (head toward its facing), on
  the side the attacker is on, the finisher's `standOff` (a plain low blow `lowStandOff`, 0.6 m) from its strike point (the
  chest for the impale, the hips otherwise), facing it. From the feet, the head or a corner, it ends up in the same spot.
- **The feet step there.** The attacker turns to face the body at once and steps to that place over the start of the
  wind-up (`downStepMetresPerStep` 0.12, about 3.6 m/s; at least `downStepMinSteps`, done by `downStepShare` 0.7 of the
  wind-up). Meanwhile the clip is drawn on the upper body over walking legs, so the feet really step; once there the clip
  is the whole body's again and the blow comes down from the same stance every time. The step is swept like any body
  motion (walls stop it; the downed and the dead don't stand in the way). Further than `downStepMax` (1.8 m) off, the blow
  plays where the attacker stands, as before.
- **No more drawn arm.** The impale no longer drives the blade along a hand-made path with the hands pinned to it (that
  path followed the twitching ragdoll and re-solved the arm's reach every frame in 5-degree steps: the jitter and the
  offset). It plays the hack's low slash (`Motion_OneHand_Hack_Low`, standOff 0.9 from the chest: the low stab clip stood upright over the body with the sword high, 47 cm short, PC smoke 2026-11-30) with the sword simply in the hand, a little slower than the hack; the blade turns
  about its grip so its line runs through the chest (`UWeaponDrawSubsystem::ImpaleAim`), aimed at a chest point caught at
  the start of the blow and eased after the body (5/s), never the raw bone.

## Executions (sneed 2026-12-01)

"If I swing at an enemy that's low enough HP, a hit will kill them: it creates a unique attack where the pawn and myself
have a unique animation where I swing to execute them. The camera pivots slightly to capture it." Warhammer 40k Space
Marine style: fast, powerful, brutal.

- **When.** The player's light, heavy, running, roll or counter attack turns into an `Execution` when its blow would kill:
  the weapon's best sweeping tool power, times quality, skill, traits and the kind's damage, is at least what is left of
  the target's head or torso (zones). The target must be a standing enemy (not downed, not knocked down, not the
  protagonist), on the same level, no bigger than `executeMaxBodySize` (1.6: people, not centipedes), in front
  (`executeFrontCos`) and within `executeRange` (3.8 m) plus its extra body radius. Only the player executes
  (`executePlayerOnly`). Only movesets with `Execution` clips execute (today the zeushammer's `TwoHandHammer`).
- **The lock.** Both bodies are held: the victim is turned to face the attacker, interrupted for the wind-up plus
  `executeHoldSteps`, its walk stopped, and plays `executeVictimClip` (Motion_Executed: Mixamo Dizzy Idle, a groggy sway)
  on the whole body. While held it can't be staggered, poise-broken or interrupted. The attacker picks the execution
  clip whose own travel to its blow best fits the gap, and both are slid together (attacker at most `executeMaxIn` in,
  `executeMaxBack` back; the victim at most `executeVictimPull`) so the blow lands at `executeStandOff`.
- **The blow.** It always meets the victim, on the head, can't be guarded, and kills (VitalPartLost). With
  `executeSevers` the head comes off (HealthSystem::severAt). The MeleeSwing event has `count` 2, the MeleeHit `count` 3.
- **Unreal.** The camera swings about 34 degrees round to the attacker's right, a little lower and 28% closer, while the
  execution lasts, then eases back (ProtagonistPawn, ProtagonistExecute*). On the blow: a longer hit stop, the body
  thrown hard along the swing as it goes limp, the head flung the same way spinning, and (the zeushammer) a 2.5x electric
  burst (UFightSubsystem::NoteExecution). Sounds: the weapon's `execute` slot on the blow.

## The zeushammer (sneed 2026-12-01)

"Its head is big, chunky, with latent electrical power charge ... a two-hand weapon ... fix the strong attack, it holds
it mid-air ... fluid, fast but balanced." "At the downed: position itself and aim at a specific body part, accurate,
fast and brutal" (the old one held it like a plunger: it was on the club's one-handed downward finisher).

- **Model.** A new Neon high model, Melee_ZeushammerHeavy (tools/neon_assets/Melee_ZeushammerHeavy.md): a huge, slightly
  cartoonish head (about 0.52 m), copper coils, a glowing blue plasma core, a power cell pommel. Held in two hands
  (Hold_TwoHandBlade, main at the grip, the off hand 30 cm down the haft, on the model's lower grip). Its stats are RimWorld's, unchanged.
- **Moveset `TwoHandHammer`.** Mixamo Great Sword clips (two-handed), measured: lights chain sweep, overhead (the two
  halves of Slash4, so they flow into each other), low sweep; the heavy is the big diagonal Slash; a leap slam running,
  a jump slam in the air; executions are the high spin and the overhead. `noCharge`: the heavy swings straight through
  even with the button held (no hanging in the air).
- **At the downed.** Its own finishers: `Melee_Zeushammer` (a hack) and `ZeusHeadSmash` (the blow that kills), both the
  great sword's downward slash, aimed at the head (`aim`), standing by the head (`chestAhead` 0.7) and 0.7 m to its right
  (`blowLeft`: the clip's blow lands left of the hips). The kill knocks the head off (`sever`). Unreal turns the hammer
  about its grip onto the head bone as it comes down (ImpaleAim), only once it already points within 80 degrees of
  it (none past 130, at most 70 degrees of turn): raised overhead it used to be turned the whole way round, head at the
  hands and haft in the air (sneed 2026-12-04, "half way through the weapon goes upside down").
- **Sounds.** Zeus_Hum (held), Zeus_Swing, Zeus_Charge (the heavy's wind-up, slot `swingHeavy`), Zeus_Hit, Zeus_Execute:
  made with Stable Audio 3 Medium on sneed's PC, in game/Content/Rim3D/Sounds/cues/.

## Two-handed light strings (sneed 2026-12-01)

Two-handed swords, axes and the zeushammer (moveset `TwoHand`, and `TwoHandHammer`) swing light attacks the way the Witcher 3
fast attack does: quick, each blow a big lunge forward (`lightAdvance` 2 steps, 1.2 m, all of it in by the hit like the
thrust, so the next blow reaches a body the last one drove back; `lightSpeed` 1.15). Lights come in **strings of
three** (`stringLength`); after the third blow there is a pause (`stringPauseSteps` 14) before the next press is taken. The
next string uses different blows: string 1 is the Mixamo great sword Slash2 cut into three clips (overhead, backhand,
forehand, `Motion_TwoHand_ComboA1..3`, each starting in the pose the last ended in); string 2 is sweep, overhead, low cut;
string 3 is low sweep, heavy diagonal, spin. Strings rotate 1, 2, 3, 1 while the fighter keeps pressing within
`stringResetSteps` (120) of the last light blow; after a longer rest they start again at string 1. `Melee.lightCombo` and
`lightAt` remember where the string is (saved, melee section 13).

**Full swings that flow (sneed 2026-12-02).** "It barely finishes an attack and instantly flicks back to the 2nd ... there's a
full motion of attack then it seamlessly moves into the next strike (which takes time and adds to delay)". Two things were
wrong: the Light kind's own pace (`kinds.Light.speed` 1.75) times the moveset's made the clips play at about 1.7x, and the
next blow started 10% into the last one's recovery (`chainShare`), cutting off the follow-through, which in string 1 is the
next blow's own wind-up, so the pose jumped. Now `lightSpeed` (0.67 swords and axes, 0.71 the zeushammer) brings the
blows back to the clips' own pace, and `stringChainShare` 1 lets the next blow of a string start only on the last step of
the last one's recovery: string 1 plays as the one unbroken Slash2. A next blow from another animation (or not the next
stretch of the same one) gets `stringBlendSteps` (6, 0.2 s) more wind-up while Unreal cross-fades into it over 0.24 s
(PawnMotionFlowBlendIn; a blow that carries straight on fades over only 0.08 s). String 3's last blow is now the great
sword's plain attack (`Motion_TwoHand_Attack`), so the spin stays the blades' heavy.

**No snap back after the last blow (sneed 2026-12-03).** "If I do the 3rd combo, at the end it jars me back instantly to a
reset position ... it just sends natural motion, consistent throughout the game." A blow with nothing after it now fades
out over 0.6 s (PawnActor `PawnMotionAttackSettle`, was 0.25 s) while its clip plays on through its own follow-through,
and the hands go back onto the weapon's held place over the same time (`WeaponHandsBackRate`; they snapped back in 1/8 s).
Every weapon's attack clips, player and AI.

**Heavies (sneed 2026-12-02).** "A strong attack takes x2 as long to do as a quick attack." `heavyVsLight` 2: the heavy's
clip plays at whatever pace makes it last twice the moveset's average light blow (`MeleeSystem::soulsLightSeconds`, about
2.4 s). Two-handed maces and hammers (`TwoHandHammer`, today the zeushammer): "a huge mallet whomp into the ground", the
great sword's leap slam (`Motion_Hammer_LeapSlam`, a 1.4 m leap into an overhead blow into the ground, 2.4 m in all). **Since 2026-12-03** (sneed: "an over head pull back then slam into the ground forward, the current one doesn't cut it") the zeushammer's standing heavy was `Motion_Hammer_GroundSlam` (the melee axe pack's downward blow, which is one-handed: "it still does the stupid attack", sneed 2026-12-04); **since 2026-12-04** it is `Motion_Hammer_SledgeSlam`, the great sword's two-handed downward slash (the clip of the downed blow, which sneed calls fine): raised high behind the head by 0.33-0.6 s, over and down into the ground in front by 0.76 s (the leap slam stays the running heavy). The face lands along the swing's own line on the ground (it ends a little left of straight ahead), not forced straight forward. The weapon's `visual.groundSlam` makes Unreal swing it like a sledgehammer (WeaponDrawSubsystem::ImpaleAim; **sneed 2026-12-03**: "you make it hit the ground with the top of the hammer, not its smashing face, like these guys working"): from the wind-up the hammer is rolled about its haft so a flat face leads along the swing (the head's long axis is the model box's wider cross axis), and round the blow it lands with the haft sloping down from the hands and that face flat on the ground 1.35 m in front (it used to point the haft's line at the ground, so the head's top end struck) and burst the ground there (UFightSubsystem::SpawnGroundSlam: a ring of dust and grit, a scorch, the zeushammer's arcs, a cold flash, a thump that shakes the camera near you), hit or miss. Other
two-handers (`TwoHand`: longsword, monosword, breach axe): "a big horizontal arc that has footwork and moves them forward",
the stepping high spin (`Motion_Hammer_ExecuteSpin`, a full turn into a head-high sweep, 2 m on). Both movesets are
`noCharge`: the heavy never hangs drawn back.

**No weapon guard (sneed 2026-12-02).** "Two hand weapons (and all non block weapons): remove the right click block where it
holds up the weapon." MeleeRules `weaponGuard` false: no melee weapon is held up to block, by the player (right mouse does
nothing with one) or the AI (it sidesteps or takes the blow instead of parrying). A raised shield and the bare-fist guard
stay. A weapon listed in `guardWeapons` (none yet) could still parry.

## One-handed quick strings (sneed 2026-12-04)

"A 3 attack quick combo for 1 handed weapons (1 hand melee only or 1 hand with shield) ... similar to the witcher 3 attack
combo for two hand ... a bit faster ... when they attack they step forward ... get a strong attack too, a strong diagonal
swipe." Every one-handed weapon (moveset `OneHand`: the gladius and plasma sword by name, plus every weapon whose hold style
is `OneHand` or `Club`: knife, club, mace, axe, warhammer...) now swings strings of three, the same rules as the two-handed
strings: `stringLength` 3, a short pause after the third (`stringPauseSteps` 12), back to string 1 after 4 s of rest.

- **String 1** is the Mixamo melee-axe standing combo cut into its three blows (`Motion_OneHand_ComboA1..3`): forehand,
  backhand, overhead. **String 2** is the sword-and-shield Slash2 cut into three (`Motion_OneHand_ComboB1..3`): forehand,
  rising, overhead. Each blow starts in the pose the last one ended in, so a string plays as one unbroken motion
  (`stringChainShare` 1), and a jump between strings gets `stringBlendSteps` 5 more wind-up while Unreal cross-fades.
- **Faster than the two-handers**: `lightSpeed` 0.88 on the sword's old `speed` 0.75 (0.66 of the clips' pace against
  the two-handers' 0.57, about 15% quicker).
- **Each blow steps in**: `lightAdvance` 1.5 steps (0.9 m), all of it in by the hit; the Slash2 string travels its own 1.9 m.
- **The strong attack** (`Motion_OneHand_HeavyDiagonal`, the sword-and-shield Slash): a big diagonal cut from high right to
  low left with a step in, `heavyVsLight` 1.8 (about 1.8x a quick blow's time), held, it charges as before (the Souls charged heavy). It is also the
  running heavy and the guard counter.
- With or without a shield: the shield stays on the other arm; the same blows play.

Measured from the FBX files in Blender (hips at 30 a second, scaled to a 1.80 m man; blows at the hand's fastest point).
Tests: `OneHandAndPilaTests.cpp`.

## Lunges by weapon kind (sneed 2026-12-08)

sneed (five gifs): "thrust attacks animations ... two hand hammer (blunt) is thrust attack for all two hand blunt /
polearm weapons (not spear) ... one for other two handers (two hand swords etc) too ... 1 hand blunt lunge and 1 hand
sharp lunge (mace vs short etc use the appropriate model based on weapon) ... ensure all motion are fluid including lead
up recovery and that there's no jankiness snapping or resetting and the movement is captured as they move forward."

- **Current captures.** See the motion pass above for the source takes and footwork. The separate attack IDs
  keep their own timing even when two moves share a take.
- **Which lunge** (`SoulsMoveset::lungeClass`, matched in `MeleeSystem` when the tool sets are built): a weapon is Blunt
  when its hardest-hitting tool is blunt or it is held like a polearm (`Hold_Spear` and not a named spear), else Sharp.
  `TwoHandBluntLunge` (zeushammer, breach axe: a crouch, a leap with the hammer high behind, the head brought down onto
  the ground a long step ahead; the drawing settles the face flat and bursts the ground like the slam), `TwoHandSharpLunge`
  (longsword, monosword: the same leap, the point driven ahead), `OneHandBluntLunge` (mace, club, warhammer: the club
  cocked behind the head, an overhand blow as the lead foot lands), `OneHandSharpLunge` (gladius, knife, axe, plasmasword:
  a long low leap, the arm whipping through to full stretch). Spears (spear, ikwa) keep the impale. A shield on the arm
  changes nothing. Full movesets no longer carry their own `Thrust`, so the lunge set gives it.
- **Sledge landing.** The zeushammer shares the axe landing between the standing slam and the leaping thrust.
  The drawing settles only the last 18% of the wind-up when the haft is already within 25 to 60 degrees of
  its landing line. Turning it while still behind the head used to flip it over.
- **No reset at the end** (found with the recorder, PC 2026-12-10): (1) the player's colonist sent the sim a walk every
  step while a clip carried it, because the local body is drawn between steps a few centimetres behind the sim; so every
  attack was cut at its cancel point (75% of the recovery) and blended to the stance even standing still. With no key
  held it now sends the sim's own place (`UProtagonistSubsystem::OnBeforeStep`). (2) A clip whose animation ran out a few
  frames before the sim's clip ended was let go and taken up again blending in from nothing: the body leapt 1.9 m ahead
  and slid back (the mace). The cause: the motion montage's auto blend-out was turned off only after it started
  playing, and the playing copy had already taken it, so every clip faded out 0.25 s before its animation's end (the
  hand-keyed ones end right where the sim's clip does). The montage is now made, the blend-out turned off, then played;
  it is held on its last frame (rate 0) while the sim's clip goes on, and a re-take shows at full weight at once
  (`ASimPawnActor::UpdateMotionClip`). Recorded after: every lunge ends with the hips and hands moving smoothly into the
  stance (no step over 12 cm a frame), the body exactly on its place.
- **The hammer's lunge no longer leaves a red patch**: the ground slam drew the blood pool's decal; it now leaves a light
  scorch (`UFightSubsystem::SpawnGroundSlam`).
- **Recording them** (`smoke.ps1 -Test duel -ExtraArgs '-DuelLunges'`): the duel recorder arms the player with each
  weapon set (gladius, mace, longsword, zeushammer, gladius + mace) and lunges at a passive foe standing and walking (W
  held on through the recovery), writing every frame and the body, feet, hands and off hand to `frames.csv`.

## Dual wielding (sneed 2026-12-08)

"enable dual wielding - you can use two weapons. give a good three combo attack like the one hand but it alternates hands
and the 3rd one swipes with both over head down at the same time fluid motion. when that's done the two hand dual-wield
lunge is to be used (no matter what weapons are used in either hand as long as it's one handed and not ranged) note:
using a shield offhand isn't a weapon and uses the 1 hand attack animation still."

- **The off hand** (`Gear::offhand`): a one-handed melee weapon in the bag or on the belt, wielded in the left hand while
  one is in the right (`InventoryCommand` `OffHand` / `OffHandClear`; the inventory window's Off hand box, drag from the
  bag or Ctrl+click). `CombatSystem::offhand` checks it still can be (both one-handed melee, still carried, both arms);
  `stepOffhands` lets go otherwise (a two-hander or a gun taken in hand, the weapon dropped). A worn shield is slung
  meanwhile. Saved in `weapons` 2; the snapshot's `offhand`/`offhandItem` draws it in the left fist
  (`UpdateOffHandWeapon`, the left hand's `BladeFrame`), its belt copy hidden.
- **The moveset** (`DualWield`, chosen over the weapon's own while dual wielding): light strings of three captured
  blows, `Motion_Dual_Combo1` the right hand's forehand, `Motion_Dual_Combo2` the left hand's backhand (struck with the
  off-hand weapon's tools, quality and sounds: `Melee::offhandBlow`, melee section 15), `Motion_Dual_Combo3` both weapons
  over the head and down together (`stringLastDamage` 1.5). Each blow ends in the pose the next starts from, so the
  string needs no extra wind-up. The heavy closes both arms at once. The thrust is `DualWieldLunge`
  (`Motion_Lunge_DualWield`: sink with both weapons low, spring up with both overhead, both down together as it lands).

- **Picking one up dual wields** (sneed 2026-12-10: "i cant even equip dual wield"): F or E on a one-handed weapon while
  holding another one-handed melee weapon puts it in the off hand (`EquipCommand::dualWield`, `CombatSystem::equipOffhand`:
  both one-handed melee, none in the off hand yet, two arms). A third one replaces the main hand; a two-hander or gun
  replaces and the off hand lets go as before. Without the flag (the sim's own pawns) equip replaces as before.

## Strong attacks (sneed 2026-12-09)

sneed: "update the strong attack for 1 hand weapon, dual wield and other non mace two hand weapons ... they hold it in the
air to release - dont do that. its just like a quick attack but slower, stronger with a diagonal swipe ... a delayed wind
up as they pull back (.3-.4 sec approx) then a strong fast swipe and two steps forward while they swipe. dual wield strong
attack should be both arms go wide and they bring them with the weapons facing outwards like a clap. also ensure for other
two hand strong weapons the sharp / weapon face faces the direction of swing."

- `Motion_Heavy_OneHand`, `Motion_Heavy_Dual` and `Motion_Heavy_TwoHand` all reach contact at 0.5 s.
  The movesets keep `noCharge` and `heavyPace 1`. The step lengths, stamina and poise are unchanged.
- The great sword's second and third cuts and the rising and low sweeps used to turn the broad side towards
  the blow. The art step rolls the grip towards travel by up to 0.48 radians, easing in and out around contact.
  The wrist point and the weapon axis stay fixed. The runtime guard against the weapon crossing the body still applies.
- `tools/makehuman/melee_clips.py -- game/Saved/Mocap/MixamoNew --root paths.json` (through headless Blender)
  exports the captures and optionally writes the full paths. Subtract the first sample of a cut from its samples.

## Hit reactions by swing (sneed 2026-12-01)

Every pawn, not just the player, reacts to the kind of blow that hit it (`swingReactions`). Each attack clip names its swing
in `clipSwings` (forehand, backhand, overhead, rising, thrust, low); attacks without a clip fall back on their kind
(`kindSwing`). From in front, an idle fighter who keeps poise takes a short upper-body reaction. One step of
push uses the swing's flinch. Two steps use its larger stagger, on planted feet that step after the push. Both end within the existing
12-step stun. The legs follow only the shove, so the hips never take a second step back to the old pose.
Side and rear hits follow their incoming direction.

## Reactions and recovery (2026-12-14)

During a swing or recovery a hit that leaves poise intact only adds a kick to the struck part and a bend at the
waist. It leaves the attack clock and queued press alone. Hyper armour takes the usual half poise in wind-up.
If that uses the last poise, the meter stays at zero until the next unprotected hit or normal refill. A real
knockdown, downing or death still wins. A bullet can slow a fighter without replacing its attack.

A broken guard or poise plays the full travelling stagger. Its own steps supply the push. Another shove on top
used to move both planted feet 60 or 120 cm. A new stagger clears any unfinished shove and a cancelled swing's
advance. The pursuit code ignores the speed of the reaction, so it cannot mistake a stagger for someone running
away and cut the follow-through. A thrust can still drag someone, but a delayed stagger cannot take over a
surviving swing. On a riposte the caught fighter stops where caught, bends over planted legs for the hold,
then takes the full step off the blade. A saved hold can resume with its original timing.

## Still to do

- The spear's flicking and jarring (the old swing path; it gets a moveset next).
- More movesets: spear, greatsword, fists, animals; big creatures.
- Damage, stats and scaling.

## Corpses always take the blow (sneed 2026-12-03)

"When I use the zeus hammer on a corpse often it doesn't seem to break it up, the corpse just seems immune." A swing at
a corpse (the one before the player swinging at nobody, or a target that died) was struck along lines at the aim height:
over a body lying flat, or past it once a heavy's leap carried the swing on, they met nothing and the blow was a miss. Now
a blow whose target is a corpse lying within the swing's reach (from where the attack began, where the body is, or the
blow's end; `reach` + `reachSlack` + `corpseReachExtra`) always lands on it (MeleeSystem::strike), on a part still there
(the trunk half the time, else a limb or the head, picked from the swing's seed), so the overkill piles take it apart limb
by limb and then burst the trunk (body-health.md). The bigger cause: a line that did meet the body often met a part
already cut off (the head or a limb), and Health drops a blow on a gone part, so every blow after the first did nothing.
Such a blow now goes on a part still there the same way, at full weight. Test: zeushammer heavies on a corpse land every
time and gib it (in 9 blows).
