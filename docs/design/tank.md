# The Bulwark main battle tank

sneed 2026-12-15: a large main battle tank from his picture, modelled by Codex Astra 6.3 (medium), with sounds,
destruction, smoke, movement, reloading, random armour plate variants and colour schemes, stats, built at the vehicle
yard, with weight. RimWorld has no tanks: every number here is ours (`ours` in data/defs/Things/Tank.json).

## What it is (data/defs/Things/Tank.json)

`Vehicle_TankBulwark`, a rideable ground machine of the aircraft system (docs/design/aircraft.md) with `aircraft.tracked`:

| | |
|---|---|
| Size, weight | 7.6 m hull, 3.7 m wide, 2.45 m to the turret roof; 62 t (`stats.mass`) |
| Speed | 16 m/s cross country, 19 boosted (Shift), 5 reverse; accelerates at 2.2 m/s², brakes at 4 |
| Turning | on the spot at 30°/s, slower the faster it goes (45 % at full speed) |
| Main gun | `Gun_TankCannon`, 120 mm (`Shell_Tank120`: 160 Bomb damage, 3 m blast), 40 rounds, one loaded in 6 s, -9 to +20° |
| Turret | all the way round at 40°/s, following where the driver looks |
| Coax | the LMG's bullets (`gun`), on the wheel click |
| Smoke | 3 salvos of 4 smoke shells fanned across the turret's front 30 m out, 20 s apart (G) |
| Armour | 3200 hp; a hit under 30 damage (every bullet) does 4 % of itself, bigger ones lose 40 % |
| Damage | below 30 % the engine is hit: half speed. Knocked out, the crew bails out, the ammunition burns for 5.8 s and then blows up (6.5 m, 90 Bomb) and it burns as a wreck for 20 minutes |
| Weight | it drives through what is in its way: walls, doors, trees and plants take damage by tonnes × speed each step; whatever still stands stops it. People in the way at over 0.8 m/s are knocked aside and hurt |
| Supply | standing on a vehicle yard or star port pad, rounds and smoke are topped up (once a second) |

## Building it

Research **Armoured vehicles** (2400, after Autocannon turret and Fabrication). The bill `MakeTankBulwark` (900 steel, 150
plasteel, 24 components, 200 chemfuel, crafting 10) is made at the vehicle workshop's **gantry crane** (`WS_P_Crane`) or the
star port's fabrication bench, through the star port's machine-building mechanic (a recipe's `aircraft` field,
docs/design/star-port.md). The crane's `starPort.yard` [8, 12] is its **vehicle yard**: 8 cells across by 12 deep,
centred under it, where the tank is rolled out and mended (`RepairAircraft` works there too).

## Driving (Controls)

Get in with F. W/A/S/D give the way to go: it turns toward it on its tracks, on the spot when the way is far off its nose,
and pulls away once the way is within 60° (full power within 15°); a way behind it backs it up straight. Shift boosts.
The turret follows the camera; left mouse fires the main gun, the wheel click the coax, G a smoke salvo. The driver
is inside: not drawn.

## How it is drawn (UAircraftSubsystem + AircraftTank.cpp)

assets/aircraft.json `Vehicle_TankBulwark` lists the parts (from the Astra model's objects) and `tank`:

- **Colour schemes** Olive, Desert, Grey, Jungle, Arctic: one per tank from its id; the base colour map of each material
  (Hull, Running, Kit) swapped to `T_Tank_Bulwark_<Mat>_BaseColor_<Scheme>`; **Burnt** once it is a wreck. The scheme
  textures are imported by the codex-art step (`extraTextures` in assets/codex_art.json).
- **Plate variants**: every slot `Plate_<Slot>_<A|B|C>` (skirts, cheeks, turret sides, glacis, bustle, hull sides) shows
  one variant per tank. Half the plates (`platesOffShare`) are shot off as it is hurt, each at its own health mark,
  flying off with a burst and debris.
- **Tracks**: the `TrackLink` mesh instanced round each side's loop (assets/tank/Vehicle_TankBulwark.json, made by
  tools/tank/tank_rig.py from the model's rig.json), moved by how far that track has run (the sim's `trackL`/`trackR`);
  road wheels, sprockets, idlers and rollers turn with their track (roles trackL/trackR with `radiusCm`).
- Turret (yaw), gun (pitch), **barrel recoil** 45 cm in 0.06 s back over 0.9 s, the hull rocking back on a shot and on
  hard braking, hatches open when nobody is in, the cupola sight sweeping, antennas whipping.
- Effects: muzzle flash and the muzzle brake's blast kicking up dust, exhaust while the engine runs, smoke from the
  engine deck below 55 %, fire below 30 %, a burning wreck, a jet of flame from the ammunition after the cook-off and the
  **turret thrown** up and off to one side.

## Sounds (USoundSubsystem::UpdateTanks/TankLoops)

All cues in data/defs/SoundCues/Tank.json, files made by Astra from Stable Audio 3 takes (tools/tank/Tank_Sounds.md).
Loops: engine idle, drive and high crossfaded by track speed and pitched with it, a rough damaged engine, tracks (slow
squeal and full rattle), turret traverse and gun elevation while they move, a burning wreck. One-shots: start and stop,
climb in, hatches, gear changes, brakes, crushing through things, a creak as it settles, the cannon (a distant boom past
120 m), the 6 s reload and the stub case, smoke launch, hits by size (bullets ping or ricochet, heavy rounds bang,
penetrations), plates coming off, the track breaking, the cook-off and the turret landing.

## Tests

Sim: Tests/TankTests.cpp. Unreal: smoke `tank` (SmokeTestTank.cpp), run by tools/tank/tank_test.ps1 on the PC.
