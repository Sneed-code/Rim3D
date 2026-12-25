# Tropical clan village by Neon (branch claude/project-thread-llxo7d, 2026-12-21, no PR)

Trial (sneed): Gemini 4 Neon HIGH writes procedural textures and the village generator rules and code for a tropical
clan village, in the style of the shop row and urbworld street generators. Branch only; "if it's good we'll use it".

- `tools/tribalvillage/`: Neon's `DESIGN.md` (six-pass shape grammar, stilt floors, 66-piece kit list, hit points,
  collapse, fire, seed-plus-damage saves, texture budget ~176 MiB), `REPORT.md`, `code/` (plain C++20
  `colony::tribalvillage`, `village_cli`, tests), `textures/` (numpy/Pillow seamless PBR generator, 8 materials:
  thatch, bamboo, bamboo slat, mud, carved wood, timber, two woven mats), `preview.py` (Claude's Blender preview of
  the JSON with the textures), `neon/` (brief, pass 2 critique, PC runner), `previews/` (pass 1 vs 2, renders, sheet).
- Neon ran on sneed's PC as two light side-lane queue jobs (files only, no Blender/compiles there): pass 1 25 min /
  446k tokens, pass 2 35 min / 606k tokens. Everything else in the cloud: both passes compiled first try with
  `-Wall -Wextra -Wpedantic -Wshadow -Werror` (GCC 13) and passed their tests; MSVC not tried yet.
- Not wired into the game. Next if sneed wants it: move the generator into the sim (`ColonySim/TribalVillage.h`,
  doctest tests), hook it into settlement maps for clans in tropical biomes, Astra jobs for the 66 pieces, Unreal
  instancing as the shop row plans.
- Build here: `g++ -std=c++20 -I<ColonySim/Public> tools/tribalvillage/code/TribalVillage.cpp tools/tribalvillage/code/village_cli.cpp`;
  textures `python3 tools/tribalvillage/textures/make_textures.py --out DIR --size 2048`; render
  `python3 tools/tribalvillage/preview.py --village v.json --tex DIR --out shot.png --view aerial|plaza` (pip bpy 5.3.1).
