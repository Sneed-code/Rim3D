#pragma once

// How a building looks while it is built and taken apart (sneed 2026-12-22, docs/design/build-stages.md). Cosmetic only,
// never sim state: it lives in the sim plugin so it builds and is tested without Unreal.
//
// One rule for every building, by what it is made of (timber, steel, masonry) and its shape (wall, slab, block, low):
//   1. Marked: stakes and string round the footprint, the delivered materials stacked beside it.
//   2. Frame: the bare frame goes up (sills, studs or posts, rails; joists for a floor or roof; a machine's base first).
//   3. Cover: the finished building closes over the frame from the bottom up (a floor or roof across), with scaffolding and
//      a ladder at tall parts and a machine's cable on the ground.
//   4. Done: offcuts and dust that fade away.
// Taking a building apart runs the same stages backwards. Where a wall is laid from a photoreal kit (WallKit.h) the kit's
// own studs, boards, blocks and sheets are the frame and the cover (wallkit::laidSoFar).

#include <cstdint>
#include <vector>

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"

namespace colony {
namespace stages {

enum class Kind : uint8_t { Timber = 0, Steel, Masonry };

enum class Shape : uint8_t {
    Wall = 0,  // a linked wall or a door: a cell wide, thin
    Slab,      // a floor or a roof piece
    Block,     // a machine or anything else waist high or more
    Low,       // small furniture: no frame of its own
};

enum class Stage : uint8_t { Marked = 0, Frame, Cover, Done };

// The work's share at which the bare frame is up and covering starts.
inline constexpr float kFrameShare = 0.35f;
// Work comes in this many steps on screen, so a chunk is not drawn again for every second of it.
inline constexpr int kLookSteps = 16;

struct Look {
    Stage stage = Stage::Marked;
    float frame = 0.0f;  // 0 to 1: how much of the frame stands
    float cover = 0.0f;  // 0 to 1: how much of the finished building is on it
    float pile = 0.0f;   // 0 to 1: how much material lies beside it
};

// `materials` the share delivered, `work` the share of the work done.
COLONY_API Look lookOf(float materials, float work);
// A finished building being taken down: `taken` is the share of that work done.
COLONY_API Look takenDownLook(float taken);
// The share of work a taken-down building looks like (1 whole), in the same steps as lookOf's work.
COLONY_API float stepped(float work);

// The shared pieces every building site is dressed with (tools/buildsite makes them), modelled at the sizes below.
enum class Piece : uint8_t {
    Stake = 0,      // 0.45 m high
    Line,           // string, 1 m along x, at its height
    PileTimber,     // 0.9 x 0.4 m
    PileSteel,
    PileStone,
    PileParts,      // crates and a cable reel
    SillTimber,     // half a wall cell along x from 0 to 0.5 m: the bottom plate and short studs
    SillSteel,
    SillMasonry,
    ArmTimber,      // the same, 3 m high: studs, noggin, top plate
    ArmSteel,
    ArmMasonry,     // formwork
    JoistTimber,    // 1 x 1 m, its top at 0
    JoistSteel,
    PostTimber,     // 1 m along z, 9 cm square
    PostSteel,
    RailTimber,     // 1 m along x
    RailSteel,
    Base,           // a machine's base, 1 x 1 m, its top at 0.1 m
    Scaffold,       // 1 m along x, 0.8 m deep from y 0 outwards, platform at 2.05 m
    Ladder,         // 3.2 m, leaning towards -y, its foot at 0
    CableCoil,
    Toolbox,
    OffcutsTimber,
    OffcutsSteel,
    OffcutsStone,
    Dust,
    Count
};

inline constexpr int kPieces = static_cast<int>(Piece::Count);

// The model's name: SM_BuildSite_<name>.
COLONY_API const char* pieceName(Piece piece);

// One piece on the ground: metres from the middle of the footprint at its foot, along the map's axes; yaw in degrees from
// +x towards +y; scaled from its modelled size.
struct Placed {
    Piece piece = Piece::Stake;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float yaw = 0.0f;
    float sx = 1.0f, sy = 1.0f, sz = 1.0f;
};

// The sides of a footprint, as bits: north +y, east +x, south -y, west -x.
inline constexpr int kNorth = 1;
inline constexpr int kEast = 2;
inline constexpr int kSouth = 4;
inline constexpr int kWest = 8;

struct Subject {
    Kind kind = Kind::Timber;
    Shape shape = Shape::Block;
    int sizeX = 1;          // the footprint as it lies on the map, cells
    int sizeY = 1;
    float height = 1.0f;    // the finished model's, metres
    float foot = 0.0f;      // where the model starts over the footprint's foot (a roof piece hangs higher)
    int arms = 0;           // Wall: the sides it joins on to
    int freeSides = 15;     // the sides with open ground beside them
    bool ownFrame = false;  // its frame is drawn already: a wall kit's studs, or the model's own (visual.frameMesh)
    bool machine = false;   // has power, or is worked at: a base first, and cable
    uint32_t seed = 0;
};

// What the material a building is mostly made of is framed with, and what shape its def is.
COLONY_API Kind kindOf(const DefDatabase& defs, DefId mainMaterial);
COLONY_API Shape shapeOf(const Def& def, float height);
COLONY_API bool isMachine(const Def& def);

// The site pieces round a building at one look of it, always the same for the same input.
COLONY_API std::vector<Placed> dress(const Subject& subject, const Look& look);

// What lies there after it is finished: `age` 0 just now to 1 gone.
COLONY_API std::vector<Placed> leftovers(const Subject& subject, float age);

}  // namespace stages
}  // namespace colony
