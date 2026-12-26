// Creatures that hurt with a look (docs/design/onlooker.md): the Onlooker, its young and the old one.

#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Frost.h"
#include "ColonySim/Gaze.h"
#include "ColonySim/Health.h"
#include "ColonySim/Hunter.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony;

#define GAZE_REQUIRE(...)                                   \
    do {                                                    \
        const bool gazeOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(gazeOk, #__VA_ARGS__);                \
        if (!gazeOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> gazeTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct GazeScene {
    std::unique_ptr<Sim> sim;

    explicit GazeScene(uint64_t seed = 7) {
        sim = std::make_unique<Sim>(SimSettings{seed, 128, 0, 0, true}, gazeTestDefs());
        for (int y = 0; y < 128; ++y) {
            for (int x = 0; x < 128; ++x) {
                sim->plants().remove(CellPos{x, y, 0});
            }
        }
    }
    entt::registry& reg() { return sim->things().registry(); }
    // Standing still and looking on: `faceX` which way.
    Entity person(int x, int y) {
        const Entity p = sim->things().spawn("Human", CellPos{x, y, 0});
        (void)reg().get_or_emplace<Colonist>(p);
        reg().emplace_or_replace<Stunned>(p, Stunned{100000});
        return p;
    }
    // One that does nothing by itself: no fighter, only eyes. It looks along +x.
    Entity statue(const char* def, int x, int y) {
        const Entity m = sim->things().spawn(def, CellPos{x, y, 0});
        reg().emplace_or_replace<Faction>(m, Faction{sim->raids().factionId("Haunts")});
        Posture& way = reg().get<Posture>(m);
        way.facingX = 1.0f;
        way.facingY = 0.0f;
        return m;
    }
    Entity hunter(const char* def, int x, int y, Entity prey) {
        const Entity m = statue(def, x, y);
        Fighter& f = sim->fighters().enlist(m, "hunting");
        f.advances = true;
        f.hasGoal = true;
        const Position& p = reg().get<Position>(prey);
        f.goal = CellPos{static_cast<int>(p.x), static_cast<int>(p.y), 0};
        Hunter h;
        h.aloneSince = std::max<int64_t>(1, sim->time().seconds);
        reg().emplace_or_replace<Hunter>(m, h);
        return m;
    }
    // Its next look is of this kind, from its first eye.
    bool look(Entity m, Entity who, RayKind kind) {
        Rng rng(3);
        if (!sim->gaze().lookAt(m, {who}, rng)) {
            return false;
        }
        reg().get<Gazer>(m).eyes.back().kind = kind;
        return true;
    }
    int told(const char* what) const {
        int n = 0;
        for (const Event& e : sim->events()) {
            n += e.type == EventType::Gaze && e.message == what ? 1 : 0;
        }
        return n;
    }
    int until(const char* what, int most) {
        for (int i = 1; i <= most; ++i) {
            sim->step();
            if (told(what) > 0) {
                return i;
            }
        }
        return -1;
    }
    float hurt(Entity e) {
        float sum = 0.0f;
        for (const Injury& i : reg().get<Health>(e).injuries) {
            sum += i.severity;
        }
        return sum;
    }
    void steps(int n) {
        for (int i = 0; i < n; ++i) {
            sim->step();
        }
    }
};

const GazeSpec& gazeTestSpec(GazeScene& s, Entity m) {
    const GazeSpec* spec = s.sim->gaze().specOf(m);
    CHECK(spec != nullptr);
    return *spec;
}

}  // namespace

TEST_CASE("Gaze: an eye shows where it will look, and burns whoever stays there") {
    GazeScene s;
    const Entity man = s.person(50, 40);
    const Entity m = s.statue("Onlooker", 40, 40);
    s.sim->step();
    CHECK(gazeTestSpec(s, m).eyes.size() == 9);
    CHECK(s.sim->gaze().sees(m, man));
    GAZE_REQUIRE(s.look(m, man, RayKind::Burn));
    const int aim = s.until("beam", 60);
    CHECK(aim == gazeTestSpec(s, m).aimSteps);
    CHECK(s.hurt(man) == 0.0f);  // nothing before it burns
    CHECK(s.until("hit", 5) > 0);
    CHECK(s.hurt(man) > 0.0f);
    const float once = s.hurt(man);
    s.steps(3);
    CHECK(s.hurt(man) < once * 1.8f);  // once a look, whatever burns on by itself
    s.steps(20);
    CHECK(s.sim->gaze().of(m)->eyes.empty());
    CHECK(s.sim->gaze().hits() == 1);
}

TEST_CASE("Gaze: who runs across it gets away, who runs straight away from it doesn't") {
    for (const bool across : {true, false}) {
        GazeScene s;
        const Entity man = s.person(50, 40);
        const Entity m = s.statue("Onlooker", 40, 40);
        s.sim->step();
        GAZE_REQUIRE(s.look(m, man, RayKind::Burn));
        for (int i = 0; i < 60; ++i) {
            Position& p = s.reg().get<Position>(man);
            (across ? p.y : p.x) += 7.0f / 30.0f;  // seven metres a second: somebody who means it
            s.sim->step();
        }
        CAPTURE(across);
        CHECK(s.sim->gaze().hits() == (across ? 0u : 1u));
    }
}

TEST_CASE("Gaze: a wall is in its way, before it looks and while it burns") {
    GazeScene s;
    const Entity man = s.person(50, 40);
    const Entity m = s.statue("Onlooker", 40, 40);
    s.sim->step();
    GAZE_REQUIRE(s.look(m, man, RayKind::Rot));
    for (int y = 36; y <= 44; ++y) {
        CHECK(s.sim->things().spawn("Wall", CellPos{47, y, 0}) != kNoEntity);
    }
    CHECK_FALSE(s.sim->gaze().sees(m, man));
    CHECK(s.until("land", 60) > 0);
    s.steps(20);
    CHECK(s.hurt(man) == 0.0f);
    s.steps(60);
    CHECK_FALSE(s.look(m, man, RayKind::Burn));
}

TEST_CASE("Gaze: each of its rays does its own harm") {
    for (int k = 0; k < kRayKinds; ++k) {
        const RayKind kind = static_cast<RayKind>(k);
        CAPTURE(rayName(kind));
        GazeScene s;
        const Entity man = s.person(49, 40);
        const Entity m = s.statue("OnlookerOld", 40, 40);
        s.sim->step();
        const float from = s.reg().get<Position>(man).x;
        GAZE_REQUIRE(s.look(m, man, kind));
        GAZE_REQUIRE(s.until("hit", 60) > 0);
        if (kind == RayKind::Cold) {
            CHECK(s.sim->frost().find(man) != nullptr);
            CHECK(s.hurt(man) == 0.0f);
        } else if (kind == RayKind::Shove) {
            CHECK(s.sim->thrown().flying(man));
            s.steps(60);
            CHECK(s.reg().get<Position>(man).x > from + 2.0f);
        } else {
            CHECK(s.hurt(man) > 3.0f);
        }
    }
}

TEST_CASE("Gaze: whoever can see it coming is warned of it") {
    GazeScene s;
    const Entity man = s.person(50, 40);
    const Entity m = s.statue("Onlooker", 40, 40);
    s.sim->step();
    GAZE_REQUIRE(s.look(m, man, RayKind::Burn));
    s.sim->step();
    std::vector<GrenadeDanger> dangers;
    s.sim->gaze().warn(dangers);
    GAZE_REQUIRE(dangers.size() == 1);
    CHECK(dangers[0].mustSee);
    CHECK(dangers[0].stepsToBlast < gazeTestSpec(s, m).aimSteps);
    CHECK(std::hypot(dangers[0].x - 50.5f, dangers[0].y - 40.5f) < 0.6f);
}

TEST_CASE("Gaze: knocked down or dead, its eyes let go") {
    GazeScene s;
    const Entity man = s.person(50, 40);
    const Entity m = s.statue("Onlooker", 40, 40);
    s.sim->step();
    GAZE_REQUIRE(s.look(m, man, RayKind::Burn));
    s.steps(5);
    s.reg().emplace_or_replace<Stunned>(m, Stunned{60});
    s.steps(50);
    CHECK(s.sim->gaze().hits() == 0);
    CHECK(s.sim->gaze().of(m)->eyes.empty());
}

TEST_CASE("Onlooker: it hangs back and looks with two eyes at once, then comes in and bites") {
    GazeScene s;
    const Entity man = s.person(54, 40);
    const Entity m = s.hunter("Onlooker", 40, 40, man);
    const GazeSpec spec = gazeTestSpec(s, m);
    int looking = 0;
    int bestAtOnce = 0;
    int bites = 0;
    float nearest = 100.0f;
    float whileLooking = 100.0f;
    std::set<int> kinds;
    std::set<int> stalks;
    for (int i = 0; i < 1500 && bites == 0; ++i) {
        if (Health& h = s.reg().get<Health>(man); !h.injuries.empty()) {
            h.injuries.clear();  // it has all day
        }
        s.sim->step();
        const Position a = s.reg().get<Position>(m);
        const Position b = s.reg().get<Position>(man);
        nearest = std::min(nearest, std::hypot(a.x - b.x, a.y - b.y));
        if (const Gazer* g = s.sim->gaze().of(m)) {
            bestAtOnce = std::max(bestAtOnce, static_cast<int>(g->eyes.size()));
            looking += g->eyes.empty() ? 0 : 1;
            if (s.sim->gaze().looks() <= 2 && !g->eyes.empty()) {
                whileLooking = std::min(whileLooking, std::hypot(a.x - b.x, a.y - b.y));
            }
            for (const GazeEye& e : g->eyes) {
                kinds.insert(static_cast<int>(e.kind));
                stalks.insert(e.stalk);
            }
        }
        for (const Event& e : s.sim->events()) {
            bites += e.type == EventType::MeleeHit && e.thing == m ? 1 : 0;
        }
    }
    CHECK(looking > 60);
    CHECK(bestAtOnce == spec.atOnce);
    CHECK(kinds.size() >= 3);
    CHECK(stalks.size() >= 3);
    CHECK(whileLooking > 3.0f);
    CHECK(nearest < 3.2f);
    CHECK(bites > 0);
}

TEST_CASE("Onlooker: three sizes of one body, each with its own eyes, and hides that stay the same") {
    GazeScene s;
    const Def& young = s.sim->defs().get(s.sim->defs().idOf("Things", "OnlookerYoung"));
    const Def& grown = s.sim->defs().get(s.sim->defs().idOf("Things", "Onlooker"));
    const Def& old = s.sim->defs().get(s.sim->defs().idOf("Things", "OnlookerOld"));
    CHECK(young.numberAt("gaze.eyes", 2) < grown.numberAt("gaze.eyes", 2));
    CHECK(grown.numberAt("gaze.eyes", 2) < old.numberAt("gaze.eyes", 2));
    CHECK_FALSE(young.has("gaze.rot"));
    std::vector<Entity> all;
    std::set<int> hides;
    for (int i = 0; i < 24; ++i) {
        all.push_back(s.statue("OnlookerYoung", 20 + 3 * i, 20));
    }
    s.sim->step();
    Snapshot snap;
    s.sim->writeSnapshot(snap);
    for (const ThingView& v : snap.things) {
        if (std::find(all.begin(), all.end(), v.id) != all.end()) {
            hides.insert(v.animalLook.variant % 5);
        }
    }
    CHECK(hides.size() == 5);
}

TEST_CASE("Onlooker: a game saved while it looks goes on the same") {
    GazeScene s;
    const Entity man = s.person(54, 40);
    const Entity m = s.hunter("Onlooker", 40, 40, man);
    int i = 0;
    for (; i < 900 && (s.sim->gaze().of(m) == nullptr || s.sim->gaze().of(m)->eyes.empty()); ++i) {
        s.sim->step();
    }
    GAZE_REQUIRE(i < 900);
    for (const int more : {4, 22, 12, 200}) {  // it aims, it burns, it has burnt, it is after them
        s.steps(more);
        SaveLoadResult loaded = loadSim(saveSim(*s.sim), gazeTestDefs());
        CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
        GAZE_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == s.sim->stateHash());
        for (int k = 0; k < 30; ++k) {
            loaded.sim->step();
        }
        GazeScene& same = s;
        same.steps(30);
        CHECK(loaded.sim->stateHash() == s.sim->stateHash());
    }
}
