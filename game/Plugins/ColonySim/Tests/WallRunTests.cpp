// Creatures on walls (docs/design/wall-running.md), monsters that lie in wait and come in packs (haunts.md).

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Haunts.h"
#include "ColonySim/Health.h"
#include "ColonySim/Hunter.h"
#include "ColonySim/Map.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/WallRun.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define WALLRUN_REQUIRE(...)                                   \
    do {                                                       \
        const bool wallRunOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(wallRunOk, #__VA_ARGS__);                \
        if (!wallRunOk) {                                      \
            return;                                            \
        }                                                      \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> wallRunDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct WallWorld {
    std::unique_ptr<Sim> sim;

    explicit WallWorld(float hour = 22.0f) {
        SimSettings s;
        s.seed = 11;
        s.mapSize = 128;
        s.flatMap = true;
        s.startSecond = 20 * kSecondsPerDay + static_cast<int64_t>(hour * static_cast<float>(kSecondsPerHour));
        sim = std::make_unique<Sim>(s, wallRunDefs());
    }
    entt::registry& reg() { return sim->things().registry(); }
    void wall(int x0, int y0, int x1, int y1) {
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                CHECK(sim->things().spawn("Wall", CellPos{x, y, 0}) != kNoEntity);
            }
        }
    }
    Entity person(float x, float y) {
        const Entity p = sim->things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
        (void)reg().get_or_emplace<Colonist>(p);
        reg().emplace_or_replace<Stunned>(p, Stunned{100000});
        return p;
    }
    Entity clatter(float x, float y, Entity prey) {
        const Entity m = sim->things().spawn("Clatter", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
        reg().emplace_or_replace<Faction>(m, Faction{sim->raids().factionId("Haunts")});
        if (prey != kNoEntity) {
            Fighter& f = sim->fighters().enlist(m, "hunting");
            f.advances = true;
            f.hasGoal = true;
            f.goal = cellOf(reg().get<Position>(prey));
            Hunter h;
            h.aloneSince = std::max<int64_t>(1, sim->time().seconds);
            reg().emplace_or_replace<Hunter>(m, h);
        }
        return m;
    }
};

// Follows one through its run and sees that it is what the drawing needs: never in a wall, never a jump, its up always
// away from what it stands on.
struct WallWatch {
    Sim& sim;
    Entity pawn;
    bool had = false;
    WallRunner old;
    int onFace = 0;
    int onTop = 0;
    int faces[4] = {0, 0, 0, 0};
    int inside = 0;
    float jump = 0.0f;    // metres in a step over what its speed allows
    float turn = 0.0f;    // the most its up turns in a step, as 1 - cos
    float swing = 0.0f;   // the most its nose does
    float skew = 0.0f;    // nose against up
    float slow = 99.0f;   // its slowest full step while it runs, metres a second

    WallWatch(Sim& s, Entity e) : sim(s), pawn(e) {}
    void look(bool trace = false) {
        const WallRunner* w = sim.walls().of(pawn);
        if (w == nullptr || w->move == WallMove::Ground) {
            had = false;
            return;
        }
        if (trace) {
            std::printf("%d %.2f %.2f %.2f  n %.2f %.2f %.2f  f %.2f %.2f %.2f v %.1f\n", static_cast<int>(w->move), static_cast<double>(w->at.x), static_cast<double>(w->at.y),
                        static_cast<double>(w->at.z), static_cast<double>(w->at.nx), static_cast<double>(w->at.ny), static_cast<double>(w->at.nz), static_cast<double>(w->fx),
                        static_cast<double>(w->fy), static_cast<double>(w->fz), static_cast<double>(std::sqrt(w->vx * w->vx + w->vy * w->vy + w->vz * w->vz)));
        }
        const WallRunSystem::Column c = sim.walls().column(static_cast<int>(std::floor(w->at.x)), static_cast<int>(std::floor(w->at.y)));
        inside += (c.solid > c.ground && w->at.z < c.solid - 0.05f) || w->at.z < c.ground - 0.1f ? 1 : 0;
        if (w->move == WallMove::Run && std::fabs(w->at.nz) < 0.3f) {
            ++onFace;
            ++faces[std::fabs(w->at.nx) > std::fabs(w->at.ny) ? (w->at.nx > 0.0f ? 0 : 1) : (w->at.ny > 0.0f ? 2 : 3)];
        }
        onTop += w->move == WallMove::Run && w->at.nz > 0.9f && w->lift > 1.5f ? 1 : 0;
        skew = std::max(skew, std::fabs(w->fx * w->at.nx + w->fy * w->at.ny + w->fz * w->at.nz));
        const float v = std::sqrt(w->vx * w->vx + w->vy * w->vy + w->vz * w->vz);
        if (had) {
            jump = std::max(jump, v / 30.0f);
            turn = std::max(turn, 1.0f - (w->at.nx * old.at.nx + w->at.ny * old.at.ny + w->at.nz * old.at.nz));
            swing = std::max(swing, 1.0f - (w->fx * old.fx + w->fy * old.fy + w->fz * old.fz));
            if (w->move == WallMove::Run && old.move == WallMove::Run && static_cast<size_t>(w->next) < w->way.size() && !w->way[static_cast<size_t>(w->next)].leap) {
                slow = std::min(slow, v);
            }
        }
        old = *w;
        had = true;
    }
    void good() const {
        CHECK(inside == 0);
        CHECK(jump < 0.62f);
        CHECK(turn < 0.45f);
        CHECK(skew < 0.35f);
        CHECK(slow > 4.0f);
    }
};

int wallRunHits(const Sim& sim, Entity by) {
    int n = 0;
    for (const Event& e : sim.events()) {
        n += e.type == EventType::MeleeHit && e.thing == by ? 1 : 0;
    }
    return n;
}

}  // namespace

