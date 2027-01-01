#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/EggLaying.h"
#include "ColonySim/FlightPose.h"

#include <array>

namespace colony {

// How a woman of an egg-laying race lays one (docs/design/egg-laying.md "The motion"): trousers off, down into a squat, three pushes,
// relief, a look at what lies there, up and dressed again. One motion for every race that lays. Cosmetic and plain C++, as the
// flight's pose is, in the same frame and for the same bodies. The body only: wings and tail rest by their own rules (RestPose.h).

struct EggPoseIn {
    EggPhase phase = EggPhase::None;
    float share = 0.0f;    // how far through the phase, 0 to 1
    float time = 0.0f;     // seconds, of any clock that runs on
    float legs = 1.0f;     // as in FlightPoseIn, from here on
    float shin = 1.0f;
    float heel = 0.0f;
    float toes = 0.0f;
    bool human = false;
    bool onBed = false;    // a bird's long toes then point straight on: turned out they reach over the edge and into a hospital bed's rail
    float room = 0.0f;     // metres from her feet up to what hangs over her (a canopy), at height 1; 0: open. Too low, she stays bent
};

// Her face, 0 to 1, and what she wears.
struct EggLook {
    bool bare = false;     // the trousers are off
    float strain = 0.0f;   // eyes shut, teeth together
    float relief = 0.0f;   // the brow smooths out, the mouth opens for a long breath
    float down = 0.0f;     // she looks at the ground beneath her
};

COLONY_API void eggPose(const EggPoseIn& in, FlightPose& pose, EggLook& look);

// Where the egg comes out, from the point under her feet in the pose's frame, and how fast it leaves (metres, metres a second).
// From there on it is a loose thing (loose-things.md).
COLONY_API void eggStart(const EggPoseIn& in, PoseVec& at, PoseVec& speed);

// Up onto the bed and down off it again: one foot up, then the other, the soles never through the mattress or its edge. `at`: how far
// she is over the edge, metres (below 0: still before it); `rise`: the mattress over the floor. She walks the way she faces.
struct EggStep {
    float at = 0.0f;
    float rise = 0.45f;
    bool down = false;     // she is on her way off
};
inline constexpr float kEggStepReach = 0.42f;  // metres before and behind the edge that the step takes
// Before the edge of a high bed it takes more: the knee has to come up out in front of her, not under her.
COLONY_API float eggStepBefore(float rise);

// How high over the floor she is carried there.
COLONY_API float eggStepLift(const EggStep& step);
// The body on that step (its feet's point is at that height). `in`: her build.
COLONY_API void eggStepPose(const EggPoseIn& in, const EggStep& step, FlightPose& pose);

}  // namespace colony
