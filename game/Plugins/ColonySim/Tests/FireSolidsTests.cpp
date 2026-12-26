// What stands in the way of a fire's gas (FireSolids.h, docs/design/abilities.md "Live fire").

#include "ColonySim/Defs.h"
#include "ColonySim/Doors.h"
#include "ColonySim/FireSolids.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Windows.h"

#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::unique_ptr<Sim> fireSolidsSim() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    SimSettings settings;
    settings.seed = 7;
    settings.mapSize = 64;
    settings.flatMap = true;
    return std::make_unique<Sim>(settings, defs);
}

// A box of cells round the middle of a room, as the fire's own: 128 cells of 0.1 m.
struct FireBox {
    static constexpr int kN = 128;
    static constexpr float kCell = 0.1f;
    float lowX, lowY, lowZ;
    std::vector<uint8_t> cells;

    FireBox(const Sim& sim, float x, float y) : lowX(x - 6.4f), lowY(y - 6.4f), lowZ(sim.map().heightAt(x, y) - 0.1f) {
        std::vector<FireBlock> blocks;
        fireBlocks(sim, x, y, 6.4f, 0, blocks);
        const std::vector<float> ground(4, sim.map().heightAt(x, y));
        fireCells(blocks, ground, 2, lowX, lowY, lowZ, kCell, kN, cells);
    }
    bool solid(float x, float y, float up) const {
        const auto i = [](float v, float low) { return static_cast<size_t>((v - low) / kCell); };
        return cells[(i(lowZ + 0.1f + up, lowZ) * kN + i(y, lowY)) * kN + i(x, lowX)] != 0;
    }
    // Nothing gets from inside the ring of walls to outside at that height.
    bool shut(float x, float y, float up) const {
        std::vector<uint8_t> seen(kN * kN, 0);
        const size_t z = static_cast<size_t>((0.1f + up) / kCell);
        std::vector<int> todo{static_cast<int>((y - lowY) / kCell) * kN + static_cast<int>((x - lowX) / kCell)};
        while (!todo.empty()) {
            const int at = todo.back();
            todo.pop_back();
            if (seen[static_cast<size_t>(at)] != 0 || cells[z * kN * kN + static_cast<size_t>(at)] != 0) {
                continue;
            }
            seen[static_cast<size_t>(at)] = 1;
            const int cx = at % kN;
            const int cy = at / kN;
            if (cx == 0 || cy == 0 || cx == kN - 1 || cy == kN - 1) {
                return false;
            }
            todo.insert(todo.end(), {at - 1, at + 1, at - kN, at + kN});
        }
        return true;
    }
};

}  // namespace

