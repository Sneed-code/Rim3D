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
  then climbs steeply. Dug walls and the wall behind a waterfall stay sheer. Unreal and the preview both draw it.
- **Courses**: scanned cliffs (Megascans) stand in rows up the skin, turned to the slope. A scan is pushed in until nothing
  of it is over walkable ground below 2.3 m (it may lean 0.3 m over the edge), and is dropped if its back or ends would show,
  if it would cross a dug-out cell, or if it would stand in front of a waterfall. Another scan is then tried.
- A scan whose lower edge hangs out over the course under it is tucked in (`footGapM`) while enough of it still shows.
  Plants rooted too deep behind a scan's face are left out (`bushBuriedM`, `treeBuriedM`).
- **Patches**: steep spots the courses left bare get a smaller scan (`patchTries`, `patchMinM`, `patchMaxM`). About 5% of the
  steep rock still shows the drawn skin.
- The drawn skin draws back behind the scans on it (`skinBackM`), so its plain ridges don't stand out between them.
- **Waterfalls and dug walls**: scans pressed flat against the sheer face (`slab`), the same rock as outside. Behind the water
  they stand out 0.1 m at most. In a tunnel they stand 0.27 m into it at most, on blocks of 4, 2 or 1 cells on fixed lines, so
  digging elsewhere changes nothing here. The plain wall goes back 0.35 m behind them.
- **Talus and rubble** lie at the foot; **plants** root on ledges and easy slopes, thinned by the biome's `plantDensity` and
  by salt water.
- The old rock kit (`terrain-rules.md`) dresses a map only when the scanned cliffs are off. Mining rebuilds the chunks round
  the cell.

## Unreal

`TerrainSubsystem` draws the skin (soil where it lies easy, the map's rock colour where steep). `TerrainDressSubsystem`
draws the pieces and passes moss, wetness, rock colour and water height per piece. `M_RockPBR` (`RockKitArt`, `CliffLook`)
adds the shared colour, streaks, moss and the tide's dark band. Fab's normal maps are OpenGL.

Art steps: `cliff-scans-models` (reads `Rim3D_Codex\Megascans`, cuts the scans' flat skirts, closes holes, and carries the open
rim of a wall scan on into the rock so an overhang has an underside), `cliff-scans-art`,
`cliff-scans-look`. After adding a scan, run `tools/cliffkit/measure_scans.py` first.

## Preview

`simrun --dress-json` (`--dig X,Y,W,H` digs a tunnel first) then `tools/terrain_preview/cliffs_textured.py` (Blender Cycles, real scans). Its trees, ground and
sea are stand-ins for the game's. A full-size shot needs about 10 GB of memory.
