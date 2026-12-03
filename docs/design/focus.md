# Focus, footwork and fight responses

The player's lock-on was rebuilt Elden Ring style on 2026-11-18: see [lock-on.md](lock-on.md), which wins where the two differ.

sneed, 2026-11-17 (thread "Add focus lock and smart melee AI"). Builds on [real-time-combat.md](real-time-combat.md),
[melee.md](melee.md), [fighters.md](fighters.md) and [body-motion.md](body-motion.md). All numbers are ours (Dark Souls
and WoW have none to copy) and live in `data/defs/Rules/MeleeRules.json` and `FighterRules.json`.

## What sneed asked for

- **Focus like Dark Souls**: pawns face the enemy they fight. The player locks on in third person with **Tab**, which
  cycles to the next nearest target like WoW; **middle mouse** locks on or lets go (sneed 2026-11-18; was F1, which also hit Unreal's wireframe view); a game setting turns lock-on off. Focus makes melee
  easier: the swing goes at the centre of the focused body.
- **Smart melee movement**: fighters don't stand still. They follow an enemy that runs and move round a bit between
  blows without hurting their attack, varying with who they are.
- **Blows at the downed** aim down at the body (poke, smash, hack).
- **Faces**: a brief pain face when hit; an angry face while wielding a melee weapon in a fight.
- **Fight responses**: a pawn set to flee does so as soon as it spots an enemy; the combat range has some that flee when
  attacked, some on sight, some that don't, some that fight back with fists.

Stealth (what a pawn can see or hear) is the "Add stealth, sight and alerts" thread's. Fleeing on sight uses whatever the
fighter knows (`Fighter::known`), so it follows that work automatically.

## Focus (sim)

State is on the `Melee` component (melee save section 4): `focus`, `focusPlayer`.

- **FocusCommand** `{pawn, target, mode}`:
  - `Set`: lock on to `target`, any living pawn within `focusBreakRange` (25 m).
  - `Next` (Tab): the pawns within `focusRange` (20 m), never its own side; enemies first (another side that isn't a
    visitor or prisoner, or a mad animal), and only others if there are no enemies; nearest first, with pawns more than
    60 degrees off its facing counted `focusBehindFactor` (2x) as far. Picks the one after the current focus, round again.
  - `Clear` (middle mouse while locked on): let go. Fails if not focused.
- A focus lets go by itself when the target dies, leaves, changes level or goes beyond 25 m (the AI's beyond
  `aiFocusRange` + 2 m), or the pawn is downed. A downed target keeps the focus (to finish it).
- **Facing** (`MeleeSystem::faceFocus`, after the combat step): every focused pawn faces its focus, so it walks sideways
  or backwards facing it (strafing). Not while aiming a gun (it faces its aim). **In a roll** (sneed 2026-11-24, no snap
  round at the end): the path is the roll's, but the body's facing curves from the roll's way to the focus over the last
  three quarters of the tumble and the recovery (`MeleeSystem::steerRoll`, eased in and out, about two thirds of a second), so it faces the
  focus on the step the roll ends. The same runs for every pawn's roll: an AI's dodge with no focus turns to whoever it
  dodged (`Melee::threat`). An AI's gun in hand doesn't turn (free aim); the player's does, facing the focus (lock-on.md, 2026-12-03).
- **The fighter AI** locks a fighter with no gun on to its target when it is within `aiFocusRange` (8 m), in Fight mode,
  not falling back or fleeing; it lets go otherwise or when it stands down. Never over a focus the player set.
- **The player's swing** (`MeleeCommand` with no target, `MeleeSystem::playerTarget`): the focus if it is in reach, so the
  blow goes at its centre whichever way the camera looks; else a body on the ground in reach within 60 degrees ahead; else
  straight ahead as before.

The lock-on **setting** is Unreal-side: with it off, Tab and middle mouse send nothing (the controls thread adds the keys and the
checkbox: `FocusNextTarget`, `EndFocus`, `Rim3DKeys::IsLockOnFocusEnabled()`).

Snapshot: `focusTarget`, `focusPlayer` (the lock-on camera follows it, a marker on the target).

## Footwork (sim)

`MeleeSystem::footwork`, called by the fighter AI's melee step when its victim is in reach and it is not swinging: between
its own blows, or while it waits out a raised guard. At most one choice every `footworkEverySteps` (0.8 s):

1. **Back out of a blow it can't stop**: the enemy is winding up at it while it is recovering from its own swing (after
   the punish window right after the swing, which stays open) or its guard is broken: sometimes (`backShare`, half the
   footwork chance) a step back of `backMetres` (0.6 m in 0.4 s). Stepping back every time made three-on-three fights
   last three times as long.
