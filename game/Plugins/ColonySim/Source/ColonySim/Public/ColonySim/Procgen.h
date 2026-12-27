#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/ProcDress.h"
#include "ColonySim/RuinGen.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class DefDatabase;
class Floors;
class LootSystem;
class Map;
class Mineables;
class Plants;
class TerrainDress;
class Things;
class UpperFloors;

struct ProcgenCounts {
    int caveCells = 0;     // rock carved into caves and mines
    int hives = 0;
    int ruinSites = 0;
    int ruinWalls = 0;     // walls put up, on every storey
    int ruinFloors = 0;
    int ruinThings = 0;
    int forestTrees = 0;
    int forestPlants = 0;  // trees and the rest
};

// Runs the map generators (CaveGen, RuinGen, ForestGen) for one map and puts what they make into the sim
// (docs/design/procgen.md). Nothing here is random beyond the seed, so a loaded game gets the same land and pieces:
//   shapeLand()  every time a map is made, new or loaded: caves and mines in the rock, craters and crash gouges, the forest.
//   buildRuins() for a new game only: the walls, floors and things of the ruins, which are saved like any others.
class COLONY_API Procgen {
public:
    Procgen(const DefDatabase& defs, uint64_t seed) : defs_(defs), seed_(seed) {}

    // False and nothing done on a map the generators leave alone (small ones, or no rules in the data).
    bool shapeLand(Map& map, Mineables& mineables, Plants& plants, TerrainDress& terrain, const std::string& biome);
    // Puts the wrecks' and columns' solid bodies on the map, after Plants::attachTrunks. Columns can be broken.
    void placeSolids(Map& map, Mineables& mineables) const;
    // True when the ruins of this map come from RuinGen, not from MapFeatures' old outlines.
    bool ruins() const { return !plan_.sites_.empty(); }
    void buildRuins(Map& map, Things& things, Plants& plants, Floors& floors, UpperFloors& upper, LootSystem& loot);
    // Hives in the deep caves (a new game only).
    void placeHives(Map& map, Things& things);

    const ruins::RuinPlan& ruinPlan() const { return plan_; }
    ProcDress& dress() { return dress_; }
    const ProcDress& dress() const { return dress_; }
    const ProcgenCounts& counts() const { return counts_; }

private:
    struct Solid {
        int cell = 0;
        float radius = 0.0f;
        bool column = false;  // dripstone in a cave
    };
    void carveCaves(Map& map, Mineables& mineables, const TerrainDress& terrain);
    void planRuins(Map& map);
    void growForest(Map& map, Plants& plants, const TerrainDress& terrain, const std::string& biome);

    const DefDatabase& defs_;
    uint64_t seed_ = 0;
    ruins::RuinPlan plan_;
    ProcDress dress_;
    ProcgenCounts counts_;
    std::vector<Solid> solids_;
    std::vector<std::pair<int, int>> hives_;
};

}  // namespace colony