TEST_CASE("Fire solids: a room of thin walls is tight, a broken window and an open door let the fire out") {
    auto sim = fireSolidsSim();
    // Walls round the cells 21..25 each way.
    for (int y = 20; y <= 26; ++y) {
        for (int x = 20; x <= 26; ++x) {
            if (x == 20 || x == 26 || y == 20 || y == 26) {
                sim->things().spawn(x == 23 && y == 20 ? "Door" : "Wall", CellPos{x, y, 0});
            }
        }
    }
    const uint64_t shutKey = fireBlocksKey(*sim, 23.5f, 23.5f, 6.4f, 0);
    {
        const FireBox box(*sim, 23.5f, 23.5f);
        CHECK(box.shut(23.5f, 23.5f, 0.2f));
        CHECK(box.shut(23.5f, 23.5f, 1.5f));
        CHECK(box.shut(23.5f, 23.5f, 2.8f));
        CHECK(box.solid(23.5f, 23.5f, -0.05f));  // the ground
        CHECK_FALSE(box.solid(23.5f, 23.5f, 0.5f));
        CHECK_FALSE(box.solid(20.2f, 23.5f, 1.0f));  // the wall is as thin as it is drawn: 0.25 m in the middle of its cell
        CHECK(box.solid(20.5f, 23.5f, 1.0f));
    }
    CHECK(sim->windows().add(CellPos{26, 23, 0}));
    {
        const FireBox box(*sim, 23.5f, 23.5f);
        CHECK(box.shut(23.5f, 23.5f, 1.5f));  // glass holds
    }
    auto& reg = const_cast<entt::registry&>(sim->things().registry());
    const Entity window = sim->map().buildingAt(CellPos{26, 23, 0});
    CHECK(reg.all_of<Window>(window));
    reg.get<Window>(window).broken = true;
    {
        const FireBox box(*sim, 23.5f, 23.5f);
        CHECK_FALSE(box.shut(23.5f, 23.5f, 1.5f));
        CHECK(box.shut(23.5f, 23.5f, 0.4f));  // the wall under the sill
        CHECK(box.shut(23.5f, 23.5f, 2.6f));  // and over it
    }
    CHECK(fireBlocksKey(*sim, 23.5f, 23.5f, 6.4f, 0) != shutKey);
    reg.get<Window>(window).broken = false;
    const Entity door = sim->map().buildingAt(CellPos{23, 20, 0});
    CHECK(reg.all_of<Door>(door));
    reg.get<Door>(door).open = true;
    {
        const FireBox box(*sim, 23.5f, 23.5f);
        CHECK_FALSE(box.shut(23.5f, 23.5f, 0.4f));
        CHECK_FALSE(box.shut(23.5f, 23.5f, 1.8f));
        CHECK(box.shut(23.5f, 23.5f, 2.6f));  // over the door
    }
}

TEST_CASE("Fire solids: furniture stands in the way as its own shape") {
    auto sim = fireSolidsSim();
    const FireBox before(*sim, 30.5f, 30.5f);
    CHECK_FALSE(before.solid(32.5f, 30.5f, 0.4f));
    CHECK(sim->things().spawn("Sandbags", CellPos{32, 30, 0}) != kNoEntity);
    const FireBox after(*sim, 30.5f, 30.5f);
    CHECK(after.solid(32.5f, 30.5f, 0.4f));
    CHECK_FALSE(after.solid(32.5f, 30.5f, 2.0f));
}

TEST_CASE("fire solids: a box that follows the ground stands on it, and knows how high it is") {
    // A slope of 1 in 2 up along x, and a crate 1 m high that stands 6 to 7 m along, on ground 3 to 3.5 m high.
    FireBlock crate;
    crate.corners = 4;
    crate.x = {6.0f, 7.0f, 7.0f, 6.0f};
    crate.y = {3.0f, 3.0f, 4.0f, 4.0f};
    crate.zMin = 3.0f;
    crate.zMax = 4.25f;
    const std::vector<float> ground{0.0f, 4.0f, 0.0f, 4.0f};
    std::vector<uint8_t> cells;
    const FireGround about = fireCellsOver({crate}, ground, 2, 0.0f, 0.0f, 0.25f, 32, 8, cells);
    CHECK(about.low == doctest::Approx(0.0f));
    CHECK(about.span == doctest::Approx(4.0f));
    REQUIRE(cells.size() == 32u * 32u * 8u);
    const auto at = [&](int x, int y, int z) { return static_cast<int>(cells[static_cast<size_t>((z * 32 + y) * 32 + x)]); };
    // The ground itself is never in the way, however high it is, and says how high.
    CHECK(at(0, 0, 0) <= 2);
    CHECK(at(31, 0, 0) >= 100);
    CHECK(at(31, 0, 0) <= 102);
    CHECK(at(16, 20, 7) == at(16, 20, 0));
    // The crate stands on it: solid from the ground up to its own top there, open above.
    CHECK(at(26, 14, 0) >= 153);
    CHECK(at(26, 14, 2) >= 153);
    CHECK(at(26, 14, 5) <= 102);
    CHECK(at(26, 14, 0) - 153 == at(26, 14, 5));
    CHECK(at(20, 14, 0) <= 102);
}
