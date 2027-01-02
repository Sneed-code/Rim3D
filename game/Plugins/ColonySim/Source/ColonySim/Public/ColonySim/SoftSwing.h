#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/ArmPose.h"

namespace colony::soft {

// How a soft, hanging part of a body (the breasts) moves with the body (docs/design/soft-body.md; sneed 2027-01-02: twice
// the movement, "more realistic with movement", and more of it the larger they are). Plain arithmetic, no Unreal; centimetres
// and seconds.
//
// A weight on a spring, carried by the body: what moves it is the body speeding up, slowing down, turning, stepping and
// landing. Steady movement doesn't: the damping works against the body's own speed. (It used to work against the world, so
// walking alone held them pressed back at their limit, where they could hardly swing.) The spring gets harder towards the
// limit, so nothing stops dead there.

using arm::V3;

struct Spring {
    double stiffness = 150.0;  // 1/s^2, up and down; firmer sideways and firmest in and out
    double damping = 5.5;      // 1/s
    double room = 8.0;         // cm, the farthest it is ever drawn from its place
};

struct Swing {
    V3 offset;     // from its place on the body, in world axes
    V3 velocity;   // against the body's
    V3 place;      // where that was last time
    V3 speed;      // and how fast it moved
    bool started = false;
};

// The breasts' mass against the default body's: the slider (-1 small, 0, 1 large, up to 2 for the largest) and the body's
// weight (-1 .. 1), which adds a little.
COLONY_API double breastMass(double size, double weight);
// Their spring for a looseness (0 firm .. 1 loose) and that mass: heavier is slower, settles later and swings further.
COLONY_API Spring breastSpring(double looseness, double mass);
// From the breast bone's start (at the breastbone) to the middle of the breast: to the side, ahead and up, in cm on a body
// whose shoulder joints are `shoulders` cm apart.
COLONY_API V3 breastMiddle(double shoulders, double mass);
// The ball that stands for a breast where arms and weapons are kept out of the body: its middle from the breast
// bone's start, in the caller's own space, and its radius. Shoulder joints left and right, `ahead` of unit length.
struct Ball {
    V3 middle;
    double radius = 0.0;
};
COLONY_API Ball breastBall(const V3& shoulderL, const V3& shoulderR, const V3& ahead, double mass, bool right);

// One frame: `place` is where the middle of the part would be without any swing, `ahead` and `up` the body's own directions
// (unit length). Returns how far to draw it from there. Any frame length; a jump of over half a metre starts afresh.
COLONY_API V3 swing(Swing& s, const Spring& spring, V3 place, V3 ahead, V3 up, double seconds);

}  // namespace colony::soft
