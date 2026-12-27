# Ground vehicles

sneed 2026-12-04: "a ridable quad bike (that you fall off of if it flips upside down!)".

## The quad bike

`Vehicle_QuadBike` (data/defs/Things/Batch19.json), ours: RimWorld has no vehicles. Model: Codex high,
`tools/codex_assets/Vehicle_QuadBike.md` (body, bars, two steering knuckles, four wheels, shocks; empties for the seat,
feet, hands, lights and exhaust).

It is run by `AircraftSystem` (Aircraft.h, docs/design/aircraft.md) as a machine with `aircraft.ground: true`, so riding,
saves, the snapshot and Unreal's drawing are the skyrider's:

- **Getting on.** F near it (within `mountReach` 2.2 m) mounts, F again gets off (Parked). WASD drives, Shift boosts
  (`boostSpeed` 19 m/s against `maxSpeed` 14).
- **Driving** (`AircraftSystem::drive`). The input is the way wanted. The throttle pulls toward top speed (`accel`
  5.5 m/s², `brake` 9); more than 120° off at under 2 m/s it backs up (`reverseSpeed` 4) on as much lock as is safe,
  swinging its nose round (a three-point turn), then drives off. Turning sharply from slow, it keeps to the speed it can
  take full lock at. The front wheels turn toward the way wanted (140°/s), capped by `maxSteer` 35° and by what the bike
  can take at that speed. It stops at the map's edge.
  It turns like a car: yaw rate = speed / `wheelBase` × tan(steer). It drives on the map's ground, pitched and rolled
  along the slope. A rise above `stepUp` (0.35 m) stops it; hit above `crashSpeed` (7 m/s) it is damaged and the rider
  thrown.
- **Rolling over.** The sideways pull of the turn plus the hill's tilt, counted in g, is checked against `rollG` 0.85.
  A gentle turn or a hard turn at low speed stays under it, because the steering cap allows 0.7 × rollG. Wanting more
  than 60° off while already past half its top speed lets the bars go to 1.15 × rollG, which tips it. Phase `Overturned` throws the rider. The
  bike rolls onto its roof at 420°/s and scrapes to a stop.
- **Thrown rider** (`Sim::throwRiderDown`): put down beside it, knocked down away from it (4 s + speed), and past
  4 m/s bruised (Blunt, (speed − 4) × 1.5).
- **Tipping it back.** F (Mount) on an overturned bike from within reach rights it: roll 0, Parked, nobody on.
- **Wrecked** at 0 hp: it burns (`crashBlast`) like a downed aircraft.
- **Saved** in the aircraft section, version 2: steer, wheel turn and the rider's last input.

Unreal (`UAircraftSubsystem`, assets/aircraft.json): roles `steer` (bars at 0.7 of the wheels, knuckles as steered) and
`wheel` (each wheel turns with the sim's `wheel`, front wheels on their knuckles). An overturned bike is drawn from the
sim's roll.

Test: `Tests/Batch19Tests.cpp`.

## Hitting people

Speed and weight decide it, both ways: [thrown-bodies.md](thrown-bodies.md) "Whoever hits pays for it".

## Not done

- Bumps and jumps (it follows the ground), skids, carrying cargo, fuel.

Passengers, AI drivers and shooting from vehicles: [riding.md](riding.md). Calling your own motorcycle: [mount-calls.md](mount-calls.md).
