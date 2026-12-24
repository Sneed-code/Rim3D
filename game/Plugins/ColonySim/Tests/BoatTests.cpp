// Boats: afloat, aground, leaking and sinking; crews and holds; launching them (docs/design/boats.md).
#include "ColonySim/Aircraft.h"
#include "ColonySim/Boats.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fishing.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/StarPorts.h"
#include "ColonySim/Things.h"
#include "ColonySim/Water.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// No exceptions here, so a test that can't go on says so and stops.
#define BOAT_NEED(x)                  \
    do {                             \
        const bool testOk_ = (x);    \
        CHECK_MESSAGE(testOk_, #x);  \
        if (!testOk_) {             \
            return;                  \
        }                            \
    } while (false)

namespace {

std::shared_ptr<const DefDatabase> boatTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A flat map with a lake of deep water, x 20..99, y 20..79, in a rim of shallows two cells wide.
std::unique_ptr<Sim> boatTestSim() {
    auto sim = std::make_unique<Sim>(SimSettings{7, 120, 0, 0, true}, boatTestDefs());
    for (int y = 18; y < 82; ++y) {
        for (int x = 18; x < 102; ++x) {
            const bool deep = x >= 20 && x < 100 && y >= 20 && y < 80;
            sim->editMap().setTerrain(CellPos{x, y, 0}, deep ? Terrain::Water : Terrain::ShallowWater);
        }
    }
    sim->fishing().fill();
    return sim;
}

uint32_t boatTestLaunch(Sim& sim, const char* def, float x, float y, float yaw = 0.0f) {
    uint32_t id = 0;
    std::string error;
    const bool ok = sim.aircraft().launch(sim.defs().idOf("Things", def), x, y, yaw, 1, id, error);
    INFO(error);
    CHECK(ok);
    return id;
}

Entity boatTestPawn(Sim& sim, CellPos cell, bool controlled) {
    const Entity pawn = sim.things().spawn("Human", cell);
    Colonist c;
    c.skills.push_back(SkillRecord{"Animals", 10, Passion::None, 0.0f, false});
    sim.things().registry().emplace<Colonist>(pawn, std::move(c));
    sim.jobs().addWorker(pawn);
    if (controlled) {
        sim.submit(ControlPawnCommand{pawn});
        sim.step();
    }
    return pawn;
}

bool boatTestBoard(Sim& sim, Entity pawn, uint32_t craft) {
    RideCommand ride;
    ride.pawn = pawn;
    ride.craft = craft;
    sim.submit(ride);
    for (int i = 0; i < 200; ++i) {
        sim.step();
        if (sim.aircraft().find(craft)->rider == pawn) {
            return true;
        }
    }
    return false;
}

void boatTestSteer(Sim& sim, Entity pawn, float fx, float fy, int steps) {
    for (int i = 0; i < steps; ++i) {
        PilotCommand p;
        p.pawn = pawn;
        p.fx = fx;
        p.fy = fy;
        sim.submit(p);
        sim.step();
    }
}

int boatTestAshore(const Sim& sim, const char* what) {
    int n = 0;
    for (const auto [e, t, pos] : sim.things().registry().view<const Thing, const Position>().each()) {
        (void)pos;
        const Def& def = sim.defs().get(t.def);
        const StackCount* stack = sim.things().registry().try_get<StackCount>(e);
        if (what == nullptr ? def.has("fish") : def.defName() == what) {
            n += stack != nullptr ? stack->count : 1;
        }
    }
    return n;
}

}  // namespace

TEST_CASE("Boats: each floats at its draft, rides the waves and drifts with the wind") {
    for (const char* def : {"Boat_Dugout", "Boat_Fishing", "Boat_Cargo"}) {
        CAPTURE(def);
        const auto sim = boatTestSim();
        const uint32_t id = boatTestLaunch(*sim, def, 60.0f, 50.0f);
        BOAT_NEED(id != 0);
        const float level = sim->aircraft().boatSurface(60.0f, 50.0f);
        float low = 1e9f;
        float high = -1e9f;
        for (int i = 0; i < 1800; ++i) {
            sim->step();
            const Aircraft* a = sim->aircraft().find(id);
            BOAT_NEED(a != nullptr);
            low = std::min(low, a->z - level);
            high = std::max(high, a->z - level);
        }
        CHECK(low > -1.0f);
        CHECK(high < 1.0f);
        CHECK(high > low);
        const Aircraft* a = sim->aircraft().find(id);
        CHECK(std::hypot(a->x - 60.0f, a->y - 50.0f) < 25.0f);
        CHECK(a->tilt < 0.05f);
    }
}

TEST_CASE("Boats: none goes in on land or where it is too shallow") {
    const auto sim = boatTestSim();
    const AircraftSystem& craft = sim->aircraft();
    const AircraftSpec* cargo = craft.spec(sim->defs().idOf("Things", "Boat_Cargo"));
    BOAT_NEED(cargo != nullptr);
    CHECK(cargo->boat);
    CHECK(craft.boatFits(*cargo, 60.0f, 50.0f, 0.0f));
    CHECK_FALSE(craft.boatFits(*cargo, 24.0f, 50.0f, 0.0f));
    CHECK_FALSE(craft.boatFits(*cargo, 8.0f, 8.0f, 0.0f));
    uint32_t id = 0;
    std::string error;
    CHECK_FALSE(sim->aircraft().launch(sim->defs().idOf("Things", "Boat_Cargo"), 5.0f, 110.0f, 0.0f, 1, id, error));
    CHECK_FALSE(error.empty());
}

TEST_CASE("Boats: the player paddles out from the bank, runs aground and gets off") {
    const auto sim = boatTestSim();
    const uint32_t id = boatTestLaunch(*sim, "Boat_Dugout", 22.0f, 50.0f);
    BOAT_NEED(id != 0);
    const Entity pawn = boatTestPawn(*sim, CellPos{17, 50, 0}, true);
    BOAT_NEED(boatTestBoard(*sim, pawn, id));
    CHECK_FALSE(sim->pawnSwimming(pawn));
    boatTestSteer(*sim, pawn, 1.0f, 0.0f, 450);
    const Aircraft* a = sim->aircraft().find(id);
    CHECK(a->x > 40.0f);
    CHECK(std::hypot(a->vx, a->vy) < 4.0f);
    CHECK(sim->things().registry().get<Position>(pawn).x == doctest::Approx(a->x).epsilon(0.2));
    // North until the bank stops it: it never climbs out of the water.
    boatTestSteer(*sim, pawn, 0.0f, 1.0f, 900);
    a = sim->aircraft().find(id);
    CHECK(a->y > 70.0f);
    CHECK(a->y < 82.0f);
    RideCommand off;
    off.action = RideAction::Dismount;
    off.pawn = pawn;
    sim->submit(off);
    sim->step();
    CHECK(sim->aircraft().find(id)->rider == kNoEntity);
}

TEST_CASE("Boats: a holed boat takes in water and goes down with nobody in it") {
    const auto sim = boatTestSim();
    const uint32_t id = boatTestLaunch(*sim, "Boat_Fishing", 60.0f, 50.0f);
    BOAT_NEED(id != 0);
    const Entity pawn = boatTestPawn(*sim, CellPos{17, 50, 0}, true);
    std::string error;
    BOAT_NEED(sim->riding().mountCraft(pawn, id, 255, false, error));
    sim->aircraft().setCondition(id, 40.0f, 30.0f);
    bool leaking = false;
    bool gone = false;
    for (int i = 0; i < 30 * 600 && !gone; ++i) {
        sim->step();
        const Aircraft* a = sim->aircraft().find(id);
        leaking = leaking || (a != nullptr && a->tilt > 0.1f);
        gone = a == nullptr || a->phase == AircraftPhase::Wreck;
    }
    CHECK(leaking);
    CHECK(gone);
    CHECK(sim->aircraft().ridden(pawn) == nullptr);
    CHECK(sim->things().spawned(pawn));
}

TEST_CASE("Boats: a crew goes out to the ground, fills the hold and brings the catch home") {
    const auto sim = boatTestSim();
    const uint32_t id = boatTestLaunch(*sim, "Boat_Fishing", 22.0f, 50.0f, 1.5708f);
    BOAT_NEED(id != 0);
    WaterOrderCommand order;
    order.action = "ground";
    order.rect = CellRect{70, 40, 20, 20, 0};
    sim->submit(order);
    boatTestPawn(*sim, CellPos{14, 50, 0}, false);
    bool fishing = false;
    bool home = false;
    float farthest = 0.0f;
    float drift = 0.0f;  // how far it is carried off while they fish, at anchor in wind and current
    float fromX = -1.0f;
    float fromY = -1.0f;
    int most = 0;
    for (int i = 0; i < 90000 && boatTestAshore(*sim, nullptr) < 5; ++i) {
        sim->step();
        const BoatState* b = sim->boats().find(id);
        if (b == nullptr) {
            continue;
        }
        fishing = fishing || b->task == BoatTask::Fishing;
        if (const Aircraft* a = sim->aircraft().find(id); b->task != BoatTask::Fishing) {
            fromX = -1.0f;
        } else if (fromX < 0.0f) {
            fromX = a->x;
            fromY = a->y;
        } else {
            drift = std::max(drift, std::hypot(a->x - fromX, a->y - fromY));
        }
        home = home || b->task == BoatTask::Home;
        farthest = std::max(farthest, sim->aircraft().find(id)->x);
        int held = 0;
        for (const auto& [item, count] : b->hold) {
            (void)item;
            held += count;
        }
        most = std::max(most, held);
    }
    CHECK(fishing);
    CHECK(home);
    CHECK(drift < 4.0f);
    CHECK(farthest > 60.0f);
    CHECK(most > 5);
    CHECK(boatTestAshore(*sim, nullptr) >= 5);
}

TEST_CASE("Boats: goods are carried aboard, and put ashore again") {
    const auto sim = boatTestSim();
    const uint32_t id = boatTestLaunch(*sim, "Boat_Dugout", 21.5f, 50.0f, 1.5708f);
    BOAT_NEED(id != 0);
    sim->things().spawn("Steel", CellPos{12, 50, 0}, 60);
    boatTestPawn(*sim, CellPos{11, 48, 0}, false);
    sim->step();
    WaterOrderCommand order;
    order.action = "load";
    order.boat = id;
    order.item = "Steel";
    order.value = 40;
    sim->submit(order);
    const DefId steel = sim->defs().idOf("Things", "Steel");
    auto held = [&] {
        const BoatState* b = sim->boats().find(id);
        int n = 0;
        if (b != nullptr) {
            for (const auto& [item, count] : b->hold) {
                n += item == steel ? count : 0;
            }
        }
        return n;
    };
    for (int i = 0; i < 6000 && held() < 40; ++i) {
        sim->step();
    }
    CHECK(held() == 40);
    CHECK(boatTestAshore(*sim, "Steel") == 20);
    order.action = "unload";
    sim->submit(order);
    for (int i = 0; i < 600 && held() > 0; ++i) {
        sim->step();
    }
    CHECK(held() == 0);
    CHECK(boatTestAshore(*sim, "Steel") == 60);
}

TEST_CASE("Boats: the player sends a crewed boat somewhere and it finds the way") {
    const auto sim = boatTestSim();
    // A spit of land across the lake with a gap at the top.
    for (int y = 20; y < 70; ++y) {
        for (int x = 58; x < 62; ++x) {
            sim->editMap().setTerrain(CellPos{x, y, 0}, Terrain::Soil);
        }
    }
    const uint32_t id = boatTestLaunch(*sim, "Boat_Dugout", 40.0f, 40.0f);
    const Entity pawn = boatTestPawn(*sim, CellPos{14, 50, 0}, false);
    std::string error;
    BOAT_NEED(sim->riding().mountCraft(pawn, id, 255, false, error));
    WaterOrderCommand order;
    order.action = "sail";
    order.boat = id;
    order.x = 80.0f;
    order.y = 40.0f;
    sim->submit(order);
    for (int i = 0; i < 4500; ++i) {
        sim->step();
        if (sim->boats().find(id)->task == BoatTask::None && i > 100) {
            break;
        }
    }
    const Aircraft* a = sim->aircraft().find(id);
    CHECK(std::hypot(a->x - 80.0f, a->y - 40.0f) < 6.0f);
    CHECK(a->hp > 0.8f * sim->aircraft().spec(a->def)->maxHp);
}

TEST_CASE("Boats: a save keeps hold, water aboard and task") {
    // A made map, for a save keeps the seed and not water painted on by a test: the first with a wide enough lake.
    std::unique_ptr<Sim> sim;
    uint32_t id = 0;
    CellPos shore{};
    CellPos goal{};
    for (uint64_t seed = 1; seed <= 12 && id == 0; ++seed) {
        sim = std::make_unique<Sim>(SimSettings{seed, 200}, boatTestDefs());
        sim->fishing().fill();
        const Map& map = sim->map();
        const auto wide = [&](int x, int y, int r) {
            for (int dy = -r; dy <= r; ++dy) {
                for (int dx = -r; dx <= r; ++dx) {
                    if (map.waterDepthAt(static_cast<float>(x + dx) + 0.5f, static_cast<float>(y + dy) + 0.5f) < 0.4f) {
                        return false;
                    }
                }
            }
            return true;
        };
        for (int y = 12; y < 188 && id == 0; ++y) {
            for (int x = 12; x < 180 && id == 0; ++x) {
                if (wide(x, y, 3) && wide(x + 6, y, 3)) {
                    std::string launchError;
                    sim->aircraft().launch(sim->defs().idOf("Things", "Boat_Dugout"), static_cast<float>(x), static_cast<float>(y), 0.0f, 1, id, launchError);
                    goal = CellPos{x + 6, y, 0};
                }
            }
        }
    }
    BOAT_NEED(id != 0);
    BOAT_NEED(nearestShore(sim->map(), static_cast<float>(goal.x), static_cast<float>(goal.y), 0, 100, shore));
    const Entity pawn = boatTestPawn(*sim, shore, false);
    std::string error;
    BOAT_NEED(sim->riding().mountCraft(pawn, id, 255, false, error));
    sim->step();
    CHECK(sim->boats().load(id, sim->defs().idOf("Things", "Steel"), 25) == 25);
    CHECK(sim->boats().sailTo(id, static_cast<float>(goal.x), static_cast<float>(goal.y), error));
    for (int i = 0; i < 60; ++i) {
        sim->step();
    }
    const SaveLoadResult loaded = loadSim(saveSim(*sim), boatTestDefs());
    INFO(loaded.error);
    BOAT_NEED(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    for (int i = 0; i < 300; ++i) {
        sim->step();
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    BOAT_NEED(loaded.sim->boats().find(id) != nullptr);
    CHECK(loaded.sim->boats().find(id)->hold.size() == 1);
}

TEST_CASE("Boats: a jetty is walked on over deep water") {
    const auto sim = boatTestSim();
    CHECK_FALSE(sim->map().walkable(CellPos{40, 85, 0}) == false);
    for (int y = 70; y < 83; ++y) {
        sim->things().spawn("Jetty", CellPos{40, y, 0});
    }
    const Entity pawn = boatTestPawn(*sim, CellPos{40, 84, 0}, false);
    sim->step();
    sim->submit(DraftCommand{pawn, true});
    sim->step();
    sim->submit(MoveOrderCommand{pawn, CellPos{40, 71, 0}});
    bool wet = false;
    for (int i = 0; i < 1500; ++i) {
        sim->step();
        wet = wet || sim->pawnSwimming(pawn);
    }
    const CellPos at = cellOf(sim->things().registry().get<Position>(pawn));
    CHECK(at.y <= 73);
    CHECK_FALSE(wet);
}

TEST_CASE("Boats: the player lets the net out, and steering takes it in again") {
    const auto sim = boatTestSim();
    const uint32_t id = boatTestLaunch(*sim, "Boat_Fishing", 60.0f, 50.0f);
    const Entity pawn = boatTestPawn(*sim, CellPos{14, 50, 0}, true);
    std::string error;
    BOAT_NEED(sim->riding().mountCraft(pawn, id, 255, false, error));
    sim->step();
    WaterOrderCommand order;
    order.action = "fish";
    order.boat = id;
    sim->submit(order);
    for (int i = 0; i < 9000 && sim->boats().find(id)->hold.empty(); ++i) {
        sim->step();
    }
    CHECK_FALSE(sim->boats().find(id)->hold.empty());
    CHECK(sim->boats().find(id)->task == BoatTask::Fishing);
    boatTestSteer(*sim, pawn, 1.0f, 0.0f, 5);
    CHECK(sim->boats().find(id)->task == BoatTask::None);
}
