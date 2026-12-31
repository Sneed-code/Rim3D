// The one connected world's check and costs (docs/design/joined-world.md): `simrun --joined`.
#pragma once

#include "ColonySim/Defs.h"

#include <cstdint>
#include <memory>
#include <string>

namespace joinedscenario {

// A working colony of 30 on a map of `mapSize` with the tiles round it joined on. Prints what a step costs alone; sends a
// colonist on foot into the next tile and home again and prints the longest step on the way; checks that the ground and
// trees meet; holds 1 to 8 neighbours awake and prints step time, memory and save size for each; then a battle of
// `perSide` a side on another map while the colony works. `png`: the land from above, joined, with the way walked. Returns 1 if the walk fails or
// a step on it takes over `budgetMs` (0: no budget); `quick` stops after the walk.
int run(uint64_t seed, int mapSize, int perSide, double budgetMs, bool quick, const std::string& png,
        std::shared_ptr<const colony::DefDatabase> defs);

}  // namespace joinedscenario
