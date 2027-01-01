#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/ArmPose.h"

namespace colony::arm {

// Nobody hunches (docs/design/weapon-hold.md "Shoulders hang"; sneed 2026-12-27: "why is the pawns shoulders hunched").
// Many recorded stances pull the shoulders up to the ears, the two-handed sword's most of all. One rule for every clip on
// every body: a shoulder may stand above its place at rest only as far as its own arm is raised, as real collarbones do.
// What is more is taken away, and the arm reaches the same place from the lower shoulder: hands, grips, reach and timing
// stay exactly as they were. Nor does one hang lower than a tired man's (sneed 2027-01-01 on raised shoulders; measured:
// recordings that come on a Mixamo skeleton point its collarbones 23 degrees lower than ours, which sank everybody's
// shoulders into the ribs): what is sunk is lifted, and an arm that just hangs at the side comes along with it.
// A shoulder between the two is left alone.
//
// Plain geometry, no Unreal. Any space and unit. The execution films use the same rule (tools/melee/shoulders.py).

struct HangRules {
    double free = 6.0;    // degrees a shoulder may rise with the arm hanging
    double full = 36.0;   // and with the arm straight up
    double low = 30.0;    // the arm's own angle from hanging where that begins to grow
    double high = 165.0;  // and where it is all there
    double sunk = -5.0;   // and nor may it hang lower than this
    double soft = 4.0;    // the limit is rounded by so much: a moving shoulder never stops dead at it
    double kept = 0.1;    // the share of what is too much that stays: somebody tense still looks a little tense
};

struct HangInput {
    V3 clavicle;        // the inner joint of the collarbone
    V3 shoulder;        // the upper arm's joint
    V3 elbow;
    V3 hand;            // the wrist joint
    V3 up;              // the chest's own up, unit
    double rest = 0.0;  // degrees the collarbone points up from square to the chest in the body's rest pose (below: negative)
    double weight = 1.0;
};

struct HangResult {
    double raised = 0.0;   // degrees the shoulder stood above its rest
    double allowed = 0.0;  // degrees its arm's raise allows
    double lowered = 0.0;  // degrees it was let down (0: nothing changed; negative: lifted)
    V3 shoulder;           // where they are now
    V3 elbow;
    V3 hand;               // where it was, but for a lifted shoulder's hanging or stretched arm, which comes along
};

// Degrees a direction points up from square to `up`.
COLONY_API double hangRise(const V3& way, const V3& up);

COLONY_API HangResult letShoulderHang(const HangInput& in, const HangRules& rules = HangRules{});

}  // namespace colony::arm
