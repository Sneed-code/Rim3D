# Flight

sneed, 2026-12-23: harpies fly, fight and carry people off from the air, realistically, with real motion capture where there is any. One
rule for every creature with wings of its own: a Things def or a lineage gene with a `flight` block flies; nothing in the code knows a harpy.

RimWorld's flyers only hop over obstacles, so every number here is ours (`FlightRules.json`, and each creature's `flight` block).

## The rule (`Flight.h`, sim)

A flyer is a glider with a motor.

- **Lift and drag.** Speed, how hard it turns and how fast it climbs decide how much it must beat its wings (`flap`). Slower than its stall
  speed it has to hover, the dearest flying there is. Weight carried (gear, a man) costs climb and speed.
- **Breath.** Beating the wings tires it, gliding rests it a little, standing rests it well. Spent, it sinks and comes down.
- **Turns** are flown by banking; the bank follows from the speed and the turn.
- **A dive** is an arc that ends level at its target, so its speed comes from the height it gives up and carries it up again. The path is
  set 9 steps before the blow: until then it follows its target, after that it can be sidestepped.
- **Shot in the air:** a hard hit makes the wings miss; a very hard one, or being downed or killed, turns it into a thrown body
  ([thrown-bodies.md](thrown-bodies.md)) with the speed it had. It falls, bounces and is hurt like anybody else.
- **Over and round things.** It keeps clear of the ground, roofs, trees and the floating rocks ([sky-rocks.md](sky-rocks.md)). Bound for the top of a
  rock from below, it goes out from under it and climbs round its side. It lands on open ground or on a rock's top, which is a map level.

## Up for work

A colonist with wings goes up to the floating tops for work, and down again, by itself. While the job system decides for it, `Regions`
is told how far its wings take it (`FlightSystem::airReach`, through `WayOver` in sky-rocks.md "Ways up and home"), so `canReach` is true between the ground and a
top when the climb and the way together take at most `workBreath` (80 %, ours) of a full breath and it is no more than
`workTrip` (500 m, ours) off. `canWalk` is the old test, and paths use only that. For everybody else nothing changes: such
work is never offered, so nothing fails. Work on its own level comes first (60 m in hand, ours).

`JobSystem::setOut` then plans the trip instead of a path (`Job::walk` 3): out from under a roof first, wait for breath,
leap, fly, land on the nearest open spot the place can be walked to from (`planTrip`, `travel`). What it carries weighs
on the climb. If its job ends on the way it comes down where it can (`settle`). A place under a rock is reached over a clear spot
beside the rock, kept until it is below it (`rockUnder`). Out of breath over a rock, it lands on the rock's top and rests.


## Losing a wing (sneed, 2026-12-24: a harpy may lose one, live, and never fly again)

`HealthSystem::setWings` gives any flyer two wings that can be hurt (`zones.wing` in `Rules.json`). A blow at the trunk or an arm meets a wing instead now
and then: seldom while they are folded, over half the time while they are spread (`wingShareFolded`, `wingShareSpread` in `FlightRules.json`).

- A wing has 30 hit points; the body feels 40% of what the wing takes. Past zero it is broken: no flying until it mends, which it does by itself like any body zone.
- An edge or a bullet that goes well past that (a quarter more) takes it off. The wound bleeds and hurts, but losing the wing never kills by
  itself. It does not grow back, and `Flight.h` `canFly` is false for good: she walks, and fights on foot.
- In the air she drops as a thrown body, by the same rule as any other flyer that is shot down.

RimWorld has no wings to lose, so these numbers are ours. On screen: `ASimPawnActor::ThrowTornWing` throws the real wing, cut from the drawn one
(`GoreTearWing`), and the wing left on the skeleton folds away into the shoulder (`FPawnFlightNode::bLost`).

## A hurt wing (2026-12-25, with the Serpentrix and the Buteos)

A wing shows how hurt it is, on every winged race, and closes again as it mends. The sim sends each wing's hurt with the pawn (`PawnView::wingHurt`, 0 to
100); `ASimPawnActor::SetWingsHurt` hands it and a number of the pawn's own to the wing's material; `WingWoundShader.h` does the rest per pixel. Nothing
is painted, stored or spawned, so it costs nothing for a whole wing and next to nothing for a hurt one.

- **Leather**: bullet holes with short splits and long rips that run along the fingers, as skin does; now and then one right out through the free edge.
  You see through them. Raw wet rim, blood soaked in round it, less light through the skin there. Where thick scales lie on a bone it is a gash, not a hole.
