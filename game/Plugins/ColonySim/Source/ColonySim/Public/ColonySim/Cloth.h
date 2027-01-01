#pragma once

#include "ColonySim/Api.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace colony::cloth {

// One rule for every loose cloth (docs/design/cloth.md): flags, banners, awnings, tarps, curtains, washing, tents, capes and
// coat skirts. A piece says what it is made of (Fabric) and how it hangs (Hang); folds, sag, creases and flutter all follow
// from those by simulation. The same solver makes the motion pictures the far pieces play and moves the near ones live, so the
// two match. Cosmetic: no sim state, nothing in the sim reads it. Plain C++ so it is tested without Unreal.
// Metres, seconds, kilograms. A piece's own frame: x across, y towards its back (its front looks along -y), z up.

struct Vec {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

struct Fabric {
    std::string name;
    float weight = 0.2f;      // kg per square metre, dry
    float bend = 5e-5f;       // bending stiffness, N m: how large its folds are
    float shear = 60.0f;      // N per metre: how easily it skews
    float stretch = 2.0e4f;   // N per metre
    float air = 1.0f;         // how much of the wind it stops (1 dense, 0.5 net)
    float soak = 0.8f;        // kg of water per kg of cloth when soaked
    float crease = 0.3f;      // 0 to 1: how well it keeps the folds it was stored in
    float tear = 900.0f;      // N per metre of cut edge before it rips further
    float thickness = 0.004f; // what it keeps clear of things by
};

// Where a cloth is held. `side` is the edge it is on: Top, Bottom, Left, Right, or Line, a row across at `at` (0 top, 1 bottom).
enum class Side : uint8_t { Top, Bottom, Left, Right, Line };
struct Hold {
    Side side = Side::Top;
    float from = 0.0f, to = 1.0f;  // along the edge
    float every = 0.0f;            // 0: held all along; else only every so many metres (rings, pegs, eyelets), ends included
    float at = 0.5f;
};

// Rips run along the threads, from an edge inward.
struct Rip {
    bool down = true;   // along the height (else along the width)
    float at = 0.5f;    // where across the other way
    float from = 0.0f, to = 0.2f;
};

enum class Lie : uint8_t {
    Down,   // hangs in the x-z plane
    Out,    // from the top edge out to the front (-y), falling by `drop`: awnings, tarps
    Over,   // laid flat over what is under it and let fall: covers
};

struct Hang {
    std::string name;
    std::string fabric;
    float width = 1.0f, height = 1.0f;
    Lie lie = Lie::Down;
    std::vector<Hold> holds;
    std::vector<Rip> rips;
    float drop = 0.0f;       // Lie::Out: how much lower the far edge is
    float slack = 0.0f;      // how much longer than its frame it is (0.03: 3 %)
    float gather = 1.0f;     // how wide it hangs against how wide it is (0.5: a curtain in deep pleats)
    float sag = 0.0f;        // how far its rope hangs down in the middle
    float rod = 0.0f;        // kg per metre sewn into its bottom edge
    float valance = 0.0f;    // Lie::Out: the last part of the height hangs down free past the front bar
    float wall = -1.0f;      // a wall this far behind it (below 0 none)
    float tie = 0.0f;        // Lie::Over: a rope round it at this height, once it has fallen (0 none)
    bool swivel = false;     // turns about its left edge to fly downwind (a flag on a pole)
    bool mirror = true;      // the wind may take it either way
    bool bulky = false;      // folds meet each other: keep it out of itself (offline only)
    std::vector<Vec> boxes;  // Lie::Over: pairs of middle and half size
};

// Where the point (u, v) of a cloth is when it is stretched flat on its frame.
COLONY_API Vec flatOf(const Hang& hang, float u, float v);

struct Capsule {
    Vec a, b;
    float ra = 0.1f, rb = 0.1f;
};
struct Box {
    Vec middle, half;
    float round = 0.02f;
};
// Cloth stays on the side the normal points to.
struct Plane {
    Vec normal{0.0f, 0.0f, 1.0f};
    float offset = 0.0f;
};

// A rounded thing of any outline, as a torn piece of a body: how far out it goes by the turn round its own upright axis and
// the height along that. Cloth rests on it and hangs over its ends.
struct Lump {
    Vec middle;
    Vec x{1.0f, 0.0f, 0.0f}, y{0.0f, 1.0f, 0.0f}, z{0.0f, 0.0f, 1.0f};
    int around = 0, along = 0;
    float low = 0.0f, high = 0.0f;  // along z
    std::vector<float> radius;      // around x along, from low to high
};

struct Shapes {
    std::vector<Capsule> capsules;
    std::vector<Box> boxes;
    std::vector<Plane> planes;
    std::vector<Lump> lumps;
};

// Moving air of its own on top of the wind: a blast, a rotor, a car or a runner going by. `out` blows away from `at`, `along` one way; full
// within half its radius, nothing at its edge. Whoever makes it lets it die down (Gusts below).
struct Gust {
    Vec at;
    Vec along;           // m/s
    float out = 0.0f;    // m/s
    float radius = 1.0f; // metres
};

// The wind a cloth feels: a steady part and eddies carried along by it. Repeats every `period` seconds when that is above 0.
struct Wind {
    Vec velocity;              // m/s
    float eddies = 0.35f;      // their speed against the steady part's
    float period = 0.0f;
    uint32_t seed = 1;
    std::vector<Gust> gusts;
};
// A blow or a bullet: what lies within `radius` of `at` moves off at up to `speed` (m/s), once.
struct Blow {
    Vec at, speed;
    float radius = 0.2f;
};
// What stirs the cloth of a place besides the wind and the bodies: gusts while they last, blows since the last step. World.
struct Stir {
    std::vector<Gust> gusts;
    std::vector<Blow> blows;
};
COLONY_API Vec windAt(const Wind& wind, const Vec& at, float time);

// Metres per second at the weather's strength 1: UWindSubsystem's 6, less what houses and ground take from it down here.
constexpr float kWindMetres = 4.2f;

// How a worn cloth sits. `slack`: how much longer its threads are than its place on the body, so it sags and wrinkles (0.03: 3 %).
// `inner`: how far it can be pressed in under its own place before the body stops it (below 0: only the shapes given stop it).
struct Fit {
    float slack = 0.0f;
    float inner = -1.0f;
    float keep = 1.0f;  // the share of its sewn roundness it keeps of itself (0: limp, it lies flat where it can)
};

class COLONY_API Sheet {
public:
    // A hung piece, flat in its frame, on a grid of cols x rows points.
    void hang(const Hang& hang, const Fabric& fabric, int cols, int rows, uint32_t seed);
    // A worn piece: its points as the body carries them, and how far each may leave that (0: sewn on). Rows run down.
    void wear(const std::vector<Vec>& worn, const std::vector<float>& reach, const Fabric& fabric, int cols, int rows, bool round, const Fit& fit = {});

