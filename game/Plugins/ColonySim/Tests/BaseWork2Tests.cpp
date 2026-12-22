// Base work 2 (sneed 2026-12-07): the colony's Home area, and the straight wall ladder (steel or wood, against a wall).
#include "ColonySim/Areas.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

using namespace colony;

// Exceptions are off, so doctest's REQUIRE can't be used: check, and leave the test on failure.
#define BW2_REQUIRE(...)                                   \
    do {                                                   \
        const bool bw2Ok = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(bw2Ok, #__VA_ARGS__);                \
        if (!bw2Ok) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> bw2Defs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

}  // namespace

TEST_CASE("Home area: the cells near the colony's things, nowhere limited before it has any") {
    Areas areas;
    const Entity pawn = static_cast<Entity>(3);
    std::string error;
    CHECK(areas.assign(pawn, kHomeArea, error));
    CHECK(areas.anyHome());
    CHECK(areas.homeStale());
    CHECK(areas.allows(pawn, CellPos{40, 40, 0}));  // no range yet: anywhere
    std::vector<uint8_t> cells(16 * 16, 0);
    cells[5 * 16 + 5] = 1;
    areas.setHomeRange(cells, 16, 16);
    CHECK_FALSE(areas.homeStale());
    CHECK(areas.allows(pawn, CellPos{5, 5, 0}));
    CHECK(areas.allows(pawn, CellPos{5, 5, 1}));  // any level
    CHECK_FALSE(areas.allows(pawn, CellPos{6, 5, 0}));
    CHECK_FALSE(areas.allows(pawn, CellPos{40, 40, 0}));
    CHECK(areas.assign(pawn, kNoArea, error));
    CHECK_FALSE(areas.anyHome());
}

TEST_CASE("Home area: the sim keeps it round the colony's buildings, 10 cells out, and it survives a save") {
    const auto defs = bw2Defs();
    Sim sim(SimSettings{5, 64, 1, 0, true}, defs);
    BW2_REQUIRE(!sim.haulers().empty());
    const Entity pawn = sim.haulers()[0];
    CHECK(sim.things().spawn("Wall", CellPos{30, 30, 0}) != kNoEntity);
    sim.submit(AssignAreaCommand{pawn, kHomeArea});
    sim.step();
    CHECK(sim.areas().areaOf(pawn) == kHomeArea);
    CHECK(sim.areas().homeCount() > 0);
    CHECK(sim.areas().allows(pawn, CellPos{30, 30, 0}));
    CHECK(sim.areas().allows(pawn, CellPos{40, 30, 0}));   // 10 cells away
    CHECK_FALSE(sim.areas().allows(pawn, CellPos{41, 30, 0}));
    CHECK_FALSE(sim.areas().allows(pawn, CellPos{38, 38, 0}));  // outside the disc
    // A new building widens it within a game minute.
    CHECK(sim.things().spawn("Wall", CellPos{50, 30, 0}) != kNoEntity);
    sim.stepMany(60);
    CHECK(sim.areas().allows(pawn, CellPos{45, 30, 0}));
    const std::vector<uint8_t> bytes = saveSim(sim);
    SaveLoadResult loaded = loadSim(bytes, defs);
    BW2_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->areas().areaOf(pawn) == kHomeArea);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
}

TEST_CASE("Wall ladder: straight, steel or wood only, steel first, and only against a wall") {
    const auto defs = bw2Defs();
    Sim sim(SimSettings{5, 48, 0, 0, true}, defs);
    const DefId ladder = defs->idOf("Things", "WallLadder");
    const DefId steel = defs->idOf("Things", "Steel");
    const DefId wood = defs->idOf("Things", "WoodLog");
    BW2_REQUIRE(ladder.valid());
    CHECK(sim.construction().stuffFits(ladder, steel));
    CHECK(sim.construction().stuffFits(ladder, wood));
    CHECK_FALSE(sim.construction().stuffFits(ladder, defs->idOf("Things", "Plasteel")));
    CHECK_FALSE(sim.construction().stuffFits(ladder, defs->idOf("Things", "BlocksGranite")));
    CHECK(defs->get(ladder).text("building.defaultStuff") == "Steel");
    // The old leaning ladder is kept but no longer offered in the build menu.
    CHECK_FALSE(defs->get(defs->idOf("Things", "Ladder")).has("designationCategory"));
    std::string error;
    // Out in the open: refused.
    CHECK(sim.construction().placeBlueprint(ladder, steel, CellPos{20, 20, 0}, Rot4::North, error) == kNoEntity);
    CHECK(error.find("against a wall") != std::string::npos);
    // With a wall right behind it (north of it, facing north): planned.
    CHECK(sim.things().spawn("Wall", CellPos{20, 21, 0}) != kNoEntity);
    error.clear();
    CHECK(sim.construction().placeBlueprint(ladder, steel, CellPos{20, 20, 0}, Rot4::North, error) != kNoEntity);
    CHECK(error.empty());
}

namespace {

// Builds a wall of `stuff` with one colonist; says whether its builder was ever seen welding, and before half way.
void bw2WeldRun(const std::string& stuff, bool& welded, bool& weldedEarly) {
    const auto defs = bw2Defs();
    Sim sim(SimSettings{5, 48, 0, 0, true}, defs);
    welded = false;
    weldedEarly = false;
    sim.submit(SpawnThingCommand{"Human", CellPos{10, 10, 0}, 1});
    sim.submit(SpawnThingCommand{stuff, CellPos{6, 6, 0}, 20});
    sim.step();
    sim.submit(PlaceBlueprintCommand{"Wall", stuff, CellPos{14, 10, 0}, Rot4::North});
    Snapshot snap;
    for (int i = 0; i < 1500 && sim.map().passage(CellPos{14, 10, 0}) != Passage::Blocked; ++i) {
        sim.step();
        sim.writeSnapshot(snap);
        for (const ThingView& v : snap.things) {
            if (v.welding) {
                welded = true;
                weldedEarly = weldedEarly || v.jobProgress < 0.5f;
            }
        }
    }
}

}  // namespace

TEST_CASE("Welding: a steel wall is welded over its second half, a wooden one never") {
    bool welded = false;
    bool early = false;
    bw2WeldRun("Steel", welded, early);
    CHECK(welded);
    CHECK_FALSE(early);
    bw2WeldRun("WoodLog", welded, early);
    CHECK_FALSE(welded);
}
