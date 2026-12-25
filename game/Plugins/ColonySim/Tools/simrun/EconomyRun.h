// The towns' trade by itself, years of it in a second (docs/design/economy.md): `simrun --economy 720 --seed 1`.
#pragma once

#include "ColonySim/Defs.h"

#include <cstdint>
#include <memory>

namespace economyrun {

// Runs the home world and two made from the seed for `days` days, and prints how prices, stores and freight did and what traders
// of several kinds earned who do nothing but buy and sell. Returns 1 when a town starved or ran dry, goods piled up without
// end, or trading in circles paid too well.
int run(uint64_t seed, int days, bool verbose, std::shared_ptr<const colony::DefDatabase> defs);

}  // namespace economyrun
