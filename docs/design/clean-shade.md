# Clean shade and sharp textures

sneed, 2026-12-26, from the same video as the tone curves: noisy shadows and blurry textures are the other half of "the Unreal look". What follows
is what was measured in our own game, and the rules that keep it right.

**The switch:** Settings > Graphics "Clean shade and sharp textures" (`Look.FineLight`, on) turns the finer bounced light and the bigger room for textures off while you
play; `data/look.json` holds both sets, `settings` ours and `unreal` Unreal's. The smoke tests always run with Unreal's lighter ones, whatever is saved; only
`Look.FineLight 2` turns ours on in a test (smoke `look`, `shade_ours`).

## Why shade was grainy

1. **The game ran on Unreal's "High" step**, which works out bounced light on a grid four times coarser than "Epic" (a probe every 32 pixels instead
   of 16, each way) and takes shortcuts between the probes. `data/look.json` `quality.levels[].settings` now sets those by hand for High: the shade of Epic,
   everything else as it was. It costs some frame rate, not measured yet (smoke `look`, pictures `shade_unreal`, `shade_ours`).
2. **Things blacker than anything real.** Shade is lit by light that bounces. Charcoal gives back 2% of the light, fresh snow 80%. A wall of ours gave back
   0.5%: next to it the bounced light is nearly nothing, and what is left is grain. Most of our things are fine (772 painted parts measured: typically 5 to 15%).

**Rule: nothing gives back less than soot.**

| what | how | checked by |
|---|---|---|
| walls, floors | tint in `assets/stuff_textures.json` so that the average lies between 3% and 80% | `tools/reflectance.py` (GitHub) |
| ground photos | too dark ones are brightened once as they are downloaded, by one factor, so grain and contrast stay | the same, from `tools/terrain_textures.py` |
| every model | soft floor in the grain shader (`MicroSurfaceShader.hlsl`, `microColour`): only the blackest texels move, colour is kept | `tools/tests/test_reflectance.py` |
| new models | mark `dark`: over a third of it under 2%. Not hair, eyes, prints, or metal | `tools/check_surfaces.py` |

A new wall or floor picture: add it to the list, run `python3 tools/reflectance.py --measure`, and commit `assets/reflectance.json` with it.

`film.bounceBoost` (1.25) lets surfaces pass on a little more light than they show (Lumen's Diffuse Color Boost; keep it under 2, 1 is off).

## Why textures were blurry

1. **Too little room.** "High" gives streamed textures 800 MB, whatever the card. The steps now give 1000, 1500, 3000 and 4000 MB, but never more than a quarter of the
   card's memory (`TextureReport::PoolFor`), and sharper slanting surfaces (anisotropy 8 on High). `Perf.Textures` in the console says what is loaded, wanted and biggest.
2. **The ground has 256 to 400 pixels a metre**, half of what a model has. Within 3.5 m (gone by 9 m) the ground's own pictures are laid over it once more, 5.7 times
   smaller and turned (`TerrCloseCode`): light and dark round their own average, and bumps. No new pictures, no memory; off when the ground's detail setting is off.

Oversized pictures turned out not to be a problem: only as much of a picture is loaded as the screen can show.
