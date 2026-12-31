# The races' own peoples and towns

sneed, 2026-12-24: "all these different races exist in the game. there's a town of each race and they may or may not be hostile. you might be
raided by a hostile impid clan later." Each of these races now has one people (a faction), one full town of about 60 buildings and two or three
small places. The harpies keep their nests on the hanging rocks ([harpies.md](harpies.md)): that suits people who fly.

Everything is data: `Factions/Factions.json`, `PawnKinds/FactionKinds.json`, `Customs/Customs.json`, `Rules/TownStyles.json`, `Things/FactionTowns.json`.

| People | Race | Who they are | Start (goodwill) | From day | How they raid |
| --- | --- | --- | --- | --- | --- |
| the Third Shift (`ThirdShift`) | drow | miners who work nights and never clocked off | -90 to 10 | 10 | between 22:00 and 3:00: steal, carry people off |
| the Ninth Dock (`NinthDock`) | orcoid | ship breakers and loaders, a long way from any ship | -95 to 15 | 12 | dig through the wall, or walk up to it |
| the Stokehold (`Stokehold`) | impid | furnace crews who keep one fire going | -100 to -20 | 7 | straight in with fire launchers, or blow one thing up |
| the Ropewalk (`Ropewalk`) | cat-strain | riggers and rope makers | 0 to 35 | 8 | at dusk, for what can be carried |
| the Gamekeepers (`Gamekeepers`) | panther-kin | keepers of an estate whose owner is long dead | -90 to 20 | 14 | at dawn, few and very good; they take people |
| the Overland Post (`OverlandPost`) | wolf-kin | they deliver the mail, all of it, still | -70 to 30 | 9 | a plain attack, or for goods |
| the Sixpenny Fair (`SixpennyFair`) | fox-kin | show people who also sell what they find | -60 to 40 | 8 | steal, or a trick with explosives |
| the Sluice Board (`SluiceBoard`) | lizard-kin | they vote on the water and turn the gates | -80 to 30 | 11 | late morning, when it is warm: take people, dig |

- **Friend or enemy is rolled per game** from the seed, inside the range. At war below -50, allied from 50; gifts, trade and raids move it like everybody else's.
- `lineage` on a faction (or on one pawn kind) makes its raiders, guards, guests, traders and townspeople of that race (`troopLineage`, `ColonySim/Looks.h`). Without one they are human, as before.
- `emerges` and `beforeThen`: until a people has shown itself, a human faction of the same tech stands in for its raids.
- `homes` on a faction (`World.cpp ownPlaces`): how many places, their names, the biomes they like, `homeRoom` tiles kept free round the start, `apart` from each other, the first one
  within `reach` tiles. The first is the full town, the rest are outposts. Roads lead there. Placed by the seed's own hash, so nobody else's town moves. Worlds made before this keep what they had.

## Size of the body

`visual.size` of a lineage (women, men) is the size its bodies are drawn at (`RaceArt.h`; `tools/tests/test_races.py` compares the two). The sim multiplies a person's height
with it, and hit boxes, reach and eye height follow. An impid or a delver is now as small to hit as they look (about 0.83 of a human), an orcoid a little larger.

## How the towns look

One set of rules for all ([faction-towns.md](faction-towns.md)); a style is one entry in `TownStyles.json` on top of a base. New pieces are `RT_<Race>_*`, 18 to 30 a race, from shared builders
(`tools/towns/races.py`, `races_more.py`); insides, litter, palisade, washing lines and most yard things are the clans' and raiders'.

| Town | Plan | Walls and roofs | In the middle | Its own |
| --- | --- | --- | --- | --- |
| Third Shift | rings | dry stone, slate | winding tower | mine tubs, pit props, lamps on hooks |
| Ninth Dock | along a track | whole trunks on a poured footing, thick planks | trunk crane | davits on the ridge, bollards, tyres on the wall |
| Stokehold | an avenue | sooted brick, clay tiles | bottle kiln | one or two chimneys a house, coal |
| Ropewalk | rings | clan cane, raiders' planks, thatch | ship mast | rope walks and nets from roof to roof, a crow's nest |
| Gamekeepers | an avenue | oak frame and limewash, steep shingles | high seat | antlers, more high seats as wall towers, boards of fines |
| Overland Post | along a track | grey boards, turf roofs | sorting frame | mail bags, letter boxes, a bell, milestones |
| Sixpenny Fair | rings | painted show boards in three colours, striped canvas | auction stand | living wagons, swing boats, flags and lamps |
| Sluice Board | rings | rammed silt, flat roofs one can lie on | sluice basin | warm stone slabs, rice, water gauges |

The Serpentrix and the Buteos live in the air: [sky-towns.md](sky-towns.md).

Tests: `Tests/RaceTownTests.cpp`. In the game: F10, Developer options, Travel anywhere.

## Not yet

- Never compiled or seen in Unreal.
- The race's own strengths for the kin (panther, wolf, fox, lizard) are still open: they fight as well as their `troops` say, not because of their race.

## One village of the story's

Bask (faction `LowWater`, main quest three, [story.md](story.md)): lizard-kin who left the Sluice Board and build as it does. Always the smallest
size (`townTier` 0 in Factions), on the world only once the story asks for it, enemies for good.
