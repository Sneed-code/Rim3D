# District builder and street-level previews

Rules: `docs/design/city-district-rules.md`.

    cmake --build build --target district   # the rules are part of the sim (ColonySim/CityDistrict.h); this is their command line
    build/district --tile C4.json [--tile ...] --highway hw.json --focus 2810,3610 --radius 215 \
                   [--detail low|medium|high|ultra] --out place.json --fronts fronts.json
    simrun --shopfronts sf.json --shopfronts-in fronts.json --seed 6650 --hour 20
    python3 ../../signs/bake.py sf.json bake --fonts FONTS
    python3 -I render.py --place place.json --highway hw.json --signs sf.json --bakes bake --bodies BODIES \
                         --view commons --out commons.exr --width 1672 --height 941 --samples 64
    python3 -I grade.py commons.exr commons.jpg --mood dusk
    python3 side_by_side.py concept.png commons.jpg compare.jpg

`hw.json` comes from the highways module's `highway_cli` for the same tile. Views: `commons` (the concept picture's own camera), `market`, `market_side`, `bridge`,
`street`, `roof`, or any `--eye forward,right,height --at ...` along the market lane.

| File | What it does |
|---|---|
| `kit.py` | procedural pieces (`DX_*`) and simple stand-ins for highway parts the kits lack (`HW_*`) |
| `landmarks.py`, `commons_kit.py`, `concord_guards.py` | spires, market hall, road piers; stalls and square furniture; the armoured guards |
| `piece_view.py` | one piece alone, close up, in 30 seconds |
| `materials.py` | materials from Poly Haven photo scans with wear, damp and dyes |
| `signs.py` | hangs the baked shop signs, awnings and paint |
| `people.py`, `extract_poses.py` | crowd stand-ins: the game's own bodies and clothes posed from the project's mocap clips |
| `wall_sheet.py` | photographs the district's own walls in all eight finishes (`district --walls 6650 --out walls.json` first), about 2 min a row |
| `far_kit.py` | houses and slabs of the far city, wearing those photographs |
| `green_kit.py` | moss, and the soil, rubble and broken wall of an overgrown plot |
| `emblem_pieces.py` | the empire emblem's models (branch bhmdtz) as library pieces `IS_Emblem`, `IS_Medal`, `IS_EmblemCloth` |
| `render.py`, `grade.py` | Cycles picture, then haze, glow and film grade |

`render.py` reads finished pieces from `$RIM3D_PIECES` (`blend/` building, street and highway kits, `ph/` Poly Haven
props, `people/`) and scans from `$RIM3D_SCANS`. None of these are in Git.

## Into the game

    python3 export_kit.py --out KIT [--part 0/3 ...], then --join --catalogue data/city/district_pieces.json
    python3 export_kit.py --out KIT --materials data/city/district_materials.json
    python3 export_borrowed.py --library BLENDS ... --names a,b,c --out BORROWED, then --join
    python3 get_scans.py --out SCANS
    python3 scene.py --tile ... --highway hw.json --focus 2810,3610 --out data/city/scenes/harbourside.json

    python3 wall_sheet.py --walls walls.json --out SHEET     then copy its three jpgs into BORROWED/textures (and $RIM3D_EMBLEM for previews)

    python3 pack.py --kit KIT --borrowed BORROWED --scans SCANS --out PACK      packs for the PC, lists data/city/district_files.json
    python3 cost.py --tool build/district --scene ... --borrowed BORROWED/borrowed.json      triangles, pieces, draws per setting

`check_shaders.py` compiles the HLSL text of `DistrictArtCommandlet.cpp` in the cloud (needs `glslang-tools`); run it after every change there.

`pack.py --unpack` puts them into `Rim3D_Codex/CityDistrict/kit`, `borrowed` and `scans` on the PC (0.9 GB; `docs/setup/district-pc-test.md`). The art step
`district-art` turns them into Unreal models and materials, `UDistrictSubsystem` draws a scene, and the smoke test `district`
(Debug > City district) photographs it on all four graphics settings.
