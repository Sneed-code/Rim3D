// Moving water: floods, burst tanks and pools, rivers let in (docs/design/flood.md).
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Flood.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Water.h"
#include "ColonySim/Weather.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define FLOOD_REQUIRE(...)                                   \
    do {                                                     \
        const bool floodOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(floodOk, #__VA_ARGS__);                \
        if (!floodOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> floodTestDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct FloodFixture {
    std::unique_ptr<Sim> simPtr;
    Sim& sim;

    explicit FloodFixture(int size = 64)
        : simPtr(std::make_unique<Sim>(SimSettings{7, size, 0, 0, true, "Human", "Steel", 0}, floodTestDefs())), sim(*simPtr) {
        for (int y = 0; y < sim.map().height(); ++y) {
            for (int x = 0; x < sim.map().width(); ++x) {
                sim.plants().remove(CellPos{x, y, 0});
            }
        }
        sim.setOutdoorOverride(20.0f);
        sim.weather().force("Clear", 400.0);
    }
    Flood& flood() { return sim.flood(); }
    Map& map() { return sim.editMap(); }
    void run(int steps) {
        for (int i = 0; i < steps; ++i) {
            sim.step();
        }
    }
    void wallRing(int x0, int y0, int x1, int y1) {
        for (int x = x0; x <= x1; ++x) {
            sim.things().spawn("Wall", CellPos{x, y0, 0});
            sim.things().spawn("Wall", CellPos{x, y1, 0});
        }
        for (int y = y0 + 1; y < y1; ++y) {
            sim.things().spawn("Wall", CellPos{x0, y, 0});
            sim.things().spawn("Wall", CellPos{x1, y, 0});
        }
    }
};

}  // namespace

TEST_CASE("Flood: poured water spreads, levels out and keeps its volume, then sleeps") {
    FloodFixture f;
    const bool poured = f.flood().pour(CellPos{32, 32, 0}, 20000.0f);  // 20 m^3 on one cell: a 20 m column
    FLOOD_REQUIRE(poured);
    CHECK(f.flood().depth(CellPos{32, 32, 0}) == doctest::Approx(20.0f));
    f.run(30);  // one real second
    // It surged out: the cells round it are wet, the column fell.
    CHECK(f.flood().depth(CellPos{32, 32, 0}) < 5.0f);
    CHECK(f.flood().depth(CellPos{36, 32, 0}) > 0.05f);
    CHECK(f.flood().depth(CellPos{32, 28, 0}) > 0.05f);
    // Nothing made or lost but what soaked or ran off the map.
    CHECK(f.flood().totalM3() + f.flood().lostM3() == doctest::Approx(20.0).epsilon(0.001));
    f.run(1200);
    // Spread over the flat map, thin and even.
    const float mid = f.flood().depth(CellPos{32, 32, 0});
    const float off = f.flood().depth(CellPos{40, 32, 0});
    CHECK(mid < 0.05f);
    CHECK(std::fabs(mid - off) < 0.01f);
    CHECK(f.flood().totalM3() + f.flood().lostM3() == doctest::Approx(20.0).epsilon(0.001));
    f.run(600);
    CHECK(f.flood().awakeChunks() == 0);  // still water costs nothing
}

TEST_CASE("Flood: walls hold water; a closed door only seeps; water runs downhill into a pit") {
    FloodFixture f;
    f.wallRing(10, 10, 16, 16);  // a 5 x 5 room
    f.run(1);
    for (int y = 11; y <= 15; ++y) {
        for (int x = 11; x <= 15; ++x) {
            f.flood().pour(CellPos{x, y, 0}, 1000.0f);  // 1 m deep
        }
    }
    f.run(300);
    CHECK(f.flood().depth(CellPos{13, 13, 0}) == doctest::Approx(1.0f).epsilon(0.01));
    CHECK(f.flood().depth(CellPos{9, 13, 0}) == 0.0f);
    CHECK(f.flood().depth(CellPos{17, 13, 0}) == 0.0f);

    // Knock the east wall out: the room drains through the gap.
    const Entity wall = f.map().buildingAt(CellPos{16, 13, 0});
    FLOOD_REQUIRE(wall != kNoEntity);
    f.sim.things().destroy(wall);
    f.run(90);
    CHECK(f.flood().depth(CellPos{18, 13, 0}) > 0.02f);
    CHECK(f.flood().depth(CellPos{13, 13, 0}) < 0.9f);

    // A pit: a cell dug 1 m down fills, water pools in the low spot.
    FloodFixture g;
    for (int y = 30; y <= 33; ++y) {
        for (int x = 30; x <= 33; ++x) {
            g.map().setGroundHeight(CellPos{x, y, 0}, -1.0f);
        }
    }
    g.flood().pour(CellPos{25, 31, 0}, 30000.0f);
    g.run(900);
    const float pit = g.flood().depth(CellPos{31, 31, 0});  // the pit's middle cell: all four corners down
    const float flat = g.flood().depth(CellPos{20, 31, 0});
    CHECK(pit > 0.2f);
    CHECK(pit > flat + 0.2f);
}

TEST_CASE("Flood: a burst water tank floods the ground round it") {
    FloodFixture f;
    const Entity tank = f.sim.things().spawn("WaterTank", CellPos{30, 30, 0});
    FLOOD_REQUIRE(tank != kNoEntity);
    const bool filled = f.flood().fill(tank);
    FLOOD_REQUIRE(filled);
    CHECK(f.flood().heldBy(tank) == doctest::Approx(9.6f).epsilon(0.01));
    CHECK(f.flood().capacityOf(tank) == doctest::Approx(10.4f).epsilon(0.01));
    CHECK(f.flood().hidden(CellPos{30, 30, 0}));  // a closed tank's water isn't drawn
    f.run(200);
    // Standing, it holds.
    CHECK(f.flood().heldBy(tank) == doctest::Approx(9.6f).epsilon(0.01));
    CHECK(f.flood().depth(CellPos{29, 30, 0}) == 0.0f);
    // Pawns feel none of it.
    CHECK(f.map().waterDepthAt(30.5f, 30.5f, 0) == 0.0f);

    f.sim.things().destroy(tank);
    f.run(60);  // two real seconds
    CHECK(f.flood().depth(CellPos{27, 30, 0}) > 0.05f);
    CHECK(f.flood().depth(CellPos{34, 31, 0}) > 0.05f);
    CHECK(f.map().waterDepthAt(28.5f, 30.5f, 0) > 0.05f);
    CHECK(f.flood().totalM3() + f.flood().lostM3() == doctest::Approx(9.6).epsilon(0.01));
}

TEST_CASE("Flood: a tank built by command comes full; a pool's water is open and can be waded") {
    FloodFixture f;
    f.sim.submit(SpawnThingCommand{"WaterTank", CellPos{20, 20, 0}});
    f.sim.submit(SpawnThingCommand{"SwimmingPool", CellPos{40, 20, 0}});
    f.run(2);
    const Entity tank = f.map().buildingAt(CellPos{20, 20, 0});
    const Entity pool = f.map().buildingAt(CellPos{41, 22, 0});
    FLOOD_REQUIRE(tank != kNoEntity);
    FLOOD_REQUIRE(pool != kNoEntity);
    CHECK(f.flood().heldBy(tank) == doctest::Approx(9.6f).epsilon(0.01));
    CHECK(f.flood().heldBy(pool) == doctest::Approx(33.6f).epsilon(0.01));
    CHECK_FALSE(f.flood().hidden(CellPos{41, 22, 0}));
    // Chest deep on a man in the middle of the pool.
    const WaterContact w = waterContactAt(f.map(), 42.0f, 23.0f, 0, kPersonHeightM);
    CHECK(w.depth == doctest::Approx(1.4f).epsilon(0.02));
    CHECK(w.band == WaterBand::Chest);
}

TEST_CASE("Flood: sandbags hold water to their height, the rest goes over") {
    FloodFixture f;
    f.wallRing(2, 20, 30, 40);  // a walled yard
    for (int y = 21; y < 40; ++y) {
        f.sim.things().spawn("Sandbags", CellPos{16, y, 0});  // split by a line of sandbags
    }
    f.run(1);
    for (int y = 21; y < 40; ++y) {
        f.flood().pour(CellPos{8, y, 0}, 3900.0f);  // 74 m^3 over the 13 x 19 cells west: about 0.3 m
    }
    f.run(900);
    CHECK(f.flood().depth(CellPos{10, 30, 0}) > 0.25f);
    CHECK(f.flood().depth(CellPos{22, 30, 0}) == 0.0f);  // held
    for (int y = 21; y < 40; ++y) {
        f.flood().pour(CellPos{8, y, 0}, 5300.0f);  // another 100 m^3: 0.7 m, over the 0.55 m sandbags
    }
    f.run(900);
    CHECK(f.flood().depth(CellPos{22, 30, 0}) > 0.01f);
}

TEST_CASE("Flood: a river lets itself in through a dug bank, until the land is at its level") {
    FloodFixture f;
    f.map().setWaterTable(0.6f);
    // A channel: cells x = 6 and 7 are deep water whose bed is down at 0 m; all the land round it stands at 0.8 m, 0.2 m
    // above the table, so nothing flows yet.
    for (int y = 0; y < f.map().height(); ++y) {
        for (int x = 0; x < f.map().width(); ++x) {
            if (x != 6 && x != 7) {
                f.map().setGroundHeight(CellPos{x, y, 0}, 0.8f);  // corners: the river's middle corners stay low
            }
        }
        for (int x = 6; x <= 7; ++x) {
            f.map().setTerrain(CellPos{x, y, 0}, Terrain::Water);
        }
    }
    f.run(120);
    CHECK(f.flood().wetCells() == 0);
    // Dig a trench from the river east, 0.5 m below the table.
    for (int x = 8; x <= 30; ++x) {
        for (int y = 31; y <= 33; ++y) {
            f.map().setGroundHeight(CellPos{x, y, 0}, 0.1f);
        }
    }
    f.run(1500);
    const float d = f.flood().depth(CellPos{20, 32, 0});
    CHECK(d > 0.3f);
    CHECK(d < 0.55f);  // at most the table (0.6) over the trench floor (0.1)
    CHECK(f.flood().depth(CellPos{20, 20, 0}) == 0.0f);
}

TEST_CASE("Flood: water on an upper floor runs off its edge to the ground") {
    FloodFixture f;
    for (int y = 20; y < 26; ++y) {
        for (int x = 20; x < 26; ++x) {
            f.map().setUpperFloor(CellPos{x, y, 1}, true);
        }
    }
    const bool poured = f.flood().pour(CellPos{22, 22, 1}, 4000.0f);
    FLOOD_REQUIRE(poured);
    CHECK(f.flood().depth(CellPos{22, 22, 1}) == doctest::Approx(4.0f));
    f.run(300);
    CHECK(f.flood().depth(CellPos{22, 22, 1}) < 0.05f);
    CHECK(f.flood().depth(CellPos{19, 22, 0}) + f.flood().depth(CellPos{26, 22, 0}) > 0.0f);
    CHECK(f.flood().totalM3() + f.flood().lostM3() == doctest::Approx(4.0).epsilon(0.01));
    // Poured into the air it falls straight down.
    const bool fell = f.flood().pour(CellPos{40, 40, 2}, 500.0f);
    FLOOD_REQUIRE(fell);
    CHECK(f.flood().depth(CellPos{40, 40, 0}) == doctest::Approx(0.5f));
}

TEST_CASE("Flood: wood floats away on the current, steel sinks; a pump drains a room") {
    FloodFixture f;
    const Entity wood = f.sim.things().spawn("WoodLog", CellPos{30, 32, 0}, 10);
    const Entity steel = f.sim.things().spawn("Steel", CellPos{30, 33, 0}, 10);
    FLOOD_REQUIRE(wood != kNoEntity);
    FLOOD_REQUIRE(steel != kNoEntity);
    // A channel walled along both sides; a strong steady source at its west end drives water east past them.
    for (int x = 0; x < 63; ++x) {
        f.sim.things().spawn("Wall", CellPos{x, 29, 0});
        f.sim.things().spawn("Wall", CellPos{x, 36, 0});
    }
    for (int y = 30; y <= 35; ++y) {
        f.sim.things().spawn("Wall", CellPos{0, y, 0});
        f.flood().addSource(CellPos{2, y, 0}, 100.0f, 600);
    }
    f.run(600);
    entt::registry& reg = f.sim.things().registry();
    const bool woodGone = !reg.valid(wood) || !reg.all_of<Position>(wood) || reg.get<Position>(wood).x > 31.0f;
    CHECK(woodGone);
    FLOOD_REQUIRE(reg.valid(steel));
    CHECK(cellOf(reg.get<Position>(steel)).x == 30);
    CHECK(f.flood().sources().empty());  // the sources ran their 600 steps

    FloodFixture g;
    g.wallRing(10, 10, 16, 16);
    g.run(1);
    for (int y = 11; y <= 15; ++y) {
        for (int x = 11; x <= 15; ++x) {
            g.flood().pour(CellPos{x, y, 0}, 200.0f);  // 5 m^3 in the room
        }
    }
    const Entity pump = g.sim.things().spawn("SumpPump", CellPos{13, 13, 0});
    FLOOD_REQUIRE(pump != kNoEntity);
    g.flood().setPowered([](Entity) { return true; });
    g.run(500);  // 5 litres a step: 2.5 m^3
    CHECK(g.flood().totalM3() == doctest::Approx(2.5).epsilon(0.05));
}

TEST_CASE("Flood: saved and loaded with the game, it carries on the same") {
    FloodFixture f;
    f.wallRing(10, 10, 20, 20);
    f.run(1);
    f.flood().pour(CellPos{12, 12, 0}, 30000.0f);
    f.flood().addSource(CellPos{40, 40, 0}, 50.0f, 400);
    f.run(45);  // mid surge: fluxes matter
    const std::vector<uint8_t> bytes = saveSim(f.sim);
    SaveLoadResult loaded = loadSim(bytes, floodTestDefs());
    FLOOD_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == f.sim.stateHash());
    for (int i = 0; i < 90; ++i) {
        f.sim.step();
        loaded.sim->step();
    }
    // The water carries on exactly the same (the whole sim's hash isn't compared here: other systems already drift a
    // little after a load, with or without water).
    StateHasher a;
    StateHasher b;
    f.flood().hashState(a);
    loaded.sim->flood().hashState(b);
    CHECK(a.value() == b.value());
    CHECK(loaded.sim->flood().depth(CellPos{15, 15, 0}) == f.flood().depth(CellPos{15, 15, 0}));
    CHECK(loaded.sim->flood().sources().size() == 1);
}