- **Feathers**: gaps from where the blow went in back through the edge, each feather broken at its own length; others gone, broken off or bloody at the root.
- **Arm**: blood in patches, more the more it is hurt.
- A torn-off wing on the ground is drawn at its worst. Feathers fly only off feathered wings.

A new kind of wing needs only `HarpyArtHurt` and one of these shapes in its own material.

## Attacks

| Attack | What happens |
|---|---|
| Talons | A dive, feet first. Its momentum is shared by weight: the target is knocked away, the flyer loses speed |
| Weapon | It sweeps past beside the target (`passBeside`, 0.6 m to its left, so the weapon hand is next to them and no body goes through another), the near wing held up clear, and strikes with what is in its hand, harder the faster it goes |
| Grab | Only somebody down, stunned or with broken poise. It takes hold and stays over them for 1 s (`gripSteps`), then climbs and flies at half of what it could with them (`gripSlow`) until it has its height, or for 10 s. It lets go at 7 m or after 13 s, unless its people carry captives off (harpies.md). The one held can kick free; hurting the flyer makes it let go. Too heavy a target can't be lifted |
| Stones | Dropped from above, led by the target's walk |

`FighterFlight.cpp` picks among them, moves about like a crow between dives, breaks off to rest when tired, and comes down to fight on foot under a roof.

### Like crows

sneed 2026-12-26: "fliers harpy etc also fly around like crows with ranged weapon and even melee try to flank their target going behind sometimes but
it has ai". One rule for everything that flies and fights, now and later; numbers `crow...` in `FlightRules.json`.
- `flyAbout`: never an even ring. Every 2 to 3 seconds it makes for another place round or over whom it fights: another side, near or far, high or
  low, another pace. The places come from the clock and who it is (a hash, nothing remembered or saved), so no two flyers move alike.
- With the weapon up it goes past them on the side it is already on, so that they stay before its chest.

### Round behind them

- Before a dive at somebody on their feet it draws from where: `behindShare` (45%) behind them, `flankShare` (35%) their side, the rest as it comes.
  `flyRound` takes it round outside, by the shorter way with the fewest of their friends below, and only then it dives.
  They turn to look: after `roundSteps` (10 s) it comes as it is.
- In a crowd it doesn't insist on one: whoever else is ahead of it with their back turned will do (`flyUnseen`). In the 100 a side battle about 85 of 100
  dives come from behind or the side (12 to 24 dives in 80 s).
- Who is struck from behind dodges far less (`dodgeBehind`).

### Aiming on the wing

A gun or a bow is aimed whichever way it flies, to `fireArc` (about 90 degrees) either side of its heading; further back its own wings are in the way, so it doesn't fire
there. `FighterSystem::flyAim` says at whom, from the moment they are in reach, not only for the shot; `ThingView::flying.aims` carries it out.
`FlightPoser` does the rest over the flight as it was approved (aim 0 changes nothing): the hips hang a little steeper, the back bends and turns to them, the
head looks along, both arms bring the weapon to the line (`poseAimArms`: long gun, pistol, bow), and the wing on that side beats higher so that no
feather sweeps through the barrel. `FlightFlow` eases it up, across and down. In the game the hands and the weapon take that line (`GetFlightAim`).

### Limp

sneed 2026-12-26: "make sure when dead etc too they have weighted ragdoll physics etc and relaxed arms joints etc so its not rigid". Shot out of the air it is a
thrown body in the sim and the weighed physics body of everybody else in the game. Its wings are no part of that body, and used to fold
neatly shut. Now `WingLimp` (`RestPose.h`) has them for anybody down or dead: shoulder, elbow, wrist, the outermost and the innermost feather
(or finger) hang by their own weight, trail in a fall, are flung about as the body rolls, and lie down on the ground there is, never through it
or the back. They come to rest with the body and cost nothing after that. Getting up, the ordinary folded wings take over in 0.7 s.

### In its arms

sneed 2026-12-24: "when they capture people its with arms". A flyer whose `flight` block has `arms` instead of `talons` (Serpentrix, Buteos)
comes down beside whom it wants (`FlightSystem::fetch`), kneels and gathers them up over 2.6 s (`armsSteps`), leaps, climbs as slowly as a harpy with
a load, and lays them down gently over `laySteps`. Who can be taken, how they are freed and what makes it let go are the harpy's rules. Its hands are full:
no blows, no stones. A faction's `takes` says whom its raiders carry off: "men" (harpies), anything else means anyone but the protagonist.

