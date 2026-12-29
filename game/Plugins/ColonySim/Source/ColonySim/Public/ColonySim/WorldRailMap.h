#pragma once

#include "ColonySim/Api.h"

#include <vector>

namespace colony {

class World;

// How the world map draws the railway (docs/design/railway.md "On the world map"): short curves, bent through every tile they
// pass, in tiles across (as WorldPicture: a tile's middle is at column + 0.5, half a tile further right on odd rows; rows are
// 0.866 apart). The line runs a little above the tiles' middles, so a road over the same tiles stays in sight beside it.
struct WorldRailPoint {
    float x = 0.0f;
    float y = 0.0f;
};
inline constexpr float kWorldRailLift = 0.17f;
COLONY_API std::vector<std::vector<WorldRailPoint>> worldRailCurves(const World& world);
// Where a stop's sign goes: on the line, over its town.
COLONY_API WorldRailPoint worldRailSign(const World& world, int tile);

}  // namespace colony
