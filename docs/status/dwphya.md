# Jungle that holds up close (2026-12-24)

Branch `claude/project-thread-dwphya`, on top of `bn7uf0`. No PR until the line is clear. Never compiled in Unreal.
Design: `docs/design/plant-library.md`.

**In it**

- Leaves at real size (they were two to three times too big), sheets at 4096 px, single bent leaves on the outside of every crown.
- New kinds: EdgeTree, ThicketShrub, SeedlingCarpet, MeadowHerbs (103 kinds, 810 models). Plank roots that looked like fins are now surface roots.
- Ground cover and the forest generator's vines, trunk ferns, logs and litter come from the plant library.
- Wind: `wind_check.py` on all 810 models. Fixed: roots slid over the ground, fallen logs swayed.
- Leaves no longer glare in the sun or get darkened by their roughness map; plants of a kind differ a little in colour.

**On the PC, before its test**

1. Copy `<Rim3D_Codex>/_cloud/dwphya/PlantLibrary_new` (the 935 changed files; Fab licence, never in Git) over `<Rim3D_Codex>/PlantLibrary`. Not earlier: the branches before this one use the old models.
2. Art steps `foliage-materials`, then `plant-art`.
3. Smokes `load` and `animals`; look at the forest's edge from 2 m, 10 m and the landing.

Cloud tests: all 46 pass, `check_defs` and `uecheck` too (the dressing stopwatch test only with the machine quiet).

**Only the PC can prove**

- That it compiles, and the look in the game's own light (the pictures are Blender).
- Frame rate and memory: a canopy tree went up to about 75,000 triangles (Nanite), ground cover to 60 m. Turn down first: `libraryShare`, `edgeChance`, `cullDistance` in `data/look.json`.
