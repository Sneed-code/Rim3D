# Plant library

The sim grows a few dozen plant defs (`docs/design/plants.md`). The plant library decides how each one **looks**: 99 kinds of
jungle and other plants, 770 models, picked by the spot's climate, soil and wetness. It is only looks: the sim never reads it
and saves don't hold it.

## Parts

| What | Where |
|---|---|
| Which kind lives where | `data/defs/Rules/PlantLibrary.json` (by hand) |
| What was built: models, sizes, triangles, materials | `data/defs/Rules/PlantModels.json` (by `tools/plants/build.py`, never by hand) |
| The picking | `colony::PlantLibrary`, `colony::PlantSites` (`ColonySim/PlantLibrary.h`, tests in `PlantLibraryTests.cpp`) |
| Making the models | `tools/plants/` |
| Into Unreal | the `PlantArt` commandlet, art step `plant-art`, from `<Rim3D_Codex>/PlantLibrary` |
| On the map | `UTerrainSubsystem::LoadPlantLibrary` / `PlantKind`; `Terrain.PlantLibrary 0` turns it off |

## Picking

`PlantSites` reads the finished map once, in 4 m tiles: wetness (rain, distance and height to water, hollows and ridges, marsh,
mud, sand), shade (trees overhead), salt (still water that runs off the map's edge beside a sea tile), height above the
water table, and a temperature that falls with height (0.3 C a metre: the game's hills stand for much higher ones).

Each kind has a `niche`: for each of the seven, four numbers, "never below, best from, best to, never above". `draws` says which
plant defs or forest prop groups (`Epiphyte`, `LianaVine`, `FallenLog`...) it can stand for, and how often. `clumpM` is how wide its
patches are, so neighbours match and the next hollow differs. A pick is a pure function of the place, map seed, age and wanted
height. Where nothing fits, and for `keepOld` of the plants (12%), the def's own older meshes are drawn.

Ages: young, grown, old, dying, dead, from the sim's growth, age and hit points (`plantAgeOf`).

Climate figures: FAO Ecocrop sheets for kapok, coconut, rain tree, breadfruit, abaca banana, red mangrove and giant bamboo; Useful
Tropical Plants (tropical.theferns.info) for nipa palm and cecropia. The others are our own estimates in the same bands.

## Making the models

`atlas.py` cuts every scanned leaf into its own piece (`piece_fixes.json`: corrections by hand); `barks.py` makes the barks, clean
and mossy; `sprays.py` lays leaves out as leafy twigs; `kit.py` builds meshes with four detail levels; `recipes/` has a recipe per
built plant and age; `scans.py` lists the plants that are whole scans with their own detail levels.

```
python3 tools/plants/build.py --src <scans> --atlas <atlases> --out <folder> [--only Kapok ...]
```

About 2.5 minutes for all on 4 cores. `tools/plants/preview/scene.py` renders a jungle at eye level with the real picker
(`pick.cpp`). The scans and everything made from them are under the Fab licence: **never commit them** (`assets/manifest.json`).
Quirk: Quixel's "3D plant" opacity maps peak at about 83 of 255 and the colours are far too dark; `atlas.py` evens both out.

## In Unreal

- Meshes keep the sim's axes: what grows on a trunk (`TrunkSide`, `TrunkBase`) faces +Y, its origin on the bark; `CanopyHang` hangs
  down from its origin; `Water` floats on it.
- Nanite draws them (area preserved); the four detail levels serve where Nanite is off.
- Materials are instances of `M_FoliageTex`, one per texture, tint and size step, because the wind needs the plant's height.
  `Dry` / `Dry Colour` wither a leaf, `Hang` swings vines from the top. What a trunk carries only flutters: it doesn't
  follow the trunk's sway, which near the ground is a few centimetres.
- The forest generator's props can use the same library through the group names in `draws`.
