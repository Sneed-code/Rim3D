# Places to explore

Wrecks, bunkers, temples and hidden labs, made new for every game and every tile: rooms that make sense together, loot,
traps, guards, and a few lines written by whoever was there. Ours, in the spirit of RimWorld's ancient complexes; the
numbers RimWorld has (trap damage, loot values, pawn costs) are its own, the rest are in `SiteRules`.

| Part | Where |
|---|---|
| The drawing (pure: kind + seed in, plan out) | `SiteGen.h/.cpp` |
| Ground, building, loot, guards, clues, events, quests | `Sites.h/.cpp` |
| Kinds and their rooms | `data/defs/SiteKinds` |
| What happened there (5 clues a tale) | `data/defs/SiteTales` |
| Numbers | `data/defs/Rules/SiteRules.json` |
| Loot | `data/defs/LootTables/Sites.json` |
| Tests | `Tests/SiteTests.cpp`, ctest `siteplan_sound` |
| See a plan | `build/siteplan Bunker 7` (letters), `--json` for the pictures |
| Pictures | `tools/procgen/sites/render_sites.py` |

## The four kinds

- **Bunker**: airlock, a corridor spine, barracks, power, armoury, mess and the like off it, a vault at the far end;
  sometimes a wall is breached.
- **Hidden lab**: a ring or spine of labs, servers, growth vats and holding rooms. Goes inside a hill with a winding
  tunnel where there is rock enough, else on open ground.
- **Crashed ship**: a hull broken in two or three pieces behind a scraped trail, open at the torn ends: drive,
  engineering, holds, sleepers, the bridge in the nose.
- **Temple**: mirrored: broken precinct wall, forecourt, hall between chapels, sanctum, treasury.

Rooms are ordered by walking distance from the way in; the deepest is the vault, and what a quest hides lies there.

## Rules a plan keeps (`sitePlanSound`)

Every room, piece of loot, clue and guard post can be walked to from the entrance and back. There is always a way
round every trap. Nothing stands in a doorway. A plan that fails is drawn again (up to 60 times), and 4,000 a run are
checked in CI. On the map the entrance must join the land people walk on; on another tile that is the land joined to
the map's middle, where caravans walk in.

## Where they are

- A home map of 384 cells or more gets one, 130 to 230 m from the middle, placed at the start of the game.
- A visited tile without a settlement gets one with chance `visitChance`, or what a quest asked for.
- `sites().blocked(x, y)`: a site or the 2 m round it. **Other generators must keep out of those cells.**

The ground is cleared, dug and levelled. Terrain a site changed is kept in the save (`SiteState::ground`), because the
map's terrain is made again from the seed on loading and buildings would not fit on the old rock.

## What happens there

- **Somebody within `activateM`**: the first time, the loot is put out and a letter says what they see; every time, the
  guards are at their posts. Beyond `deactivateM`, guards who noticed nothing are put away again (no cost for places
  nobody visits).
- **Loot** (`SiteStock`) and the buildings (`Unowned`) are nobody's: forbidden, not colony wealth, not the home
  area, and colonists don't store things, sleep, sit or work there by themselves. Items become the colony's when moved.
- **Traps** (`Rigged`) are hidden from the player's people and spring for them, for `trapDamageFactor` of a new trap's
  damage. Within `spotM` and in sight, each look has `spotChance` of finding one; a found trap is walked round. The snapshot leaves out traps nobody has found, so the game does not draw them.
- **Turrets** run on the place's own generator: wreck that and they stop.
- **Guards** (`SitePost`) are bought with threat points: raiders, dead machines, insects, or nobody. They stand at ease
  until they see or hear somebody (stealth.md), and don't sound the colony's raid alarm before that. Roused, they only call up colonists within
  `sightRange` (60 m) of them; the rest of the colony works on. The player's own alarm button still calls everybody.
- **Clues** are read by walking up to them.
- **Cleared**: somebody reached the deepest room and no guard is left standing.

## Quests

```cpp
SiteAsk ask;                      // Sites.h has every field
ask.key = "story.cold_deck";      // asking again with the same key changes nothing
ask.kind = "CrashedShip";
ask.guards = "Remnant";
ask.items.push_back({"core", "SleeperShard", 1});     // in the deepest room; comes back if destroyed with nobody near
ask.clues.push_back({"log", "Flight log", "..."});    // the last one in the deepest room
sim.askSite(ask, error);          // tile -1: 2 to 4 hops away; the start tile: the home map
sim.siteByKey(ask.key);           // optional<SiteStatus>: where, entered, cleared, cluesRead, itemsTaken
```

