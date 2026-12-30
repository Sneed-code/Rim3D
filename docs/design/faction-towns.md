# The factions' towns: clans, raiders, the Concord, the Party Line

sneed, 2026-12-23: towns "of different levels adhering to faction and aesthetics", by universal rules. One planner and one look
rule serve every faction; what differs is data. A new faction's towns are a new entry in `data/defs/Rules/TownStyles.json`,
its wall and yard things, and its pieces.

| Style | Factions | What it looks like |
|---|---|---|
| `ClanGentle` | gentle clans | open village: mat, cane and mud huts, steep thatch, a fire ground, gardens; no wall, no guns |
| `ClanFierce` | fierce clans | the same people behind a palisade with a totem gate, banners and watch towers |
| `ClanSavage` | savage clans | palisade, skulls and trophies |
| `Pirate` | raiders | freight containers, sheet iron and planks along a crooked track, burn barrels, wrecks, a scrap wall with guns |
| `PartyLine` | the Party Line | tarred boards and white glazed tile, porcelain, cables over every street, all leading to a half-built door on the square ([party-line.md](party-line.md)) |
| `Concord` | the imperial towns | white plate, dark glass and gold along an avenue, a command tower, banners, lit walls and guns |

The Concord is a spacer empire: no crowns, thrones or medieval signs. Its sign is the one emblem of `tools/imperial/emblem.py`
(`K.emblem` lays it: free, on a disc, or woven); nobody draws another.

## How big

sneed, 2026-12-24: "lets do 60 then. for towns." The largest tier of every style has **60 houses** (`houses` in the tier; one number a style) and is
about 125 to 195 m across (yards and lanes included). The smaller tiers are outposts. People do not grow with the houses: `people` is how many live there: 60 in a full town, 14 to 42 in
the smaller ones (what they do all day: [town-ai.md](town-ai.md), "A town you can watch"). Other houses are sheds or workshops. Streets branch off the middle by rule until all the houses have a place, `share` says how many of each kind, and the same seed gives the same town.
Planning a full town takes 2 to 6 seconds in the cloud (once, when the town is first made), its look about one second more.

## What a town is made of

sneed, 2026-12-24: a town "has buildings etc of varied purpose function", colony things too where its craft allows. One list for everybody,
`data/defs/Rules/TownPurposes.json`: 49 purposes, each with a block for every level of craft that has it (`count` for towns of 14, 24, 38 and 60 houses, `share` for
filling up). A style only says its `level`, its own things for the list's `$Names` (`words`), and what to `skip` or have `more` of.

- **Tribal**: small home, home, long family house, smallholding, market, trading house, tailor's, butcher's, bakehouse, cookhouse, tavern, washhouse, smithy, joiner's yard, tannery, pottery, warehouse, granary, barn, pens, timber shed, healer's house, barracks, guardhouse, lockup, meeting house of the dead, graveyard, store of the old things, well, lean-to.
- **Industrial**: small home, home, long family house, house of two floors, smallholding, market, trading house, general store, tailor's, butcher's, bakehouse, cookhouse, tavern, washhouse, smithy, joiner's yard, tannery, pottery, machine shop, mill, warehouse, granary, cold store, barn, stable, pens, timber shed, healer's house, barracks, guardhouse, lockup, meeting house of the dead, graveyard, schoolroom, well, water tower, wind pump, power house, solar field, radio hut, lean-to.
- **Spacer**: small home, home, long family house, house of two floors, market, trading house, general store, tailor's, cookhouse, tavern, machine shop, warehouse, cold store, growing hall, healer's house, barracks, guardhouse, lockup, meeting house of the dead, graveyard, laboratory, water tower, solar field, exercise hall, lean-to.

What a purpose says: size, how near the middle it stands (`ring`), storeys, how steep the roof, what crowns it (chimney, kiln, tank), its sign, its furniture and workbenches, its
**yard** (fence, garden, what lies about) and its **lean-to**, a small roof on posts at one side. `open` buildings are posts and a roof only: timber sheds, stables, lean-tos.

- **Neighbours differ**: every house rolls its length, depth, roof steepness, wall and roof cloth, crown, yard and lean-to; the planner marks down a place where a house
  of the same purpose already stands near (`alike`).
- **Gaps**: a purpose with `gap` (allotment, paddock, wood yard, drying ground) takes the open ground the houses leave, off the lanes. The town is no larger for it, and no room is no fault.
- **Drawn again**: a plan that lacks a building or its number of houses is drawn again, 3 m larger each time, and from then on whatever needs the most ground chooses first. A larger town alone doesn't help: the streets keep their distance, and small houses break up the stretches that would take a barn or a machine shop.
- **Work**: orders name the purpose (`preset`), so ploughs come from the smithy and bread from the bakery, by the town brain and jobs that were already there.
- **Counts**: too many kinds for a small town trims the most numerous kind first, never the last of a kind.
- **Beasts**: a purpose's `animals` (on its yard, or on bare ground) says what kinds and how many stand there: one kind to a yard, and at most `animalsMost` of the style in
  the whole town (4, 7, 11, 16 by size), so they stay cheap. The Concord has no farmyards and so no beasts. They are the town's (`TownOwned`): fed and watered by it, they never
  leave, never join the colony by themselves and don't count as wild game. An order over an area passes them by; ordered one at a time they can be tamed or hunted, and that is
  theft: -12 goodwill for each (`goodwillChanges.townAnimalStolen` and `townAnimalKilled` in `FactionRules.json`, ours), once. `simTownBeasts` in `Sim.cpp`.
