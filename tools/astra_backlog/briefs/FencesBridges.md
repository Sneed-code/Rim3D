# Job: fences and bridges (replace code-drawn placeholders)

Three game things still draw as code boxes: `Fence` (a low animal-pen fence colonists step over), `Bridge` (light,
wooden, 0.3 m deep, built over shallow water, marsh and mud) and `HeavyBridge` (steel and concrete, 0.4 m deep, blast
and fire proof, also over a river's deep water). A Codex `FenceGate` model already exists: `ref/FenceGate/`
(contact sheet, GLB, README) - the fence must match it (same post size, rail heights and wood finish).

Game rules: one cell = 1 x 1 m, origin at the footprint centre at the bottom, front -Y.
- **Fence** pieces (the same objects in each of the three GLBs below): `Fence_Straight` (1 m along X, ends clean so neighbours meet), `Fence_Post`
  (the corner/end post alone), `Fence_Corner`, `Fence_Tee`, `Fence_End`. About 1.1 m high, posts every 1 m at the cell
  edge (shared by neighbours: put a post at x -0.5 only), 2-3 rails. Three material sets as separate GLBs with the same
  objects: `Fence_Kit_Wood.glb` (weathered hardwood), `Fence_Kit_Steel.glb` (galvanised pipe and mesh),
  `Fence_Kit_Stone.glb` (low stone posts with timber rails). Chunks for every piece.
- **Bridge** pieces in `Bridge_Kit.glb` (top surface at z 0, structure below to z -0.3): `Bridge_Deck` (1 x 1 m of
  timber planks on bearers, tiles seamlessly in X and Y), `Bridge_Edge` (deck cell with a rope-and-post handrail along
  -Y), `Bridge_Pile` (a timber pile going down to z -2.0 under a deck cell, used where it stands in water).
- **HeavyBridge** in `HeavyBridge_Kit.glb` (top at z 0, structure to z -0.4): `HeavyBridge_Deck` (steel grating or
  concrete deck on steel beams, tiles in X and Y), `HeavyBridge_Edge` (with a steel railing and a kerb along -Y),
  `HeavyBridge_Pier` (concrete pier down to z -3.0).
Wet tropical wear: algae and wet darkening on everything below the deck, rust runs on steel, worn plank tops.
Chunks for every piece. Material names start with `FB_`.
