#pragma once

#include "ColonySim/Api.h"

#include <cstdint>

namespace colony {

// How a thing that isn't knocked over still answers a blow or a blast (docs/design/thing-jolt.md), one rule for all of
// them. Three ways, by what the thing is: what stands on the ground rocks on its edge and rattles still, what hangs from
// a ceiling swings from its hook, and what lies loose hops, tumbles and lands where the sim has it. All of it ends in
// exactly the place it started from. Cosmetic, no sim state, plain C++ so it is tested.
enum class JoltKind : uint8_t { Stands, Hangs, Loose };

struct JoltThing {
    JoltKind kind = JoltKind::Stands;
    float massKg = 20.0f;
    float width = 1.0f;   // metres, across the way it is pushed
    float height = 1.0f;  // of the thing; hanging: from the hook down
};

// Where it is drawn, from where it stands.
struct JoltPose {
    // Turned by `angle` radians so that its top (hanging: its foot) goes towards (axisX, axisY)...
    float angle = 0.0f;
    float axisX = 1.0f, axisY = 0.0f;
    float up = 0.0f;       // metres
    float alongX = 0.0f;   // metres, sideways
    float alongY = 0.0f;
    float turn = 0.0f;     // radians about its own upright (loose things)
};

class COLONY_API ThingJolt {
public:
    // A push towards (dx, dy) of `impulse` newton seconds (a bullet about 3, a club about 30, a shell near by hundreds).
    void push(const JoltThing& thing, float dx, float dy, float impulse, uint32_t seed);
    // Loose: it comes down onto its place from `height` metres up, starting (dx, dy) metres to the side.
    void drop(const JoltThing& thing, float height, float dx, float dy, uint32_t seed);
    // A steady wind (m/s) on something that hangs; it swings about a small lean. 0 lets it come to rest.
    void wind(float dx, float dy, float mps);

    void step(float seconds);
    bool still() const { return still_; }
    JoltPose pose() const;

private:
    JoltThing thing_;
    // Standing and hanging: the turn towards x and y (radians) and its speed.
    float ax_ = 0.0f, ay_ = 0.0f;
    float vx_ = 0.0f, vy_ = 0.0f;
    float windX_ = 0.0f, windY_ = 0.0f;
    float clock_ = 0.0f;
    // Loose: a flight worked out when it starts, bounces and all, so it ends in its place.
    float flight_ = 0.0f;     // seconds of the first arc
    float rise_ = 0.0f;       // its start height (dropped) or its peak (hopping), metres
    bool dropped_ = false;
    float fromX_ = 0.0f, fromY_ = 0.0f;
    float tumble_ = 0.0f;     // whole turns about the way it goes
    float spin_ = 0.0f;       // radians about its upright at the start
    bool still_ = true;
};

}  // namespace colony
