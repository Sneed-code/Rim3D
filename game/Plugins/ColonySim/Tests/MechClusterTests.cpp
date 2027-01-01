#include "ColonySim/Artillery.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Disasters.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/MechClusters.h"
#include "ColonySim/MechWarfare.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Monsters.h"
#include "ColonySim/SkyFallPath.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Weather.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony;

// These tests check docs/design/mech-clusters.md.

#define CLUSTER_REQUIRE(...)                                   \
    do {                                                       \
        const bool clusterOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(clusterOk, #__VA_ARGS__);                \
        if (!clusterOk) {                                      \
            return;                                            \
        }                                                      \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> clusterDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> clusterSim(uint64_t seed = 5, int size = 192) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = size;
    settings.flatMap = true;
    settings.scenario = "Crashlanded";
    settings.wildAnimals = 0;
    auto sim = std::make_unique<Sim>(settings, clusterDefs());
    sim->stepMany(30);
    return sim;
}

struct ClusterSeen {
    std::map<EventType, int> events;
    std::vector<std::string> letters;
};

void clusterRun(Sim& sim, int steps, ClusterSeen* seen = nullptr) {
    for (int i = 0; i < steps; ++i) {
        sim.step();
        for (const Event& e : sim.events()) {
            if (seen != nullptr) {
                ++seen->events[e.type];
                if (e.type == EventType::Letter) {
                    seen->letters.push_back(e.message);
                }
            }
        }
    }
}

// Every piece down and asleep.
bool clusterDown(Sim& sim, ClusterSeen* seen = nullptr) {
    for (int i = 0; i < 4000 && !sim.clusters().falls().empty(); ++i) {
        clusterRun(sim, 1, seen);
    }
    clusterRun(sim, 1, seen);
    return sim.clusters().falls().empty();
}

std::vector<Entity> clusterPieces(const Sim& sim, ClusterRole role) {
    std::vector<Entity> out;
    for (const auto [e, part] : sim.things().registry().view<const ClusterPart>().each()) {
        if (part.role == role && sim.things().spawned(e)) {
            out.push_back(e);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

// One piece on its own, part of cluster `id`, made as the system makes them but at once.
Entity clusterPut(Sim& sim, const char* def, CellPos cell, uint32_t id) {
    const Entity e = sim.things().spawn(def, cell);
    if (e != kNoEntity) {
        const Def& d = sim.defs().get(sim.things().registry().get<Thing>(e).def);
        ClusterPart part;
        part.cluster = id;
        part.role = d.text("warCluster.role") == "causer" ? ClusterRole::Causer : ClusterRole::Shield;
        part.home = cell;
        part.lastHp = sim.things().registry().get<HitPoints>(e).current;
        sim.things().registry().emplace_or_replace<ClusterPart>(e, part);
        sim.things().registry().emplace_or_replace<Unowned>(e);
    }
    return e;
}

CellRect clusterItemRect(const DefDatabase& defs, const ClusterItem& item) {
    const Def& def = defs.get(item.def);
    return item.role == ClusterRole::None ? CellRect{item.x, item.y, 1, 1, 0}
                                          : footprintRect(CellPos{item.x, item.y, 0}, static_cast<int>(def.number("size.0", 1.0)),
                                                          static_cast<int>(def.number("size.1", 1.0)), item.rot);
}

}  // namespace

TEST_CASE("Clusters: the plan is the same for the same seed, nothing overlaps, and more points bring more") {
    const DefDatabase& defs = *clusterDefs();
    std::map<ClusterRole, int> roles;
    std::set<std::string> kinds;
    float small = 0.0f;
    float large = 0.0f;
    for (uint64_t seed = 0; seed < 200; ++seed) {
        for (const float points : {400.0f, 1500.0f, 5000.0f}) {
            Rng a(seed);
            Rng b(seed);
            const ClusterPlan plan = planCluster(defs, points, a);
            const ClusterPlan again = planCluster(defs, points, b);
            CLUSTER_REQUIRE(plan.items.size() == again.items.size());
            int turrets = 0;
            int machines = 0;
            int triggers = 0;
            std::set<std::pair<int, int>> cells;
            bool clash = false;
            for (size_t i = 0; i < plan.items.size(); ++i) {
                const ClusterItem& item = plan.items[i];
                CHECK(item.x == again.items[i].x);
                CHECK(item.def == again.items[i].def);
                turrets += item.role == ClusterRole::Turret ? 1 : 0;
                machines += item.role == ClusterRole::None ? 1 : 0;
                triggers += item.role == ClusterRole::Proximity || item.role == ClusterRole::Countdown ? 1 : 0;
                ++roles[item.role];
                kinds.insert(defs.get(item.def).defName());
                const CellRect r = clusterItemRect(defs, item);
                for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
                    for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                        clash = !cells.insert({x, y}).second || clash;
                    }
                }
            }
            CHECK_FALSE(clash);
            CHECK(turrets >= 1);
            CHECK(machines >= 1);
            CHECK(triggers == 1);
            CHECK(plan.mechPoints <= points * 0.56f + 1.0f);
            CHECK(plan.radius <= 45);
            (points < 500.0f ? small : points > 4000.0f ? large : small) += points < 500.0f || points > 4000.0f ? plan.mechPoints + plan.buildingPoints : 0.0f;
        }
    }
    CHECK(large > small * 4.0f);
    for (int role = 0; role <= static_cast<int>(ClusterRole::Cover); ++role) {
        CAPTURE(role);
        CHECK(roles[static_cast<ClusterRole>(role)] > 0);  // every kind of piece turns up
    }
    for (const char* causer : {"SunBlocker", "SmokeSpewer", "WeatherController", "PsychicDroner", "EMIDynamo", "ToxicSpewer", "ResonanceSuppressor",
                               "ClimateAdjuster", "Defoliator"}) {
        CAPTURE(causer);
        CHECK(kinds.count(causer) == 1);
    }
}

TEST_CASE("Clusters: it falls piece by piece, sleeps, and the colony goes on with its day") {
    auto sim = clusterSim();
    sim->submit(StartThreatCommand{"RemnantCluster", 1200.0f, -1});
    ClusterSeen seen;
    clusterRun(*sim, 1, &seen);
    CHECK(seen.events[EventType::CommandFailed] == 0);
    CLUSTER_REQUIRE(sim->clusters().clusters().size() == 1);
    const size_t coming = sim->clusters().falls().size();
    CHECK(coming >= 5);
    Snapshot shot;
    sim->writeSnapshot(shot);
    CHECK(shot.skyFalls.size() == coming);
    CHECK(sim->clusters().clusters()[0].phase == ClusterPhase::Falling);
    CLUSTER_REQUIRE(clusterDown(*sim, &seen));
    CHECK(seen.events[EventType::SkyFallLanded] == static_cast<int>(coming));
    clusterRun(*sim, 600, &seen);
    CLUSTER_REQUIRE(sim->clusters().clusters().size() == 1);
    CHECK(sim->clusters().clusters()[0].phase == ClusterPhase::Asleep);
    // Asleep: no machine fights or walks, nobody is alarmed, and the turrets hold their fire.
    const std::vector<Entity> machines = clusterPieces(*sim, ClusterRole::None);
    CLUSTER_REQUIRE(!machines.empty());
    for (const Entity m : machines) {
        CHECK_FALSE(sim->things().registry().all_of<Fighter>(m));
        CHECK(clusterAsleep(sim->things().registry(), m));
    }
    CHECK_FALSE(sim->raids().state().alarm);
    CHECK_FALSE(clusterPieces(*sim, ClusterRole::Turret).empty());
    CHECK_FALSE(sim->homeFought());  // other events go on coming
    CHECK(sim->clusters().unsafe(sim->clusters().clusters()[0].centre));
    sim->writeSnapshot(shot);
    CHECK(shot.clusters.size() == 1);
    for (const ThingView& v : shot.things) {
        if (v.id == machines[0]) {
            CHECK(v.clusterAsleep);
            CHECK_FALSE(v.clusterNote.empty());
        }
    }
}

TEST_CASE("Clusters: hurting any part wakes all of it, its machines keep to their post, and wrecking a building brings them") {
    auto sim = clusterSim(7);
    std::string error;
    CLUSTER_REQUIRE(sim->clusters().drop(2000.0f, error));
    ClusterSeen seen;
    CLUSTER_REQUIRE(clusterDown(*sim, &seen));
    const std::vector<Entity> turrets = clusterPieces(*sim, ClusterRole::Turret);
    CLUSTER_REQUIRE(!turrets.empty());
    CHECK(sim->things().registry().get<Rigged>(turrets[0]).source == kNoEntity);
    sim->combat().damageBuilding(turrets[0], 1);
    clusterRun(*sim, 60, &seen);
    CLUSTER_REQUIRE(sim->clusters().clusters().size() == 1);
    CHECK(sim->clusters().clusters()[0].phase == ClusterPhase::Awake);
    CHECK(seen.events[EventType::ClusterWoke] == 1);
    CHECK(sim->things().registry().get<Rigged>(turrets[0]).source == turrets[0]);
    const CellPos centre = sim->clusters().clusters()[0].centre;
    for (const Entity m : clusterPieces(*sim, ClusterRole::None)) {
        CHECK(sim->things().registry().all_of<Fighter>(m));
    }
    clusterRun(*sim, 1800, &seen);
    for (const Entity m : clusterPieces(*sim, ClusterRole::None)) {
        const Position& p = sim->things().registry().get<Position>(m);
        CHECK(std::hypot(p.x - static_cast<float>(centre.x), p.y - static_cast<float>(centre.y)) < 90.0f);
    }
    // Something of it is shot to pieces: they come.
    if (sim->things().registry().valid(turrets[0])) {
        sim->combat().damageBuilding(turrets[0], 100000);
    }
    clusterRun(*sim, 60, &seen);
    CHECK(sim->clusters().clusters()[0].phase == ClusterPhase::Assault);
    clusterRun(*sim, 1500, &seen);
    CHECK(sim->homeFought());
    CHECK(sim->raids().state().alarm);
}

TEST_CASE("Clusters: a building put up beside it, a person near its sensor, or its timer wakes it") {
    for (int way = 0; way < 3; ++way) {
        CAPTURE(way);
        bool tried = false;
        for (uint64_t seed = 1; seed < 12 && !tried; ++seed) {
            auto sim = clusterSim(seed, 160);
            std::string error;
            if (!sim->clusters().drop(400.0f, error) || !clusterDown(*sim)) {
                continue;
            }
            entt::registry& reg = sim->things().registry();
            const std::vector<Entity> sensors = clusterPieces(*sim, ClusterRole::Proximity);
            if ((way == 1) == sensors.empty()) {
                continue;
            }
            tried = true;
            ClusterSeen seen;
            if (way == 0) {
                const Entity timer = clusterPieces(*sim, ClusterRole::Countdown)[0];
                const Position at = reg.get<Position>(timer);
                bool built = false;
                for (int d = 0; d < 25 && !built; ++d) {
                    const CellPos c{static_cast<int>(at.x) - 2 + d % 5, static_cast<int>(at.y) - 2 + d / 5, 0};
                    built = sim->map().buildingAt(c) == kNoEntity && sim->things().spawn("Wall", c) != kNoEntity;
                }
                CHECK(built);
                clusterRun(*sim, 40, &seen);
            } else if (way == 1) {
                const Position at = reg.get<Position>(sensors[0]);
                for (const auto [p, colonist, pos] : reg.view<const Colonist, Position>().each()) {
                    (void)colonist;
                    pos.x = at.x + 8.0f;
                    pos.y = at.y;
                    break;
                }
                clusterRun(*sim, 60, &seen);
                CHECK(seen.events[EventType::ClusterNoticed] == 1);
                CHECK(seen.events[EventType::ClusterWoke] == 0);  // 20 real seconds to get out
                clusterRun(*sim, 640, &seen);
            } else {
                CHECK(sim->clusters().clusters()[0].wakesAt > sim->time().seconds);
                ClusterState state = sim->clusters().state();
                state.clusters[0].wakesAt = sim->time().seconds + 100;
                sim->clusters().restore(state);
                clusterRun(*sim, 160, &seen);
            }
            CHECK(seen.events[EventType::ClusterWoke] == 1);
        }
        CHECK(tried);
    }
}

TEST_CASE("Clusters: each machine does its work on the map, and stops when it is wrecked") {
    struct Case {
        const char* def;
        std::function<bool(Sim&)> felt;
    };
    const std::vector<Case> cases{
        {"SunBlocker", [](Sim& s) { return s.clusters().skyFactor() == 0.0f && s.weather().skyGlow() < 0.01f; }},
        {"SmokeSpewer", [](Sim& s) { return std::fabs(s.clusters().skyFactor() - 0.86f) < 0.001f; }},
        {"ClimateAdjuster", [](Sim& s) { return std::fabs(s.clusters().temperatureOffset()) == 10.0; }},
        {"EMIDynamo", [](Sim& s) { return s.disasters().felt(DisasterKind::SolarFlare) && !s.disasters().isActive(DisasterKind::SolarFlare); }},
        {"ToxicSpewer", [](Sim& s) { return s.disasters().felt(DisasterKind::ToxicFallout); }},
        {"PsychicDroner", [](Sim& s) { return s.clusters().droneOn(false) == 1 && s.clusters().droneOn(true) == -1; }},
        {"WeatherController",
         [](Sim& s) {
             const std::string now = s.defs().get(s.weather().current()).defName();
             return now == s.clusters().clusters()[0].weather && now != "Clear";
         }},
        {"ResonanceSuppressor",
         [](Sim& s) {
             const DefId h = s.defs().idOf("Hediffs", "ResonanceSuppression");
             for (const auto [p, c] : s.things().registry().view<const Colonist>().each()) {
                 if (!c.female && s.health().environmentSeverity(p, h) > 0.0f) {
                     return true;
                 }
             }
             return false;
         }},
    };
    for (const Case& c : cases) {
        CAPTURE(c.def);
        auto sim = clusterSim(3, 128);
        while (sim->time().hourOfDay() < 11) {  // in daylight
            sim->stepMany(600);
        }
        ClusterState state = sim->clusters().state();
        MechCluster cluster;
        cluster.id = 1;
        cluster.phase = ClusterPhase::Asleep;
        cluster.centre = CellPos{20, 20, 0};
        cluster.radius = 6;
        cluster.landed = 1;
        state.nextId = 2;
        state.clusters.push_back(cluster);
        sim->clusters().restore(state);
        CHECK_FALSE(c.felt(*sim));
        const Entity machine = clusterPut(*sim, c.def, CellPos{20, 20, 0}, 1);
        CLUSTER_REQUIRE(machine != kNoEntity);
        sim->stepMany(kSecondsPerHour + 60);
        CHECK(c.felt(*sim));
        CHECK_FALSE(sim->clusters().statusOf(machine).empty());
        // And in a loaded game at once.
        SaveLoadResult loaded = loadSim(saveSim(*sim), clusterDefs());
        CLUSTER_REQUIRE(loaded.sim != nullptr);
        sim->stepMany(120);
        loaded.sim->stepMany(120);
        CHECK(loaded.sim->stateHash() == sim->stateHash());
        CHECK(c.felt(*loaded.sim));
        ClusterSeen seen;
        sim->combat().damageBuilding(machine, 1000000);
        clusterRun(*sim, 90, &seen);
        CHECK(sim->clusters().skyFactor() == 1.0f);
        CHECK(sim->clusters().temperatureOffset() == 0.0);
        CHECK_FALSE(sim->disasters().felt(DisasterKind::ToxicFallout));
        CHECK_FALSE(sim->disasters().felt(DisasterKind::SolarFlare));
        CHECK(sim->clusters().droneOn(false) == -1);
        CHECK(seen.events[EventType::ClusterBeaten] == 1);  // it was all there was
        CHECK((seen.events[EventType::EmpBlast] == 1) == (std::string(c.def) == "EMIDynamo"));
        if (std::string(c.def) == "SunBlocker") {
            int glad = 0;
            for (const auto [p, colonist] : sim->things().registry().view<const Colonist>().each()) {
                (void)colonist;
                for (const ThoughtView& t : sim->mood().thoughts(p, sim->time().seconds)) {
                    glad += t.label.find("defeated") != std::string::npos ? 1 : 0;
                }
            }
            CHECK(glad >= 3);
        }
    }
}

TEST_CASE("Clusters: a cluster taken off the map stops heating the air at once, as in a loaded game") {
    auto sim = clusterSim(3, 128);
    ClusterState state = sim->clusters().state();
    MechCluster cluster;
    cluster.id = 1;
    cluster.phase = ClusterPhase::Asleep;
    cluster.centre = CellPos{20, 20, 0};
    cluster.radius = 6;
    cluster.landed = 1;
    state.nextId = 2;
    state.clusters.push_back(cluster);
    sim->clusters().restore(state);
    const Entity machine = clusterPut(*sim, "ClimateAdjuster", CellPos{20, 20, 0}, 1);
    CLUSTER_REQUIRE(machine != kNoEntity);
    sim->stepMany(60);
    CHECK(std::fabs(sim->clusters().temperatureOffset()) == 10.0);
    sim->clusters().forgetAll({1}, {});
    CHECK(sim->clusters().temperatureOffset() == 0.0);
    sim->stepMany(60);
    CHECK(sim->clusters().temperatureOffset() == 0.0);
    SaveLoadResult loaded = loadSim(saveSim(*sim), clusterDefs());
    CLUSTER_REQUIRE(loaded.sim != nullptr);
    sim->stepMany(600);
    loaded.sim->stepMany(600);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}

TEST_CASE("Clusters: the low shield stops bullets, the high shield stops shells, and a pulse takes them down") {
    auto sim = clusterSim(3, 160);
    ClusterState state = sim->clusters().state();
    MechCluster cluster;
    cluster.id = 1;
    cluster.phase = ClusterPhase::Asleep;
    cluster.centre = CellPos{40, 40, 0};
    cluster.radius = 6;
    state.nextId = 2;
    state.clusters.push_back(cluster);
    sim->clusters().restore(state);
    entt::registry& reg = sim->things().registry();
    const Entity low = clusterPut(*sim, "RemnantLowShield", CellPos{40, 40, 0}, 1);
    CLUSTER_REQUIRE(low != kNoEntity);
    sim->stepMany(60);
    CLUSTER_REQUIRE(reg.all_of<EnergyShield>(low));
    CHECK(reg.get<EnergyShield>(low).downLeft == 0);
    const float ground = sim->map().heightAt(40.5f, 40.5f, 0);
    float t = 1.0f;
    CHECK(sim->shieldStops(70.5f, 40.5f, ground + 1.0f, 40.5f, 40.5f, ground + 1.0f, kNoEntity, 1.0f, 500.0f, t));
    CHECK(t == doctest::Approx(1.0f / 3.0f).epsilon(0.02));  // 20 m out
    CHECK(reg.get<EnergyShield>(low).downLeft == 0);          // no shot wears it down
    CHECK_FALSE(sim->shieldStops(70.5f, 40.5f, ground + 60.0f, 40.5f, 40.5f, ground, kNoEntity, 1.0f, 50.0f, t, FieldFlyer::Shell));
    const Entity high = clusterPut(*sim, "RemnantHighShield", CellPos{45, 40, 0}, 1);
    CLUSTER_REQUIRE(high != kNoEntity);
    sim->stepMany(60);
    CHECK(sim->shieldStops(70.5f, 40.5f, ground + 60.0f, 45.5f, 40.5f, ground, kNoEntity, 1.0f, 50.0f, t, FieldFlyer::Shell));
    // An EMP shell takes it down for 18 seconds.
    sim->empBurst(45.5f, 40.5f, ground, 0, 3.0f, 30, kNoEntity, kPlayerFaction);
    CHECK(reg.get<EnergyShield>(high).downLeft > 500);
    CHECK_FALSE(sim->shieldStops(70.5f, 40.5f, ground + 60.0f, 45.5f, 40.5f, ground, kNoEntity, 1.0f, 50.0f, t, FieldFlyer::Shell));
    sim->stepMany(545);
    CHECK(reg.get<EnergyShield>(high).downLeft == 0);
}

TEST_CASE("Clusters: a capsule opens and a beacon calls for more, even when it is wrecked at once") {
    for (const char* def : {"RemnantCapsule", "RemnantBeacon"}) {
        CAPTURE(def);
        auto sim = clusterSim(3, 160);
        ClusterState state = sim->clusters().state();
        MechCluster cluster;
        cluster.id = 1;
        cluster.phase = ClusterPhase::Asleep;
        cluster.centre = CellPos{40, 40, 0};
        cluster.radius = 6;
        state.nextId = 2;
        state.clusters.push_back(cluster);
        sim->clusters().restore(state);
        const Entity box = clusterPut(*sim, def, CellPos{40, 40, 0}, 1);
        CLUSTER_REQUIRE(box != kNoEntity);
        sim->things().registry().get<ClusterPart>(box).role = std::string(def) == "RemnantCapsule" ? ClusterRole::Capsule : ClusterRole::Beacon;
        sim->combat().damageBuilding(box, 100000);
        sim->stepMany(2);
        const size_t coming = clusterPieces(*sim, ClusterRole::None).size() + sim->clusters().falls().size();
        CHECK(coming >= 1);
        CLUSTER_REQUIRE(clusterDown(*sim));
        const std::vector<Entity> machines = clusterPieces(*sim, ClusterRole::None);
        CHECK(machines.size() == coming);
        for (const Entity m : machines) {
            CHECK_FALSE(clusterAsleep(sim->things().registry(), m));
        }
    }
}

TEST_CASE("Clusters: the mortar shells the colony while the rest sleeps, and nobody can man it") {
    auto sim = clusterSim(3, 192);
    ClusterState state = sim->clusters().state();
    MechCluster cluster;
    cluster.id = 1;
    cluster.phase = ClusterPhase::Asleep;
    cluster.centre = CellPos{20, 20, 0};
    cluster.radius = 6;
    cluster.landed = 1;
    state.nextId = 2;
    state.clusters.push_back(cluster);
    sim->clusters().restore(state);
    const Entity gun = clusterPut(*sim, "Turret_RemnantMortar", CellPos{20, 20, 0}, 1);
    CLUSTER_REQUIRE(gun != kNoEntity);
    sim->things().registry().get<ClusterPart>(gun).role = ClusterRole::Mortar;
    std::string error;
    for (const auto [p, colonist] : sim->things().registry().view<const Colonist>().each()) {
        (void)colonist;
        CHECK_FALSE(sim->artillery().man(gun, p, error));
        break;
    }
    sim->stepMany(3600 * 3 + 100);
    CHECK(sim->artillery().shotsFired() >= 3);
    CHECK(sim->artillery().shotsFired() <= 5);
    CHECK(sim->clusters().clusters()[0].phase == ClusterPhase::Asleep);
}

TEST_CASE("Clusters: a raid out of the sky lands near the colony and attacks") {
    auto sim = clusterSim(9, 160);
    sim->submit(StartThreatCommand{"RemnantSkyRaid", 600.0f, -1});
    ClusterSeen seen;
    clusterRun(*sim, 1, &seen);
    CHECK(seen.events[EventType::CommandFailed] == 0);
    CHECK(sim->clusters().clusters().empty());
    const size_t coming = sim->clusters().falls().size();
    CLUSTER_REQUIRE(coming >= 1);
    CLUSTER_REQUIRE(clusterDown(*sim, &seen));
    const FactionId side = sim->raids().factionId("Remnant");
    size_t fighting = 0;
    for (const auto [e, f, fighter] : sim->things().registry().view<const Faction, const Fighter>().each()) {
        fighting += f.id == side && fighter.advances ? 1 : 0;
    }
    CHECK(fighting == coming);
    clusterRun(*sim, 900, &seen);
    CHECK(sim->raids().state().alarm);
}

TEST_CASE("Clusters: a game saved while it falls, sleeps, wakes or attacks goes on the same") {
    auto sim = clusterSim(13, 192);
    std::string error;
    CLUSTER_REQUIRE(sim->clusters().drop(3000.0f, error));
    const auto same = [&](const char* when) {
        CAPTURE(when);
        SaveLoadResult loaded = loadSim(saveSim(*sim), clusterDefs());
        CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
        if (loaded.sim == nullptr) {
            return;
        }
        CHECK(loaded.sim->stateHash() == sim->stateHash());
        sim->stepMany(400);
        loaded.sim->stepMany(400);
        CHECK(loaded.sim->stateHash() == sim->stateHash());
    };
    sim->stepMany(200);
    same("falling");
    CLUSTER_REQUIRE(clusterDown(*sim));
    same("asleep");
    sim->clusters().wake(sim->clusters().clusters()[0].id, "a test");
    sim->stepMany(50);
    same("awake");
    const std::vector<Entity> turrets = clusterPieces(*sim, ClusterRole::Turret);
    if (!turrets.empty()) {
        sim->combat().damageBuilding(turrets[0], 100000);
    }
    sim->stepMany(50);
    same("attacking");
}

TEST_CASE("Clusters: what falls comes down one smooth slant, hot high up and out before it lands") {
    for (uint32_t id = 1; id < 40; ++id) {
        SkyFallPoint before = skyFallAt(9.0f, 3, id);
        const SkyFallPoint first = skyFallAt(9.0f, 3, 1);
        CHECK(before.dirX * first.dirX + before.dirY * first.dirY > 0.99f);  // one volley, one quarter of the sky
        CHECK(before.speedMps > 6000.0f);
        for (float t = 8.95f; t >= 0.0f; t -= 0.05f) {
            const SkyFallPoint now = skyFallAt(t, 3, id);
            CHECK(now.upM < before.upM);
            CHECK(now.backM < before.backM);
            CHECK(now.speedMps <= before.speedMps);
            CHECK(now.altitudeM <= before.altitudeM);
            before = now;
        }
        const SkyFallPoint down = skyFallAt(0.0f, 3, id);
        CHECK(down.upM == 0.0f);
        CHECK(down.backM == 0.0f);
        CHECK(down.speedMps < 400.0f);
    }
}

TEST_CASE("Clusters: one kind of machine can come with one of several guns") {
    const Def& centroid = clusterDefs()->get(clusterDefs()->idOf("Things", "Mech_Centipede"));
    std::set<std::string> guns;
    for (uint32_t i = 1; i < 60; ++i) {
        const Entity machine = static_cast<Entity>(i);
        guns.insert(machineWeapon(centroid, machine));
        CHECK(machineWeapon(centroid, machine) == machineWeapon(centroid, machine));
    }
    CHECK(guns == std::set<std::string>{"Gun_HeavyChargeBlaster", "Gun_InfernoCannon", "Gun_Minigun"});
    const Def& lancer = clusterDefs()->get(clusterDefs()->idOf("Things", "Mech_Lancer"));
    CHECK(machineWeapon(lancer, static_cast<Entity>(3)) == lancer.text("race.weapon"));
}
