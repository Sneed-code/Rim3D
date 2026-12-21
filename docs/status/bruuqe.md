# Danger-aware paths (2026-12-21)

sneed asked (2026-12-21, "do the other cloud work too") for the long-open follow-up from the 30 v 30 battle: fighters
walked straight across open ground under fire. Now a gunman's walk to its spot goes round the ground its enemies' guns
cover, by a covered way when one is near. Sim only (no Unreal, no data defs, no art steps). Detail:
[docs/design/danger-paths.md](../design/danger-paths.md).

- New `DangerMaps` (one shared coarse map per side, 4 m blocks, rebuilt every 60 steps from the enemy guns and turrets
  the side's fighters know of), RimWorld's avoid-grid numbers (45 a gun, 8 ticks a point). Tuning key
  `dangerPathCost` (default 1, 0 = off).
- `Pathfinder::request` takes an optional side to avoid; cell cost adds the danger. Fighters pass it through
  `FighterSystem::avoidFor` (gunmen only; melee charges run straight).
- Saves: new section `danger` 1, `paths` 2 (each request's `avoid`). Both in the state hash.
- Cost in the cloud: 200 guns rebuild in 1.3 ms every 2 s; a 100 m path into covered ground costs about 3,800 path
  work instead of 230.

**Built beside the RTS squad layer thread (branch for `AQVtqD`): this branch only touches the two path requests in
`walkToSpot` and its repath in `Fighters.cpp`, plus new files. Squad moves can pass `fighters.avoidFor(pawn)` to
`pathfinder.request` once both are in.** No PR until the coordinator says the PC test line is clear.
