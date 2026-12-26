# Star port

sneed 2026-12-15: a star port where flying machines are built, mended and land, made by Codex Astra 6.3 from his
reference picture (`tools/codex_assets/astra/starport/concept.png`): a raised concrete pad with a broken ring and a
cross, amber edge lights and corner lamps, and a steel control building with a glass control room, a door with a
round window, pipes, an air unit, radar, dish, antennas and a radome. Photoreal, destructible, with build stages and
sounds. Unlocked by the new industrial research **Flying machines**.

## Size

sneed guessed 12 x 12 m. The biggest machines do not fit that: the kestrel gunship is 13.5 x 11.5 m, the heron
helicopter's rotor is 14.6 m across, the shuttle 12 x 6 m. So the **pad is 16 x 16 m** (8 x 8 slabs of 2 x 2 m) and
the **whole port 25 x 18 m**: pad on the west with a kerb round it, the control building (6 x 12 m inside the walls,
one storey with a flat roof) on the east, a concrete apron with drains between.

## Kit (Astra)

- Brief: `tools/codex_assets/astra/starport/SP_Kit.md` (one master brief: every piece with its cell size, the pad
  marking pattern in metres, materials, chunks, frames, previews to check against the picture) and `SP_Sounds.md`.
- Layout: `tools/starport/layout.py` -> `layout.json` (cells, pieces, the marking geometry). The pad markings are
  4-fold symmetric, so one quarter's 15 marked slabs plus a plain slab cover the whole pad by rotation.
- `tools/starport/make_preset.py` writes `data/defs/Things/StarPort.json` (51 defs, category StarPort, all gated by
  FlyingMachines), `data/blueprints/StarPort.json` (format 2, research field) and the `assets/codex_art.json`
  entries. Rerun after `pieces.json` from Astra is copied to `tools/starport/pieces/SP_Kit.json` (chunks, frames,
  door leaves, rotors).
- Every piece has a `__Frame` mesh (bare steel and rebar) drawn while it is being built, and `__Cnn` chunks for
  breaking (`breakage.md`, `wall-holes.md`). The control room window's pane is its own part drawn with the shared
  see-through glass (`visual.glassMesh`).

## Astra run

SP_Kit: 208 minutes, 160,462 tokens (medium); SP_Sounds: 5 minutes, 31,850 tokens. 51 pieces, 388 break chunks,
281 placements; 14 shared 4K materials. Astra's own notes: simplified fracture interiors, approximate masses, some
frames over the triangle budget. The building is less glassy than the picture because the layout keeps it to one
window bank facing the pad.

## Rules

- **Pads.** Finished buildings whose def says `building.landingPad` that touch side by side make one pad
  (`StarPortSystem`, `StarPorts.h`). Machines coming home from a trip land on a free pad near them (ShuttleTrips);
  without one they use the map middle as before.
- **Fabrication bench** (`SP_P_FabBench`, `starPort.bench`, reach 30 m) works for the pad nearest it. Its bills
  (`data/defs/Recipes/StarPort.json`):
  - make a skyrider drone or a shuttle (Flying machines), a kestrel gunship (also autocannon research): worked only
    while the pad is free; done, the machine stands parked in the pad's middle, the player's.
  - repair a machine: worked only while a damaged machine of the player's stands on the pad; mends a quarter of its
    hit points.
    Several there: the worst damaged first. The vehicle workshop's tool benches mend by the same rule
    (`StarPortSystem::mendable`, `docs/design/vehicle-workshop.md`).
  The gate is `BillSystem::setGate`; the finish hook `BillSystem::setFinisher`. Numbers are ours (RimWorld has no
  aircraft), marked in the defs.
- The blueprint is locked in the blueprint library until Flying machines is researched.
- Visitor shuttles (`LandingSystem`) are buildings and still land on the landing zone, not on pads: **not done**.

## Sounds

Astra made `SP_*` cues (build by material, welding, glass, fab work loop, repair, doors and roller door, radar/air
unit/console hums, hits on concrete/steel/glass, breaking of concrete, walls, doors, glass, props and the radar,
debris). Each piece names its own `visual.sound` slots: `build` (played while building it), `hit` (struck by a shot),
`break` and `debris` (when it is wrecked), `open`/`close`, the powered hum loops, `step` on the pad, `work` at the
bench and the recipe's `doneSound`. WAVs live in `game/Content/Rim3D/Sounds/cues/SP_*/`.

## Testing

Sim: `Tests/StarPortTests.cpp`. Unreal: smoke `starport` (built at once, views from the picture's angle, inside,
a shuttle made on the pad, blasts, wreck).
