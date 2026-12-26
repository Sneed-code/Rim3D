#pragma once

#include "ColonySim/Api.h"

namespace colony::climb {

// How anything comes up out of a hole in the ground (docs/design/void-rift.md "Climbing out"): one rule for every body there is.
//
// It hangs in the dark with its nose up. One hand comes over the edge and slaps down, then the other; it heaves itself up in
// three pulls, sagging a little after each; what legs it has behind come over the edge one after the other, and it ends standing
// exactly as it stands anywhere. A function of how far it is and nothing else: no state, so it can be seen, shot at, saved and
// loaded at any moment. The sim lifts its hitboxes by it, LegGait::climb sets the feet, Unreal and the previews draw it.

struct Body {
    float ahead = 0.0f;     // share of its way out of the hole still to go: -1 where it hangs, 0 where it will stand
    float rise = 0.0f;      // share of the depth it hangs at: -1 at first, 0 standing (a little over that as it heaves itself out)
    float pitchDeg = 0.0f;  // nose up
    float rollDeg = 0.0f;   // its left side up
};

// `u`: 0 as it starts to 1 as it stands. `floats`: it has no legs to climb with, and rises instead, turning (`rollDeg` stays 0).
COLONY_API Body bodyAt(float u, bool floats = false);

// Degrees a floating thing still has to turn to face where it is going.
COLONY_API float turnAt(float u);

// Where one leg is in its way out. `row`: 0 the foremost pair to 1 the last; `right`: which side.
struct Leg {
    enum class At { Hangs, Reaches, Holds, Steps, Stands };
    At at = At::Hangs;      // under it in the dark; on the way to the edge; holding on to the edge; on to its own place; there
    float part = 0.0f;      // 0 to 1 through Reaches or Steps
};
COLONY_API Leg legAt(float u, float row, bool right);

}  // namespace colony::climb
