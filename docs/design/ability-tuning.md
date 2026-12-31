# The master menu: every number of every spell and move

sneed, 2026-12-29: "a master menu to edit all the variables with these spells / abilities ... so i can tweak it and its a matter of locking it in later".

- **In the game**: Settings, page "Spells, moves and weapons". Search, a slider and a box to type in for every number, the two switches for friends and buildings, Normal
  and Reset, Copy, Paste. A change holds at once. What was changed is coloured.
- **What is kept** (sneed 2026-12-31: a small file of its own): `Saved/AbilityTuning.txt` holds only the numbers that were changed, so a later change of our own
  numbers reaches everything untouched. It alone decides for every game started or loaded; missing or damaged, every number is the game's own. A save carries what
  was changed in it too (a replay needs that), but the game does not listen to it.
- **What is in it by itself**: every number of every Abilities, Talents, Powers and Rifts def, and of the Rules defs named in `Rules/AbilityTuning.json`. An
  ability without a `cooldown` still has one in the menu: it shows what the rule for all gives and becomes its own once changed.
- **A new spell** needs a name for each new number (`names` there; `"Def/number"` when the same word means something else for one def; `"whole": 1` for counts), and
  `check_defs.py` fails without it, or when spell code reads a Rules def that isn't listed. `AbilityMenuTests.cpp` fails when a number is in the menu but nobody
  reads it again after a change, when two on a page have one name, or when all at their lowest or highest break a game.
- A rule's numbers may be written `{"value", "min", "max", "name", "note", "unit"}`.
- **Locking in**: sneed presses Copy and pastes the text into the chat; `python3 tools/ability_defaults.py settings.txt` puts the numbers into the def files and
  touches nothing else. That is a number tweak and takes the fast lane.
- **For code** (spells; weapons below): read numbers through `TunedDefs` in a `readNumbers(const TunedDefs&)`, and call it in `Sim::tuneAbilities` (the scream, roots, meteor and psychic
  powers had been forgotten there until 2026-12-31). Don't keep a pointer to a def's numbers, don't put a number that matters into the code. Changes go through
  `AbilityTuningCommand`, so a replay has them.

On/off numbers (`"value": true`) are tick boxes; in the copied text they read 1 and 0. The timed parry (`Rules/ParryRules.json`, [parry.md](parry.md)) has its page like this; `Sim::tuneAbilities` hands its numbers to `MeleeSystem::setParryRule`.

## Weapons

sneed, 2026-12-31: "add a panel for combat too covering everything from swing speeds damage ammo shot rate etc". The same page, file, Reset, Copy and Paste; nothing new in
save games (they carry the changed numbers as they do for spells). A weapon's numbers count for whoever uses it.

- **What is in it** stands in `Rules/WeaponTuning.json` alone: `numbers` for every melee weapon, gun, grenade and what they fire, and for chosen numbers of `SoulsRules`,
  `MeleeRules` and `CombatRules`. A new weapon has its page by itself. A weapon with a number that is neither in `numbers` nor in `notShown` (with the reason) fails
  `check_defs.py`; one that nobody reads after a change fails `AbilityMenuTests.cpp`.
- **Numbers no def needs to hold**: `swingSpeed`, `reach`, `kick`, `spreadFactor`, `recoilRecoveryFactor` (`missing` says what a weapon without one is worth). Locking in adds them.
- **Swing speed** is one factor in `MeleeSystem::swingSpeed`, where skill counts too: wind-up, blow, recovery and clip all come from it, so they can't come apart
  (`WeaponMenuTests.cpp`). A weapon's `cooldownTime` only paces the plain swing, so it isn't shown.
- **How a change arrives**: `AbilityTuning::all()` is the whole def database with the changed defs in it (the rest shared). `Sim::tuneAbilities` hands it to `readNumbers` of
  combat, melee, fighters, explosives, turrets and artillery, which build their tables from it exactly as at the start. Code that needs a weapon's number asks those systems, or
  `sim.abilityTuning().all()`, never `sim.defs()`.
- **Still the game's own numbers**: ship guns (their pace and lead come from the gun they are like), and what is only drawn or heard (muzzle flash size, tracers, the first
  kick of the camera), so these can look a little off after a big change until it is locked in.
- **Locking in** divides by `data/tuning.json`'s multiplier, so the game reads what the menu said.
