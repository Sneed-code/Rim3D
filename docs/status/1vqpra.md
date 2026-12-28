# 1vqpra: many aircraft at once, the landing zone for all of them (12-27)

On `mks6fz-people` + `a35xyd` (calling mounts). No PR: for the last pack. Design: docs/design/air-traffic.md.

- Saves: `aircraft` 6 to 7. A pack with another 7 must give one of them 8.
- `AircraftPhase::Taxiing` is new and last. `StarPortSystem::pads()` replaces `starPortPads` (kept until a building changes).
- Unreal side: two texts of the landing zone tool and one log line. Never compiled in Unreal, never seen in the game.
- The hangar kit (branch `8xpyfd`) brings the stands (`aircraftStand`); the rolling in and out is here.
- Smokes: `aircraft`, `starport`, `shuttle`.

Look at on the PC: a gunship rolling backwards through the hangar door (does the door wait open, do the wheels look right), people blown aside
under a landing shuttle, several craft waiting over a full pad.
