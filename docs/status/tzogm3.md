# Defense robots and drones, modelled by Claude (2026-12-22)

WORK IN PROGRESS on branch claude/project-thread-tzogm3, no PR until the coordinator says the line is clear.
sneed 2026-12-22: dumb static defense robots and flying drones, modern and spacer tech, several sizes incl. a large gunship
drone, realistic banking and drifting, damage, falling apart, explosions, sounds; log tokens and time to compare with Astra.
No safety colours. The robotics facility (def RoboticsFacility, thread "Build a robotics facility") makes them.

- Set: Robot_Picket (modern, tracked), Drone_Magpie (small modern quad), Drone_Buzzard (large gunship drone), Robot_Akrite
  (spacer, four wheel-legs), Drone_Halcyon (spacer lift drone).
- Models: tools/robots: kit.py (modelling), <machine>.py, paint.py (scans by position, wear, Damaged and Burnt sets), look.py
  (pictures). Work folder /home/user/work (tex, hdri, out). Scans: fetch_scans.sh (ambientCG CC0).
- Game: they run on AircraftSystem (Aircraft.h: spec, autopilot, hitTest) and UAircraftSubsystem (assets/aircraft.json parts by
  role), not a second system. AircraftSystem::pickTarget lists every pawn each second a machine (slow with many): fix. Raiders do
  not shoot at aircraft yet (Fighters.cpp only takes Turret entities, line 572): add. drive() has no autopilot: add guard order.
- Agreed with the facility thread: def RoboticsFacility carries "roboticsFacility": {"output": [forward, left], "outputRadius": 3};
  I own data/defs/Recipes/Robotics.json ("recipeUsers": ["RoboticsFacility"], "aircraft": def) and data/defs/Research/Robotics.json
  (RoboticsBasic, RoboticsSpacer); it adds its RF_ pieces to unlocks.Things. Push Robotics.json early.
- Tank branch yrxrmz (PR 648) also edits UAircraftSubsystem and Aircraft.cpp (roles track, recoil, antenna, scan): expect merges.

## Time and token log (tokens = growth of the thread's context: new input plus output, cached re-reads not counted, as Codex counts)
- Setup, reading the project, tools list: 04:39:44 to 04:44:50 UTC, 296,100 tokens (mostly project memory and docs, not modelling).
- Kit, painter, picture script and Picket pass 1: from 04:44:50 UTC, odometer 296,100.
- Astra measured (its own logs): Mech_Militor 14 min / 78,942 tokens medium, then 39.7 min / 194,002 high polish; 11 mechs medium
  13-108 min, 78,942-140,067 tokens each; Mech_Disruptor_v2 high 127.8 min / 389,267.
