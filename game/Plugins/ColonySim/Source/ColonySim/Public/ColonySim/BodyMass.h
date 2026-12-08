#pragma once

#include "ColonySim/Defs.h"

#include <algorithm>

namespace colony {

// How heavy a creature's body is, kg (sneed 2026-12-07: "add weight to every thing (mechs pawns etc) be realistic with
// weights ... the physics will use these"; docs/design/body-weights.md). Real weights, ours: a race's `race.massKg` (a
// person 70, a scyther of steel 240, a centipede 2.4 t, an elephant 5 t). A race without one: its `stats.mass`, else 60 kg
// for each unit of body size. `scale` is the body's drawn size (1 = the race's usual): weight goes with its cube, as a
// taller or broader body has more of everything. Ragdolls, corpses, blasts, hits and carrying all read this one number.
inline float bodyMassKg(const Def& race, float scale = 1.0f) {
    double kg = race.number("race.massKg", 0.0);
    if (kg <= 0.0) kg = race.number("stats.mass", 0.0);
    if (kg <= 0.0) kg = 60.0 * std::max(0.05, race.number("race.baseBodySize", 1.0));
    const double s = std::clamp(static_cast<double>(scale), 0.3, 3.0);
    return static_cast<float>(kg * s * s * s);
}

}  // namespace colony
