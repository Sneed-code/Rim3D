# fznncp-storeys: tall walls whose lowest part goes (12-25)

- **Saves that would not open.** In a wall of two or three storeys, a lowest wall that was shot away, taken down or
  replaced by a door left the upper storeys hanging in the air, and every save made after that was refused ("the save
  has a building that no longer fits on the map: Wall ... level 1"). In main since tall walls came (#629).
- Now the storeys over a gone wall come down with it, and a door in the lowest storey holds up the rest, also when loading:
  saves refused only because of such a door open again.
- A save already broken this way opens again, without the pieces that hung in the air (it only has to be from the same land).
- The refusal of a save from before a change to the land is said in plain words.
- Tests: `TallWallTests` "a save made with storeys already hanging in the air opens...", "the storeys over a wall that is shot away come down...". Sim only, nothing in `game/Source`.
- **A steam geyser gone for good.** After a geothermal generator or its plan goes, the geyser comes back within a minute. A game
  saved in that minute lost it for ever on loading. The vents are now saved (new section `vents`; older saves load as before).
  Test: `RoofAreaTests` "Steam geysers: about five on a standard map...".