- **Cost**: shared pieces for every people (`TP_*`, `tools/towns/trades.py`, about 105: wells, stalls, forge and bottle kiln, racks, signs, chimneys, posts, three fences, graves, reed
  roofs, limewashed mud). No new kit for a race; `tw_*` presets stay for the gate and hall.

## The parts

1. **Plan** (`TownGen.h`, `planTown(defs, style, tier, seed)`): picks sizes for the tier (three each), lays square, lanes, gate, town
   wall, houses, fields, things and guns. The result is the same JSON as a hand-made `TownLayouts` def, so
   [the town brain](town-ai.md) runs it like any other town. `townPlanSound` says whether everything is reachable, nothing overlaps
   and every kind of building the style must have is there; the planner tries up to eight seeds until it is.
2. **On the map** (`Sim::stampTown`): the ground inside is cleared and levelled, houses are built from the style's own walls (`TW_*`,
   `data/defs/Things/FactionTowns.json`), people move in. Guns belong to the town and only fire while it is hostile.
3. **The look** (`TownDress.h`, `dressTown(sim, town)`): faces on the walls, corners, doors, roofs (hip, gable, shed or flat with a
   parapet), what hangs on walls and stands at their feet, the town wall and its gate. It is worked out from what stands *now*:
   a wall that falls takes its face with it. Nothing of it is saved and nothing in the sim reads it.
4. **Drawn** by `USiteDressSubsystem`, like the places to explore: one instanced mesh a kind, roofs hidden with the game's roofs.

### Detail by rules

sneed, 2026-12-23: "these need way more detail". A style's `dress` in `TownStyles.json` holds these lists; every one is seeded and local:

| List | What it lays |
|---|---|
| `leaf` | which door (`TW_D_*`, real doors that swing) a kind of house gets |
| `beside`, `under`, `foot`, `hang` | seats, crates, spears or lamps by a door; jars or planters under a window; what stands at a wall; what hangs on it |
| `awning`, `crown`, `top` | a porch along a front; something big on a roof (a tank, a container lookout, a smoke vent) if there is `room` |
| `across` | washing, wires or flags between two houses 2 to 7 cells apart, over everybody's head |
| `edge`, `pave` | stones or kerbs where a path meets the land; the Concord's paving with its bands and wheels |
| `litter` | husks, scrap, broken concrete, weeds, by where: at a wall, on bare ground, on a path, outside the wall (seven cells) |

Dirt, streaks and moss are not in the pieces: they come from [base wear](base-wear.md), and a town starts old, as ruins do. Litter, edges
and paving (`_G_`, `_E_`, `_Pave_`) are low enough to step over, cast no shadow and are drawn to 45 m; what hangs or stands at a wall to 70 m.
Windows are dark glass: nothing shines out of them.

### Inside the houses

`TownRooms` (`furnishTownRoom`) stands the furniture when a town is stamped; the style's lists decide what:

- `bed`: the style's own bed. Beds stand with their head to a wall, one for everybody the planner counted in.
- `furnish`: per kind of house, the things that stand against the walls. `rooms.Middle`: tables and fires in the middle with a way round them, with
  seats turned to them. `rooms.Corner`: lamps, laid first.
- Nothing may close a room: after every piece each free cell must still be reachable from the door, and every piece touchable.

`TownDress` then lines the walls (`dress.inside`, with a `default` and one entry per kind of house):

| List | What it lays |
|---|---|
| `face`, `window`, `door`, `corner` | the lining of each cell of wall; the window's inside is where its outside is |
| `stand` | full shelves, racks and maps, only where no furniture stands |
| `foot`, `hang`, `beam`, `cove`, `ceiling` | small things on the floor, things on hooks, beams with hung things, the Concord's cornice and coffers |
| `rug`, `strewn` | rugs in the middle; straw, papers, bottles on free floor |

Inner pieces (`*_I_*`) keep within 0.37 m of the wall below 2.2 m, so nobody is ever stopped by one. The game draws them to 35 m and lays no
outdoor dirt on them.

A town's square is filled the same way: `things` with `where: "Square"` (stalls, a hoist, a grill, spool tables), then `where: "Beside"` with `of`
(seats round the fire and the tables, crates and drums at the stalls), and `litter` with `on: "square"` (plates, duckboards, oil).

