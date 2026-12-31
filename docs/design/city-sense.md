# What makes Thalassa's streets believable

sneed, 2026-12-31: varied and logical, "alot of real places have all different houses", and not everything worn. The rules proved on the
fantasy game's block, brought to Thalassa in its own style. All numbers are in `data/city/districts.json` under `"sense"`; no street, house or thing is placed by hand.

## Every building has a story (`CityDistrictStory.cpp`)

1. **Who lives there.** Wealth and age change slowly over the map, so houses near each other are about as rich and as old; the middle of a district is richer, a second row poorer. A little is the house's own.
2. **How it is kept.** The mix of well kept, used, worn and damaged is `assets/condition.json` (shared with everything else, branch danc43; `sense.mixes` is a copy that a test holds to it). The neediest houses, by poverty and age, get the worst; exactly as many as the mix says; two damaged ones never stand side by side.
3. **Why.** Damaged has a cause: a leak (from above), a fight (low down), or an empty house (nailed shut, no light, no shop). Worn is years or a leak.
4. **What it looks like.** Each side of a street draws one family of wall colours. A house takes one of them that no neighbour has, a tone of its own, a height that makes a step in the skyline, a main bay the neighbours don't have, one that breaks the row, one kind of railing, window, loggia, hood and sheet-iron colour for the whole house. Poor houses have washing, grilles and sheet iron; richer ones air conditioners.
5. **A corner house has two fronts**: windows in every bay and the lines of its floors on the side that looks on the street too.
6. Houses nobody can get to from a street have no shops or doors there: their way in is through the house before them.

Big buildings (`buildings` in the data) have a main face per ring, an accent on a beat, one cell in twenty of its own, and at the ground never twice the same trade side by side and always a door. `vary` lets the sheds of the industrial districts differ in height.

## Things keep clear of each other (`CityDistrictTidy.cpp`, after everything is placed)

- **On a wall**: pipes first, then windows, then the rest by importance; each moves along up to three steps, else it is left out. Nothing before glass, nothing inside the next house.
- **On the ground**: a rank per kind (machines, cars, stalls, posts, benches, fences, pots). Nothing in the step before a door; what stands in something else moves along or goes, with its lamp and its seller.
- **A way to every door**: the ground is flooded from the streets (`CityDistrictWalk.h`); a yard fenced all round gets a gap, straight out from the door.
- **Signs**: no blade sign has the colour of another nearby if there is a free one.
- **The river**: no house where any of it, not only its corners, is water.

## Wear is one number per house

Each placed piece carries `tone` and `wear` (0 as new to 1 broken); pieces of a house have the house's, loose things are dealt their own by the same mix. In the game they are custom numbers 3 and 4 of an instance; `M_DistrictSurface` scales streaks, rust, moss, grime, soot and flaked paint by `Wear` and lets bare patches and cracks show only from about 0.5 up. The grain is always there.

A wall's own scan must be **whole**. A scan with holes or stripes in it shows the same hole on every house of that colour, and reads as camouflage; such scans are the second scan now, which only damaged walls show. Loose brick patches are only on damaged houses, at most three, each kind once, where the cause is.

## Measuring it

`python3 tools/citygen/district/street_sense.py <district output>.json ... --worst` (five seconds for all nine districts) counts lookalike neighbours, repeated patches and signs, things over windows or in each other, blocked doors, doors without a way to them, houses in the water, and how much is worn. Tests: `CitySenseTests.cpp`.

New facade pieces: run `openings.py` and put their panes into `sense.glass`; borrowed pieces need their box in `sense.boxes`.
