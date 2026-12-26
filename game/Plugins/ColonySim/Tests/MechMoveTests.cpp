#include "ColonySim/Animals.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/MechClusters.h"
#include "ColonySim/MechMoves.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include "TestPlants.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define MMT_REQUIRE(...)                                   \
    do {                                                   \
        const bool mmtOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                \
        CHECK(mmtOk);                                      \
        if (!mmtOk) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

// The war machines' own moves and the Remnant's commanders (docs/design/mech-moves.md).
namespace {

std::shared_ptr<const DefDatabase> mmtDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        for (const std::string& e : errors) {
            MESSAGE(e);
        }
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> mmtSim(uint64_t seed, int size = 96, const char* scenario = nullptr) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = size;
    if (scenario != nullptr) {
        settings.scenario = scenario;
        settings.wildAnimals = 0;
    }
    settings.flatMap = true;
    return withoutPlants(std::make_unique<Sim>(settings, mmtDefs()));
}

Entity mmtMech(Sim& sim, const char* def, CellPos cell) {
    const Entity e = sim.clusters().makeMachine(sim.defs().idOf("Things", def), cell, 0);
    if (e != kNoEntity) {
        Fighter& f = sim.fighters().enlist(e, "raiding");
        f.advances = true;
        f.hasGoal = true;
        f.goal = CellPos{48, 48, 0};
    }
    return e;
}

Entity mmtMan(Sim& sim, CellPos cell) {
    const Entity e = sim.things().spawn("Human", cell);
    std::string error;
    sim.fighters().draft(e, true, error);
    return e;
}

// Runs a fight and counts each clip a machine started.
std::map<std::string, int> mmtFight(Sim& sim, Entity mech, int steps) {
    std::map<std::string, int> seen;
    int serial = 0;
    for (int i = 0; i < steps; ++i) {
        sim.step();
        entt::registry& reg = sim.things().registry();
        if (!reg.valid(mech)) {
            break;
        }
        const MechMove* m = reg.try_get<MechMove>(mech);
        if (m != nullptr && m->serial != serial) {
            serial = m->serial;
            Snapshot shot;
            sim.writeSnapshot(shot);
            if (const ThingView* v = shot.find(mech)) {
                ++seen[v->mechMove];
            }
        }
    }
    return seen;
}

}  // namespace

TEST_CASE("mech moves: the six new machines are there, with their guns, and only the searer and gazer join ordinary raids") {
    const DefDatabase& defs = *mmtDefs();
    for (const char* name : {"Mech_Searer", "Mech_Gazer", "Mech_Furnace", "Mech_Matriarch", "Mech_Spiker", "Mech_Regent"}) {
        const DefId id = defs.idOf("Things", name);
        INFO(std::string(name));
        MMT_REQUIRE(id.valid());
        CHECK(defs.get(id).flag("race.mechanical"));
        CHECK(defs.idOf("Things", defs.get(id).text("race.weapon")).valid());
    }
    for (const char* name : {"Mech_Furnace", "Mech_Matriarch", "Mech_Spiker", "Mech_Regent"}) {
        CHECK(defs.get(defs.idOf("Things", name)).flag("race.neverRaids"));
    }
    CHECK_FALSE(defs.get(defs.idOf("Things", "Mech_Searer")).flag("race.neverRaids"));
}

TEST_CASE("mech moves: a juggernaut among people slams, sweeps or throws them") {
    std::map<std::string, int> all;
    int knocked = 0;
    for (uint64_t seed = 1; seed <= 4; ++seed) {
        auto sim = mmtSim(seed);
        const Entity mech = mmtMech(*sim, "Mech_Juggernaut", CellPos{40, 40, 0});
        MMT_REQUIRE(mech != kNoEntity);
        for (int i = 0; i < 4; ++i) {
            mmtMan(*sim, CellPos{43, 38 + i, 0});
        }
        int serial = 0;
        for (int i = 0; i < 1200; ++i) {
            sim->step();
            entt::registry& reg = sim->things().registry();
            knocked += static_cast<int>(reg.view<KnockedDown>().size()) > 0 ? 1 : 0;
            const MechMove* m = reg.valid(mech) ? reg.try_get<MechMove>(mech) : nullptr;
            if (m != nullptr && m->serial != serial) {
                serial = m->serial;
                Snapshot shot;
                sim->writeSnapshot(shot);
                ++all[shot.find(mech)->mechMove];
            }
        }
    }
    int total = 0;
    for (const auto& [clip, n] : all) {
        MESSAGE(clip << " " << n);
        total += n;
    }
    CHECK(total >= 4);
    CHECK(all.size() >= 2);
    CHECK(knocked > 0);
}

