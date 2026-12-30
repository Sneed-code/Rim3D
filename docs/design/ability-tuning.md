# The master menu: every number of every spell and move

sneed, 2026-12-29: "a master menu to edit all the variables with these spells / abilities ... so i can tweak it and its a matter of locking it in later".

- **In the game**: Settings, page "Spells and moves". Search, a slider for every number, the two switches for friends and buildings, Reset, Copy, Paste. A change
  holds at once and is kept in `Saved/AbilityTuning.txt` for every game; a saved game holds only what differs from the usual.
- **Every number of every Abilities and Talents def is there by itself**, and of the Rules defs named in `Rules/AbilityTuning.json` (names, steps, limits,
  `"whole": 1` for counts). A new spell needs nothing. A rule's numbers may be written `{"value", "min", "max", "name", "note", "unit"}`.
- **Locking in**: sneed presses Copy and pastes the text into the chat; `python3 tools/ability_defaults.py settings.txt` puts the numbers into the def files and
  touches nothing else. That is a number tweak and takes the fast lane.
- **For code**: read numbers through `TunedDefs` in a `readNumbers(const TunedDefs&)`, which the sim calls again after every change. Don't keep a pointer to a def's
  numbers. Changes go through `AbilityTuningCommand`, so a replay has them.

On/off numbers (`"value": true`) are tick boxes; in the copied text they read 1 and 0. The timed parry (`Rules/ParryRules.json`, [parry.md](parry.md)) has its page like this; `Sim::tuneAbilities` hands its numbers to `MeleeSystem::setParryRule`.
