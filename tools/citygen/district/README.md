# District builder and street-level previews

Rules: `docs/design/city-district-rules.md`.

    make OUT=/tmp/dist                    # builds the command line tool and runs the tests
    /tmp/dist/district --tile C4.json [--tile ...] --highway hw.json --focus 2705,3625 --radius 215 \
                       --out place.json --fronts fronts.json
    simrun --shopfronts sf.json --shopfronts-in fronts.json --seed 6650 --hour 20
    python3 ../../signs/bake.py sf.json bake --fonts FONTS
    python3 -I render.py --place place.json --highway hw.json --signs sf.json --bakes bake --bodies BODIES \
                         --view market --out market.exr --width 1672 --height 941 --samples 64
    python3 -I grade.py market.exr market.jpg --mood night

`hw.json` comes from the highways module's `highway_cli` for the same tile. Views: `market`, `market_side`, `bridge`,
`street`, `roof`, or any `--eye forward,right,height --at ...` along the market lane.

| File | What it does |
|---|---|
| `District`, `Lots`, `Facades`, `Dress` | the rules: lanes and vistas, lot packing, fronts, stalls and street life |
| `kit.py` | procedural pieces (`DX_*`) and simple stand-ins for highway parts the kits lack (`HW_*`) |
| `materials.py` | materials from Poly Haven photo scans with wear, damp and dyes |
| `signs.py` | hangs the baked shop signs, awnings and paint |
| `people.py`, `extract_poses.py` | crowd stand-ins: the game's own bodies and clothes posed from the project's mocap clips |
| `render.py`, `grade.py` | Cycles picture, then haze, glow and film grade |

`render.py` reads finished pieces from `$RIM3D_PIECES` (`blend/` building, street and highway kits, `ph/` Poly Haven
props, `people/`) and scans from `$RIM3D_SCANS`. None of these are in Git.
