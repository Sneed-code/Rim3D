# Shutter doors as one piece, light in the premade buildings (2026-12-25)

sneed, 2026-12-25, playtest of the premade vehicle workshop: the roller doors opened in teeth and stayed that way, and it was
pitch black inside in full daylight. Built on `claude/project-thread-mks6fz-empire`. **Never compiled in Unreal, nothing seen
in the game yet.** Design: `docs/design/doors.md`, `docs/design/light.md` (last two sections).

- **Doors** (sim, saves, data, Unreal): doors of one kind in a row are one door; opens ahead and shuts by itself, never on
  anybody, a vehicle or goods; orders Stay open and Stay shut; one sound; ground vehicles can drive in under a roof.
  Save section `doors` is version 2. `ThingMark` has three new values at its end.
- **Light** (sim, data, Unreal): `building.daylight` glass, ceiling lamps from floor styles, exposure for rooms, lamps that show by
  day, the "Bounced light, global illumination" tick. **`lights().sources()` may hold a source with no building.**
- **Plants**: laying a floor takes up the plant on it, and one left from before under a roof goes within the hour or so. The white
  blobs were flowers: the dandelion's scan was blown up to 4 times its size (`visual.maxWidth` now holds it).
- Smoke `workshop` has a new phase, shutter: all cells of the big door as far open as each other at every frame, lamps and
  daylight there. Sim tests: `Tests/WideDoorTests.cpp`.

To look at on the PC: the workshop by day and night from inside and from above (too bright? `Windows.LightCd`,
`exposure.indoorBrighterEV`), the shutters going up from outside, from inside and with the upper storeys cut away, and the
frame rate over a workshop (up to 24 window lights where there were none).

## Checks, 12-25

- Cloud: every unit test and long run passes (one timing test, terrain dressing, only when run alone), `check_defs`, `uecheck`.
- Later packs: the trial merge into world (`mks6fz-world`) clashes in 14 files, all "keep both" but these: `Aircraft.cpp` drive()
  uses `rollGround` for `gAhead`; `Sim.cpp` `setDoorSpeed` goes, `setDoorDrive` replaces it; `ThingMark` gets DestroyNest **and** the
  three door orders after it (`DoorStayShut` is the highest in Save and Replay); `Lights::addLamp` keeps the source's own level and
  `surfaceIndex`. The merge done and compiled: project files `ufutwf/merge-into-world/` (a git bundle and its README).

## The gate (project memory pr-lessons.md)

- Test older than the rule: `workshop`, `glasshouse`, `starport`, `buildings` and `fire` read. No count of parts or lamps in them
  changes by this; the plain door of `buildings` still slides its leaf. Scene that can't work: the workshop, its orders and its
  light run in `WideDoorTests.cpp` on the real data. `workshop` has a rule in `smoke_map.json` now.
- Clock and frame rate: phase shutter compares cells with each other in the same frame and ends when the door is up, no exact time.
- Sim remembered after a load: `FireSubsystem`, `WindowLightSubsystem` and `BuildingSubsystem` go by the sim of the frame, as before.
- No new art step, model, material, commandlet, physics or bone work.
