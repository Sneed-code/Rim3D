# The master menu: every number of every spell and move

sneed, 2026-12-29: "a master menu to edit all the variables with these spells / abilities ... so i can tweak it and its a matter of locking it in later".

- **In the game**: Settings, page "Spells and moves". Search, a slider and a box to type in for every number, the two switches for friends and buildings, Normal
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
- **For code**: read numbers through `TunedDefs` in a `readNumbers(const TunedDefs&)`, and call it in `Sim::tuneAbilities` (the scream, roots, meteor and psychic
  powers had been forgotten there until 2026-12-31). Don't keep a pointer to a def's numbers, don't put a number that matters into the code. Changes go through
  `AbilityTuningCommand`, so a replay has them.

On/off numbers (`"value": true`) are tick boxes; in the copied text they read 1 and 0. The timed parry (`Rules/ParryRules.json`, [parry.md](parry.md)) and hitstop (`Rules/HitStopRules.json`, [hitstop.md](hitstop.md)) have their pages like this; `Sim::tuneAbilities` hands its numbers to `MeleeSystem::setParryRule`.
