# God mode

sneed, 2026-12-14: "add a option in menu that enables god mode. god mode allows me to build anything, instantly, with all
teches unlocked and visible. thats how i will test stuff. it also gives my main pawn every weapon in the game (if i got
room for it) turning it off reverts to whatever tech i had and removes the added weapons. ... instant make anything
crafted ... with a dev button next to it that says make instantly. ... if its build ie a car i see it just build over 5 sec
(with no pawns)."

A testing switch, ours (RimWorld's dev mode has god mode, but not this set of rules).

## Turning it on and off

F10 (the game menu) has **God mode: on / off**, and Developer options has the same switch. It sends
`GodModeCommand` (`On` / `Off`); the sim keeps `GodModeState` (Sim.h) and saves it in the `godMode` section.

**On**:
- **Every research project is done.** The colony's own research (current project, finished list, progress) is kept in
  `GodModeState`, so every building, floor and recipe is unlocked and shows in the build menu and the bill lists.
- **The main pawn gets every weapon**: one of every gun and melee weapon a person can hold (`isGun` or
  `isMeleeWeapon`, not `mechOnly`), lightest first, into its bag while they fit under its carry capacity (heavier ones
  that don't fit are skipped). Each carries `GodGift` and is listed in `GodModeState::gifts`. The main pawn is the one the
  player steers, else the protagonist.
- **Plans build themselves** (`Sim::stepGodMode`, after the jobs each step): every blueprint or frame becomes a frame
  with all its materials at once and gains `workTotal / 150` work a step, so it is finished in **150 steps, 5 real
  seconds at 1x**, with no builders and no materials used. Unreal draws a frame growing with its progress, so you see it
  go up. The ground under it is dug flat first. Plans that wait for something (support under an upper floor, an old floor
  to come up, the storey under a stacked wall) wait as they would for builders; a wall under a door's plan comes down at
  once. A plan that can't stand when it is done gives nothing back.
- **Crops are full grown at once** (sneed 2026-12-25; before, sown crops took 5 seconds): every growing zone cell, planters
  included, holds the zone's crop ripe, sown or not. Changing the crop swaps the plants, a harvested cell fills again, and
  wild plants or trees in the zone go. Season, temperature, light, power and poor soil are ignored and frost kills nothing;
  tree crops still need open sky and a gap between them. At most 1,000 cells a step, so a huge zone fills over a moment.
  Cells on fire or under a building's plan are left alone.
- **Make instantly** on every bill (and beside Add bill) in a work building's bills panel: `GodModeCommand` `Make`
  puts one run of the recipe's products beside the bench at once, made of a common stuff it takes (steel, cloth, wood)
  with the quality of a level 20 crafter, using nothing up and leaving the bill as it was. Recipes with no products
  (butchering, cremating, smelting) aren't offered.
- **Vehicles**: Developer options lists every vehicle and flying machine (`aircraft` defs); a click parks one beside
  you (`AircraftCommand` Spawn). Vehicles have no blueprint or recipe yet, so this is how to get one.

**Off**: the research is exactly as it was before (projects finished while it was on are undone), and every weapon god
mode gave that still exists is taken away, wherever it is (bag, hands, belt, ground). Buildings built, things made
and crops grown stay.

## Any weapon, with ammo

F10, Developer options, **Any weapon, with ammo** (sneed 2026-12-29), god mode on or not: every gun, launcher, hand weapon and grenade
a person can hold, with a search box. A click puts it in the hands of whoever you control (else the main pawn), loaded; a launcher
brings a crate of its ammo when the bag has room; grenades go on the belt. What was held before goes in the bag, or is gone if it
came from here too, so nothing piles up. `GodModeAction::Arm`, `ColonyHudDevWeapons.cpp`; the weapons are `GodGift`s, so switching
god mode on and off again takes them away. A new weapon is in the list by itself. Test: `Tests/DevFightTests.cpp`.

The switches "Can't be hurt" and "Nobody turns hostile" and instant travel, on the same menu page: [dev-travel.md](dev-travel.md).

Test: `Tests/GodModeTests.cpp`.
