// Large battles on horses and wheels (docs/design/riding.md): `simrun --mounted-battle N`.
#pragma once

#include "ColonySim/Defs.h"

#include <cstdint>
#include <memory>

namespace mountedbattle {

// Two sides of `aSide` rifles and pistols meet on open wild ground, once on foot, once on horses and once on motorcycles
// and buggies. Prints what a step cost each time (average, 99th percentile, worst, the dearest systems) and how the riders
// got on: moving, shooting on the move, thrown, stuck. Returns 1 if riders stood stuck or none of them shot on the move.
int run(uint64_t seed, int mapSize, int aSide, int steps, std::shared_ptr<const colony::DefDatabase> defs);

}  // namespace mountedbattle
