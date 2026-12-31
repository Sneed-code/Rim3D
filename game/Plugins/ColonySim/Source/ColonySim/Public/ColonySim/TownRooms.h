#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

// Furnishes a house of a faction's town by rules (docs/design/faction-towns.md, "Inside the houses"): which things is the
// style's `furnish` list for its kind, where they go is decided here. Beds and shelves stand with their backs to a wall,
// tables and hearths out in the room, seats at them and facing them, lamps in corners. Whatever would cut a part of the
// room off from its doors is left out. The same house always gets the same room.

struct TownRoomAsk {
    std::string style;           // its name in TownStyles
    std::string kind;            // TownSiteKind's name
    std::string plot;            // decides, with the seed, how it is laid out
    uint64_t seed = 0;
    CellRect rect;               // its outer walls
    std::vector<CellPos> doors;  // in those walls
    int beds = 0;
    std::string purpose;         // what the building is for (TownPurposes def): its own list before its kind's
};

struct TownRoomPiece {
    std::string thing;  // a Things def
    CellPos cell;       // its lowest corner
    Rot4 rot = Rot4::North;
};

COLONY_API std::vector<TownRoomPiece> furnishTownRoom(const DefDatabase& defs, const TownRoomAsk& ask);

}  // namespace colony