Events reach the colony's sim whichever map it happens on, with `message` = key or key/id: `SiteEntered`, `SiteClueRead`,
`SiteItemTaken`, `SiteCleared`. The text of a clue also comes as a `Letter` with def `SiteRecord`.
`Snapshot::sites` has them for the map screen.

## Dressing

What makes a place look left behind. Four parts, all of them in the game and not only in the preview pictures:

- **Floors** of their own: `SX_OldTile` (hidden lab, medbays), `SX_OldConcrete` (bunker, power rooms, stores) and
  `SX_OldDeck` (crashed ship). Scanned surfaces, no costs, so nobody can lay them.
- **Worn machines**: a kind's `worn` map (`data/defs/SiteKinds`) names what may stand in for a building, `wornChance` how
  often: `SX_RackOpen`, `SX_RackGutted` for a server rack, `SX_VatDry` for a growth vat, and `SX_PewOld`,
  `SX_BedOld`, `SX_DresserOld`, `SX_EndTableOld` for the furniture (nobody can sleep or store anything in them). Same footprint, picked by a number
  of each spot's own, so the rest of a plan does not change. A prop with `"late": true` is placed after everything else for
  the same reason: use it to add furniture to a kind without redrawing every existing plan.
- **Dirt and litter**: `Rules/SiteDressRules.json` says which piece lies where (along walls, in corners, on open floor in
  patches, beside certain machines, down a wall). `colony::dressSite` works it out from the place's seed and the map as it
  stands: never saved, nothing in the sim reads it, and a wall taken down changes only the cells beside it.
  `USiteDressSubsystem` draws it within 60 m of the camera, one instanced mesh for each kind of piece.

- **Building parts**: old walls, pipes, beams, ceilings, tube lamps and a crashed ship's outer skin (`ST_*`), a kit any
  other building can use: `structure-kit.md`.

The pieces (`SX_*`) are made by `tools/site_pieces/` from CC0 scans: `atlas.py` makes the two shared sheets, `build.py` the
flat marks and small solid pieces, `machines.py` the racks and the dry vat out of the game's own ServerRack and GrowthVat,
`furniture.py` the old furniture: the game's models with their wood swapped for one shared weathered board.
Order: `python3 tools/site_pieces/atlas.py <sheets> <scans>`, then
`python3 tools/site_pieces/build.py -- <Rim3D_Codex> <out> <sheets>`. `SX_EdgeDirt_A`, `SX_Grit_A`, `SX_PewOld` and
`SX_BedOld` carry the sheets for all the others, so they come first in `assets/codex_art.json`. In a model, back is to the north at yaw 0; Unreal adds 180.

Cost, counted and not measured in Unreal: a place has 430 to 1,060 pieces of 23 to 32 kinds (one draw call a kind; 100,000 to 270,000
triangles if all were in view),
no shadows, no collision, litter gone at 25 m and marks at 45 m. The shared sheets take about 100 MB of
video memory, once, for every place together.

## Claiming one, and finding it again

A cleared place can become the colony's (`Sim::submit(ClaimPlaceCommand)`), and every known place is marked on the small map and the
world map. Quests that send people to these places are drawn by rules: [world-quests.md](world-quests.md) has all three. A quest
can also ask for people held there (`SiteAsk` captives) and change how many guards wait (`Sim::changeSiteGuards`).

## Things to use at a place

`uses` of a site (story.md, [scenes.md](scenes.md)): `id`, `thing`, `room`. The generator stands the thing against a wall of a room
with that role, with clear floor in front and to its left, and never mirrors such a plan. The main character walks up and uses
it (`HandsOnKind::Use`), or a right click sends her; the site sends `SiteThingUsed`. It can't be taken apart, and comes back if it is
lost. `use.becomes` on the thing's def names what stands there 90 game seconds after it was used.

## Gates, and guards who wait behind them

A place on a map of its own (`ShipDeck.h`) may have `gates`: each goes when every thing in its `keys` has been used, or when its guardian is
dead (`SiteGate`, event `SiteGateOpened`). Nothing else opens or breaks it. A PlaceKind's `behind` names a gate: until it is open nobody of
that part of the place is on the map. First used by the great temple ([great-temple.md](great-temple.md)).
