# Art playbook

How to get from a concept picture to game pieces that look like it, every time. Written for a new Claude thread or an
Astra brief: follow it top to bottom, nothing here needs asking. Learned on the Thalassa district (branch `dhl24z`);
add your own lessons at the end of the section they belong to.

**The bar (sneed, 2026-12-22):** no simple textures and no flat colours. Every surface shows its material, its joints and
fasteners, its wear and its dirt. Previews are textured pictures at eye level, next to the reference.

## 1. The loop

1. **Measure the picture.** Horizon height gives the camera's pitch, a person's height gives distance, two parallel edges
   give the lens. Write down eye height, field of view, and for each landmark its angle left or right and its angle up.
   (For "Rainlit Commons": eye 1.6 m, 62 degrees wide, horizon at 62 % from the top, tallest spire 22 degrees up.)
2. **Put the camera in the real layout** and fix it. Never move it again to hide a problem; change the rule or the piece.
3. **Shapes first.** Render small and noisy (1100 x 620, 12 samples, about 4 minutes). Compare silhouettes only.
4. **Side by side.** `side_by_side.py reference render out`. List every difference, biggest area on screen first.
5. **Fix the top five, all in one go**, then render once. One render per list, never one render per fix.
6. **Surfaces and light** only when the silhouettes match. Then small things: people, goods, plants, bulbs.
7. **Look at each new piece alone** with `piece_view.py` (30 s) before it goes into a scene.
8. Stop when the list has only things a preview can't prove. Say honestly what is left.

Expect 5 to 8 rounds. The first two bring most of the likeness (layout, scale, light); the rest is detail.

## 2. Scale and shape rules for Thalassa

| Thing | Rule |
|---|---|
| Spires | 400 to 560 m, 1.0 to 1.8 km away, never closer than 7 degrees to each other as seen from a square |
| Spire body | 6 or 7 broad pale ribs, dark lit floors showing between them (ribs cover about 70 % of the shaft) |
| Spire flare | radius = shaft + (foot - shaft) x (0.55 k^1.5 + 0.45 k^3.2), k = 1 at the ground, 0 at 66 % of the height; foot is 3 x the shaft |
| Spire head | ribs end at different heights, a broken steel frame stands above them, vines hang from every edge |
| Raised road | 18 m wide, underside about 13 m up, cross beams every 2 m, deep in the middle and thin at the edge |
| Road pier | blunt slab 3 x 4.5 m that opens like a hand into the full road width over its top 4 m |
| Market hall | 48 m wide, two arcaded floors of 6 m, clock tower in the middle, 40 m to the tip |
| Roofs in front of the spires | stay under 7.7 degrees up as seen from the square, so the spires' feet show |
| Stall | 2.9 to 4.1 m wide, 2.5 m deep, cloth at 2.3 to 2.6 m, counter 0.8 m (0.98 m at a bar) |
| Guard post | 0.36 m wide, 1.13 m high |

General rules:
- **Nothing ends in a clean edge.** Broken frames, hanging plants, pipes, cables or a lip.
- **Three sizes of detail** on every piece: the silhouette, the parts (ribs, beams, mouldings, straps), the surface.
- **Convex outlines for armour and casings.** Take the body's points at each height, use the farthest point in every
  direction, add 2 to 4 cm. No muscles, no holes, always fits (`guards.py`).
- **Bevel every hard edge** 1 to 3 cm. Light catches it; without it a piece looks like cardboard.
- Bend, lean and vary by seed: no two neighbours the same yaw, height or colour.

## 3. Surfaces

Recipe for any hard surface (`materials.py`, `stained_concrete` is the full example):
1. A photo scan for colour, tiled at its real size, box-projected so no seams or stretching.
2. A second scan showing through in patches (noise 0.55 per metre, sharp step) for spots where the top layer is gone.
3. Every cast, slab or plate a shade apart (random per cell, 0.8 to 1.08).
4. Joints: thin dark lines, sunk in the normals.
5. Drip marks: noise squeezed to 0.045 vertically, dark, 70 %. Rust the same way, but only in some areas.
6. Dirt or moss from the ground up, its edge broken by noise. Dust on top faces.
7. Roughness from the scan, lower where it is wet.

Wet paving: flagstones of 1.1 x 0.7 m, each its own shade; puddles cover about a third; lowest roughness 0.055, and a very
weak ripple so lamps make long streaks instead of a perfect mirror. Full mirrors look like a flooded floor.

