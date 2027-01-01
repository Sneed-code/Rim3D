#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace colony::cold {

// The way a blast of icy wind goes (docs/design/abilities.md "Cone of cold", sneed 2026-12-25): dense, heavy air thrown out of a
// slightly narrower mouth. It meets walls, things and people, splashes back off them and runs along them, slows, sinks and rolls
// over the ground; behind something solid it is quiet. A few hundred parcels of air, each a straight flight between knocks, so that
// the same seed gives the same blast on every machine. The sim freezes what they touch, and the ice on screen grows where they
// strike, so what is seen and what is done are one. Plain C++, no map: the caller says what is in the way. Metres, seconds.

struct Vec {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

struct Numbers {
    float reach = 8.0f;        // metres from the mouth, whichever way it went
    float mouth = 0.55f;       // half as wide as it comes out
    float wide = 1.05f;        // half as wide as it is at its reach
    float speed = 38.0f;       // as it comes out
    float seconds = 0.42f;     // how long it blows
    int parcels = 280;
    float bounce = 0.22f;      // of the speed into a surface comes back
    float splash = 0.55f;      // of it runs out along the surface
    float rub = 0.78f;         // of the speed along the surface is kept
    float sink = 3.4f;         // m/s2: cold air is heavy
    float slowest = 1.4f;      // slower than this it has mixed with the air and is gone
};

struct Parcel {
    Vec at, speed;
    float cold = 1.0f;   // 1 to 0
    float gone = 0.0f;   // metres flown
    int knocks = 0;
    Entity last = kNoEntity;  // the body it met last: it slides off it, not into it again at once
};

// What a parcel met on a stretch.
struct Met {
    float t = 1.0f;      // 0 to 1 along it
    Vec at, normal;
    Entity thing = kNoEntity;
    bool pawn = false;
};
using Meets = std::function<bool(const Vec& from, const Vec& to, Entity last, Met& met)>;

// Ice grows here: a parcel struck a surface.
struct Strike {
    Vec at, normal, way;  // way: along the wind as it came, 1 long
    float cold = 0.0f;    // how much, 0 to 1
    float hard = 0.0f;    // how fast it struck, m/s
    Entity thing = kNoEntity;  // what stands there, if not ground or rock
    bool pawn = false;
};

class COLONY_API Stream {
public:
    Stream() = default;
    Stream(const Numbers& numbers, const Vec& mouth, const Vec& way, uint64_t seed);

    // One step on. While it blows it comes out of `mouth` (the hands move). Each stretch flown is told to `passes`.
    void step(float dt, const Vec& mouth, bool blowing, const Meets& meets, std::vector<Strike>& strikes,
              const std::function<void(const Parcel& p, const Vec& from)>& passes);
    bool over() const { return parcels_.empty() && (out_ >= numbers_.parcels || stopped_); }
    const std::vector<Parcel>& parcels() const { return parcels_; }
    const Vec& way() const { return way_; }
    const Vec& start() const { return start_; }
    float age() const { return age_; }

    // Everything there is of it, for saves and hashes (the numbers come from the def again).
    struct Saved {
        Vec start, way;
        uint64_t seed = 0;
        float age = 0.0f;
        int out = 0;
        bool stopped = false;
        std::vector<Parcel> parcels;
    };
    Saved save() const { return Saved{start_, way_, seed_, age_, out_, stopped_, parcels_}; }
    void restore(const Numbers& numbers, const Saved& saved);

private:
    float chance(int parcel, int what) const;  // 0 to 1, always the same for the same parcel

    Numbers numbers_;
    Vec start_, way_{1.0f, 0.0f, 0.0f};
    uint64_t seed_ = 0;
    float age_ = 0.0f;
    int out_ = 0;  // parcels let out so far
    bool stopped_ = false;
    std::vector<Parcel> parcels_;
};

}  // namespace colony::cold
