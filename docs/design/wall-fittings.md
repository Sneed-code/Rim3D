# Wall fittings: coolers and vents (sneed, 2026-12-15)

> "coolers need a re-do ... they take up the whole wall at the moment it should work like a window. if its destroyed it
> just leaves a hole in the wall that needs a construction / repair. vents - likewise except they are higher up ...
> I want the cooler to look like a typical ac unit like a ... split system ... connected to an external compressor ...
> thats ground level (and takes up a tile!)."

## In the sim

- The cooler and the vent still replace one wall cell (RimWorld's `canPlaceOverWall`) and are Impassable and hold the
  roof, so rooms stay rooms.
- `building.holeWhenBroken`: damage that takes such a building to 0 hit points does not destroy it
  (`Things::holeInstead`, called by every damage path before it destroys a building: shots and blows, blasts, fire,
  roof collapse, tantrums). At 0 hit points it is **a hole** (`Things::holed`): it still blocks walking and holds the
  roof; it does nothing (power `running` false, draws nothing, the cooler pushes no heat) and lets air through like an
  open vent (`TemperatureSystem` uses the vent's conductance for it). The ordinary Repair work giver mends it; any hit
  points back close the hole. Nothing is saved for it: the hit points are.
- `building.companion` (the cooler: `CoolerCompressor`): the cooler's plan places the companion's plan on the cell behind
  it (`companionCellOf`, the hot side), `whyNotBlueprint` refuses the cooler when that cell can't take it, and
  cancelling or deconstructing the cooler does the same to it (`Construction::companionOf`). The cooler only works while
  a finished, whole companion stands there (`TemperatureSystem::companionWorks`). The outdoor unit is PassThroughOnly, so
  the hot side stays open air. Its def has no designation category (not on the build menu, left out of saved
  blueprints); it has `building.holeWhenBroken` too, so a broken one waits for repair. The snapshot shows it Powered
  while its cooler runs (its fan turns) and a hole as Unpowered.
- Ours: the outdoor unit's 300 work and 100 hit points (RimWorld's cooler is one block; its costs stay on the cooler).

## In Unreal (`UBuildingSubsystem`)

- `visual.wallFitting`: the wall beside it (the first finished linked wall along its line, else any side, else granite
  blocks) is drawn through the cell with an opening, `GetLook` window 3: from 2/3 of the wall's height to 15 cm under its
  top (2.00 to 2.85 m on a 3 m wall), framed like a window, no glass. The fitting's model fills the opening. A hole draws
  only that wall.
- Arrows (`UOrdersSubsystem::DrawCoolerArrows`): blue on the cold side's cell, red on the outdoor unit's cell, on the
  ghost while placing a cooler and on every selected cooler.
- `visual.cableArt` (the power conduit): `arm` is drawn once per side the cable joins (turned 0/90/180/270), `hub` in the
  middle; without both models the plain runs are drawn.

## Models (Neon high, `tools/neon_assets/`)

CoolerSplit (indoor unit + sleeve + line set down the hot face, part `Louvre`: clips Running, Close), CoolerCompressor
(part `Fan`: Running, SpinDown), VentGrille (sleeve and two louvred grilles), PowerConduit (`Body` = junction hub, `Arm` =
half-metre ribbed run), and new Piano and PokerTable models (PianoNeon, PokerTableNeon briefs, copied over the Codex
GLBs; the old ones are in Rim3D_Codex\_replaced_7gbsjl). All keep the brief's origin (`keepOrigin`, `turn` none) except
the piano and poker table.

## Thin walls and wall kits (2026-12-19, after #635)

Stone and wood walls are now 25 cm thick and drawn from photoreal kits (`wall-kits.md`). A cooler or vent beside a kit
wall is laid by the kit as that wall with an opening (sill 2/3 up, lintel 15 cm under the top, half width 0.4 m), so the
blocks run on through it; with no kit, the old box wall with the opening is drawn. The Neon models were made for a 50 cm
wall: their prep entries carry `"wallSqueeze": {"from": 0.25, "to": 0.125}`, which fits what is inside the wall to the
new thickness and moves what stands out on each face (indoor unit, line set, grille lips) in to the new faces.
