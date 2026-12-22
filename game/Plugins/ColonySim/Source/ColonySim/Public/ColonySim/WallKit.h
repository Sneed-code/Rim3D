#pragma once

// Photoreal wall kits (sneed 2026-12-14, docs/design/wall-kits.md). Cosmetic only, never sim state: it lives in the sim
// plugin so it builds and is tested without Unreal.
//
// A wall made of a kit is not one mesh: it is laid piece by piece like a real one, from a few modelled pieces (Neon and
// Codex Astra made them: blocks, planks, logs, studs, steel sheets, frame members) placed by layout():
//   - Masonry (stone): blocks through the wall in running bond, courses alternating at corners and T-joins, free ends
//     toothed (every other course stops half a block short), mortar fill behind the joints.
//   - Plank (wood): a stud frame clad on both faces with horizontal boards, joints staggered on studs, corner boards on
//     outside corners and an end board on a free end.
//   - Log (wood): round logs, the two walls at a corner half a log apart in height, running past the corner.
//   - Steel: one 2 cm sheet on the wall's outside face, sized by the run's length (a lone 1 m wall one sheet riveted all
//     round, long runs 2 and 3 m sheets), a thin 5 cm frame behind it.
// Pieces line up across cells (positions are in whole-map metres), and every piece belongs to exactly one cell, so a wall
// is drawn, holed (WallFracture.h makeKitLaid) and repaired cell by cell. The same cell and neighbours always give the
// same pieces.

#include <cstdint>
#include <functional>
#include <vector>

#include "ColonySim/Api.h"
#include "ColonySim/WallFracture.h"

namespace colony {
namespace wallkit {

enum class Style : uint8_t {
    Masonry = 0,
    Plank = 1,
    Log = 2,
    Steel = 3,
};

// The kinds of piece a kit has (each has variants: Block_A..F is kind Block, variants 0..5).
enum class Kind : uint8_t {
    Block = 0,
    Half,
    Lintel,
    Fill,
    Plank,
    Stud,
    Plate,
    CornerBoard,
    EndBoard,
    Log,
    HalfLog,
    Sheet1,
    Sheet2,
    Sheet3,
    Post,
    Rail,
    CornerAngle,
    Count
};

inline constexpr int kKinds = static_cast<int>(Kind::Count);

// The piece's name in the kit (its mesh is <Kit>_<Name>_<Letter>, or <Kit>_<Name> for a kind with one variant).
COLONY_API const char* kindName(Kind kind);

// The size a piece is modelled at (metres, x along the wall, y through it, z up); a placed piece is scaled from it.
COLONY_API wallfx::V3 nominalSize(Kind kind, float course);

struct Spec {
    Style style = Style::Masonry;
    float thickness = 0.25f;    // the wall
    float height = 3.0f;        // one storey
    float course = 0.25f;       // masonry, log, plank course height
    float blockLength = 0.5f;   // masonry
    float tooth = 0.25f;        // masonry: how far every other course stops short at a free end
    float fillRecess = 0.015f;  // masonry, log: the fill's face behind the wall's face
    float overhang = 0.2f;      // log: past a corner
    float board = 0.025f;       // plank: cladding thickness
    float studSpacing = 0.5f;   // plank
    float sheet = 0.02f;        // steel
    float frame = 0.05f;        // steel
    int variants[kKinds] = {};  // how many of each kind the kit has (0: the kind is not in it)
};

// What is beside a wall cell on one side.
enum class Side : uint8_t {
    Open = 0,   // nothing it joins
    Kit = 1,    // another wall drawn from a kit (it goes on there)
    Other = 2,  // something else it joins (a door, rock, a cooler, a wall without a kit): it stops flush there
};

// A window in a wall cell (heights in metres over the wall's foot). The opening runs along the wall's line.
struct Opening {
    bool on = false;
    float sill = 0.9f;
    float lintel = 2.1f;
    float halfWidth = 0.4f;
};

// A cell's four sides (north, east, south, west: +y, +x, -y, -x), whether it is a kit wall itself, and its window.
struct CellSides {
    bool kit = false;
    Side side[4] = {Side::Open, Side::Open, Side::Open, Side::Open};
    Opening window;
};

// Looks up any cell at the wall's level (whole-map cell coordinates).
using Query = std::function<CellSides(int x, int y)>;

struct Piece {
    Kind kind = Kind::Block;
    uint8_t variant = 0;
    wallfx::Box box;  // in the cell's frame (origin the cell's middle at the wall's foot, metres); its own x along the piece
    int16_t attach = -1;  // a fill: the block or log it lies behind (it goes when that piece goes)
};

struct Cell {
    int x = 0;
    int y = 0;
    int storey = 0;       // 0 on the ground, 1 and 2 stacked walls (keeps the bond going up)
    int outsideX = 1;     // steel: the side of an east-west wall its sheet faces (+1 north, -1 south)
    int outsideY = 1;     // steel: the side of a north-south wall its sheet faces (+1 east, -1 west)
};

// The pieces this cell draws. `query` must answer for this cell and its neighbours along each run.
COLONY_API std::vector<Piece> layout(const Spec& spec, const Cell& cell, const Query& query);

// The pieces standing when `share` of the wall's work is done (docs/design/build-stages.md): the studs, plates, posts and
// rails first (all up at stages::kFrameShare), then the boards, sheets, blocks or logs from the bottom up, trims last.
// Stone and logs have no frame and go up course by course all the way. 1 or more gives them all.
COLONY_API std::vector<Piece> laidSoFar(const std::vector<Piece>& pieces, float share);

// The pattern its holes are cut in, and the laid boxes for WallFracture's makeKitLaid (fill and trims left out; they
// come back when the wall is whole again).
COLONY_API wallfx::Pattern holePattern(Style style);
COLONY_API std::vector<wallfx::Laid> holeBoxes(const Spec& spec, const std::vector<Piece>& pieces, std::vector<int>& pieceOf);

// How far along a run layout() looks, in cells.
inline constexpr int kRunReach = 64;

struct CellXY {
    int x = 0;
    int y = 0;
};

// The cells whose pieces can differ after the CellSides (or outside faces) of `changed` cells did: those cells, and every
// kit wall in line with one of them with nothing but kit walls between. Laying only these again gives the same walls as
// laying them all (big bases, docs/design/big-bases.md). `isKit` answers for the walls as they are now.
COLONY_API std::vector<CellXY> affectedCells(const std::vector<CellXY>& changed, const std::function<bool(int, int)>& isKit);

// Plain boxes standing in for a wall where its pieces are too many and too small to matter: the light bouncing off it.
// Metres, sides along x, y and z.
struct Slab {
    wallfx::V3 min;
    wallfx::V3 max;
};

// One cell's slabs (the cell's frame): one for each way the wall runs in it, split round a window so daylight still comes
// in. `gone` marks its pieces not standing (same length as `pieces`, or empty): a cell that lost a quarter or more has none.
COLONY_API std::vector<Slab> lightSlabs(const Spec& spec, const Cell& cell, const CellSides& sides, const std::vector<Piece>& pieces, const std::vector<bool>& gone);

// Joins slabs that go on into each other along x or y (all in one frame), then draws every side in by `inset` metres (never
// past 5 mm from the slab's middle), so the stand-in stays inside the wall it stands for.
COLONY_API std::vector<Slab> joinSlabs(std::vector<Slab> slabs, float inset);

}  // namespace wallkit
}  // namespace colony