`ArmsHold.cpp` works out the hold from both bodies: one arm under the back, the other under the knees, the held one against the belly, their
near arm across their own belly. Size and girth of both move them out, so nobody goes through anybody from the smallest to the largest
(`WingRaceTests.cpp` "held in both arms": six pairs, three ways to lie, every frame).

sneed 2026-12-25, the same for any two sizes and for any carrier, winged or not:
- **Flat palms** ("palms up flat", "flush with the back"): each hand lies square on the skin of the slice of body it holds (`holdPalm`), wrist bent, fingers
  along it and away. It comes in at the near side and slides under only as far as there is room over the ground and the arm reaches, never past the
  middle, so no fingers come out beyond the back or up between the legs.
- **Eased flat first** ("could be in any position so they have to be gracefully laid flat"): `HoldFrom` is how they lay. Up to `kHoldTouch` the carrier
  kneels, stepping back if there is no room (`HoldFrom::room`); up to `kHoldFlat` it turns them onto the back, shoulder first, hips after, legs drawn
  straight, by the shorter way round, the head to its nearer shoulder; then the hands go under, and from `kHoldRises` on it stands up.
- **Never a rigid doll**: the head hangs back, the far arm and the shins hang straight down, and `HoldSway` swings them after every step, turn and wing
  beat, each no further than its joint goes and never in against the carrier. Drawn by `BodyCarryArms.cpp`; the smoke phase is `flight_arms`.
Who carries this way on foot: [pawn-carry.md](pawn-carry.md) "In both arms".

### Nothing on the back

sneed 2026-12-24: winged people "dont wear backpacks / jetpacks etc cos of wings". One rule for every pawn with a gene's `flight`: apparel worn on the back
(packs, jump packs, gliders, parachutes: `CombatSystem::onBack`) can't be put on, is never handed out with a spawned pawn, raider or trader, and comes
off if wings are gained. Long weapons ride on the hips and no shield is slung.

## The body in the air (`FlightPose.h`)

One function from the flight's numbers to a whole pose: speed lays the body down, hovering stands it up, turns bank it, each stroke lifts and drops
it. A landing brings the feet forward, a take-off crouches first. Over that lie two recorded moves (`FlightClips.json`, made by
`tools/harpy/flight_clips.py`): a karate kick for the feet (CMU 135_04) and a sword cut for the weapon arm (CMU 02_08). They are timed to the sim's
blow, and the body comes round for them and goes back to flying. The wings are 19 bones a side; every stroke folds them on the way up.

In the game: `FPawnFlightNode` puts the pose on the skeleton before legs, suits, arms, hair and soft parts are worked out, so any body and any
clothes work as on the ground. `UHarpyWingAnimInstance` poses the wings. Someone in the talons hangs by the upper arms as a live ragdoll (`SteerTossed`).
The preview films use the same C++.

### Leather wings, a person's feet, tails

`FlightPoseIn::wings` picks feathers or leather, `human` a person's feet instead of a bird's, and `FlightTail` moves any tail in the air
([serpentrix.md](serpentrix.md)). A gene's `flight` without `talons` flies without diving grabs and kicks ([buteos.md](buteos.md)).

### Soft flight

