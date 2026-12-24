# Departments: running a colony of hundreds

sneed, 2026-12-22: "a system where you start with a few then have a colony of hundreds, and thus automation in scheduling,
rules etc. come in as it evolves over time". RimWorld has nothing like it, so every number here is ours
(`data/defs/Rules/DepartmentRules.json`, suggested departments in `data/defs/Departments/Departments.json`).

A colony of a few people plays exactly as it did: nothing below touches a colony that has made no department and no stock
target (same state hash).

## What the player does as the colony grows

| People | What is new |
|---|---|
| under 8 | Nothing: the Work, Schedule and Assign tabs, one person at a time. |
| 8 | The Colony tab opens (and a lesson says so). One press on "Set up departments" makes Food, Works and Workshop. |
| 12 to 20 | "Suggest more" adds Science, Stores, Medical, Security. New people find their own place. |
| 30 | Food and Works split into Farms, Kitchen, Builders and Miners. |
| 60 and more | Medical and Security are suggested with two shifts, so somebody is always up. |

## The parts

- **A department is a work group with orders** (`Colonist::workGroup`, the Work tab's groups): work and priorities, whether it
  helps with hauling and cleaning, a 24 hour day, one to three shifts (each moved on by 24 / shifts hours), an area, an outfit,
  a drug policy. Changing one changes everybody in it.
- **The player's own hand wins.** What the player sets for one person (work, hours, area, outfit, drugs) stays when the
  department changes; "Match" gives that up. The player's own colonist is never given orders by a department.
- **Nothing falls between.** Work that nobody's department does is on for everyone at priority 3. Everyone fights fires, goes
  to bed when ill and flicks switches.
- **Who joins:** a rule (a skill and a lowest level, or anyone) and a share. The shares are parts of the whole colony, so a
  department grows with it. Each hour newcomers go where they fit best and are needed most (skill, 3 or 6 more for a
  passion, up to 20 for how empty the department is). "Even out" moves people from over-full departments to short ones, best
  suited first, and leaves alone those the player placed.
- **The head** is the one with the most Social skill and skill at the department's work, or whom the player picks. From 5 people
  on it adds 1% work speed per level (the average of the two skills) to everyone else, at most 20%. It can look after 5 people
  and two more per Social level; past that the bonus is shared out. Leading takes 2% of its own work per member, at most 40%.
- **Stock targets:** "30 simple meals for every 10 people", "500 steel". The colony puts "until you have" bills on benches that
  can make it (enough of them to catch up in about 4 hours of work, at most 12), or marks grown trees, wild plants and ore
  within 60 m of the base's middle, no more than are missing. The benches chosen are the least busy ones. How often it looks: every 12 hours with nobody in
  charge, half an hour sooner per level of the head, at best every 2. When a target can't be met it says why: no bench, out of
  an ingredient, nobody able, only from fields, none near.

## Auto assign

sneed, 2026-12-22. `AutoAssign.cpp`, roles and numbers in `Rules/AutoAssignRules.json`. For any colony, with or without departments.

- **The rule:** everybody does what they are best at first (level, 3 or 6 more for a passion). Needed roles nobody has are filled
  before that, in the order cook, builder, farmer, miner, crafter, researcher: the best person for it does it at priority 1 and
  their own best work at 2. All other work is on at 3, but people under level 4 stay out of skilled work somebody already does.
  With no doctor or warden by trade, the best at it is on call at 1 besides their own role.
- **Even roles, or ratios:** 100% each to start with; 150% farmers means half as many again. 0% means nobody. Changing a ratio
  moves nobody by itself. Animal handlers and wardens count only while there are tame animals or prisoners.
- **When it runs:** for each new person within an hour of joining (can be switched off), and when the player presses it for one person or
  for everyone. People here from the start are left alone. Anybody whose work the player set by hand is skipped by the press for
  everyone unless a box is ticked. It never touches the player's own colonist unless pressed for them alone.
- **With departments:** the department's share still says how many people it has; the ratios split the work inside it. The
  press for everyone may move people between departments that take newcomers, never heads or people the player placed. Needed
  work that no department does first is given to somebody in one that does it second (miners in Works).
- **Preview and undo:** the page lists who would change before the press, worked out by the same code. One press takes the last auto assign
  back, except what was changed by hand since; it is kept in saves.
- **Where:** a button in the Work tab and a page in the Colony tab (`ColonyHudAutoAssign.cpp`); for one person, a click on the
  name in the Work tab.

## The Colony tab

`game/Source/Rim3D/ColonyHudColony.cpp`. The overview lists what is **short, idle or stuck**, worst first, each with what to do
about it, "Show" to go there, and a button when one press helps (bigger or smaller share, even out, let them help). Below it the
departments: people and how many there should be, a bar of what they are doing now, how much of the last day they had
nothing to do, jobs waiting, who is in charge. A click opens a department's orders and people. "Stock targets" is the second page.

The colonist bar keeps to two rows of faces. When there are more people it shows whoever needs the player (their own colonist,
the selected, down or at breaking point, drafted, hurt, then the heads) and a "+172" button that opens this tab.

The report (`ColonyReport`) is made on demand, about once a second while the tab is open; nothing in the sim depends on it.

## Code

`Departments.h` (`DepartmentSystem`), `StockKeeper.h`, `ColonyReport.h`; all orders are one command, `DepartmentCommand`
(`Commands.h` says what each action means), handled in `SimDepartments.cpp`. Save section `departments`. Tests:
`Tests/DepartmentTests.cpp`. A settlement of N people: `simrun --scenario crowd --people 200 --days 1`
(`--no-departments` to compare); costs in `sim-cost.md`.

## Not done

- Targets for raw meat (hunting) and for butchering.
- A department's own rooms, stockpiles or benches.
- Picking a department on the Schedule and Assign tabs (they still list everybody).
- Heads have no mood or rank effects. A tab icon (`tab_colony`) has not been painted; the tab shows its name.
