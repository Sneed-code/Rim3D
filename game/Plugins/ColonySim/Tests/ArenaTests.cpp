// The city's arena (docs/design/arena.md).
#include "ColonySim/Arena.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace colony;

#define ARENA_NEED(...)                                     \
    do {                                                    \
        const bool arenaOk = static_cast<bool>(__VA_ARGS__); \
        CHECK(arenaOk);                                     \
        if (!arenaOk) {                                     \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> arenaDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

ArenaSpots arenaSpots() {
    ArenaSpots s;
    s.centre = CellPos{32, 32, 0};
    s.waiting = {CellPos{25, 35, 0}, CellPos{39, 29, 0}, CellPos{25, 33, 0}, CellPos{39, 31, 0}};
    return s;
}

// A flat map with a small town of the Concord and the pit beside it.
std::unique_ptr<Sim> arenaSim(uint64_t seed) {
    auto sim = std::make_unique<Sim>(SimSettings{seed, 64, 0, 0, true}, arenaDefs());
    uint32_t town = 0;
    std::string error;
    CHECK(sim->trade().startSettlement("Concord", CellPos{10, 10, 0}, 4, 3, town, error));
    CHECK(error == "");
    sim->arena().setSpots(arenaSpots());
    sim->step();
    return sim;
}

}  // namespace

TEST_CASE("the arena opens with four fighters who wait at the wall, and the first two are named with odds") {
    auto sim = arenaSim(5);
    const ArenaState& s = sim->arena().state();
    ARENA_NEED(s.visit != 0);
    CHECK(s.stable.size() == 4);
    Snapshot shot;
    sim->writeSnapshot(shot);
    ARENA_NEED(shot.arena.open);
    for (const ArenaFighterView& f : shot.arena.fighters) {
        CHECK(!f.name.empty());
        CHECK(!f.called.empty());
        CHECK(!f.fromLabel.empty());
        CHECK(f.life == doctest::Approx(1.0f));
        CHECK(f.odds > 1.0f);
    }
    CHECK(shot.arena.secondsLeft > 0);
    // What the two pay together leaves the office its share.
    CHECK(1.0f / shot.arena.fighters[0].odds + 1.0f / shot.arena.fighters[1].odds == doctest::Approx(1.0f / (1.0f - sim->arena().rules().houseShare)).epsilon(0.02));
}

TEST_CASE("bouts run on by themselves: blows are counted, someone wins, nobody dies of it, all are patched up") {
    int bouts = 0;
    int points = 0;
    int deaths = 0;
    bool oddsMoved = false;
    std::string ends;
    for (const uint64_t seed : {5u, 6u}) {
        auto sim = arenaSim(seed);
        ArenaPhase last = ArenaPhase::Rest;
        const float goodwill = sim->trade().goodwill("Concord");
        Snapshot shot;
        for (int i = 0; i < 60000 && bouts < (seed == 5 ? 3 : 6); ++i) {
            sim->step();
            const ArenaState& s = sim->arena().state();
            if (s.phase == ArenaPhase::Round && i % 300 == 0) {
                sim->writeSnapshot(shot);
                oddsMoved = oddsMoved || std::abs(shot.arena.fighters[0].odds - shot.arena.fighters[1].odds) > 0.3f;
            }
            if (s.phase != last) {
                last = s.phase;
                if (s.phase == ArenaPhase::Result) {
                    ++bouts;
                    points += s.points[0] + s.points[1];
                    ends += s.how + " " + std::to_string(s.points[0]) + ":" + std::to_string(s.points[1]) + " round " + std::to_string(s.round) + "; ";
                    for (const ArenaFighter& f : s.stable) {
                        const Health* h = sim->things().registry().valid(f.pawn) ? sim->things().registry().try_get<Health>(f.pawn) : nullptr;
                        deaths += h == nullptr || h->dead ? 1 : 0;
                    }
                } else if (s.phase == ArenaPhase::Walk) {
                    for (const ArenaFighter& f : s.stable) {
                        CHECK(sim->things().registry().get<Health>(f.pawn).bloodLoss == doctest::Approx(0.0f));
                        CHECK(!sim->health().incapacitated(f.pawn));
                    }
                }
            }
        }
        CHECK(sim->trade().goodwill("Concord") == doctest::Approx(goodwill));
    }
    MESSAGE(ends);
    CHECK(bouts == 6);
    CHECK(points > 12);
    CHECK(deaths == 0);
    CHECK(oddsMoved);
}

TEST_CASE("a blow in the pit is pulled before it kills, a blow from anyone else is not") {
    auto sim = arenaSim(5);
    for (int i = 0; i < 9000 && sim->arena().state().phase != ArenaPhase::Round; ++i) {
        sim->step();
    }
    const ArenaState& s = sim->arena().state();
    ARENA_NEED(s.phase == ArenaPhase::Round);
    const Entity red = s.stable[static_cast<size_t>(s.red)].pawn;
    const Entity blue = s.stable[static_cast<size_t>(s.blue)].pawn;
    CHECK(sim->arena().bout(red, blue));
    CHECK(sim->arena().bout(blue, red));
    for (const ArenaFighter& f : s.stable) {
        CHECK(sim->arena().bout(red, f.pawn) == (f.pawn == blue));
    }
    const DefId club = arenaDefs()->find("DamageTypes", "Blunt")->id();
    const int head = sim->combat().hitboxPart(red, "head");
    ARENA_NEED(head >= 0);
    HealthSystem& health = sim->health();
    health.pullBlows(true);
    for (int i = 0; i < 5; ++i) {
        health.applyHit(red, club, 500.0f, head);
    }
    health.pullBlows(false);
    CHECK(!sim->things().registry().get<Health>(red).dead);
    CHECK(health.incapacitated(red));
    health.applyHit(blue, club, 500.0f, sim->combat().hitboxPart(blue, "head"));
    CHECK(sim->things().registry().get<Health>(blue).dead);
}

TEST_CASE("a bout goes on after saving and loading in the middle of a round") {
    auto sim = arenaSim(8);
    for (int i = 0; i < 9000 && !(sim->arena().state().phase == ArenaPhase::Round && sim->arena().state().points[0] + sim->arena().state().points[1] > 0); ++i) {
        sim->step();
    }
    ARENA_NEED(sim->arena().state().phase == ArenaPhase::Round);
    SaveLoadResult result = loadSim(saveSim(*sim), arenaDefs());
    CHECK(result.error == "");
    std::unique_ptr<Sim> loaded = std::move(result.sim);
    ARENA_NEED(loaded != nullptr);
    CHECK(loaded->stateHash() == sim->stateHash());
    loaded->arena().setSpots(arenaSpots());
    for (int i = 0; i < 1500; ++i) {
        sim->step();
        loaded->step();
    }
    CHECK(loaded->stateHash() == sim->stateHash());
    CHECK(loaded->arena().state().points[0] == sim->arena().state().points[0]);
}

TEST_CASE("without a pit there is no arena") {
    Sim sim(SimSettings{3, 64, 0, 0, true}, arenaDefs());
    for (int i = 0; i < 10; ++i) {
        sim.step();
    }
    CHECK(sim.arena().state().visit == 0);
    Snapshot shot;
    sim.writeSnapshot(shot);
    CHECK(!shot.arena.open);
}
