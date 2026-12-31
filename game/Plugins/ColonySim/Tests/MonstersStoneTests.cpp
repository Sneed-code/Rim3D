// Golems, the gargoyle, the walking tree and the elementals (docs/design/golems.md, gargoyles.md, old-growth.md, elementals.md).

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
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define STONE_REQUIRE(...)                                   \
    do {                                                     \
        const bool stoneOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(stoneOk, #__VA_ARGS__);                \
        if (!stoneOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

const char* const kStoneMonsters[] = {"Tor", "Firebox", "Hogshead", "Slip", "Gutterfiend", "OldGrowth", "Slagheart", "Calving", "Fulgurite"};

std::shared_ptr<const DefDatabase> stoneDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct StoneWorld {
    std::unique_ptr<Sim> sim;

    explicit StoneWorld(uint64_t seed = 11) {
        SimSettings s;
        s.seed = seed;
        s.mapSize = 128;
        s.flatMap = true;
        s.startSecond = 20 * kSecondsPerDay + 22 * kSecondsPerHour;
        sim = std::make_unique<Sim>(s, stoneDefs());
    }
    entt::registry& reg() { return sim->things().registry(); }
    Entity person(int x, int y) {
        const Entity p = sim->things().spawn("Human", CellPos{x, y, 0});
        (void)reg().get_or_emplace<Colonist>(p);
        reg().emplace_or_replace<Stunned>(p, Stunned{100000});
        return p;
    }
    Entity monster(const char* def, int x, int y, Entity prey) {
        const Entity m = sim->things().spawn(def, CellPos{x, y, 0});
        reg().emplace_or_replace<Faction>(m, Faction{sim->raids().factionId("Haunts")});
        Fighter& f = sim->fighters().enlist(m, "hunting");
        f.advances = true;
        f.hasGoal = true;
        f.goal = cellOf(reg().get<Position>(prey));
        Hunter h;
        h.aloneSince = std::max<int64_t>(1, sim->time().seconds);
        reg().emplace_or_replace<Hunter>(m, h);
        return m;
    }
    void heal(Entity p) {
        reg().replace<Health>(p, Health{});
        sim->health().refresh(p);
    }
};

}  // namespace

TEST_CASE("Stone monsters: each comes up to somebody at its own pace and strikes them") {
    for (const char* def : kStoneMonsters) {
        CAPTURE(def);
        StoneWorld w;
        const Entity prey = w.person(64, 64);
        const Entity it = w.monster(def, 40, 64, prey);
        STONE_REQUIRE(it != kNoEntity);
        int hits = 0;
        int first = -1;
        int swings = 0;
        for (int i = 0; i < 30 * 80 && hits + swings < 3; ++i) {
            if (i % 15 == 0) {
                w.heal(prey);
            }
            w.sim->step();
            for (const Event& e : w.sim->events()) {
                if (e.type == EventType::MeleeHit && e.thing == it) {
                    ++hits;
                    first = first < 0 ? i : first;
                }
            }
            swings += static_cast<int>(w.sim->flight().strikes());
        }
        CHECK(hits + swings > 0);
        MESSAGE(def, ": first blow after ", static_cast<double>(first) / 30.0, " s");
    }
}

TEST_CASE("Stone monsters: what each is made of decides what hurts it") {
    struct Row {
        const char* def;
        const char* good;
        const char* bad;
    };
    for (const Row& row : {Row{"Tor", "Blunt", "Cut"}, Row{"Firebox", "Electric", "Burn"}, Row{"Slip", "Cut", "Blunt"}, Row{"Slagheart", "Frostbite", "Burn"}, Row{"Calving", "Burn", "Frostbite"}, Row{"Fulgurite", "Blunt", "Electric"}, Row{"OldGrowth", "Burn", "Blunt"}}) {
        CAPTURE(row.def);
        float done[2] = {0.0f, 0.0f};
        for (int k = 0; k < 2; ++k) {
            StoneWorld w;
            const Entity prey = w.person(100, 100);
            const Entity it = w.monster(row.def, 40, 64, prey);
            done[k] = w.sim->combat().mitigate(it, w.sim->health().damageTypeId(k == 0 ? row.good : row.bad), 20.0f);
        }
        MESSAGE(row.def, ": ", row.good, " ", done[0], ", ", row.bad, " ", done[1]);
        CHECK(done[0] > done[1] * 1.3f);
    }
}

TEST_CASE("Gargoyle: it flies at its prey, dives, comes down again, and falls when it is killed up there") {
    int up = 0;
    int dives = 0;
    int landed = 0;
    int highest = 0;
    uint64_t blows = 0;
    for (uint64_t seed = 1; seed <= 4; ++seed) {
        StoneWorld w(seed);
        const Entity prey = w.person(64, 64);
        const Entity it = w.monster("Gutterfiend", 24, 60, prey);
        FlightPhase was = FlightPhase::Ground;
        for (int i = 0; i < 30 * 80; ++i) {
            if (i % 15 == 0) {
                w.heal(prey);
            }
            w.sim->step();
            const Flight* f = w.sim->flight().of(it);
            const FlightPhase is = f != nullptr ? f->phase : FlightPhase::Ground;
            up += is != FlightPhase::Ground && was == FlightPhase::Ground ? 1 : 0;
            landed += is == FlightPhase::Ground && was != FlightPhase::Ground ? 1 : 0;
            dives += is == FlightPhase::Dive && was != FlightPhase::Dive ? 1 : 0;
            highest = std::max(highest, f != nullptr ? static_cast<int>(f->lift) : 0);
            was = is;
        }
        blows += w.sim->flight().strikes();
        for (int i = 0; i < 30 * 60 && !(w.sim->flight().aloft(it) && w.sim->flight().of(it)->lift > 5.0f); ++i) {
            w.sim->step();
        }
        if (w.sim->flight().aloft(it)) {
            w.sim->health().kill(it, DeathCause::BloodLoss);
            for (int i = 0; i < 200; ++i) {
                w.sim->step();
            }
            CHECK_FALSE(w.sim->flight().aloft(it));
        }
    }
    MESSAGE("up ", up, ", dives ", dives, ", struck ", blows, ", landed ", landed, ", highest ", highest, " m");
    CHECK(up >= 4);
    CHECK(dives >= 4);
    CHECK(blows >= 2);
    CHECK(landed >= 1);
    CHECK(highest >= 6);
}

TEST_CASE("Gargoyle: it is a statue until somebody comes to look") {
    StoneWorld w;
    const Entity prey = w.person(64, 64);
    const Def* incident = stoneDefs()->find("Incidents", "Gutterfiend");
    STONE_REQUIRE(incident != nullptr);
    IncidentFiring f;
    f.points = 400.0f;
    STONE_REQUIRE(w.sim->haunts().come(*incident, f));
    Entity it = kNoEntity;
    for (const auto [e, lurker] : w.reg().view<const Lurker>().each()) {
        (void)lurker;
        it = e;
    }
    STONE_REQUIRE(it != kNoEntity);
    const Position stood = w.reg().get<Position>(it);
    w.sim->stepMany(300);
    CHECK(w.sim->haunts().lurks(it));
    Position& p = w.reg().get<Position>(prey);
    p.x = stood.x + 5.0f;
    p.y = stood.y;
    w.sim->stepMany(90);
    CHECK_FALSE(w.sim->haunts().lurks(it));
}

TEST_CASE("Stone monsters: each has an incident that brings it, and three looks") {
    for (const char* def : kStoneMonsters) {
        CAPTURE(def);
        const Def* incident = stoneDefs()->find("Incidents", def);
        STONE_REQUIRE(incident != nullptr);
        CHECK(incident->text("haunt.thing") == def);
        const Def* thing = stoneDefs()->find("Things", def);
        STONE_REQUIRE(thing != nullptr);
        CHECK(thing->number("race.coats", 0.0) == doctest::Approx(3.0));
        CHECK(stoneDefs()->find("Hitboxes", thing->text("race.hitboxes")) != nullptr);
        CHECK(stoneDefs()->find("Filth", thing->text("race.bloodFilth")) != nullptr);
    }
}
