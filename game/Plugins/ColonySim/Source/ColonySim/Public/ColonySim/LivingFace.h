#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"

#include <cstdint>

namespace colony {

// A face at rest is not the model's neutral face (docs/design/photoreal-people.md): lids hang a little over the iris, the
// brow and the corners of the mouth have a set of their own, one side always differs from the other, and none of it
// stands quite still. One rule for everybody, a person's own share of it from their number. Numbers:
// data/defs/Rules/LivingFace.json. Cosmetic and pure: no sim state, nothing remembered.

struct LivingFaceRules {
    // How far each goes, as ARKit's face shapes (0 to 1): the least and the most a person has of it at rest.
    float lid[2] = {0.05f, 0.15f};      // the upper lids down over the iris
    float lidTired = 0.16f;             // more with no rest left
    float lidOld = 0.06f;               // more in old age
    float squint[2] = {0.04f, 0.16f};   // the lower lids up
    float browIn[2] = {0.0f, 0.12f};    // the brows' inner ends up
    float browOut[2] = {0.0f, 0.08f};
    float corner[2] = {0.03f, 0.14f};   // the mouth's corners, up
    float cornerSad = 0.10f;            // and down at the lowest mood
    float part[2] = {0.0f, 0.03f};      // the lips just apart
    float mouthSide = 0.05f;            // the mouth to one side, at most
    // One side against the other: the share a side has more or less of whatever moves it, at rest and in every expression.
    float uneven = 0.16f;
    // How far it wanders from its place, and roughly how long one way takes.
    float drift = 0.025f;
    float driftSeconds = 6.0f;

    COLONY_API static LivingFaceRules read(const DefDatabase& defs);
};

// What a person brings to it.
struct LivingFaceInput {
    uint32_t person = 0;     // any number that is theirs and stays theirs
    float seconds = 0.0f;    // the time it is drawn in
    float rest = 1.0f;       // 1 fresh to 0 worn out; under 0 not known
    float mood = -1.0f;      // 0 to 100; under 0 not known
    float older = 0.0f;      // 0 to 1
    float afraid = 0.0f;     // 0 to 1: wide open eyes have no heavy lids
};

// ARKit's curves to add; [0] is the person's left side.
struct LivingFace {
    float blink[2] = {0.0f, 0.0f};
    float squint[2] = {0.0f, 0.0f};
    float browOuterUp[2] = {0.0f, 0.0f};
    float smile[2] = {0.0f, 0.0f};
    float frown[2] = {0.0f, 0.0f};
    float mouthSide[2] = {0.0f, 0.0f};
    float browInnerUp = 0.0f;
    float jawOpen = 0.0f;
    // What each side's curves are multiplied by, whatever moves them: a crooked smile, one brow that goes higher.
    float brows[2] = {1.0f, 1.0f};
    float eyes[2] = {1.0f, 1.0f};   // never for a blink: both eyes shut
    float mouth[2] = {1.0f, 1.0f};
};

COLONY_API LivingFace livingFace(const LivingFaceRules& rules, const LivingFaceInput& in);

}  // namespace colony