TEST_CASE("Wall running: along a wall, round its corners and over it to a place behind") {
    WallWorld w;
    // A block of a house, too long to go round cheaply.
    w.wall(40, 60, 80, 66);
    const Entity cat = w.clatter(60, 50, kNoEntity);
    WALLRUN_REQUIRE(w.sim->walls().specOf(cat) != nullptr);
    WALLRUN_REQUIRE(w.sim->walls().go(cat, 60.5f, 72.5f));
    CHECK(aloftNow(w.reg(), cat));
    WallWatch watch(*w.sim, cat);
    const bool trace = std::getenv("WALLRUN_TRACE") != nullptr;
    int steps = 0;
    for (; steps < 400 && w.sim->walls().running(cat); ++steps) {
        w.sim->step();
        watch.look(trace);
    }
    CHECK(steps < 200);
    const Position& at = w.reg().get<Position>(cat);
    CHECK(std::hypot(at.x - 60.5f, at.y - 72.5f) < 2.0f);
    CHECK(watch.onFace > 4);
    CHECK(watch.onTop > 10);
    watch.good();
}

TEST_CASE("Wall running: it seeks out the walls of a street, leaps across it and comes down on whoever stands there") {
    WallWorld w;
    w.wall(56, 40, 58, 80);  // two rows of houses, four metres of street between them
    w.wall(63, 40, 65, 80);
    const Entity prey = w.person(61, 78);
    const Entity cat = w.clatter(61, 44, prey);
    WallWatch watch(*w.sim, cat);
    bool aloft = false;
    int hits = 0;
    bool down = false;
    uint64_t strikes = 0;
    const bool trace = std::getenv("WALLRUN_TRACE") != nullptr;
    for (int i = 0; i < 900 && strikes == 0; ++i) {
        w.sim->step();
        watch.look(trace);
        aloft = aloft || w.sim->walls().running(cat);
        hits += wallRunHits(*w.sim, cat);
        strikes = w.sim->walls().strikes();
        down = down || w.reg().all_of<KnockedDown>(prey);
    }
    CHECK(aloft);
    CHECK(watch.onFace > 20);
    CHECK(w.sim->walls().leaps() >= 1);
    CHECK(strikes == 1);
    CHECK(hits >= 1);
    watch.good();
    // And back up again after a bout at arm's length.
    const uint64_t runs = w.sim->walls().runs();
    for (int i = 0; i < 900 && w.sim->walls().runs() == runs; ++i) {
        w.sim->step();
        w.reg().get<Health>(prey).injuries.clear();
        w.reg().get<Health>(prey).dirty = true;
    }
    CHECK(w.sim->walls().runs() > runs);
}

TEST_CASE("Wall running: through trees it goes from trunk to trunk") {
    WallWorld w;
    const DefId tree = wallRunDefs()->idOf("Things", "Plant_TreeOak").valid() ? wallRunDefs()->idOf("Things", "Plant_TreeOak") : wallRunDefs()->idOf("Plants", "Plant_TreeOak");
    WALLRUN_REQUIRE(tree.valid());
    int stands = 0;
    for (int i = 0; i < 9; ++i) {
        stands += w.sim->plants().place(CellPos{58 + (i % 2) * 3, 46 + i * 4, 0}, tree, 1.0f) ? 1 : 0;
    }
    WALLRUN_REQUIRE(stands >= 7);
    const Entity prey = w.person(60, 84);
    const Entity cat = w.clatter(60, 42, prey);
    WallWatch watch(*w.sim, cat);
    const bool trace = std::getenv("WALLRUN_TRACE") != nullptr;
    for (int i = 0; i < 900 && w.sim->walls().strikes() == 0; ++i) {
        w.sim->step();
        watch.look(trace);
    }
    CHECK(w.sim->walls().strikes() == 1);
    CHECK(w.sim->walls().leaps() >= 3);
    watch.good();
}

TEST_CASE("Wall running: shot off a wall it falls, and dead on a roof it does not hang there") {
    WallWorld w;
    w.wall(40, 60, 80, 66);
    const Entity cat = w.clatter(60, 50, kNoEntity);
    WALLRUN_REQUIRE(w.sim->walls().go(cat, 60.5f, 72.5f));
    for (int i = 0; i < 200 && w.sim->walls().of(cat)->lift < 2.0f; ++i) {
        w.sim->step();
    }
    WALLRUN_REQUIRE(w.sim->walls().of(cat)->lift >= 2.0f);
    w.sim->health().kill(cat, DeathCause::VitalPartLost);
    w.sim->stepMany(3);
    CHECK_FALSE(w.sim->walls().running(cat));
    CHECK(w.sim->walls().falls() == 1);
}

