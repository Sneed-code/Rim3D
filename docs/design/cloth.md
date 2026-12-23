# Cloth

Every loose cloth in the game hangs, folds and blows by **one rule** (sneed, 2026-12-23): flags, banners, awnings, tarps, curtains, washing, covers, and the loose
parts of clothes. Nothing is animated or sculpted by hand. A piece only says what it is made of and how it is held; folds, sag, creases and flutter follow by simulation.
All cosmetic: no sim state, nothing in the sim reads it.

## Why our own simulation and not Unreal's Chaos Cloth

Chaos Cloth works on skeletal meshes with a cloth asset painted by hand for each one, and has no cheap far version that matches it. Our cloths are static models placed in
thousands. One plain C++ solver (`ColonySim/Cloth.h`) makes the resting folds, the far motion and the near motion, so the three agree, and it is tested without Unreal.

## The parts

| What | Where |
|---|---|
| Fabrics (weight, stiffness, air, water, creasing) and ways of hanging (size, where held, gather, sag) | `data/defs/Rules/ClothRules.json` |
| Which models have cloth, which garments are loose | `assets/cloth_pieces.json` |
| Solver: threads, shear, bending, long tethers, wind with eddies, capsules, boxes, planes, itself for bulky pieces | `Cloth.h/.cpp` |
| Far films and near slots | `ClothMotion.h/.cpp` |
| Finding cloth on a model, new sheets with hem, eyelets and rips | `ClothPiece.h/.cpp` |
| Clothes | `ClothWorn.h/.cpp` |
| Materials | `ClothShader.hlsl`, `ClothVertex.hlsl`, `ClothPixel.hlsl`, `ClothWorn.hlsl`, `ClothText.h` |
| Unreal: art step, runtime | `ClothArtCommandlet`, `UClothSubsystem` |
| Without Unreal: numbers, films, pictures, shader check | `Tools/cloth`, `tools/cloth/*.py` |

## Far and near

- **Far:** each of the 16 ways of hanging is simulated once at four strengths of wind (0.15, 0.7, 1.5, 2.5) and kept as a 4 second film that repeats (`T_ClothFilm`, 1560 x 2048,
  26 MB). The material plays the film that fits the wind at that spot (strength, direction, the gust passing, roof, water in the cloth), stretched to the piece's size, each
  piece at its own moment. Costs nothing on the processor.
- **Near:** up to 12 hanging cloths within 16 m (`Cloth.Slots`, `Cloth.Near`) are simulated on 24 x 32 points, starting from what the film shows, and ease in and out over it in
  0.7 s. People's measured bodies ([no-clipping.md](no-clipping.md)) push them aside. `T_ClothLive` carries them to the material, with the frame before for motion blur and upscaling.
- **Still** under a roof (T_WeatherCover, four cells blended, sampled 0.7 m out of its front), heavier when wet.

## Models

`-run=ClothArt` (art step `cloth-art`) writes into spare picture coordinates 1 to 3 where on the cloth a point lies, its hang, turn and size (`ClothPiece.h`). `"fresh": true` replaces a
flat sheet with a fine one with a hem and eyelets; without it the model keeps its own folds and only moves. What is sewn on (`along`: emblems, ropes; `trim`: a border in a slot that also has poles) is laid flat on
the new sheet and cut along the lines of the 24 x 32 simulated points, so it bends exactly with the cloth and never cuts through it. A banner hung on a pole uses `BannerPole`,
which has the pole in it; an awning is one cloth that lies over its bar, even where the model has a roof and a strip. All detail levels share sizes, so nothing jumps between them. The cloth gets
its **own copy** of its material (`..._Cloth`); shared masters stay as they are. A new model needs one line in `assets/cloth_pieces.json`; a model that is not on the PC is passed over.

The surface node adds what a picture cannot: small creases every 0.85 and 0.31 m, dye rubbed pale on sharp ones, soft tone, a stitched line 2 cm from the hem. **No dirt**: that comes
from the weather and wear, from a cause.

## Worn

Capes, coat tails, skirts and sashes of people within 9 m (6 garments, `Cloth.WornNear`). The garment is **not** changed: its loose part is seen as one shell round the body (turn round the
upright axis, height), the shell is simulated over the wearer's measured body, and each point moves as far as the shell does there. Lining, cloth and trim move together, so none goes through
another. Which garments: `"worn"` in `cloth_pieces.json`. Tight clothes stay as they are. Limits: a coat open at the front moves as if it were buttoned; a cape over a coat moves with the coat.
Only garments with bones: a cape that is a stiff model on a bone (the first janissary armour) needs skinning first.

## Setting and cost

`Gfx.Cloth`: Off hangs still with its folds, Low the films, High (default) also near cloth and clothes. Near cloth is worked out beside the game on other cores and shown a frame later. Measured in the
cloud on one 2.x GHz core: about 1.1 ms for each cloth for each 1/60 s; so 12 cloths and 6 garments are about 20 ms of work, spread over the cores (about 2 ms of waiting on a 12 core
PC, **not measured in Unreal yet**). `Cloth.Dump` says what it costs. The material reads about 47 picture samples for each point of a cloth; nothing for models without cloth.

## Checks

- `Tests/ClothTests.cpp`: holds together from calm to storm, wind and water, indoors, bodies and walls, film loop, near against far, dressing, detail levels, clothes, and that the shader text run as
  C++ gives the same as the solver's own sum. **Change `ClothShader.hlsl` and `ClothMotion.cpp`/`ClothPiece.cpp` together.**
- `build/cloth --stats` every hang at every strength: stretch, lean, cost. `python3 tools/cloth/check_shader.py build/cloth <dxc>` compiles the material text with the compiler Unreal uses.
- Smoke `sky`: `sky_cloth_breezy`, `sky_cloth_storm`.
- Pictures: `build/cloth --scene` then `tools/cloth/film.py` in Blender.
