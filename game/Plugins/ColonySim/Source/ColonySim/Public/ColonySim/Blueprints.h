#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Grid.h"

#include <string>
#include <vector>

namespace colony {

class DefDatabase;
class Sim;
struct Snapshot;

// Saved blueprints (sneed 2026-12-05, docs/design/blueprints.md): a copy of a piece of the colony's buildings (walls,
// doors, furniture, floors, windows; built ones and plans alike) that the player keeps in a file of its own, outside
// the save games, and pastes into any game as plans. Nothing here is game state: a blueprint is captured from the
// snapshot and pasted as ordinary PlaceBlueprintCommands, which the sim checks as if the player had planned each one.

// One building, floor or window of a blueprint. `x`, `y` is where its footprint starts (the corner with the lowest x
// and y), counted from the blueprint's own lowest corner; `rot` the way it faces. A floor's `def` is its Terrain def
// (PlaceBlueprintCommand lays a floor plan for one); a window is the WindowTool build tool on a wall's cell.
struct BlueprintPart {
    std::string def;
    std::string stuff;  // empty: no stuff, or (a laid floor) not known; the paste then picks one
    int x = 0;
    int y = 0;
    Rot4 rot = Rot4::North;
    int sizeX = 1;  // footprint as placed (rotation applied), for the ghost and turning
    int sizeY = 1;
    bool floor = false;
    int level = 0;  // levels above the paste's own (format 2; the pre-made blueprints, multi-storey)
};

// Ground a pre-made building is raised on (docs/design/preset-buildings.md "The plinth"): these cells are filled or dug to
// `lift` metres over the lie of the land under the whole of it.
struct BlueprintGround {
    int x = 0;
    int y = 0;
    int sizeX = 1;
    int sizeY = 1;
    float lift = 0.0f;
};

// A storage zone that comes with it (the warehouse's floor).
struct BlueprintZone {
    std::string kind;  // "Stockpile"
    int x = 0;
    int y = 0;
    int sizeX = 1;
    int sizeY = 1;
};

struct SavedBlueprint {
    std::string name;
    int sizeX = 0;  // the box round every part, cells
    int sizeY = 0;
    std::vector<BlueprintPart> parts;  // buildings first, then floors, then windows (the paste order)
    // A pre-made blueprint that comes with a research project (the star port: flying machines): offered once it is done.
    std::string research;
    std::vector<BlueprintGround> ground;  // in the order it is planned: where two meet, the first keeps the edge
    std::vector<BlueprintZone> zones;
    // Where the box's lowest corner was on the map it was captured from (not written to the file).
    int capturedX = 0;
    int capturedY = 0;
};

// Everything the colony could build that stands in `area` (its footprint's middle inside it): finished buildings of
// the player's and plans and frames (a def with a designationCategory, so no ruins, mounds or rock), floor plans, laid
// floors and windows in walls. Living things and items are left out. The box is trimmed to the parts; an empty
// blueprint (no parts) means nothing buildable was there.
COLONY_API SavedBlueprint captureBlueprint(const Snapshot& snapshot, const DefDatabase& defs, const CellRect& area);

// The blueprint turned `quarterTurns` times clockwise seen from above (North, the +y way, to East, +x), its box
// starting at the same corner. Parts face the turned way; the sim turns doors to their walls anyway.
COLONY_API SavedBlueprint turnBlueprint(const SavedBlueprint& blueprint, int quarterTurns);

// The plans to paste the blueprint with its lowest corner at `corner` (level from it), in the parts' order.
COLONY_API std::vector<PlaceBlueprintCommand> blueprintCommands(const SavedBlueprint& blueprint, CellPos corner);

// The earthworks to order before those plans, and the zones to make after them; nothing for a blueprint without. Not for a
// blueprint placed again over a building that stands: its ground is done.
COLONY_API std::vector<LevelEarthCommand> blueprintGroundCommands(const Sim& sim, const SavedBlueprint& blueprint, CellPos corner);
COLONY_API std::vector<CreateStockpileCommand> blueprintZoneCommands(const SavedBlueprint& blueprint, CellPos corner);

// Placing a blueprint again over the same building brings back what it lost (sneed 2026-12-25: the pieces of pre-made
// buildings are only in Blueprints). True when this part stands or is planned already with the box's lowest corner at
// `corner`: the paste leaves it out.
COLONY_API bool blueprintPartStands(const Sim& sim, const BlueprintPart& part, CellPos corner);
// The corner that fits this blueprint over the same building, if one stands (whole or damaged) within `reach` cells of
// `corner`: at least two fifths of its ground-level buildings (and four) stand there, more
// than two of the same kind built wall to wall share. Else `corner` itself.
COLONY_API CellPos blueprintSnap(const Sim& sim, const SavedBlueprint& blueprint, CellPos corner, int reach = 4);

// The file format: a small JSON object ("format": "rim3d-blueprint", version 1). Reading checks every field and fails
// with `error` in plain words, leaving `out` as it was.
COLONY_API std::string blueprintToJson(const SavedBlueprint& blueprint);
COLONY_API bool blueprintFromJson(const std::string& text, SavedBlueprint& out, std::string& error);

// A name made safe as a file name (letters, digits, spaces, - and _ kept, the rest dropped; at most 40 characters;
// "Blueprint" if nothing is left).
COLONY_API std::string blueprintFileStem(const std::string& name);

}  // namespace colony
