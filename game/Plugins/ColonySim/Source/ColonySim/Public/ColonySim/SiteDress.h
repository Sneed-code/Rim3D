#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class Sim;
struct Site;

// The dirt, puddles, grit, broken tiles, papers and cables lying about in a place to explore (docs/design/
// explore-sites.md "Dressing"): which piece lies where, by the rules in SiteDressRules. Only looks: nothing in the sim
// reads it, it is not saved and Unreal draws it. What lies in a cell depends on the place's seed, the cell and what stands
// round it and on nothing else, so taking one wall down changes the cells beside it and no others.

struct SiteDressPiece {
    std::string mesh;       // the piece's name: /Game/Rim3D/Generated/Buildings/<mesh>/SM_<mesh>
    float x = 0.0f;         // metres, as the cells
    float y = 0.0f;
    float z = 0.0f;         // over the floor
    float yaw = 0.0f;       // degrees anticlockwise seen from above (x east, y north); at 0 the piece's back is to the north
    float scale = 1.0f;
};

enum class SiteDressCell : uint8_t {
    Outside,
    Wall,
    Door,
    Floor,   // under a roof or in a yard: something can lie here
    Taken,   // floor with a building standing on it
};

// What dressSite may ask of the ground.
struct SiteDressSight {
    std::function<SiteDressCell(int x, int y)> cell;
    std::function<std::string(int x, int y)> thing;  // the defName of the building in a Taken cell
    float wallThickness = 0.25f;                     // a wall stands in the middle of its cell
};

// Every piece of one place, cell by cell. `area` is searched; `seed` is the place's.
COLONY_API std::vector<SiteDressPiece> dressSite(const DefDatabase& defs, const std::string& kind, const CellRect& area, uint64_t seed, const SiteDressSight& sight);

// The same for a place on a map as it stands now.
COLONY_API std::vector<SiteDressPiece> dressSite(const Sim& sim, const Site& site);

}  // namespace colony
