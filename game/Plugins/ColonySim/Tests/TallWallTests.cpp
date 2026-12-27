// Walls up to three storeys (sneed 2026-12-13; docs/design/construction.md "Tall walls"): a wall's next storey is planned
// right over it, built bottom up, by builders standing on top of a finished storey beside it.

#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> tallWallDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

Sim tallWallSim() { return Sim(SimSettings{5, 48, 0, 0, true}, tallWallDefs()); }

std::string tallWallPlan(Sim& sim, CellPos cell) {
    sim.submit(PlaceBlueprintCommand{"Wall", "Steel", cell, Rot4::North});
    sim.step();
    std::string why;
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed) {
            why = e.message;
        }
    }
    return why;
}

bool tallWallBuilt(const Sim& sim, CellPos c) {
    const Entity b = sim.map().buildingAt(c);
    return b != kNoEntity && !sim.things().registry().all_of<ConstructionSite>(b);
}

}  // namespace

TEST_CASE("Tall walls: a storey is planned only over a wall, up to three") {
    Sim sim = tallWallSim();
    CHECK(tallWallPlan(sim, CellPos{12, 12, 1}).find("upper storey goes on a wall") != std::string::npos);
    CHECK(tallWallPlan(sim, CellPos{12, 12, 0}).empty());
    CHECK(tallWallPlan(sim, CellPos{12, 12, 1}).empty());  // on the planned wall under it
    CHECK(tallWallPlan(sim, CellPos{12, 12, 2}).empty());
    CHECK(tallWallPlan(sim, CellPos{12, 12, 3}).find("3 storeys") != std::string::npos);
    const Entity top = sim.construction().siteAt(CellPos{12, 12, 2});
    CHECK(top != kNoEntity);
    if (top == kNoEntity) {
        return;
    }
    CHECK(sim.construction().waitingForSupport(top));  // nothing under it is finished
    CHECK_FALSE(sim.construction().waitingForSupport(sim.construction().siteAt(CellPos{12, 12, 0})));
}

TEST_CASE("Tall walls: a three-storey wall is built bottom up by builders standing on the wall beside it") {
    Sim sim = tallWallSim();
    sim.submit(SpawnThingCommand{"Human", CellPos{10, 6, 0}, 1});
    sim.submit(SpawnThingCommand{"Human", CellPos{11, 6, 0}, 1});
    sim.submit(SpawnThingCommand{"Steel", CellPos{8, 6, 0}, 75});
    sim.submit(SpawnThingCommand{"Steel", CellPos{8, 7, 0}, 75});
    sim.step();
    // A row of three walls, each three storeys, plus a lone pillar of three (no wall beside it: built from its own top).
    for (int level = 0; level < 3; ++level) {
        for (int x = 10; x <= 12; ++x) {
            CHECK(tallWallPlan(sim, CellPos{x, 10, level}).empty());
        }
        CHECK(tallWallPlan(sim, CellPos{20, 14, level}).empty());
    }
    bool orderKept = true;
    bool sawPerchHigh = false;
    int built = 0;
    for (int step = 0; step < 20000 && built < 12; ++step) {
        sim.step();
        built = 0;
        for (const CellPos base : {CellPos{10, 10, 0}, CellPos{11, 10, 0}, CellPos{12, 10, 0}, CellPos{20, 14, 0}}) {
            for (int level = 0; level < 3; ++level) {
                const CellPos c{base.x, base.y, level};
                if (tallWallBuilt(sim, c)) {
                    ++built;
                    orderKept = orderKept && (level == 0 || tallWallBuilt(sim, CellPos{c.x, c.y, level - 1}));
                }
            }
        }
        if (step % 20 == 0) {
            Snapshot snap;
            sim.writeSnapshot(snap);
            for (const ThingView& v : snap.things) {
                sawPerchHigh = sawPerchHigh || (v.category == ThingCategory::Pawn && v.perched && v.level == 2 && v.z >= sim.map().heightAt(v.x, v.y) + 1.9f * Map::kLevelHeightM);
            }
        }
    }
    CHECK(built == 12);
    CHECK(orderKept);
    CHECK(sawPerchHigh);  // someone stood on a second storey's top to build a third
    CHECK(sim.stats().failedJobs == 0);
}

TEST_CASE("Tall walls: the storeys over a wall that is shot away come down, one door in it holds them, and saves load") {
    Sim sim = tallWallSim();
    const auto put = [&](const char* def, CellPos c) {
        const Entity e = sim.things().make(sim.defs().idOf("Things", def));
        const bool stands = sim.things().spawnAt(e, c);
        CHECK(stands);
        return e;
    };
    const auto loadsTheSame = [&] {
        const SaveLoadResult loaded = loadSim(saveSim(sim), tallWallDefs());
        CHECK(loaded.error == "");
        return loaded.sim != nullptr && loaded.sim->stateHash() == sim.stateHash();
    };
    Entity base = kNoEntity;
    for (int x = 10; x <= 12; ++x) {
        for (int level = 0; level < 3; ++level) {
            const Entity wall = put("Wall", CellPos{x, 10, level});
            base = x == 11 && level == 0 ? wall : base;
        }
    }
    sim.step();
    CHECK(tallWallBuilt(sim, CellPos{11, 10, 2}));  // nothing falls by itself
    CHECK(loadsTheSame());

    sim.combat().damageBuilding(base, 1000000);
    sim.step();
    CHECK_FALSE(tallWallBuilt(sim, CellPos{11, 10, 0}));
    CHECK_FALSE(tallWallBuilt(sim, CellPos{11, 10, 1}));
    CHECK_FALSE(tallWallBuilt(sim, CellPos{11, 10, 2}));
    CHECK(tallWallBuilt(sim, CellPos{10, 10, 2}));  // its neighbours stand on their own
    CHECK(tallWallBuilt(sim, CellPos{12, 10, 2}));
    CHECK(loadsTheSame());

    // A door put in the wall's lowest storey (it takes the wall's place) holds up the rest.
    sim.things().destroy(sim.map().buildingAt(CellPos{12, 10, 0}));
    put("Door", CellPos{12, 10, 0});
    sim.stepMany(5);
    CHECK(tallWallBuilt(sim, CellPos{12, 10, 1}));
    CHECK(tallWallBuilt(sim, CellPos{12, 10, 2}));
    CHECK(loadsTheSame());
}

TEST_CASE("Tall walls: a save made with storeys already hanging in the air opens, without them") {
    Sim sim = tallWallSim();
    for (int level = 0; level < 3; ++level) {
        const bool stands = sim.things().spawnAt(sim.things().make(sim.defs().idOf("Things", "Wall")), CellPos{20, 20, level});
        CHECK(stands);
    }
    sim.step();
    sim.things().destroy(sim.map().buildingAt(CellPos{20, 20, 0}));  // saved before the rest can come down
    const SaveLoadResult loaded = loadSim(saveSim(sim), tallWallDefs());
    CHECK(loaded.error == "");
    const bool opens = loaded.sim != nullptr;
    CHECK(opens);
    if (!opens) {
        return;
    }
    CHECK(loaded.sim->map().buildingAt(CellPos{20, 20, 1}) == kNoEntity);
    CHECK(loaded.sim->map().buildingAt(CellPos{20, 20, 2}) == kNoEntity);
    loaded.sim->stepMany(5);
    CHECK(loadSim(saveSim(*loaded.sim), tallWallDefs()).error == "");
}
