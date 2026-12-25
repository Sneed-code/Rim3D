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

}  // namespace colony
