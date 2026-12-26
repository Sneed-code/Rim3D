#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Grid.h"

#include <cstddef>
#include <vector>

namespace colony {

class Map;
class PitchedRoofs;

// What must get out of the way to see into the building somebody stands in (docs/design/seeing-inside.md). Read only:
// the drawing asks, the game never changes for it.

// A cell has a built ceiling or roof over it (not a cave's rock).
COLONY_API bool coveredOver(const Map& map, CellPos c);

// The building round `at` on its level: every covered cell joined to it and the walls round them, nearest first. Empty in
// the open. `cap` keeps a whole covered town from opening up.
COLONY_API std::vector<CellPos> buildingAround(const Map& map, const PitchedRoofs& roofs, CellPos at, size_t cap = 4096);

// The walls on `level` that stand between an eye and somebody's body (metres, z above sea level): the ones the lines to the
// head, the feet and both shoulders pass through below the wall's top.
struct RoomEye {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
COLONY_API std::vector<CellPos> wallsBetween(const Map& map, const PitchedRoofs& roofs, RoomEye eye, RoomEye feet, int level);

}  // namespace colony
