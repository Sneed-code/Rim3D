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
| Spire storey | 3.55 m; 130 storeys make 460 m |
| Spire body | 6 or 7 broad pale ribs, dark lit floors showing between them (ribs cover about 70 % of the shaft) |
| Spire flare | radius = shaft + (foot - shaft) x (0.3 k^1.5 + 0.7 k^3), k = 1 at 22 % of the height, 0 at 60 to 70 %; foot is 2 to 3 x the shaft |
| Spire base | the lowest 22 % is a stepped, lit building of four uneven steps that the feet stand on |
| Spire head | ribs end at different heights, a broken steel frame stands above them, vines hang from every edge |
| Raised road | 18 m wide, underside about 13 m up, cross beams every 2 m, deep in the middle and thin at the edge |
| Road pier | blunt slab 3 x 4.5 m that opens like a hand into the full road width over its top 4 m |
| Market hall | 48 m wide, two arcaded floors of 6 m, clock tower in the middle, 40 m to the tip |
| Housing between the spires | ragged groups 1.7 degrees wide, 10 to 15 degrees up, so the sky never meets the hall's roof |
| Palms | 7 to 9 m, none within 27 m of the way in |
| Roofs in front of the spires | stay under 7.7 degrees up (10.5 on the outer side) as seen from the square, so the spires' feet show |
| Stall | 2.9 to 4.1 m wide, 2.5 m deep, cloth at 2.3 to 2.6 m, counter 0.8 m (0.98 m at a bar) |
| Guard post | 0.36 m wide, 1.13 m high |

General rules:
- **Nothing ends in a clean edge.** Broken frames, hanging plants, pipes, cables or a lip.
- **Three sizes of detail** on every piece: the silhouette, the parts (ribs, beams, mouldings, straps), the surface.
- **Convex outlines for armour and casings.** Take the body's points at each height, use the farthest point in every
  direction, add 2 to 4 cm. No muscles, no holes, always fits.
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

Wet paving: flagstones of 0.72 x 0.46 m, joints 1.3 cm that wander by 2 to 3 cm (ruler-straight joints look like tiles), grit and moss in them, a few cracks, each its own shade; puddles cover about a third; lowest roughness 0.055, and a very
weak ripple so lamps make long streaks instead of a perfect mirror. Full mirrors look like a flooded floor.
Tarpaulins: straight sewn pieces (a third in another colour), dark seams, pale cracked fold lines every 54 cm but faint, soft creases, a stitched
hem with brass eyelets and cord ends, mould specks. Random crackle cells look like reptile skin; use lines of a smooth noise instead.

What finally gave the golden streaks: dark stones (albedo about 0.4 of the dry scan), many puddles a hand to a metre wide instead of a few
big ones, each stone tilted a degree or two at random, a fine ripple outside the puddles only, and lamps LOW over the square (strings of
bulbs wound round palm trunks 20 to 35 m in front of the camera). High lamps alone never do it. Relief of 3 to 5 cm between stones and a fine ripple break lamps into golden streaks.

Sources, in this order: Megascans (`megascans-fab.md`), Poly Haven, ambientCG. The ones that worked best:
`concrete_wall_007` and `_008` (nearly everything pale), `concrete_layers_02` (broken concrete), `rectangular_paving`,
`concrete_pavement_02`, `rusty_metal_04`, `rusty_painted_metal`, `worn_planks`, `hessian_230` and `rough_linen` (cloth).
Megascans and models made from them never go in the public repo. Plants come from the plant library (`plant-library.md`).

Did not work: `damaged_plaster` on a whole building (reads as red brick), `rebar_reinforced_concrete` tinted warm (red
blotches), `rusty_painted_metal` as brass (red pipes), `slab_tiles` for a square (cracked mud).

## 4. Light at blue hour