Sources, in this order: Megascans (`megascans-fab.md`), Poly Haven, ambientCG. The ones that worked best:
`concrete_wall_007` and `_008` (nearly everything pale), `concrete_layers_02` (broken concrete), `rectangular_paving`,
`concrete_pavement_02`, `rusty_metal_04`, `rusty_painted_metal`, `worn_planks`, `hessian_230` and `rough_linen` (cloth).
Megascans and models made from them never go in the public repo. Plants come from the plant library (`plant-library.md`).

Did not work: `damaged_plaster` on a whole building (reads as red brick), `rebar_reinforced_concrete` tinted warm (red
blotches), `rusty_painted_metal` as brass (red pipes), `slab_tiles` for a square (cracked mud).

## 4. Light at blue hour

- Sky: a clouded photo sky tinted blue (0.24, 0.43, 1.0), contrast raised (gamma 1.9). It lights everything cold.
- Lamps: 2200 to 2600 K, many small ones (over a thousand in a district) and never one big one. Every light has a visible
  lamp. Hide the light source itself from the camera and from reflections; the glowing lamp model is what one sees.
- Warm light low, cold light high. Hall fronts get floodlights from below, 300 to 500 W each, hidden behind steps.
- Spires get almost no light of their own (0.26 of what felt right at first); lit windows do the work.
- Lamps glow, they don't burn out: keep lantern glass near 2.5, bulbs near 16, light panels near 2.4.
- Mist: soft banks low between the roofs and the spires. Steam at food, drains and vents, lit from behind.
- Picture finishing (`grade.py`): local contrast 0.42 at dusk, light sharpening, glow only 7 %, haze starting beyond 1 km.
  Too much glow and haze is what makes a render look like a dull game from 2010.

## 5. Placing by rules

- A place is a rule, not a scene. The commons is found: a bend of the raised road near a night market with at least two
  spires in view. Everything else hangs from that: the pier frames the way in, the hall stands as far out as the road
  allows, stalls follow the road's shade, roofs beyond stay low, ramps that would land on it are left out.
- Work in the place's own coordinates (ahead, aside), so a mirrored place just works.
- Each piece comes from a list with its own random stream; same seed gives the same place.
- Keep clear: walkways, piers, the hall. Tests check it (`DistrictTests.cpp`).

## 6. Detail levels

See the table below is what each setting shows.

| | Low | Medium | High | Ultra |
|---|---|---|---|---|
| Buildings and landmarks | all, coarser models near | all | all, finest models | all, finest models, farther |
| Goods on counters, floor clutter | only heaps | half | all | all |
| Hanging plants | large ones | most | all | all |
| String bulbs | glow only | every second | all | all |
| Real lights near the player | 16 | 48 | 128 | all that matter |
| Reflections in wet ground | screen only | screen | Lumen | Lumen, full resolution |
| Steam and mist | mist only | both | both | both, lit by lamps |
| People | game setting | game setting | game setting | game setting |

## 7. Checklist before showing a picture

- [ ] Same camera, lens and horizon as the reference, side by side
- [ ] No plain colour anywhere larger than a hand
- [ ] No mirror floor, no black corners, no burnt-out lamps
- [ ] Every lamp stands or hangs from something; every cable ends somewhere
- [ ] Nothing floats, pokes through or repeats side by side
- [ ] Bodies are clothed and no skin shows through clothes
- [ ] Pieces have: real size, bevels, a name, a measured collision shape, detail levels, a line in the piece list
- [ ] What is not proven in the game is said plainly

## 8. Machine notes

- Blender as a Python module in the cloud: one scene render at a time (8 GB). Load time 50 s, 16 samples at 1200 x 675 takes
  about 4 minutes. OpenImageDenoise on; clamp indirect light at 6.
- Import `bpy` before `bmesh`. Objects made in code must be linked to the scene before their matrices are right.
- A mix node mixes colours, not plain numbers: use a ramp for numbers.
- Test pictures at scale 1; anything sneed sees at 1920 wide or more.

## 9. Brief for Astra (copy, fill in the brackets)

> Make [piece], [size in metres], for Thalassa at blue hour. Match the attached picture; the piece is seen from [distance].
> Follow docs/design/art-playbook.md sections 2, 3 and 7. Silhouette first, then parts, then surface. Photo scans only from
> the listed sources, bevel all edges, wear and dirt on every surface, joints and fasteners modelled where they are wider than
> 1 cm. Deliver one GLB per detail level (100, 45, 18, 6 % of the triangles), base colour, normal and roughness maps at 2K,
> and three pictures: alone, next to a 1.75 m person, and beside the reference. List what still differs. No text, no brands.
