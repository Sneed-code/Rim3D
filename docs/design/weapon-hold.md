# Holding weapons and shields

## How holds move now (2026-12-14)

The exported creator bodies have three spine bones. Asking only for `spine_05` disabled the chest turn and torso
obstacles on those bodies. The arms now use `spine_03` as the pivot when needed, with the ribcage reaching the midpoint
of the shoulders. Bodies with five spine bones keep their own upper chest. The joint limits stay the same.

- The rifle's tucked elbow eases towards its natural direction as the gun rises. The solver checks the wrist and
  searches for room around the gun throughout. Two good elbow positions could trade places in one frame. While
  holding, the elbow now turns around the line to the wrist at up to 600 degrees a second and the chest at up to
  300. The same hold rides over the walk, run and sprint. The end of the cooldown used to copy a lowered camera
  straight into a fully raised gun. The gun now travels back through the same blend.
- The pistol rests farther forward so both hands can reach without folding the rear wrist. A shield or missing arm
  still frees the second hand. A pistol's supporting palm, the minigun's side handle and the two magnet cuffs have
  fixed grips. Only a sliding grip can move back along a gun to help a short arm reach. The model's `grip` and
  `offHand` in `assets/guns.json` take precedence over fallback points. Both cuffs now use the same palm frame and
  allow the arms inside them. The minigun has its own low carry and a wider shoulder camera. The three grenade
  launcher variants share the same model and aimed place. The two large launchers ride farther out to clear the neck.
- The spear clears the hip. Broadly spaced grips on the breach axe and zeushammer need the lower hand on the left
  when blocking. Their own places turn the haft the other way from a short sword hilt. The off hand lets go before
  the rest stance takes over. With a shield, clubs use the same outside guard as one-handed blades and keep the
  shield arm free. Bows and thrown pila still follow their own clips.
- `WeaponHolster::FDrawPath` takes the weapon round the carrying side on the existing switch clock. A second turn
  guides long blades, poles and bulky models so the tip can clear the torso too. The hands reach for that moving
  pose, the nearer hand first. If a work tool takes the hands, the previous held pose rides with the actor until
  the weapon is stowed. Holster endpoints, clip timing and the place where the pawn stands do not change.

The [gun range checks](gun-range.md) compare fixed grips against the model and record elbow movement. Use the
holster, melee and duel smokes too. The holster smoke drafts eight people for a moment and checks that every
primary weapon passes through intermediate draw and stow frames. Static measurements cannot show how a coat,
hair or the animated spine moves.

## Original design

sneed (2026-11-17): "how hard is it to create a system to make each weapon / shield etc animation work? ... does it
only need to be done once?" Yes: this is that system, built once. Every weapon and shield says how it is held (a hold
style and its grip points), the hands close on those points, and each style has one set of clips. A new weapon adds
only its `hold` block (or nothing: it falls back by its kind).

## Data

`data/defs/HoldStyles/HoldStyles.json`, one def per way of holding something:

| Style | Grip | Hands | Swings (MeleeRules `styleAttacks`) | Clips |
|---|---|---|---|---|
| Hold_Unarmed | None | 0 | Unarmed | block, fpStance (a guard) |
| Hold_OneHandBlade | Blade | 1 | OneHand | stance, block, shieldStance, shieldBlock |
| Hold_Club | Blade | 1 | Club | stance, block |
| Hold_TwoHandBlade | Blade | 2 | TwoHand | stance, block |
| Hold_Spear | Pole | 2 | TwoHand (the spear's own `Melee_Spear` thrusts first) | stance (rifle idle: a low forward guard), block, fpStance |
| Hold_Pistol | Gun | 1 | | stance, aim, reload |
| Hold_Rifle | Gun | 2 | | stance, aim, reload |
| Hold_Bow | Bow (left hand) | 1 | | stance, aim, draw |
| Hold_Shield | Shield (left forearm) | | | block |

A style gives `hand`, `grip`, `hands`, `attackStyle`, default grip points (`main`, `off`, cm), `rake` (a pistol grip's
slope) and clip paths under `/Game/Rim3D/Generated/Animations/`. A first-person key (`fpStance`, `fpBlock`) falls back
to its third-person one.

A weapon def's `hold` block: `style`, `main` (where the holding hand closes, in the weapon's own frame: x along the
blade or barrel), `off` (where the other hand goes on a two-handed weapon), `rake`. All optional. Without a style the
sim picks one by kind (`colony::holdFor`, `Hold.cpp`): a gun is a pistol or rifle by `twoHanded`, a melee weapon a one-
or two-handed blade, nothing is fists. One-handed styles never put the other hand on. Shields use `shieldHoldFor`
(default Hold_Shield). `tools/check_defs.py` checks every style word, point and attack style.

The melee swing a weapon gets comes from its style's `attackStyle` (MeleeRules `weaponStyle` can still override one
weapon); `MeleeSystem::attackClipsOf` lists them.

## Drawing (Unreal)

`HoldDraw` (`game/Source/Rim3D/HoldDraw.h`) is the only code that knows how a hand closes on a weapon, used by every
body (third person, the first-person arms):

- the hand's frame from its bones (`BladeFrame` a fist round a hilt, `PoleFrame` a shaft from the holding fist through
  the other one (spears: whatever the arms do, the shaft lies along both hands, point ahead of the front hand), `GunFrame` a pistol grip raked back,
  `ShieldFrame` the left fist and the way the forearm faces);
