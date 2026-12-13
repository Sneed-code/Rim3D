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

## Springs and a passenger (sneed 2026-12-13: the new buggy)

The buggy's new Codex Astra 6.3 model (double A-arms in front, trailing arms behind, two-piece coil-overs, steering hubs,
breakable panels) runs on springs (`AircraftSystem::springs`, `aircraft.suspTravel` 0.32 m: 0.6 of it up, 0.4 down,
`track` 1.62 m, `suspHz` 1.4, `suspDamping` 0.4, ours): each wheel's spring wants the gap between the ground under that wheel
and where the body's pitch and roll put its corner, and a damped spring (bounce, rebound, bump stops) gets it there, so
it squeezes over a rise, droops into a dip and loads the outside wheels in a turn. Snapshot `susp[4]` (FL FR BL BR, metres
up). Unreal roles `susp`, `steerSusp`, `wheelSusp`, `arm` move the hubs, wheels, shafts and arms. A **passenger** rides
the right seat (`crewSeats`), boards with F (or G from the driver), and is thrown with the driver.

## Not done

- Bumps and jumps (it follows the ground), skids, passengers, carrying cargo, fuel, AI riders.
