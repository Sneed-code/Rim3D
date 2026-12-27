// One connected world: how high the railway and the highways go over the side from one tile to the next (docs/design/railway.md
// "Slopes"). The land alone won't do: it may climb 100 m from one side of a tile to the other. So the heights are planned
// along the whole net first, as an engineer would: as near to the land as the steepest slope allows, the rest is cutting,
// bank, viaduct or tunnel. Then every tile lays its own piece between the heights it is given. A pure function of the world.
#pragma once

#include "ColonySim/Api.h"

#include <cstddef>
#include <vector>

namespace colony {

inline constexpr float kNoWayUnder = -1.0e9f;

// A point of a net of lines, with the land's height there. `pinned`: the height is given (the city's viaducts).
struct GradePoint {
    float land = 0.0f;
    bool pinned = false;
    float least = -1.0e9f;        // over water: no lower than this,
    float under = kNoWayUnder;    // or no higher than this, in a tunnel below it, where the line lies that deep anyway
    float z = 0.0f;          // out
};

struct GradeLink {
    size_t a = 0;
    size_t b = 0;
    float metres = 0.0f;
};

// Heights for the points: no link steeper than `grade` (rise over run), pinned points kept, clear of water, and as little digging and filling as that
// leaves. Pinned points too far apart in height for their distance are met evenly, as steep as that must be.
// `lift`: which way out of two as good: 1 all bank and viaduct, 0 all cutting, tunnel and valley.
COLONY_API void planGrades(std::vector<GradePoint>& points, const std::vector<GradeLink>& links, float grade, float lift = 0.5f);

}  // namespace colony
