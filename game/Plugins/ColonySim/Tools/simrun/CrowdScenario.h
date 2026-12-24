// A colony of hundreds (docs/design/departments.md): `simrun --scenario crowd --people N`.
#pragma once

#include "ColonySim/Defs.h"

#include <cstdint>
#include <memory>
#include <string>

namespace crowdscenario {

struct Options {
    int people = 50;
    bool departments = true;  // --no-departments: everyone on the default work settings, no stock orders
    bool verbose = false;
    std::string save;  // --crowd-save FILE: the game as it ended, to look at
};

// Plays a finished settlement of N people (barracks, kitchens, workshops, fields, stockpiles, woods and rock to work) for
// `days` game days, with the suggested departments and a few stock orders. Prints what a step costs by system, how much of the
// working day people had nothing to do, how they fared, and what the colony report says at the end. Returns 1 if a
// command failed, 2 if it could not be set up.
int run(uint64_t seed, int mapSize, double days, const Options& options, std::shared_ptr<const colony::DefDatabase> defs);

}  // namespace crowdscenario
