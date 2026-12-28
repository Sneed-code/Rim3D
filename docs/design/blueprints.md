# Saved blueprints

sneed, 2026-12-05. The bottom bar's **Blueprint** tab (after Storage) keeps copies of pieces of the colony, such as a
room, a wall line with its doors or a furnished bedroom, and pastes them as plans in any game.

## Using it

- **Set blueprint**: drag over the ground. Everything the colony could build that stands there is picked: finished
  walls, doors, furniture and machines of the colony, plans and frames, floor plans and laid floors, and windows in
  walls. People, animals, items, plants, ruins and rock are never picked. The picked things are outlined; a new drag
  replaces the pick. **Enter** (or Save) keeps it and asks for a name.
- The blueprint is saved as a file in `game/Saved/Blueprints/<name>.json`, outside the save games, so every game
  (new or loaded) has it. A name already taken gets a number.
- The tab's box (bottom left) shows up to 25 saved blueprints as buttons, newest first. Picking one carries its ghost
  on the cursor: green where a part can go, red where it can't. **R** turns it a quarter turn. A click plans it with
  its middle on the cursor; parts that can't go there are skipped. Right click or Esc stops. Right click a saved
  button twice to delete its file.
- The pasted plans are ordinary plans (`PlaceBlueprintCommand`), checked by the sim as if planned by hand: research,
  rock, water, other buildings. Materials are the ones saved (a laid floor, which doesn't remember its material,
  takes wood, else the first that fits).

## Pre-made blueprints

sneed 2026-12-13: "the blueprints UI will have pre-made structures". Files in `data/blueprints/*.json` (same format) are
listed first under **Pre-made** (read only, never deleted); the player's own follow under **Saved**. The first is the
vehicle workshop (`vehicle-workshop.md`). Format 2 adds `level` to a part (levels above the paste's own): pasting plans
every level at once, and the sim keeps upstairs plans whose floor is only planned until it is built
(`Construction::deferredPlans`). The ghost shows the ground level's parts and the whole box.

**Bringing back lost pieces** (sneed 2026-12-25): the pieces of pre-made buildings are in no other menu, so a pre-made
blueprint held within four cells of one of its kind that stands locks onto it (`blueprintSnap`: at least two fifths of its
ground-level buildings are there), and the paste plans only what neither stands nor is planned (`blueprintPartStands`). The
ghost marks only those. Saved blueprints never lock on (a row of walls may go beside the first), but skip what stands too.

## Code

- Sim (plain C++, tested): `ColonySim/Blueprints.h` - `captureBlueprint` (from the snapshot), `turnBlueprint`,
  `blueprintCommands`, `blueprintToJson` / `blueprintFromJson` (format `rim3d-blueprint`, version 1),
  `blueprintFileStem`. Tests: `Tests/BlueprintTests.cpp`.
- Unreal: `UBlueprintSubsystem` (the box, naming, files, ghost, paste); `UOrdersSubsystem` tools `BlueprintArea`
  (the drag) and `BlueprintPaste` (the click, R). Smoke test `orders_world` phase `ow_blueprint`.

## Hotkeys and selection (same request)

- A selected thing's order keys (Cancel C, Deconstruct X, Repair R or a colonist's Draft R, Move M) win over the Build
  menu's tile letters and the ghost's turn when they clash (`UOrdersSubsystem::SelectionClaimsKey`). The Build strip's
  Turn (R) button still turns the ghost.
- A tool's click or drag (zones, building, orders, blueprints) never changes what is selected, pawns included.
