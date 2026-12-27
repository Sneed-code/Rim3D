#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/CastMotion.h"

#include <cstdint>
#include <vector>

namespace colony::cast {

// How a body hangs in the air while the flight spell holds it up (docs/design/abilities.md "Flight"; sneed 2026-12-27: "fly is like
// levitation"): nothing flaps and nothing kicks. It is weightless: the legs hang loose, one knee a little more bent than the other, it
// leans into the way it goes, the legs swing after it when it speeds up or stops, and it is never quite still. Before the ground the legs
// reach down for it. Cosmetic like CastMotion, on the same rig; casting and aiming lie over it.
struct FloatPose {
    float weight = 0.0f;   // 0: none of it, the animation as it is
    float tilt = 0.0f;     // degrees the whole body tips forward about its hips,
    float roll = 0.0f;     // and to its right
    float bend = 0.0f;     // degrees the back bends forward on top of that
    float bob = 0.0f;      // up, of the leg
    float hip[2] = {};     // left, right: degrees each thigh is ahead of the trunk's own line,
    float out[2] = {};     // and out from it
    float knee[2] = {};    // degrees it is bent
    float toe[2] = {};     // degrees the toes point down
    float nod = 0.0f;      // the face looks this far down from level
    float heed = 0.0f;
    ArmPose arm[2];        // in the trunk's own axes; weight 0 with something in the hands
    bool any() const { return weight > 0.001f; }
};

struct FloatInput {
    bool on = false;
    bool sinking = false;    // it lets them down
    bool armed = false;      // something in the hands: the arms are the weapon's
    float room = 10.0f;      // metres over what is under the feet
    float ahead = 0.0f, right = 0.0f, up = 0.0f;  // metres a second, along the body's own axes
    float left = 20.0f;      // seconds of the spell that are left
    float warn = 3.0f;       // under this many it falters
};

// One body's floating, step by step. Seconds are the sim's own.
class COLONY_API FloatMotion {
public:
    const FloatPose& step(const FloatInput& in, float seconds);
    const FloatPose& pose() const { return pose_; }
    bool over() const { return !pose_.any(); }

private:
    struct Spring {
        double at = 0.0, speed = 0.0;
        void toward(double to, double rate, double dt);
    };
    enum Channel { Weight, Tilt, Roll, Bend, HipL, HipR, OutL, OutR, KneeL, KneeR, ToeL, ToeR, Nod, Arms, HandX, HandY, HandZ, PalmX, PalmY, PalmZ, Curl, SpeedX, SpeedY, SpeedZ, Dip, Count };
    Spring s_[Count];
    FloatPose pose_;
    double clock_ = 0.0;
};

// What the spell lifts off the ground with them: grit and dead leaves under them come up slowly, turn in the air as if under water, and
// drop when they are left behind or it ends. Cosmetic; metres, z up; `floor` is what is under their feet.
struct LiftedBit {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;
    float ax = 0.0f, ay = 0.0f, az = 1.0f;  // it turns about this,
    float turn = 0.0f, spin = 0.0f;         // radians, radians a second
    float size = 0.02f;                     // its longest, metres
    float high = 0.5f;                      // how high over the floor it hangs
    float age = 0.0f;
    float floor = 0.0f;
    float shown = 1.0f;                     // 1 to 0 as it goes back into the ground it came from
    uint32_t kind = 0;                      // which look; a leaf when it is 0 modulo 3
    bool held = true;
};
class COLONY_API LiftedGrit {
public:
    static constexpr int kMost = 34;
    static constexpr int kGust = 20;  // and so many more for a moment, when they leave the ground and touch it
    void step(bool on, float x, float y, float floor, float room, float vx, float vy, float seconds);
    // Pressed away from under them: as they leave the ground (1) and as they are set down (less).
    void gust(float x, float y, float floor, float strong);
    const std::vector<LiftedBit>& bits() const { return bits_; }

private:
    float next(float low, float high);
    std::vector<LiftedBit> bits_;
    float due_ = 0.0f;
    uint32_t seed_ = 0x5bd1e995u;
};

}  // namespace colony::cast
