# City pieces put together: shop rows, signs, clan village (2026-12-22)

sneed (2026-12-22) asked for the finished, parked branches to be fitted together. This is t9ytd6 (shop row buildings and
the Astra street), the two sign commits of 72cfxk (shop fronts, signs, graffiti) and llxo7d (the tropical clan village trial) in
one branch; each keeps its own note. The city generator (gklgn0), which 72cfxk was built on, is left out on purpose: it is still
being worked on. **No PR until the coordinator says the PC line is clear.**

`shoprow::HitPoints` is now `PieceHp`: the Unreal checker confused it with the sim's own `HitPoints`. Nothing here is drawn in the
game yet: generators, data, tests and tools only.
