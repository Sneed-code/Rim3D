# 3rk0iu: boats and fishing (2026-12-24)

On top of `mks6fz-sky`. Built and tested in the cloud, **never compiled in Unreal**. No PR until the line is clear.
Designs: `docs/design/fishing.md`, `docs/design/boats.md`.

- Tests: all 3,110 unit tests and 47 whole-game runs pass in the cloud (2026-12-24); six days on the start map with a crewed boat.
- Done: fish stocks in every water, the Fishing job (shore, jetty, traps, set nets, boats), 22 fish, three boats with holds, crews,
  voyages, leaks and sinking, the slipway, saves, replay, sounds, all models with solid shapes.
- **Before the PC test**: join `3rk0iu/boats-pack.tar.gz.part-*` (project files), check it against `boats-pack.sha256`, unpack into
  `Rim3D_Codex`. The steps sounds, codex-models, codex-art and water-art make the rest.
- Smokes: load buildings aircraft animals water. By hand: a canoe from the bank, the fishing boat's trip, a boat at a jetty.
- Look at: whether the waves in the picture match the boat's bobbing, the wheelhouse glass, the wheel and rudder turning the right way,
  hands on the wheels, spray at the bow, no dust over water.
- Changed for others: `nearestShore` in `Water.cpp` looks in rings (faster, takes a shortest distance); `Movement` walks up to 120 m
  to a shore; someone in a boat doesn't swim (`Sim::pawnSwimming`); `Aircraft` and `Save` set the clock after loading, so an order given right after loading counts.
- Not done: diving, whales and sharks (wildlife thread), sea battles.
