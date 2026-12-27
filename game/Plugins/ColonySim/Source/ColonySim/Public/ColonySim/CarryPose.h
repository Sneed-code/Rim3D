#pragma once

#include <string>
#include <vector>

#include "ColonySim/Api.h"
#include "ColonySim/ArmPose.h"

namespace colony::carrypose {

// A limp body on somebody's back (docs/design/pawn-carry.md), whatever the two bodies' sizes and builds.
//
// - `fitBacks` lays one drawn back flush on the other: it tips the carried body and slides it a little along
//   the spine, as one piece. (Its back also curled for a day: that closed 0.2 cm more over 36 pairs of bodies, but was
//   never drawn as worked out, and the fits after it never caught up: PC runs of 2026-12-27.)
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
    BackPoint chest;                 // the carried chest joint it tips about (right is not used)
    // Both heads as rounded lines (neck to head), and how near the two lines may come: thickness and some room to spare
    // (0: not looked at). A body tipped far over a pack laid its head on the carrier's.
    BackPoint head[2];               // the carrier's
    BackPoint carriedHead[2];
    float headApart = 0.0f;
    float slide = 0.0f;              // how far it has slid up already (cm), so all fits together stay in range
};

struct BackFit {
    bool ok = false;
    // The move that lays it flush: turn about the carrier's right by `tilt` degrees at the chest (positive: the head
    // towards the carrier), then `slide` cm up and `push` cm out.
    float tilt = 0.0f;
    float slide = 0.0f;
    float push = 0.0f;
    float gap = 0.0f;  // the mean gap then
    int cells = 0;
    bool lies = false;  // it lies well already: the move would hardly better it
    // As it lies now, before the move: the press over all but the deepest 5% of the grid, the deepest, the mean gap (cm).
    float pressNow = 0.0f;
    float deepestNow = 0.0f;
    float gapNow = 0.0f;
    float deepUp = 0.0f;  // where the deepest spot is (cm up the spine, to the right), and whether it is on the pack
    float deepRight = 0.0f;
    bool deepOnPack = false;
    float pushNow = 0.0f;  // how far out it would have to go, just as it lies, to press no more than it should (below 0: in)
    float headShortNow = 0.0f;  // how much the heads lack to `headApart` (0: enough), now and after the move
    float headShort = 0.0f;
};

inline constexpr float kSlideMost = 4.0f;   // cm up from where the shoulders were put
inline constexpr float kTiltMost = 18.0f;   // degrees either way, one fit (over a pack up to 54 towards the carrier)

COLONY_API BackFit fitBacks(const BackFitInput& in);

// Both backs as short lines for a log, from the top down: the height, then how far out (mm) the carrier's back comes and,
// after the bar, where the carried one begins, every 4 cm across from its left to its right ('.': nothing there).
COLONY_API std::vector<std::string> backsText(const BackFitInput& in);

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
