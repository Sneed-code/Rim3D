#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class Map;

// Furnishes a house of a faction's town by rules (docs/design/faction-towns.md, "Inside the houses"): which things is the
// style's `furnish` list for its kind, where they go is decided here. Beds and shelves stand with their backs to a wall,
// tables and hearths out in the room, seats at them and facing them, lamps in corners. Whatever would cut a part of the
// room off from its doors is left out. The same house always gets the same room.
//
// A house of several storeys (`storeys`) gets stairs from the style's `stairs` list, the first kind that fits: along a wall,
// their foot and their head free, every part of both floors still to be reached. Beds go upstairs, and what else stands
// there is the purpose's `upstairs` list, one for each storey (the last one again for any more).

struct TownRoomAsk {
    std::string style;           // its name in TownStyles
    std::string kind;            // TownSiteKind's name
    std::string plot;            // decides, with the seed, how it is laid out
    uint64_t seed = 0;
    CellRect rect;               // its outer walls
    std::vector<CellPos> doors;  // in those walls
    int beds = 0;
    std::string purpose;         // what the building is for (TownPurposes def): its own list before its kind's
    int storeys = 1;             // how many floors it has (townStoreysOf)
};

struct TownRoomPiece {
    std::string thing;  // a Things def
    CellPos cell;       // its lowest corner; its level is the storey, 0 for the ground floor
    Rot4 rot = Rot4::North;
    bool stairs = false;  // leads to the storey above: no floor over its cells
};

COLONY_API std::vector<TownRoomPiece> furnishTownRoom(const DefDatabase& defs, const TownRoomAsk& ask);

// How many floors a house of this purpose has in a style (its JSON from townStyleJson): 1 to Construction::kWallStoreys.
COLONY_API int townStoreysOf(const std::string& styleJson, const std::string& purpose);

// The highest level there is a floor on inside a house with these outer walls: the rect's own for a house of one floor.
COLONY_API int townTopLevel(const Map& map, const CellRect& house);
// Whether a cell lies in a rect or on a storey over it.
COLONY_API bool townOver(const CellRect& rect, CellPos c);

}  // namespace colony
