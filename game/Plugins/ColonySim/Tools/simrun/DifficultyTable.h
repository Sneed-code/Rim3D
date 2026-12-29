// How big raids and quests come out for colonies of every size (docs/design/difficulty.md): `simrun --difficulty-table N`.
#pragma once

#include "ColonySim/Defs.h"

#include <cstdint>
#include <memory>

namespace difficultytable {

// A row for each made-up colony (people, level, day, gear, wealth): the difficulty of an event and of a quest, how many
// attackers raids of every enemy faction bring on average over `seeds` seeds, and, for the first `fights` of them, how pirate
// raids that come straight in end against its people behind sandbags. Returns 0, or 1 when raids on a settled colony of ten
// miss sneed's rule of about six or seven attackers.
int run(uint64_t firstSeed, int seeds, int fights, std::shared_ptr<const colony::DefDatabase> defs);

}  // namespace difficultytable
