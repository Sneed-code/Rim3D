# Travel screen

Sending people over the world map: caravans, transport pods and shuttles, from the world map (`UWorldScreenSubsystem`).
Code: `UTravelPanelSubsystem` (Unreal), `TravelPlan.h/.cpp` (the sim's dry runs). Smoke test `screens`, sim tests
`Tests/TravelPlanTests.cpp`.

## The Travel part (right side of the world map)

- **Send people here** opens the trip window for the selected tile; greyed with the reason when the tile can't be
  visited. A settlement says whether it is an enemy, trades, or only lets visitors in.
- **Marked places**: quest sites. Whoever owns quests calls `UTravelPanelSubsystem::SetMarkedPlaces({Tile, Name})` with
  the whole list each time it changes. They show as amber diamonds with a name on the map.
- **On the road**: each caravan, pod flight and shuttle trip, where it is and the hours left, drawn on the map with its
  way. A caravan can Come home, Stop, Go on, or Go in once it waits at a tile with something to visit.
- **Places you have been**: maps with your people on them. Look shows that map, Bring them home opens the trip window
  there. While another map is shown, Back to the colony is on top.

## The trip window

One window with three ways to go. Click another tile to change where the trip goes.

| Tab | Who and what | Send |
|---|---|---|
| On foot | people and goods by whole stacks; load against what they can carry, hours, days of food | `CaravanCommand` Form |
| Transport pods | from the colony only: a loaded launcher group, its range drawn; people walk in, then Launch | `PodCommand` |
| Shuttle | call it to the people, then Take off once a colonist flies it | `AircraftCommand` |

Pack food takes about enough for there and back. Send is greyed with the reason; too little food only warns.

**The reasons come from the sim.** `TravelPlan` runs the same checks as the command and changes nothing, so a button that
is on is never refused. Commands for people on another map go through `USimSubsystem::Submit`, which wraps them.

## Not yet

Parts of a stack, animals, downed people and prisoners in a trip; pods from another map than the colony's.
