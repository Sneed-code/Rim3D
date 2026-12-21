# Attacking a settlement (assault)

The colony's people attack a faction's settlement or city on its own map (W5/W6, `settlements.md`). Sim only: Unreal sends
`AssaultCommand` and reads `OtherMapView` and the `Assault*` events. Code in `Assault.h` / `Assault.cpp` (Sim members, like
`Settlements.cpp`), numbers in `data/defs/Rules/AssaultRules.json`, tests `Tests/AssaultTests.cpp`.

Who owns what (agreed 2026-12-21 between the threads):

- **This file**: the defenders' commander once an attack is on (hold points, falling back to inner lines, running),
  reinforcements from the faction's other settlements, allied factions' contingents, and the outcome.
- **Town AI** (`town-ai.md`, `Towns.h`, phase T6): a town's everyday alarm (guards to their posts, civilians shelter, the
  gate shuts), turning hostile, and losses/rebuild after the fight. When towns are wired into the sim, the town hands its
  posts to the commander with `Sim::addAssaultHoldPoint(cell, line)` (wall towers and the gatehouse as line 0, inner posts
  line 1, the town hall guard room line 2) and its guards with `Sim::addAssaultDefenders(pawns)`, and reads deaths back
  for `reportDeath` / `reportSiteDamage`.
- **RTS squad layer**: the player's own army orders, squads, formations and the crowd fight brain. Allies and defenders
  here use the existing per-fighter AI and raid squads; they can move onto squad goals once that layer lands.

## When an assault starts

A settlement at war with the colony (its visit is `Defending`) is under attack as soon as one of the colony's people
stands on its map, able to fight. A settlement at peace is attacked with `AssaultCommand{map, "attack"}`: its faction's
goodwill drops to the hostile line (`TradeRules hostileAtOrBelow`, ours, as an arrest does), its people take up arms at the
trade system's next look (15 s) and the assault begins. `AssaultStarted` (`count` able defenders, `message` the faction).

## The defenders' commander

Every `thinkEverySeconds` (10) the commander looks at the garrison (the settlement's people, plus any a town added) and the
attackers (the colony's pawns and its allies').

- **Three lines.** Hold points are made when the assault starts: line 0 on the wall (`wallInset` 2 cells inside the base's
  edge), line 1 an inner ring at `lineRadius` 0.5 of the base's half size, line 2 the keep (the middle and four cells round
  it). Lines 0 and 1 have a point at each of the eight compass marks of a square ring; each point is the nearest open cell
  beside a wall or building (cover), else the nearest open cell. A town's own points replace a line's generated ones.
- **Posting.** The current line's points are sorted by distance to the attackers' middle; the nearest half as many points
  as there are able defenders (at least two; every point in the keep) are used. A defender keeps its post while that point
  is in use; the others go to the least held point, the nearest of equals. A posted defender fights from its point within
  `holdLeash` (6 m) and does not advance (`Fighter::anchor`, `leash`, `advances`).
- **Falling back.** A line falls when fewer than `fallBackBelow` (60% on the wall, 35% on the inner ring) of the defenders
  who took it up still stand, or when attackers inside its ring outnumber the able defenders `breachRatio` (1.5) to one.
  The garrison moves to the next line inwards, never out again. `AssaultLineFell` (`count` the new line, `message`
  "thinned" or "breached").
- **Running.** Below `routBelow` (20%) of the garrison it started with, and with no reinforcements on the way or fighting,
  the rest run for the edge away from the attackers (`FightMode::Flee`) and leave the map there. `AssaultLineFell` with
  `count` 3, "routed".

## Reinforcements

When the assault starts, each other settlement of the defenders' faction within `reinforceRangeTiles` (8) on the world map
sends a group, nearest first, at most `reinforceMaxGroups` (2). A group is worth `reinforceStrength` (0.5) of the
garrison's points (`pointsPerDefender` 130 a defender, settlements.md), arrives `reinforceHoursPerTile` (2) hours a tile
away, never sooner than `reinforceMinHours` (2), and walks in at the edge its home lies on. It comes as an Assault raid
squad of the faction (`RaidSystem::startRaid`), which goes for the colony's people. `AssaultArrived` ("reinforcements: X").
Razed settlements send nobody.

