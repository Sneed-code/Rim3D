# Loose things: one rule

sneed: one universal rule for all body parts and things in the game, realistic, without lag. So there is one, and nothing is
listed: whatever is loose falls, lies on its heavy side, rolls, stacks, and is knocked about by its weight and its measured shape.

## What it covers

| Loose (this rule) | Not loose (own rules; they push loose things) |
|---|---|
| Severed heads, limbs, burst chunks, organs | Living pawns, gut ropes, ragdolls (until a vehicle comes near, see Joints) |
| Every item on the ground, on a floor, dropped, thrown out | Standing buildings, crates, barrels, furniture (the sim's topple rule, `solids.md`) |
| Rubble, panes, wood chips, armour plates, shot-off wreck parts, cases | Vehicles, trees, hanging cloth, wires, hanging lamps |

A new item needs nothing: its def says what it is made of, its shape is measured from its own model. `looseKind` in a def overrides.

## Where it lives

`ColonySim/Loose.h` (`colony::loose`), plain C++ with tests; `ULooseSubsystem` feeds and draws it. **Cosmetic**: the sim never reads it,
nothing of it is saved. An item the sim owns is on a leash (0.36 m, its own cell); its picture may roll, its place may not.
Numbers: `data/defs/Rules/LooseRules.json` (friction, bounce, density and softness of seven kinds: flesh, metal, wood, stone, glass, cloth, hard).

- **Shape**: at most 40 corners of the hull round the drawn model, with volume and middle of weight. Weight comes from the def, else volume times density.
- **Rest**: from the heavy side the shape picks, not the way it was drawn. The last of a roll eases onto that face, so nothing stops on an edge.
- **Soft**: flesh and cloth squash and wobble for about half a second. Wood and metal don't.
- **Pushers**: feet, wheels and car bodies, swings. They give what their weight and force allow: a walker moves a head, not an anvil.
  What lies flat (a rifle, an arm) is scuffed along at 45% of the speed of the foot or wheel over it, then left behind.
- **Shots, blows, blasts**: a push in newton seconds at the place that was hit.
- **No clipping**: it collides with the same measured solids as everything else (`mapPlace`: floors, slopes, walls, trunks, `Solids.json`).

## Joints

An arm is not a stick. A piece cut from a skeleton is several solid parts held at its real joints, each with its own shape and weight.
`readLimbs` (`LooseLimbs.cpp`) reads them from the skeleton itself, so a new creature or machine needs nothing:

- The bone's name says what the joint is (elbow, wrist, knee, neck, tail, wing, hock...): `joints` in `LooseRules.json` holds each kind's
  way (ball, hinge, fixed) and how far it bends and twists. A name nobody knows gets a middling joint from the shape.
- At most 18 parts. Fingers of one hand curl as one; bones without skin and tiny ones join their neighbour.
- A push at the hand runs through wrist and elbow to the rest. Parts of one body also touch each other.
- The pieces nearest the eye bend: 48 parts' worth of pieces with full contact (`jointedFull`), up to 120 parts awake (`jointedAwake`). Others keep their last pose
  and move as one stiff piece. At rest a jointed piece costs nothing.
- **Whole bodies**: dead or downed people, carcasses and machine wrecks lie on Unreal's own physics bodies, which ignore vehicles. When a
  vehicle comes near, `TakeLimp` takes the body as it lies, and gives it back after 1.5 s of rest. It stays within 1.6 m of where the sim has it.
- **Monsters** have no physics bodies: `TakePosed` lets one go by its drawn bones the moment it dies (up to 40 parts) and leaves it in the pose
  it comes to rest in ([monsters.md](monsters.md) "Dying"). Bones with names of their own get their kind of joint from `rig.carry.limp`.
- Limbs caught under a heavy trunk would tremble on: from 3.5 s after it fell a jointed body that hardly moves tires, and at 5 s it lies still.

## What hangs (sneed, 2026-12-25: "doesn't rest on the ground ... their mouth should be open ... with tongue")
A loose head's jaw, tongue and ears are pendulums on the part that carries them. The same rule moves all three, on every race and animal.
- **Found by name**, not by race: `hangs` in `LooseRules.json` (jaw, tonguehang, tongueside, earbackl, earbackr). A new race or animal needs nothing when its
  face shapes or bones use these words; another word goes in that list. A head whose model has no tongue of its own gets one from `GoreTongue.h`, fitted to its
  own lower jaw.
- **Each way** swings between `low` and `high`, rests at `rest` under its own weight (the lower side wins), `hold` is how stiff it is, `fade` how soon it stops.
  A dead jaw never shuts (low .55). `needs`: the tongue only comes out of an open mouth.
- **The ground stops them**: tip and edges. What hangs doesn't carry the head. All of it is still at the latest 3 s after the head lies, and then costs nothing.
- **Animals** without face shapes: the head chunk's own jaw and ear bones fold (`GoreSlack.h`, `MachineWreckFlaps`).
- **What counts as solid**: the skin with its shapes on, for the kin and body build it really has, and the torn cut end. Fur and whiskers don't count, or a wolf's head
  stands on its whiskers.
- **How close**: a hull starts with 14 corners by direction, then takes the points that still stick out most, up to 40. Within 3 mm for limbs, 7 mm for heads
  (it was 29), about 2.5 ms once per head on the cloud machine.
- **`grips`**: soft things flatten under their own weight, so a round head lies still on a slope of 0.35 instead of rolling to the bottom.

## Cloth on the dead

A robe, a cape or a sleeve weighs nothing on a body and must not hold it up. Bones of the kind `drape` (in `rig.carry.limp`: `["Cloth", "drape"]`) are no part
of the limp body's shape; class `Drape` (LooseDrape.cpp) hangs them on it instead. It starts from just how the cloth was drawn, falls over the limbs and onto the
ground, keeps its length and width, and stops being worked out once it lies. In a body that wears cloth, each limb's shape is the flesh near its bone, not
the robe skinned to it, and a thigh nobody ever sees gets a plain rod. The limbs a cloth goes all the way round (legs in a robe, an arm in a sleeve) take it
along as trousers do (`Drape::wear`), and it hangs and folds freely only a third as far from there as it was from the leg: so no leg comes out through it,
however it falls. Lines across the cloth (`weave`) keep a knee from poking out between its bones. Tests: LooseDrapeTests.cpp. Look at it with `tools/monsters/limp.py`.

## Wheels

A wheel is a pusher that knows its radius. It climbs what is low enough for its size and grip and shoves what is not. What lies under it
is pressed (flesh gives, `sink`), dragged along or thrown, by speed and weight. `Ride` turns the wheels' lifts into the car's rise, pitch and
roll on its springs, so a heavy truck hardly notices an arm and a light buggy hops. All of it is drawn only: the sim's place, speed and
damage of the vehicle don't change.

## Beds

A bed is its bedding, as its model has it: `mapPlace` asks `soft(building, x, y)` for the height (16 tiles a cell, `UBuildingSubsystem::GetBedding`) instead of using
the coarse hulls of its frame and posts.

## Why it stays cheap

Asleep costs nothing: only what was just disturbed moves. Of those the nearest 24 get everything, the next 40 half the steps and no touching
each other; beyond that, or past 45 m, a thing flies one arc and lands in its rest pose. Past 900 things the oldest resting ones are forgotten and simply lie where they are.
In the cloud 400 heads blasted at once cost 0.09 ms a frame on average, 3 ms in the worst one (one core, sim side only).
60 jointed arms, legs and beasts thrown at once: 0.6 to 0.75 ms on average, 3 to 5 ms in the worst frame.

## For other systems

`ULooseSubsystem::Get(World)` (null when off): `TakePart` (a loose mesh), `Take` (an actor), `FlingItem` (an item on the ground), `Knock`,
`Shot`, `Blow`, `Blast`, `PushWith` (something heavy that moves, each frame), `Release`. With joints: `TakeJointed` (a loose mesh with a
skeleton), `TakeLimp` (a whole body), `TakePosed` (one drawn by its bones alone), `GetPartMove` (where one part is). The other calls take a jointed piece's id like any other.
`GetRide` and `GetWheelLift` say how a vehicle rocks. Hurt is never decided here.

## The film

`tools/loose/`: `film_sim.cpp` runs this very code over a script, `film.py` draws it in Blender. The man and the truck are stand-ins.
It is worth running after a change to the rule: it found that feet and wheels ignored flat things, which no test had.
`film_limp.py` does the same for joints and wheels: an arm, a leg and a pig thrown, kicked and driven over. The pig is "Pig" by bokadigimon
(Sketchfab, CC BY 4.0), used in the film only. `film_slack.py` drops heads and an arm cut from the pawns' own bodies, with what hangs on them. Command lines are at the top of both files.

## Where it falls short

- A thing without a measured shape in `Solids.json` blocks as a box or a whole cell, so loose things lie a little away from it.
- Standing crates and furniture are not moved by vehicles; that is the sim's to decide.
- Flesh under a wheel is not flattened: the tyre is drawn up to 5 cm into an arm, 7 cm into a pig.
- People and guns on a vehicle rock with it only as far as they hang on its drawn model.
- Hulls are filled in: a thing can't hook into the crook of an arm. Cloth on pieces is stiff. Nothing floats.
- Ready-broken wrecks (geometry collections) stay with Unreal's physics, and so do bodies no vehicle comes near.