TEST_CASE("Wall running: a game saved half way up a wall goes on the same") {
    WallWorld w;
    w.wall(56, 40, 58, 80);
    w.wall(63, 40, 65, 80);
    const Entity prey = w.person(61, 78);
    const Entity cat = w.clatter(61, 44, prey);
    for (int i = 0; i < 400 && !(w.sim->walls().running(cat) && w.sim->walls().of(cat)->lift > 0.8f); ++i) {
        w.sim->step();
    }
    WALLRUN_REQUIRE(w.sim->walls().running(cat));
    const std::vector<uint8_t> bytes = saveSim(*w.sim);
    SaveLoadResult again = loadSim(bytes, wallRunDefs());
    WALLRUN_REQUIRE(again.sim != nullptr);
    CHECK(saveSim(*again.sim) == bytes);
    for (int i = 0; i < 200; ++i) {
        w.sim->step();
        again.sim->step();
    }
    CHECK(again.sim->stateHash() == w.sim->stateHash());
}

TEST_CASE("Wall running: what is drawn") {
    WallWorld w;
    w.wall(40, 60, 80, 66);
    const Entity cat = w.clatter(60, 50, kNoEntity);
    WALLRUN_REQUIRE(w.sim->walls().go(cat, 60.5f, 72.5f));
    bool up = false;
    for (int i = 0; i < 200 && !up; ++i) {
        w.sim->step();
        up = w.sim->walls().running(cat) && w.sim->walls().of(cat)->at.nz < 0.1f;
    }
    WALLRUN_REQUIRE(up);
    Snapshot seen;
    w.sim->writeSnapshot(seen);
    const ThingView* view = seen.find(cat);
    WALLRUN_REQUIRE(view != nullptr);
    CHECK(view->wall.move == static_cast<uint8_t>(WallMove::Run));
    CHECK(view->wall.upY < -0.9f);  // the wall is north of it
    CHECK(view->wall.aheadZ > 0.5f);
    CHECK(view->z == doctest::Approx(w.sim->walls().of(cat)->at.z));
}

TEST_CASE("Haunts: the Clatter comes in a pack") {
    WallWorld w;
    (void)w.person(64, 64);
    const Def* incident = wallRunDefs()->find("Incidents", "Clatter");
    WALLRUN_REQUIRE(incident != nullptr);
    IncidentFiring f;
    f.points = 520.0f;
    WALLRUN_REQUIRE(w.sim->haunts().come(*incident, f));
    int n = 0;
    for (const auto [e, thing] : w.reg().view<const Thing>().each()) {
        n += thing.def == wallRunDefs()->idOf("Things", "Clatter") && w.reg().all_of<Hunter>(e) ? 1 : 0;
    }
    CHECK(n == 4);
}

TEST_CASE("Haunts: one that lies in wait stands still until somebody comes near, or until it is hurt") {
    for (const char* def : {"WidowFig", "Tollgate"}) {
        CAPTURE(def);
        WallWorld w(12.0f);
        for (int i = 0; i < 60; ++i) {
            (void)w.sim->plants().place(CellPos{20 + (i * 37) % 90, 20 + (i * 53) % 90, 0}, wallRunDefs()->idOf("Things", "Plant_TreeOak"), 1.0f);
        }
        const Entity prey = w.person(64, 64);
        const Def* incident = wallRunDefs()->find("Incidents", def);
        WALLRUN_REQUIRE(incident != nullptr);
        IncidentFiring f;
        f.points = 900.0f;
        WALLRUN_REQUIRE(w.sim->haunts().come(*incident, f));
        Entity it = kNoEntity;
        for (const auto [e, lurker] : w.reg().view<const Lurker>().each()) {
            (void)lurker;
            it = e;
        }
        WALLRUN_REQUIRE(it != kNoEntity);
        const Position stood = w.reg().get<Position>(it);
        CHECK(std::hypot(stood.x - 64.0f, stood.y - 64.0f) > 20.0f);
        w.sim->stepMany(300);
        CHECK(w.sim->haunts().lurks(it));
        CHECK(w.reg().get<Position>(it).x == doctest::Approx(stood.x));
        const std::vector<uint8_t> bytes = saveSim(*w.sim);
        SaveLoadResult again = loadSim(bytes, wallRunDefs());
        WALLRUN_REQUIRE(again.sim != nullptr);
        CHECK(saveSim(*again.sim) == bytes);
        Position& p = w.reg().get<Position>(prey);
        p.x = stood.x + 3.0f;
        p.y = stood.y;
        int hits = 0;
        for (int i = 0; i < 900 && hits == 0; ++i) {
            w.sim->step();
            hits += wallRunHits(*w.sim, it);
        }
        CHECK_FALSE(w.sim->haunts().lurks(it));
        CHECK(hits > 0);
    }
}
