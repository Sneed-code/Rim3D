#include "ColonySim/Aircraft.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Economy.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Riding.h"
#include "ColonySim/RoadTraffic.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// People on the roads between the towns, and the colony's own cars on them (docs/design/road-traffic.md).

#define ROAD_NEED(...)                                      \
    do {                                                    \
        const bool roadOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                 \
        CHECK(roadOk);                                      \
        if (!roadOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> roadDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

const World& roadWorld() {
    static const World world = World::generate(*roadDefs(), 42);
    return world;
}

struct RoadScene {
    std::unique_ptr<Sim> sim;
    int tile = -1;
    uint32_t key = 0;             // whose road goes over it
    std::vector<Entity> people;   // the colony's
    const RoadRun* run() const { return sim->roadTraffic().state().runs.empty() ? nullptr : &sim->roadTraffic().state().runs.front(); }
};

// A colony on open ground beside a road that somebody with a car (`wheels`), or on a horse, goes over.
RoadScene roadScene(bool wheels) {
    RoadScene out;
    const World& w = roadWorld();
    const Economy plan(w, *roadDefs(), 42, 0);
    std::vector<int> tried;
    const int towns = plan.orbit();
    for (int a = 0; a < towns && tried.size() < 12; ++a) {
        for (int b = 0; b < towns && tried.size() < 12; ++b) {
            const int ta = plan.state().towns[static_cast<size_t>(a)].tile;
            const int tb = plan.state().towns[static_cast<size_t>(b)].tile;
            if (a == b || ta < 0 || tb < 0 || std::abs(w.tileX(ta) - w.tileX(tb)) + std::abs(w.tileY(ta) - w.tileY(tb)) > 14) {
                continue;
            }
            const int home = w.tile(ta).settlement;
            const Def* faction = home != kNoSettlement ? roadDefs()->find("Factions", w.settlements()[static_cast<size_t>(home)].faction) : nullptr;
            if (faction == nullptr || !faction->flag("canTrade") || faction->flag("hostile") || faction->number("startingGoodwill.0", 0.0) < 0.0) {
                continue;
            }
            const std::string tech = faction->text("techLevel");
            if ((tech != "Neolithic" && tech != "Medieval") != wheels) {
                continue;
            }
            const std::vector<int>& way = plan.route(a, b, false);
            for (size_t i = 1; i + 1 < way.size(); ++i) {
                const int tile = way[i];
                if (!w.canStartAt(tile) || w.tile(tile).hilliness != Hilliness::Flat || w.siteFor(tile).river != RiverSize::None ||
                    w.siteFor(tile).waterEdges != std::array<bool, 8>{} || std::find(tried.begin(), tried.end(), tile) != tried.end()) {
                    continue;
                }
                tried.push_back(tile);
                SimSettings s;
                s.seed = 42;
                s.mapSize = 256;
                s.scenario = "Crashlanded";
                s.world.enabled = true;
                s.world.startTile = tile;
                s.checkpointEvery = 0;
                auto sim = std::make_unique<Sim>(s, roadDefs());
                sim->step();
                for (const RoadTraveller& t : sim->roadTraffic().travellers()) {
                    std::string error;
                    if (t.machine.empty() == wheels || sim->trade().hostile(t.faction)) {
                        continue;
                    }
                    if (sim->roadTraffic().bring(t.key, error)) {
                        out.key = t.key;
                        break;
                    }
                }
                if (out.key == 0) {
                    continue;
                }
                out.tile = tile;
                out.sim = std::move(sim);
                for (const auto [e, colonist, pos] : out.sim->things().registry().view<const Colonist, const Position>().each()) {
                    (void)pos;
                    if (!colonist.protagonist) {
                        out.people.push_back(e);
                    }
                }
                std::sort(out.people.begin(), out.people.end());
                return out;
            }
        }
    }
    return out;
}

void roadStand(Sim& sim, Entity pawn, float x, float y) {
    sim.things().registry().get<Position>(pawn) = Position{x, y, 0};
    Mover& m = sim.things().registry().get<Mover>(pawn);
    m.path.clear();
    m.next = 0;
}

uint32_t roadCar(Sim& sim, const char* def, float x, float y) {
    uint32_t id = 0;
    std::string error;
    CHECK_MESSAGE(sim.aircraft().spawn(sim.defs().idOf("Things", def), x, y, 0.0f, static_cast<uint32_t>(kPlayerFaction), id, error), error);
    return id;
}

}  // namespace

TEST_CASE("Road traffic: everybody who travels has a road, a reason to stay and a way home") {
    RoadScene scene = roadScene(true);
    ROAD_NEED(scene.sim != nullptr);
    const RoadTraffic& roads = scene.sim->roadTraffic();
    int wheels = 0;
    int horses = 0;
    int looked = 0;
    for (const RoadTraveller& t : roads.travellers()) {
        (t.machine.empty() ? horses : wheels) += 1;
        CHECK(t.home != t.to);
        CHECK(t.people >= 1);
        if (looked >= 40) {
            continue;
        }
        const auto n = static_cast<int>(roads.routeOf(t).size());
        if (n < 2) {
            continue;
        }
        ++looked;
        // Round and round, one tile at a time, and at both ends for a while.
        bool out = false;
        bool still = false;
        int last = roads.placeOf(t, 0, out, still);
        bool there = false;
        bool home = false;
        const int64_t round = 2 * n * t.leg + t.away + t.rest;
        for (int64_t at = t.leg / 2; at <= round; at += t.leg / 2) {
            const int is = roads.placeOf(t, at, out, still);
            CHECK(std::abs(is - last) <= 1);
            CHECK(is >= 0);
            CHECK(is < n);
            there = there || (still && is == n - 1);
            home = home || (still && is == 0);
            last = is;
        }
        CHECK(there);
        CHECK(home);
    }
    MESSAGE(wheels << " with a machine, " << horses << " on horses");
    CHECK(wheels > 10);
    CHECK(horses > 0);
    CHECK(looked > 10);
}

TEST_CASE("Road traffic: a car comes in by the road, keeps to the right, and is gone over the other side") {
    RoadScene scene = roadScene(true);
    ROAD_NEED(scene.sim != nullptr && scene.run() != nullptr);
    Sim& sim = *scene.sim;
    const uint32_t craft = scene.run()->craft;
    const uint32_t visit = scene.run()->visit;
    const std::vector<Entity> crew = scene.run()->people;
    ROAD_NEED(craft != 0 && !crew.empty());
    CHECK(sim.riding().drives(crew.front()));
    CHECK(sim.trade().find(visit) != nullptr);
    float fastest = 0.0f;
    float furthest = 0.0f;
    float jump = 0.0f;
    float lastX = sim.aircraft().find(craft)->x;
    float lastY = sim.aircraft().find(craft)->y;
    int steps = 0;
    int stood = 0;
    for (; steps < 6000 && scene.run() != nullptr; ++steps) {
        sim.step();
        const Aircraft* a = sim.aircraft().find(craft);
        const RoadRun* run = scene.run();
        if (a == nullptr || run == nullptr || run->craft != craft) {
            continue;
        }
        const float v = std::hypot(a->vx, a->vy);
        fastest = std::max(fastest, v);
        stood += v < 0.3f ? 1 : 0;
        jump = std::max(jump, std::hypot(a->x - lastX, a->y - lastY));
        lastX = a->x;
        lastY = a->y;
        // How far it is off its lane.
        float off = 1.0e9f;
        for (size_t i = 1; i < run->way.size(); ++i) {
            const auto [ax, ay] = run->way[i - 1];
            const auto [bx, by] = run->way[i];
            const float len = std::max(0.01f, std::hypot(bx - ax, by - ay));
            const float t = std::clamp(((a->x - ax) * (bx - ax) + (a->y - ay) * (by - ay)) / (len * len), 0.0f, 1.0f);
            off = std::min(off, std::hypot(a->x - ax - (bx - ax) * t, a->y - ay - (by - ay) * t));
        }
        furthest = std::max(furthest, off);
        CHECK(a->phase != AircraftPhase::Overturned);
        for (const Entity e : crew) {
            CHECK(sim.things().spawned(e));
            CHECK(sim.riding().of(e) != nullptr);
        }
    }
    MESSAGE("steps " << steps << " fastest " << fastest << " off its lane " << furthest << " stood " << stood);
    CHECK(steps < 6000);
    CHECK(fastest > 5.0f);
    CHECK(fastest < 14.0f);
    CHECK(furthest < 3.5f);
    CHECK(jump < 0.8f);
    CHECK(stood < 200);
    CHECK(sim.aircraft().find(craft) == nullptr);
    CHECK(sim.trade().find(visit) == nullptr);
    for (const Entity e : crew) {
        CHECK_FALSE(sim.things().spawned(e));
    }
}

TEST_CASE("Road traffic: riders come through on horses") {
    RoadScene scene = roadScene(false);
    ROAD_NEED(scene.sim != nullptr && scene.run() != nullptr);
    Sim& sim = *scene.sim;
    const std::vector<Entity> crew = scene.run()->people;
    CHECK(sim.riding().onAnimal(crew.front()));
    const Entity horse = sim.riding().of(crew.front())->mount;
    int steps = 0;
    for (; steps < 15000 && scene.run() != nullptr; ++steps) {
        sim.step();
    }
    MESSAGE("steps " << steps);
    CHECK(steps < 15000);
    CHECK_FALSE(sim.things().spawned(crew.front()));
    CHECK_FALSE(sim.things().exists(horse));
}

TEST_CASE("Road traffic: it stops for somebody in the road, goes round them and never hurts them") {
    RoadScene scene = roadScene(true);
    ROAD_NEED(scene.sim != nullptr && scene.run() != nullptr && !scene.people.empty());
    Sim& sim = *scene.sim;
    const uint32_t craft = scene.run()->craft;
    const Entity pawn = scene.people[0];
    const size_t mid = scene.run()->way.size() / 2;
    const auto [x, y] = scene.run()->way[mid];
    sim.submit(DraftCommand{pawn, true});
    sim.step();
    float nearest = 1.0e9f;
    int waited = 0;
    int steps = 0;
    for (; steps < 9000 && scene.run() != nullptr; ++steps) {
        roadStand(sim, pawn, x, y);  // stands there like a post
        sim.step();
        if (const Aircraft* a = sim.aircraft().find(craft)) {
            const float d = std::hypot(a->x - x, a->y - y);
            nearest = std::min(nearest, d);
            waited += d < 14.0f && std::hypot(a->vx, a->vy) < 0.3f ? 1 : 0;
        }
    }
    MESSAGE("steps " << steps << " nearest " << nearest << " waited " << waited);
    CHECK(steps < 9000);
    CHECK(waited > 60);
    CHECK(nearest > 1.2f);
    CHECK(sim.things().registry().get<Health>(pawn).injuries.empty());
}

TEST_CASE("Road traffic: attacked, they get out and fight, and drive on when it is over") {
    RoadScene scene = roadScene(true);
    ROAD_NEED(scene.sim != nullptr && scene.run() != nullptr && !scene.people.empty());
    Sim& sim = *scene.sim;
    const uint32_t craft = scene.run()->craft;
    const std::vector<Entity> crew = scene.run()->people;
    sim.stepMany(200);
    ROAD_NEED(scene.run() != nullptr && scene.run()->phase == RoadPhase::Drive);
    // The colony shot at them.
    sim.trade().provoke(scene.run()->faction);
    const Entity pawn = scene.people[0];
    for (const Entity e : scene.people) {
        roadStand(sim, e, 6.5f, 6.5f);
    }
    const Aircraft* a = sim.aircraft().find(craft);
    roadStand(sim, pawn, std::clamp(a->x + 12.0f, 2.0f, 254.0f), a->y);
    sim.submit(DraftCommand{pawn, true});
    bool fought = false;
    bool out = false;
    for (int i = 0; i < 400 && scene.run() != nullptr; ++i) {
        sim.step();
        if (scene.run() != nullptr && scene.run()->phase == RoadPhase::Fight) {
            fought = true;
            out = out || std::all_of(crew.begin(), crew.end(), [&](Entity e) { return sim.riding().of(e) == nullptr; });
            break;
        }
    }
    if (!fought && scene.run() != nullptr) {
        const Fighter* f = sim.things().registry().try_get<Fighter>(pawn);
        const Aircraft* b = sim.aircraft().find(craft);
        const Position& p = sim.things().registry().get<Position>(pawn);
        MESSAGE("hostile " << sim.trade().hostile(scene.run()->faction) << " drafted " << (f != nullptr && f->drafted) << " mode " << (f != nullptr ? static_cast<int>(f->mode) : -1)
                           << " phase " << roadPhaseName(scene.run()->phase) << " far " << (b != nullptr ? std::hypot(b->x - p.x, b->y - p.y) : -1.0f));
    }
    CHECK(fought);
    CHECK(out);
    ROAD_NEED(scene.run() != nullptr);
    // The enemy is gone: after a while they get in again.
    sim.health().kill(pawn, DeathCause::BloodLoss);
    int steps = 0;
    bool drove = false;
    for (; steps < 12000 && scene.run() != nullptr; ++steps) {
        sim.step();
        drove = drove || (scene.run() != nullptr && scene.run()->phase == RoadPhase::Drive && scene.run()->craft == craft);
    }
    MESSAGE("steps " << steps);
    CHECK(drove);
    CHECK(steps < 12000);
}

TEST_CASE("Road traffic: a save on the road goes on step for step") {
    RoadScene scene = roadScene(true);
    ROAD_NEED(scene.sim != nullptr && scene.run() != nullptr);
    Sim& sim = *scene.sim;
    sim.stepMany(250);
    ROAD_NEED(scene.run() != nullptr);
    SaveLoadResult loaded = loadSim(saveSim(sim), roadDefs());
    CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
    ROAD_NEED(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    for (int i = 0; i < 6; ++i) {
        sim.stepMany(100);
        loaded.sim->stepMany(100);
        CHECK(loaded.sim->stateHash() == sim.stateHash());
    }
}

TEST_CASE("Road traffic: a caravan takes the car, is quicker for it, and parks where it stood") {
    RoadScene scene = roadScene(true);
    ROAD_NEED(scene.sim != nullptr && scene.people.size() >= 2);
    Sim& sim = *scene.sim;
    if (scene.run() != nullptr) {
        sim.roadTraffic().leave(scene.run()->id);
    }
    const Position at = sim.things().registry().get<Position>(scene.people[0]);
    CellPos spot{-1, -1, 0};
    for (int r = 6; r < 40 && spot.x < 0; ++r) {
        for (int k = 0; k < 16 && spot.x < 0; ++k) {
            const float turn = static_cast<float>(k) * 0.3927f;
            const CellPos c{static_cast<int>(at.x + std::cos(turn) * static_cast<float>(r)), static_cast<int>(at.y + std::sin(turn) * static_cast<float>(r)), 0};
            bool open = true;
            for (int i = 0; i < 25; ++i) {
                const CellPos n{c.x + i % 5 - 2, c.y + i / 5 - 2, 0};
                open = open && sim.map().inBounds(n) && sim.map().walkable(n);
            }
            spot = open ? c : spot;
        }
    }
    ROAD_NEED(spot.x >= 0);
    const float parkX = static_cast<float>(spot.x) + 0.5f;
    const float parkY = static_cast<float>(spot.y) + 0.5f;
    const uint32_t car = roadCar(sim, "Vehicle_Buggy", parkX, parkY);
    const std::vector<Entity> go{scene.people[0], scene.people[1]};
    int next = -1;
    for (int d = 0; d < 8 && next < 0; ++d) {
        const int n = roadWorld().neighbour(scene.tile, d);
        next = n >= 0 && !sim.caravans().findPath(scene.tile, n, 0).empty() ? n : -1;
    }
    ROAD_NEED(next >= 0);
    int id = 0;
    std::string error;
    ROAD_NEED(sim.caravans().form(go, {}, next, id, error));
    CHECK(sim.caravans().find(id)->cars == std::vector<uint32_t>{car});
    int steps = 0;
    bool both = false;
    bool saved = false;
    for (; steps < 12000 && sim.caravans().find(id) != nullptr && sim.caravans().find(id)->state == CaravanState::Forming; ++steps) {
        sim.step();
        both = both || (sim.riding().of(go[0]) != nullptr && sim.riding().of(go[1]) != nullptr);
        if (!saved && both && steps % 50 == 0) {
            saved = true;
            SaveLoadResult loaded = loadSim(saveSim(sim), roadDefs());
            CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
            if (loaded.sim) {
                loaded.sim->stepMany(60);
                sim.stepMany(60);
                CHECK(loaded.sim->stateHash() == sim.stateHash());
            }
        }
    }
    MESSAGE("away after " << steps);
    ROAD_NEED(sim.caravans().find(id) != nullptr && sim.caravans().find(id)->state != CaravanState::Forming);
    CHECK(both);
    CHECK(sim.caravans().find(id)->members.size() == 2);
    ROAD_NEED(sim.caravans().find(id)->rides.size() == 1);
    CHECK(sim.aircraft().find(car) == nullptr);
    CHECK(sim.caravans().speedFactor(*sim.caravans().find(id)) > sim.caravans().rules().zeroMassSpeedFactor);
    {
        SaveLoadResult loaded = loadSim(saveSim(sim), roadDefs());
        CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
        if (loaded.sim) {
            CHECK(loaded.sim->stateHash() == sim.stateHash());
            CHECK(loaded.sim->caravans().find(id)->rides.size() == 1);
        }
    }
    // Home again.
    ROAD_NEED(sim.caravans().stop(id, error));
    if (sim.caravans().find(id)->tile == scene.tile) {
        ROAD_NEED(sim.caravans().enter(id, error));
    } else {
        ROAD_NEED(sim.caravans().move(id, scene.tile, error));
    }
    for (steps = 0; steps < 90000 && sim.caravans().find(id) != nullptr; ++steps) {
        sim.step();
    }
    ROAD_NEED(sim.caravans().find(id) == nullptr);
    for (steps = 0; steps < 6000 && sim.riding().of(go[0]) != nullptr; ++steps) {
        sim.step();
    }
    MESSAGE("home after " << steps);
    CHECK(steps < 6000);
    float best = 1.0e9f;
    for (const Aircraft& a : sim.aircraft().all()) {
        best = std::min(best, a.faction == static_cast<uint32_t>(kPlayerFaction) ? std::hypot(a.x - parkX, a.y - parkY) : best);
    }
    MESSAGE("parked " << best << " m from its place");
    CHECK(best < 5.0f);
    CHECK(sim.roadTraffic().state().runs.empty());
    CHECK_FALSE(sim.things().registry().any_of<CaravanMember>(go[0]));
}

TEST_CASE("Road traffic: a day in town, there and back by themselves") {
    RoadScene scene = roadScene(true);
    ROAD_NEED(scene.sim != nullptr && scene.people.size() >= 2);
    Sim& sim = *scene.sim;
    if (scene.run() != nullptr) {
        sim.roadTraffic().leave(scene.run()->id);
    }
    TrafficCommand go;
    go.action = "outing";
    sim.submit(go);
    sim.step();
    CHECK(sim.roadTraffic().state().outing == 0);  // no car
    const Position at = sim.things().registry().get<Position>(scene.people[0]);
    roadCar(sim, "Vehicle_Buggy", at.x + 5.0f, at.y + 5.0f);
    // Two more who stay at home.
    sim.submit(go);
    sim.step();
    if (sim.roadTraffic().state().outing == 0) {
        MESSAGE("nobody to spare in this colony: " << scene.people.size());
        return;
    }
    const int id = sim.roadTraffic().state().outing;
    ROAD_NEED(sim.caravans().find(id) != nullptr);
    const Entity who = sim.caravans().find(id)->members.front().pawn;
    bool stayed = false;
    int steps = 0;
    for (; steps < 400000 && sim.roadTraffic().state().outing == id; ++steps) {
        sim.step();
        stayed = stayed || sim.roadTraffic().state().outingLeg == 1;
    }
    MESSAGE("a day of " << steps << " steps");
    CHECK(stayed);
    CHECK(sim.things().spawned(who));
}
