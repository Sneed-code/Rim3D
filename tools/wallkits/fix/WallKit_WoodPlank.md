## Fix

1. **Screen-door / mesh pattern on the boards.** Every board shows a fine regular crosshatch or grid (like fly-screen
   mesh) over the wood, very visible in the close-up and the corner shots. Real weathered boards have no such pattern.
   Find its source (a procedural noise/voronoi/brick/wave node at a regular scale, a normal map with a tiled pattern,
   UV texel aliasing, or a displacement artefact) and remove it. The grain must read as real sawn and weathered wood.
2. **Grain looks like parallel stripes.** Make the grain read as real flat-sawn and quarter-sawn boards: cathedral arches
   and flowing growth rings on some boards, straight tight grain on others, raised grain where weathering eroded the soft
   earlywood (silvered grey surface with the latewood ridges standing proud, in the normal map and real roughness
   changes), checks and end splits near the board ends, nail rust streaks running down from the nails.
3. More variation between the 6 board variants (some silver-grey weathered, some browner and less weathered, one with
   remains of old paint), but all clearly the same wall.
