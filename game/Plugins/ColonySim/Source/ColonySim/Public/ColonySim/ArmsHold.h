#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/FlightPose.h"

#include <array>

namespace colony {

// Somebody carried in both arms across the chest, one arm under the back and one under the knees (docs/design/flight.md "In its
// arms"): how the one carried lies and where the hands go, worked out from how big the two bodies are, so that a small carrier
// with a huge body and the other way round clear each other by the same rule. For any carrier whose back is not free: people with
// wings, in the air and on foot. Frame and rig as FlightPose.h, in the carrier's own metres (its size taken out). Cosmetic.

// Where the chest is that carries: its turn away from rest, and the joint of spine_03.
struct HoldChest {
    PoseTurn turn;
    PoseVec at;
};

struct ArmsHold {
    std::array<PoseTurn, kPoseBones> bone{};  // each bone's whole turn of the one carried, as FlightPose::bone
    PoseVec hips;                             // their pelvis
    float size = 1.0f;                        // their size against the carrier's: their bones are this much longer
    std::array<PoseVec, 2> wrist{};           // the carrier's wrists (left, right)...
    std::array<PoseVec, 2> elbow{};           // ...and the way its elbows point
    PoseVec joint(int bone) const;            // where a joint of the one carried is
};

// `share`: 0 lying on the ground before the carrier's feet (`ground`: how high that is), 1 held; up to kHoldTouch the carrier
// only goes down on its knees for them. `time`: seconds of any clock, for
// the little a hanging leg and head move. `limp`: 1 for one who is out cold, 0 for one who holds on.
COLONY_API void armsHold(const HoldChest& chest, const HoldBody& carrier, const HoldBody& held, float share, float ground, float time, float limp,
                         ArmsHold& out);

// Bends an arm of the rig (side 0 left, 1 right) so that its wrist comes to `wrist`, its palm up: the upper arm's and the
// forearm's whole turns and the hand's, from the shoulder's joint `at`. As far as it reaches.
COLONY_API void armsReach(int side, const PoseVec& at, const PoseVec& wrist, const PoseVec& elbow, const PoseVec& palm, PoseTurn& upper, PoseTurn& fore,
                          PoseTurn& hand);

}  // namespace colony
