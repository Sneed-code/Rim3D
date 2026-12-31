#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Solids.h"

#include <array>
#include <cstdint>
#include <vector>

namespace colony {

class Sim;

// What stands in the way of a fire's gas (docs/design/abilities.md "Live fire"): walls as thick as they are drawn, with their open
// doors and broken windows, roofs and floors above, rock, trunks and every solid piece of furniture, as upright convex blocks in
// world metres. Only for show: it reads the sim and decides nothing. Harm goes through CombatSystem::explode, which stops at walls
// by itself.
struct FireBlock {
    uint8_t corners = 0;  // counter-clockwise, seen from above
    std::array<float, kSolidMaxCorners> x{};
    std::array<float, kSolidMaxCorners> y{};
    float zMin = 0.0f;
    float zMax = 0.0f;
};

// All of it within `reach` metres (each way) of (x, y), as seen from `level`, into `out`.
COLONY_API void fireBlocks(const Sim& sim, float x, float y, float reach, int level, std::vector<FireBlock>& out);

// Changes when a door, a window, a wall or a piece of furniture there does: the blocks are worth collecting again.
COLONY_API uint64_t fireBlocksKey(const Sim& sim, float x, float y, float reach, int level);

// The blocks and the ground (its height at the corners of a net of `net` x `net` points over the box, x first) as cells of a box
// `n` cells each way from (lowX, lowY, lowZ): 255 solid, 0 open, x first, then y, then z. A thin wall is never thinner than a cell.
COLONY_API void fireCells(const std::vector<FireBlock>& blocks, const std::vector<float>& ground, int net, float lowX, float lowY,
                          float lowZ, float cell, int n, std::vector<uint8_t>& out);

// The same for gas that lies on the ground (a rift's miasma), in a box that follows it: `high` cells up from the ground of each column, which
// is therefore never solid itself. Each cell also says how high its ground is, from the lowest in the box to the highest: 0 to 102 where
// it is open, 153 to 255 where it is solid. Tells which ground that is.
struct FireGround {
    float low = 0.0f;
    float span = 0.05f;
};
COLONY_API FireGround fireCellsOver(const std::vector<FireBlock>& blocks, const std::vector<float>& ground, int net, float lowX, float lowY,
                                    float cell, int n, int high, std::vector<uint8_t>& out);

}  // namespace colony
