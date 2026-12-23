# Falls

One rule for every fall: stepping off an edge (`parkour.md`) and being flung or dropped through the air (`thrown-bodies.md`).
sneed, 2026-12-23: a very high fall kills, unless you land in water.

- Up to 5 m: landed on the feet or rolled off, no hurt.
- From 5 m: 6 blunt damage, and 3 more for every metre over it, then flat on the ground for a while.
- From 25 m: nobody lives (`FallRules.deadlyM`).
- Water at least 1.4 m deep takes the whole fall, from any height.
- A body flung by a beast, a vehicle or a flyer can't land on its feet: it keeps its own, harsher sums (`ThrowRules`), but the
  deadly height and the water are the same.
- Extra safe metres (a talent) move both the safe and the deadly height: `FallRule::setSpare`.

Code: `Falls.h`. `hard(pawn, metres)` says whether a fall ends in a hard landing. Tests: `FallsTests.cpp`.
