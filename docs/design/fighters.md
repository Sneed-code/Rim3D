# Fighters: where to stand, whom to shoot, when to fall back

Code: `ColonySim/Fighters.h`, `Private/Fighters.cpp`. Tests: `Tests/FighterTests.cpp`, the fighter
commands in `Tests/SaveTests.cpp`. Data: `data/defs/Rules/FighterRules.json`. Task F4. It stands on
guns and bullets ([combat.md](combat.md)), cover and line of sight ([cover.md](cover.md)), health
([health.md](health.md)) and the job system ([jobs.md](jobs.md)).

A **fighter** is a pawn that fights instead of working: a colonist the player drafted, or any pawn
of another faction. Every half real second it **re-plans**: it looks for enemies, picks a target,
scores the cells around it and picks a spot. Every step it **acts** on that plan: walks to the
spot, crouches there, and when its gun is ready stands up or steps out to shoot, then ducks back.
Aiming is F2's (warm-up, spread from skill) plus F5's reaction time, leading, reloading in cover and
sidestepping slow projectiles ([aiming.md](aiming.md)). Squads, morale, raids and the colony alarm are F6
([raids.md](raids.md)): a raid squad sets its fighters' `advances`, `retreat` (fall back whatever the odds)
and `goal` (where to head while no enemy is known), routs them into `FightMode::Flee`, and the alarm makes
colonists fighters with `defending` set, in `Fight` or `Shelter` mode.

## Sides

`Faction{id}` on a pawn says its side; a pawn without one is the player's (`kPlayerFaction`, 1).
Different sides are enemies; there are no allies or relations yet (F6 brings the raider faction).
Until then `SetFactionCommand{pawn, faction}` is the dev way to make an enemy: a pawn put on another
side gets a `Fighter` at once (it advances on its enemies) and its job ends; put back on side 1 it
works again.

## Orders (RimWorld's draft, move and attack)

| Command | Does |
| --- | --- |
| `DraftCommand{pawn, true}` | the job ends ("interrupted: drafted"), the job system leaves the pawn alone, the fighter AI takes it. It stays within 10 m of where it was drafted (`draftLeash`) and picks cover there |
| `DraftCommand{pawn, false}` | back to work: the fighter state goes, the pawn stands up |
| `MoveOrderCommand{pawn, cell}` | go there and hold: the spot is the best cell within 2 m of it (`holdRadius`), so "go to that wall" ends behind the wall, not in front of it |
| `AttackOrderCommand{pawn, target}` | shoot this one whenever it can; `kNoEntity` lets it choose again |

The player can still fire by hand (`ShootCommand`) or take a drafted colonist over (U9): while
`PlayerControl` is on it, the fighter AI leaves it alone, as the job system does.

## What a fighter knows

Each fighter keeps a list of **known enemies** (`Fighter::known`): who, where it was last seen, when.
At every plan it looks at each enemy within 60 m (`sightRange`) from its standing eye height to the
enemy's eyes in the enemy's own stance (`Cover::lineOfSight`), so a crouched pawn behind sandbags
is not spotted until it stands up to shoot. Since stealth ([stealth.md](stealth.md), 2026-11-17) a fighter
that isn't alerted sees only inside its sight cone, less far in the dark and at crouched targets, and
fighters also hear shots, blows and footsteps. Friends share, but only near: a fighter first takes what
friends **within 20 m** saw or heard themselves (the newer sighting wins; what was called out is not
passed on), and doesn't look again at an enemy a friend saw in this very step. Before stealth the whole
side shared everything across the map. An enemy not seen for 300 game seconds (10 real seconds, `memorySeconds`) is
forgotten; the dead are dropped at once.

So fighters react to what their side has seen, not to what the sim knows. An enemy nobody has seen
is safe until it shows itself. (Raiders in F6 will know where the colony is from their raid plan.)

## Whom to shoot

The game design doc's rule: **the closest real threat; the downed only when nothing else is left.**
An attack order wins. Otherwise, among the known enemies: able before downed, seen this step before
only remembered, then the nearest by where it was last seen.

