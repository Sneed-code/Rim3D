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

- **Shape**: at most 32 corners of the hull round the drawn model, with volume and middle of weight. Weight comes from the def, else volume times density.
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
skeleton), `TakeLimp` (a whole body), `GetPartMove` (where one part is). The other calls take a jointed piece's id like any other.
`GetRide` and `GetWheelLift` say how a vehicle rocks. Hurt is never decided here.

## The film

`tools/loose/`: `film_sim.cpp` runs this very code over a script, `film.py` draws it in Blender. The man and the truck are stand-ins.
It is worth running after a change to the rule: it found that feet and wheels ignored flat things, which no test had.
`film_limp.py` does the same for joints and wheels: an arm, a leg and a pig thrown, kicked and driven over. The pig is "Pig" by bokadigimon
(Sketchfab, CC BY 4.0), used in the film only. Command lines are at the top of both files.

## Where it falls short

- A thing without a measured shape in `Solids.json` blocks as a box or a whole cell, so loose things lie a little away from it.
- Standing crates and furniture are not moved by vehicles; that is the sim's to decide.
- Flesh under a wheel is not flattened: the tyre is drawn up to 5 cm into an arm, 7 cm into a pig.
- People and guns on a vehicle rock with it only as far as they hang on its drawn model.
- Hulls are filled in: a thing can't hook into the crook of an arm. Cloth on pieces is stiff. Nothing floats.
- Ready-broken wrecks (geometry collections) stay with Unreal's physics, and so do bodies no vehicle comes near.
