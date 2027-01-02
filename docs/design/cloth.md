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
| Clothes: shells, wrinkles, holes and fraying | `ClothWorn.h/.cpp`, `ClothFolds.hlsl`, `ClothWrinkle.hlsl`, `ClothDamage.hlsl` |
| What is left of them on torn pieces | `ClothTorn.h/.cpp`, `GoreRag.h/.cpp` |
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

**Every** garment of the people near the camera moves, not only capes and skirts (sneed, 2026-12-24: "everything in the game as a universal rule"). `WornShell::dress` cuts a garment into shells by
the bones that carry it: a sleeve each, a trouser leg each, the trunk; a skirt, robe or coat is one shell round both legs. Each shell is a grid that lies where the body carries it, may leave
that place by a few centimetres (nothing at a collar, waist or crotch, most at a hem) and is simulated over the wearer's measured body. Every drawn point moves as far as its shell does there, so
lining, cloth and trim go together. The garment itself is **not** changed, so it holds for every race and body build. Material: `"worn"` in `assets/cloth_pieces.json`, else from how the garment
tears (woven: shirting, knit, leather); `still` for plate. A new garment needs nothing.

- Within 12 m (`UClothSubsystem`), at most 40 shells, coarser past 4.5 m, fewer when a frame's work passes `Cloth.WornMs` (3 ms). Under a coat only what shows is simulated.
- Someone standing still falls **asleep** (`WornCloth::asleep`): no work until they move, are hit, or the wind rises.
- Limits: a coat open at the front moves as if it were buttoned.

### Capes

A cape is found by its name (`"cape": true` in `assets/cloth_pieces.json`: Cape, Cloak, Mantle) or by its shape (from the shoulders to under the hips, wide open on one side, no sleeves). `WornShell::hang` lays it out as
**one open sheet** round the neck and over the shoulders. Fastened at the collar and a hand down its front edges, a little play over the shoulders, free below that: it trails a runner, falls over the head in a roll,
lies on the ground and comes back down. No garment wears one yet (the janissary with the blue cape was replaced 2026-12-22); a new one needs only a mesh skinned to the chest with such a name.

- It is swept along by the wearer's whole measured body (`Sheet::sweep`: from where each part was to where it is, so a fast leg doesn't pass through), keeps 5 cm off it for what is worn under it, more at the feet for
  shoes, and lies over holstered weapons and packs (`ClothWornGear`). It stays above the ground (`Ground` in `CarryWorn`) and doesn't pass through itself (`Sheet::apart`).
- A body part pushes it out without throwing it (no speed is gained by being deep in something), rubs by how hard it presses, and the sheet is only so stiff (`kCapeStiff`) that it stays calm at the
  half rate: stiffer ones trembled at the shoulders by a centimetre.
- Cut one so that its front edges run back **over** the shoulders. An edge that hangs before the arm in the pose it is made in goes through that arm.
- Cost, cloud, one core: about 3 to 4 ms for each 1/30 s in motion near the camera, half that past 4.5 m; asleep nothing.
- Limits: it doesn't know chairs, beds and walls, the ground is level under it, and it hides nothing (a hood goes with the head).
- `tools/cloth/cape_film.py walk|roll|wind` films one on a preview body and measures how deep it goes into the skin, and which clothes under it show through (first > last: only measures). Bodies there are measured from their skin alone, as in the game: measured with their
  clothes on, the cape bumps into itself.

## Wrinkles

A grid of a few centimetres can't hold a shirt's fine folds. `ClothFolds.hlsl` (`ClothWrinkle.hlsl` for the material) reads how far the shell is pushed together there and which way, and raises folds across
it, as wide as the stuff makes them (`foldWave`: fine in shirting, broad in leather). They run where the arm bends or the waist twists and go when it straightens.

## What stirs it

`UClothSubsystem::Knock` (a blow), `Shot`, `UWindSubsystem::Blow` (blasts: the same air as hair and smoke, `BlastAir.h`), `Passing` (vehicles and big animals push it aside and drag air behind them), rotor wash, wind, and people's bodies. All of them reach hanging and worn cloth alike.