- the weapon placed so its `main` point sits in that frame (`WeaponWorld`, sized by gear size, [gear-size.md](gear-size.md));
- the other hand pulled onto `off` by the MakeHuman body's two-bone IK (`SetOffHand`);
- the style's clips (`StyleClip`).

Third person (`UWeaponDrawSubsystem::UpdatePawn`): the weapon rides its holster until the pawn is ready (drafted, in a
fight, blocking, aiming, controlled, reloading, swinging), then moves into the hand and hangs from the hand bone. A gun
with a real model (`assets/guns.json`) is drawn with that model and its grip points. The upper body plays the style's
stance clip over the walk (`USimPawnAnimInstance::SetUpperStance`, from `spine_01` up), its aim clip on a target, its
block clip while blocking (the shield's with a shield on the arm), its reload while reloading. Cvars: `Weapons.Hands`,
`Weapons.Stances`, `Weapons.HolsterIdle`, `Weapons.GunModels`, `Weapons.BoneHolsters`.

### Holsters (sneed 2026-11-30)

"Randomly after doing a task the rifle just does this" (the rifle through the face): the old back holster was one fixed
spot in the hips' frame tilted 62 degrees nose forward, so a rifle's muzzle came over the head in front of the face. Now
(`WeaponHolster.h`, `Weapons.BoneHolsters` 1) every carried weapon not in the hands is placed from the body's own bones
every frame:

- **Back**: rifles, launchers, bows and anything held in two hands (the style's `hands` 2) or longer than 125 cm, slung
  diagonally (28 degrees off upright) with the muzzle (a gun), the point (a pole of 150 cm or more) or the hilt (a blade)
  over the right shoulder. A second long weapon crosses it over the left shoulder, further out. A shield on the back lies under
  them (rare: [shields.md](shields.md), Where it is drawn). The lower end never hangs more than 22 cm below the pelvis.
- **Hips**: pistols and one-handers. The first on the right hip (a gun muzzle down with its grip to the back, a blade hilt
  up leaning forward so the blade runs down behind the leg), a second (dual wielding) on the left hip the same way.
- **Not shown** (sneed 2026-12-25): weapons on the back while carrying somebody or being carried; every put-away weapon of winged people.
- **Off the body**: the chest and hips' frames come from the spine, the upper arms and the thighs. The surface is the
  ragdoll's capsules (`PA_UEFN_Mannequin`) on those bones, grown for a heavy build (5 cm back, 4 cm hips at weight 1), for
  coats and vests (2 to 2.5 cm) and for plate or power armour (7 cm on the torso, 4 cm on the legs); the weapon's thinnest
  side lies against it with a 2.5 cm gap. Each weapon's box is centred on its place, so any model with any origin fits.
- Fully holstered, the weapon hangs from `spine_03` (back) or `pelvis` (hips), so it moves with the body between updates.
- **On the skin, the clothes, a pack** (sneed 2026-12-08, "it floats off the back ... when they are wearing clothes it
  should move out based on what's worn ... if a jetpack is worn it should be on that too"): the surface is now the body's
  own physics asset first (a MakeHuman body's is fitted to its own skin at import, so a slim woman's back is where her skin
  is; the mannequin's capsules are a big man's), the mannequin's only without one (`Weapons.HolsterOwnBody 0` forces it).
  Bare skin adds nothing; a shirt or trousers half a centimetre, then coats and armour as above. A worn back pack
  (`visual.backProp`: the jump pack) counts like a shield on the back: long weapons go over its model's box.
- **Hidden** (sneed 2026-12-08): never on the character screen's people (a portrait: their guns are in the bags), and in
  play when Settings > Controls says so: "Hide your own holstered weapons" and "Hide everyone else's holstered weapons",
  both off by default (saved in the user settings, `Rim3D.Keys` `HideOwnHolstered` / `HideOthersHolstered`).
- **Hip weapons never hang low**: a sidearm or blade leaning down its thigh could reach 50 cm below the pelvis. Its whole
  turned box is lifted until its lowest corner is within the smoke limit of the pelvis, along the hips' up and straight
  down (bent over at work the hips tip forward).

Smoke test `holsters`: eight colonists of the corner body types (two in armour), each with a set of weapons (rifle,
pistol, blades, a bow, a spear, crossed pairs), checked every frame (each weapon at its holster, the right place,
nothing within 12 cm of the head bone or 7 cm of the neck), pictures from behind and both sides of each, then eight
seconds of them working with the same checks.

**Guns in first person have their own holds since 2026-12-27: [first-person.md](first-person.md). What follows about
`UGunRangeSubsystem`'s arms and the `fp...` places of guns is history.**

First person (`UGunRangeSubsystem`, now on in the main game too, `View.Arms`): a gun with a model is drawn as the gun
range always did. Anything else (melee weapons, guns without a model, shields, bare fists) goes through its hold style:
the style's `fpStance`/`fpBlock` clip, the sim's swing clip (`motionClip`) played on the arms at the sim's moment and
rate, the hands raised into view while ready (off through a swing, whose clip moves them), the weapon on the right
hand's grip, the other hand on a two-handed grip, the shield on the left forearm (raised before the face while
blocking). Bare fists jab when a blow lands, the hands taking turns. Melee no longer switches the view to third person.

**Standing a block up** (sneed 2026-11-25: "the animation to block with fists is bad because you lean back; they should
have a normal, even slightly leaning forward posture"). The fists' guard clip (Mixamo Center Block, held at `blockHold`
0.55 s) rocks the chest back as if taking a blow. A hold style's `blockUpright` (degrees; the fists' is 4) stands its block
clip up: each frame the hold layer measures the chest's lean (spine_01 to the neck, in the mesh's space) in the walk under
it and in the pose with the clip, and where the clip leans back of the walk's lean plus `blockUpright`, turns spine_01
forward by the difference (at most 35 degrees, never back), times the layer's weight, so it comes and goes with the guard
and holds through the walk's sway with no pop (`USimPawnAnimInstance::SetUpperUpright`, `PawnChestLean` in
PawnAnimInstance.cpp). The legs and hips are the walk's, so the feet don't slide.

