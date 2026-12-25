# Running on walls

One rule for every creature that can (sneed 2026-12-25: "small fast rapid and jump of walls and stuff (and run on walls etc)"). First user: the Clatter.
Code: `WallRun.h/.cpp` (`WallRunSystem`: way, running, leaps), `FighterWalls.cpp` (when a fighter uses it). Tests: `WallRunTests.cpp`.

## Giving it to a creature

A `wallRun` block on its def, nothing else. Speeds in metres a real second.

| | |
|---|---|
| `speed` | on any surface |
| `ride` | metres up a wall it likes to run |
| `liking` | a metre of wall or roof counts as this much of a metre of ground; under 1 it seeks them out |
| `climb` | highest wall it goes up in one go |
| `leap`, `leapSpeed` | how far it leaps from surface to surface, and how fast |
| `strikeMin`, `strikeMax` | from how far it leaps at its prey |
| `damage`, `power`, `penetration` | what such a landing does; it knocks people down as `race.pounce` does |
| `staySeconds` | at arm's length this long, then back up a wall |

It needs a `Run` clip whose feet the foot rule (`rig.carry`) can place, and a `Leap` clip of one second; the game stretches that over the sim's leap.

## The way

- Every cell gives up to eleven places: its ground, its top (roof, rock, wall), four faces seen from its ground, four from its top, a trunk. The way is found over these
  (A*, window round both ends, at most 72 cells across).
- It runs on built walls of any kind, rock and cliffs, and trunks at least 14 cm in radius and 2.4 m high. Steps: along a face, round inner and outer corners, up over an edge,
  down the face behind, round a trunk, or a leap to anything in reach with nothing in between (the arc is looked along, roofs and trunks too).
- What comes out is a line of points 15 cm apart with the up of the surface at each: corners rounded wide outside and cut inside, the up turned a little before and after them.
  No body turns over by more than 37 degrees in one step, however sharp the corner.
- Goals: `chase` (ends in a leap at the prey), `go` (a place), `perch` (up the nearest thing), `comeDown`.

## How one fights

Up the walls as soon as it is after somebody more than 2.4 m off; it comes down with a leap at where they will be when it lands. After `staySeconds` at arm's length it goes back up
and leaps again. Shot off a wall, stunned or killed there, it falls. Others see it as aloft (`aloftNow`): melee reaches it only where it is low, guns always.

## What is drawn

`ThingView::wall`: what it does (run or leap), how far the leap is on, the surface's up, where its nose points. `ASimAnimalActor::PlaceOnWall` stands the whole body on that surface.
The foot rule runs in a flat space of its own that is turned onto the wall (`LegPlant::Apply`, `Stand`), so feet are planted on a wall exactly as they are on the ground.
`tools/monsters/film_walls.cpp` writes the sim's own way out for the film.

## Not done

Ceilings, and walls on upper floors seen from inside. It never goes indoors over a wall; it takes the door like anyone else.
