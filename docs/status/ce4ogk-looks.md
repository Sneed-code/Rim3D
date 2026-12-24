# Looks branches put together: sky entry, wet ground, mech sounds (2026-12-22)

sneed (2026-12-22) asked for the finished, parked branches to be fitted together. This is n2t2mo (atmospheric entry heat by
rules), lg7ley (wet muddy ground) and fyqkme (mech sounds) in one branch, with no clash between them; each keeps its own note.
**No PR until the coordinator says the PC line is clear.**

**Never drawn in Unreal yet:** the entry sheath, hull glow and trail materials, and the whole mud and puddle layer. Look at
both in pictures before trusting them. Both rewrite generated materials (art steps fight-materials, terrain-textures and
terrain-materials). Clashes with the terrain branches (btlxe6, zor194, 3divcl) in `TerrainMaterialsCommandlet.cpp` and
`assets/terrain_textures.json`: whichever comes second has to merge both ground materials by hand.
