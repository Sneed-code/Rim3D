# Wet muddy ground: puddles, mud, tracks and rain haze

sneed (2026-12-20) showed a photoreal aerial picture of a colony after rain (muddy paths between the buildings, puddles in
the ruts, grass tufts and weeds everywhere, grey haze over the hills) and asked for that level of ground realism, with
**every part switchable in the graphics options**. All of it is cosmetic: the sim's weather, ground and pawns decide,
Unreal shows. Nothing here is game state, saved or replayed.

Code: `ColonySim/GroundSurface.*` (the model, plain C++, `Tests/GroundSurfaceTests.cpp`), `UGroundSurfaceSubsystem`
(feeds it and makes the texture), `UTerrainSubsystem::SetGroundSurface` (hands it to the material),
`TerrainMaterialsCommandlet.cpp` (`TerrGroundCode`, the material), `USkySubsystem` (rain haze), `UGraphicsOptionsSubsystem`
(the switches). Numbers: `data/look.json` `"groundSurface"` and `fog.rainHaze`/`fog.rainMist`, `assets/terrain_textures.json`
`layers.mud` and `"ground"`.

## What you see

| Part | What it does | Option (Off / Low / High) | Default |
|---|---|---|---|
| Ground detail | A scanned **mud layer** (Poly Haven `brown_mud_leaves_01`, 2k, CC0, with a height map) on the sim's Mud and Marsh ground and on worn tracks. The height map puts mud in the low spots first and the whole patch once it is thick. High adds **parallax depth** (the mud and ruts look sunken, up to `ground.parallaxDepthCm` 4 cm, within 25 m of the camera). | `Gfx.GroundDetail`: Off = the ground as before; Low = mud layer and height blend; High = plus parallax | High |
| Puddles | Rain fills **hollows and ruts**; they dry over hours after (fast on sand, slow on mud). Water is dark and near mirror smooth, so the ray-traced reflections show the sky and buildings; a darker wet rim round each puddle; ground around puddles stays damp longer. High adds **rain rings** on the water while it rains. | `Gfx.Puddles` | High |
| Mud tracks | Every step a pawn or animal takes wears soft ground; well-walked lines become **muddy paths** (dry they look like packed dirt, wet they are mud) that sink into ruts and hold puddles; unwalked they grow back over about 6 game days. Not on rough stone or laid floors. | `Gfx.MudTracks`: Low updates the ground every 4 real seconds, High every second | High |
| Ground cover | The existing tufts, weeds and dead leaves (terrain.md "The ground cover"): Low is half as many. Changing it rebuilds the terrain (a short hitch). | `Gfx.GroundCover` | High (as before) |
| Rain haze | A grey haze in rain (`fog.rainHaze` x rain rate on the height fog) and a low mist over wet ground at any hour (`fog.rainMist` of the morning mist's density), so the distance greys out like the photo. | `Gfx.RainHaze`: Low is half | High |

The options are in **Settings > Graphics > Ground and weather**; "Graphics defaults" puts them back to High. They are kept
in `GameUserSettings.ini` like the other graphics options.

## The model (colony::GroundSurface)

Per map cell: a kind (Soil, Sand, Mud, Marsh, Hard for rough stone and laid floors, None for water, rock and walls), a
capacity in millimetres, standing water and wear.

- **Capacity**: how far the cell lies under the average of the 5 x 5 cells round it, plus value-noise bumps
  (`microReliefM` 3 cm over 3 m) so flat ground gets scattered puddles too, capped at `maxHollowM` 12 cm; worn tracks add
  up to `rutDepthM` 3 cm of rut.
- **Rain**: rainRate x `rainMmPerHour` (20 mm/h in a thunderstorm, 10 in plain rain), times up to 1 + `runoffGain` in deep
  hollows (they gather the runoff around them). None under a roof. Water over the capacity spills away.
- **Drying**: soaks away at `soakMmPerHour` by kind (sand 25, soil 4, hard 1.5, mud 0.6, marsh 0.3) and evaporates
  (0.4 mm/h at 25 C, none at 0 C). So after plain rain puddles start after an hour or two, soil puddles are gone a few
  hours after it stops, mud holds them most of a day.
- **Wear**: the sim's `BaseWear` keeps the paths ([base-wear.md](base-wear.md)), so they are saved: `groundTread` (0.03)
  each time a pawn walks into a cell, back to 0 over `groundRegrowDays` (6). `setWear` copies them in at each update.

The texture `T_GroundState` (made at run time, map size, one texel a metre, B8G8R8A8, bilinear): R puddle fill, G wear,
B the ground's own mud (Mud 1, Marsh 0.7), A damp. Cell (0, 0) at the world origin, like the wetness cover.

Cost: the update is a parallel pass over the map (a 512 m map is 262,144 cells), once a second at High; the texture is
1 MB at 512 m and is not sent while the map is dry and untrodden. In the material every new part sits behind one branch on
the levels, so with everything Off the ground costs what it did before. Parallax is a 5 to 12 step march only on mud
pixels within 25 m. **Not measured on sneed's PC yet**: the PC test should note the `colony` and `rain` perf phases
before and after (graphics-options.md "Cost").

## Assets

`tools/terrain_textures.py` downloads the mud layer (colour, DirectX normal, height; falls back to `brown_mud_02`,
`brown_mud_03`, then ambientCG `Ground054` if a name is gone) with the other terrain textures; the `TerrainMaterials`
commandlet builds it into `M_Terrain` (art steps `terrain-textures` and `terrain-materials` rerun by themselves when their
files change, then `wet-look`). Without the mud textures the mud borrows the gravel layer and a flat height; an old
`M_Terrain` ignores the new parameters, so nothing breaks before the art steps run.

## Console

`Gfx.GroundDetail`, `Gfx.Puddles`, `Gfx.MudTracks`, `Gfx.GroundCover`, `Gfx.RainHaze` (0, 1, 2). `Ground.Rain 1` forces a
thunderstorm's rain into the puddles (not the sky) and `Ground.Speed 60` runs puddles and tracks 60 times faster, for
looking at; `Ground.Dump` logs cells with water and tracks, updates and their cost.

## Later

Footprint decals in fresh mud, splashes where feet and wheels hit puddles, mud on boots and trouser legs (the grime
layer), vehicles' wheel ruts (weight 3 per step is ready in `footstep`), and wet ground cover drooping in rain.
