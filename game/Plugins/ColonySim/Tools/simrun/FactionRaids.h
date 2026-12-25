// How well the hostile factions think (docs/design/factions.md): `simrun --faction-raids 4 --seed 1`.
#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace colony {
class DefDatabase;
}

namespace factionraids {

// Every raiding faction (or only `faction`) attacks three different bases, `raids` times each with what it learned the time
// before, over `seeds` seeds: once with the commanders' plans and memory (scouting, small raids led, regrouping, the way in
// picked from what they know) and once without. Prints what they got and what it cost them.
int run(uint64_t firstSeed, int seeds, float points, int raids, const std::string& faction, bool verbose, std::shared_ptr<const colony::DefDatabase> defs);

}  // namespace factionraids
