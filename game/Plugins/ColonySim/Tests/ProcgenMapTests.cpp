// The map generators in the game (docs/design/procgen.md): what Procgen puts on a real map and how it holds up in play.
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Plants.h"
#include "ColonySim/ProcDress.h"
#include "ColonySim/Procgen.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/TerrainDress.h"
#include "ColonySim/TerrainRules.h"
#include "ColonySim/Things.h"

#include "ProcgenTestUtil.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <queue>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> procgenTestDefs() {
    static const std::shared_ptr<const DefDatabase> kDefs = [] {
        auto defs = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *defs, errors);
        CHECK(errors.empty());
        return defs;
    }();
    return kDefs;
}

// A map with everything Procgen works on, without the rest of a sim.
struct ProcgenTestLand {
    std::shared_ptr<const DefDatabase> defs = procgenTestDefs();
    TerrainRules rules = TerrainRules::read(*defs);
    MapSettings settings;
    std::unique_ptr<Map> map;
    std::unique_ptr<TerrainDress> terrain;
    std::unique_ptr<Plants> plants;
    std::unique_ptr<Mineables> mineables;
    std::unique_ptr<Floors> floors;
    Procgen procgen;

    ProcgenTestLand(int size, uint64_t seed, float mountains, const std::string& biome) : procgen(*defs, seed) {
        settings.width = size;
        settings.height = size;
        settings.seed = seed;
        settings.hills = 0.4f;
        settings.mountains = mountains;
        settings.terrainRules = &rules;
        map = std::make_unique<Map>(settings);
        terrain = std::make_unique<TerrainDress>();
        terrain->build(*map, rules, seed);
        plants = std::make_unique<Plants>(*map, *defs, seed, biome, terrain.get());
        mineables = std::make_unique<Mineables>(*map, *defs, seed);
        floors = std::make_unique<Floors>(*map, *defs);
        CHECK(procgen.shapeLand(*map, *mineables, *plants, *terrain, biome));
        plants->attachTrunks(map.get());
        procgen.placeSolids(*map, *mineables);
        procgen.dress().refreshAll(*map, *plants, *floors);
    }
};

SimSettings procgenTestSettings(int size, uint64_t seed) {
    SimSettings s;
    s.mapSize = size;
    s.seed = seed;
    return s;
}

bool procgenTestSameDress(const ProcDress& a, const ProcDress& b) {
    if (a.chunksX() != b.chunksX() || a.chunksY() != b.chunksY() || a.kindNames() != b.kindNames()) {
        return false;
    }
    for (int y = 0; y < a.chunksY(); ++y) {
        for (int x = 0; x < a.chunksX(); ++x) {
            if (a.chunk(x, y) != b.chunk(x, y)) {
                return false;
            }
        }
    }
    return true;
}

}  // namespace

TEST_CASE("Procgen: a rainforest map gets the generated jungle, the same every time") {
    ProcgenTestLand a(256, 77, 0.0f, "TropicalRainforest");
    const ProcgenTestLand b(256, 77, 0.0f, "TropicalRainforest");
    CHECK(a.plants->hash() == b.plants->hash());
    CHECK(a.map->contentHash() == b.map->contentHash());
    CHECK(procgenTestSameDress(a.procgen.dress(), b.procgen.dress()));
    const ProcgenCounts& n = a.procgen.counts();
    MESSAGE("256 m rainforest: ", n.forestTrees, " trees, ", n.forestPlants, " plants, ", a.procgen.dress().pieceCount(), " pieces, ", n.ruinSites,
            " ruins, ", n.caveCells, " cave cells");
    CHECK(n.forestTrees > 500);
    CHECK(n.forestPlants > 5 * n.forestTrees);
    CHECK(a.procgen.dress().pieceCount() > 1000);

    // Vines, roots and bracket fungi stay on the tree the game draws, not where the generator had it.
    int onTrees = 0;
    int astray = 0;  // crown lianas hang up to 9 m out
    const ProcPiece* vine = nullptr;
    for (int y = 0; y < a.procgen.dress().chunksY(); ++y) {
        for (int x = 0; x < a.procgen.dress().chunksX(); ++x) {
            for (const ProcPiece& p : a.procgen.dress().chunk(x, y)) {
                if (p.hold != ProcPiece::Hold::Tree) {
                    continue;
                }
                ++onTrees;
                float tx = 0.0f;
                float ty = 0.0f;
                float radius = 0.0f;
                float height = 0.0f;
                PROCGEN_REQUIRE(a.plants->trunkOf(a.map->cellAt(p.holder), tx, ty, radius, height));
                const float ground = a.map->groundHeight(a.map->cellAt(p.holder));
                const bool close = std::hypot(p.x - tx, p.y - ty) < 10.0f && p.z > ground - 2.0f && p.z < ground + 2.0f * height + 4.0f;
                if (!close && astray < 5) {
                    MESSAGE(a.procgen.dress().kindNames()[p.kind], " off by ", p.x - tx, " ", p.y - ty, " up ", p.z - ground, " of ", height);
                }
                astray += close ? 0 : 1;
                vine = &p;
            }
        }
    }
    CHECK(onTrees > 300);
    CHECK(astray == 0);

    // Fell a tree: what grew on it goes.
    PROCGEN_REQUIRE(vine != nullptr);
    const int cell = vine->holder;
    const CellPos at = a.map->cellAt(cell);
    const size_t before = a.procgen.dress().shownCount();
    a.plants->remove(at);
    a.procgen.dress().refreshAll(*a.map, *a.plants, *a.floors);
    CHECK(a.procgen.dress().shownCount() < before);
}