On the world, a settlement of a faction with a style gets its planned town when a caravan walks in; the tier comes from the
settlement. Others keep the old base. `Sim::townPlanOf(settlement)` gives the plan without a map.

### Upper floors

A purpose with `storeys` above one is that tall inside as well, for every style, by the same rule. Nothing is placed by hand for a house.

- **Stairs** (`TownRooms`): a flight for each floor, along a wall, low end open to the room. The style names two of its own (`stairs`: an
  easy one of 1x4 cells and a steep one of 1x2 for small houses), tried in that order in every place until furniture, way and beds all
  fit. They are ordinary buildings with `building.climb`.
- **Floors and walls** (`Sim::stampTown`, `raiseStorey`): the colony's own upper floors with the style's covering (`floorUp`), the same
  walls stacked on the ring below, a roof only over the top. The colony's own rules decide what holds what.
- **Rooms**: `upstairs` in the purpose lists the furniture floor by floor (the last list serves the floors above it). People sleep on the highest floor with room for
  a bed (`above` names the kind of room when it isn't the shop's own: a trader lives over the shop). `beds` in a purpose is how many live there.
- **The look** (`TownDress`): walls, windows, linings and hung things for each storey, a rail (`rail`) round the hole. A piece carries its `storey`,
  so `USiteDressSubsystem` hides the upper ones when the player looks into a lower floor.
- **Life**: beds, seats and chores upstairs are used like any other; asking whether somebody is at home counts all floors (`townOver`).
- **Repairs**: `TownLost.level`. Floors, stairs and walls come back from the ground up. A wall may stand on a wall or over a door.
- **In the air** (Pantiles, the Weather Office) houses stay one floor high, inside and out: the map has no floor over a floating island.

## Pieces

About 400 models, made by `tools/towns/` (`line.py` for the Party Line, `wear.py` for its headset and back rig, `clan.py`, `pirate.py`, `concord.py`, `more.py` for the detail lists, `yard.py`, `interiors.py` for the insides, `stairs.py` for stairs and rails, `belongings.py` for beds, tables, seats and the raiders' yard; shared parts such as
carving, torn cloth, scrap and mouldings in `detail.py`; the kit in `kit.py`), 41 shared sheets from Poly Haven scans (`sheets.py`; 2K for walls,
roofs and ground, 1K for small things). Names: `TR_` clan, `PR_` raider, `CR_` Concord, `LR_` Party Line, `RT_<Race>_` the races' towns ([race-towns.md](race-towns.md)), `TW_` things with a def. All are one metre wide.

- A wall piece has the wall's outer face at y = 0 and its front to -Y. Corner and town wall pieces stand on the cell's middle.
- A roof piece has its lower outer edge at the origin and rises to +Y. Suffixes: `_Slope`, `_Eave`, `_Hip`, `_EaveHip`, `_Verge_L/R`,
  `_EaveVerge_L/R`, `_Tri_L/R` and `_Fill` (the gable's wall), `_Ridge`, `_Finial`, `_Top`, `_Flat`, `_Parapet`, `_ParapetCorner`.
- Slots ending in `_Glow` shine.

## Make and check

```
python3 tools/towns/sheets.py <sheets> <scans> <emblem>  # 41 sheets; <emblem>: project files bhmdtz/emblem
python3 tools/towns/kit.py <out> <sheets> [prefix...]   # GLBs, about two minutes for all; export all before list_art.py; `<name> ... --names` for single pieces
python3 tools/towns/list_art.py <out>                   # assets/codex_art.json
python3 tools/towns/solids.py <out>                     # data/defs/Solids/Solids.json for the TW_ things
./build/townplan all 1 --count 60                       # soundness of 60 towns of every style and tier
./build/townplan Pirate 5 --tier 1 --json > t.json      # one plan with its look
python3 tools/towns/preview.py t.json t.jpg --kit <out> --sheets <sheets> --scans <polyhaven> --eye 30 -6 1.8 --look 33 30 3
#   --storey 1 hides what is above that floor, --cut 37.9 leaves out all south of that line (a doll's house)
```

Tests: `Tests/TownGenTests.cpp`, `Tests/TownUpstairsTests.cpp`. In the game: title, Debug, "Clan village", "Pirate den", "Concord garrison town".

A town in the air has a mountain under it: `--island` in both tools ([sky-towns.md](sky-towns.md)).

## Not yet

- Never compiled or seen in Unreal. Look at first: which way roofs and corners turn, and the frame time with a whole town in view.
- Stoves, shelves and work benches inside are the game's ordinary furniture; only beds, tables, seats and yard things have a style of their own.
- The preview draws that ordinary furniture as plain boxes; nobody has seen it next to the new pieces.
- The Concord's command tower is a shape on the roof. Tall houses in the towns on floating islands don't exist (see Upper floors).
- The mill, powerhouse and radio hut have people at work in them, but only the town's numbers earn anything by it.
