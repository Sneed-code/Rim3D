# eumb53: people drive between towns, and carriages have an inside (2026-12-30)

Built in the cloud on mks6fz-frontier c372f7a7f, **no PR until the line is clear, never compiled or seen in Unreal**.
Design: [road-traffic.md](../design/road-traffic.md), [railway.md](../design/railway.md) "Inside a carriage", [caravans.md](../design/caravans.md).

- **People of the towns drive to other towns and home again** along the real roads, in cars, trucks or on horses. They keep right, slow for
  bends, never run anybody over, get out to fight when attacked, park where they arrive and walk about. In the one connected world they
  drive from map to map.
- **The colony's caravans take the cars along** when there are seats for all, and park them in their old places at home (tick box).
- **Days in town**: now and then two colonists drive to a friendly town for the day and come home in a better mood (tick box).
- **Trains have an inside**: seats, tables, racks, lamps; up to 18 strangers ride along; the camera goes inside when zoomed in, first
  person works. The furnished carriages are drawn within 90 m only.

New save sections: "roadTraffic" 1, "trainFolk" 1; "aircraft" is version 8. Changed on Unreal's side: RailwaySubsystem, ProtagonistPawn,
AircraftSubsystem, TravelPanelSubsystem, SmokeTestJoinedWalk. Tests: `RoadTrafficTests` (8), one more in `JoinedWorldTests`, `test_carriage.py`.

Checked in the cloud 2026-12-30 on Linux: all 3,938 unit tests in parts, all 50 simulated games, check_defs, uecheck, simcheck of the five changed
Unreal files. NOT yet: the Windows build and its replay compare (the online run was called off for PR 739; start it again before packing).

Files for the PC, not in Git: `eumb53/city-district-add/part-27-0.bin` (11 MB, on top of esyscu's part 26), listed in
`data/city/district_files.json`. Then the art step `district-art` once.

Smokes: joinedwalk, railway, hud. `joinedwalk_train_over` writes down strangers, open carriages and camera; it only records.

Look at on the PC: the two carriages' frame time and memory (290,000 triangles each, Nanite), clear glass from inside, brightness by day and
in a tunnel, strangers' feet and hands on the seats, the camera going in and out while zooming; a car on the road (developer event "People
on the road"), getting in and out, the line between two maps.

Not done: what two colonists do in town isn't played out on the town's map; nobody walks about in a moving carriage; strangers don't get
on or off along the way; colonists don't take the train by themselves. On test maps of 256 m a car sometimes turns over on hillsides where
the next map's road begins far off; the game's maps are 1 km and their roads meet at the line.
