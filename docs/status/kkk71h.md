# Missing game icons (branch kkk71h, 2026-12-26)

On top of 4h55sp (all spells). sneed asked for icons for the new spells, races and items, made with ChatGPT in the browser.

- New painted icons in `assets/ui/icons`: 116 Build menu pieces (furniture, ship, oil and pipes, poles, pools, fishing, 47 street things), 67 items
  (primers, serums, cores, starship parts, 22 fish, gliders ...), 36 talents, 4 abilities, 21 factions, 16 races, fishing and concubine work, the fishing zone, Set upright.
- Talents and abilities no longer borrow item icons: only the `icon` fields in `Talents.json` and `Abilities.json` changed.
- The companions screen shows each race's portrait beside its button (`ColonyHudNewGame.cpp`, a few lines). Not compiled in Unreal.
- Icons for things of other branches (street things in the Build menu, shipyard, fish, races' factions) wait unused until those branches are in; nothing fails without them.
- Left as they were: weapons, Concord armour, shields, turrets and explosive traps, which show their own model.
- Prompts and names: `assets/ui/icons/sheets.json`. How they were finished: `docs/design/ui-layout.md`, "Icons".
- On the PC: nothing to build but the C++; no art step.
- `item_fireball`, `item_thunderbolt` and `item_coneofcold` are no longer used by the defs; kept so older branches still find theirs.
- Checked: check_defs, uecheck. No sim code changed, so the C++ tests were not run again.
