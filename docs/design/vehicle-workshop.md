# Vehicle workshop (pre-made structure)

sneed, 2026-12-13: a 20 x 16 x 9 m vehicle workshop from his concept picture, blueprint and spec, modelled by Codex Astra
6.3 (high effort) in Blender 5.3.1 as a photoreal kit, shown under **Pre-made** in the Blueprints tab, every tile a
building piece that can break.

## Pieces

44 kit pieces (`data/defs/Things/Workshop.json`, build menu **Workshop**, all steel):

- 20 wall and door pieces, 1 x 1 cell, 3 m tall, 0.5 m thick in the middle of the cell (walls, corner, tee, jambs,
  louvres, pipe stack, divider, office glass, roller door housing and header; big and small roller doors that lift, hinged
  person and office doors). A door model is the frame (`visual.mesh`) plus its leaf (`visual.doorLeaf`: `motion` lift or
  hinge, `distance`, `hingeX`/`hingeY`).
- Decks and roof are **floor looks** (`building.floorStyle`): an upper floor built from that def keeps its def
  (`Map::upperFloorStyle`, saved in the "levels" section v2) and `ULevelsSubsystem` draws its tile model instead of the
  plain slab, with the rail model (`visual.rail`, `WS_Rail`) along open edges (not into stairwells). `WS_F_WallBase`
  (hidden) is the floor under upstairs walls.
- Stairs: two game-standard 1 x 3 flights (`visual.turnEastWest`: the model faces Blender -Y).
- 17 props (crane, lifts, racks, benches, forge, desk, roof plant): set dressing, `building.solid` false for now. Only the
  tool benches do work (below).
- Every piece except floors carries its pre-broken chunks (`visual.chunkMeshes`, `chunkMass`): when it is destroyed those
  pieces fall under physics instead of cubes.

## Mending vehicles

sneed, 2026-12-26. The four **tool benches** along the bay's side wall take the bill "mend vehicle"
(`RepairVehicle`): a colonist with Crafting 4 brings 25 steel and a component and mends a quarter of the hit points of the
worst damaged machine of ours parked in the same room, on the ground floor, within `vehicleBay.reach` (18 m, the bay's
diagonal). Where in the bay it stands doesn't matter; outside the door or on the roof doesn't count. The bill waits while
nothing damaged is there, and the bills panel says so.

It is the star port's rule (`StarPortSystem::mendable`, `docs/design/star-port.md`) with a room in place of a pad, and both
recipes take their numbers from `RepairMachineBase`. Any def with `vehicleBay` and a `workGiver` is such a bench. No research:
the workshop needs none.

## Layout and the preset

`tools/workshop/layout.py` (the cell plan, one piece per cell and level; Astra assembled its previews from it) and
`tools/workshop/make_preset.py` (defs, `data/blueprints/VehicleWorkshop.json`, the kit's `assets/codex_art.json` entries;
reads Astra's `pieces.json`, copies kept in `tools/workshop/pieces/`). Game fit: the bay is 13 m clear, so a steel column
at the back of the bay (spec cell 12, 12) runs through all three levels and holds the roof's middle (ceiling reach 6).

The blueprint is format 2 (parts on upper levels, `BlueprintPart::level`). Pasting plans every level at once: a part
upstairs whose floor is only planned waits in `Construction::deferredPlans` (saved) and is planned for real once the floor
is built; walls waiting that way already count as holders for the ceilings planned over them. The ground gets **concrete**
(RimWorld's Concrete floor, Stonecutting).

## Art

Astra runs: `tools/codex_assets/astra/workshop/` (`_ws_shared.md` + WS_Shell, WS_Decks, WS_Props), outputs in
`Rim3D_Codex\_astra\WS_*`. Each piece's GLB goes to `Rim3D_Codex\<Piece>\<Piece>.glb`; `codex_prep.py` writes its FBX,
chunk and leaf FBXs (`keepOrigin`, shared material slots into `assets/raw/codex/WS_Textures`), and GunArt imports them
(`sharedMaterialDir` /Game/Rim3D/Generated/Workshop/Materials, Nanite on, `partBoxCollision` for the chunks).

## Smoke test

`-SmokeTest=workshop` builds the kit at once on a flat map, takes pictures outside, inside (levels 0 and 1) and after two
big blasts (the bay column and the south wall), and fails if a part will not go in, anything stands unsupported, or the
blasts break nothing and bring nothing down. Phase "shutter": the big roller door is told to stay open; it fails if its cells
ever stand apart ([doors.md](doors.md)), or if the hall has no lamps or daylight of its own ([light.md](light.md)).