sneed 2026-12-23: the flapping "more fluid and a bit slower like a wave", the body "a bit more relaxed", the glide left alone and the first flight kept.
`FlightPoseIn::soft` is the new one; without it the pose is the first one to the last bit. In the game: Settings, "Harpy flight: First / Soft / Most fluid" (`Pawns.SoftFlight` 0, 1, 2; 2 is the default since 12-24).
- Each stroke starts at the shoulder and runs out to the tips (`wingWave`): every part and feather is at its own moment of the beat, the tip about a
  quarter beat behind. No corners between down and up. The drawer keeps its own slower beat (`softBeat`, two thirds of the sim's), so nothing in the sim changes.
- The body hangs loose: the beat runs down the back, hips, knees and ankles follow each other a little late, the arms hang at the elbows, the hips
  swing out of a turn. All of it fades out for a blow, a leap or a landing. Gliding, the wings are as before.
- The stroke goes further up than down (`kSoftHigh`) so that the feathers clear arms, legs and spear; measured over a flight: under 1 cm of a feather's tip.

### Fluid flight

sneed 2026-12-24: "one more pass ... more fluid motions slightly more (i will pick of best)", for every motion in the air, with a lift-off and a landing of
its own. The soft flight above is kept to the last bit. Here the drawer keeps a `FlightFlow` for each flyer; each time: `follow`, `FlightPoser::pose`, `settle`.
- `follow` eases what the sim shows (effort, bank, slope, pitch, spread) with springs, so flapping runs out into the glide, and gives each stroke its own
  size, pace and lag (`stroke`: by the flyer and the count, nothing by chance). What hangs or bends comes after: legs and hips swing past a turn, wing tips give.
- `settle` lets the finished pose come after itself by a few hundredths of a second, most at the feather ends; not on the ground or at a blow.
- Lift-off (`FlightSwing::crouch`, `thrust`): the knees bend while the wings go up, the legs push off as the first big stroke comes down, then trail.
- Landing (`landing`, `touch`, `stand`): it leans back into the brake with its legs ahead, sets its feet under itself, the knees give, it stands up and
  the wings fold. A shaft in the hand is stood upright meanwhile, clear of the wings (`upright`). In the game this has the body for 0.9 seconds
  unless the pawn does something else (`PawnFluidStandSeconds`).
- The feet (sneed 2026-12-24: "when it lands the toes curl down and naturally fluidly go flat ... rather than being locked like they're walking already"): in
  the air they hang from the ankles with the toes curled. The toes open a little for the ground, the claws touch first with the heel still up, then
  the toes lie down one after another (middle, inner, outer, hind: `kFlowLies`), the right foot just after the left, spread a little under the weight, and the heel
  comes down. A leap is the other way round: heel first, middle toe last (`kFlowLeaves`), then they curl. Meanwhile the feet keep to their places and
  no claw goes into the ground (`poseFootLow` knows every joint; `poseReach` bends the legs to it).
- The ground as it lies: `flightPoseGround` gives the slope under her and how far the ground falls away under the toes' ends. Soles lie along the slope,
  one knee bends more where one foot is higher, and past an edge the toes close round it; the same for any landing place. A nest has no height of its own in
  the sim, so on one the feet go by the rock under it.
- A weight taken pulls the body down and one let go sends it up (`bob`); a hit throws it over, one wing gives and a stroke is missed (`hit`, called by
  `ASimPawnActor::PlayHitReaction`).
- To look at it for another creature or game: `FlightTests.cpp` "in the fluid flight everything eases" plays a whole flight without a sim.

### The whole body leaps and lands

sneed 2026-12-24: "for all fliers (do the same thing) their arms are involved in the landing take off fluid motion etc not just stiff, rigid, same with head
torso subtle movements". One rule in `FlightFlow::follow`, for harpies, Buteos, Serpentrix and whatever flies next; the wings, the feet and the flight itself
are as they were.
- Leap: the arms go back as the knees bend, are thrown up ahead with the push while the back arches and the eyes go up, and come down and out with the
  first stroke.
- Way down: arms out for balance, feeling each braking stroke, then hands and eyes to the spot where it lands.
- Touch: the arms swing on ahead, out again as the knees catch the body, then to the sides. The back rounds, chest and hips give to the foot that
  takes the weight first, the head stays level over them and comes up last.
- These are only goals. A spring for each arm, the chest, the hips and the eyes follows them (`FlightSwing::back`, `fore`, `aside`, `drag`, `bow`, `twist`,
  `tilt`, `look`), so they swing a little past and come to rest, the two arms never quite together. Arms go along the arc (`swung`), never through the shoulder.
- A hand with a weapon does a third of it, arms over a load a fifth, and a blow has them to itself.
- Test: `FlightTests.cpp` "arms, chest and head leap and land", for both kinds of wings, both kinds of feet, armed and not.

## Giving another creature wings

A `flight` block on its def: `bodyKg`, `glideSpeed`, `glideRatio`, `climb`, `liftKg`, `carryKg`, tiring and resting seconds, cruise height. The movement, attacks and
falls then work. An animal model needs a `Fly` clip, and is better with `Glide`, `Hover` and a one-second `Dive` that ends in its blow: `ASimAnimalActor` then draws it from
`ThingView::flying` by itself (first used by the [Gutterfiend](gargoyles.md)).

Tests: `FlightTests.cpp`. Smoke test: `flight`.