Guns in first person: the left hand rides a pump gun's fore-end back and forward (`pump` + `cycle` in guns.json), and a
reload keeps the barrel pointing ahead by `reloadSteady` (the shotgun 0.75) so its stock doesn't swing the muzzle
across the view.

## Carrying a body

sneed (2026-12-01, replaces the 2026-11-14 backpack carry): **back to back, one lugs the other**; full detail in
[pawn-carry.md](pawn-carry.md). The sim says who carries whom (`ThingView::carryingPawn` / `carriedBy`) and how far
through its lift or lay it is (`carryPhase`, `carryShare`, `carryToX/Y`, `carryToBed`). `UBodyCarrySubsystem` never
moves the ragdoll at once: a point that follows the carrier holds its chest with a joint, and that point travels in a
smooth arc from where the chest lay onto the carrier's back over the lift, and down to the ground or into the bed over
the lay. On the back the body lies along the carrier's bent spine facing the other way, wrists hooked over the
carrier's shoulders (soft joints to the carrier's hands, which hold them there by arm IK); the legs hang. The carrier
bends deep over the lift and lay and leans 36 degrees between (`UBodyCarrySubsystem::CarrierBend`).
`Pawns.CarryOnBack 0` turns it off.

Since 2026-12-07 it is a fireman's carry over the right shoulder. Steady on the shoulder (sneed 2026-12-09: "they flail
around when I run and vibrate and jiggle"): only the chest is held, fully locked (a second stiff hold on the pelvis fought
it every frame); the knees in the carrier's arm are soft and slack; the carrier's frame is eased in its own space so the
run's bob doesn't yank the body; damping no longer drags limbs against the world's motion, instead each part's motion
relative to the shoulder dies away (`Calm`); on the shoulder the body touches nothing but itself; and the pawn's own
ragdoll tether and settle-to-sleep leave a carried body alone (`ASimPawnActor::SetRagdollCarried`).

## Not done

- Crouched or prone there is no crouch clip yet (only the drawn height drops), so the weapon keeps its old lowered place
  there instead of the hands.
- No proper carry clip exists in the library; the stoop and the arm reach stand in. Bow drawing on the arms in first
  person uses the generic path (no arrow nocking yet).
- The unarmed swing clips named in MeleeRules (`Motion_Unarmed_*`) have no defs yet; fists use the procedural jab.

## Spear guard and thrust (sneed 2026-11-18)

The spear was carried point-up across the back (the SpearGuard mocap stance) and slashed like a greatsword. Now:
- **Pole grip** (`HoldGrip::Pole`, `HoldDraw::PoleFrame`): the shaft runs from the right fist through the left, so the
  stance decides where the point goes. The stance is the rifle idle (rear hand at the hip, front hand ahead): a low
  forward guard, point at the enemy.
- **Thrusts**: `MeleeRules.styleAttacks` takes a weapon def name as a key too, and a weapon's own list wins when any
  of its clips is measured (`MeleeSystem`, like `lowAttacks`). `Melee_Spear`: `Motion_Spear_Stab`, Mixamo's "Bayonet
  Stab" at chest height (Height 85; the low one, Height 0, is the blow at the downed), downloaded and measured on
  2026-11-19: 1.5 s (animation 0.35-1.85 s), blow 0.73 s in, the hips lunge 0.43 m forward and come back. The mocap fencing and
  sword-lunge thrusts were measured on 2026-11-19 (`Motion_Spear_Thrust`, `Motion_Spear_Lunge`) but are not used: those
  performers stand side-on, so the lunge travels to the pawn's right and would stab sideways.
- **Facing**: the rifle idle's hands laid the shaft across the body (PC picture 2026-11-19), so `PoleFrame` points the
  shaft where the holder faces, tilted by the hands' line, at most 10 degrees up and 20 down (the side picture showed the rifle idle's raised front
  hand holding it 35 degrees up, like a pike). With one hand on it, or the
  hands closer than 8 cm, it still points ahead, level (the next PC picture showed it standing upright along the leg,
  following the single fist).
- PC check: the range tour's step 15 pictures the spear in first and third person.

## Weapon first, then the hands (sneed 2026-11-19)

sneed: "have you fixed the awful first and 3rd person weapon holding yet to be realistic and accurate?" and "the arms
cannot be messed up, like unnatural bends in hands, forearms or otherwise". The old way placed the weapon where the
clip's hand happened to be, so the clip's arm decided where the gun pointed; in first person the whole arm rig was
turned until the barrel lined up (`AimCorrection`), which bent wrists and twisted forearms. Now it is the other way
round, one system for every weapon, both views:

