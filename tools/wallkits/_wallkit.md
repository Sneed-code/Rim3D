# Rim3D wall kit brief (shared by every wall kit; read all of it first)

You are making ONE finished, game-ready, PHOTOREAL modular wall kit for Rim3D, a 3D colony survival game in Unreal Engine
5.8 (realistic AAA look like a modern survival shooter or a film set; NOT stylised, NOT game-y low poly). Setting: a
tropical frontier world (hot sun, monsoon rain, humidity), walls built by colonists by hand. The owner wants **fine-grain
hyper-realism and convincing weathering**: up close (camera 0.5 m from the wall) every piece must read as real material,
with real modelled shape, not a box with a photo on it.

Work only inside the current folder. Use Blender 5.x from the command line (`blender -b --factory-startup -P <script>.py`;
blender.exe is under C:\Program Files\Blender Foundation\) and Python (numpy, Pillow) to model, sculpt/displace, UV,
texture and export. Make every texture yourself (procedural noise, painted, baked from high-poly detail): no downloaded
textures. Keep your build scripts in the folder so the kit can be remade.

## How the game uses the kit (so you understand the rules)

The game does NOT use whole wall meshes. It lays out walls piece by piece from this kit, like a real mason or carpenter:
every block, plank, log, stud and trim board is a separate instance placed by code, so walls of any length, corners,
T-joins, crossings, window openings, free ends and up to three storeys all come out right, and when a wall is shot or
blown up the game knocks out exactly those pieces. Your job is the PIECES (and their materials), each modelled once and
reused many times. Because the same few pieces repeat thousands of times, make several clearly different variants of
each main piece (different chips, cracks, stains, grain) so no repetition shows.

Grid and wall facts (metres): map cells are 1.0 x 1.0; a wall stands in the middle of its cell, **0.25 m thick**; one
storey is **3.00 m** high and storeys stack exactly. The game scales a piece a little along its length (0.6x to 1.6x)
and occasionally clips height, so keep detail evenly spread (no single feature that stretches badly).

## Must deliver (in this folder)

1. `<KitName>.glb`: ONE glTF binary with every piece as its own separate mesh object, named EXACTLY as the kit brief
   lists them (e.g. `Block_A`), each object's origin at the centre of its NOMINAL box, transforms applied (scale 1),
   lying side by side in the file (spacing doesn't matter, the game reads them one by one), +Z up in Blender, real-world
   metres, Blender's glTF exporter at default settings (Y-up file, as glTF requires), textures embedded.
   Axes for every piece: **X = along the wall (length), Y = through the wall (thickness), Z = up**. A piece's two big
   faces are its -Y and +Y faces; for pieces that show on both faces of the wall (blocks, logs) BOTH faces must be
   finished. Pieces that sit on one face (planks, sheets) face **-Y** outward; the game turns them for the other face.
2. Materials: at most TWO materials for the whole kit, shared by all pieces: the main one named `<KitName>` (all pieces
   UV'd into one 4096 x 4096 atlas) and, where the brief asks, a tiling one named `<KitName>_Fill` (mortar, chinking,
   cavity) that tiles every 1.0 m in world space (UVs in metres on the fill pieces). PBR maps: BaseColor (sRGB, NO baked
   lighting, NO shadows/AO in the colour), Normal (OpenGL, +Y), ORM (R ambient occlusion, G roughness, B metallic).
   The fill material is 2048 x 2048. Texel density on the main atlas at least 2000 px per metre.
3. Real modelled geometry: bevelled/chipped edges, uneven faces, splits, knots, sag, real depth in the silhouette (look at
   the brief). Use real geometry for anything over ~3 mm deep and the normal map for finer detail. Triangle budget per
   piece is in the brief (the game uses Nanite, so dense is fine; stay within the number given). No hidden internal
   faces, no n-gons, consistent outward normals, clean non-overlapping UV0.
4. `kit.json`: for every piece `{ "name", "nominal": [x, y, z], "actual": [x, y, z] (its real bounds), "tris" }` plus
   the kit-level numbers the brief asks for (course height, joint width, etc.).
5. Previews rendered from the GLB as re-imported into a fresh Blender scene (Cycles, a neutral grey ground, a warm low sun
   plus sky light, filmic/AgX, 1600 x 1200):
   - `preview_pieces.png`: every piece laid out in a row with a 1.8 m grey human silhouette for scale.
   - `preview_wall.png` and `preview_wall_34.png`: a DEMO ASSEMBLY you build with the kit following the layout rules in
     the brief: an L-shaped wall (a 4 m run and a 3 m run meeting at a corner), a T-join off its middle, one free end, and
     a separate lone 1 m wall, 3.0 m high, all 0.25 m thick, seen from the front and from three-quarter above.
   - `preview_close.png`: a 0.6 m wide close-up of the demo wall surface with raking sunlight (shows the fine detail).
   - `preview_end.png`: close-up of the free end and the corner.
   - `contact_sheet.jpg`: all six in a 2 x 3 grid, quality 85, at most 2400 px wide.
6. `README.md`: piece list with sizes and triangle counts, texture list, how you made the detail, anything not finished.

## Weathering and realism (the owner's top priority)

Hot, wet tropical climate, a few years old. Make it physically motivated, not random dirt:
- Rain streaks running DOWN from tops and ledges, darker damp band and splash-back dirt on the bottom 30-40 cm,
  green algae / moss in the shaded joints and near the ground, a few lichen patches, efflorescence or mineral bloom where
  water seeps, sun-bleaching on upper faces.
- Edge wear: arrises rounded or chipped where things knock them, fine hairline cracks, pitting.
- Colour variation piece to piece (each variant its own tone within the material's range) and within a piece.
- Roughness must vary (wet-looking dark joints rougher or smoother as real, polished wear on edges, dusty tops).
- Look at your own close-up critically as a picky art director: anything that looks like a tiling photo, plastic, CG
  noise, stretched UVs or baked lighting gets fixed. Do at least one improvement pass after the first full render.