    // Tears a worn piece (Rip as in Hang; u along its columns, v down its rows). What was torn stays torn.
    void rip(const Rip& rip);
    // Gives a worn piece other reaches while it is worn: 0 holds a point where it is carried, much lets it go.
    void loosen(const std::vector<float>& reach);
    // Moves all of it at once, as when what carries it moves on and the cloth stays where it is.
    void shift(const Vec& by);
    // Whether the thread from (i, j) to (i + 1, j) is gone.
    bool torn(int i, int j) const { return cut(i, j, true); }

    // Worn from here on, lying where the body has it: it was cut (its threads' lengths) as `wear` was given it.
    void begin(const std::vector<Vec>& worn);
    // Where the body carries a worn piece now.
    void carry(const std::vector<Vec>& worn);
    // Puts the points somewhere, moving at `velocity` (empty: still).
    void place(const std::vector<Vec>& points, const std::vector<Vec>& velocity);

    // A rope round it at this height: what is there stays there.
    void tie(float z);

    // Which way and how hard it is pulled down, m/s2: turned and lessened for cloth on something that tumbles.
    void pull(const Vec& gravity) { gravity_ = gravity; }
    // A blow, a bullet, a brush: what lies within `radius` of `at` moves off at up to `speed` (m/s).
    void knock(const Vec& at, const Vec& speed, float radius);
    // The speed of its fastest point against where it is carried, m/s: near 0 it lies still and needs no more steps.
    float fastest() const;
    // Takes speed out of it all: what has lain a while creeps to its rest instead of trembling on.
    void calm(float share);

