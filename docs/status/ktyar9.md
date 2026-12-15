# City roads, pavements and breakable street props (2026-12-15)

sneed asked 2026-12-15 for buildable roads and pavements with a gritty city look, all the props, sounds, and
breakable small props; cities to visit come later. Sim: road network (`Roads.h`), kinds Track/Street/Road/Avenue/
Footpath as data, junctions, zebra crossings, kerbed raised pavements (`raiseAt`), floors laid by builders, blast
craters/wear/scorch, repair order, save and replay, tests `RoadTests.cpp` and a sound test for prop hit/break cues.
Unreal: `URoadSubsystem` (procedural road meshes, painted lines, holes, kit props), Roads tab in orders, smoke
`roads`. Art: 88 Codex Astra models (41 road kit, 47 street props in `StreetProps.json`) and 143 sounds. Detail in
`docs/design/city-roads.md`. **Road kit GLBs (~20 GB) are copied on the PC from `Rim3D_Codex\_roads\<Run>\pieces`
by the test script; they share material maps (`RoadKit_Textures`).** The `sharedSlots`/`sharedMaterialDir` hunks in
`codex_prep.py` and `GunArtCommandlet.cpp` are the same text as PR #635.
