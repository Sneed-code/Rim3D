# Star port with flying machines research (2026-12-15)

sneed 2026-12-15 asked for a photoreal, destructible star port made by Codex Astra 6.3 from his reference picture, a
blueprint unlocked by a new industrial research where the first flying machines are built and mended, which is also
where machines land, with sounds for building and breaking. **The port is 25 x 18 m with a 16 x 16 m pad, not the
12 x 12 m sneed guessed: the kestrel (13.5 m) and heron rotor (14.6 m) would not fit.** Sim: StarPortSystem (pads,
bench gate and finish), Recipes MakeDroneSkyrider/MakeShuttleFlyer/MakeGunshipKestrel/RepairAircraft, research
FlyingMachines, blueprint `research` field, ShuttleTrips land on pads, per-piece build/hit/break sounds. Unreal:
build stages draw the kit's frame meshes, control room glass, locked blueprint button, step sounds, smoke `starport`.
This PR also lands the vehicle workshop (#627). Detail: `docs/design/star-port.md`.