TEST_CASE("mech moves: every machine with moves uses one of them in a fight") {
    // Whom each fights: somebody close with bare hands, or (a dodger) somebody aiming at it.
    for (const char* name : {"Mech_Scyther", "Mech_Lancer", "Mech_Legionary", "Mech_Pikeman", "Mech_Centipede", "Mech_Termite", "Mech_Tunneler", "Mech_Centurion",
                             "Mech_Disruptor", "Mech_Scorcher"}) {
        int total = 0;
        for (uint64_t seed = 1; seed <= 4 && total == 0; ++seed) {
            auto sim = mmtSim(seed);
            const Entity mech = mmtMech(*sim, name, CellPos{40, 40, 0});
            MMT_REQUIRE(mech != kNoEntity);
            for (int i = 0; i < 4; ++i) {
                mmtMan(*sim, CellPos{38 + i, i % 2 == 0 ? 42 : 38, 0});
            }
            for (const auto& [clip, n] : mmtFight(*sim, mech, 1200)) {
                total += n;
                INFO(clip);
                CHECK_FALSE(clip.empty());
            }
        }
        MESSAGE(std::string(name) << " " << total);
        CHECK(total > 0);
    }
}

TEST_CASE("mech moves: the furnace's cannon hits the spot it aimed at, not who walked off it") {
    auto sim = mmtSim(3);
    const Entity mech = mmtMech(*sim, "Mech_Furnace", CellPos{30, 48, 0});
    MMT_REQUIRE(mech != kNoEntity);
    const Entity man = mmtMan(*sim, CellPos{43, 48, 0});
    entt::registry& reg = sim->things().registry();
    bool fired = false;
    bool aimed = false;
    float ax = 0.0f;
    float blastX = 0.0f;
    for (int i = 0; i < 1500 && !fired; ++i) {
        sim->step();
        if (!reg.valid(man)) {
            break;
        }
        const MechMove* m = reg.try_get<MechMove>(mech);
        if (m != nullptr && m->move == 1 && !aimed) {
            aimed = true;
            ax = m->aimX;
            // He walks away while it charges.
            Position& p = reg.get<Position>(man);
            p.x = 43.5f;
            p.y = 70.5f;
        }
        for (const Event& e : sim->events()) {
            if (e.type == EventType::Explosion && e.amount > 4.0f) {
                fired = true;
                blastX = e.x;
            }
        }
    }
    CHECK(aimed);
    MMT_REQUIRE(fired);
    CHECK(blastX == doctest::Approx(ax).epsilon(0.05));
    const Health* h = reg.try_get<Health>(man);
    CHECK((h != nullptr && !h->dead));
}

TEST_CASE("mech moves: a matriarch lets out spikers three at a time, and they fall apart in the end") {
    auto sim = mmtSim(5);
    const Entity mother = mmtMech(*sim, "Mech_Matriarch", CellPos{30, 48, 0});
    MMT_REQUIRE(mother != kNoEntity);
    mmtMan(*sim, CellPos{60, 48, 0});
    entt::registry& reg = sim->things().registry();
    const DefId spiker = sim->defs().idOf("Things", "Mech_Spiker");
    const auto count = [&] {
        int n = 0;
        for (const auto [e, t, h] : reg.view<const Thing, const Health>().each()) {
            n += t.def == spiker && !h.dead ? 1 : 0;
        }
        return n;
    };
    int most = 0;
    for (int i = 0; i < 1500; ++i) {
        sim->step();
        most = std::max(most, count());
    }
    CHECK(most >= 3);
    // One left alone lives 250 real seconds.
    auto quiet = mmtSim(6);
    const Entity one = mmtMech(*quiet, "Mech_Spiker", CellPos{20, 20, 0});
    for (int i = 0; i < 7600; ++i) {
        quiet->step();
    }
    const entt::registry& q = quiet->things().registry();
    CHECK((!q.valid(one) || q.get<Health>(one).dead));
}

