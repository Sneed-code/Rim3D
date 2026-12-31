#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/FireSolids.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace colony::ice {

// The ice a blast of cold leaves (docs/design/abilities.md "Cone of cold"), as real solid shapes, one rule for everything: a person, an
// animal, a crate, a wall, the ground. What is under it is given as points (a body's own skin, sampled) or as a distance (walls and
// ground); the ice is a field round it, thick where the wind struck, drawn out with it into spikes, and its surface is meshed. When it
// breaks, the very same ice is cut along flat cracks into closed pieces. Cosmetic: the sim never reads it. Plain C++, no Unreal, so that
// tools/coldfx shows the same ice in the cloud. Metres. Safe on any thread.

struct V3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

// A place on the skin of what is frozen: a small ball there. The balls of neighbours must overlap.
struct Point {
    V3 at;
    float fat = 0.03f;
};

// Cold struck here (cold::Strike): ice is thicker round it.
struct Hit {
    V3 at;
    V3 way;             // along the wind, 1 long
    float cold = 1.0f;  // 0 to 1
    float when = 0.0f;  // seconds after the blast began
};

// A sharp spike of ice, from its root out.
struct Spike {
    V3 root, tip;
    float fat = 0.02f;  // half as wide at the root
    float when = 0.0f;  // when it starts to grow
};

struct Vertex {
    V3 at;
    V3 normal;
    V3 root;      // the place on the thing it grew out of: it grows from there
    float white = 0.0f;  // 0 clear, 1 white with frost
    float deep = 0.0f;   // metres of ice under it
    float when = 0.0f;   // when it starts to grow, seconds after the blast began
};

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> triangles;  // three each, seen from outside going against the clock (right-handed, z up)
};

// A piece it broke into: a closed solid.
struct Chunk {
    Mesh mesh;          // seen from its middle
    V3 middle;
    float litres = 0.0f;
    float size = 0.1f;  // half as wide as it is, about
};

struct Numbers {
    float cell = 0.020f;      // as fine as it is worked out
    float least = 0.007f;     // of ice, everywhere the cold got to
    float most = 0.066f;      // where the wind struck hardest
    float spread = 0.16f;     // how far round a hit it goes
    float spikeLong = 0.48f;  // the longest spike
    int spikes = 210;         // at most
    int chunks = 26;          // it breaks into about that many
    uint32_t seed = 1;
};

// How far a place is from what stands there (walls, ground): below 0 inside. For ice on the world itself.
using Solid = std::function<float(const V3& at)>;

class COLONY_API Shape {
public:
    // Ice round a body: its skin's points and what struck it. `way`: the wind.
    static Shape onBody(const Numbers& numbers, const std::vector<Point>& skin, const std::vector<Hit>& hits, const V3& way);
    // Ice on the world within a box: only where it was struck, and without spikes. Boxes side by side fit without a seam if each goes
    // one cell over into the next.
    static Shape onWorld(const Numbers& numbers, const V3& low, const V3& high, const Solid& solid, const std::vector<Hit>& hits);

    // The spikes for the world's ice, all of a blast's at once, and what they look like.
    static std::vector<Spike> spikesOn(const Numbers& numbers, const Solid& solid, const std::vector<Hit>& hits);
    static Mesh draw(const std::vector<Spike>& spikes, uint32_t seed);

    // The whole of it, spikes and all.
    Mesh mesh() const;
    // Broken: `blow` is where it was hit; the pieces are smallest there.
    std::vector<Chunk> shatter(const V3& blow) const;
    bool empty() const { return field_.empty(); }
    int cells() const { return static_cast<int>(field_.size()); }

private:
    size_t at(int x, int y, int z) const { return static_cast<size_t>(x) + static_cast<size_t>(nx_) * (static_cast<size_t>(y) + static_cast<size_t>(ny_) * static_cast<size_t>(z)); }
    V3 place(float x, float y, float z) const { return {low_.x + x * numbers_.cell, low_.y + y * numbers_.cell, low_.z + z * numbers_.cell}; }
    float tap(const std::vector<float>& f, const V3& at) const;
    void thicken(const std::vector<Hit>& hits, bool everywhere);
    Mesh surface(const std::vector<float>& f, int x0, int y0, int z0, int x1, int y1, int z1) const;

    Numbers numbers_;
    V3 low_, way_{1.0f, 0.0f, 0.0f};
    int nx_ = 0, ny_ = 0, nz_ = 0;
    std::vector<float> under_;   // distance from the thing itself
    std::vector<float> field_;   // below 0: ice (or the thing inside it)
    std::vector<float> white_;   // how hard it was struck, 0 to 1
    std::vector<float> when_;
    std::vector<Spike> spikes_;
};

// Ice that holds feet to the ground (docs/design/abilities.md "Frost nova"): from the skin of the legs below `high` over the ground, for any body
// and any number of legs. It climbs them raggedly, joins them to a sheet of ice round where they stand, and its spikes lean away from `from`,
// where the cold came out of. `size`: the body's, 1 for a person. `ground`: how high the ground is there.
COLONY_API Shape onFeet(Numbers numbers, const std::vector<Point>& skin, const V3& from, float high, float size, const std::function<float(float x, float y)>& ground);

// A place the wind struck: what stands there and the ground, taken down so that its ice can be made on another thread.
struct Place {
    std::vector<FireBlock> blocks;
    float x = 0.0f, y = 0.0f, step = 0.25f;  // the ground's height on a net of `net` points each way from here, x first
    int net = 0;
    std::vector<float> ground;
};

// How far `at` is from what stands there, below 0 inside.
COLONY_API float distance(const Place& site, const V3& at);
// The numbers for ice on walls, things and ground: coarser and thicker than on a body.
COLONY_API Numbers worldNumbers(uint32_t seed);
// All of the ice on it, spikes too.
COLONY_API Mesh onSite(const Numbers& numbers, const Place& site, const std::vector<Hit>& hits);
// The ice round one thing there that breaks: only what those hits made.
COLONY_API Shape pieceOf(const Numbers& numbers, const Place& site, const std::vector<Hit>& hits);

// What grows up out of the ground in a frost nova's front (docs/design/abilities.md "Frost nova"): clusters of sharp crystals that lean
// outwards, each as the ring gets to it. They shoot up: their clock (Vertex::when) runs kRingClock times as fast as the ring's. Metres from its middle; `free` says where one may stand, `ground` how high the ground is.
constexpr float kRingClock = 2.6f;
COLONY_API Mesh onRing(uint32_t seed, float radius, float speed, const std::function<bool(float x, float y)>& free, const std::function<float(float x, float y)>& ground);

}  // namespace colony::ice
