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
- Not done: districts inside a colony map with walkable ground, live pawns in the crowd places, shop signs and water in the
  Unreal view.
- Reads the layout of city branch gklgn0 and the highways of 3divcl; shop signs from 72cfxk.
- `tools/signs/fonts.json`: LuckiestGuy moved to `apache/` upstream, link and licence fixed.
- **Paused 2026-12-22 to save usage. Next:** compare the final render (`/work/d/g8.jpg` in the container) with the concept, check the
  last local tests (`/work/d/ctest.txt`) and the GitHub run on this branch, then send sneed the side by side with what still differs.
