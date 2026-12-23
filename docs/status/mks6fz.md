# Two save faults: the trader who left, and turning to aim (2026-12-22)

Found while packing the finished branches (`SaveAuditTests`, soak). Sim only, no save version change.

- **A save that refused to load:** when a visiting trader walked off the map, the visit still named them for up to 15 seconds.
  A save made in that time was refused ("the save has a trader that isn't there"). They are now forgotten at once
  (`TradeSystem`), with a check in `TradeTests`. **A save already made in those seconds loads again too**: the loader drops the name.
- **A loaded fight that went differently:** pawns turned to face their target one by one, in the order they are kept in memory, and
  the point aimed at turns with the target; a loaded game keeps another order. They now all turn together (`CombatSystem`).
