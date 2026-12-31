#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Grid.h"
#include "ColonySim/SiteDress.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class Sim;
struct Town;

// How a faction's town looks (docs/design/faction-towns.md): wall faces, corners, doors, roofs, what hangs on walls and
// stands at their feet, the town wall and its gate, all laid by the rules of its style (TownStyles def, `dress`). Only
// looks, like dressSite: nothing in the sim reads it, it is not saved, and it depends on the town's seed and on what
// stands there now. A wall that falls takes its face with it, a roof that falls in takes its thatch.
// Pieces are one metre wide. A wall piece has the wall's outer face at y = 0 and stands out towards -Y; roof pieces have
// their lower, outer edge in the middle at the origin and rise towards +Y.

struct TownDressHouse {
    std::string id;    // its plot: decides, with the seed, which look it has
    std::string kind;  // TownSiteKind's name
    CellRect rect;     // its outer walls
    char facing = 'S';
    std::string purpose;  // what it is for (TownPurposes def); empty for a style's own
};

struct TownDressPlan {
    std::string style;
    uint64_t seed = 0;
    std::vector<TownDressHouse> houses;
    CellRect wall;             // the town wall's rectangle; no size: none
    CellRect gate;             // the opening in it
    std::vector<CellRect> landings;  // where flyers come down in a town in the air
};

enum class TownGround : uint8_t {
    None,    // something stands or grows here
    Bare,    // the land itself
    Lane,
    Square,
};

struct TownDressSight {
    std::function<bool(int x, int y)> wall;    // a wall stands in this cell
    std::function<bool(int x, int y)> door;    // a door does
    std::function<bool(int x, int y)> roofed;  // a roof lies over this cell
    // What lies on the ground here where nothing stands; without it no litter, path edges or paving patterns are laid.
    std::function<TownGround(int x, int y)> ground;
    // The storeys above the first (`storey` from 1). Without `wallUp` they are taken to stand as the plan has them, over what
    // stands on the ground, and nothing of their insides is laid.
    std::function<bool(int x, int y, int storey)> wallUp;
    std::function<bool(int x, int y, int storey)> roofedUp;
    std::function<bool(int x, int y, int storey)> floorUp;
    std::function<int(int x, int y, int storey)> stairsUp;  // stairs come up through this cell: 1 + their Rot4, 0 for none
};

constexpr float kTownWallTop = 3.0f;  // metres: where walls end and roofs start (Map::kLevelHeightM); as much more for each storey

COLONY_API std::vector<SiteDressPiece> dressTown(const DefDatabase& defs, const TownDressPlan& plan, const TownDressSight& sight);
// A town on a map as it stands now.
COLONY_API std::vector<SiteDressPiece> dressTown(const Sim& sim, const Town& town);

// How far outside its wall a town's ground is dressed, in cells.
constexpr int kTownDressOutside = 7;

// The def of a house's doors (`dress.leaf`): "Door" when the style has none of its own.
COLONY_API std::string townDoorOf(const std::string& styleJson, const std::string& kind, const std::string& purpose = {});

// Which wall def a house of this style has: the planner builds it, the face that goes on it is the same pick.
COLONY_API std::string townWallOf(const std::string& styleJson, const std::string& kind, uint64_t seed, const std::string& plot, const std::string& purpose = {});

}  // namespace colony
