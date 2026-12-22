# Guard robots and gun drones

sneed 2026-12-22: "robots are dumb static defense systems and dont do work. mechs can have intelligence"; modern and spacer
kinds; realistic movement (banking, drifting); a larger gunship drone; they get damaged, fall apart, explode. No binder, no work.

| Def | Tech | What it is for |
|---|---|---|
| `Robot_Picket` | modern | Tracked sentry with a belt gun. Slow, cheap, holds a gate. |
| `Drone_Magpie` | modern | Small quadcopter with a chin gun. Sits at its post, takes off when an enemy comes. |
| `Drone_Buzzard` | modern | Gunship drone, 5.3 m across, four ducted fans, rotary gun and rockets. |
| `Robot_Akrite` | spacer | Four wheel-legs, twin charge guns, heavy plate. |
| `Robot_Warden` | the Concord's | City sentinel: the akrite's numbers in the legion's look (`tools/imperial/warden.py`), no recipe. |
| `Drone_Halcyon` | spacer | Two lift rings, no blades, a charge lance. Fast, banks hard. |

Made at the robotics facility (`robotics-facility.md`): `Recipes/Robotics.json`, research in `Research/Robotics.json`. The finished
machine appears on the facility's output spot and guards it until told otherwise (`AircraftAction::Guard`: a place and a facing).

## Rules (sim)

They are `Aircraft` with `aircraft.robot` in the def; `AircraftRobots.cpp` drives them. No pawn, no needs, no jobs.

- **Watch**: they look round every 5 steps, a quarter of them each time, off one shared list of enemies. They need a clear line.
  A hundred on guard cost about 0.02 ms a step.
- **Ground** (`robotRoll`): turns its thick front to the enemy, moves a little to get in range, never past `leash`. Round an
  obstacle it picks a side and keeps it. It follows walls; it does not solve mazes, so posts belong in the open.
- **Drones** (`droneFly`): a multirotor can only push the way its fans point. It leans to speed up, leans back to stop, slides wide
  in turns, is pushed by gusts, and circles or strafes its target. Later AI can use the same numbers (`maxBank`, `drag`, `gust`).
- **Hurt**: under half health they shake and lose speed; under a quarter they limp.
- **Shot down** (`droneFall`): one of three ways, picked at random: spins with one rotor gone, tumbles, or limps to the ground.
  Then a blast and a burning wreck.
- **Shot at**: raiders with guns treat them as targets (`FighterSystem::shootMachine`).
- **Solid**: machines on the ground are solid to walkers by their measured shape (`Solids.json`), moved in 0.2 m steps.

## Drawing (`URobotSubsystem`)

`assets/robots.json` lists each part, its pivot and its role: yaw, pitch, recoil, barrels, spin, tilt, gear, track, leg, wheel, scan,
sway, vane, heat. A part with `shed` flies off once health drops under that share. One instanced mesh per part and look (clean,
damaged, burnt), so many of one kind cost few draw calls. The file is made from the models by `tools/robots/make_config.py`; do not
edit it by hand.

## Making or changing a model

1. `tools/robots/fetch_scans.sh` (ambientCG CC0 scans), then `kit.py` + `<machine>.py` (the shape), `paint.py` (scans, wear, damaged and
   burnt sets, 4096), `look.py` (pictures), `replay.py` (a film of a fight the sim really played).
2. `make_config.py` writes `robots.json`, `robots_art.json` and the solid shapes.
3. Copy `<Name>/<Name>.glb`, its `T_*_Damaged/_Burnt.png` and `Sounds/` to `Rim3D_Codex\_claude_robots`; the art steps `robot-models` and
   `robot-art` do the rest.

Sounds: `make_sounds.py`, layered from CC0 Freesound recordings (listed in the file).
