# Defense robots and drones, modelled by Claude (2026-12-22)

Branch claude/project-thread-tzogm3, no PR until the coordinator says the line is clear.
sneed 2026-12-22: dumb static defense robots and flying drones, modern and spacer tech, several sizes incl. a large gunship
drone, realistic banking and drifting, damage, falling apart, explosions, sounds; log tokens and time to compare with Astra.
No safety colours. The robotics facility (def RoboticsFacility, thread "Build a robotics facility") makes them.

- Set: Robot_Picket (modern, tracked), Drone_Magpie (small modern quad), Drone_Buzzard (large gunship drone), Robot_Akrite
  (spacer, four wheel-legs), Drone_Halcyon (spacer lift drone).
- Models: tools/robots: kit.py (modelling), <machine>.py, paint.py (scans by position, wear, Damaged and Burnt sets), look.py
  (pictures). Work folder /home/user/work (tex, hdri, out). Scans: fetch_scans.sh (ambientCG CC0).
- Game: the sim runs them on AircraftSystem (AircraftRobots.cpp, spec flag robot); Unreal draws them with URobotSubsystem from
  assets/robots.json. Design: docs/design/robots.md. RobotTests: 10 cases. 100 robots on guard cost 0.02 to 0.04 ms a step.
- Agreed with the facility thread: def RoboticsFacility carries "roboticsFacility": {"output": [forward, left], "outputRadius": 3};
  I own data/defs/Recipes/Robotics.json ("recipeUsers": ["RoboticsFacility"], "aircraft": def) and data/defs/Research/Robotics.json
  (RoboticsBasic, RoboticsSpacer); it adds its RF_ pieces to unlocks.Things. Push Robotics.json early.
- Tank branch yrxrmz (PR 648) also edits UAircraftSubsystem and Aircraft.cpp (roles track, recoil, antenna, scan): expect merges.

## Time and token log
Tokens = growth of the thread's context (new input plus output; cached re-reads not counted, as Codex counts). UTC, 2026-12-22.
| Stretch | Time | Tokens | What |
|---|---|---|---|
| 0 | 04:39:44-04:44:50 | 296,100 | reading the project, its memory and tool list; no modelling |
| 1 | 04:44:50-05:03 | 99,974 | modelling kit, painter, picture script and the shapes of all five machines |
| 2 | 05:05-05:21:43 | 264,031 | sim behaviour, flight, robotics recipes and research, Unreal drawing, first pictures |
| 3 | 05:24-05:51:11 | 259,678 | 32 sound takes, collision, import, tests, film tool, paint faults, Halcyon detail pass |
| 4 | 05:54-06:39 | 145,977 | repaint, checks, film, comparison |
| 5 | 06:39-06:51, 08:52-10:14 | 82,223 | film: clips, effects fixed, Picket repaint, sound, cut (mostly waiting for renders) |

Total without stretch 0: 851,883 tokens.
- Shapes, one after another: Picket (with first paint) to ~04:50, Magpie ~04:52, Buzzard ~04:57, Akrite and Halcyon ~05:03. The five were
  not made in separate threads, so tokens per single model are not measured; 99,974 is for all five plus the tools.
- Painting is computer time, no tokens: 6 to 8 minutes a machine at 4096 on 4 cores (Akrite 361 s, Buzzard 455 s).
- Rework: Akrite and Buzzard first came out black (one bad normal spoiled a whole sheet), Halcyon's legs and plain shell were redone,
  Akrite's shell repainted with worn metal.
- Astra measured (its own logs): Mech_Militor 14 min / 78,942 tokens medium, then 39.7 min / 194,002 high polish; 11 mechs medium
  13-108 min, 78,942-140,067 tokens each; Mech_Disruptor_v2 high 127.8 min / 389,267.

## Only the PC can prove
- That RobotSubsystem.cpp and the GunArt changes compile; the import (robot-models, robot-art); how the surfaces look in game light.
- Sounds in the game mix (they were measured, not listened to); frame rate with many machines; smoke, fire and torn-off parts.
- Not made: a button to send a robot to a new post (sim order exists), an automatic `robots` smoke test, ground robots finding a way
  through mazes (they go round single obstacles only).

## State 2026-12-22 10:15 UTC: cloud work done, NO PR until the line is clear
- Film (25.8 s, with sound): /mnt/project-files/tzogm3/robots_and_drones_film.mp4; pictures/, models/ and sounds/ beside it.
- The film replays real simulated flights and fights; its fire, smoke and light are Blender's, not the game's effects.
- GitHub run 50988160732 green on Linux and Windows; after it only Picket's paint, the film tools and notes changed.
- Next: sneed's verdict; then merge main, copy models and sounds to the PC (Rim3D_Codex/_claude_robots), art steps robot-models and
  robot-art, compile and look in game.
