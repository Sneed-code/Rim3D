# The skyhull flies (branch claude/project-thread-ttf5kw), 2026-12-22

Cloud work; no PR until the coordinator says the line is clear. Built on the graves branch (claude/project-thread-nwsebb), so
that lands first. Design: `docs/design/skyhull.md`.

**What it does:** a base on lift deck with an engine, console, thrusters and chemfuel flies to another world tile with its
rooms, people, items, stores, crops and aircraft, and lands on a spot the player picks. Saving works at every moment of the
flight. A closed hook, `Sim::openSkyhullWayOut()`, waits for the story's ending. Exotic traders now sell lift cores, panels and
voidstone, because nothing gave lift cores.

**Unreal side (never compiled, `uecheck.py` passes):** `SkyhullSubsystem` (panel, flight window, stand-in, effects), "Fly here"
on the world map, `HoldJet`/`HoldDownwash` in the shuttle code, smoke test `skyhull`.

**To do on the PC:** compile; run `skyhull`, `aircraft`, `shuttletrip`, `othermap`; look at one take-off and one landing for
pops, and at the frame time when a big hull vanishes from the building drawing or the view changes maps.

**Merging:** the travel screens branch (6ul6be) and the planet branch (5jsgwm) also change `WorldScreenSubsystem.cpp`; the
dead-ends branch (eetunu) changes trader stock and its source check can drop the lift parts from its exceptions.
