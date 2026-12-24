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

// What the hive has grown over the earth (docs/design/insect-lair.md "What the hive grows"): a hide of hardened spit with ropes in
// it, thickest round mounds, eggs and the queen, running out in fingers along the tunnels; slime where it lies wet; tendons from
// wall to ceiling with skins between them. It never reaches into the space a walker needs.
struct LairGrowth {
    LairMesh mesh;             // over the skin; `voxel` fine
    std::vector<float> thick;  // a vertex' height over the earth, 0 to 1 at 0.35 m
    std::vector<float> rope;   // 1 on a rope, 0 in the hide between
    std::vector<float> wet;    // 1 under slime
    std::vector<uint32_t> film;  // triangles of the thin skins between tendons (seen from both sides, light comes through)
};
COLONY_API LairGrowth lairGrowth(const InsectLair& lair, const CellRect& block, float voxel);

// What stands in the lair as pieces of the lair kit (tools/lairkit/lairkit.py makes them), for Unreal and the previews.
struct LairPiece {
    LairPropKind kind = LairPropKind::Eggs;
    std::string name;                       // LK_<kind>_<A to D>
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float yawDeg = 0.0f;                    // the piece's back (its +y) turned to the wall it leans on
    float scale = 1.0f, scaleUp = 1.0f;     // across, and up: a rib or a strand reaches the ceiling
    int room = -1;
    int prop = -1;                          // InsectLair::props(): once that is gone, so is this
    float upX = 0.0f, upY = 0.0f;           // it lies with the floor: how far its own up leans over, 0 on level ground
    bool cold = false;                      // a Glow whose light is the pale green of the wall sacs, not the pods' amber
};
// Puts sacs of cold light high on the walls where the hive breeds: the last part of a lair's plan.
void lairPlaceSacs(const InsectLair& lair, std::vector<LairProp>& props);
// Whether the drawn lair is open air at this point: what is solid must look solid.
COLONY_API bool lairOpenAt(const InsectLair& lair, float x, float y, float z);
// Where the ceiling is drawn at a place: its scoops go a little over InsectLair::ceilingAt.
float lairRoofAt(const InsectLair& lair, float x, float y);
COLONY_API std::vector<LairPiece> lairPieces(const InsectLair& lair);
// The small stuff underfoot and overhead in a block, all for looks: earth crumbled off the walls, shed bits of shell, puddles of
// slime, hair roots through the ceiling, warts of the hide. Low enough to walk over, never where something stands. Where the
// place was dug, shot up or blasted it is crumbs and fallen earth. LK_<what>_<A to C>; `kind` means nothing here.
COLONY_API std::vector<LairPiece> lairLitter(const InsectLair& lair, const CellRect& block);
// The earth over the mouth of its tunnel, one rounded mass with the way in cut through it: it closes the gap between the crater's side and the tunnel's roof. Seen from above,
// so its triangles are counter-clockwise from outside.
COLONY_API LairMesh lairMouthLid(const Map& map);
// The boulders in that mass, each sunk about a third into it and clear of the way: middles in x, y, z, `scale`
// metres across.
COLONY_API std::vector<LairPiece> lairMouthRocks(const Map& map);

}  // namespace colony