- Sky: a clouded photo sky tinted blue (0.22, 0.40, 1.0) at strength 0.52, contrast raised (gamma 2.3). It lights everything cold.
- Lamps: 2200 to 2600 K, many small ones (over a thousand in a district) and never one big one. Every light has a visible
  lamp. Hide the light source itself from the camera and from reflections; the glowing lamp model is what one sees.
- Warm light low, cold light high. Hall fronts get floodlights from below, 120 to 230 W each, hidden behind steps.
- Spires get almost no light of their own (0.26 of what felt right at first); lit windows do the work.
- Lamps glow, they don't burn out: keep lantern glass near 0.35 (above 1 it turns white), bulbs near 16, light panels near 2.4.
- Mist: soft banks low between the roofs and the spires. Steam at food, drains and vents, lit from behind.
- Picture finishing (`grade.py`): at dusk exposure 1.42, crispness 0.34, contrast curve 0.46, colour 1.08, glow 7 %,
  haze distance 2400 m.
  Too much glow and haze is what makes a render look like a dull game from 2010.

Close to the camera (within about 10 m), learned on the checkpoint posts, which looked like plain glowing blocks for three rounds:
- Cut the reference to the near piece and put it beside the same cut of the render. The wide picture hides these faults.
- Real lamp posts are slim (0.3 m), dark and weathered. The glass is a small panel sunk in a thin metal frame, never the whole side.
- Lamp glass is hot where the bulb sits and dim amber at the frame (`lamp_glass`). One even brightness looks like plastic.
- No hidden helper lamp in front of a piece: it turns the piece itself pale. Let the glass light what stands before it.
- When a pale piece looks lit from within, list every lamp within 5 m, then add up the rest: a thousand small lamps together
  wash everything pale. Turn all of them down (about a third) before darkening the piece.
- Let the lamps show in wet reflections; that makes the golden streaks. A lit piece without its streak looks pasted in.
- Joints get their fastening: rope round poles, clamps on rails, hatch and cable on posts. One plain block beside detailed
  pieces is the first thing sneed sees.

## 4b. People in a picture

- Use real motions, eight moments of each clip (`extract_poses.py`), never hand-set angles: walks from the Mixamo walks, work and talk
  from the cleaned city clips. Clips rest with arms out in a T, our bodies with arms lowered. Turn each limb to the clip's own rest
  direction first (`clip_deltas`), or everybody walks with arms and legs spread.
- Clothes: two thirds linen, the rest wine, olive and sea colours. Never a dye near a skin tone: under warm lamps those people look undressed.
- Take only the weave and folds from a garment's picture (divide by its average), or a dark picture turns every dye grey.
- What makes a crowd read as a town: bags across the body, a net bag in the hand, aprons and a ladle at the stove, a flower over an ear,
  skirts and sarongs of different lengths. Straps and aprons are shaped round the resting body and copy the nearest skin's weights.

## 4c. Skyline towers

- Many wide ribs, nearly touching, and a foot that sweeps out only in the lower 60 %. Few thin ribs look like a lighthouse.
- Ribs get wider towards the ground. Lit floors show only in the two or three gaps. The broken frame on top is as wide as the shaft.
- From a square, roofs hide everything under 8 degrees, which is the bottom quarter to third of a tower 1 km away. Moving the tower nearer
  doesn't help (it only gets taller). Put its feet on a building a fifth of its height tall instead: then the sweep shows from everywhere.
- Keep the houses between square and towers under about 8 degrees above the eye, or they hide the sweeping feet.
- Housing between square and towers must be grey and pale. Brick-red plaster scans turn it into a dark wall.

## 4d. Windows, lamps, clocks and other small lit things

- Most windows are dark: about one in five softly lit at night, none by day (sneed 2026-12-23). An unlit window still shows its room, as plain
  surfaces under the street's light behind a dusty pane.
- A lit window is never a glowing square. Draw a room behind the glass by view angle (lamp, wall, curtain, blind, a cupboard), moulded frame, bars with
  bevelled sides, sill with a drip edge. Three kinds of small window picked by bay and storey are enough to break up a wall.
