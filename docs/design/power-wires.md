# Power poles and hanging wires

Code: `ColonySim/Wires.h` (network, building, tearing, shocks), `Private/WireJobs.cpp` (the work), `ColonySim/WireRope.h`
(loose wire). Tests: `WireTests.cpp`, `WireRopeTests.cpp`. Defs: `Things/BuildingsPowerPoles.json`, `Rules/WireRules.json`.
Drawing and the tool: `Rim3D/WireSubsystem`, smoke `wires`. Models: `tools/powerlines/`. All numbers are **ours**: RimWorld has
no hanging wires. The ground conduit is unchanged, and both feed the **same** power nets (`docs/design/power.md`).

## Playing it

Build menu, Power, "Hanging wire" (needs Electricity). Click where the wire starts, then where it ends; the next stretch starts
where the last one ended, right click ends the line. A click on open ground plans a pole of the picked kind there (R changes
the kind). While aiming, the wire hangs as it would, with its length, the longest allowed and what is wrong if red.
Deconstruct and Cancel take a wire down under the cursor. Pawns fetch the copper and string it.

## Rules

- **Ends**: an insulator of a pole; a machine that uses or makes power (its mast is at least 3.3 m up); a wall at any floor
  (a bracket 0.24 m off its face, or a 1.8 m mast on its top). A wire joins the nets of both ends.
- **Which insulator**: never one from which the wire would run through its own pole; then a free one, or one whose wire leaves the
  other way (a line running through shares it). A pole that is only planned turns its arms square to its first wire.
- **Longest span** is that of the weaker end:

| | longest span | wires | holds them at | pull (m) | cost |
|---|---|---|---|---|---|
| wooden power post | 14 m | 2 insulators | 4.4 m | 45 | 12 wood, 1 copper |
| power pole | 30 m | 4 | 8.6 m | 75 | 30 wood, 15 steel, 4 copper |
| steel pylon (2x2) | 70 m | 6 | 11.3 to 15.9 m | 160 | 150 steel, 6 copper |
| wall, machine | 14 m | 2, 4 | as built | 45 | |

- **Sag** = span² / (8 x pull): 0.54 m at 14 m, 1.5 m at 30 m, 3.8 m at 70 m. Copper: 0.25 per metre.
- **Clearance**: 2.4 m over ground people use, 4.5 m over roads, and never through a wall, roof or hill.
- **Wind** swings it as a pendulum: tan(angle) = push of the wind / weight. The sim and the picture use the same formula.
- **Falling**: a wire falls when an end goes, when shot, blasted or burnt through, or when something is built into it. It
  leaves two torn halves; power is cut at once. The half still on a live net is dangerous: it shocks and stuns who touches it
  (0.6 m), further through water (4 m, and harder), and may start a fire. Pawns walk round it. They mend it while both ends stand;
  if one is gone for good the rest is coiled up later and half the copper comes back.
- **Nobody helps to death** (`Wires::dangerAt`, `JobSystem::setLiveWire`): colonists take no work beside a live end by themselves, wherever
  the thing, the place it goes to or the pawn's own spot is (fetching somebody who lies there and mending the wire they do; an order
  from the player counts), and choose no bed, meal or seat there. Who stands beside one steps off it before anything else. A shock
  throws whoever it hits clear of the wire (not in water), and makes them give up what they were at and keep away from it for a while
  (`shockedByWire`). Who is down already is not shocked again.
- It lies on the floor under its end (an upper floor or the ground) and never past that floor's edge (`wireGround`).
- **Work**: two trips up. The pawn climbs the first end, makes it fast, carries the loose end across, climbs the other and pulls
  it tight. Whoever shoots at a pawn aloft aims at it up there (`CombatSystem::liftOf`). A pawn hurt or stunned aloft slides down. Climbing uses the recorded ladder clip, tying off the recorded repair clip.

## Cost

Whole wires are one instanced tube bent on the graphics card; only torn and carried ones are simulated on the processor.
506 wires take about 0.02 ms a step in the sim (debug build, cloud). Not yet measured in the game.

## Known limits

- A live torn end drains no power and trips nothing.
- Building into a strung wire is allowed and brings the wire down.
- Vehicles are covered by the clearance over roads only; a tall vehicle off the road passes under wires unhindered.