"Nothing else left" means nobody of the downed one's side still standing anywhere on the map, seen or not
(C25): raiders used to finish a downed colonist while another fought on out of their sight, so every colonist
downed in the year run's small raids died. RimWorld's raiders never shoot the downed; ours do once the whole
side is down.

**Turrets** (2026-11-14): the colony's turrets (anything with a `Turret` part, built and with hit points
left) are among the enemies a raider sees, remembers and shoots, as in RimWorld: a turret counts as an able
enemy about a metre tall (crouching height) and is picked by the same rule, nearest first. A raider aims at
its middle (an aimed shot at a point, `FighterSystem::fireAt`), and a bullet that hits it takes its hit
points; at none it is destroyed (and a mini-turret blows up, [defense.md](defense.md)). Only a fighter with a
gun that doesn't charge in melee takes a turret on: a raider with a club or bare hands leaves it be, and
nobody throws a grenade at one. Colonists never target their own.
Its gun shows over barricades round it (seen as at standing height, the mini-turret's muzzle being 1.3 m up),
so raiders know it is there and shoot at its middle all the same: the barricades in front take the hits until
they break (test "barricades round the mini-turret take the lancer's shots"; a lancer that wrecks the turret in the
open in under two minutes breaks two barricades and the turret within ten minutes). Raiders don't otherwise target buildings.

**Focus fire** (colonists only, C25): an able enemy within the colonist's gun range counts `focusMetres`
(8 m, ours) nearer for each friend already shooting it, itself included (so two colonists on two raiders
don't swap every plan). Three colonists facing two raiders all shoot the same one, as a player would order.

**A defender with a club waits** (C25; since real-time-combat.md every colonist, drafted too, by the colonists'
`profiles.colonists.holdsForFriends`; raiders' profile charges): a fighter the alarm called up (`defending`) that would charge in
melee doesn't run at an enemy with a gun until it is within `ambushRange` (6 m, ours); until then it
scores cover like a gunman with no range to get into. An attack order still charges (a drafted colonist did too before the combat profiles). In the
year run a colonist with a club ran 10 m across open ground at two shotgun raiders and was shot on the way. Since the
ninth pass the same holds for an enemy with a club or spear (colonists ran out one at a time 20 m to two raiders with
clubs and were beaten down), **unless that enemy is at a friend** already (within `helpReach`, 2.5 m, ours) and within
`helpRange` (20 m, ours) of the defender: then it runs in to help, so two or three fight one. **A fighter in the Flee
mode starts no swing** (a routed raider beat two colonists down on its way out after the alarm had stopped).

## Where to stand

The plan scores every cell within 10 m (`searchRadius`) that the pawn can reach, stand on and isn't
another fighter's spot (and, for a drafted pawn, is inside its leash). Doors and cells with a
building that stops sight are not spots. The score, in metres of walking each term is worth:

| Term | How | Weight |
| --- | --- | --- |
| Cover | `coverAgainst` crouched, against each of the 4 nearest known able enemies (weights 1, 0.7, 0.5, 0.35) | +8 for full cover |
| Exposed | line of sight from each of those enemies' eyes to a crouched pawn here | -6 if all of them see it |
| Can shoot | from here, see below | -6 if it can't shoot its target from here (-1 when falling back) |
| Range | metres beyond the gun's range to the target, and metres closer than 4 m | -1 a metre |
| Advance | other factions only: metres beyond 70% of the gun's range | -0.5 a metre |
| Walking | metres of effort from where the pawn is (ground and slope, divided by its Moving capacity, at least a quarter); the straight line for the first pick, the effort for the best 30 | -0.4 a metre |
| Crowding | friends' spots within 1.5 m | -3 for one right next to it |
| Staying | the current spot | +1.5, so it doesn't hop between two equal cells; +3 more while it is walking there |
| Falling back | metres from the nearest threat, up to 40 | +0.8 a metre |

The cheap terms are worked out for every cell; the 30 best get the walk's real effort; the 10 best (`refine`) then get the line of sight
checks (exposed, can shoot), and the best of those wins. Ties go to the lower cell (y, then x), so
floats alone never decide the order.

**Can shoot** (a spot at least `rangeMargin`, 1 m, inside the gun's range: a pawn stands anywhere in its cell, and
a spot at the very edge planned a shot the aimed-shot check then refused, for good) looks for a way to see the target, where it stands when it shows itself (standing up,
or lying if downed), within the gun's range, in this order: crouched here; standing here (over low
cover such as sandbags, "popping up"); crouched, then standing, from the cell beside this one on
either side of the line to the target ("leaning out" past the end of a wall). A cell beside it has to
be walkable, free of sight-blocking buildings and other fighters' spots, and reachable in a straight
step. Standing costs -0.5 and stepping out -1, so a fighter prefers the safest pose that still
shoots. Shooting at a target that is crouched behind sandbags is allowed on purpose: the sandbags
take the hits until it stands up to fire back, which is how firefights between two lines of cover go.
Seeing is not enough on its own: the shot's own line, from the muzzle in that pose to the target's chest
(`CombatSystem::shotHeights`) aimed 0.3 m low for the spread (`kFightShotClearance`, our number), has to clear the
ground and rock (`CombatSystem::trace` without pawns; buildings stay cover). The eyes are higher than the muzzle and
look at the target's eyes, so over a low crest a crouched fighter saw its enemy while every shot went into the crest:
in the year run a colonist and a raider 14 m apart on a hillside fired about 200 shots at each other in two hours and
nearly all of them hit the ground 4 to 5 m in front of the shooter. Now the fighter stands up to shoot over it, or
picks another spot. The ground check takes the target **as it stands now** (sight still takes it standing up): the
shots go at a crouched target's head over a crest (`CombatSystem::shoot` raises the aim, at most to 0.15 m under the
top of the body), so the line to that highest aim, 0.3 m low, must clear too. Before the ninth pass the plan judged
the shot as if the target stood up, and a rifle colonist fired 64 shots at a raider crouched behind a rise, 55 into the
ground. **Looking further for a shot**: when none of the 10 best spots has a shot, up to 16 more cells are tried in
score order, spread out (none within 2 cells of one already found without a shot), and the first with a shot wins if it
scores better (`kFightShotSearch`, `kFightShotSearchGap`, ours). The quick score knows nothing of shots, so the 10 best
were always the cells round where the fighter stood, all behind the same rise.

**Going by the goal.** A fighter that advances and has a goal (a raider) but has no spot it can shoot from, and
whose target is out of range from the best spot, doesn't settle where it is: scoring cells within 10 m can't see
round a cliff or a long wall, so it walks the squad's route to the goal until a spot with a shot turns up. **Held
up.** A walking fighter held up by friends for 5 steps keeps its spot (unless a friend has taken it), so
the movement system's walk-through and give-up counts can run out (a new spot starts a new walk and clears them).

**Falling back** (game design doc: "falls back when outnumbered, badly hurt or out-gunned"): a fighter
falls back when the able enemies it knows of within 35 m are at least twice the able fighters of its
side within 35 m (itself included), or when it is badly hurt (pain 35%, blood loss 30%, or Moving
at 60% or less). It then scores distance from the enemy, cares less about having a shot, and keeps
moving back plan after plan; a drafted pawn only as far as its leash. Out-gunned (weapons and armor)
waits for F6's squad strength numbers. Fleeing the map is F6's rout.

**At arm's length.** A fighter that has a gun and a known enemy within arm's length (`melee.reach` + `standGround`)
that runs **at least as fast as it does** (the defs' `stats.moveSpeed`: a wolf, not a boar) skips the scoring: it
stays where it is, stands and shoots from there (if it can shoot the target from its own cell). Walking to a better spot
with a wolf on its heels only got it bitten in the back (found by the year run). A slower enemy is still kited.

**Friends in the line of fire** (C25). A shot is planned and taken only if no friend is in its way: the line from the
muzzle to the target's chest, and a line 0.3 m to either side of the chest for the spread (`kFightFriendSpread`, ours),
must not meet a pawn of the shooter's side, or one nobody fights (a visitor, a prisoner, a calm animal), before the
target (`friendInLine`, using `CombatSystem::trace` with pawns; a cheap test first skips it unless a friend stands within
0.9 m of the line). The plan checks it for every way to shoot from a cell, so a gunman behind a friend fighting hand to
hand steps to the side and shoots from there; in a corridor one cell wide it holds its fire. In the year run a colonist
with a revolver shot at a chitinid 2.6 m away through the colonist with a club fighting it, again and again, and downed
it (seed 42, day 36); bullets are real, so friendly fire is real, and a player would never take that shot.

## Acting

Every step, for each fighter in id order (after the job system, before movement):

1. Downed, dead, off the map or controlled by the player: it stops, and forgets its spot.
   Sidestepping a projectile (F5): nothing else until it has passed. A slow projectile coming at it
   that it can still get out of the way of: it sidesteps now ([aiming.md](aiming.md)).
2. Re-plan when due (`planEvery` 15 steps). New fighters' first plans are spread over those 15 steps
   by pawn id, so 30 colonists drafted at once don't all plan in one step.
3. Mid-shot (the gun aiming or firing a burst): hold still, whatever the plan says now.
4. Walking to the spot: a path from the pathfinder queue, then the walk, upright. A pawn held up for
   good asks for a new path, three times at most, then plans again.
5. At the spot with a target it can shoot, a ready gun and its reaction time over (F5): step to the fire cell if that is the cell
   beside (a one-cell straight step), take the fire stance, check it still sees the target, that
   it is in range, that the shot's line clears the ground and that no friend stands in it, and give the aimed `shoot` order (F2's warm-up, spread
   and burst follow). Sight and the ground are checked from the middle of the cell, as the plan checked them: from
   where the pawn happened to stand in its cell a steep slope hid what the middle saw, plan and check disagreed for
   good, and a colonist 6 m below a raider held its fire for ten minutes with a shot planned every plan (C25).
6. Between shots: back to the spot if it stepped out (unless the gun is ready again within 20 steps,
   `stepBackBelow`), and crouch. A fighter that knows no enemy stands. With no shot to take it tops up
   its magazine (F5): below half with enemies about, any time it is not full when none are.

So a rifleman behind sandbags crouches while his rifle cools down and stands up through the warm-up
and the shot; behind a wall a fighter steps out past its end, fires and steps back.

## Numbers

All in `FighterRules` (`data/defs/Rules/FighterRules.json`), all ours: RimWorld's pawns don't seek
cover this way, so there is nothing to copy. The code falls back to the same values without the def.
Change them there to tune.

## Cost

Measured in the cloud, 30 drafted colonists with assault rifles against 40 raiders with rifles among
scattered walls and sandbags (`Fighters: 30 colonists against 40 raiders` test): the whole sim about
**0.35 ms a step** on average, at most 7 plans in one step, about 80 line of sight checks a plan.
At 3x speed that is roughly 1 ms per real frame on sneed's PC or less. Most of the time goes to
`plan` itself, line of sight and `coverAgainst`.

**The faction threat map (F3) is not used.** Rebuilding it for 40 enemies costs about 27 ms, more
than a few seconds' worth of all the fighters' plans, and it would be state that has to be saved or
rebuilt exactly after loading. Scoring only the cells near each fighter against its 4 nearest
threats is cheaper and needs no cache. The threat map stays for whole-side questions F6 will ask
(where is the safe side of the base, where to put a fallback line), rebuilt rarely and spread over
steps as cover.md says.

## Snapshot, saves, hash

- **Snapshot** (`ThingView`): `faction` for every pawn; for fighters `fighting`, `drafted`,
  `fightTarget`, `fightSpot` and `fallingBack`. The overseer view (U6, U8) can show the draft
  state and draw the spot; U11 can show who is aiming at whom.
- **Saves** (format 15): `Faction` and the whole `Fighter` (orders, plan, walk, path ticket, known
  enemies). A loaded fight goes on exactly as it would have (test "a firefight is the same after a
  save and load").
- Both are in `Sim::stateHash`; the commands are in replays (`Draft`, `MoveOrder`, `AttackOrder`,
  `SetFaction`).

## The tests

- A drafted rifleman takes the sandbags 5 m away, crouches and pops up to shoot.
- Behind a short wall a fighter holds the cell at its end and steps out past it to fire, then back.
- Over a low crest 4.5 m in front (1.03 m high) a fighter stands up to shoot: crouched, 12 of 13 shots went into the
  crest; standing, none do.
- Target choice: the closest able enemy; the downed one only when nobody else is left; an attack order wins.
- A raider spares a downed colonist while another colonist stands, even one over 60 m off it can't see.
- Three colonists against two raiders all shoot the same one (focus fire).
- A defending or drafted colonist with a club stays over 6 m from a shotgun raider; with an attack order it charges.
- Close fights (`Tests/CloseFightTests.cpp`): a gunman behind a colonist fighting a raider hand to hand steps aside
  and shoots without hitting its friend (before: 2 to 4 hits on the friend a fight); in a corridor it holds its fire;
  beside a colonist fighting a chitinid it never hits the friend; three colonists with revolvers beat a raider with a
  shotgun, a revolver or a mace who comes through a gap in their wall 2 to 4 m away.
- One raider against three colonists falls back (13 m in the test); one against one holds.
- A move order takes a drafted pawn across the map and it holds within 2 m.
- Three against three among sandbags and walls: saving and loading mid-fight changes nothing, and
  fighters waiting in place with an enemy known are in cover (from the nearest one) over 90% of the
  time, the game design doc's "under 10% of a firefight in the open" in its first form. F7 runs the
  real version over many seeds.
- 30 against 40: plans are spread over the steps.
- The orders go through a replay file and play back the same fight.

## Not done yet

- Squads, morale, rout and fleeing, raid plans, the colony alarm and defense roles: F6, [raids.md](raids.md).
- Team play (suppress, flank, push, fall back from what nearby friends do, no fixed squads): [team-play.md](team-play.md).
- Strafing while shooting, prone, rescuing the downed. (Diving from grenades and throwing them are F9's, [explosives.md](explosives.md).)
- Melee is F8's ([melee.md](melee.md)): fighters armed for it charge, the others strike back at
  enemies in reach, and a fighter with no gun no longer walks toward its target to get in range.
- Danger in path costs: done, [danger-paths.md](danger-paths.md) (a gunman's walk to its spot goes round open ground
  its enemies' guns cover).
- Leaning is a one-cell step: the body is in the open cell while it shoots. Finer lean (part of the
  body out) waits for hitboxes that can lean.
- Trees and plants as cover come with C2's plants in the obstacle layer; doors open and close with C5.

## Drafted orders (sneed 2026-12-05)

A drafted colonist is an RTS unit: it doesn't roam or work, and a mental break still ends the draft. Besides move and
attack, the player may give it:

- **Attack anyone or anything**: `AttackOrderCommand` takes any living pawn, its own side included, or a building with hit
  points (`Fighter::forcedBuilding`, drafted only). For a building it walks to the nearest free cell beside it and swings
  (the swing's trace takes the building's hit points, structure-damage.md), or with a gun shoots it from where it sees its
  face. The order ends when the building is down; the pawn then holds there.
- **Rescue, capture, tend, arrest**: `DraftOrderCommand {pawn, target, order}`. `JobSystem::orderDraftJob` finds the first
  work on that target any enabled work type offers that makes a job of the kind (Rescue, CapturePrisoner, TendPatient) and
  starts it; `Fighter::onJob` makes the fighter AI wait while the job system runs the job, and when it ends the pawn holds
  where it is, still drafted. Arrest sets the ArrestOrder first (a pawn on its feet only; a downed one is captured) and may
  be resisted (prisoners.md).

Unreal: a drafted colonist's right click on an enemy on its feet attacks it at once; on anyone else (a friend, a visitor,
the downed) or a building it opens a small menu of what it may do there. No red ring is drawn round drafted pawns.

## Hostile response (sneed 2026-12-05)

Per colonist, set from the selected colonist's "Hostiles" button: **Attack** (FightResponse Attack, the default: the alarm
calls it up by its defense role and stands it down when the threat is gone, and it goes back to work), **Flee**
(FleeOnSight: the alarm sends it to shelter whatever its role) or **Ignore** (it works on through the alarm and when hit).
A "work here" order (ForcedWork) beats the response: a colonist called up but not drafted leaves the fight for it, and the
alarm leaves it be until the order is done. Unarmed colonists with no defense plan still shelter (unless set to Fists).
