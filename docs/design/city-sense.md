# What makes Thalassa's streets believable

sneed, 2026-12-31: varied and logical, "alot of real places have all different houses", and not everything worn. The rules proved on the
fantasy game's block, brought to Thalassa in its own style. All numbers are in `data/city/districts.json` under `"sense"`; no street, house or thing is placed by hand.

## Every building has a story (`CityDistrictStory.cpp`)

1. **Who lives there.** Wealth and age change slowly over the map, so houses near each other are about as rich and as old; the middle of a district is richer, a second row poorer. A little is the house's own.
2. **How it is kept.** The mix of well kept, used, worn and damaged is `assets/condition.json` (shared with everything else, branch danc43; `sense.mixes` is a copy that a test holds to it). The neediest houses, by poverty and age, get the worst; exactly as many as the mix says; two damaged ones never stand side by side.
3. **Why.** Damaged has a cause: a leak (from above), a fight (low down), or an empty house (nailed shut, no light, no shop). Worn is years or a leak.
4. **What it looks like.** Each side of a street draws one family of wall colours. A house takes one of them that no neighbour has, a tone of its own, a height that makes a step in the skyline, a main bay the neighbours don't have, one that breaks the row, one kind of railing, window, loggia, hood and sheet-iron colour for the whole house. Poor houses have washing, grilles and sheet iron; richer ones air conditioners. Bare concrete and brick (`sense.raw`) are mostly the poor's: at wealth 0.2 five in six houses, at 0.7 one in ten, as far as the street's family allows.
5. **A corner house has two fronts**: windows in every bay and the lines of its floors on the side that looks on the street too.
6. **No large wall without a purpose** (`sideRow`): each row of a free side is one thing from the ground to the roof: windows, the stairs behind louvres, bathrooms, or coolers and vents. The slabs of a concrete frame show all round, the wires come in along one side, and on a back wall two blank bays never touch.
7. Houses nobody can get to from a street have no shops or doors there: their way in is through the house before them.

Big buildings (`buildings` in the data) have a main face per ring, an accent on a beat, one cell in twenty of its own, and at the ground never twice the same trade side by side and always a door. `vary` lets the sheds of the industrial districts differ in height.

## Things keep clear of each other (`CityDistrictTidy.cpp`, after everything is placed)

- **On a wall**: pipes first, then windows, then the rest by importance; each moves along up to three steps, else it is left out. Nothing before glass, nothing inside the next house.
- **On the ground**: a rank per kind (machines, cars, stalls, posts, benches, fences, pots). Nothing in the step before a door; what stands in something else moves along or goes, with its lamp and its seller.
- **No door for nothing**: where no way leads, or a set piece stands before it, the bay gets louvres. A piece of quay that would lie in a doorstep is left out.
- **A way to every door**: the ground is flooded from the streets (`CityDistrictWalk.h`); a yard fenced all round gets a gap, straight out from the door.
- **Signs**: no blade sign has the colour of another nearby if there is a free one.
- **The river**: no house where any of it, not only its corners, is water.

## Wear is one number per house

Each placed piece carries `tone` and `wear` (0 as new to 1 broken); pieces of a house have the house's, loose things are dealt their own by the same mix. In the game they are custom numbers 3 and 4 of an instance; `M_DistrictSurface` scales streaks, rust, moss, grime, soot and flaked paint by `Wear` and lets bare patches and cracks show only from about 0.5 up. The grain is always there.

A wall's own scan must be **whole**. A scan with holes or stripes in it shows the same hole on every house of that colour, and reads as camouflage; such scans are the second scan now, which only damaged walls show. Loose brick patches are only on damaged houses, at most three, each kind once, where the cause is.

## What a wall is made of

A sound wall is never one flat colour. The fifth number of a finish in `district_materials.json` says how it was built, and both the game (`Make` in `DistrictArtCommandlet.cpp`) and the previews (`made` in `materials.py`) draw it, without a new picture or model:
1 render on a frame (float sweeps, a raised band at every floor, joints), 2 concrete poured between boards (board marks, pours, tie holes), 3 cast panels (joints, bolts, each a shade apart), 4 bare brick between concrete posts, 5 painted blocks between posts.
On all of them: squares mended in a near tone, bleaching by the sun, faint runs under some floor edges, a splashed foot. These are there at wear 0; wear only strengthens the runs. Lines finer than a pixel fade into their mean, so they don't shimmer from afar.

Colours are those of the concept art, layout A: grey and sand concrete, brick, weathered ochre, a little faded red and sage; ivory and white stone for the Concord. Each district has its own families in `sense.districts`.
The far city beyond the streets still wears photographs of the old walls (`wall_sheet.py`): make them again with the next art pack.

## No plain bay

No bay of a front is one plain sheet (sneed 12-31). Whoever closed a balcony or a bay in built a wall of parts with an opening: `DX_Infill0` parapet with casements, `1` corrugated iron in an angle-iron frame with a window and louvres, `2` brick with a window, `3` louvred shutters over boards, `4` steel glazing. The poor use 1 to 3, others 0, 2, 3, 4. A cooler hangs on brick, wall or its own arms, or stands on `DX_AcBracket`; never on sheet, boards or louvres (they count as glass in `sense.glass`). A bay without rooms has louvres. Works sheds have angle iron every 1.24 m.
Check: `python3 tools/citygen/district/plain_bays.py` looks at every facade piece from the front and fails if a square of more than 1.4 m has no edge in it, or a bay has no opening; the few walls that are blind on purpose stand there with the reason.

## Windows

No pane is blank, white or black (sneed 12-31). Glass is one of: `lit_window` (a room worked out per pixel: walls, door, cupboard, picture, lamp, then curtains or a blind that is never quite shut), `tower_glass` (small panes: a room, curtains or a blind each), `hall_window` (sheds and works: through dust into a hall with posts, goods and the windows of its far side) or real clear glass before a built room. No models, no pictures, no cost per room. By day the room shows by the street's light alone; by night by its lamp.
Checks: `python3 tools/citygen/district/window_sheet.py` draws 98 panes under a pale sky and fails if one shows nothing; `tools/tests/test_city_windows.py` fails if a pane is given one flat colour or a window piece has no glass. The sums stand twice, in `materials.py` and `DistrictArtCommandlet.cpp`: change both.

## Measuring it

`python3 tools/citygen/district/street_sense.py <district output>.json ... --worst` (five seconds for all nine districts) counts lookalike neighbours, repeated patches and signs, things over windows or in each other, blocked doors, doors without a way to them, walls with an empty square of five metres, houses in the water, and how much is worn. Tests: `CitySenseTests.cpp`.

New facade pieces: run `openings.py` and put their panes into `sense.glass`; borrowed pieces need their box in `sense.boxes`.
