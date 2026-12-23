#pragma once

// Background birds (docs/design/birds.md). One set of rules for every kind of bird: they fly in, sit on tree tops and
// roofs, move on after a while and scatter from noise. Cosmetic only, never sim state and never saved: it lives in the sim
// plugin so that it builds and is tested without Unreal. Metres and real seconds, z above sea level.

#include <cstdint>
#include <vector>

#include "ColonySim/Api.h"
#include "ColonySim/Random.h"

namespace colony {

struct BirdSpot {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

// What the birds need to know of the map.
class COLONY_API BirdWorld {
public:
    virtual ~BirdWorld() = default;
    // The top of whatever stands at the point (ground, tree or roof).
    virtual float top(float x, float y) const = 0;
    // A place to sit between `nearest` and `farthest` metres of the point; false when a quick look finds none.
    virtual bool findPerch(Rng& rng, float x, float y, float nearest, float farthest, BirdSpot& out) const = 0;
    // The tree or roof is still there.
    virtual bool holds(const BirdSpot& spot) const = 0;
};

// A kind of bird (assets/bird_art.json).
struct BirdKind {
    float cruise = 11.0f;       // metres a second
    float beatSeconds = 0.34f;  // one wingbeat
    int flyPoses = 14;          // poses of one wingbeat
    int glidePose = 4;          // the one with the wings held out
    int sitPoses = 3;           // sitting still, looking left, looking right...
};

enum class BirdMode : uint8_t { Sit, Fly };

struct Bird {
    BirdMode mode = BirdMode::Fly;
    BirdSpot at;                // its feet
    float heading = 0.0f;       // radians, 0 along +x, turning towards +y
    float pitch = 0.0f;         // nose up
    float bank = 0.0f;          // leaning into a turn towards +y
    int pose = 0;               // of its wingbeat when it flies, of its sitting poses when it sits
    float speed = 0.0f;
    float climb = 0.0f;
    BirdSpot goal;
    bool landing = false;       // the goal is a perch
    float wait = 0.0f;          // sitting: until it moves on; flying: until it looks for another perch
    float look = 0.0f;          // sitting: until it turns its head
    float fear = 0.0f;          // seconds it still stays away
    float startle = -1.0f;      // sitting: until it takes off in fright; below 0 it isn't frightened
    BirdSpot noise;             // what frightened it, and how far that reaches
    float noiseRange = 0.0f;
    float beat = 0.0f;          // share of the wingbeat
    float stroke = 1.0f;        // seconds left of flapping (above 0) or gliding (below 0)
};

class COLONY_API BirdFlock {
public:
    explicit BirdFlock(const BirdKind& kind, uint64_t seed) : kind_(kind), rng_(seed) {}

    // `most` birds around the viewer; when `rest` (night, a storm) they find a perch and stay on it.
    void step(float seconds, float eyeX, float eyeY, int most, bool rest, const BirdWorld& world);
    // Every bird within `range` metres takes off and flies away from the noise.
    void scare(float x, float y, float range);

    const std::vector<Bird>& birds() const { return birds_; }
    const BirdKind& kind() const { return kind_; }

private:
    void arrive(Bird& bird, float eyeX, float eyeY, const BirdWorld& world);
    void sit(Bird& bird, float seconds, bool rest, const BirdWorld& world);
    void fly(Bird& bird, float seconds, float eyeX, float eyeY, const BirdWorld& world);
    void takeOff(Bird& bird);
    void flee(Bird& bird);
    bool choosePerch(Bird& bird, float eyeX, float eyeY, const BirdWorld& world);

    BirdKind kind_;
    Rng rng_;
    std::vector<Bird> birds_;
    float untilNext_ = 0.0f;
};

}  // namespace colony
