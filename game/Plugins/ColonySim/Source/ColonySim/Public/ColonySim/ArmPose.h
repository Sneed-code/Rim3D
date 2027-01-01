#pragma once

#include "ColonySim/Api.h"

namespace colony::arm {

// Arms on weapons without broken joints (docs/design/weapon-hold.md, "Arms that can't bend wrong"; sneed 2026-11-19:
// "the arms cannot be messed up, like unnatural bends in hands, forearms or otherwise").
//
// Plain geometry, no Unreal: Unreal's hand IK (FMakeHumanArmsNode) solves every arm through these, and the smoke test
// measures every drawn arm with `measureArm`, so the same limits hold in both places and the solver is tested here.
// Any space works (Unreal passes component space, cm). Only directions given by the caller (up, forward, the body's
// right) say which way is which, so the coordinate system's handedness doesn't matter.

struct V3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

COLONY_API V3 add(const V3& a, const V3& b);
COLONY_API V3 sub(const V3& a, const V3& b);
COLONY_API V3 mul(const V3& a, double s);
COLONY_API double dot(const V3& a, const V3& b);
COLONY_API V3 cross(const V3& a, const V3& b);
COLONY_API double length(const V3& a);
// a / |a|, or zero for a (near) zero vector.
COLONY_API V3 normal(const V3& a);
// a turned about the unit axis by degrees (right-hand rule in the algebra's own sense).
COLONY_API V3 rotate(const V3& a, const V3& axis, double degrees);

// Human joint ranges, degrees (a healthy adult's, a little inside the extremes so a pose never looks strained).
struct Limits {
    double elbowFlexMax = 145.0;   // from straight; the elbow is a hinge and never bends backwards
    double wristFlex = 70.0;       // palm-ward and back-ward bend
    double wristDeviation = 28.0;  // to the thumb or little-finger side
    double forearmTwist = 85.0;    // either way from "thumb up" (the palm facing the elbow's inner side)
    double reachShare = 0.995;     // the farthest the wrist goes, as a share of upper + lower arm: no stretching
};

// The result of a two-bone solve.
struct ArmSolve {
    V3 elbow;              // where the elbow goes
    V3 wrist;              // where the wrist goes (the target, or as near as the arm reaches)
    double elbowFlex = 0;  // degrees from straight, 0 .. Limits::elbowFlexMax
    double shortBy = 0;    // cm the target was out of reach (or too close to the shoulder), 0 when reached
};

// Puts the wrist on `target` from `shoulder` with an upper arm and forearm of these lengths: the elbow is a hinge on the
// side `pole` points to (from the shoulder-wrist line), never straighter than straight nor more bent than the limit, and
// the arm never stretches: a target out of reach leaves the wrist short of it, on the line to it.
COLONY_API ArmSolve solveArm(const V3& shoulder, double upperLength, double lowerLength, const V3& target, const V3& pole,
                             const Limits& limits = Limits{});

// The way an elbow should point for a hand at `wrist` (from `shoulder`): down and out to the arm's own side and a
// little back, as people hold a weapon. `right` is the body's right; bRight says which arm.
COLONY_API V3 naturalPole(const V3& shoulder, const V3& wrist, const V3& up, const V3& forward, const V3& right, bool bRight);

// The elbow's hinge axis for an arm, unit, pointing to the arm's inner (medial) side: from the upper arm (shoulder to
// elbow) and forearm (elbow to wrist) directions; zero when the arm is too straight to tell.
COLONY_API V3 medialHinge(const V3& upper, const V3& forearm, const V3& up, const V3& forward, const V3& right, bool bRight);

// A hand's pose in the arm, as people's joints measure it. Degrees.
struct ArmAngles {
    double elbowFlex = 0;       // 0 straight .. 145 fully bent; negative = bent backwards (never allowed)
    double forearmTwist = 0;    // 0 thumb up (palm towards the elbow's inner side), + or - either way
    double wristFlex = 0;       // + towards the palm
    double wristDeviation = 0;  // sideways
    bool hingeKnown = false;    // false when the elbow was too straight to tell its hinge (twist then reads 0)
};

// Measures an arm from its joints: shoulder, elbow, wrist positions, the hand's finger direction (wrist to the middle
// knuckle) and palm normal (out of the palm), the elbow's medial hinge (`medialHinge`, or a remembered one when the
// arm is straight; zero for none). `neutralFlex`/`neutralDeviation` are what the skeleton reads in its rest pose (its
// knuckles are rarely exactly in line with the forearm), taken off.
COLONY_API ArmAngles measureArm(const V3& shoulder, const V3& elbow, const V3& wrist, const V3& fingers, const V3& palm,
                                const V3& hinge, double neutralFlex = 0.0, double neutralDeviation = 0.0);

// Whether every angle is inside the limits, with `slack` degrees to spare (the smoke test's tolerance).
COLONY_API bool withinLimits(const ArmAngles& a, const Limits& limits = Limits{}, double slack = 0.0);

// A hand frame: finger direction and palm normal (unit, at right angles).
struct HandFrame {
    V3 fingers;
    V3 palm;
};

// The nearest hand frame to `want` that a wrist on this forearm can take: the forearm's twist clamped about its axis,
// then the wrist's bend and sideways bend clamped. `forearm` points elbow to wrist, `hinge` is the medial hinge (zero:
// no twist limit). Returns `want` unchanged when it is already inside the limits.
COLONY_API HandFrame clampHand(const V3& forearm, const V3& hinge, const HandFrame& want, const Limits& limits = Limits{},
                               double neutralFlex = 0.0, double neutralDeviation = 0.0);

// The elbow's swivel for a hand that must take a given turn (a grip on a weapon): the elbow is swung round the
// shoulder-wrist line from `basePole` (the natural way, down and out), at most `maxSwivel` degrees either way, to where
// the forearm lets the wrist take `hand` with the least bend past the limits (a rifle's grip hand lifts its elbow out
// to the side, as shooters do, instead of bending the wrist 70 degrees sideways). A little swing costs a little, an
// elbow raised above the shoulder or swung in against the chest costs more, so the natural pole wins whenever the hand
// fits there, and a swing away from `previousSwivel` (last frame's) costs a little too, so the elbow doesn't hop between
// poses that are nearly as good. Searched in 5 degree steps, then to the degree. Returns the pole to give `solveArm`,
// and how far (degrees) the best pose still asked past the limits.
struct SwivelChoice {
    V3 pole;
    double swivel = 0.0;  // degrees from basePole
    double excess = 0.0;  // degrees past the limits left at the chosen swivel (summed over twist, bend, sideways bend)
    double clip = 0.0;    // cm the arm still sinks into the obstacles at the chosen swivel (armClip)
    double clipCost = 0.0;  // what that and the arm's own body cost the choice (armClipCost)
};

// ---- Arms clear of the weapon (docs/design/weapon-hold.md, "Arms clear of the gun"; sneed 2026-11-30: "see how the arm
// clips ... review all ranged weapons and ensure there's none of this going on at rest or when aiming").
//
// A weapon (or a body part) as round-ended tubes: every point within `radius` of the segment a-b is inside.
struct Capsule {
    V3 a;
    V3 b;
    double radius = 0.0;
};

// The closest distance between segments p0-p1 and q0-q1.
COLONY_API double segmentDistance(const V3& p0, const V3& p1, const V3& q0, const V3& q1);

// How deep two capsules overlap (cm, 0 when apart): the radii's sum less the distance between their segments.
COLONY_API double capsuleOverlap(const Capsule& a, const Capsule& b);

// The arm's flesh as capsules against obstacles. The forearm's last `handFree` cm before the wrist is left out: that
// part of the arm sits on the grip it holds (a pistol grip's palm, a fore-end in the support hand), so touching there
// is holding, not clipping. `skin` cm of overlap is allowed everywhere (an arm resting on a stock touches it).
//
// Many small tubes (a gun's surface) may come in groups, each with a bounding tube round all of its own: a group whose
// bound the arm doesn't reach is skipped, so a detailed shape costs little away from the arm.
struct ObstacleGroup {
    Capsule bound;
    int first = 0;
    int count = 0;
};
struct ArmObstacles {
    const Capsule* items = nullptr;
    int count = 0;
    const ObstacleGroup* groups = nullptr;  // optional: when given, only the items in groups are tested, group by group
    int groupCount = 0;
    double upperRadius = 5.0;  // the upper arm's half-thickness
    double lowerRadius = 4.0;  // the forearm's
    double handFree = 8.0;
    double shoulderFree = 0.0;  // the upper arm's first cm from the shoulder joint left out too (the shoulder's ball)
    double skin = 1.0;
    int bodyFirst = -1;  // the items from here on are the owner's own body, not the thing held (-1: all count alike)
};

// How deep the arm shoulder-elbow-wrist sinks into the obstacles: the deepest overlap of the upper arm, plus the
// deepest of the forearm (cm, 0 when clear). With `bodyFirst` set only the thing held counts here; the same measure for the
// owner's body goes to `outBody`.
COLONY_API double armClip(const V3& shoulder, const V3& elbow, const V3& wrist, const ArmObstacles& obstacles, double* outBody = nullptr);

// What an arm there costs the choice of an elbow's swing: the held thing first (kArmClipCost a cm), its own body after it
// (kArmBodyCost a cm past a touch). Weighed alike, an elbow that could not clear both stood in the gun as often as in the
// hip (PC gun range 2027-01-01: three times the arms in guns).
COLONY_API double armClipCost(const V3& shoulder, const V3& elbow, const V3& wrist, const ArmObstacles& obstacles, double* outClip = nullptr);

COLONY_API SwivelChoice chooseSwivel(const V3& shoulder, double upperLength, double lowerLength, const V3& target,
                                     const V3& basePole, const HandFrame& hand, const V3& up, const V3& forward,
                                     const V3& right, bool bRight, const Limits& limits = Limits{},
                                     double neutralFlex = 0.0, double neutralDeviation = 0.0, double maxSwivel = 100.0,
                                     double previousSwivel = 0.0, const ArmObstacles& obstacles = ArmObstacles{});

// What one cm of an arm inside a weapon costs in chooseSwivel, against a degree of wrist past its limits (4) and a degree
// of swing (0.1): an elbow swings well round (or the wrist gives a little) before an arm goes through a gun.
inline constexpr double kArmClipCost = 12.0;
inline constexpr double kArmBodyCost = 2.0;
inline constexpr double kArmBodyTouch = 1.5;  // cm an arm may press into its own body for nothing

// ---- Arms clear of their own body (sneed 2026-12-10: "make it so the body never clips the body ... as a universal rule";
// docs/design/weapon-hold.md "Arms clear of the body"). Every animation, every person: after the clip and the grips, an arm
// that sinks into its own torso, head, hips, thighs, breasts or a worn pack swings its elbow round the shoulder-wrist line
// (the hand stays exactly where the clip put it, so a held weapon doesn't move) to the least swing that clears; only an
// arm no swing can clear has its hand moved out. An arm that doesn't clip is left exactly as animated.

// The body's own bones (any space, one unit throughout; Unreal passes component space, cm).
struct BodyBones {
    V3 waist;       // the bottom of the spine (spine_01)
    V3 chest;       // the top of the ribcage (spine_05)
    V3 neck;        // neck_01
    V3 head;        // the head bone (the skull's base)
    V3 shoulderL;   // the arms' shoulder joints (upperarm_l/r)
    V3 shoulderR;
    V3 hipL;        // the thighs' hip joints (thigh_l/r)
    V3 hipR;
    V3 kneeL;       // calf_l/r
    V3 kneeR;
    bool bLegs = false;
    V3 breastL;     // optional breast balls (centre and radius; radius 0 for none)
    V3 breastR;
    double breastRadius = 0.0;
    double headSize = 1.0;  // times the head this body was made with
};

// Shares of the shoulder width (joint to joint) that size the body's tubes: a chest wider than deep (two tubes side by
// side), the neck, the skull, the hips between the hip joints, the thighs. Measured on the MakeHuman bodies, a little
// inside the skin so an arm resting on the body is not "in" it.
inline constexpr double kBodyChestRadius = 0.27;
inline constexpr double kBodyChestSplit = 0.08;  // each chest tube's offset to its side
inline constexpr double kBodyNeckRadius = 0.15;
inline constexpr double kBodyHeadRadius = 0.27;
inline constexpr double kBodyHeadUp = 0.30;      // the skull's middle above the head bone, along the neck
inline constexpr double kBodyHipRadius = 0.21;
inline constexpr double kBodyThighRadius = 0.18;
inline constexpr int kBodyMaxCapsules = 16;

// The body's tubes from its bones into `out` (at most kBodyMaxCapsules); returns how many.
COLONY_API int bodyCapsules(const BodyBones& bones, Capsule* out, int maxCount);

struct BodyClear {
    V3 elbow;
    V3 wrist;
    double clipBefore = 0.0;  // cm the arm (and the hand's ball) sank into the body as given
    double clipAfter = 0.0;   // ...and after the fix
    double swivel = 0.0;      // degrees the elbow swung round the shoulder-wrist line
    double pushed = 0.0;      // cm the wrist moved (only when no swing cleared it)
    bool changed = false;
};

// How deep an arm (and a ball of `handRadius` at its wrist) sinks into the body tubes, past the obstacles' skin.
COLONY_API double bodyClip(const V3& shoulder, const V3& elbow, const V3& wrist, const ArmObstacles& body, double handRadius);

// The fix for one arm (above). `previousSwivel` is last frame's: the swing eases back to none by at most `relaxStep`
// degrees a frame once the arm is clear, rather than snapping. `deadband` cm of clipping is let be (a touch, not a
// clip). `bHandFixed` (a hand on a grip) never moves the wrist, only the elbow.
COLONY_API BodyClear clearArmOfBody(const V3& shoulder, const V3& elbow, const V3& wrist, const ArmObstacles& body,
                                    double previousSwivel = 0.0, double handRadius = 4.0, double deadband = 1.5,
                                    double relaxStep = 12.0, bool bHandFixed = false);

}  // namespace colony::arm
