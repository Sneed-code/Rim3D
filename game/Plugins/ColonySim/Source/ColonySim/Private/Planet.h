#pragma once

#include "ColonySim/Defs.h"
#include "ColonySim/World.h"

#include <cstdint>
#include <vector>

namespace colony {

// The planet's land, sea, climate, hills and rivers from plate tectonics, wind and running water
// (docs/design/world-map.md "How it is made"). Fills everything of `tiles` but the biome, the roads
// and the settlements. `swamp` gets a score per tile: how much standing water its ground holds.
void planetShape(const Def& cfg, uint64_t seed, int width, int height, std::vector<WorldTile>& tiles, std::vector<float>& swamp);

// The neighbour across a hexagon's side as one of World's eight directions, for sides 0..5 (east, then
// clockwise) of a tile in an even (odd 0) or odd (odd 1) row.
int planetHexDir(int odd, int side);

}  // namespace colony
