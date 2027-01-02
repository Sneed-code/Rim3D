#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"

#include <array>
#include <cstdint>
#include <vector>

namespace colony {

struct ExtraGenes;

// Where worn shields and put-away weapons are drawn (docs/design/shields.md "Where it is drawn", sneed 2026-12-25). Only
// what is shown: what a shield stops is the combat rules' (ApparelStats::activeShield).

// What the pawn is doing that decides it.
struct GearUse {
    bool slung = false;     // the shield is out of use: a two-handed weapon (or a second one) has both hands
    bool noArm = false;     // the left arm or forearm is gone
    bool armBusy = false;   // the arm can't hold it out: swimming, climbing
    bool carrying = false;  // a person on the back or in the arms
    bool carried = false;   // being carried
    bool asleep = false;
    bool winged = false;    // has wings (lineageHasWings)
};

enum class ShieldPlace : uint8_t { Hidden, Arm, Back };

// In use it is on the left forearm; out of use it isn't shown at all; on the back only while the arm is busy.
COLONY_API ShieldPlace shieldPlaceFor(const GearUse& use);
// Whether anything put away may be drawn on the back: never on wings, nor with a body there.
COLONY_API bool backGearShown(const GearUse& use);
// Whether put-away weapons are drawn at all (someone with wings shows a weapon only while it is drawn).
COLONY_API bool putAwayShown(const GearUse& use);

// Whether a lineage has wings: a gene with `visual.wings` or `visual.harpyParts`.
COLONY_API bool lineageHasWings(const DefDatabase& defs, const Def& lineage);
// Whether one of the genes a pawn has beside its lineage's gives it wings (an impid born with them).
COLONY_API bool ownWings(const DefDatabase& defs, const ExtraGenes& extra);

// How a shield model fits an arm, measured from its own points (cm; face to +x, width along y, up along z).
struct ShieldFit {
    float gripX = -7.0f;   // the bar the hand closes on: its middle
    float gripY = 0.0f;    // and how far along the forearm it is from the middle, towards the hand (never negative)
    float midY = 0.0f;     // the shield's middle
    float midZ = 0.0f;
    float plateX = 0.0f;   // the back of the plate beside the arm
    float frontX = 0.0f;   // its furthest point in front (the boss)
    bool mirror = false;   // the bar is on the model's -y side: mirrored so that it comes to the hand
    bool hasGrip = false;  // a bar was found (a plain plate has none: the hand is held a fist behind it)
};
COLONY_API ShieldFit shieldFitOf(const std::vector<std::array<float, 3>>& points);

// How far (cm) the shield is moved out from the fist so that the plate clears an arm that reaches `armOut` past the
// grip, at the shield's drawn size. 0 when the arm fits behind the plate as it is.
COLONY_API float shieldPushOut(const ShieldFit& fit, float armOut, float size);

}  // namespace colony
