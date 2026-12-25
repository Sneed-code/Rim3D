# 5vezlm: a people, relations, raids and a town for every race (2026-12-24)

On `mks6fz-more` + `iytdq6` (bodies, factions, beliefs, towns of 60). Built in the cloud, **no PR until the line is clear, never compiled in Unreal**.
Design: [race-towns.md](../design/race-towns.md).

- **Eight peoples**, one a race: Third Shift (drow), Ninth Dock (orcoids), Stokehold (impids), Ropewalk (cats), Gamekeepers (panther-kin), Overland Post (wolf-kin), Sixpenny Fair
  (fox-kin), Sluice Board (lizard-kin). 38 pawn kinds, own customs and holidays. Friend or enemy is rolled per game; raids by their own weights and hours. Harpies keep their nests.
- **Found on the way**: a town plan drawn again lets the largest buildings choose first (960 plans of 16 styles, none lacks anything); a town opens with goods for a few of its own walls; a suggested start is never an islet with nobody to walk to.
- **Towns**: one full town of 60 houses each, the first within 40 tiles of the start on the home world, and two or three outposts. Eight new styles, about 250 new `RT_*` pieces, 17 new things.
- **`lineage` on a faction**: raiders, guests, traders, guards and townspeople are of that race.
- **Hit boxes**: `visual.size` of a lineage now scales height in the sim, so impids and delvers are as small to hit as they look (also reach, eye height, swimming depth).
- **What towns are made of** (all styles, clans, raiders and the Party Line too): 49 purposes by level of craft in `Rules/TownPurposes.json`, with yards, fences, lean-tos, signs and
  their own workshops; about 105 shared `TP_*` pieces, 44 things in `Things/TownTrades.json`. See [faction-towns.md](../design/faction-towns.md) "What a town is made of".
- **Towns you can watch**: 60 people in a full town, 77 chores with recorded motions, enemies' towns calm until they see you, repairs and rebuilding from
  the town's stores with the build stages, and towns that go on as numbers alone while nobody is there. See [town-ai.md](../design/town-ai.md) "A town you can watch".
- **No blocky paint**: paint, rags and carving on all town pieces follow smooth lines (`tools/check_edges.py`),
  no two faces lie in one another any more (`tools/check_doubles.py`; it was black patches on posts and signs), fired clay has a sheet of its own, turned things (pots, barrels) are round up close.
- **Cost** (cloud, one core): a full town with its 60 people takes about 1.2 ms a step (95 of 100 steps under 2.8 ms), some 4 % of the time at normal speed; a town nobody is in, next to nothing.
- **Beasts**: up to 4, 7, 11 or 16 of the game's own farm animals in a town's yards and pens, owned by the town; taming or killing one costs -12 goodwill. No new models.
  When packed with `wildlife-h4cfdf`: its herd counts must skip `TownOwned` animals too, as `Animals.cpp` does here.
- Fixed on the way: a colonist sent past the map's edge and called back to a far cell walked against the near edge for ever. A game saved in the seconds after a visitor or raider walked off the map could not be loaded; a loaded game kept no roof marks; the railway ran through the races' towns.
- Fixed on the way: "the the Third Shift are hostile". Trade by train was planned between towns on two different branches of the railway, and a train standing at the end
  of its line never loaded goods for the way back (both `dprq3q`'s).
- Existing worlds of the newest kind get the new places when they are made again from their seed: a save from an earlier cloud build could show new towns. Nothing of it was ever merged.

- **Towns in the air** ([sky-towns.md](../design/sky-towns.md)), on `4b78f7`: the Pantiles (Serpentrix) and the Weather Office (Buteos) live on mountain islands with a flat top, about 100 m
  up, 60 houses a full town, four landing places instead of a wall, gate and roads. One more kind of floating rock on the level the tops already have. 89 new pieces (`RT_Ser_*`, `RT_But_*`), 8 new things,
  10 pawn kinds, 6 chores. No road and no railway stops there. Harpies keep their nests.

**Before the PC test**: unpack `5vezlm/town-kit.tar.gz` (project files; replaces iytdq6's pack, same content plus these) into `Rim3D_Codex`, then codex-models and codex-art.
Smokes: buildings, sites, load, trade_gift, hud. Debug scenes: `townthirdshift` and the others, `townpantiles` and `townweatheroffice` for the towns in the air (you start on a landing place). Look at first: roofs and corners turned the right way, frame time in a whole town.