TEST_CASE("mech moves: a regent stands dead machines up again, and its death stops the rest") {
    auto sim = mmtSim(7);
    const Entity regent = mmtMech(*sim, "Mech_Regent", CellPos{30, 48, 0});
    const Entity trooper = mmtMech(*sim, "Mech_Militor", CellPos{33, 48, 0});
    const Entity reaper = mmtMech(*sim, "Mech_Scyther", CellPos{20, 60, 0});
    MMT_REQUIRE(regent != kNoEntity && trooper != kNoEntity && reaper != kNoEntity);
    mmtMan(*sim, CellPos{70, 48, 0});
    sim->step();
    sim->health().kill(trooper, DeathCause::VitalPartLost);
    entt::registry& reg = sim->things().registry();
    const DefId militor = sim->defs().idOf("Things", "Mech_Militor");
    bool up = false;
    for (int i = 0; i < 900 && !up; ++i) {
        sim->step();
        for (const auto [e, t, h] : reg.view<const Thing, const Health>().each()) {
            up = up || (t.def == militor && !h.dead);
        }
    }
    CHECK(up);
    MMT_REQUIRE(reg.valid(regent) && !reg.get<Health>(regent).dead && reg.valid(reaper));
    sim->health().kill(regent, DeathCause::VitalPartLost);
    sim->step();
    sim->step();
    CHECK(reg.all_of<Stunned>(reaper));
}

TEST_CASE("mech moves: a commander called down comes with its wave, gives up its chip, and the save keeps it all") {
    auto sim = mmtSim(9, 192, "Crashlanded");
    sim->stepMany(30);
    std::string error;
    CHECK_FALSE(sim->clusters().callBoss("Mech_Furnace", true, error));  // nobody here has a binder link
    CHECK_FALSE(error.empty());
    sim->submit(StartThreatCommand{"Boss:Mech_Furnace", 0.0f, -1});
    sim->step();
    for (const Event& e : sim->events()) {
        if (e.type == EventType::CommandFailed) {
            MESSAGE(e.message);
        }
    }
    CHECK(sim->clusters().falls().size() == 4);  // the furnace and three troopers
    entt::registry& reg = sim->things().registry();
    const DefId furnace = sim->defs().idOf("Things", "Mech_Furnace");
    Entity boss = kNoEntity;
    for (int i = 0; i < 700 && boss == kNoEntity; ++i) {
        sim->step();
        for (const auto [e, t, h] : reg.view<const Thing, const Health>().each()) {
            boss = t.def == furnace ? e : boss;
        }
    }
    MMT_REQUIRE(boss != kNoEntity);
    SaveLoadResult loaded = loadSim(saveSim(*sim), mmtDefs());
    INFO(loaded.error);
    std::unique_ptr<Sim> back = std::move(loaded.sim);
    MMT_REQUIRE(back != nullptr);
    CHECK(back->stateHash() == sim->stateHash());
    for (int i = 0; i < 200; ++i) {
        sim->step();
        back->step();
    }
    CHECK(back->stateHash() == sim->stateHash());
    MMT_REQUIRE(reg.valid(boss));
    sim->health().kill(boss, DeathCause::VitalPartLost);
    sim->step();
    sim->step();
    const DefId chip = sim->defs().idOf("Things", "SignalChip");
    int chips = 0;
    for (const auto [e, t] : reg.view<const Thing>().each()) {
        chips += t.def == chip ? 1 : 0;
    }
    CHECK(chips == 1);
}
