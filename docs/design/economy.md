# The living economy

Towns make goods, use them up and send what they can spare to each other, and their prices follow what lies in their storehouses.
sneed 2026-12-24 ("do them all"). Code: `ColonySim/Economy.h`, `Private/Economy.cpp`. Numbers: `Rules/EconomyRules.json`, all ours,
since RimWorld's prices don't move with supply; its 140% / 60% ([trade.md](trade.md)) stay the middle. Tests: `Tests/EconomyTests.cpp`,
and `simrun --economy N` for long runs.

## What the player sees

- **Trade window:** after a price a small arrow, up for dearer than usual and down for cheaper, and why in a few words ("the mine is
  flooded", "a train came from Saltreach", "you sold them plenty"). Green is good for the colony, orange bad. No arrow within 10% of the
  usual price. Beside it, what the chosen number comes to, since the price gives way as goods change hands.
- **World map:** a town's box names what is dear and cheap there and what is on its way. The panel shows the latest news from towns
  near the colony or Thalassa.
- **Settings > Difficulty > Trade > "How much prices move":** 0 (never, the game as before) to 1.5, usually 1 (`economy.swing`).

## How it works

- **Goods** are 14 kinds (food, steel and copper, medicine...). A thing's words or name decide its kind; what fits nowhere counts as
  sundries, so a new item needs nothing. Amounts are silver of market value.
- **Towns** are every settlement that trades, and one more entry for the ships overhead. Size and what a town makes follow from its
  people's tech, climate, hills, coast, oil, the railway, and being the city. All towns together make 6% more than they use.
- **A day** (`oneDay`, once a game day): make and use, less or more of each as the price asks; lose some of what is over 2.5 times the
  usual stock; maybe a trouble (drought, flooded mine, fever, wedding, burned workshops...) or a raid, by real factions; every third
  day a load to the neighbour where it pays most. Wagons take days and are sometimes robbed. Trains take more, faster.
- **Stock against price** is one curve: an empty storehouse asks 2.2 times the usual, a usual one 1, five times the usual 0.4.
- **The colony's trades** go in and out of the same storehouse. A caravan has the prices of the town it came from. A deal is charged by
  the **area under the curve** (`factorOver`), so splitting it changes nothing and no order of buying and selling in one town pays.
- A full town's traders also bring more of a thing, an empty town's less.
- A town your colony razes is out of it. A line blocked on a visited map stops the trains.
- Far towns are only these numbers: about 0.1 ms a game day for the whole world. Saved in section `economy`; an older save starts it fresh.
- Loads can be met on the way, guarded and robbed: [convoys.md](convoys.md).
- Raid sizes use the plain market value, so prices don't change them.

## Checks: `simrun --economy N [--verbose]`

Fails if a town's food runs out, a good stays gone for long, going round in one town pays, or steady caravan trade grows without end. It runs three
worlds from the seed; a short one is a ctest. **Run `--economy 720` after any change to the rules.**
Measured 2026-12-24, 24 worlds of 480 days:

| What | Result |
| --- | --- |
| Longest time a town had almost none of something | 3 days |
| Least food any town had left | 3 days' worth, mostly 6 to 9 |
| Buying and selling in one town with the best haggler | loses at least 0.2% a round (0.05% with the slider at its top) |
| A caravan that knows every price and only trades, silver a day | nothing with a poor haggler, 15 to 45 at Social 10, 160 to 350 at best |
| The same, year after year | doesn't grow |
| 500 silver of cloth sold to one town every day | price down to 0.4, back to 0.66 a month after stopping |

## Not done

A town's own shops (`TownBrain::buyFromTown`, `sellToTown`) are not connected to anything the player can do yet. Whoever connects them must
charge by this economy too, or buying in the shop and selling to the trader next door makes money from nothing.

Orders from towns ("bring us medicine") as quests, for which
`tips` says what a town lacks.
