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

// What a place is dressed with (docs/design/explore-sites.md "Dressing", docs/design/structure-kit.md): the dirt, puddles,
// papers and cables lying about, and the pipes along its walls, the beams across its rooms, its ceilings and the outer skin
// of a ship. Which piece goes where, by the rules in SiteDressRules. Only looks: nothing in the sim reads it, it is not
// saved and Unreal draws it. It depends on the seed and on what stands there now and on nothing else, so taking a wall down
// changes what lies beside it, the pipes on it and the beams that rested on it, and nothing further off.
// Nothing here is in anybody's way: whatever is not flat on the floor stays in the cells of the walls (a wall is thinner
// than its cell) or above 1.9 m. What does stand in the way is a building with a shape in Solids.

struct SiteDressPiece {
    std::string mesh;       // the piece's name: /Game/Rim3D/Generated/Buildings/<mesh>/SM_<mesh>
    float x = 0.0f;         // metres, as the cells
    float y = 0.0f;
    float z = 0.0f;         // over the floor
    float yaw = 0.0f;       // degrees anticlockwise seen from above (x east, y north); at 0 the piece's back is to the north
    float scale = 1.0f;
    float tall = 1.0f;      // its height times this: a gable's boards reach up to the slope over them
    bool overhead = false;  // ceiling, beam or outer roof: gone from view whenever the roofs are
    int storey = 0;         // of a house: 0 the ground floor; gone from view with that storey (z is over the ground all the same)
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
    std::function<bool(int x, int y)> roofed;        // a roof lies over this floor; none given: no floor has one
    float wallThickness = 0.25f;                     // a wall stands in the middle of its cell
};

// Every piece of one place, cell by cell. `area` is searched; `seed` is the place's. `kind` is a list of SiteDressRules'
// `kinds`, or one of its `styles` on its own ("SteelBeams", "RustyPipes"), for a base, a hall or a factory.
COLONY_API std::vector<SiteDressPiece> dressSite(const DefDatabase& defs, const std::string& kind, const CellRect& area, uint64_t seed, const SiteDressSight& sight);

// The same for a place on a map as it stands now.
COLONY_API std::vector<SiteDressPiece> dressSite(const Sim& sim, const Site& site);

}  // namespace colony
