#pragma once

#include "ColonySim/Api.h"

#include <cstdint>
#include <vector>

namespace colony {

// The shape of a lightning bolt (docs/design/abilities.md "The bolt"), for drawing only: nothing in the sim depends on it. Made here,
// in plain C++, so tools/spellfx can draw the very same shape in the cloud. Metres; the spot it strikes is the origin, z up.

// One unbroken strand: the channel itself, a branch, or an arc over the ground.
struct BoltStrand {
    struct Point {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        float width = 1.0f;  // of the channel's own, 0 at a branch's tip
        float at = 0.0f;     // when the leader gets here on its way down, 0 (the cloud) to 1 (the ground)
    };
    std::vector<Point> points;
    int depth = 0;  // 0 the channel, 1 its branches, 2 theirs. Only the channel lights up again after the first stroke.
};

struct BoltShape {
    std::vector<BoltStrand> strands;  // [0] is the channel, from the cloud down
};

// What sets one bolt apart from the next, as in nature: no two that anyone sees are alike. One rule from the seed (boltStyle);
// everything that draws a bolt goes by it.
struct BoltStyle {
    float lean = 0.65f;       // share of the most it may lean
    float rough = 0.17f;      // how crooked: 0.12 nearly a rod, 0.23 all elbows
    float forks = 1.0f;       // branches, times the usual: 0.35 a bare channel, 2 a tree
    float wide = 1.0f;        // of the channel, times the usual
    float hue = 0.4f;         // 0 blue-white, 0.5 violet-white, 1 rosy white (wet air)
    int strokes = 3;          // times it lights up, 1 to 6
    float gaps = 0.09f;       // seconds between them, about
    float burnsOn = 0.0f;     // seconds the last one goes on glowing (one in three does)
};
COLONY_API BoltStyle boltStyle(uint64_t seed);

// From `height` metres up, leaning in from up to `lean` metres aside. The same seed gives the same bolt.
COLONY_API BoltShape lightningBolt(uint64_t seed, float height, float lean);
COLONY_API BoltShape lightningBolt(uint64_t seed, float height, float lean, const BoltStyle& style);

// One crooked arc between two points, `rough` how far it strays (0.2 a spark over the ground, 0.35 round a hand).
COLONY_API BoltStrand lightningArc(uint64_t seed, float x0, float y0, float z0, float x1, float y1, float z1, float rough, float finest);

}  // namespace colony