## Allies

`AssaultCommand{map, "allies", faction}` while the assault is on asks a faction allied to the colony (`Relation::Ally`) for
military aid, once per assault: it costs `allyGoodwillCost` (31, RimWorld's, comms-console.md) and a group of
`allyPoints` (500 to 800, ours) walks in `allyArriveHours` (1) later at the edge the colony attacked from.
`AssaultArrived` ("allies: X").

Allies fight on the player's side: `FighterSystem::setAllies` (set every step from the factions' goodwill, plus factions
called to this assault whatever their goodwill does after) makes `sideOf` the player's for their pawns, so fighters on both
sides see them as the colony's, the colony's alarm doesn't count them as enemies, and an allied raid squad goes for the
nearest pawn fighting the player instead of the colony's people. Not saved: it is made again each step.

## The outcome

- **Taken**: no defender stands and no reinforcements are on the way or still fighting. `AssaultEnded` "taken". The
  colony's sim, which passes on every `Assault*` event of its other maps (`amount` the tile), razes the settlement:
  `Sim::razedSettlements()` (saved, copied to every other map), `OtherMapView::razed`; a razed tile's map is never built
  again and sends no reinforcements. The settlement's goods lie where they were, for the taking.
- **Repelled**: the colony's people there are all downed or dead.
- **Withdrawn**: none of them is left on the map (they left by caravan, or died and were taken away).

Repelled and withdrawn end the assault; posts and groups on the way are dropped. The defenders stay hostile, and coming
back starts a new assault with fresh lines (the garrison that is left).

Goodwill: killing a settlement's people already costs goodwill with its faction (settlements.md); other factions'
goodwill doesn't change when a base falls (ours, not checked against RimWorld).

## Snapshot and saves

`OtherMapView` adds `assault` (AssaultPhase), `assaultLine`, `defenders` (posted), `reinforcementsComing`, `alliesComing`
and `razed`. Section `assault` 1 keeps `AssaultState` and the razed tiles. `AssaultCommand` replays and saves with the
trade commands.

## Unreal

- **Assault strip** (`UTradePanelSubsystem::DrawAssaultStrip`), at the top of the screen while a settlement's map is
  viewed: at peace, the settlement's name and an **Attack** button that asks once more ("Yes, attack" / "No") before
  it sends `AssaultCommand "attack"`; at war, a warning; during the fight, how many defenders stand and which line they
  hold (or that they run), reinforcement groups on the way with the hours to the first, allied groups on the way, and an
  **Ask for military aid** button for each ally not asked yet; after, taken / beaten back / withdrew.
- **Factions window** (the comms console's panel): an ally gets **Ask for military aid** while any attack is on.
- **World map** (`UWorldScreenSubsystem`): a razed settlement is a grey marker crossed out, and its facts say "ruins:
  your colony took it".
- `AssaultCommand` names its map itself, so `USimSubsystem::Submit` sends it to the colony from any map.

## Not yet

- Moving onto the RTS squad layer once it lands (branch claude/project-thread-u4fwlj, `Squads.h`): each hold point's
  defenders become a `SquadGoal::Hold` squad (`SquadSystem::order`), allied groups an `AttackMove` squad at the current
  line. Until then the commander sets `Fighter` anchor/leash/goal itself; it must stop doing so for pawns put in a squad.
- Banners or sounds when a line falls or help arrives (the strip shows it live); a PC smoke test for the strip.
- Cities (Thalassa, `city-districts.md`): many districts, each a line of its own; checkpoints and the garrison building as
  strong points; the palace as the keep. The commander takes a town's posts already; a city adds more lines.
- Defenders using doors, closing gates and manning turrets; prisoners and loot carried off after the fight; occupying a
  taken settlement as an outpost; allies' own goals beyond "go for the nearest enemy".
