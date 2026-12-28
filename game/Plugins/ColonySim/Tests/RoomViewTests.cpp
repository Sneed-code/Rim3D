// Seeing into the building somebody stands in (docs/design/seeing-inside.md): which building it is, and which walls stand
// between the camera and them.

#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/RoomView.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/UpperFloors.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::unique_ptr<Sim> viewSim() {
    auto db = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
    return std::make_unique<Sim>(SimSettings{11, 48, 0, 0, true}, std::shared_ptr<const DefDatabase>(db));
}

// Walls round x0..x1 by y0..y1 with a ceiling over all of it.
void viewHouse(Sim& sim, int x0, int y0, int x1, int y1) {
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (x == x0 || x == x1 || y == y0 || y == y1) {
                CHECK(sim.things().spawn("Wall", CellPos{x, y, 0}) != kNoEntity);
            }
        }
    }
    sim.rooms().update();
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            CHECK(sim.upperFloors().lay(CellPos{x, y, 1}));
        }
    }
}

bool viewHas(const std::vector<CellPos>& cells, int x, int y) {
    return std::find_if(cells.begin(), cells.end(), [&](const CellPos& c) { return c.x == x && c.y == y; }) != cells.end();
}

}  // namespace

TEST_CASE("Seeing inside: the building round somebody is its own covered cells and walls, not the next house") {
    auto sim = viewSim();
    viewHouse(*sim, 10, 10, 16, 14);
    viewHouse(*sim, 20, 10, 24, 14);
    const std::vector<CellPos> cells = buildingAround(sim->map(), sim->pitchedRoofs(), CellPos{12, 12, 0});
    CHECK(cells.size() == 35);
    CHECK(viewHas(cells, 10, 10));
    CHECK_FALSE(viewHas(cells, 20, 12));
    CHECK(buildingAround(sim->map(), sim->pitchedRoofs(), CellPos{18, 12, 0}).empty());
    CHECK(buildingAround(sim->map(), sim->pitchedRoofs(), CellPos{12, 12, 0}, 8).size() >= 8);
    // A ceiling over the room only: its walls belong to it all the same.
    for (int x = 20; x <= 24; ++x) {
        sim->upperFloors().remove(CellPos{x, 10, 1});
    }
    CHECK(viewHas(buildingAround(sim->map(), sim->pitchedRoofs(), CellPos{22, 12, 0}), 22, 10));
}

TEST_CASE("Seeing inside: only the walls between the camera and somebody go low") {
    auto sim = viewSim();
    viewHouse(*sim, 10, 10, 16, 14);
    const float ground = sim->map().heightAt(13.5f, 12.5f, 0);
    const RoomEye feet{13.5f, 12.5f, ground};
    // From the south, over the ground: the south wall in front of them, not the sides or the back.
    const std::vector<CellPos> south = wallsBetween(sim->map(), sim->pitchedRoofs(), RoomEye{13.5f, 8.5f, ground + 2.0f}, feet, 0);
    CHECK(viewHas(south, 13, 10));
    CHECK_FALSE(viewHas(south, 13, 14));
    CHECK_FALSE(viewHas(south, 10, 12));
    CHECK(south.size() <= 4);
    // From inside, or from high over the wall's top: nothing in the way.
    CHECK(wallsBetween(sim->map(), sim->pitchedRoofs(), RoomEye{12.0f, 11.5f, ground + 2.0f}, feet, 0).empty());
    CHECK(wallsBetween(sim->map(), sim->pitchedRoofs(), RoomEye{13.5f, 9.5f, ground + 30.0f}, feet, 0).empty());
    CHECK(wallsBetween(sim->map(), sim->pitchedRoofs(), RoomEye{13.5f, 12.5f, ground + 6.0f}, feet, 0).empty());
}
