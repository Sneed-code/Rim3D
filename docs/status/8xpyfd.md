# 8xpyfd: hospital and aircraft hangar (12-27)

Asked by sneed: two more pre-made buildings by Astra, for the colony and for towns, and a place where many aircraft can land and be mended.
On `mks6fz-people` + `1vqpra` (aircraft traffic) + `a35xyd` (calling mounts). No PR: for the last pack. Never compiled in Unreal.

- Blueprints "Hospital" (32 x 23, three storeys, landing pad on the roof) and "Aircraft hangar" (44 x 37, two 14 x 6 m doors, two pads), 84 new
  pieces. Design: `docs/design/preset-buildings.md`, "Hospital and aircraft hangar".
- New outsides after sneed's comment the same day (bars on the windows, bland walls, odd green): brick, render, plain glass; pale sheet, slate trim, bay numbers.
  45 models are changed or new, so copy them all again. `tools/presets/outside.py`.
- New rules: walls that carry a ceiling 10 cells (`building.ceilingReach`), doors two storeys high (`building.doorHead`), a town preset may name a blueprint.
- `modern_town_a` has both. A town's goods now count on every storey and in its people's arms (they were lost for the hour before).
- Models: `/mnt/project-files/8xpyfd/hh-briefs/pieces/` (84 GLB, pictures named `../textures/...`: its own `textures/` plus `ro6qp7/fn-briefs/textures/`).
  Install: each `<Piece>.glb` to `Rim3D_Codex\<Piece>\`, both texture folders to `Rim3D_Codex\textures\`, then the art steps codex-models, codex-art, solid-shapes.
- New tools: `tools/solids_cloud.py` (solid shapes without Unreal), `tools/mend_doubles.py` (mends flickering faces); `check_doubles.py` now puts parts
  where they stand and leaves the half-built look out.
- Changed on the Unreal side: `BuildingSubsystem.cpp/.h` only (the tall door's leaves gather under the top). simcheck and uecheck pass.
- Saves: nothing new of its own.
- Smokes: `buildings`, `workshop` (shutters), `aircraft`, `starport`.

Look at on the PC: the hangar door going up in one piece, a gunship rolling in, glass of the hospital windows and doors, the lift door of the emergency
hall, the roof pad with a craft on it, frame rate inside the hospital (2,700 pieces).
