# Loose things: one rule

sneed: one universal rule for all body parts and things in the game, realistic, without lag. So there is one, and nothing is
listed: whatever is loose falls, lies on its heavy side, rolls, stacks, and is knocked about by its weight and its measured shape.

## What it covers

| Loose (this rule) | Not loose (own rules; they push loose things) |
|---|---|
| Severed heads, limbs, burst chunks, organs | Living pawns, ragdolls, gut ropes |
| Every item on the ground, on a floor, dropped, thrown out | Standing buildings, crates, barrels, furniture (the sim's topple rule, `solids.md`) |
| Rubble, panes, wood chips, armour plates, shot-off wreck parts, cases | Vehicles, trees, hanging cloth, wires, hanging lamps |

A new item needs nothing: its def says what it is made of, its shape is measured from its own model. `looseKind` in a def overrides.

## Where it lives

`ColonySim/Loose.h` (`colony::loose`), plain C++ with tests; `ULooseSubsystem` feeds and draws it. **Cosmetic**: the sim never reads it,
nothing of it is saved. An item the sim owns is on a leash (0.36 m, its own cell); its picture may roll, its place may not.
Numbers: `data/defs/Rules/LooseRules.json` (friction, bounce, density and softness of seven kinds: flesh, metal, wood, stone, glass, cloth, hard).

- **Shape**: at most 32 corners of the hull round the drawn model, with volume and middle of weight. Weight comes from the def, else volume times density.
- **Rest**: from the heavy side the shape picks, not the way it was drawn. The last of a roll eases onto that face, so nothing stops on an edge.
- **Soft**: flesh and cloth squash and wobble for about half a second; elbows and knees hang and swing. Wood and metal don't.
- **Pushers**: feet, wheels and car bodies, swings. They give what their weight and force allow: a walker moves a head, not an anvil.
  What lies flat (a rifle, an arm) is scuffed along at 45% of the speed of the foot or wheel over it, then left behind.
- **Shots, blows, blasts**: a push in newton seconds at the place that was hit.
- **No clipping**: it collides with the same measured solids as everything else (`mapPlace`: floors, slopes, walls, trunks, `Solids.json`).

## Why it stays cheap

Asleep costs nothing: only what was just disturbed moves. Of those the nearest 24 get everything, the next 40 half the steps and no touching
each other; beyond that, or past 45 m, a thing flies one arc and lands in its rest pose. Past 900 things the oldest resting ones are forgotten and simply lie where they are.
In the cloud 400 heads blasted at once cost 0.09 ms a frame on average, 3 ms in the worst one (one core, sim side only).

## For other systems

`ULooseSubsystem::Get(World)` (null when off): `TakePart` (a loose mesh), `Take` (an actor), `FlingItem` (an item on the ground), `Knock`,
`Shot`, `Blow`, `Blast`, `PushWith` (something heavy that moves, each frame), `Release`. Hurt is never decided here.

## The film

`tools/loose/`: `film_sim.cpp` runs this very code over a script, `film.py` draws it in Blender. The man and the truck are stand-ins.
It is worth running after a change to the rule: it found that feet and wheels ignored flat things, which no test had.
Command lines are at the top of `film.py`.

## Where it falls short

- A thing without a measured shape in `Solids.json` blocks as a box or a whole cell, so loose things lie a little away from it.
- Standing crates and furniture are not moved by vehicles; that is the sim's to decide.
- A wheel does not climb over what lies flat, so for a moment the tyre is drawn through it.
- Hulls are filled in: a thing can't hook into the crook of an arm. Cloth on pieces is stiff. Nothing floats.
- Ready-broken wrecks (geometry collections) and ragdolls stay with Unreal's physics.
