# One real Thalassa district (2026-12-22)

sneed 2026-12-22: "do it all" (one real Thalassa district matched to the concept art), then "wanna try improve it? ... also
the shapes etc." and "workflows you learn form this are retained". Branch `claude/project-thread-dhl24z`, cloud only,
**no PR until the coordinator says the PC line is clear**.

- Place: Harbourside, tile C4 of layout A. The square under the highway matches "Rainlit Commons Beneath the Ringway" from its
  own camera; the market lane matches "Night market procession".
- **How to do it again: `docs/design/art-playbook.md`** (loop, sizes, surfaces, light, detail settings, brief for Astra).
- The rules are in the sim (`ColonySim/CityDistrict.h`): streets, square, facades, stalls, crowd places, four graphics
  settings, measured solid shapes. 13 tests. Rules: `docs/design/city-district-rules.md`.
- Pieces: 110 of our own (`data/city/district_pieces.json`), 95 ready-made (scanned props, highway, shop row and street kits).
- Unreal side, **written and checked with uecheck only, never compiled or run**: `DistrictArtCommandlet` (models, six master
  materials), `UDistrictSubsystem` (draws a scene), smoke `district` (pictures and frame times at Low to Ultra), Debug scene
  "City district", art step `district-art`.
- Needs on the PC first: `Rim3D_Codex/CityDistrict/{kit,borrowed,scans}` (about 0.9 GB, made by the scripts in
  `tools/citygen/district/`, see its README; they live only in the cloud container until copied) and the plant library's art
  step (branch zpm2gg) for palms, vines and shrubs. Without those plants the smoke fails with their names.
- Only the PC can prove: that it compiles, the look of the materials, lamp brightness (first guess), frame rate per setting.
- **Walkable since 2026-12-22**: one coastal town of every world is Thalassa, its map is this district (`CityGround.h`, rules doc "On a
  tile's map"), with 60 living people round the square. Developer travel (branch dugvkj, merged in here) lands on the square. Tests:
  `CityGroundTests.cpp`. PC smoke: `devtravel` has a new phase `devtravel_city`; the drawing over the map has never been run.
- Close-up pass: lamp posts, guard rail, storm lanterns, cook's counter, rope lashings. Still off beside the art: rail and post tops too
  dark, people's poses and clothes, white hanging light panels, highway light trail. The guards wait for the imperial armour job.
- Not done: entering buildings, shop signs and water in the Unreal view, people sitting or serving in their places.
- Reads the layout of city branch gklgn0 and the highways of 3divcl; shop signs from 72cfxk.
- `tools/signs/fonts.json`: LuckiestGuy moved to `apache/` upstream, link and licence fixed.