- A lamp needs glass with a bright core and a dimmer edge, ribs, a guard, a cap and something it hangs on. The glow comes from the core.
- Turned and swept profiles (`detail.turned`, `detail.sweep`) give round edges for few triangles; a lamp post is 3,400, a window 700 to 1,800.
- Build each detail level anew from the same code with fewer steps (`detail.LOD`) instead of thinning the fine one: frames stay straight and
  the count far off is the same as for the old flat piece.
- Age by shape: `detail.wear()` finds sills, slabs and thin edges when a piece is built and stores runoff and rubbed edges in the vertex colours'
  alpha. One rule ages every piece, for no texture and no draw.
- A sign's letters stand off the board on pins and have a lamp over them. Boards of figures: single flaps, one letter each.

## 4e. A city to the horizon

1. Never stand a plain box in for a far building, not even in a preview: people look at the edges of a picture.
2. Photograph your own finished walls square on (colour, shade, roughness, glass, bumps) and let simple whole houses wear them. Near and far then match for
   nothing, and one material serves thousands of buildings.
3. A photograph is flat, so give the far house real balconies, loggias, parapets and roof things: from 100 m the outline is what one sees.
4. One picture holds all finishes under each other; a number on the instance picks the row.
5. Look at the photographed sheet as a picture first. It showed at once that one house in three had all its windows bricked up and that
   panes sat behind the wall: faults of the near city nobody had noticed.
6. Plants need a cause: a planter, a pipe that ends there, a crack, a plot nobody owns. Runs of weeds with bare stretches between look real, an even
   sprinkle does not.

## 5. Placing by rules

- A place is a rule, not a scene. The commons is found: a bend of the raised road near a night market with at least two
  spires in view. Everything else hangs from that: the pier frames the way in, the hall stands as far out as the road
  allows, stalls follow the road's shade, roofs beyond stay low, ramps that would land on it are left out.
- Work in the place's own coordinates (ahead, aside), so a mirrored place just works.
- Each piece comes from a list with its own random stream; same seed gives the same place.
- Keep clear: walkways, piers, the hall. Tests check it (`CityDistrictTests.cpp`).

## 6. Detail levels

The numbers are in `CityDistrictDetail.cpp`. Every setting keeps all buildings, landmarks, stalls and road; a higher one
only adds.

| | Low | Medium | High | Ultra |
|---|---|---|---|---|
| Buildings, landmarks, road, stalls | all | all | all | all |
| Fruit and baskets on counters | 70 %, seen to 25 m | all, 40 m | all, 70 m | all, 110 m |
| Bowls, pots, crates, potted plants | 25 %, 18 m | 60 %, 35 m | all, 60 m | all, 100 m |
| Pipes, meters, air conditioners on walls | 60 %, 60 m | 85 %, 110 m | all, 200 m | all, 350 m |
| Street trees and planters | all, to 110 or 150 m | all, 200 or 260 m | all, 350 or 450 m | all |
| Creepers up walls | 40 %, 50 m | 70 %, 90 m | all, 160 m | all, 280 m |
| Weeds, litter | none | half, 25 m | all, 45 m | all, 70 m |
| Hanging vines | 35 %, 70 m | 65 %, 120 m | all, 220 m | all, 400 m |
| String bulbs | none | half, 60 m | all, 120 m | all, 220 m |
| Steam | none | 60 % | all | all, farther |
| Real lamps near the camera (the rest only glow) | 16 | 48 | 128 | 320 |

Models: four detail levels at 100, 45, 18 and 6 % of the triangles, used from 1, 0.45, 0.18 and 0.06 of the screen's height;
solid pieces of more than 300 triangles use Nanite instead and need only the first. Also a hard limit of 20,000, 5,000 and 800 triangles
for the second, third and fourth (six times that for what is over 60 m): 6 % of a 77,000-triangle roof tank, eight thousand times over, cost
more than all the towers. `cost.py` works out triangles, pieces and draws per setting without the game; run it after every round.

