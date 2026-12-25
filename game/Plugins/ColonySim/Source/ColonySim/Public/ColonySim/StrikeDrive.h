#pragma once

#include "ColonySim/Api.h"

namespace colony {

// The weight of a blow (docs/design/insect-motion.md "Hits"): how a creature's body moves in a strike while its feet hold.
// It draws back and sinks, drives forward and down into the blow, stops short as it lands, sinks in a little further, and
// gathers itself. One rule for every creature that strikes with its body, laid over its own clip. Cosmetic: the sim never
// reads it; what a blow does to the one struck is SoulsRules (`pushByWeight`). Unreal and the preview films call this same code.

struct StrikeRules {
    // Shares of the creature's size (LegGait::size: the mean way from its middle to a foot).
    float backShare = 0.12f;
    float crouchShare = 0.09f;
    float reachShare = 0.24f;
    float diveShare = 0.05f;
    float followShare = 0.05f;     // the sinking in after the blow lands
    float backPitchDeg = 5.0f;     // nose up as it draws back
    float reachPitchDeg = 8.0f;    // nose down into the blow
    float windupShare = 0.55f;     // of the time to the blow, the rest is the drive
    float gatherSeconds = 0.42f;   // a 70 kg body's; a heavier one's longer
    float stopSeconds = 0.06f;     // the clip nearly stands still as a blow lands
    float stopRate = 0.2f;
};

struct StrikeBody {
    float ahead = 0.0f;     // in the unit of `size`
    float up = 0.0f;
    float pitchDeg = 0.0f;  // nose up positive
};

// `t`: seconds into the strike's clip, `hitAt`: where in it the blow lands. `room`: how far the body may go forward before it
// would run into the one it strikes (never further). `kg`: its weight.
COLONY_API StrikeBody strikeBody(float t, float hitAt, float size, float room, float kg, const StrikeRules& rules = {});
// How fast the clip plays this long after its blow struck something (negative: it hasn't): slowed for a moment.
COLONY_API float strikeClipRate(float sinceStruck, const StrikeRules& rules = {});
// How hard a blow moves the one struck, by the two weights: 1 between equals, more for a heavy one's, less for a light one's.
COLONY_API float strikeWeight(float attackerKg, float struckKg, float most);

}  // namespace colony
