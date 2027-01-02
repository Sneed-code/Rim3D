# Riding: animals and vehicles

sneed 2026-12-22: "i want horses riding etc (and other things for pawns) to be a thing and pawn ai on motocycles vehecieles
etc. they should be able to shoot off them. (melee is another matter we wont do that yet)".

RimWorld rides only in caravans, so everything here is ours except the horse's own numbers (`Horse` in
`data/defs/Things/Animals.json`). Rules: `data/defs/Rules/RidingRules.json`. Code: `Riding.h`/`.cpp` (who rides what, the
player's reins, getting on and off, trips), `FighterRiding.cpp` (fighting from the saddle or the wheel), `SimRiding.cpp`
(commands, raids, snapshot). Tests: `Tests/RidingTests.cpp`.

Calling your own mounts: [mount-calls.md](mount-calls.md).

## What can be ridden

- **Animals** with a `riding` block on their def: horse, dromedary, elephant, utahraptor, T-rex. `seatHeight` is where the rider's hips are,
  `reach` how close to stand. Only grown, healthy, tame animals of your own side, one rider each.
- **Ground vehicles** (`vehicles.md`): the wheel, and the extra places in `aircraft.seats` (x ahead, y left, z up, metres):
  the motorcycle's pillion and the buggy's second seat.
- Horses live wild in six biomes and are tamed like any other animal.
- **Utahraptor** (ours): the raptor to ride. The 75 kg raptor is too small to carry anyone; this is the same model at a real
  utahraptor's 5.2 m and 420 kg, green, a little faster than a horse. Rare in the tropical rainforest, wildness 0.85. A third of
  the savage clan's mounted raiders come on one.
- **T-rex**: the seat is 5 m up. It is in the hardest taming tier (`husbandry.md`), and it is won over by food (ours): the
  handler needs Animals 10 (`race.tameSkill`), it takes one meal every quarter of a day at most, and each meal it took adds
  2% to the next try (`race.tameTrust`), on top of the tier's 15% at Animals 10. That is about four meals. A failed try can
  make it attack, as with any dangerous animal. The rule works for any animal with those two fields.

## How it works

- **On an animal the pawn stays the mover.** Paths, walls, sight and orders are the pawn's, at the animal's speed; the
  animal is kept under it. It walks, runs and gallops (`everyday`, `run`, `gallop` times its own speed). A gallop spends its
  wind (25 s) and slower going brings it back (40 s).
- **A vehicle drives itself** (`AircraftSystem::drive`) and the driver's path only steers it. Passengers are carried.
- **Falling.** The horse shot from under a rider, the rider downed, a crash or a roll: the rider is put on the ground beside
  it, hurt above `hurtSpeed`.
- **Trips and raids:** see "Long ways".

## Long ways

sneed 2026-12-27: "pawns / npcs etc can do something similar too. this is to enhance mobility over long ranges ... make sure they
dont trample run people over with their ai (unless thats deliberate for an enemy) they'd still dismount for combat with
exceptions when its a mechanized attack or told otherwise". Tests: `Tests/LongRideTests.cpp`.

- **Colonists** ride or drive by themselves to a job over `tripMin` (90 m) away. A free mount within `tripNear` (14 m) they walk to.
  Otherwise the nearest within `tripCall` (140 m) comes to meet them on their way, to a place where both get there at about the same time
  and enough of the way is left (`RidingSystem::askFor`, `MountCallSystem::ask`); at most `meetMost` (12) at once. They get off by the
  job. The player's own mounts stay out of it. `RideAction::AutoTrips` turns it off.
- **Guests, traders and lone travellers** who come in from the map's edge ride in with `travelChance` (0.6): on horses, or from
  Industrial times on also on motorcycles (`travelWheels`). The whole party or nobody; not over `travelMost` people, not those with wings, not
  with slaves, not on a map under `travelMapMin` metres. They get off when they are there. What they came on (`OwnRide`) waits, comes
  when they have far to go, and leaves with them. The people who live in a town stay on foot.
- **Raids.** A faction's `raidMounts` says how often and which share comes mounted: horses for pirates, outlanders and clans;
  motorcycles and buggies for pirates and outlanders in raids of 900 points and up. Those on wheels are a mechanized attack, and so are
  `mountedAttack` (0.35, or `raidMounts.attack`) of the bands on horses: they stay up (`Rider::stay`). The others ride in and fight on foot. A band without
  such riders may have ridden here all together, like guests.
- **Off to fight.** Within `fightOff` (35 m) of the enemy, or the reach of their gun if that is more, they get off, unless it is a mounted attack,
  the player drafted them, or the machine is the weapon.
- **Nobody is run over.** Whoever rides or drives without the player brakes for people in the way and for those about to step into it
  (`yieldTo`), waits up to two seconds, then goes past at a walk; and if they touch all the same nobody is flung. Only a mounted
  attack, a drafted rider and one fleeing from a fight ride enemies down, and only enemies (`ridesDown`).

A mount or vehicle that runs into someone flings them and loses speed by their weight; one that stops dead throws its
riders: [thrown-bodies.md](thrown-bodies.md).

## Shooting

- From an animal, a passenger seat, or a wheel whose machine has no gun, the pawn shoots its own gun, never a melee weapon.
- Aim is multiplied by the pace (`aimWalk` 0.95, `aimRun` 0.8, `aimGallop` 0.6) or the seat (driver 0.75, driver with a
  two-handed gun 0.55, passenger 0.95).
- It can shoot as far round as `arcMounted` 150°, `arcPassenger` 150°, `arcDriver` 80° either side of straight ahead. The
  player's shots outside that are refused.
- **The AI** rides in to a share of its gun's range, circles there while it shoots, breaks away from anyone with a blade
  close by (`meleeOff`), and rides off when hurt. Riders whose guns can't be used from there get off.

## The player

F beside a horse or a free seat gets on, F or the Get off key gets off. On a horse, WASD is by the view: it comes round to
the way asked for, and Sprint gallops. In a vehicle WASD is along the nose. Right mouse aims, left mouse shoots the pawn's
own gun. No rolling, cover, crouching or grenades while riding.

## On screen

`RideDraw` decides who is seated, whose gun is up and how far the chest turns. `ASimAnimalActor::GetRideSeat` gives the
saddle: the sim's place and heading, moved with the animal's back bone. `FMakeHumanSeatNode` puts the hips there, keeps the
legs at the animal's sides and shares the turn over the back, so a rider shoots sideways with its legs forward. Hands hold
the reins or the bars unless the gun is up. Models say where to sit with `rider` in `assets/animal_art.json` (metres at the
model's own size: `seatM`, `footM`, `handM`, and the `bone`); without it the def's `seatHeight` is used.

The horse is the Akhal-Teke stallion by Animal Animator (CC BY 4.0, may be shared with credit). It came with a trot, a gallop
and chewing; `tools/animals/wild_prep.py` makes its walk out of its own trot (`fourbeat`) and bows its neck to graze.
`tools/animals/coat.py` (art step `animal-coat`) then gives it its coat: the dark smears of the original colour map go, short
hair is drawn along the lie of the coat on a 4K map (0.9 mm a dot), and hair cards make a mane, a forelock and a tail. What goes
where is `coat` on the model.

## Getting on and off

It takes a moment (ours): a horse 75 steps on and 57 off, a dromedary 105 and 84, an
elephant 150 and 120, a utahraptor 84 and 60, a T-rex 180 and 150 (`mountSteps` and `dismountSteps` on the def), a vehicle `craftOnSteps` 75 and `craftOffSteps` 63. A step is a thirtieth of a second at 1x. Meanwhile the
animal or vehicle stands still and the rider can't shoot. Someone shot on the way up is thrown. Jumping off faster than
`offSpeed` (2 m/s) or being thrown off skips it.

The sim says how far along it is (`climbing`, `climbShare`, `climbSide`, where it stood); `ASimPawnActor::UpdateRideClimb` holds
the clip at that share, so pausing and fast forward work. The clip runs as recorded from where the pawn stands, and what it
misses the seat by is eased in over its middle. Clips (video motion capture, `assets/animations.json`):

| | on | off |
| --- | --- | --- |
| animals | MountHorse | DismountHorse |
| motorcycle | MountBike | DismountBike |
| buggy | EnterBuggy | ExitBuggy |
| animals, if the horse's are missing | MountQuad | DismountQuad |

Each has a `...Mirror` twin (`tools/mocap/mirror_clip.py`) for the other side; a pawn gets on from the side it stands on. A
seat over 1.9 m (dromedary, elephant, utahraptor, T-rex) is climbed hand over hand first with the wall-climbing clip, then the swing over.

## Tack

Any animal that has carried a rider is saddled (`tacked`); a wild one wears nothing. `tools/animals/tack.py` builds the tack in
Blender straight onto each animal's own skin and hangs it on its bones:

- **Horse**: stock saddle over a striped blanket, breast strap, girths, stirrups, bridle with a bit, leather reins.
- **Dromedary**: wooden frame saddle over the hump, layered rugs with fringe, woven bags with tassels, halter, rope reins.
- **Utahraptor**: the stock saddle, a halter over the snout and the reins, no bit.
- **T-rex**: the elephant's pad, saddle and rope ladder, set on its shoulders. No reins.
- **Elephant**: thick pad and rug, saddle, bags, a rope ladder on its left, foot loops, a rope round the neck. No reins.

Surfaces are scans (ambientCG and Poly Haven, all CC0): leather, cloth, rope, wood, steel and brass, with wear at the edges,
sweat and dirt, baked to one set of 4K maps each. What goes where is `tack` on the model in `assets/animal_art.json`.

The elephant exists only as an Unreal asset, so the `AnimalBody` commandlet writes its body out for Blender first (art step
`animal-body`), and its saddle carries three bones, `Rider_Seat`, `Rider_Foot` and `Rider_Hand`, that tell the game where the
rider goes.

In the game (`AnimalArtCommandlet`, `ASimAnimalActor::UpdateTack`) every piece is drawn on the animal's own pose. On import its
bones are given the body's exact rest places. Full detail within 9 m, a fifth of the triangles to 35 m, a twentieth beyond. The
reins are in the rider's hands, or lie on the neck while it shoots, climbs, or nobody is on.

## Speed

`simrun --mounted-battle N` fights N a side three times: on foot, on horses, on wheels. cloud machine, milliseconds
of the whole sim a step (a step is 33 ms of real time at 1x):

| a side | on foot | on horses | on wheels |
| --- | --- | --- | --- |
| 100, 1500 steps | 9.1, p99 19.7 | 5.5, p99 15.8 | 6.7, p99 13.3 |
| 200, the first 250 steps (the thickest) | 44.1, p99 102 | 23.1, p99 48.2 | 15.3, p99 28.3 |

Riding itself is about 0.4 ms of that with 200 riders a side; the rest is the fighters' thinking, which branch `1xmd9u`
makes cheaper for everyone. The 100 a side numbers are from before the last change to how riders retreat. Drawing was not
measured: that needs the PC.

## Not done

- The rope reins do not move with the hands: they follow the neck and the back between them.
- A dead animal keeps its saddle on.
- Melee from the saddle or a vehicle (sneed: later).
- Horses can overlap a little in a crowd; vehicles are not stopped by trees.
- Sight treats a rider as an ordinary standing pawn.
- Horse colours: one bay coat (`animalLook` tints apply).
- The mane doesn't move by itself: it follows the neck, so by the withers it stands off a little while the horse grazes.
- The T-rex's file has only an idle, a walk, a run and a bite; its other movements are made on its own bones (animal-fights.md).
- Nobody raids on a T-rex.

**A way a car fits through** (`RideFit.cpp`, 2027-01-01): whoever stays at the wheel (`Rider::stay`) doesn't take the way people walk, which leads through doors and alleys, but one with a metre and a half free on both sides, or as near as there is one. It stands and shoots where it can't go on instead of getting out.
