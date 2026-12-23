#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Grid.h"
#include "ColonySim/InsectLair.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class Map;

// The walls, floors and ceilings of the insect lair as triangles (docs/design/insect-lair.md "The drawn lair"): surface nets
// over its fields, so what is drawn is what stops feet and shots. One block of cells at a time; blocks meet without a seam.
struct LairMesh {
    std::vector<std::array<float, 3>> position;  // map metres
    std::vector<std::array<float, 3>> normal;    // into the open
    std::vector<uint32_t> index;                 // counter-clockwise seen from inside the lair
};

inline constexpr int kLairBlock = 24;  // cells along a block's side

// The blocks that have something in them.
COLONY_API std::vector<CellRect> lairBlocks(const InsectLair& lair);
COLONY_API LairMesh lairMesh(const InsectLair& lair, const CellRect& block, float voxel);

// What stands in the lair as pieces of the lair kit (tools/lairkit/lairkit.py makes them), for Unreal and the previews.
struct LairPiece {
    LairPropKind kind = LairPropKind::Eggs;
    std::string name;                       // LK_<kind>_<A to D>
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float yawDeg = 0.0f;                    // the piece's back (its +y) turned to the wall it leans on
    float scale = 1.0f, scaleUp = 1.0f;     // across, and up: a rib or a strand reaches the ceiling
    int room = -1;
};
COLONY_API std::vector<LairPiece> lairPieces(const InsectLair& lair);
// The earth over the mouth of its tunnel: it closes the gap between the crater's side and the tunnel's roof. Seen from above,
// so its triangles are counter-clockwise from outside.
COLONY_API LairMesh lairMouthLid(const Map& map);
// The boulders round the mouth and heaped over it, so its edge is fallen rock and not a cut: middles in x, y, z, `scale`
// metres across.
COLONY_API std::vector<LairPiece> lairMouthRocks(const Map& map);

}  // namespace colony
