// How fighters reload (docs/design/reloading.md): behind their cover and not all at once, topped up when nobody is about,
// and with shells loaded one at a time back in the fight before the tube is full.

#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include <doctest.h>

#include "ColonySim/Battlefield.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> reloadTestDefs() {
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

std::unique_ptr<Sim> reloadTestSim() {
    SimSettings settings;
    settings.seed = 5;
    settings.mapSize = 96;
    settings.flatMap = true;
    return std::make_unique<Sim>(settings, reloadTestDefs());
}

Entity reloadTestPawn(Sim& sim, int x, int y, const char* gun, int rounds) {
    const Entity pawn = sim.things().spawn("Human", CellPos{x, y, 0});
    const Entity item = sim.things().make(sim.defs().idOf("Things", gun));
    sim.combat().equip(pawn, item);
    sim.things().registry().emplace_or_replace<Magazine>(item, Magazine{rounds});
    return pawn;
}

}  // namespace

TEST_CASE("Fighters reload: with nobody about, a drafted fighter fills its magazine up") {
    auto sim = reloadTestSim();
    const Entity pawn = reloadTestPawn(*sim, 40, 40, "Gun_AssaultRifle", 22);
    sim->submit(DraftCommand{pawn, true});
    sim->stepMany(200);
    CHECK(sim->combat().roundsLeft(pawn) == 30);
    CHECK_FALSE(sim->combat().reloading(pawn));
}

TEST_CASE("Fighters reload: shells go in one by one until there are enough to shoot at an enemy in sight") {
    auto sim = reloadTestSim();
    const Entity pawn = reloadTestPawn(*sim, 40, 40, "Gun_PumpShotgun", 1);
    const Entity enemy = reloadTestPawn(*sim, 40, 48, "Gun_Revolver", 6);
    sim->submit(DraftCommand{pawn, true});
    sim->submit(SetFactionCommand{enemy, 2});
    bool ranDry = false;
    int at = -1;  // rounds in it at the first shot after it ran dry
    for (int i = 0; i < 1500 && at < 0; ++i) {
        for (const Entity e : {pawn, enemy}) {
            sim->things().registry().replace<Health>(e, Health{});
            sim->health().refresh(e);
        }
        const int before = sim->combat().roundsLeft(pawn);
        ranDry = ranDry || before == 0;
        sim->step();
        for (const Event& e : sim->events()) {
            at = ranDry && at < 0 && e.type == EventType::ShotFired && e.thing == pawn ? before : at;
        }
    }
    MESSAGE("back in the fight with " << at << " of 6 shells");
    CHECK(at >= 3);
    CHECK(at < 6);
}

TEST_CASE("Fighters reload: in a battle they do it behind their cover, and friends side by side not all at once") {
    // Three battles: one alone gives four or five early reloads, and any change to a fight tips it.
    int early = 0;
    int ranDry = 0;
    int crouched = 0;
    int together = 0;
    for (const uint64_t seed : {uint64_t{42}, uint64_t{43}, uint64_t{44}}) {
        SimSettings settings;
        settings.seed = seed;
        settings.flatMap = true;
        settings.scenario = kBattlefieldScenario;
        settings.mapSize = battlefieldMapSize(*reloadTestDefs());
        Sim sim(settings, reloadTestDefs());
        BattlefieldCounts counts;
        const std::string error = setUpBattlefield(sim, settings.seed, counts, 14);
        CHECK(error == "");
        if (!error.empty()) {
            return;
        }
        const float radius = sim.fighters().rules().reloadCoverRadius;
        const float dry = sim.fighters().rules().reloadDry;
        const entt::registry& reg = sim.things().registry();
        std::vector<Entity> busy;  // reloading before this step
        for (int i = 0; i < 3000; ++i) {
            busy.clear();
            for (const Entity e : reg.view<const Fighter>()) {
                if (sim.combat().reloading(e) && !sim.health().incapacitated(e)) {
                    busy.push_back(e);
                }
            }
            sim.step();
            for (const Event& e : sim.events()) {
                if (e.type != EventType::PawnAction || e.action != PawnAction::Reload || !reg.valid(e.thing) || !reg.all_of<Fighter, Faction>(e.thing)) {
                    continue;
                }
                const float share = static_cast<float>(sim.combat().roundsLeft(e.thing)) / static_cast<float>(std::max(1, sim.combat().magazineSize(e.thing)));
                if (share <= 0.0f) {
                    ++ranDry;
                    continue;
                }
                if (reg.get<Fighter>(e.thing).known.empty()) {
                    continue;  // nobody left to hide from: it tops up where it stands
                }
                ++early;
                crouched += reg.get<Posture>(e.thing).stance == Stance::Crouching ? 1 : 0;
                if (share < dry) {
                    continue;
                }
                const Position& at = reg.get<Position>(e.thing);
                together += std::any_of(busy.begin(), busy.end(), [&](Entity other) {
                    const Position& p = reg.get<Position>(other);
                    return other != e.thing && reg.get<Faction>(other).id == reg.get<Faction>(e.thing).id &&
                           std::hypot(p.x - at.x, p.y - at.y) < radius - 0.5f;
                }) ? 1 : 0;
            }
        }
    }
    MESSAGE(early << " reloads with rounds left (" << crouched << " crouched, " << together << " beside a friend at it), " << ranDry << " run dry");
    CHECK(early >= 9);
    CHECK(ranDry >= 3);
    CHECK(crouched * 10 >= early * 9);
    CHECK(together * 10 <= early);
}
