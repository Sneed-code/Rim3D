#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Flight.h"

#include <array>
#include <cstdint>
#include <memory>

namespace colony {

class DefDatabase;

// How a flyer with a person's body and wings on its back is drawn in the air (docs/design/flight.md "The pose"): every bone
// worked out by rule from how it flies (its speed, slope, bank and beat), with real motion capture laid over it for a kick or
// a blow. Cosmetic: the sim never reads it. Plain C++, so the game, the preview films and any other engine use the same.
//
// All places are in metres and all turns are away from how the body stands at rest (the creator's rig: arms half down), in
// the body's own frame: x to its left, y behind it, z up. The body faces -y.

enum class PoseBone : uint8_t {
    Pelvis, Spine1, Spine2, Spine3, Neck, Head,
    ClavicleL, UpperArmL, LowerArmL, HandL, ThighL, CalfL, FootL, BallL,
    ClavicleR, UpperArmR, LowerArmR, HandR, ThighR, CalfR, FootR, BallR,
};
inline constexpr int kPoseBones = 22;
// The rig's name for a bone ("thigh_l").
COLONY_API const char* poseBoneName(int bone);
// The bone it hangs from, -1 for the pelvis.
COLONY_API int poseBoneParent(int bone);

struct PoseVec {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

// A turn (a unit quaternion).
struct COLONY_API PoseTurn {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;

    PoseTurn operator*(const PoseTurn& o) const;  // o first, then this
    PoseTurn back() const { return PoseTurn{-x, -y, -z, w}; }
    PoseVec turn(const PoseVec& v) const;
};

// One wing: three arm bones, eight feather guides, and the outer half of each guide (tools/harpy/wings.py BONES).
inline constexpr int kWingBones = 19;
// The wing mesh's name for one, without its side ("quill_0").
COLONY_API const char* wingBoneName(int bone);
struct WingPose {
    std::array<PoseVec, kWingBones> at{};     // from the wing's root on the back
    std::array<PoseTurn, kWingBones> turn{};  // the bone's own axes: x across it, y along it, z its upper side
};

struct FlightPoseIn {
    FlightPhase phase = FlightPhase::Fly;
    float seconds = 0.0f;  // in this phase
    float lift = 10.0f;    // metres over what is under it
    float slope = 0.0f;    // radians its path climbs (negative: down)
    float bank = 0.0f;     // radians, right wing down
    float pitch = 0.0f;    // FlightSystem::pitchOf
    float flap = 0.0f;
    float beat = 0.0f;
    float spread = 1.0f;
    // Seconds from the blow of a dive: before it negative, after it positive; -100 when there is none.
    float blow = -100.0f;
    FlightAttack attack = FlightAttack::None;
    float carries = 0.0f;  // 0 to 1: someone hangs from its feet
    float armed = 0.0f;    // 0 to 1: a weapon in its right hand
    float legs = 1.0f;     // its legs' length, times the rig's
    float heel = 0.0f;     // metres its heels stand off the ground at rest
    // The soft flight (flight.md "Soft flight"): the beat rolls out along the wing as a wave and the body hangs loose under
    // it. False: the first flight, to the last bit. Whoever draws it soft keeps its own slower beat (softBeat) for `beat`,
    // and `time` for the slow drift of the limbs.
    bool soft = false;
    float time = 0.0f;  // seconds, of any clock that runs on
};

// The soft flight's beat `seconds` later (0 to 1, like FlightPoseIn::beat): about two thirds of the sim's, whose own is
// what her sounds and her strength go by.
COLONY_API float softBeat(float beat, float flap, float seconds);

struct FlightPose {
    std::array<PoseTurn, kPoseBones> bone{};  // each bone's whole turn (not against its parent)
    PoseVec hips;                             // the pelvis from the point under its feet, metres
    std::array<PoseVec, 2> foot{};            // where the ankles are, the same way (left, right)
    std::array<WingPose, 2> wing{};           // left, right; the right one as if it were a left one, to be mirrored
    float toes = 0.0f;                        // -1 spread wide to 1 closed
};

class COLONY_API FlightPoser {
public:
    explicit FlightPoser(const DefDatabase& defs);
    ~FlightPoser();
    FlightPoser(const FlightPoser&) = delete;
    FlightPoser& operator=(const FlightPoser&) = delete;

    void pose(const FlightPoseIn& in, FlightPose& out) const;
    // The wings as they are built: spread flat, for the turn away from it.
    static const WingPose& wingAtRest();
    // On the ground: folded behind the back (0) to pulled in tight (1).
    static void foldedWing(float tight, WingPose& out);
    // Where a bone's joint is on the rig at rest, metres.
    static PoseVec jointAtRest(int bone);

private:
    struct Take;
    std::unique_ptr<Take> kick_;
    std::unique_ptr<Take> swing_;
};

// What the sim shows of a flyer, as the pose wants it.
struct ThingView;
COLONY_API FlightPoseIn flightPoseIn(const ThingView& view);
// The same between two steps, `t` of the way from `before` to `now`.
COLONY_API FlightPoseIn flightPoseBetween(const ThingView& before, const ThingView& now, float t);

}  // namespace colony
