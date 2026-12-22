# Big battles: 100 to 200 fighters a side

sneed, 2026-12-21/22: command hundreds of pawns like an RTS, and make big battles run fast. A sim step has 33 ms at normal speed
(30 steps a second), shared with everything else on the game thread. This is about the sim; drawing crowds is separate.
Everything here is ours; RimWorld has nothing like it. Related: `fighters.md`, `team-play.md`, `squads.md`, `pathfinding.md`.

## Measuring

`simrun --battle 200 [--commanded] [--seed 42] [--seeds 4] [--steps 2400] [--budget MS]` fights the Debug battle
(`battlefield.md`) with that many a side; the front, its cover and the gear dealt out grow with the numbers.
`--commanded` makes the first side the player's, sent in with one squad attack-move. For each seed it prints:

- the cost of a step: average, the dearest second (what a player feels), 99th percentile, worst and which system it was;
- plans a step, average and most;
- the fight: who is left standing, downs, shots, how often gunmen stood in cover and had a shot, the parts played, how many
  were falling back, fighters stuck (walking for 5 s and getting nowhere), steps waited for a path;
- the state hash: the same hash before and after a speed-up proves that it changed no decision.

RESULTS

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

## Still open

- Fighters far from any enemy think as often as those in the fight.
- Raids and battle sides have no commander: nobody holds a reserve back or sends help to a flank that is losing.
- Squads that hold or guard have no team parts.
