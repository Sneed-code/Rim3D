#pragma once

// Holes and chunks knocked out of walls (sneed 2026-12-14, docs/design/wall-holes.md). Cosmetic only, never sim state:
// it lives in the sim plugin so it builds and is tested without Unreal, and so it is the same for every wall, made of
// any stuff, without hand work.
//
// A struck wall is drawn from a kit: its own boxes (the base course, the wall, the cap, its arms to its neighbours) cut
// into pieces the way its material is built and breaks:
//   - Masonry (stone blocks): blocks laid in running bond, two deep, each block cracked into a few jagged pieces.
//   - Concrete: one cast mass broken into jagged lumps, with two mats of steel bars inside that show in the holes,
//     bent and snapped where the hole is wide.
//   - Frame (wood): planks on both faces over studs, hollow between, planks snapping in long splintered teeth.
//   - Sheet (metal): plates on both faces over studs, hollow between, torn into ragged panels.
// The cut faces are jagged (a noise field moves every point; points on a block's or a plate's own faces only slide along
// them, so the wall's faces stay flat and only the outlines of holes are ragged).
//
// The sim logs each hit (Holes.h). carve() turns the log into missing pieces: each hit knocks out the pieces nearest where
// it landed (deeper into the wall for a blast, shallow and wide for a blow) until the volume lost matches the hit points it
// took; then pieces no longer joined, through the pieces left, to the ground or the walls beside fall. The same log always
// gives the same holes, and repair (which shrinks the newest hits first) puts the pieces back in reverse.

#include <cstdint>
#include <vector>

#include "ColonySim/Api.h"

namespace colony {
namespace wallfx {

struct V3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

enum class Pattern : uint8_t {
    Masonry = 0,
    Concrete = 1,
    Frame = 2,
    Sheet = 3,
};

// One box of the wall, metres, in the wall's own frame (origin the cell's middle at the wall's foot, z up).
struct Box {
    V3 centre;
    V3 half;           // half its size along its own x, y, z
    float yaw = 0.0f;  // radians about z
};

// One flat face of a piece, as drawn: a triangle list (3 points each), with what lies just outside it.
struct Face {
    std::vector<V3> tris;  // already jagged
    V3 normal;             // the face's plane's outward normal (before the jagging)
    std::vector<int> across;  // the pieces just outside it (it shows once one is gone); -1 in it: open there, always shows
    bool outer = false;    // on the wall's own surface (drawn in the wall's surface; else the inside material)
    bool anchor = false;   // the wall rests on what is outside it: the ground under it or the wall beside it
};

struct Piece {
    std::vector<Face> faces;
    V3 centre;  // the middle of its volume
    V3 lo, hi;  // its bounds
    float volume = 0.0f;
    uint8_t role = 0;  // 0 the mass (block, lump), 1 a plank or plate (skin), 2 a stud
};

// A steel bar in concrete: a straight run, sampled every kBarStep metres; each sample knows the piece it lies in.
struct Bar {
    V3 from;
    V3 to;
    std::vector<int> pieceAt;  // per sample, the piece it lies in (-1 none)
};

struct Kit {
    Pattern pattern = Pattern::Masonry;
    std::vector<Piece> pieces;
    std::vector<std::vector<int>> neighbours;  // pieces touching each piece
    std::vector<Bar> bars;
    std::vector<Box> boxes;  // the wall's boxes after joining (for where hits land)
    float volume = 0.0f;     // all the pieces
    int triangles = 0;       // all faces of all pieces
    std::vector<int> source; // makeKitLaid: per piece, the laid box it was cut from (empty for makeKit)
};

inline constexpr float kBarStep = 0.04f;
inline constexpr float kBarRadius = 0.008f;

// Cuts the wall made of `boxes` into a kit. `seed` varies the cut (the same seed and boxes always give the same kit).
// Boxes in line with each other are joined first, and a narrower box standing in a wider one starts on top of it.
COLONY_API Kit makeKit(const std::vector<Box>& boxes, Pattern pattern, uint32_t seed);

// A box already laid as a wall kit lays it (WallKit.h: a block, a plank, a log, a sheet, a stud): cut as it is, no layout.
// role as Piece::role (0 a mass, 1 a plank, log or sheet, 2 a stud or frame member); grain along the wood (zero for none).
struct Laid {
    Box box;
    uint8_t role = 0;
    V3 grain;
};

// Cuts laid pieces into a kit: each is cracked as `pattern` cracks (blocks into a few lumps, planks and logs in long
// splinters along their grain, sheets into ragged panels). Kit::source says which laid box each piece came from.
COLONY_API Kit makeKitLaid(const std::vector<Laid>& laid, Pattern pattern, uint32_t seed);

// A hit in the wall's frame: where it landed, how much of it still shows, the building's hit points before it, and its
// kind (HoleKind).
struct Hit {
    V3 at;
    int damage = 0;
    int hpBefore = 0;
    uint8_t kind = 0;
};

enum class PieceState : uint8_t {
    There = 0,
    KnockedOut = 1,  // a hit took it (`by` says which)
    Fell = 2,        // nothing held it up any more (`island` says which loose lump it went with)
};

struct Carved {
    std::vector<PieceState> state;
    std::vector<int> by;      // KnockedOut: the hit's index; else -1
    std::vector<int> island;  // Fell: the loose lump's index (pieces of one lump fall together); else -1
    std::vector<V3> push;     // per hit: the way it pushed what it knocked out (into the wall for a hit, away from a blast)
    float goneVolume = 0.0f;
};

// The share of the wall's volume gone with `lost` (0 to 1) of its hit points gone: little for the first hits, most of
// it near the end.
COLONY_API float volumeGone(float lost);

// The pieces the hits knocked out and the ones that fell for it. `maxHp` the building's.
COLONY_API Carved carve(const Kit& kit, const std::vector<Hit>& hits, int maxHp);

// A bar's run, as drawn: the stretches of it lying in holes, each bent if the hole is wide (snapped in two and each end
// bent away from the hit, drooping), as points every kBarStep. `bend`: the way the hits pushed (Carved::push of the
// nearest hit). One list of points per stretch.
COLONY_API std::vector<std::vector<V3>> barRuns(const Kit& kit, const Bar& bar, const Carved& carved, const V3& bend);

}  // namespace wallfx
}  // namespace colony
