#include "ColonySim/Battlefield.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace colony;

// Big battles (docs/design/big-battles.md): the Debug battle with many more fighters than the rules ask for.
namespace {

std::shared_ptr<const DefDatabase> bigBattleDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        for (const std::string& e : errors) {
            MESSAGE(e);
        }
        return db;
    }();
    return defs;
}

struct BigBattle {
    std::unique_ptr<Sim> sim;
    BattlefieldCounts counts;
    std::vector<Entity> sides[2];
};

// `perSide` fighters a side; the first side is the player's, sent at the other in one attack-move.
BigBattle bigBattle(uint64_t seed, int perSide) {
    BigBattle b;
    SimSettings settings;
    settings.seed = seed;
    settings.flatMap = true;
    settings.scenario = kBattlefieldScenario;
    settings.mapSize = battlefieldMapSize(*bigBattleDefs());
    b.sim = std::make_unique<Sim>(settings, bigBattleDefs());
    const std::string error = setUpBattlefield(*b.sim, seed, b.counts, perSide);
    CHECK_MESSAGE(error.empty(), error);
    for (const Squad& s : b.sim->raids().state().squads) {
        for (int side = 0; side < 2; ++side) {
            if (s.id == b.counts.squads[side]) {
                b.sides[side] = s.members;
            }
        }
    }
    for (const Entity e : b.sides[0]) {
        b.sim->submit(SetFactionCommand{e, kPlayerFaction});
    }
    SquadCommand on;
    on.action = SquadAction::Enable;
    b.sim->submit(on);
    SquadCommand go;
    go.pawns = b.sides[0];
    go.cell = b.counts.centre[1];
    b.sim->submit(go);
    return b;
}

}  // namespace

TEST_CASE("Big battles: the battlefield takes as many a side as asked, and the rules' own number without") {
    const BigBattle big = bigBattle(5, 100);
    CHECK(big.counts.fighters[0] == 100);
    CHECK(big.counts.fighters[1] == 100);
    const BigBattle small = bigBattle(5, 30);
    CHECK(small.counts.fighters[0] == 30);
    CHECK(big.counts.sandbags > small.counts.sandbags);
    const BigBattle usual = bigBattle(5, 0);
    CHECK(usual.counts.fighters[0] == static_cast<int>(bigBattleDefs()->find("Rules", "BattlefieldRules")->integer("perSide", 0)));
}

TEST_CASE("Big battles: an army under one order spreads its thinking over the steps, sets off as one and plays as a team") {
    BigBattle b = bigBattle(6, 100);
    std::map<Entity, std::pair<float, float>> from;
    const entt::registry& reg = b.sim->things().registry();
    b.sim->stepMany(2);
    for (const Entity e : b.sides[0]) {
        const Position& p = reg.get<Position>(e);
        from[e] = {p.x, p.y};
    }
    uint64_t most = 0;
    int longestDue = 0;
    std::map<Entity, int> due;
    int roles[5] = {};
    for (int i = 0; i < 600; ++i) {
        const uint64_t before = b.sim->fighters().plans();
        b.sim->step();
        most = std::max(most, b.sim->fighters().plans() - before);
        for (const auto [e, f] : reg.view<const Fighter>().each()) {
            // Overdue: its plan's step has passed and it still hasn't planned (one waiting for its path does so on purpose).
            const bool late = f.nextPlan < b.sim->time().steps - 1 && f.walk != 1 && b.sim->time().steps >= f.dodgeUntil &&
                              !b.sim->health().incapacitated(e) && !reg.any_of<KnockedDown>(e);
            due[e] = late ? due[e] + 1 : 0;
            longestDue = std::max(longestDue, due[e]);
            if (b.sim->fighters().factionOf(e) == kPlayerFaction) {
                ++roles[static_cast<int>(f.role)];
            }
        }
        if (i == 240) {
            int moved = 0;
            for (const Entity e : b.sides[0]) {
                const Position& p = reg.get<Position>(e);
                const float dx = p.x - from[e].first;
                const float dy = p.y - from[e].second;
                moved += dx * dx + dy * dy > 4.0f || b.sim->health().incapacitated(e) ? 1 : 0;
            }
            CHECK(moved >= 90);  // before, fighters asked for a new path over and over and stood where they were
        }
    }
    // The spread's own cap, and a few that must think at once (a blow coming at them).
    CHECK(most <= static_cast<uint64_t>(b.sim->fighters().rules().plansAtOnce) + 8);
    CHECK(longestDue <= 60);
    // Squad members on the attack suppress, flank and push like any fighter.
    CHECK(roles[static_cast<int>(TeamRole::Suppress)] > 0);
    CHECK(roles[static_cast<int>(TeamRole::Flank)] > 0);
    CHECK(roles[static_cast<int>(TeamRole::Push)] > 0);
}

TEST_CASE("Big battles: the same seed and order fight the same battle, also from a save in the middle") {
    BigBattle a = bigBattle(7, 60);
    BigBattle b = bigBattle(7, 60);
    a.sim->stepMany(300);
    b.sim->stepMany(300);
    CHECK(a.sim->stateHash() == b.sim->stateHash());
    SaveLoadResult loaded = loadSim(saveSim(*a.sim), bigBattleDefs());
    CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
    if (loaded.sim == nullptr) {
        return;
    }
    a.sim->stepMany(200);
    loaded.sim->stepMany(200);
    CHECK(a.sim->stateHash() == loaded.sim->stateHash());
}

TEST_CASE("Big battles: a cell's cover heights read at once say the same as asking for each direction") {
    BigBattle b = bigBattle(8, 30);
    Cover& cover = b.sim->cover();
    int covered = 0;
    for (int y = 40; y < 120; ++y) {
        for (int x = 40; x < 120; ++x) {
            const CellPos c{x, y, 0};
            const uint8_t* around = cover.around(c);
            CHECK(around != nullptr);
            for (int d = 0; around != nullptr && d < kDir8Count; ++d) {
                covered += around[d] > 0 ? 1 : 0;
                if (static_cast<float>(around[d]) * 0.1f != cover.coverHeight(c, static_cast<Dir8>(d))) {
                    FAIL_CHECK("different at " << x << "," << y);
                }
            }
        }
    }
    CHECK(covered > 0);
    CHECK(cover.around(CellPos{-1, 0, 0}) == nullptr);
}

TEST_CASE("Big battles: a long queue of paths gets more work a step, up to a limit") {
    BigBattle b = bigBattle(9, 30);
    Pathfinder& finder = b.sim->pathfinder();
    CHECK(finder.queued() == 0);
    CHECK(finder.crowdBudget(100) == 100);
    for (int i = 0; i < 200; ++i) {
        finder.request(CellPos{40, 60, 0}, CellPos{110, 90, 0});
        if (i == 14) {
            CHECK(finder.crowdBudget(100) == 100);
        }
    }
    CHECK(finder.crowdBudget(100) == 100 * static_cast<int>(Pathfinder::kCrowdMost));
}
