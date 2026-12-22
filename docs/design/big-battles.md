# Big battles: 100 to 200 fighters a side

sneed, 2026-12-21/22: command hundreds of pawns like an RTS, and make big battles run fast. A sim step has 33 ms at normal speed
(30 steps a second), shared with everything else on the game thread. This is about the sim; drawing crowds is separate.
Everything here is ours; RimWorld has nothing like it. Related: `fighters.md`, `team-play.md`, `squads.md`, `pathfinding.md`.

## Measuring

`simrun --battle 200 [--commanded] [--seed 42] [--seeds 4] [--steps 2400] [--budget MS]` fights the Debug battle
(`battlefield.md`) with that many a side; the front, its cover and the gear dealt out grow with the numbers.
`--commanded` makes the first side the player's, sent in with one order. `--commander off|first|second|both` (default both) says
which sides have a commander (`commander.md`), `--style NAME` picks how the ordered one attacks, `--orders` prints every order it gives.
For each seed it prints:

- the cost of a step: average, the dearest second (what a player feels), 99th percentile, worst and which system it was;
- plans a step, average and most;
- the fight: who is left standing, downs, shots, how often gunmen stood in cover and had a shot, the parts played, how many
  were falling back, fighters stuck (walking for 5 s, getting nowhere, and not busy with a shot), steps waited for a path;
- the state hash: the same hash before and after a speed-up proves that it changed no decision.

## Before and after (2026-12-22)

Cloud box, old and new run side by side; ms a step over 1800 steps on seeds 42 to 45. Worst is the single dearest step of the four.

| a side | sent in by order | average | 99th percentile | worst |
|---|---|---|---|---|
| 30 | no | 0.77 -> 0.56 | 2.2 -> 1.6 | 4.0 -> 3.0 |
| 100 | no | 3.9 -> 2.4 | 10.0 -> 6.0 | 16.1 -> 9.6 |
| 200 | no | 12.3 -> 6.9 | 27.5 -> 16.3 | 41.4 -> 26.6 |
| 30 | yes | 1.00 -> 0.77 | 4.1 -> 3.2 | 8.0 -> 7.3 |
| 100 | yes | 5.1 -> 3.4 | 19.1 -> 7.9 | 28.7 -> 15.3 |
| 200 | yes | 15.1 -> 8.4 | 53.1 -> 17.2 | 99.2 -> 24.5 |

How they fight, old -> new, up to 3600 steps (30 a side: seeds 100 to 139; 100 a side: seeds 100 to 111). The single battle
on a seed goes another way than before, so only sums compare.

| | 30, by order | 100, no order | 100, by order |
|---|---|---|---|
| battles won by side 1 (standing more) | 40 of 40 -> 40 of 40 | 5 of 12 -> 5 of 12 | 12 of 12 -> 12 of 12 |
| side 1 left standing, mean | 19.0 -> 19.6 | 3.1 -> 7.8 (one lopsided win) | 64.9 -> 60.2 |
| enemies left, mean | 0.1 -> 0 | 4.5 -> 2.1 | 2.6 -> 1.8 |
| gunmen in cover | 77% -> 72% | 58% -> 60% | 78% -> 79% |
| gunmen with a shot | 40% -> 41% | 49% -> 49% | 32% -> 27% |
| suppress / flank / push | 10/4/11% -> 15/6/22% | 18/8/30% -> 17/8/30% | 10/3/10% -> 14/5/15% |

An army sent in by order now attacks harder: it finishes the enemy a little more often and at 100 a side loses about five more
of its own hundred. Stuck fighters at 200 by order, four battles: 205 -> 19. At 100 by order there is no gain (52 -> 67 over
twelve battles, about 5 a battle).

## What was slow, and what changed

**The same decisions, cheaper** (state hashes identical at 30, 100 and 200 a side, commanded or not):

- `FighterSystem::info` finds a pawn by its index instead of a search.
- What friends call out goes straight into the fighter's own list, sorted once at the end, instead of a merge per friend.
- "Is a friend in the line of fire" stops at once when no friend's body is near the line, and tests the bodies on its nine
  lines before it walks the ground under them.
- Crowding is worked out by each friend's spot marking the cells round it, not by each cell asking about every friend.
- Focus fire counts who shoots whom once a look, not once for every enemy.
- Loops over everyone test the distance before looking anything up.

