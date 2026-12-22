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
