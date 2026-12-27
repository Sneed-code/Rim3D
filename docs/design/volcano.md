# The volcano and lava

sneed, 2026-12-26: "a big volcano with lava realistic prco gen is a tile near wher you start and thallass and it can erupt". It stands on tile
77,28, between the start (78,28) and Thalassa (75,27); lava is a real liquid that runs over the real ground, burns what it touches
and hardens into new land.

## The mountain (`VolcanoShape.h`)

One formula gives its height, its bare rock and its old flows at any point, from a seed. The tile's own map, the land seen past the
edge of the start map (`OuterLand`) and the horizon ask the same formula, so it is the same mountain from afar and up close. The
crater's rim is broken on one side (`breach`): that is where most of the lava leaves. `SimSettings::volcano` puts one in the middle
of any map (test scenes); it shrinks to fit a small map.

Its flank is cut by gullies and rills with sharp ribs between them; nine old flows lie on it, five of them obsidian (thick, broken into
blocks, bowed ridges across), the others rough lava with banks along their sides; five walls of obsidian stand out of it, five cinder
cones sit on it, the crater's wall goes down in ledges, and 14 holes steam with sulphur round them (`VolcanoShape::steam`).

## Obsidian

sneed, 2026-12-27: "volcano needs more proc gen detail etc and its obsidian".

- `VolcanoShape::at` says for every place how much is obsidian (`glass`), loose cinder (`cinder`), sulphur (`stain`); the rest is rough lava rock.
- `VolcanoShape::stands` says what stands on a cell: `Ore_Obsidian` in veins on the obsidian (about 1,000 cells on the 1 km tile, 40 obsidian
  each, 1200 hit points: RimWorld's) and `Rock_LavaBoulder`. They are ordinary standing mineables (`Mineables::placeVolcano`): one bumps
  into them, mines or blows them up, and they stay gone. None stand in the crater or where the lava comes down.
- Obsidian is an item and a material (RimWorld Odyssey's numbers): sharp blades, brittle, poor armour.
- `UVolcanoRockSubsystem` draws them, and round the eye loose splinters and stones that are only to be looked at (none higher than the knee,
  none under buildings or lava). The models are made by rules in `VolcanoShards.h`: glass is cut by planes, so its edges are truly sharp.
- One rock for all of it, `VolcanoRock.ush`: scanned stone (`assets/textures/volcano_rock_<n>.png`) and, on obsidian, curved broken faces at
  three sizes with ripples, nearly black, mirror-smooth where it is steep and clean, ash where it is flat. The ground (`M_Terrain`) takes
  it through its 4th UV channel: how much (over 1: with sulphur), and what kind (1 obsidian, 0 lava rock, -1 cinder). The horizon does the same.
- Console: `Lava.Rocks`.

## Lava (`LavaField.h`)

- Cells of 1 m in blocks of 16 m, made only where there is lava. Each cell: melt (metres deep), heat, crust, rock laid here.
- A Bingham liquid, after the MAGFLOW model of Etna: it runs downhill by depth and slope, needs a least push to move at all
  (`yield`, so flows have steep fronts and stop), and gets stiffer as it cools. A crust grows on what lies still and keeps the heat in;
  it tears where the lava moves. Below `solid` it turns to rock: the ground rises by that much, and the next flow goes round it.
- No lava is ever lost or made: melt + rock + what left the map = what was poured (a test holds this).
- It is updated every 2nd step; blocks that lie still are looked at rarely. A whole eruption of strength 1 on the 1 km tile (30,000 cells of
  lava, 400 m far) costs the game at most 2 to 3 ms a step on average, everything else included.
- The numbers are in `Rules/VolcanoRules.json`, `flow`. `runny` (how far it gets) and `yield` (how thick it lies) are the two to tune first.

## What it does (`Volcano.h`)

- **An eruption**: Restless (3 to 6 game hours of rumbling and more and more smoke, a letter), Erupting (5 to 9), Waning (6), Quiet. The
  colony's `VolcanoSystem` keeps the state for all maps.
- The crater fills and overflows. From strength 0.8 on a crack opens on the flank too. Glowing rocks fly on real arcs and hit hard.
- It rains ash (the existing `VolcanicAsh`) for 1 to 3 days. A great one (strength 2; one in eight, or picked) also brings the volcanic
  winter, and every 2 hours 8 to 12 rocks come down round the colony, wherever that is (RimWorld's volcanic debris).
- **Lava** sets alight what stands beside it with the game's own fire (`Fire`, nothing of its own), burns what it covers, goes through
  wooden walls and is held off by stone ones for a good while. In water it hardens at once, with steam.
- **People** within 7 m drop what they do and go where it is 16 m away; animals run from it as from flames; paths go round it at almost
  any cost. Whoever stands in it burns.
- **Cold lava** is rough stone, walkable and buildable, higher than before, and stays in the save.
- **A crack in the ground** (`LavaFissure`) can open on any map. It never comes by itself (`baseChance` 0): only from the developer panel.
- **Nobody on its tile yet**: its lava still runs, over the land the horizon is drawn from (`setFar`), and is seen from the start tile. When that
  tile's own map is made it takes the lava over (`takeFar`).

## The look (`ULavaSubsystem`, `VolcanoLook.ush`, art step `lava-art`)

- A mesh for each block with shared corners, laid again only when it changed. `M_Lava` takes heat and crust from the sim: yellow-white
  where it is torn open, orange to dark red, then plates with glowing seams, then ropes and cinder with real scanned relief
  (`assets/textures/lava_skin.png`). The pattern travels with the flow.
- The column is one box with ray-marched smoke that bends with the wind, lit red from below; steam uses the same. Lightning in the thick of it.
- The fountain (`VolcanoFountain.h`) is only a picture: arcs worked out from the clock. The rocks that hurt are the sim's.
- At most 6 lamps, moved to the hottest places near the eye. Ash falls round the camera. The ground shakes with the distance.
- Console: `Lava.Draw`, `Lava.Chunks`, `Lava.Steps`, `Lava.Ash`.
- Sounds: `tools/make_volcano_sounds.py`, layered from CC0 recordings of real volcanoes.

## Trying it

Developer menu, "Spawn an event": "The volcano erupts" has sliders for strength, lava, glowing rocks, ash, warning and length, live while it
erupts; "Lava from the ground" opens a crack where you look; "Turn all lava here to rock" ends it.

## Preview without Unreal

`tools/volcano/film_sim.cpp` plays the real sim on the real tile, `textures.py` packs the textures, `look.cpp` draws it with the game's own shader
(how to build and call it is at its top; `view_whole.txt` is a view).

## Checks

`VolcanoTests.cpp`; smoke `volcano`; `python3 tools/spellfx/shaders.py none` compiles the shader.

## Not done

Lava doesn't fall down cliffs as a curtain, doesn't run into basements or caves, and doesn't cast the light of a whole flow at night, only
of its hottest places. Boats don't mind it. Basalt could be mined as a stone of its own. Lava that covers obsidian leaves it standing.