**Thinking spread over the steps** (`FighterSystem::spreadPlans`, `plansAtOnce` 32 in `FighterRules`). An order to an army made
all of it plan in the same step, and as each plans again 15 steps later, it stayed that way: 214 plans in one step, none in
the next. At most `plansAtOnce` (or a tenth of the fighters, if more) plan in a step now, the longest due first; the rest wait
a step or two and stay spread out from then on. A fighter with a blow coming at it still thinks at once. With 32 fighters or
fewer nothing changes.

**Armies that stood still.** Paths come from a queue with a fixed amount of work a step. In a crowd a path took longer to come than the
fighter's next plan, which often picked another spot and asked again, at the back of the queue. Many never got a path at
all. Now a fighter waits for the path it asked for before it thinks again (`awaitsPath`; a blow coming at it still
breaks that), and a long queue gets up to five times the work a step (`Pathfinder::crowdBudget`), only
with 40 fighters or more on the map.

**Squads on the attack play as a team.** Members of a squad always have a place to be, and team play took that for the player's own
move order and gave them no part. Members of an attack-moving squad now suppress, flank and push. Squads that hold, guard or march
keep to their places as before.

## Rules for changes here

- All of it is decided by the sim's state (queue length, plan times, pawn ids), so saves, replays and two machines agree.
- Anything a fighter does for every other pawn costs the square of the crowd: test distance first, look up after.

## With a commander (2026-12-22, later the same day)

Commanders (`commander.md`) against the table above's "new" build. Old and new run side by side, ms a step over 1800 steps on seeds 42 to 45.
No order: both raids have a commander. By order: only the first side has one, where it used to have one squad attack-move. The box
was faster than for the first table, so compare within a row only. Measured just before the map edge fix below, which only touches raiders already at the edge.

| a side | sent in by order | average | 99th percentile | worst |
|---|---|---|---|---|
| 30 | no | 0.37 -> 0.41 | 1.1 -> 2.1 | 3.1 -> 3.7 |
| 100 | no | 1.76 -> 2.14 | 4.4 -> 5.5 | 8.9 -> 11.1 |
| 200 | no | 4.5 -> 5.4 | 9.8 -> 11.4 | 14.6 -> 15.8 |
| 30 | yes | 0.49 -> 0.50 | 2.0 -> 1.7 | 3.2 -> 2.7 |
| 100 | yes | 2.4 -> 2.5 | 5.2 -> 5.3 | 8.9 -> 10.3 |
| 200 | yes | 5.4 -> 6.1 | 10.4 -> 11.3 | 25 -> 26 (three runs each: 17 to 25 -> 19 to 26) |

So up to a fifth more on average, part of it from the fights themselves going another way. The squads the commander orders take 0.1 ms
a step at 200 a side; its own thinking is too small to show in the bench's list.

One raid with a commander against the same raid without, both ways round. Wins (standing more, draws left out), mean lost:

| style | 60 a side, 32 battles: won-lost | own lost / enemy lost | 100 a side, 16 battles: won-lost | own lost / enemy lost |
|---|---|---|---|---|
| Hammer | 25-6 | 21.7 / 25.9 | 13-3 | 34.9 / 44.6 |
| Pincer | 19-13 | 17.3 / 25.9 | 7-9 | 35.6 / 41.9 |
| Hook | 23-9 | 19.5 / 26.8 | 10-6 | 36.6 / 43.1 |
| Probe | 26-6 | 19.3 / 27.0 | 12-4 | 35.1 / 44.6 |
| Feint | 25-7 | 20.5 / 25.0 | 13-2 | 34.4 / 44.8 |
| Grind | 22-9 | 21.1 / 26.0 | 14-0 | 31.8 / 44.9 |

Pincer is the weak one: at 100 a side it wins no more often than a raid without a commander, though it still kills more than it loses.
Its three parts are easier to beat one at a time.

**"Stuck" fighters.** Every one that was traced was finishing a long aimed shot with its next path waiting: the bench counted them wrongly,
and that is fixed. One real part was left, runaways who stood up to 4 s to finish their shot; they now drop it and run. Four battles each,
old build and old count against new: 12 -> 5 at 100 a side with no order, 12 -> 0 by order; at 200, 24 -> 8 and 19 -> 1.

**Raids that never ended.** Beaten raiders run for one cell on the edge of the map. In a crowd the later ones stopped two or three cells
short, which didn't count as gone, and stood there for ever. The two distances are now one number (`kGoalSlack`, `atMapEdge` in `Fighters.h`),
for thieves and escaping prisoners too. `--start Crashlanded --armed --raid 2500 --days 2 --check` on seeds 43 and 44 failed before and passes now.

## Still open

- Fighters far from any enemy think as often as those in the fight.
- Squads that hold or guard have no team parts.
- The Pincer style at 100 a side (above).
