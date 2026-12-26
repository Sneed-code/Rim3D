# Small motion everywhere: looks, plants, feet, shaken things (2026-12-23)

On top of `mks6fz-empire`. Four universal rules, all cosmetic, no save change:
`body-life.md` (heads look, duck at bangs, heavy breath, leaning, shivering), `plant-touch.md` (plants part round bodies and vehicles,
whip in blasts, trees shudder under the axe), `footfall.md` (dust, mud, snow, splashes), `thing-jolt.md` (hit things rock, ceiling
lamps swing, loose items hop and fall into place, generators smoke).

- **Never compiled in Unreal, never seen in the game.** Cloud: rules tested (`LivelyTests.cpp`), uecheck clean.
- **Art:** `foliage-materials` must run again (the plant materials gained `FolTouchCode`), and `plant-art`, `wet-look` after it.
- **Look at on the PC:** 80 people near the camera (frame time); a crowd running through tall grass; an aimed gun while the shooter
  leans (hands stay on it); a grenade in a furnished room; a tree being felled; head turns against thick collars and helmets.
- **Smokes:** load, melee, gunrange, motion, jump (the life layer sits on every pose), buildings, animals, sound.
- **Overlaps:** `PawnAnimInstance.cpp` with 638 (its settle layer goes between the upper slot and the hit layer; the life layer stays
  the root above both) and 650. Small edits in `BuildingSubsystem`, `BlastFxSubsystem`, `SoundSubsystem`.
- **Not done:** eyes moving on their own (no eye bones), machines trembling as they run, lamps' light swinging.
- **Cloud run 12-23:** 44 of 45 ctest entries pass; in `unit` (2,704 cases) one check failed, the stopwatch in "Terrain rules: dry plots"
  (dressing under 1600 ms). It fails now and then without this branch's code too (2 of 3 runs, against 0 of 3 with it), so it is the machine.