TEST_CASE("Procgen: the jungle leaves room to walk and no plant stands on another's cell or in rock") {
    const ProcgenTestLand a(256, 5, 0.0f, "TropicalRainforest");
    int open = 0;
    int trunks = 0;
    for (int i = 0; i < 256 * 256; ++i) {
        const CellPos c = a.map->cellAt(i);
        if (a.plants->has(c)) {
            CHECK(a.map->terrain(c) != Terrain::Rock);
            CHECK(a.map->terrain(c) != Terrain::Water);
        }
        if (a.map->groundWalkable(c)) {
            ++open;
            trunks += a.map->hasTrunk(c) ? 1 : 0;
        }
    }
    PROCGEN_REQUIRE(open > 1000);
    CHECK(static_cast<float>(trunks) / static_cast<float>(open) < 0.22f);
}

TEST_CASE("Procgen: other biomes keep their own plants") {
    const ProcgenTestLand a(256, 77, 0.0f, "TemperateForest");
    CHECK(a.procgen.counts().forestPlants == 0);
    CHECK(a.plants->count() > 1000);
}

TEST_CASE("Procgen: ruins stand on a new map, belong to nobody and leave the landing place free") {
    int walls = 0;
    int sites = 0;
    for (const uint64_t seed : {3ULL, 42ULL}) {
        const Sim sim(procgenTestSettings(256, seed), procgenTestDefs());
        PROCGEN_REQUIRE(sim.procgen() != nullptr);
        const ProcgenCounts& n = sim.procgen()->counts();
        MESSAGE("seed ", seed, ": ", n.ruinSites, " ruins, ", n.ruinWalls, " walls, ", n.ruinFloors, " floors, ", n.ruinThings, " things, ",
                n.caveCells, " cave cells, ", sim.procgen()->dress().shownCount(), " pieces");
        sites += n.ruinSites;
        walls += n.ruinWalls;
        const auto& reg = sim.things().registry();
        for (const Entity e : reg.view<const Footprint>()) {
            const CellPos c = reg.get<const Footprint>(e).origin;
            CHECK(std::hypot(static_cast<float>(c.x) - 128.0f, static_cast<float>(c.y) - 128.0f) > 20.0f);
            const std::string& name = sim.defs().get(reg.get<const Thing>(e).def).defName();
            if (name == "Wall" || name == "AncientWall") {
                CHECK(reg.all_of<Unowned>(e));
                CHECK(reg.get<const HitPoints>(e).current <= reg.get<const HitPoints>(e).max);
                CHECK_FALSE(sim.plants().has(CellPos{c.x, c.y, 0}));
            }
        }
    }
    CHECK(sites > 2);
    CHECK(walls > 20);
}

TEST_CASE("Procgen: a loaded game has the same land, ruins and pieces and plays on the same") {
    Sim sim(procgenTestSettings(256, 42), procgenTestDefs());
    for (int i = 0; i < 40; ++i) {
        sim.step();
    }
    const auto restored = loadSim(saveSim(sim), procgenTestDefs());
    INFO(restored.error);
    PROCGEN_REQUIRE(restored.sim != nullptr);
    CHECK(restored.sim->stateHash() == sim.stateHash());
    PROCGEN_REQUIRE(restored.sim->procgen() != nullptr);
    CHECK(procgenTestSameDress(sim.procgen()->dress(), restored.sim->procgen()->dress()));
    for (int i = 0; i < 120; ++i) {
        sim.step();
        restored.sim->step();
    }
    CHECK(restored.sim->stateHash() == sim.stateHash());
}

