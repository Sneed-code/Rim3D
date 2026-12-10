// Ceilings only on walls, the wall tool's "Add ceiling" tick and the "Remove ceiling" tool (sneed 2026-12-10).

#include "ColonySim/BuildPlanner.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Map.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/UpperFloors.h"

#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define CEILTOOL_REQUIRE(...)                                   \
    do {                                                        \
        const bool ceilToolOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(ceilToolOk, #__VA_ARGS__);                \
        if (!ceilToolOk) {                                      \
            return;                                             \
        }                                                       \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> ceilToolDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> ceilToolSim() {
    return std::make_unique<Sim>(SimSettings{5, 48, 0, 0, true}, ceilToolDefs());
}

// Plans (or spawns) the ring of walls round minX..maxX by minY..maxY on the ground.
void ceilToolRing(Sim& sim, int minX, int minY, int maxX, int maxY, bool built) {
    for (int y = minY; y <= maxY; ++y) {
        for (int x = minX; x <= maxX; ++x) {
            if (x == minX || x == maxX || y == minY || y == maxY) {
                if (built) {
                    CHECK(sim.things().spawn("Wall", CellPos{x, y, 0}) != kNoEntity);
                } else {
                    sim.submit(PlaceBlueprintCommand{"Wall", "WoodLog", CellPos{x, y, 0}, Rot4::North});
                }
            }
        }
    }
    if (built) {
        sim.rooms().update();
    } else {
        sim.step();
    }
}

std::string ceilToolWhy(const Sim& sim, CellPos c) {
    const DefId ceiling = sim.defs().idOf("Things", "UpperFloor");
    return sim.construction().whyNotBlueprint(ceiling, sim.defs().idOf("Things", "WoodLog"), c, Rot4::North);
}

}  // namespace

TEST_CASE("Ceiling tool: a ceiling goes over walls or a closed room, never over open ground or on the ground") {
    auto sim = ceilToolSim();
    ceilToolRing(*sim, 10, 10, 16, 16, false);  // planned walls count
    CHECK(ceilToolWhy(*sim, CellPos{13, 13, 0}) != "");    // on the ground
    CHECK(ceilToolWhy(*sim, CellPos{13, 13, 1}) == "");    // inside the room
    CHECK(ceilToolWhy(*sim, CellPos{10, 13, 1}) == "");    // on a wall's top
    CHECK(ceilToolWhy(*sim, CellPos{18, 13, 1}) != "");    // open ground two cells out, in support reach
    CHECK(ceilToolWhy(*sim, CellPos{17, 13, 1}) != "");    // right beside the wall
    // A gap in the ring opens the room.
    const Entity gapWall = sim->construction().siteAt(CellPos{13, 10, 0});
    CEILTOOL_REQUIRE(gapWall != kNoEntity);
    sim->submit(CancelBuildCommand{gapWall});
    sim->step();
    CHECK(ceilToolWhy(*sim, CellPos{13, 13, 1}) != "");
    CHECK(ceilToolWhy(*sim, CellPos{11, 11, 1}) != "");
    // A door in the gap closes it again.
    sim->submit(PlaceBlueprintCommand{"Door", "WoodLog", CellPos{13, 10, 0}, Rot4::North});
    sim->step();
    CHECK(ceilToolWhy(*sim, CellPos{13, 13, 1}) == "");
}

TEST_CASE("Ceiling tool: Add ceiling plans ceilings over the room a wall drag closes and over its walls") {
    auto sim = ceilToolSim();
    ceilToolRing(*sim, 10, 10, 16, 16, false);
    sim->submit(PlaceBlueprintCommand{"AutoCeilingTool", "WoodLog", CellPos{13, 10, 0}, Rot4::North});
    sim->step();
    int planned = 0;
    for (int y = 8; y <= 18; ++y) {
        for (int x = 8; x <= 18; ++x) {
            const Entity site = sim->construction().siteAt(CellPos{x, y, 1});
            const bool inside = x >= 10 && x <= 16 && y >= 10 && y <= 16;
            if (inside) {
                CHECK_MESSAGE(site != kNoEntity, x, ",", y);
            } else {
                CHECK_MESSAGE(site == kNoEntity, x, ",", y);
            }
            planned += site != kNoEntity ? 1 : 0;
        }
    }
    CHECK(planned == 49);
    // Nothing is planned for a wall line that closes nothing.
    sim->submit(PlaceBlueprintCommand{"Wall", "WoodLog", CellPos{30, 30, 0}, Rot4::North});
    sim->submit(PlaceBlueprintCommand{"AutoCeilingTool", "WoodLog", CellPos{30, 30, 0}, Rot4::North});
    sim->step();
    CHECK(sim->construction().siteAt(CellPos{30, 30, 1}) == kNoEntity);
    CHECK(sim->construction().siteAt(CellPos{31, 30, 1}) == kNoEntity);
}

TEST_CASE("Ceiling tool: Remove ceiling cancels a planned ceiling and a builder takes a built one down") {
    auto sim = ceilToolSim();
    ceilToolRing(*sim, 10, 10, 16, 16, true);
    CEILTOOL_REQUIRE(sim->upperFloors().lay(CellPos{13, 13, 1}));
    sim->submit(PlaceBlueprintCommand{"UpperFloor", "WoodLog", CellPos{12, 13, 1}, Rot4::North});
    sim->step();
    CEILTOOL_REQUIRE(sim->construction().siteAt(CellPos{12, 13, 1}) != kNoEntity);

    // The planner takes both cells, not the empty one.
    const BuildPreview preview = BuildPlanner(*sim).preview("RemoveCeilingTool", "", CellPos{11, 13, 1}, CellPos{13, 13, 1}, Rot4::North,
                                                            DragShape::Filled);
    CHECK(preview.whyNot == "");
    CHECK(preview.plannable == 2);

    sim->submit(PlaceBlueprintCommand{"RemoveCeilingTool", "", CellPos{12, 13, 1}, Rot4::North});
    sim->submit(PlaceBlueprintCommand{"RemoveCeilingTool", "", CellPos{13, 13, 1}, Rot4::North});
    sim->step();
    CHECK(sim->construction().siteAt(CellPos{12, 13, 1}) == kNoEntity);
    CHECK(sim->designations().at(CellPos{13, 13, 0}) == DesignationKind::RemoveCeiling);
    CHECK(sim->map().upperFloor(CellPos{13, 13, 1}));

    // A colonist inside the room takes it down.
    sim->submit(SpawnThingCommand{"Human", CellPos{12, 12, 0}, 1});
    bool gone = false;
    for (int i = 0; i < 3000 && !gone; ++i) {
        sim->step();
        gone = !sim->map().upperFloor(CellPos{13, 13, 1});
    }
    CHECK(gone);
    CHECK(sim->designations().at(CellPos{13, 13, 0}) == DesignationKind::None);
}