2. **Too close** (under `crowdedShare` of its engage distance): a step back to it.
3. Otherwise **maybe a step round** the enemy (`circleMetres` 0.6 m in 0.6 s), pulled to the distance it fights at, the same
   way as last time or the other way (30%), never into a friend's line of fire at the enemy (and not at all while a friend
   is aiming at it). The chance is `circleShare` (0.6) of the footwork chance: 35% at Melee 0 to 80% at Melee 20, +20%
   Nimble, half for a reckless side (raiders press), times its Moving (a hurt leg keeps it still).

A gunman whose friend steps into its line while it aims ends the shot and lines up again.

Moves go through the body motion system (`push`, collision sweeps, never through walls or bodies), and it still swings the
moment it is ready: footwork never delays a blow. Snapshot `footwork` is true while it steps (Unreal plays a strafe or back
step from the velocity, facing the focus).

**Following an enemy that runs**: a fighter that swung at an enemy within `chaseSeconds` (6 s) follows it even when its
side otherwise holds back for friends (the colonists' ambush rule). Raiders always charged.

## Sprinting and the focus HP bar (sim)

sneed (later the same day): enemies that flee sprint, and enemies running in to melee sprint. `FighterSystem::sprinting`:
an AI fighter walking a path sprints (`Sim::pawnSprinting`, at RimWorld's 4/3 `sprintSpeedFactor`) while it is routed, heading for
shelter from enemies it knows of, falling back or fleeing by its response with enemies known, or charging in to melee
with no gun at a target between `sprintChargeMin` (3 m) and `sprintChargeMax` (30 m). Never the player's pawn (its keys
sprint). Snapshot `sprinting`.

The HP bar top-middle of the screen for the focused target: snapshot `lowestPart`, the health of its worst body part 0
to 1 (a body zone for people, its most hurt part for animals), filled for pawns the player is focused on and the
player's own pawn.

## Blows at the downed (sim)

A swing at a downed or prone target sets `Melee::low` (snapshot `meleeLow` while the swing is under way). The strike already
aims at the body's aim point on the ground, and the swing plays a downward clip through the body motion system
([body-motion.md](body-motion.md): the clip's root path moves the body, timed so its blow lands on the hit step): a stab
down for knives and spears, an overhead smash for clubs and hammers, a hack for blades and axes, a stomp for fists.
`MeleeRules.lowAttacks` lists the clips by attack style or by weapon def name (a weapon's own list wins); they pass the
same short-and-quick filter as the usual swings, and a weapon with none measured swings its usual clips
(`MeleeSystem::lowAttackClipsOf`). Unreal needs nothing new: it plays the snapshot's `motionClip` as for any swing.

Clips (Mixamo, free): club and hammer `Motion_Club_Downward` (the axe pack's downward attack, already measured); knife
`Motion_Knife_Stab_Low` ("Stabbing", rear hand reverse grip, Target Height 0); spear `Motion_Spear_Stab_Low` ("Bayonet
Stab", Height 0); one-hand blades `Motion_OneHand_Hack_Low` ("Sword And Shield Slash", the downward one); two-hand blades
and axes `Motion_TwoHand_Hack_Low` ("Great Sword Slash", the downward one); fists `Motion_Unarmed_Stomp` ("Stomping").
All five were imported and measured on the PC on 2026-11-18 (`assets/motion_clips.json`; the stomp's blow is the right foot's fastest moment, measured in Blender): 1.25 to 1.6 s, blows 0.43 to 0.75 s in, at most 0.46 m of hip travel.

## Faces (Unreal)

A pain face for 0.6 s on every hit that reaches a body or its armour (`ASimPawnActor::PlayHitReaction`, so every
ProjectileHit and landed MeleeHit), and an angry face while the pawn fights hand to hand: swinging, blocking without a
gun, locked on without a gun in its hands, or in a fist fight, held 4 s after the last of those so it does not drop
between blows (never while downed or dead). Pain wins over anger while it lasts. They ease in and out (pain 0.06 s in,
0.2 s out; anger 0.3 s in, 0.8 s out).

They are the creator's own "In pain" and "Angry" expressions (`PawnExpressions.h`), laid on the MakeHuman body's
`Face_<Unit>` morphs (the creator bases already carry MakeHuman's 34 expression units, makehuman.md "Facial
expressions") over the face it had before, which comes back when they fade; the skin's wrinkle map (custom primitive
data 8 to 11) furrows the brow with them. A MetaHuman face has no such morphs and shows nothing.
`GetPainFace`/`GetAngryFace`/`GetPainFacesShown` for tests.

## Fight responses (sim)

`SetFightResponseCommand {pawn, response}`, kept on `Melee::response`:

| Response | What it does |
| --- | --- |
| `Attack` | as before (the default) |
| `Fists` | charges like a brawler, with its fists if unarmed; a working colonist hit by an enemy fights back unarmed |
| `Flee` | hurt by an enemy, it runs (falls back away from enemies) for `fleeResponseSeconds` (20 s), never swings or shoots meanwhile; a working colonist runs for shelter even armed |
| `FleeOnSight` | as Flee, and also whenever it sees an enemy within `fleeSightRange` (40 m), renewed while it keeps seeing one |

The arm's-length "stand and fight" rule does not hold a fleeing pawn. Snapshot `fightResponse`.

## Unreal (built on the controls thread's key list)

Built (2026-11-18):

- **Keys** (`UProtagonistSubsystem::UpdateFocus`): in direct control, `FocusNextTarget` (Tab) sends `FocusCommand Next`,
  `EndFocus` (middle mouse) sends `Clear` when locked on, else locks on like Tab; nothing with Settings > Controls "Lock-on focus" off, and turning it off while locked on
  lets go. F1 is key help; DefaultInput.ini clears the engine debug keys (F1 wireframe, F2 unlit, F5 shader complexity). The overseer switch is O.
- **HP bar** top middle, under the clock (`DrawFocus`): the target's name (`Sim::feedName`: a colonist's or raider's name, a named animal's, a spawned pawn's `PawnLooks::name`, else its kind) and a red bar of
  `lowestPart` with the percentage.
- **Marker**: a small dot on the target's chest (low over a body on the ground), `GetFocusPoint`.
- **Camera** (`AProtagonistPawn::FollowFocus`): the view turns to keep the focus ahead, 360 degrees a second in third
  person (the mouse only tilts it), 100 in first person (the mouse still turns, the focus pulls back). Not while aiming a
  gun. Through a roll it keeps following, softer (half the turn rate, 0.2 s), so there is no gap to swing across after.
- **Bodies**: every focused pawn's actor faces the sim's facing while it moves (`ASimPawnActor`), so it strafes and backs
  off facing its enemy; the walk blends play from the velocity.
- Smoke test `melee`, phase `focus`.

Still to do: a strafe check by eye. Faces and downward blows: see above (built 2026-11-18, compiled on the PC: smoke tests melee and gunrange pass, the pain face seen on a hit target).
