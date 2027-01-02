# The garrison of Thalassa

Asked by sneed 2026-12-29: its rooms open, its guards real people with posts, shifts and reactions. Code: `CityLife.cpp` (who is where, what they do), `CityVenueBarracks.cpp` (rooms, places);
models `tools/citygen/district/barracks_kit.py`; numbers `data/defs/Rules/CityLifeRules.json`.

## The rooms

Ground floor of the barracks, all joined, three doors to the yard: guard room with the duty desk, two cells, command room with the map table, captain's office (middle); mess with galley and a corner to sit in
(left); bunk room with lockers (right). The armoury and vehicle bays are open to the yard as before. Upper floors are closed.

## The guards

27 people, in three watches of eight hours (`watches`). Guard g belongs to watch g % 3 and has slot g / 3.

- **On duty** slot s stands at the s-th place with action `post`: two at the gate, duty desk, map table, armoury counter, captain, door. Who is left walks the round (`patrol`, in order; two at opposite ends).
- **Off duty**: a meal, two hours of drill (dummies, push-ups), three of their own, a meal, one more; then eight in bed.
- A fallen guard is missing. A new one comes after `recruitHours`, out of sight.

A new place: `who("post", ...)` in `CityVenueBarracks.cpp`. Each list needs at least as many places as a watch has people.

## What they react to

- **Strangers in closed rooms** (`Output::guarded`: command room, captain's office, cell block, armoury): the nearest guard who is awake walks up and tells them to go. Still there after `trespassSeconds`:
  the faction's goodwill falls, at most once an hour. Allies may go where they like.
- **Enemies** (raiders, monsters, wild attackers; not the player) within `alarmM` of the garrison: everybody takes up arms, also from bed. In the streets a guard joins in within `streetM`. They count as the player's
  side for as long. After `quietSeconds` without an enemy they go back to what they were doing.
- **The player attacks somebody**: the trade system's rule as in every town (`TradeSystem::defend`).

All of it is saved (section `cityLife`).
