// Walls up to three storeys (sneed 2026-12-13; docs/design/construction.md "Tall walls"): a wall's next storey is planned
// right over it, built bottom up, by builders standing on top of a finished storey beside it.

#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Jobs.h"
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
