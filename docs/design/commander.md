# The commander: raids and armies that fight as a whole

Asked 2026-12-22 (sneed's standing "next useful cloud job"): somebody above the squads for raids and big battles, who keeps
reserves back, sends help where its side is losing, picks where to attack and pulls out when beaten; both sides can use it, and
raids feel different from each other. All ours: RimWorld's raiders have no commander.

Sim: `Public/ColonySim/Commander.h`, `Private/Commander.cpp`, command `CommanderCommand`, event `ArmyOrder`, save section
`commander`. Numbers and styles: `data/defs/Rules/CommanderRules.json`. Tests: `Tests/CommanderTests.cpp`. Buttons:
`OrdersSquads.cpp`. Related: `squads.md` (what it gives orders to), `raids.md`, `big-battles.md`.

## What it is

An **army** is one side's fighters under one commander. It splits them into **groups**; each group is a `CommandSquad` of the
squad layer (marked with the army's id), and the commander only gives squad orders: march, attack-move, hold, fall back. The
squads place their members and the fighter AI does all the fighting. There is no second squad layer.

Who has one:

- **Raids** of `raidMin` (14) pawns or more that assault the colony, and sieges once they come in. Smaller raids fight as one
  squad as before. Drop pods land in the middle of things, and thieves, kidnappers and sappers are after something else: none
  of them has one. A raid that is walled out finds its own way in as before and gets its commander once it can walk there.
- **Military aid** (`assault.md`): allied groups are raids too, so big ones have one.
- **The player's own**, with squads on: *Commander: attack*, *Commander: defend* and *No commander* in the squad panel. A pawn
  given an order of its own leaves the army; that doesn't count as a loss.
- Any other side's fighters, by `CommanderCommand`.

A raid's pawns stay in their raid: morale, the give-up time and RimWorld's rule (it flees with half its pawns lost) still hold.

## How it attacks

1. **Splits up** by its style. The hindmost become the reserve; the rest are dealt from one side to the other, so each group is
   made of those already nearest its way. A part under `groupMin` (4) stays with the main group.
2. **Picks where to attack**: a bearing round the objective in steps of 15 degrees. Each costs `angleCost` per step round,
   `threatCost` per enemy *it knows of* on that side, `blockedCost` for a way in that is all walls or water, and a small roll.
3. **Forms up** `standOff` (45 m) out. Groups go round in legs of at most 45 degrees, so nobody cuts across the enemy's front.
   They wait for each other, `formUpSeconds` at most, or until the enemy comes to the main group.
4. **Attacks** together, and looks again every `thinkEvery` steps (1.5 s):
   - Every enemy known counts against the group nearest to it. A group is in **trouble** when it faces `helpRatio` (1.25)
     enemies for each of its own, has `helpLost` (25%) down, or is pinned.
   - A **reserve** goes to the group worst off; with none left, a group with nobody in front of it goes. At most one every
     `sendSeconds`. If nobody needs it, it goes in `commitSeconds` after contact.
   - A group that **breaks** falls back to where it formed up, steadies, and is a reserve again.
   - A pinned group that isn't outnumbered any more is told to go on.
5. **Pulls out** at the style's `breakLost`, or when it is outnumbered `withdrawRatio` (2.2) to one for `withdrawLooks` looks with
   nothing left to send. A raid runs for the edge; an army goes back to where it started.

An army that isn't a raid and has taken the place holds it.

## Styles

| Style | What the defender sees | Who likes it |
|---|---|---|
| Hammer | everyone straight in, few held back | clans |
| Pincer | the middle waits while two groups go round, then all three come | Concord, fierce clan |
| Hook | one group round one side | pirates, free hold |
| Probe | scouts first; the main attack comes where the scouts found least | Concord |
| Feint | one group shows itself and shoots, the main attack comes from the side | pirates |
| Grind | two lines abreast with two reserves behind | Fray Compact, high tech |

A raid's style is a roll off the world's seed, weighted by faction and tech level. Hooks and feints come from either side.

A faction can have its own weights (`styles`); the Gorewired hunt as a **Pack**.

## Plans and memory

`CommanderPlans.cpp`, `WarMemory.h`; what it is for: [factions.md](factions.md). Kept per faction and saved: what its people saw of the base (guns, walls, way in; `scoutStaleDays`),
where they fell and what killed them (`spotDays` 25). `pickWayIn` tries `wayTries` places at the edge and takes the cheapest walk past known guns (`gunCost`) and old graves (`fallenCost`).
`regroup` pulls everybody back once after `regroupLost` 30%, unless outmatched by more than `regroupRatio` 3 to 1. Raids under `smallRaidMin` 14 are not split into groups:
in simulated raids splitting them made melee factions and the Gorewired much worse.

## Defending

40% in front, a group on each side, a quarter behind as the reserve, `postRadius` (14 m) out. The line turns to where the enemy
comes from until it is fighting. The reserve goes to a group in trouble and back to its post once it has been quiet.

## Riders, vehicles, drones

- `CommanderSystem::setUnitSorter(fn)`: says what a fighter is (`ArmyUnit`: Foot, Rider, Vehicle, Drone, Mech). `unitJobs` in the
  rules says which job each gets (riders flank, drones scout). It must be a pure function of sim state; it isn't saved.
- `CommanderSystem::setOrderHook(fn)`: called with every order a group gets, so something that isn't a `Fighter` can follow it.

Neither is set yet, so everyone counts as on foot.

## Fixed

- **A squad under a commander weighs only its own share of the enemy** (`CommandSquad::against`). By the whole enemy army, a group
  of 20 would break at first sight of 100.
- **Saves from the middle of a battle that never loaded again.** A charged blow held drawn back (`BodyMotion::rate` 0) or a path
  cleared under a walking pawn failed the loader's checks. In 12 test battles of 40 a side saved every 100 steps, 9 made such a
  save within 900 steps. Both are accepted now; 288 saves from the same battles load and match.
- **Runaways** drop a shot they are lining up instead of standing up to 4 s to fire it.
- **Beaten raiders who never left the map**: they stopped two or three cells short of the edge (`atMapEdge`, `big-battles.md`).

The numbers (speed, and how each style does against a raid without a commander) are at the end of `big-battles.md`.
