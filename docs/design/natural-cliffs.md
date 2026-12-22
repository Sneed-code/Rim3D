# Natural cliffs

One system dresses every natural rock wall, inland and on the coast (sneed 2026-12-22: the smooth coastal lump and the
inland columns clashed). Looks only: which cells block, and mining, are as before.

## Shape (`Map.cpp`)

Range outlines wander (`mapGenOutline`), hilltop rock has a broken rim (`mapGenRockEdge`), crests run into spurs and gullies
(`mapGenCrest`), and hard and soft beds make cliff bands and ledges (`mapGenBeds`). The land past the map edge uses the
same functions. This changes maps, so old saves of big maps don't match.

## Dressing (`Cliffs.cpp`, numbers in `data/defs/Rules/CliffScans.json`)

- **One rock per map**, picked by the map seed: granite, limestone, sandstone or basalt. `rocks` lists each one's scans,
  `looks` its colour and how far the scans' own colours are pulled to it.
- **Rock skin** (`TerrainDress::rockSkin`): the drawn rock starts at the ground on a natural wall's edge, has a low bank,
  then climbs steeply. Dug walls stay sheer. Unreal and the preview both draw it.
- **Courses**: scanned cliffs (Megascans) stand in rows up the skin, turned to the slope. A scan is pushed in until nothing
  of it is over walkable ground below 2.3 m (it may lean 0.3 m over the edge), and is dropped if its back or ends would show,
  if it would cross a dug-out cell, or if it would stand in front of a waterfall. Another scan is then tried.
- A scan whose lower edge hangs out over the course under it is tucked in (`footGapM`) while enough of it still shows.
  Plants rooted too deep behind a scan's face are left out (`bushBuriedM`, `treeBuriedM`).
- **Talus and rubble** lie at the foot; **plants** root on ledges and easy slopes, thinned by the biome's `plantDensity` and
  by salt water.
- The old rock kit still dresses dug walls and waterfalls (`terrain-rules.md`). Mining rebuilds the chunks round the cell.

## Unreal

`TerrainSubsystem` draws the skin (soil where it lies easy, the map's rock colour where steep). `TerrainDressSubsystem`
draws the pieces and passes moss, wetness, rock colour and water height per piece. `M_RockPBR` (`RockKitArt`, `CliffLook`)
adds the shared colour, streaks, moss and the tide's dark band. Fab's normal maps are OpenGL.

Art steps: `cliff-scans-models` (reads `Rim3D_Codex\Megascans`, cuts the scans' flat skirts), `cliff-scans-art`,
`cliff-scans-look`. After adding a scan, run `tools/cliffkit/measure_scans.py` first.

## Preview

`simrun --dress-json` then `tools/terrain_preview/cliffs_textured.py` (Blender Cycles, real scans). Its trees, ground and
sea are stand-ins for the game's. A full-size shot needs about 10 GB of memory.