## 7. Checklist before showing a picture

- [ ] Same camera, lens and horizon as the reference, side by side
- [ ] No plain colour anywhere larger than a hand
- [ ] Everything within 10 m of the camera checked in a close cut beside the same cut of the reference
- [ ] No mirror floor, no black corners, no burnt-out lamps
- [ ] Every lamp stands or hangs from something; every cable ends somewhere
- [ ] Nothing floats, pokes through or repeats side by side
- [ ] Bodies are clothed and no skin shows through clothes
- [ ] Pieces have: real size, bevels, a name, a measured collision shape, detail levels, a line in the piece list
- [ ] What is not proven in the game is said plainly

## 7b. A place with a purpose (how the slave market was made, about two hours)

1. The game's rule first (who stands where, what the player does there), then the plan in metres on paper, then the pieces.
2. Reuse the city's fronts, rails, lots and plants for everything round it; model only what makes the place itself (here gate, cell, stage, roof, board, booth, bench).
3. One street-side plot found by a rule before anything is packed (`Packer::claim`); keep its gate clear of street clutter.
4. Mark the scene's people by job (`captive`, `dealer`, `warden`), so the game puts real pawns on the same spots.
5. An arch or a doorway: write its solid shape by hand (`m.hulls`), measuring closes it.

## 8. From a preview piece to a game piece

All scripts are in `tools/citygen/district/`; its README has the commands.
1. Write the piece as a function in `kit.py`, `commons_kit.py` or `landmarks.py`: metres, front towards -Y, foot at zero,
   materials by slot name only. Look at it with `piece_view.py`.
2. A new surface is one line in `materials.py`. `export_kit.py --materials` writes its numbers to
   `data/city/district_materials.json`, and the Unreal materials are made from those same numbers.
   A special look in the preview (stones, tarpaulins, lamps) must also be written into the masters in `DistrictArtCommandlet.cpp`, same round.
3. `export_kit.py` makes the four detail levels, measures the solid shape (at most 12 convex parts of 24 corners, soft things
   and everything above 2.6 m left out) and adds the piece to `data/city/district_pieces.json`.
4. Ready-made props with their own pictures go through `export_borrowed.py` the same way.
5. Place it in `CityDistrictDress.cpp` or `CityDistrictRingway.cpp`, give it a line in `CityDistrictDetail.cpp` (a piece
   without one counts as small clutter and vanishes at 18 m on Low), and add a test when it must keep clear of something.
   Models must carry their materials' names (`export_materials="EXPORT"`, never "PLACEHOLDER"); the exporter and the import both check.
6. `pack.py` lists and packs what the PC needs. The art step `district-art` and the smoke test `district` do the rest on the PC.

Lessons from the stadium and garrison (branch 380k98):
- A round building is one bay piece repeated: choose the outer radius so an end bay is exactly as wide as a straight one, and one set of
  wall, stand and roof pieces serves both.
- The measured solid closes every arch. Pieces one walks through get hand-made hulls, and a test walks through them.
- A big place must clear its own approach: a pole or a parked car always lands right before the gate.
- Try a scan on a big pale wall before settling: one "plaster" read as green camouflage at 30 m.
- Seated crowds: 12 different figures, blocks filled 45 to 85 %, nobody above the tunnel mouth. Thin the dressed body out to 2,200 triangles
  with a colour per material; melting it into one skin first (voxels) looks like wax from ten metres.
- Weather for nothing: `weather.py` bakes dirt, water marks, moss and chips into vertex colours when a piece is made.
- Old plus spacer: keep the old shape whole (arches, orders, attic), break one side, and let clean steel hold up the break. The contrast reads at once.
- Put variety in the one function every wall uses (`plates()`: patch, number, open panel); forty pieces gain from one edit.
- Check that the preview draws what the game draws: the preview's `scan_mat` ignored vertex colours for a day, so baked weather and stains were invisible
  in every picture while the game would have shown them.