    // `was`: where the capsules of `shapes` were at the start of this step, one for one; they sweep on from there and drag along what they touch.
    void step(float seconds, float time, const Wind& wind, const Shapes& shapes, float wet, int substeps, const std::vector<Capsule>* was = nullptr);

    int cols() const { return cols_; }
    int rows() const { return rows_; }
    const std::vector<Vec>& points() const { return p_; }
    const std::vector<Vec>& speeds() const { return v_; }
    const std::vector<uint8_t>& held() const { return held_; }
    // The points when it is flat in its frame.
    const std::vector<Vec>& flat() const { return flat_; }
    const Shapes& own() const { return own_; }
    std::vector<Vec> normals() const;
    // The longest stretch of any thread against its rest length (1: none).
    float worstStretch(float share = 1.0f) const;
    // The pull on the threads at a point, N per metre: where it would rip.
    std::vector<float> strain() const;

private:
    struct Link {
        int a = 0, b = 0;
        float rest = 0.0f;
        float give = 0.0f;  // compliance
    };
    struct Bend {
        int a = 0, m = 0, b = 0;
        float rest = 0.0f;
        float give = 0.0f;
    };
    struct Tether {
        int point = 0, pin = 0;
        float most = 0.0f;
    };
    void build(float du, float dv, uint32_t seed, const std::vector<Rip>& rips);
    void tether(float du, float dv);
    void air(float time, const Wind& wind);
    void blow(float h);
    void collide(const Shapes& shapes);
    void sweep(const std::vector<Capsule>& from, const std::vector<Capsule>& to, float before, float share);
    void press(float share);
    void apart();
    void under();
    bool cut(int i, int j, bool down) const;
    int at(int i, int j) const { return j * cols_ + i; }

    int cols_ = 0, rows_ = 0;
    bool round_ = false;
    bool bulky_ = false;
    int bar_ = 0;  // the row on the front bar of an awning, whose last part hangs free (0: none)
    float reachOwn_ = 0.0f;
    Fabric fabric_;
    Shapes own_;
    std::vector<Vec> air_;
    std::vector<Vec> p_, last_, v_, flat_, worn_, wornLast_;
    Fit fit_;
    Vec gravity_{0.0f, 0.0f, -9.81f};
    std::vector<Vec> outward_, low_, high_;
    float pressStep_ = 0.1f;
    bool backwards_ = false;
    std::vector<float> reach_, mass_, inverse_;
    std::vector<uint8_t> held_;
    std::vector<Link> links_;
    std::vector<Bend> bends_;
    std::vector<Tether> tethers_;
    std::vector<uint8_t> cutDown_, cutAcross_;
    float du_ = 0.1f, dv_ = 0.1f;
    float wetNow_ = -1.0f;
};

// data/defs/Rules/ClothRules.json, read once.
struct Rules {
    std::vector<Fabric> fabrics;
    std::vector<Hang> hangs;
    COLONY_API const Fabric* fabric(const std::string& name) const;
    int hang(const std::string& name) const;  // -1: none
};
COLONY_API bool readRules(const std::string& json, Rules& out, std::string& error);

}  // namespace colony::cloth
