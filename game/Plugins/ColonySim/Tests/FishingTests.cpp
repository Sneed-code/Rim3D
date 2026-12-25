// Fish stocks, fishing grounds, traps and fishing as work (docs/design/fishing.md).
#include "ColonySim/Animals.h"
#include "ColonySim/Boats.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fishing.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// No exceptions here, so a test that can't go on says so and stops.
#define FISH_NEED(x)                  \
    do {                             \
        const bool testOk_ = (x);    \
        CHECK_MESSAGE(testOk_, #x);  \
        if (!testOk_) {             \
            return;                  \
        }                            \
    } while (false)

namespace {

std::shared_ptr<const DefDatabase> fishTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A flat map with a lake of deep water: x 20..79, y 20..59, in a rim of shallows two cells wide.
std::unique_ptr<Sim> fishTestSim(bool lake = true) {
    auto sim = std::make_unique<Sim>(SimSettings{7, 100, 0, 0, true}, fishTestDefs());
    for (int y = 18; lake && y < 62; ++y) {
        for (int x = 18; x < 82; ++x) {
            const bool deep = x >= 20 && x < 80 && y >= 20 && y < 60;
            sim->editMap().setTerrain(CellPos{x, y, 0}, deep ? Terrain::Water : Terrain::ShallowWater);
        }
    }
    sim->fishing().fill();
    return sim;
}

Entity fishTestWorker(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    Colonist c;
    c.skills.push_back(SkillRecord{"Animals", 10, Passion::None, 0.0f, false});
    sim.things().registry().emplace<Colonist>(pawn, std::move(c));
    sim.jobs().addWorker(pawn);
    return pawn;
}

int fishTestLying(const Sim& sim) {
    int n = 0;
    for (const auto [e, t, pos] : sim.things().registry().view<const Thing, const Position>().each()) {
        (void)pos;
        if (sim.defs().get(t.def).has("fish")) {
            const StackCount* stack = sim.things().registry().try_get<StackCount>(e);
            n += stack != nullptr ? stack->count : 1;
        }
    }
    return n;
}

}  // namespace

TEST_CASE("Fishing: a lake is one water full of fresh water fish, and a puddle holds none") {
    const auto sim = fishTestSim();
    const FishingSystem& f = sim->fishing();
    CHECK(f.species().size() == 22);
    FISH_NEED(f.bodies().size() == 1);
    const WaterBody& lake = f.bodies()[0];
    CHECK(lake.cells == 64 * 44);
    CHECK_FALSE(lake.open);
    CHECK(lake.most > 60.0);
    CHECK(lake.total() == doctest::Approx(lake.most).epsilon(0.35));
    for (size_t k = 0; k < lake.stock.size(); ++k) {
        if (lake.stock[k] > 0.0) {
            CHECK_MESSAGE(f.species()[k].fresh, f.species()[k].name);
        }
    }
    CHECK(f.densityAt(CellPos{40, 40, 0}) > 0.6f);
    CHECK(f.densityAt(CellPos{5, 5, 0}) == 0.0f);
    CHECK(f.bodyAt(CellPos{5, 5, 0}) == -1);

    const auto dry = fishTestSim(false);
    dry->editMap().setTerrain(CellPos{50, 50, 0}, Terrain::Water);
    dry->fishing().survey();
    CHECK(dry->fishing().densityAt(CellPos{50, 50, 0}) == 0.0f);
}

TEST_CASE("Fishing: eaten fish are gone, and grow back slower once nearly none are left") {
    const auto sim = fishTestSim();
    FishingSystem& f = sim->fishing();
    const double full = f.bodies()[0].total();
    CHECK(f.take(CellPos{40, 40, 0}, 10) == 10);
    CHECK(f.bodies()[0].total() == doctest::Approx(full - 10.0));
    // Half empty for twenty days, and all but empty for twenty days.
    f.take(CellPos{40, 40, 0}, static_cast<int>(f.bodies()[0].total() - 0.5 * full));
    const double half = f.bodies()[0].total();
    for (int64_t t = 0; t < 20 * 86400; ++t) {
        f.step(t);
    }
    const double grownHalf = f.bodies()[0].total() - half;
    f.take(CellPos{40, 40, 0}, 100000);
    const double left = f.bodies()[0].total();
    CHECK(left < 25.0);
    for (int64_t t = 0; t < 20 * 86400; ++t) {
        f.step(t);
    }
    const double grownEmpty = f.bodies()[0].total() - left;
    CHECK(grownHalf > 5.0);
    CHECK(grownEmpty < 0.5 * grownHalf);
}

TEST_CASE("Fishing: a hungry caiman eats out of the same fish people catch") {
    const auto sim = fishTestSim();
    entt::registry& reg = sim->things().registry();
    const Entity caiman = sim->things().spawn("Alligator", CellPos{17, 40, 0});
    FISH_NEED(caiman != kNoEntity);
    sim->stepMany(60);  // its first look sets it up
    Animal& animal = reg.get<Animal>(caiman);
    animal.staysUntil = sim->time().seconds + 100 * kSecondsPerDay;
    animal.food = 0.4f;
    animal.nextThink = 0;
    animal.drinkAt = sim->time().seconds;
    const double before = sim->fishing().bodies()[0].total();
    sim->stepMany(2 * kSecondsPerHour);
    CHECK(sim->fishing().bodies()[0].total() < before - 0.5);
    CHECK(reg.get<Animal>(caiman).food > 0.4f);
}

TEST_CASE("Fishing: how fast and how much, by RimWorld's numbers") {
    const auto sim = fishTestSim();
    const FishingSystem& f = sim->fishing();
    CHECK(f.yieldFor(0, 1.0) == doctest::Approx(0.30));
    CHECK(f.yieldFor(4, 1.0) == doctest::Approx(0.70));
    CHECK(f.yieldFor(5, 1.0) == doctest::Approx(0.75));
    CHECK(f.yieldFor(10, 1.0) == doctest::Approx(1.0));
    CHECK(f.speedFor(0, 1.0) == doctest::Approx(0.75));
    CHECK(f.speedFor(20, 1.0) == doctest::Approx(1.25));
    const double good = f.secondsPerFish(CellPos{40, 40, 0}, 1.0, 12 * 3600);
    CHECK(good > 10800.0 / 6.0);
    CHECK(good < 10800.0);
    CHECK(f.secondsPerFish(CellPos{40, 40, 0}, 0.5, 12 * 3600) > good);
    CHECK(f.secondsPerFish(CellPos{5, 5, 0}, 1.0, 12 * 3600) == 0.0);
}

TEST_CASE("Fishing: a ground must hold water, and colonists fish it from the bank") {
    const auto sim = fishTestSim();
    std::string error;
    CHECK(sim->fishing().addZone(CellRect{2, 2, 5, 5, 0}, error) == 0);
    CHECK_FALSE(error.empty());
    WaterOrderCommand order;
    order.action = "ground";
    order.rect = CellRect{40, 56, 16, 10, 0};
    sim->submit(order);
    const Entity pawn = fishTestWorker(*sim, CellPos{48, 68, 0});
    sim->step();
    FISH_NEED(sim->fishing().zones().size() == 1);
    CHECK_FALSE(sim->fishing().spots(sim->fishing().zones()[0]).empty());
    bool fished = false;
    int turned = 0;
    for (int i = 0; i < 60000 && fishTestLying(*sim) < 3; ++i) {
        sim->step();
        for (const Event& e : sim->events()) {
            fished = fished || (e.type == EventType::JobStarted && e.job == JobType::Fish);
        }
        turned += sim->pawnSwimming(pawn) ? 1 : 0;
    }
    CHECK(fished);
    CHECK(fishTestLying(*sim) >= 3);
    CHECK(turned == 0);
    CHECK(sim->fishing().landed() >= 3);
}

TEST_CASE("Fishing: a ground is left alone once too few fish are left") {
    const auto sim = fishTestSim();
    std::string error;
    const uint32_t id = sim->fishing().addZone(CellRect{40, 56, 16, 10, 0}, error);
    FISH_NEED(id != 0);
    CHECK(sim->fishing().wants(*sim->fishing().zone(id)));
    const double total = sim->fishing().bodies()[0].total();
    sim->fishing().take(CellPos{40, 40, 0}, static_cast<int>(total * 0.7));
    CHECK_FALSE(sim->fishing().wants(*sim->fishing().zone(id)));
    CHECK(sim->fishing().setZone(id, true, 0.0));
    CHECK(sim->fishing().wants(*sim->fishing().zone(id)));
    CHECK(sim->fishing().setZone(id, false, 0.0));
    CHECK_FALSE(sim->fishing().wants(*sim->fishing().zone(id)));
}

TEST_CASE("Fishing: a trap stands in water, fills up and is emptied") {
    const auto sim = fishTestSim();
    const DefId trapDef = sim->defs().idOf("Things", "FishTrap");
    FISH_NEED(sim->fishing().trapSpec(trapDef).valid);
    CHECK_FALSE(sim->fishing().whyNotTrap(trapDef, CellRect{5, 5, 1, 1, 0}).empty());
    CHECK(sim->fishing().whyNotTrap(trapDef, CellRect{40, 60, 1, 1, 0}).empty());
    const Entity trap = sim->things().spawn("FishTrap", CellPos{40, 60, 0});
    FISH_NEED(sim->things().registry().all_of<TrapCatch>(trap));
    for (int64_t t = 0; t < 4 * 86400; ++t) {
        sim->fishing().step(t);
    }
    const TrapCatch& in = sim->things().registry().get<TrapCatch>(trap);
    CHECK(in.held() >= 5);
    CHECK(in.held() <= 10);
    fishTestWorker(*sim, CellPos{40, 64, 0});
    for (int i = 0; i < 9000 && sim->things().registry().get<TrapCatch>(trap).held() > 0; ++i) {
        sim->step();
    }
    CHECK(sim->things().registry().get<TrapCatch>(trap).held() == 0);
    CHECK(fishTestLying(*sim) >= 5);
}

TEST_CASE("Fishing: the player casts, waits for the bite and pulls") {
    const auto sim = fishTestSim();
    const Entity pawn = fishTestWorker(*sim, CellPos{48, 62, 0});
    sim->submit(ControlPawnCommand{pawn});
    sim->step();
    WaterOrderCommand order;
    order.action = "cast";
    order.pawn = pawn;
    order.x = 48.5f;
    order.y = 57.5f;
    sim->submit(order);
    sim->step();
    FISH_NEED(sim->fishing().line(pawn) != nullptr);
    int landed = 0;
    for (int go = 0; go < 6 && landed == 0; ++go) {
        while (sim->fishing().line(pawn) != nullptr && sim->time().steps < sim->fishing().line(pawn)->biteAt + 3) {
            sim->step();
        }
        order.action = "strike";
        sim->submit(order);
        sim->step();
        landed = fishTestLying(*sim);
    }
    CHECK(landed > 0);
    order.action = "reel";
    sim->submit(order);
    sim->step();
    CHECK(sim->fishing().line(pawn) == nullptr);
}

TEST_CASE("Fishing: stocks, grounds and traps come back from a save") {
    const auto sim = fishTestSim();
    std::string error;
    FISH_NEED(sim->fishing().addZone(CellRect{40, 56, 16, 10, 0}, error) != 0);
    sim->things().spawn("FishTrap", CellPos{40, 60, 0});
    sim->fishing().take(CellPos{40, 40, 0}, 33);
    for (int i = 0; i < 200; ++i) {
        sim->step();
    }
    const SaveLoadResult loaded = loadSim(saveSim(*sim), fishTestDefs());
    INFO(loaded.error);
    FISH_NEED(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    FISH_NEED(loaded.sim->fishing().bodies().size() == 1);
    CHECK(loaded.sim->fishing().bodies()[0].total() == doctest::Approx(sim->fishing().bodies()[0].total()));
    for (int i = 0; i < 400; ++i) {
        sim->step();
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}

TEST_CASE("Fishing: a water is as deep after loading as when it was last measured, whatever the ground did since") {
    const auto sim = fishTestSim();
    sim->fishing().take(CellPos{40, 40, 0}, 60);
    // Deep water filled in: the lake is measured anew only at the next survey, also in the game saved in between.
    for (int y = 20; y < 40; ++y) {
        for (int x = 20; x < 80; ++x) {
            sim->editMap().setTerrain(CellPos{x, y, 0}, Terrain::ShallowWater);
        }
    }
    const SaveLoadResult loaded = loadSim(saveSim(*sim), fishTestDefs());
    INFO(loaded.error);
    FISH_NEED(loaded.sim != nullptr);
    FISH_NEED(sim->fishing().bodies().size() == 1 && loaded.sim->fishing().bodies().size() == 1);
    const WaterBody& was = sim->fishing().bodies()[0];
    const WaterBody& is = loaded.sim->fishing().bodies()[0];
    CHECK(was.meanDepth > 0.0f);
    CHECK(is.meanDepth == was.meanDepth);
    CHECK(is.maxDepth == was.maxDepth);
    CHECK(is.most == was.most);  // so its fish grow back at the same pace
    CHECK(is.room == was.room);
}
