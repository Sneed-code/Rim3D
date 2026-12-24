#pragma once

#include <cstdint>
#include <memory>

namespace colony {
class DefDatabase;
}

namespace wildlifescenario {

struct Options {
    uint64_t seed = 42;
    int size = 512;
    double days = 60.0;
    int hunted = 0;       // heads taken off the colony's tile a day
    bool home = false;    // the game's own world, with its start tile
    bool numbers = false; // only the numbers of the country, no map: a hundred years in a moment
    int percent = 100;
};

// Lets the wild animals live for some days with nobody about and says how each kind does (docs/design/wildlife.md).
int run(const Options& options, std::shared_ptr<const colony::DefDatabase> defs);

}  // namespace wildlifescenario