- A big empty floor (sand, yard) needs its own use drawn on it: paths from every way in, cart ruts, footprints, stains where things happen, a few lost things.
- The Concord's emblem comes from one place: `venue_shapes.emblem()` (free, medal, cloth). On floors and gates use the medal, it reads from afar.
- A white wall under strong lamps loses all its detail: 20 to 35 watts a lamp is enough at blue hour, not 40 to 70.
- People in a job wear that job's clothes: give the figure the garments its pawn kind wears (`people.GEAR`), keep the garment's own picture, then add
  weave, folds slung across the body, dust and sweat (`materials.gear`). Close the hands (`people.fist`) and put the real weapon in them; open hands look like a dance.
- Beside the lens a crowd figure must be a full dressed body (`render.seat_people`); past 11 m nobody can tell.
- A live picture and a painted one look alike when the surface adds the age (lamps, dead rows, dirt) and the picture stays clean (`M_DistrictScreen`).

Crowds look alive through clothes, not faces: 28 different walkers, 60 % shorts or wraps, sandals on 9 of 10, small faded prints on
a third, arms close to the body, feet close together. The person nearest the camera does something (the cook at the wok).

People: the game's own bodies and clothes, posed (`people.py`). Armoured guards: `concord_guards.py` poses the finished armour of
`tools/imperial` (janissary job). When only one corner of a picture changed, render it with `--border` and put it in with `paste.py`: 7 minutes instead of 25.
- Lamps: housing, silver bowl, glass, and only the bulb glows. Judge every lamp by day, switched off, at 2 m.
- Broken masonry: bite the skin off in patches down to a rougher inside, tear the top unevenly, bend ribbed bars of different lengths, drop the pieces at its foot.
- Cloth: a sheet cut 14 % wider than its pins and simulated once gives better folds than any sine wave; keep it as a small height field and share it.
- A screen in the world shows what is really on it: photograph the same figures, draw at the screen's own coarse lamps, then age it by module.
- Loose sand is damp only in its deepest hollows; the street's puddle rule makes a mud flat of it.
- Dress everyone in the picture for the place: helpers in market dresses gave the arena away at once.

Close-up grain comes by itself: the game lays scanned grain over every model (`micro-surfaces.md`). Spend a model's own pictures on
what is hand-sized or larger (panels, seams, wear, tone), run `tools/check_surfaces.py` on it, and keep dirt out of the
picture unless the thing is always dirty: painted-in rust can't be cleaned.

## 9. Machine notes

- Blender as a Python module in the cloud: one scene render at a time (8 GB). Load time 50 s, 16 samples at 1200 x 675 takes
  about 4 minutes. OpenImageDenoise on; clamp indirect light at 6.
- Import `bpy` before `bmesh`. Objects made in code must be linked to the scene before their matrices are right.
- A mix node mixes colours, not plain numbers: use a ramp for numbers.
- Never render next to a C++ build: both together run out of memory and the render dies without a message.
- Update the view layer before exporting a GLB, or it comes out empty.
- In piece functions never reuse a parameter's name in a loop; one lantern post grew ten times too large that way.
- Test pictures at scale 1; anything sneed sees at 1920 wide or more.

## 10. Brief for Astra (copy, fill in the brackets)

> Make [piece], [size in metres], for Thalassa at blue hour. Match the attached picture; the piece is seen from [distance].
> Follow docs/design/art-playbook.md sections 2, 3 and 7. Silhouette first, then parts, then surface. Photo scans only from
> the listed sources, bevel all edges, wear and dirt on every surface, joints and fasteners modelled where they are wider than
> 1 cm. Deliver one GLB per detail level (100, 45, 18, 6 % of the triangles), base colour, normal and roughness maps at 2K,
> and three pictures: alone, next to a 1.75 m person, and beside the reference. List what still differs. No text, no brands.
