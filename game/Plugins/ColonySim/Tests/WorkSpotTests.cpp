// Work spots (sneed 2026-12-07, docs/design/construction.md "Work spots"): a production bench is worked from one cell
// centred on its front, which turns with it; nothing that blocks standing goes there, and pawns stand there to work.

#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define WORKSPOT_REQUIRE(...)                                   \
    do {                                                        \
        const bool workspotOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                     \
        CHECK(workspotOk);                                      \
        if (!workspotOk) {                                      \
            return;                                             \
        }                                                       \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> workSpotDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A clear, flat 10 x 10 patch's corner (every cell walkable and empty).
bool workSpotClearPatch(const Sim& sim, CellPos& out) {
    const Map& map = sim.map();
    for (int y0 = 4; y0 + 10 < map.height() - 4; ++y0) {
        for (int x0 = 4; x0 + 10 < map.width() - 4; ++x0) {
            bool ok = true;
            for (int y = y0; y < y0 + 10 && ok; ++y) {
                for (int x = x0; x < x0 + 10 && ok; ++x) {
                    const CellPos c{x, y, 0};
                    ok = map.walkable(c) && map.buildingAt(c) == kNoEntity;
                }
            }
            if (ok) {
                out = CellPos{x0, y0, 0};
                return true;
            }
        }
    }
    return false;
}

}  // namespace

TEST_CASE("work spot: centred on the front and turns with the bench") {
    const CellRect rect{10, 10, 3, 2, 0};
    CHECK(Construction::workSpotOf(rect, Rot4::North) == CellPos{11, 12, 0});
    CHECK(Construction::workSpotOf(rect, Rot4::South) == CellPos{11, 9, 0});
    const CellRect side{10, 10, 2, 3, 0};
    CHECK(Construction::workSpotOf(side, Rot4::East) == CellPos{12, 11, 0});
    CHECK(Construction::workSpotOf(side, Rot4::West) == CellPos{9, 11, 0});
}

TEST_CASE("work spot: benches have one, walls and beds don't") {
    auto sim = std::make_unique<Sim>(SimSettings{7, 64, 0, 0, true}, workSpotDefs());
    const DefDatabase& defs = *workSpotDefs();
    CHECK(sim->construction().hasWorkSpot(defs.idOf("Things", "SimpleResearchBench")));
    CHECK(sim->construction().hasWorkSpot(defs.idOf("Things", "ElectricStove")));
    CHECK(sim->construction().hasWorkSpot(defs.idOf("Things", "TailorBenchHand")));
    CHECK_FALSE(sim->construction().hasWorkSpot(defs.idOf("Things", "Wall")));
    CHECK_FALSE(sim->construction().hasWorkSpot(defs.idOf("Things", "Bed")));
}

TEST_CASE("work spot: can't be blocked, either way round") {
    auto sim = std::make_unique<Sim>(SimSettings{7, 64, 0, 0, true}, workSpotDefs());
    CellPos at;
    WORKSPOT_REQUIRE(workSpotClearPatch(*sim, at));
    const DefDatabase& defs = *workSpotDefs();
    const DefId bench = defs.idOf("Things", "SimpleResearchBench");
    const DefId wall = defs.idOf("Things", "Wall");
    const DefId steel = defs.idOf("Things", "Steel");
    Construction& construction = sim->construction();
    const CellPos benchAt{at.x + 2, at.y + 2, 0};
    const CellPos spot = Construction::workSpotOf(CellRect{benchAt.x, benchAt.y, 3, 2, 0}, Rot4::North);

    // A wall already on the spot: the bench can't go there facing it, but can facing away.
    WORKSPOT_REQUIRE(sim->things().spawn(wall, spot, 1) != kNoEntity);
    CHECK_FALSE(construction.whyNotBlueprint(bench, steel, benchAt, Rot4::North).empty());
    CHECK(construction.whyNotBlueprint(bench, steel, benchAt, Rot4::South).empty());

    // A bench planned first: no wall may be planned on its spot, but beside it is fine.
    const CellPos otherAt{at.x + 2, at.y + 6, 0};
    std::string error;
    const Entity plan = construction.placeBlueprint(bench, steel, otherAt, Rot4::South, error);
    CHECK_MESSAGE(plan != kNoEntity, error);
    WORKSPOT_REQUIRE(plan != kNoEntity);
    CellPos planSpot;
    WORKSPOT_REQUIRE(construction.workSpotOf(plan, planSpot));
    CHECK(planSpot == CellPos{otherAt.x + 1, otherAt.y - 1, 0});
    CHECK_FALSE(construction.whyNotBlueprint(wall, steel, planSpot, Rot4::North).empty());
    CHECK(construction.whyNotBlueprint(wall, steel, CellPos{planSpot.x + 3, planSpot.y, 0}, Rot4::North).empty());
}

TEST_CASE("work spot: pawns stand on it to use the bench") {
    auto sim = std::make_unique<Sim>(SimSettings{7, 64, 0, 0, true}, workSpotDefs());
    CellPos at;
    WORKSPOT_REQUIRE(workSpotClearPatch(*sim, at));
    const Entity bench = sim->things().spawn("SimpleResearchBench", CellPos{at.x + 2, at.y + 2, 0}, 1, Rot4::East);
    WORKSPOT_REQUIRE(bench != kNoEntity);
    CellPos stand;
    WORKSPOT_REQUIRE(sim->construction().useCell(bench, CellPos{at.x, at.y, 0}, stand));
    // Facing East the 3 x 2 bench lies 2 wide and 3 deep: the spot is east of it, in the middle row.
    CHECK(stand == CellPos{at.x + 4, at.y + 3, 0});
}