TEST_CASE("Procgen: a loaded game has the same rock over a tunnel dug before it was saved") {
    Sim sim(procgenTestSettings(512, 777), procgenTestDefs());
    PROCGEN_REQUIRE(sim.procgen() != nullptr);
    const Map& map = sim.map();
    int dug = 0;
    for (int y = 0; y < 512 && dug == 0; ++y) {
        for (int x = 2; x + 14 < 512 && dug == 0; ++x) {
            bool whole = true;
            for (int i = 0; i < 12 && whole; ++i) {
                whole = map.terrain(CellPos{x + i, y}) == Terrain::Rock;
            }
            for (int i = 0; i < 12 && whole; ++i, ++dug) {
                CHECK(sim.mineables().hit(CellPos{x + i, y}, 1000000));
            }
        }
    }
    PROCGEN_REQUIRE(dug == 12);
    const size_t bare = sim.procgen()->dress().pieceCount();
    for (int i = 0; i < 12; ++i) {
        sim.step();  // some of the map's chunks each
    }
    CHECK(sim.procgen()->dress().pieceCount() > bare);
    int off = 0;  // pieces pushed over the map's edge, whose cell there is none to ask about
    const ProcDress& laid = sim.procgen()->dress();
    for (int cy = 0; cy < laid.chunksY(); ++cy) {
        for (int cx = 0; cx < laid.chunksX(); ++cx) {
            for (const ProcPiece& p : laid.laid(cx, cy)) {
                off += map.inBounds({static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), 0}) ? 0 : 1;
            }
        }
    }
    CHECK(off == 0);
    const auto restored = loadSim(saveSim(sim), procgenTestDefs());
    INFO(restored.error);
    PROCGEN_REQUIRE(restored.sim != nullptr);
    CHECK(procgenTestSameDress(sim.procgen()->dress(), restored.sim->procgen()->dress()));
}

TEST_CASE("Procgen: caves can be walked into and their roofs stay up") {
    const ProcgenTestLand a(512, 11, 0.15f, "TropicalRainforest");
    const ProcgenCounts& n = a.procgen.counts();
    MESSAGE("512 m mountains: ", n.caveCells, " cave cells, ", n.ruinSites, " ruins, ", n.forestTrees, " trees, ", a.procgen.dress().pieceCount(), " pieces");
    CHECK(n.caveCells > 50);
    // Walk in from the open: most of the roofed floor must be reachable.
    const int size = 512;
    std::vector<uint8_t> seen(static_cast<size_t>(size) * size, 0);
    std::queue<int> next;
    int roofed = 0;
    for (int i = 0; i < size * size; ++i) {
        const CellPos c = a.map->cellAt(i);
        if (!a.map->groundWalkable(c)) {
            continue;
        }
        if (a.map->roof(c) == Roof::Thick) {
            ++roofed;
        } else {
            seen[static_cast<size_t>(i)] = 1;
            next.push(i);
        }
    }
    int reached = 0;
    while (!next.empty()) {
        const CellPos c = a.map->cellAt(next.front());
        next.pop();
        for (const CellPos s : {CellPos{c.x + 1, c.y, 0}, CellPos{c.x - 1, c.y, 0}, CellPos{c.x, c.y + 1, 0}, CellPos{c.x, c.y - 1, 0}}) {
            if (!a.map->inBounds(s) || !a.map->groundWalkable(s) || seen[static_cast<size_t>(a.map->index(s))] != 0) {
                continue;
            }
            seen[static_cast<size_t>(a.map->index(s))] = 1;
            ++reached;
            next.push(a.map->index(s));
        }
    }
    PROCGEN_REQUIRE(roofed > 0);
    CHECK(static_cast<float>(reached) / static_cast<float>(roofed) > 0.95f);

    // Cave pieces are drawn near their models' own size (their list is in metres: once drawn as so many times the model).
    const ProcDress& dress = a.procgen.dress();
    int cavePieces = 0;
    for (int cy = 0; cy < dress.chunksY(); ++cy) {
        for (int cx = 0; cx < dress.chunksX(); ++cx) {
            for (const ProcPiece& p : dress.chunk(cx, cy)) {
                const std::string& kind = dress.kindNames()[p.kind];
                if (kind.rfind("Cave_", 0) == 0 || kind.rfind("Mine_", 0) == 0) {
                    ++cavePieces;
                    CHECK(p.sx > 0.3f);  // a narrow rock face
                    CHECK(p.sx < 2.5f);
                    CHECK(p.sz > (p.hold == ProcPiece::Hold::Ceiling ? 0.29f : 0.4f));  // ceilings lie flatter where the mountain is thin
                    CHECK(p.sz < 2.5f);
                }
            }
        }
    }
    CHECK(cavePieces > 100);
}
