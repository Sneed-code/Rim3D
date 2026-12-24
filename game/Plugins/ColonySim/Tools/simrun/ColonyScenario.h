// The colony scenario (task C10, docs/design/colony-scenario.md): `simrun --scenario colony`.
#pragma once

#include "ColonySim/Defs.h"

#include <cstdint>
#include <memory>
#include <string>

namespace colonyscenario {

// --soak: the bug watch over a run (SoakWatch.h).
struct SoakOptions {
    bool on = false;
    int reloadHours = 0;   // a copy made by saving and loading plays along, made anew this often (0: none)
    std::string dumpBase;  // files of the first trouble of each kind start with this ("": none)
    bool systems = false;  // --soak-systems: a made-up player uses the newer systems as well (SoakSystems.h)
    int people = 6;        // --soak-people: colonists there should be, with --soak-systems
    int raidEvery = 6;     // --soak-raids: days between its big raids (0: none)
    bool home = false;     // --home: the one start map every new game has, with the insect lair under it
    std::string biome;     // --biome: a start tile of this Biomes def (also without --soak)
};


// Plays Crashlanded's six colonists on a map for `days` game days with a script of commands
// (a walled room with a door, six beds, a table and a stove; mining, chopping and harvesting marks;
// a cooking bill on the stove once it stands), prints one JSON line with what happened and checks:
// nobody died or went hungry to malnutrition, nobody stood stuck for a game hour, every mark was
// worked off, everything planned was built, and the stove made meals that were eaten.
// Returns 0 if all checks hold, 1 if one failed (each is said on stderr), 2 if the scenario could
// not be set up (no room site or rock near the landing).
int run(uint64_t seed, int mapSize, double days, std::shared_ptr<const colony::DefDatabase> defs, bool verbose, bool year = false, const std::string& narrator = "",
        const std::string& start = "", const SoakOptions& soak = SoakOptions());
// `start`: the Scenarios def to play (empty: Crashlanded); one with a biome of its own (CrashlandedRainforest) plays on a world.
// `narrator`: a SetNarratorCommand at the first step (the year scenario, C25).
// `year`: also wild animals, a rice field and a stockpile, a bigger meal bill, and the slowest step is reported.

}  // namespace colonyscenario
