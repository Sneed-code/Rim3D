# Terrain rules (2026-12-21)

Astra terrain brief, sim and data. Added hill erosion, range relief, drainage, plant habitat weights and the derived rock kit and cover cache. Tests and the simrun region export accompany the Blender preview. See [terrain rules](../design/terrain-rules.md). **Unreal integration is separate. Recess the backing wall and refresh changed chunks from Sim.** New terrain is regenerated from seed, so old large-map saves can differ.

Pass 2 smooths cover and cliff crests, fits tilted and diagonal stone courses, strengthens hill drainage and groups mountain outcrops. **Read the cache between sim mutations. Apply TerrainPiece::leanDeg around local X before yaw.** Direct map editors call Sim::refreshTerrainDress() when done. The preview shares summit vertices and recesses the backing wall further at convex turns.
