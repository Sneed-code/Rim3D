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
    std::array<PoseVec, 2> elbow{};           // ...the way its elbows point...
    std::array<PoseVec, 2> palm{};            // ...the way each palm looks, square into whom it holds, and its fingers, flat along them
    std::array<PoseVec, 2> fingers{};
    PoseVec away{0.0f, -1.0f, 0.0f};          // from the chest that carries to the one carried
    int hangs = 0;                            // which of their arms hangs down (the other lies on the belly)
    PoseVec joint(int bone) const;            // where a joint of the one carried is
};

// How somebody lay before they were taken up: any way at all. `eased` is set once they are up. Kept from the moment the carrier starts for as long as it has them.
struct COLONY_API HoldFrom {
    bool on = false;
    bool mirrored = false;  // their head goes to the carrier's right shoulder, the nearer one, not to the left
    std::array<PoseTurn, kPoseBones> bone{};
    PoseVec hips;
    bool eased = false;     // that is over: they have been up in its arms, and are laid down flat, not as they lay
    float nearest = 1.0f;   // metres from the carrier's feet to the nearest part of them before it
    float room() const;     // how far the carrier steps back to kneel before them, metres
    // Bones as whole turns, the pelvis in the carrier's frame as it starts, and their size against the carrier's.
    void lay(const std::array<PoseTurn, kPoseBones>& bones, const PoseVec& at, float size);
};

// What hangs loose from somebody carried (sneed 2026-12-25: never a rigid doll): the head, both arms and the legs under the knees
// have weight. They swing after whatever their carrier does, each as far as its joint goes, settle, and never swing in against
// the carrier. Kept for one body from the first touch on; every time it is drawn, after armsHold. Cosmetic.
class COLONY_API HoldSway {
public:
    static constexpr size_t kLinks = 12;
    void start() { *this = HoldSway{}; }
    // `moved` (metres) and `turned` (radians, to the left): how the carrier's own frame went over the ground since the last time,
    // seen in the frame as it was then.
    void step(const PoseVec& moved, float turned, float ground, float limp, float seconds, ArmsHold& hold);

private:
    struct Link {
        PoseVec way;    // where it points
        PoseVec spin;   // how fast it swings about its joint
        PoseVec at;     // the joint and its speed the last time
        PoseVec speed;
    };
    bool started_ = false;
    std::array<Link, kLinks> link_{};
};

// `share`: 0 lying on the ground before the carrier's feet (`ground`: how high that is), 1 held; up to kHoldTouch the carrier
// only goes down on its knees for them, up to kHoldFlat they are eased onto their back from `from` (null: they lie so already).
// `time`: seconds of any clock, for
// the little a hanging leg and head move. `limp`: 1 for one who is out cold, 0 for one who holds on.
COLONY_API void armsHold(const HoldChest& chest, const HoldBody& carrier, const HoldBody& held, float share, float ground, float time, float limp,
                         const HoldFrom* from, ArmsHold& out);

// Bends an arm of the rig (side 0 left, 1 right) so that its wrist comes to `wrist`, its palm and fingers as asked: the upper arm's and the
// forearm's whole turns and the hand's, from the shoulder's joint `at`. As far as it reaches.
COLONY_API void armsReach(int side, const PoseVec& at, const PoseVec& wrist, const PoseVec& elbow, const PoseVec& palm, const PoseVec& fingers,
                          PoseTurn& upper, PoseTurn& fore, PoseTurn& hand);

}  // namespace colony
