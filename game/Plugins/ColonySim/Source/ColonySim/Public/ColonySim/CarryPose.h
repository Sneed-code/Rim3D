#pragma once

#include <vector>

#include "ColonySim/Api.h"
#include "ColonySim/ArmPose.h"

namespace colony::carrypose {

// A limp body on somebody's back (docs/design/pawn-carry.md), whatever the two bodies' sizes and builds.
//
// - `fitBacks` lays one drawn back flush on the other: it tips the carried body, slides it a little along the spine and
//   lets its own back curl to the back under it, as a limp body does. Straight backs left a man's shoulder blades to hold
//   the small of his back 4 to 5 cm off (PC runs of 2026-12-26).
// - `armAside` keeps the carrier's swinging elbows out of the legs that hang on its back.
//
// Plain geometry, no Unreal.

using arm::V3;

// A point of a drawn back in the carrier's own frame (cm): up its spine, to its right, and out behind it.
struct BackPoint {
    float up = 0.0f;
    float right = 0.0f;
    float back = 0.0f;
};

struct BackFitInput {
    std::vector<BackPoint> carrier;  // its back from the hips up, a worn pack included
    std::vector<BackPoint> pack;     // the pack alone, empty without one
    std::vector<BackPoint> body;     // the carrier's back without the pack (only read with one)
    std::vector<BackPoint> carried;  // the carried back below its shoulders
    // Joints of the carried spine (right is not used): the chest it tips about, and where its back bends.
    BackPoint chest;
    BackPoint waist;     // spine_01
    BackPoint loins;     // spine_02
    BackPoint shoulders; // spine_04
    float curl = 0.0f;   // how far its back is curled already (degrees), so all fits together stay in range
    float slide = 0.0f;  // and how far it has slid up already (cm)
};

struct BackFit {
    bool ok = false;
    // The move that lays it flush: turn about the carrier's right by `tilt` degrees at the chest (positive: the head
    // towards the carrier), then `slide` cm up and `push` cm out; and the change of its curl (positive: bent forward).
    float tilt = 0.0f;
    float curl = 0.0f;
    float slide = 0.0f;
    float push = 0.0f;
    float gap = 0.0f;  // the mean gap then
    int cells = 0;
    // As it lies now, before the move: the press over all but the deepest 5% of the grid, the deepest, the mean gap (cm).
    float pressNow = 0.0f;
    float deepestNow = 0.0f;
    float gapNow = 0.0f;
};

inline constexpr float kCurlMost = 15.0f;   // degrees either way, all fits together
inline constexpr float kSlideMost = 4.0f;   // cm up from where the shoulders were put
inline constexpr float kTiltMost = 18.0f;   // degrees either way, one fit
// How the curl is shared: the waist and the loins below the chest, the shoulders above it.
inline constexpr float kCurlWaist = 0.35f;
inline constexpr float kCurlLoins = 0.35f;
inline constexpr float kCurlShoulders = 0.30f;

COLONY_API BackFit fitBacks(const BackFitInput& in);

// One of the carried body's hanging legs, and how near an arm bone's own line may come to its line.
struct Limb {
    V3 a;
    V3 b;
    double room = 0.0;
};

struct ArmAside {
    V3 elbow;
    V3 wrist;
    double degrees = 0.0;  // how far the arm turned at the shoulder
};
inline constexpr double kArmAsideMost = 30.0;

// The carrier's arm swings as it always does, but the legs on its back are in the way of an elbow swinging behind: the
// whole arm gives way at the shoulder towards `aside` (outward and a little ahead) by just enough, at most kArmAsideMost.
COLONY_API ArmAside armAside(const V3& shoulder, const V3& elbow, const V3& wrist, const V3& aside, const std::vector<Limb>& limbs);

// The closest two points of two segments, as shares along each; returns their distance.
COLONY_API double segmentDistance(const V3& a0, const V3& a1, const V3& b0, const V3& b1, double& s, double& t);

}  // namespace colony::carrypose
