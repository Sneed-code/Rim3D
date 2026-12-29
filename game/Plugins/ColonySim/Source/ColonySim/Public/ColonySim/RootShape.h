#pragma once

#include "ColonySim/Api.h"

#include <cstdint>
#include <vector>

namespace colony::roots {

// The roots that burst out of the ground and bind somebody (docs/design/abilities.md "Entangling roots"), as real solid shapes, one
// rule for every body there is or will be: a child-sized drone, a man, a bull, a spider, a war machine. All it is told is points on
// the skin that is drawn. From those it works out how far any place is from the body, draws a taut hull round it (what is stretched
// over a hollow doesn't sink into it), and lets roots grow over that hull: each keeps its own thickness away from the skin, goes round
// a limb, a trunk or over a back as the surface leads it, and rides over the roots that were there before. So nothing goes into
// anything, whatever the size. Cosmetic: the sim never reads it. Plain C++, no Unreal, so that tools/rootfx shows the same roots in the
// cloud. Metres, z up, in a space of the body's own. Safe on any thread.

struct V3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

// A place on the skin and the bone it goes with. Neighbours no farther apart than about 2 cm times the body's size.
struct Skin {
    V3 at;
    int bone = 0;
};

// The ground's height on a square net, x first. Empty: level at 0.
struct Ground {
    float x = 0.0f, y = 0.0f, step = 0.25f;
    int net = 0;
    std::vector<float> height;
    COLONY_API float at(float px, float py) const;
};

struct Numbers {
    uint32_t seed = 1;
    float fine = 1.0f;   // 1 close by; less far off: fewer thin ones, and coarser
    float cover = 0.46f;  // of the skin, by the thick ones
};

// One place along a root.
struct Knot {
    V3 at;               // its middle, drawn tight
    V3 out{0, 0, 1};     // away from the body there
    float fat = 0.02f;   // half as thick as it is
    float along = 0.0f;  // metres from where it begins
    float when = 0.0f;   // seconds after they burst out that its tip gets there
    int bone = 0;
    float hold = 0.0f;   // 0 stands in the ground, 1 goes with the bone
};

struct Strand {
    std::vector<Knot> knots;
    int from = -1;    // the strand it grows out of, -1: out of the ground
    int order = 0;    // 0 thick, 1 a side root, 2 a hair
    uint32_t seed = 0;
    float spin = 1.0f;
};

// Where one comes up: the ground is heaved and broken round it.
struct Burst {
    V3 at;
    V3 way;       // the way it leans as it comes out
    float fat = 0.03f;
    float when = 0.0f;
};

// How they stand at a moment.
struct Moment {
    float age = 0.0f;     // seconds since they burst out
    float wither = 0.0f;  // 0 to 1: they let go, dry and draw back into the ground
    float strain = 0.0f;  // 0 to 1: the body pulls against them now
};

// How a bone has moved since the skin was taken: columns of its turn, then its shift.
struct Move {
    V3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}, by;
};

struct Vertex {
    V3 at;
    V3 normal;
    float round = 0.0f, along = 0.0f;  // metres round it and along it, for the bark
    float young = 0.0f;                // 1 at a tip: pale and smooth, 0 old bark
    float earth = 0.0f;                // 1 where it has just come out of the ground: soil sticks to it
};

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> triangles;  // three each, seen from outside going against the clock (right-handed, z up)
};

// A length it is torn into: a closed solid.
struct Piece {
    Mesh mesh;   // seen from its middle
    V3 middle;
    float litres = 0.0f;
    float when = 0.0f;
};

class COLONY_API Bundle {
public:
    // Roots round a body. Empty when there is no skin to go by.
    static Bundle wrap(const Numbers& numbers, const std::vector<Skin>& skin, const Ground& ground);

    // What is seen of them at that moment. `moves`: one for each bone the skin names (fewer: those left out have not moved).
    // `out` is filled anew; the count of corners never changes for one bundle and one `fine`, only where they are.
    void mesh(const Moment& now, const std::vector<Move>& moves, Mesh& out) const;
    // The same, only of some strands: several threads can share the work.
    void mesh(const Moment& now, const std::vector<Move>& moves, const std::vector<int>& which, Mesh& out) const;
    // The strands in `parts` lots of about the same size, those that come apart when it is torn first; `torn`: how many lots those are.
    std::vector<std::vector<int>> lots(int parts, int& torn) const;
    // Torn: the thick ones and the bigger side roots in lengths of a forearm or so.
    std::vector<Piece> tear(const Moment& now, const std::vector<Move>& moves) const;

    bool empty() const { return strands_.empty(); }
    const std::vector<Strand>& strands() const { return strands_; }
    const std::vector<Burst>& bursts() const { return bursts_; }
    float size() const { return size_; }      // 1 for a man, by the room the body takes up
    float bound() const { return bound_; }    // seconds until the thick ones hold it fast
    static constexpr float kWitherSeconds = 1.5f;

private:
    struct Ring {
        V3 at, out, along;
        float fat = 0.0f;
        float shown = 1.0f;
    };
    void rings(const Strand& strand, const Moment& now, const std::vector<Move>& moves, std::vector<Ring>& out) const;
    static void tube(const Strand& strand, const std::vector<Ring>& rings, size_t from, size_t to, int sides, bool closed, Mesh& out);
    static bool tears(const Strand& strand);
    static int sidesOf(const Strand& strand, float fine);

    Numbers numbers_;
    Ground ground_;
    std::vector<Strand> strands_;
    std::vector<Burst> bursts_;
    float size_ = 1.0f;
    float bound_ = 0.7f;
};

}  // namespace colony::roots
