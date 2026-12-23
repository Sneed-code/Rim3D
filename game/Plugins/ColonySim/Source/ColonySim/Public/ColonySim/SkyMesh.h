#pragma once

#include "ColonySim/Api.h"

#include <array>
#include <cstdint>
#include <vector>

namespace colony {

class SkyRocks;

// A floating rock as triangles (docs/design/sky-rocks.md "The drawn rock"): surface nets over SkyRocks::field, so the
// drawn rock is the one that stops craft and shots. `voxel` is the size of its smallest shapes in metres; one rock at
// several sizes makes its levels of detail. Counter-clockwise seen from outside, in map metres.
struct SkyMesh {
    std::vector<std::array<float, 3>> position;
    std::vector<std::array<float, 3>> normal;
    std::vector<uint32_t> index;
};

COLONY_API SkyMesh skyRockMesh(const SkyRocks& rocks, int id, float voxel);
// The rock's outward direction at a point near its surface (unit).
COLONY_API std::array<float, 3> skyRockNormal(const SkyRocks& rocks, int id, float x, float y, float z, float reach);

}  // namespace colony