## Holes and fraying

Each hit that reaches a worn piece leaves a mark in the sim (`ClothMarks.h`: hole, slash, burn or rip, where and how big; at most 8, saved, gone when repaired; which damage makes which:
`cloth` in the damage types). `damageTexels` puts them on the garment, `T_ClothMarks` carries a row a garment, and `ClothDamage.hlsl` draws them by the stuff: cut threads round a bullet hole, a ladder below it
in a knit, threads across a slash, a raw edge in leather, char round a burn. Wear (`Durability`) thins knees and elbows down to the bare threads and frays the hems. Drawn within 20 m at any setting.
Holes show what lies in their shade: nothing is cut through, because the skin under clothes is not drawn.

## Torn cloth

What is left of a garment on a burst or cut piece (`TornCloth`, `GoreRag`) is simulated by the same solver over the piece's own skin: held where the garment goes on, free towards the tear, limp (it keeps a tenth of
its sewn roundness), ripped in strips, pulled by the piece's own flight. It falls on the ground beside it and **always comes to rest** within about 2 seconds of the piece lying still, then costs nothing. At most 8 move at
once within 14 m (`Cloth.TornNear`); the rest are settled once, when they land.

## Setting and cost

Two settings. `Gfx.ClothWorn` ("Moving clothes"): Off, clothes and capes sit still on the body and cost nothing (their holes and wear are still drawn); Low, only the nearest two or three people's within 4 m at half the
steps; High (default), everybody's within 12 m. `Gfx.Cloth` ("Moving cloth", flags and awnings): Off hangs still with its folds, Low the films, High (default) also near cloth. Near cloth is worked out beside the game on other cores and shown a frame later. Measured in the
cloud on one 2.x GHz core: about 1.5 ms for each cloth for each 1/60 s; so 12 cloths and 6 garments are about 26 ms of work, spread over the cores (about 2 to 3 ms on a 12 core
PC, **not measured in Unreal yet**). Clothes: 2 to 2.6 ms of one such core for each whole suit in motion for each 1/30 s, on the other cores, held under 3 ms a frame in all; a torn piece about 0.6 ms for its few
seconds; still cloth nothing. These are **estimates from the cloud**, to be measured on the PC (`Cloth.Dump`, fps at Off, Low and High). `Cloth.Dump` says what it costs. The material reads about 47 picture samples for each point of a cloth; nothing for models without cloth.

## Lumen's photographs

Lumen photographs each model once, from six sides, for the light that bounces off it. There the cloth hangs as it was modelled and its
sum is left out (`LUMEN_CARD_CAPTURE` in `ClothVertex.hlsl` and `ClothPixel.hlsl`): it would run three times for every pixel, and the
city's cloth materials crashed the graphics card in that pass (PC, 2027-01-02). Anything heavy added to a material's points or surface
that Lumen doesn't need gets the same few lines. `tools/cloth/check_shader.py` fails when the cloth reads a picture there.

## Checks

- `Tests/ClothTests.cpp`: holds together from calm to storm, wind and water, indoors, bodies and walls, film loop, near against far, dressing, detail levels, clothes, and that the shader text run as
  C++ gives the same as the solver's own sum. **Change `ClothShader.hlsl` and `ClothMotion.cpp`/`ClothPiece.cpp` together.**
- `build/cloth --stats` every hang at every strength: stretch, lean, cost. `python3 tools/cloth/check_shader.py build/cloth <dxc>` compiles the material text with the compiler Unreal uses.
- Smoke `sky`: `sky_cloth_breezy`, `sky_cloth_storm`.
- Pictures: `build/cloth --scene` then `tools/cloth/film.py` in Blender. Before beside after: `tools/cloth/show_film.py` (walking, hit and shot, awnings) and `torn_film.py` (a torn piece, cut by the game's own code in
  `torn_piece.cpp`). In a film check the crotch, armpits and hems first: that is where shells meet.
