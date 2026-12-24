# Wildlife that lives by itself

sneed 2026-12-24 ("do them all"). Wild animals used to come out of nowhere and could never be used up. Now the country
round the colony holds a real number of each kind. They breed, are hunted, move about, and can be wiped out. All of it
is ours; RimWorld has nothing like it. Land animals only: fish belong to the fishing system.

Code: `Wildlife.h/.cpp` (the numbers), `AnimalRange.cpp` (what herds do on the map), `Plants::sprout` (plants grow back).
Numbers: `Rules/WildlifeRules.json`, and the later keys of `Rules/AnimalRules.json`.

## The country, in numbers

- `WildlifeSystem` keeps heads of each kind for the colony's world tile and two rings of tiles round it. Nobody sees
  those animals, so they are only numbers. One tile stands for 4 km2 (`rangeArea`); a 1 km map holds a quarter of that.
- What nature has on a tile comes from the biome's animal list and density, as before.
- Once a day: plant eaters breed towards what the land feeds, predators among them take their share, predators breed by
  how much meat there is, and each kind drifts to neighbouring tiles that have fewer. Fewer than `fewest` heads don't
  find each other and have no young (rare kinds need less).
- Seasons: more young in spring. Herd kinds leave tiles below freezing by half, and in the tropics they gather on tiles
  with a river or a shore in the dry season and spread out in the wet one.
- Heads are whole thousandths, worked out with + - * / and sqrt only, so every platform gets the same.

**The animals on the map are part of the tile's heads.** Once an hour `AnimalSystem` counts them. One that died or was
tamed is gone from the tile. One that walks off, walks in or is born moves nothing (`moved`). A visited tile's map uses
the same country (`setOwner`) and is made with fewer herds if the colony has hunted there (`thinToWildlife`).

Levels, against what is natural: gone < 2 %, nearly gone < 15 %, few left < 50 %, steady, plenty > 130 %.
Letters (`EventType::WildlifeNews`, at most one a day): few left, nearly gone, gone, back, herds coming, herds going,
and "in the crops". The Wildlife tab lists every kind with its level, whether it grows or falls, how many are on the
map and about how many live round here.

## On the map

- **Coming and going.** A herd stays about `stayDays` (9) on a 1 km map, less on a smaller one, then walks off as a
  whole. New ones come in where it is quiet. Both chances lean towards the map's share of the heads, so the map fills
  slowly after a hunt and only if there are any left out there. The old top-up from nowhere is off.
- **Long walks** (`AnimalMode::Trek`, `Animal::trek` says why): in legs of 26 m, round obstacles. To leave, to other
  ground, to better grazing, to water up to 220 m off, to a field, or on the trail of prey.
- **Young** are born to grown females in the herd (`bornOnMap` of the births due); they are heads of the tile already.
- **Unrest**: each 16 m square remembers people, shots and blasts (0 to 1000), and fades over hours, slowly where there
  are buildings. Shy kinds stay out of squares over 250, bold ones over 750, and herds walk off to calmer ground.
- **Crops**: hungry plant eaters smell a ripening food crop from 90 m and come when nobody is about it, after day 6, for
  at most 14 plants a day. Fences and walls stop them.
- **Carcasses**: predators and hungry pigs and the like go to a dead wild animal within 60 m, unless a hunter wants it.
  A predator eats what it can hold; the rest stays, gives the butcher less meat, and is gone after 3 days if mostly eaten.
- **Fish-eaters** (`race.fisher`, the alligator) feed at the bank through `AnimalSystem::setFishing(take)`, out of
  the same stock people fish from (`Sim::wireWaters`, `FishingSystem::take`), and leave the last tenth alone.

## Plants grow back

Grass lived about a week and nothing replaced it, so every map went bald and herds would have starved. See
[plants.md](plants.md) "Growing back".

