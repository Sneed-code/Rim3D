#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/EggLaying.h"
#include "ColonySim/SkinStretch.h"

namespace colony {

// The egg seen through the skin of her lower belly (docs/design/egg-laying.md "The belly"): it shows softly while she undresses,
// sits a little lower and is drawn tighter with each push, and is gone as the egg drops. The belly's outside and nothing else.
// One rule for every race that lays, by the stretching-skin rule (SkinStretch.h). Cosmetic: the sim never reads it.

struct EggBulge {
    float shows = 0.0f;  // 0 flat to 1 the whole egg
    float low = 0.0f;    // 0 where it first shows to 1 the lowest it is seen
    float tight = 0.0f;  // the skin drawn close about it
};

COLONY_API EggBulge eggBulge(EggPhase phase, float share);

// Where it lies: under the front of the lower belly, on the bodies every one of these women has.
COLONY_API const stretch::Way& eggBellyWay();

// What lies on that way now.
COLONY_API stretch::Load eggBellyLoad(const EggBulge& bulge);

// How a belly gives: slow and soft, tighter while she pushes.
COLONY_API stretch::Skin eggBellySkin(const EggBulge& bulge);

}  // namespace colony
