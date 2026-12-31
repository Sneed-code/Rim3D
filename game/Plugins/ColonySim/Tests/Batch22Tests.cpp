// Batch 22 (sneed 2026-12-11): wall-mounted things (wall lamp, wall torch, paintings, curtains, oxygen pump), ceiling
// lights, rugs you walk on, and the skyhull/orbital parts' data.
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Research.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define B22_REQUIRE(...)                                   \
    do {                                                   \
        const bool b22Ok = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(b22Ok, #__VA_ARGS__);                \
        if (!b22Ok) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> b22Defs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

}  // namespace

TEST_CASE("Wall-mounted things go only with a wall behind their back side") {
    const auto defs = b22Defs();
    Sim sim(SimSettings{5, 48, 0, 0, true}, defs);
    const DefId lamp = defs->idOf("Things", "WallLamp");
    B22_REQUIRE(lamp.valid());
    CHECK(defs->get(lamp).flag("building.wallMounted"));
    std::string error;
    // Out in the open: refused, and says why.
    CHECK(sim.construction().placeBlueprint(lamp, DefId{}, CellPos{20, 20, 0}, Rot4::North, error) == kNoEntity);
    CHECK(error.find("hangs on a wall") != std::string::npos);
    // Facing North its back is south: a wall north of it doesn't help, one south of it does.
    CHECK(sim.things().spawn("Wall", CellPos{20, 21, 0}) != kNoEntity);
    error.clear();
    CHECK(sim.construction().placeBlueprint(lamp, DefId{}, CellPos{20, 20, 0}, Rot4::North, error) == kNoEntity);
    CHECK(sim.things().spawn("Wall", CellPos{20, 19, 0}) != kNoEntity);
    error.clear();
    CHECK(sim.construction().placeBlueprint(lamp, DefId{}, CellPos{20, 20, 0}, Rot4::North, error) != kNoEntity);
    CHECK(error.empty());
    // Facing East its back is west; a planned wall counts too.
    const DefId wall = defs->idOf("Things", "Wall");
    const DefId wood = defs->idOf("Things", "WoodLog");
    CHECK(sim.construction().placeBlueprint(wall, wood, CellPos{29, 30, 0}, Rot4::North, error) != kNoEntity);
    error.clear();
    const DefId painting = defs->idOf("Things", "PaintingHangingC");
    B22_REQUIRE(painting.valid());
    CHECK(sim.construction().placeBlueprint(painting, DefId{}, CellPos{30, 30, 0}, Rot4::East, error) != kNoEntity);
    CHECK(error.empty());
    CHECK(sim.construction().placeBlueprint(painting, DefId{}, CellPos{30, 32, 0}, Rot4::West, error) == kNoEntity);
}

TEST_CASE("Mount wall cells sit right behind the back side for every turn") {
    const CellRect rect{10, 10, 2, 1, 0};
    const auto north = Construction::mountWallCells(rect, Rot4::North);
    B22_REQUIRE(north.size() == 2);
    CHECK(north[0].x == 10);
    CHECK(north[0].y == 9);
    const auto south = Construction::mountWallCells(rect, Rot4::South);
    CHECK(south[0].y == 11);
    const auto east = Construction::mountWallCells(CellRect{10, 10, 1, 2, 0}, Rot4::East);
    B22_REQUIRE(east.size() == 2);
    CHECK(east[0].x == 9);
    const auto west = Construction::mountWallCells(CellRect{10, 10, 1, 2, 0}, Rot4::West);
    CHECK(west[1].x == 11);
    CHECK(west[1].y == 11);
}

TEST_CASE("Ceiling lights need a roof or ceiling over them") {
    const auto defs = b22Defs();
    Sim sim(SimSettings{5, 48, 0, 0, true}, defs);
    for (const char* name : {"Chandelier", "CeilingLamp"}) {
        const DefId light = defs->idOf("Things", name);
        B22_REQUIRE(light.valid());
        std::string error;
        CHECK(sim.construction().placeBlueprint(light, DefId{}, CellPos{20, 20, 0}, Rot4::North, error) == kNoEntity);
        CHECK(error.find("ceiling or roof") != std::string::npos);
    }
}

TEST_CASE("Rugs are walked over and laid in the open") {
    const auto defs = b22Defs();
    Sim sim(SimSettings{5, 48, 0, 0, true}, defs);
    int row = 0;
    for (const char* name : {"RugWoven", "RugRound", "RugRunner", "RugLarge"}) {
        const DefId rug = defs->idOf("Things", name);
        B22_REQUIRE(rug.valid());
        CHECK(defs->get(rug).text("passability") == "Standable");
        std::string error;
        CHECK(sim.construction().placeBlueprint(rug, DefId{}, CellPos{12, 12 + 6 * row++, 0}, Rot4::North, error) != kNoEntity);
        CHECK(error.empty());
    }
}

TEST_CASE("Skyhull and orbital parts are buildable with their research and costs") {
    const auto defs = b22Defs();
    Sim sim(SimSettings{5, 48, 0, 0, true}, defs);
    for (const char* name : {"VacBarrier", "OxygenPump", "OrbitalScanner"}) {
        const DefId def = defs->idOf("Things", name);
        B22_REQUIRE(def.valid());
        CHECK(sim.construction().buildable(def));
        CHECK(!sim.construction().costOf(def, DefId{}).empty());
        CHECK(defs->get(def).has("researchPrerequisite"));
    }
    // The lift ship can't fly yet: its parts are known (old saves have some) and on no menu, bench or research screen.
    for (const char* name : {"PilotConsole", "ChemfuelTankSmall", "ChemfuelTankLarge", "ThrusterSmall", "ThrusterLarge", "LiftFieldExtender",
                             "SignalJammer", "LiftAnchor", "LiftEngine", "LiftCore", "LiftPanel"}) {
        const DefId def = defs->idOf("Things", name);
        B22_REQUIRE(def.valid());
        CHECK(defs->get(def).has("shelved"));
        CHECK(defs->get(def).text("designationCategory").empty());
    }
    for (const char* name : {"LiftTechBasic", "LiftTechStandard", "LiftTechAdvanced"}) {
        CHECK(defs->idOf("Research", name).valid());
        CHECK(sim.research().find(name) == nullptr);
    }
}
