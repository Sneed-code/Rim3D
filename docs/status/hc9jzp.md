# hc9jzp: the 18 pre-made buildings in the game (12-27)

Asked by sneed: the 18 buildings approved in December as ready blueprints. Never compiled in Unreal, never seen in the game. No PR: for a pack.

- All 18 (and the growing hall, boathouse, armoury) are in Blueprints under "Frontier": they build to the last piece in every direction and on
  slopes, are wired, lit, warm or cold as they should be, people reach every room, beds and shelves work, placing one again mends it.
- After sneed's words on the hospital (12-27: bland, bars, colours): each building has its own walls and roof by purpose, clear glass, brown wood, dark
  steel, few lamps, posts every third metre. `docs/design/preset-buildings.md`, "Finishes, roofs and windows".
- Sim: ground planned to a height keeps it when a wall is planned on it (`Map.cpp` planGround), conduits lie on slopes, `building.sameShapeAs`.
- Unreal side: `FinishShared.h` (new), `BuildingSubsystem`, `LevelsSubsystem`, `WreckSubsystem`, `PitchedRoofSubsystem`, `RoofLookSubsystem`; commandlets BuildLook
  and BuildingDetail. simcheck and uecheck pass.

PC files: `Rim3D_Codex\_presets\` FT_Shell, FT_Base, FT_Props_*, FT_Sounds, all there since 12-15; nothing to copy.
Art steps: `preset-pieces` (new; internet, about 10 minutes, 4K pictures), `stuff-textures`, `surface-materials`, `codex-models`, `codex-art`,
`building-detail`, `build-look`, `solid-shapes`.

Look at on the PC: brick and boards on the walls (not the kit's pale render), glass you can see through, the roof's sheet and gable matching the wall, a
half-built wall in its finish, pieces of a broken wall in its finish, frame rate in front of the apartments (clear windows aren't Nanite).
Weak: the rust roof is rather red; the floors' shine is guessed until the real pictures come (`tools/presets/floors.py`); light on upper storeys is
only the lamps' own.
Clashes with 8xpyfd (hospital) in `make_preset.py`, `layout.py`, `codex_art.json`, `Research.json`: keep both sides' code, then run
`python3 tools/presets/make_preset.py`, which writes the last two again.
Models: 92 of the 198 parts had faces lying in one another (they would flicker); `preset-pieces` mends them while it copies (`tools/mend_doubles.py`, from
8xpyfd, here it also leaves out the `__C01` pieces: keep this line when merging). Five keep under 90 cm2.
Tests: all 379 test files pass here (12-27); the online run (Windows too) still has to be done, the machines were busy with PR 735.
Smokes: `buildings`, `levels`, `walls`.