1. **The weapon is placed first**, at its style's place for the moment: `places.ready`, `aim`, `block` (third person),
   `fpReady`, `fpAim`, `fpBlock` (first person; each falls back to the one before, then to the third-person one,
   `colony::holdPlaceFor`). A place says which body point it hangs from (`anchor`: Chest = between the shoulders,
   Head = the eyes, View = the camera), which weapon point sits there (`point`: Main grip, Sight, Stock), where (`at`,
   cm: ahead, right, up) and how the weapon is turned (`turn`: pitch, yaw, roll). A gun aimed puts its **sight on the
   eye line** (first person: on the screen's centre, so iron sights line up); ready, a rifle's **stock sits in the
   shoulder pocket**. A weapon def can override any place under `hold.places`. Places blend over a quarter second.
2. **Both hands are pinned to the weapon's grips** (`HoldDraw::PinHands` / `ApplyPinned`): the main hand on `main`,
   the other on `off` turned by `offTurn` (a rifle's palm up under the fore-end), or for one-handed guns on `support`
   (the other hand cupping the grip, a two-handed pistol hold; `support` is measured from the main grip, so it follows
   wherever a pistol's grip point sits).
3. **Swings and full-body clips free the main hand** (third person: the clip moves the arm and the weapon stays in the
   hand; the off hand follows it). First person melee swings move the *weapon* along an arc (windup, strike, back to
   ready, timed by the sim's clip) and the hands follow. A third-person swing with no clip playing on the body moves
   the weapon along the procedural swing path with both hands kept on it, so a weapon never hangs still in the air
   (sneed 2026-11-19: the club and longsword floated and didn't move on a swing).
4. **Shooting from the hip raises the gun to the eye** for as long as the gun's cooldown runs (it starts at the first
   shot), so the arms follow the shots; aiming up or down turns the Head-anchored place with the view's pitch.

Per weapon there is still only the `hold` block; grenade and rocket launchers need only their grip points (and a
place if they sit differently from a rifle).

## Arms that can't bend wrong

Both hands go through one arm solver, `FMakeHumanArmsNode` (`MakeHumanAnimInstance`), which does its geometry in the
sim's plain C++ `colony::arm` (`ArmPose.h`), so it is unit tested:

- **The elbow is a hinge**: it bends 0 to 145 degrees on its own anatomical axis (read from the body's bent rest pose),
  never backwards; the upper arm rolls so the hinge lies in the new bend plane.
- **The elbow points down, out and a little back** (`naturalPole`), as people hold a weapon.
- **No stretching**: a grip past the arm's reach first brings the shoulder forward (the clavicle turns up to 25
  degrees, as a person reaching out does); still out of reach, the hand stops at 99.5% of the arm's length, short on
  the line to it (and the first-person rig leans forward up to 25 cm until the shoulders reach, `ArmsLean`).
- **The chest turns to reach** (up to 40 degrees about the body's up axis, the neck turning back so the head keeps its
  look): a long gun's fore-end is past the far arm with square shoulders, so the body blades as a shooter's does.
  Still out of reach, the **support hand slides back along the weapon** towards the grip hand, at most 15 cm.
  Long guns at the ready are held low (grip before the belly, stock tucked under the arm, muzzle down and across the
  body) and the spear's guard has the rear hand at the hip, so both hands reach on every body (PC run 2026-11-19).
- **The weapon stays at its place** while the hands hold it there (third person too): a hand the wrist limits hold
  back never turns the weapon; the other hand goes to its own grip at the place, not after the main hand. Only a swing
  or a full-body clip carries the weapon in the hand.
- **Wrist and forearm limits**: forearm twist 85 degrees either way from thumb-up, wrist bend 70, sideways 28
  (`Limits`). A hand turned further is brought back to the nearest pose a wrist can take (`clampHand`); the weapon
  stays where it was placed and the grip gives a little instead. A backwards elbow reads as 180 degrees of twist, so
  the same limit catches it.
- **The elbow swings to fit the grip** (`chooseSwivel`): a grip fixes the hand's turn, so the elbow is swung round
  the shoulder-wrist line (up to 100 degrees from its natural down-and-out) to where the forearm lets the wrist take
  that turn inside its limits, as a rifleman lifts the trigger arm's elbow out to the side. A swing costs a little, an
  elbow over the shoulder or in across the chest costs more, and a change from last frame's swing costs a little too
  (no hopping). The support hand may also **turn round the fore-end or shaft** (it is round; a pistol's cupping hand does not turn): up to 90 degrees on a
  gun, 180 on a spear, 45 on a two-handed hilt, chosen with the elbow's swing. PC round 7 measured why: the grips
  asked the right wrist for 54 to 96 degrees of sideways bend (limit 28) and the left forearm for 130 of twist (85).
- **Fingers close round the grip**: a pinned hand's four fingers get only the curl its clip lacks, towards the palm,
  up to a natural fist (index 50/60 degrees at its first two joints, the little finger 65/65, the last joint a third as
  much); the thumb stays as animated. An open-handed clip no longer leaves the hand holding air beside the gun.

Proof: `ArmPoseTests` solves 20,000 random grips round the body (out of reach, against the shoulder, any hand turn)
and every one is inside the limits. On the PC, smoke test `gunrange` measures **both arms of every drawn frame** (the
first-person arms and the third-person body), from the solver and from the drawn bones, and fails on any joint out of
range (`arm_limit_fails`), and on more than 1% of hand-frames with a hand over 3 cm off its grip (`arm_hand_short`, the `HAND OFF ITS GRIP` notes give the gun, view, hand and where the goal was); its step 16 pictures every gun hip, aimed, third-person ready and aimed (`hold_<Gun>_*`).
Cvars: `Pawns.ArmLimits`, `Weapons.Places`, `Weapons.PlacesFirstPerson` (0 = the old way, for comparing).

## Never floating, and aiming at the crosshair in third person (sneed 2026-11-20)

sneed: "a bug ... makes the graphic for melee attacks screw up (and I drop the weapon) but I keep it. The weapon then
floats but the hand animations still work"; "if I swap weapons, go unarmed and back and press Z the weapons can bug and
float"; "I like the ability to aim in 3rd person but the weapon doesn't move with my cursor to aim, and arms".

- **Crouched and prone.** The weapon used to leave the hand below 0.9 m body height (crouch C, prone Z) for an old
  fixed spot in the air. Now the hands hold it at any height; the weapon-first pinning runs only when standing.
- **The float guard.** Each frame a weapon fully in the hands measures how far its grip is from its hand bone. More than
  22 cm (`WeaponFloatCm`, scaled by body size) for 0.1 s puts it back on the hand's own grip frame and holds it there
  0.6 s (`ForceHandSeconds`), whatever drew it away (a swing path, a pinned place the arm can't reach, a switch).
  The log says `WEAPON FLOAT` once per pawn with what was going on, so a cause shows up in play.
- **3rd person aim.** While aiming a gun in third person the body turns to the camera's yaw, and the aimed place is
  turned (twice, from the sight) so the sight line meets what the crosshair is on, up to 60 degrees round (a two-handed
  gun 12 left, 28 right, until the body has turned: "Arms clear of the gun") and nearly
  straight up or down; the arms follow because the hands are pinned on the weapon. Smoke `finishers` phase `aim3p`
  checks the rifle within 8 degrees of the crosshair and the body within 20 degrees of the camera.

## Stock clear of the head (sneed, 2026-11-22)

The shotgun's stock went through the head when aiming. For two-handed guns, after the aim blend the gun slides forward
along its barrel in 1 cm steps (up to 12 cm) until the stock-to-grip line clears a 7.5 cm skull round a point 9 cm
above the head bone (both scaled by body size). `GetStockSlideCm` reports it; the gun range smoke notes it. In melee,
the feet now turn with the body through a swing (`bTurnFeet`), so a turning mace swing no longer twists the spine up to
60 degrees and the weapon follows the body.

## Shoulder anchor (sneed, 2026-11-23)

**With a shield on the arm** (sneed 2026-11-28) a style's `shieldReady` and `shieldBlock` places come first in third
person (`colony::holdPlaceFor(..., shield)`): the one-handed blade is held beside the shield (point forward and a little
out, not across it, so it never goes through the shield) and, guarding, raised at the right side with the blade up
behind the shield's edge (Elden Ring), instead of the no-shield guard across the body (`places.block`, which still
serves a sword alone). Neither shows while the body is crouched (only standing bodies are pinned): a drafted swordsman
no longer crouches in cover between blows like a rifleman (`FighterSystem::act`), which had hidden both guards.

`"anchor": "Shoulder"` places a point at the right upper arm with the aim frame (as `Head`). Rifles (Hold_Rifle,
sniper, bolt action) put the stock there, cheek on it (sneed's reference picture); the LMG, heavy SMG, minigun and both
shotguns override their `places.aim` with the stock lower on the shoulder, clear of the face.

## Arms clear of the body (sneed, 2026-12-10)

"Whenever I do a strong attack with the hammer the left arm disappears ... make it so the body never clips the body ... as
a universal rule." The zeushammer's strong attack (HammerSledgeSlam) had the left arm 13 cm inside the head and chest in
its wind-up: the left hand rides the haft behind the right shoulder and its elbow was aimed out and down, so the forearm
crossed through the skull, hidden by the head and hair.

Two layers, the same tubes and the same maths in both:

- **In the clips** (`tools/makehuman/melee_clips.py`, art step `melee-clips`): every hand-keyed clip's arms are kept out
  of the chest, neck and skull frame by frame when the clip is made: the elbow swings round the shoulder-grip line to
  the least swing that clears, and a grip keyed inside the body (or that no swing clears, an arm raised over the head
  with the hands behind it) moves a few cm the way that clears best, both hands together on a two-handed weapon. The
  script prints what it fixed. Arms that were clear keep their keys exactly; the root paths don't change. Mocap clips are
  recorded on real bodies and are clean at the source except where our body or gear differs, which the live layer covers.
- **Live, every pose of every person** (`FMakeHumanArmsNode`, `colony::arm::clearArmOfBody`, Pawns.BodyClear 1): the
  body's tubes from that pose's bones (`colony::arm::bodyCapsules`: two chest tubes side by side, neck, skull above the
  head bone, hips, thighs, breasts, and every worn rigid thing tagged `BodySolid`, so far the jump pack) are obstacles to
  every arm. A gripping arm's elbow swings round them as round a gun. An arm with no goal is left exactly as animated
  unless it sinks in past 1.5 cm; then its elbow swings (the hand, and the weapon in it, stays where the clip put it), and
  only an arm no swing clears has its hand moved out. The swing eases back at most 12 degrees a frame once clear, so it
  never snaps. Cost: a few capsule tests per arm, a search only on frames that clip.

Not covered yet: legs against legs, a held weapon's blade through its own body, arms against walls (the object
collision work). Smoke `duel -DuelClips` films every weapon's light combo, strong attack and thrust with a jump pack on,
with per-arm columns body_anim / body_final (cm in the body as animated / as drawn), body_swivel, body_pushed.

## Shoulders hang (sneed, 2026-12-27)

sneed saw hunched shoulders in the execution films. The same measurement on the game's own recordings: the two-handed sword set (`A_GreatSword*`, the stance
of `Hold_TwoHandBlade`) pulls the shoulders 18 and 29 degrees up while it only stands there, up to 60 in its swings, because it was recorded so. One-handed, axe,
fist and bow sets are fine or nearly.

One rule for every recording and body (`colony::arm::letShoulderHang`, `ShoulderHang.h`; `FMakeHumanShoulderNode`, straight after the retarget): a shoulder may stand
above its place at rest by 6 degrees with the arm hanging, growing to 36 with it straight up. What is more is taken away, softly. The arm then reaches the same
place from the lower shoulder, so hands, grips, reach and timing don't change; where a stretched arm couldn't reach any more, the shoulder comes down less. Not
with a gun in the hands (its butt sits in the shoulder) and not on the wing. `Pawns.ShouldersHang 0` shows it as recorded.

**Nor do they sink** (sneed 2027-01-01: "why are the pawns' shoulders always arched up"). Measured on the man and the woman, with arms down:
- At rest both are right: the collarbone points 10 (man) and 7 (woman) degrees down, arms 41 degrees out.
- The clip sneed saw had them 20 to 29 degrees too high, on both: a preview script of its own turned the collarbones by the recording's own rest pose, which
  points 33 degrees down. Whoever draws a clip in the cloud uses `tools/mocap/pair/pose.py` (`Retarget`), which points them as the game does; no script of its own.
- Pointed as the game does, clips tracked from videos come out within 7 degrees of rest; clips from free recordings (CMU) 20 to 23 degrees too LOW, since
  their collarbones never leave that rest pose: the shoulders sank into the ribs. So the rule has a lower end too (`sunk`, 5 degrees below rest: about what a real collarbone drops when the arm comes down from where it is at rest). An arm that
  just hangs comes along with its lifted shoulder; a bent one leaves its hand where it was.
- `Retarget.at` applies the same rule (`tools/melee/shoulders.py`), so previews and the clipping check see what the game shows; `hang=False` gives it as
  recorded. Both versions give the same shoulders and hands to 0.3 mm. The clipping check has less to push out (SmokeStandB on a man: 61% of its frames, now 14%).
- **All 457 recordings in the cloud, wherever an arm hangs, as recorded** (`tools/mocap/shoulder_check.py --table`): on a man 119 too high, 86 too low, 167 fine, 85
  where no arm ever hangs; on a woman 77, 106, 189, 85. So the fault is in the recordings themselves too, both ways. After the rule all 457 pass on eight bodies.
- **Check:** `tools/check_defs.py` fails when a clip of `assets/animations.json` isn't in `assets/shoulders_checked.json`, or the rule's numbers changed since.
  For a new clip: `tools/mocap/pair/extract.py`, then `shoulder_check.py NAME --write`.
- **Only on the PC, so not measured** (the rule works on them all the same): the 27 clips under `onlyOnPc`, the Mixamo packs beyond the melee set, and the sample's own
  standing and walking.
- Nothing of this has been seen in the running game yet. Smokes to look at: idle, carry, melee, motion, executions.

## Arms clear of the gun (sneed, 2026-11-30)

sneed: "see how I hold the grenade launcher? see how the arm clips. Review all ranged weapons and ensure there's none of
this going on at rest or when aiming ... fix this once and for all universally." His pictures: the grenade launcher at
rest with the support forearm through the receiver, and the bolt-action rifle at rest with its stock through the right
arm. Nothing kept an arm out of a gun: the solver only knew the grips and the joints' limits.

- **The gun's real shape** (`HoldDraw::WeaponShape`): each model (with its attached parts) is read once from its
  vertices into 2.5 cm cubes (coarser for a big model, so it stays under about 500), and each row of cubes along the
  barrel becomes one thin tube; the tubes come in groups 10 cm long with a bound round each, so the solver only looks
  closely where the arm is. Cached per model; a build that keeps no copy of the vertices uses the box of the bounds. (The
  first try boxed each 7 cm slice: PC run 1 found that filled the empty space under barrels and round grips, where the
  forearms really are, so launchers read 20 to 30 cm "inside".)
- **Both elbows swing round it** (`colony::arm::armClip`, `chooseSwivel`'s obstacles, tested in `ArmPoseTests`): the
  upper arm (about 10 cm through) and forearm (about 8) are tubes too; how deep they sink into the gun costs 12 per cm in
  the elbow's swing choice, against 4 per degree of wrist past its limits and 0.1 per degree of swing, so an elbow swings
  well round (up to 100 degrees) before an arm goes through a gun. The forearm's last 30% is left out, as that part rests on the grip it holds, and so is the top fifth of the upper arm (the shoulder's
  ball, where a butt in the shoulder pocket sits); a cm of touching is an arm resting on the gun. Guns only (melee is
  unchanged). Any other elbow aim swings round the gun too: the old two-handed hold (used for a moment after the float
  guard puts a weapon back in the hand, PC run 3) aimed the support elbow out to the left so the forearm crossed through
  the grenade launcher; its off-hand goal now carries the gun's shape in the right hand's space and the elbow takes the
  least swing that clears it. Cvar `Weapons.ArmClear` (0 = off, to compare).
- **A real low ready** (`Hold_Rifle` `places.ready`): the old ready put the grip 6 cm ahead of the chest, so the stock
  ran back into the arm hanging at the side. Every long gun now rests with its **butt in the right shoulder pocket**
  (`anchor: Shoulder, point: Stock`, 6 cm in from the joint, 3 forward, 3 down), muzzle 30 degrees down and 12 across,
  as soldiers carry at the low ready; it does not follow the view's pitch (only the aimed place does). The grip is
  then never at arm's length: a gun whose butt sits high above its grip (the launchers, the charge lance) hung its grip so
  far down that the arm lay straight along the tube (PC run 2), so a gun at the ready slides back along its barrel until
  the grip is 90% of the arm's length from the shoulder joint, at most 12 cm and never closer than 18 cm in front of
  the shoulder joint (72% and 30 cm pulled every grip hand into the chest, PC run 5); eased out as it is aimed. A support
  hand's grip point that misses the model by over 2 cm is seated just inside its lowest surface there
  (`HoldDraw::SeatOffOnShape`). A short gun whose grip ends under 80% of the arm's length from the shoulder joint or
  under 24 cm in front of it slides forward instead (at most 12 cm), and the arm solver keeps both arms out of the torso
  too (one capsule from `spine_01` to `spine_05`, 0.36 of the shoulder width round) while a gun's shape is given, so
  swinging round a butt never puts the forearm through the chest (PC run 7).
- **Proof**: the gun range smoke measures the drawn arms against the drawn gun's shape on every third-person frame a
  hand holds a rack gun (`HoldDraw::DrawnArmClip`): `ARM IN GUN` notes (gun, ready or aimed, arm, how deep, what the
  natural elbow would have done), `arm_in_gun` / `arm_gun_frames`, the worst per gun, and a fail over 2% of frames past
  2.5 cm. Step 16 adds close pictures at the ready from the right side and the front left (`hold_<Gun>_3p_ready_side`,
  `_ready_front`); the close-ups are taken without the HUD.

- **The gun and the arms are drawn from the same pose (2026-12-22).** The weapon is placed in `WeaponDrawSubsystem::Tick`,
  before the frame's pose is made, on last frame's hand: attached to `hand_r`, it then moved a second time with that hand,
  so a gun being raised ran one frame ahead of the arms (10 to 50 cm at 14 fps). `OnHandsFinal` now puts a pinned gun at
  the solved main hand's goal once the mesh's bones are final. `GetDrawnGun` gives the gun as that pose drew it and
  `UMakeHumanAnimInstance::GetSolvedAlpha` how much of its goal an arm took in it; the smoke measures with these two, so
  the check is the same at any frame rate and has no slow-frame allowance.
- **Seventeen big guns moved clear of the arms (2026-12-22).** With the frame lag out of the way the rest of the failures were
  real: the stock or receiver of the big guns sat where the forearm or upper arm has to be. Their `hold.places` were
  searched offline with the game's own solver (`ArmPose.cpp`), the guns' real shapes and the body's shoulder width,
  over view turns of 12 degrees each way, for the least move that keeps both arms under 2.5 cm deep, with and without
  the body pushing the gun out. An aimed gun is never turned off the line of its shot by more than 1.6 degrees; it is moved or
  rolled instead. Most moved 1 to 10 cm. The big changes: the minigun and the heavy charge blaster rest out in front of
  the right hip, muzzle down (they no longer fit under the arm); aimed, the heavy charge blaster is held out beside the
  arm and the needle gun with its butt against the ribs. Coming up to the aim (an eighth of a second) a gun may
  still brush the forearm for a frame or two; that is what the smoke's 2% is for.
- **Sixteen of them again, with the real off hand (2026-12-22, second pass).** For a gun with a real model the game takes the
  off hand, rake and grip from `assets/guns.json` (`offHand`, `rake`, `grip`), not from the def's `hold.off`: the first
  search used the def's, so on the PC the left forearm ran through the tech shotgun, charge lance, Toxbomb launcher and
  incinerator. The search now plays the smoke's own tour frame by frame (raise, burst with its recoil, lower) with the
  guns.json numbers; it gave the PC's numbers for the old holds (1331 bad hand-frames against 1170) and moved both the
  places and `offHand`. **When you move a hold, move `offHand` in guns.json, never `hold.off`.**
- **A two-handed gun leads the body only so far, and the last nine got room to spare (2026-12-22, third pass).** The PC still
  had 319 bad hand-frames, for three reasons. (1) The aimed gun swung up to 60 degrees round to the crosshair while the
  body was still turning after the view: more than about 15 degrees to the left puts any long gun through the left arm,
  more than about 30 to the right takes the fore grip out of the left hand's reach. A two-handed gun now leads by at
  most 12 degrees left and 28 right (`WeaponAimLeadLeft`, `WeaponAimLeadRight`; one hand still 60). (2) The steadied
  anchors stayed behind when a hit threw the body back; they are never more than 5 cm from the joints now
  (`WeaponDrawSteadyMost`). (3) Holds that only just passed: a centimetre of difference in the shoulder made the elbow
  choose the worse side (Hellcat rifle, charge rifle). The search now also moves the shoulder 1.2 cm each way and turns
  the view to the lead limits. The hand sat at the very top of the pistol grip on those guns; `grip` in guns.json takes it
  1 to 4 cm down along the rake, which clears the forearm of the receiver. **After changing a hold, check it with the
  shoulder moved too, not only at its exact place.**
- **Magnet gauntlets: arms nearly straight.** Their cuffs reach 36 cm back from the palm, past the elbow, so a bent elbow
  goes through the cuff. Both places keep the arms straight along the gauntlets.

## Rocket launchers at rest (sneed, 2026-12-01)

sneed: "the rocket launcher was perfect, it was on top of the shoulder; now you made it like the rifles". The arm
clearance work moved `Hold_Rifle`'s ready place to the shoulder pocket (butt in, muzzle down) and added the low-ready slide,
and the rocket launchers, which use `Hold_Rifle`, came along. `Gun_TripleRocketLauncher` and `Gun_DoomsdayLauncher` now carry
their own `hold.places.ready`, the old one (`Chest`, grip at [6, 14, -22], turned [-20, -12, 0]: the long tube's rear rests
up on the shoulder), and the low-ready slide (`WeaponReady*`) only moves a ready place anchored at the `Shoulder`. Their aim
place (sight beside the head) and the arm solver's clearance are unchanged. The grenade and smoke launchers stay held like
rifles.

## One hand at rest (sneed, 2026-12-01)

Two-handed melee weapons are carried in the dominant hand alone when nothing is happening. After 0.6 s with the weapon out
and no attack, block, finisher, clip or switch, the weapon eases (rate 2 a second) from `places.ready` to the style's
`places.rest` (low at the right side, blade down and forward), the off hand lets go and the body plays `restStance`. Any
attack or block brings the off hand back to the grip at once (rate 12 a second). Guns keep both hands, since a held gun is
always half aimed. Code: `WeaponDrawSubsystem` (`RestBlend`, `RestSeconds`), data: `Hold_TwoHandBlade`.

## Carried under the arm (sneed, 2026-12-02)

sneed: "rifles are still held wrong, it goes through the body. It's supposed to be under the armpit, not through the
body (the AK47 makes the arm go through the body!)". The shoulder-pocket low ready put the butt in front of the shoulder
and swung the gun across the chest, so the grip hand sat before the chest and the forearm sank into it (most on a large
bust, which the torso capsule did not cover).

- **`Hold_Rifle`'s ready place is `anchor: Underarm`**: `at` is where the grip hand holds (26 cm ahead, 6 in, 24 down from
  the right shoulder joint, for a 1.80 m body: before the belly), `under` the armpit (2 back, 2 in, 14 down). The gun is
  turned so its own butt-to-grip line runs back through the armpit (`HoldDraw::PlaceUnderarm`), its top up: the butt
  tucks under the upper arm beside the ribs whatever the gun's length (a long stock reaches back past the armpit, a short
  one ends under the arm), the muzzle points down about 20 degrees and a little across, and the right forearm runs
  beside the body, not before it. It stays low whichever way the view looks; the shoulder-pocket slides (`WeaponReady*`)
  no longer apply to it. The aimed place (butt in the shoulder pocket, cheek on the stock) and the rocket launchers' own
  ready place on the shoulder are unchanged.
- **The breasts are obstacles too**: while a gun's shape is given to the arm solver, each breast bone gets a ball (a fifth
  of the shoulder width across, growing with the cube root of the breasts' size, set a little ahead of the bone) beside
  the ribcage capsule, so neither arm is laid through a bust.
- **Out of the body, measured (sneed 2026-12-03: "it's still inside the torso ... further left under the arm, the left
  elbow in and a bit more to the left, fix this once and for all for all rifles and shotguns")**: the place moved back and
  out (grip 22 ahead, 1 out, 27 down; armpit point 7 back, 3 out, 15 down: the butt goes behind and under the armpit,
  between the arm and the ribs, not before the chest). Numbers alone never fitted every gun and body, so after placing it
  `HoldDraw::BodyClearance` tests the gun's own shape (the tubes the arm solver uses) against the body drawn now: the
  ribcage (a capsule spine_01 to spine_05, 0.42 of the shoulder joints' spread round) and both breasts, with 1.5 cm to
  spare, and moves the gun out to the right and a little forward until nothing is inside (at most 30 cm;
  `Weapons.BodyClear`). The left elbow is aimed at a point against the body's left side (from the left shoulder joint: 2
  ahead, 5 in, 26 down, `WeaponTuckElbow`) while carried this way, so it sits in, not out. Only places anchored
  `Underarm` (every rifle and shotgun's ready); launchers keep their own.
- **The axe and the warhammer** (Codex, batch 16) came in with their heads facing back (their blade and hammer face were
  modelled towards -Z, the game's blade edge is +Z): `importRotation [0, 0, 180]` in `assets/guns.json`, as the breach
  axe.

## Two-handers held in the fist at rest (sneed 2026-12-03)

"I'm not actually holding the zeushammer! The same problem with other two-handers." At rest a two-handed melee weapon hung
at its style's `places.rest` with the hand pinned to it; the hand often fell short or lay along the haft, open. Now, once
the rest is reached, the main hand is let go to the rest stance's own clip (the melee axe idle, a fist hanging at the side)
and the weapon rides in that fist by its grip (`HandFree` with the rest, WeaponDrawSubsystem::PinWeapon), so it is always
in the hand; an attack or a block takes it straight back up in both hands.

## The Concord rotary cannon (2026-12-28)

Its first places (grip 44 cm under the armpit, stock 40 cm under the shoulder) were never tried in the game: both hands fell
short of it by up to 15 cm in every pose (gunrange on the PC). Now it is carried before the belly by its two handles (`Chest`, like the
other big guns) and aimed with its back end low on the shoulder. Fitted in the cloud with the game's own arm solver: in none of
604 looks (ready, aimed, looking up and down, turning) does a hand leave its handle. `WeaponHoldTests` keeps every gun's grip
within the arm's reach.

## New gun models need new holds (2026-12-29)

Astra's 26 guns are longer, thicker or gripped elsewhere than the ones the holds were fitted to: for 13 of them an arm ran through
the gun (gunrange on the PC, 1171 of 13774 hand-frames). Their places (`hold.places`) and the other hand's grip (`offHand` in
`assets/guns.json`) are fitted again in the cloud against the real models with the game's own arm solver, which gave the
PC's numbers for the old places to about a centimetre. A new or remade gun model always needs this and a new pass of `gunrange`.
