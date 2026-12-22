# Mid-battle saves open again, beaten raiders leave the map (2026-12-22)

Two old bugs found while building the raid commander (branch `ymm3x2`). Sim only.

- **Saves made during a fight could refuse to open** ("bad body motion", "walking past the end of its path"). The loader called two
  normal moments broken: a charged blow held drawn back, and a path cleared under a walking pawn. Saves are written as before, so ones already
  made this way open too: 48 refused saves written by the old code all open, match the game they came from and play on.
- **Beaten raiders stood at the map edge for ever**, so the raid never ended. They run for one spot on the edge, and in a crowd the later
  ones stopped two or three cells short, which didn't count as gone. Both distances are now one number (`kGoalSlack`, `atMapEdge` in
  `Fighters.h`), also for thieves and escaping prisoners.

Tests: "Save: a save made at any moment of a battle..." and "Raids: a big raid that runs..."; both fail on the code before.
