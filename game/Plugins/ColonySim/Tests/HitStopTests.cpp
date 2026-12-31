// Hitstop (docs/design/hitstop.md): whom a blow stops, for how long, and that it costs neither of them any of their own time.
#include "ColonySim/Colonist.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/HitStop.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Melee.h"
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

namespace {

std::shared_ptr<const DefDatabase> hitStopDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

Entity hitStopPawn(Sim& sim, float x, float y, const char* weapon) {
    const Entity pawn = sim.things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    Position& pos = sim.things().registry().get<Position>(pawn);
    pos.x = x;
    pos.y = y;
    if (weapon != nullptr) {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", weapon)));
    }
    return pawn;
}

// One attacks the other once; what stood still, and when the blow was over.
struct HitStopBout {
    std::unique_ptr<Sim> sim;
    Entity a = kNoEntity;
    Entity b = kNoEntity;
    Entity player = kNoEntity;
    int hitAt = -1;   // steps from the press to the blow
    int readyAt = -1;  // to the end of its recovery
    int stillA = 0;
    int stillB = 0;
    bool moved = false;  // somebody's place or clip changed in a step they stood still for
};

struct HitStopAsk {
    const char* weapon = "Melee_Zeushammer";
    bool heavy = true;
    float strength = 1.0f;
    float playerFrom = 0.0f;  // 0: the player strikes; else somebody else does, so many metres from the player
    bool save = false;        // saved and loaded in the middle of it
};

HitStopBout hitStopBout(const HitStopAsk& ask) {
    HitStopBout o;
    o.sim = std::make_unique<Sim>(SimSettings{5, 96, 0, 0, true}, hitStopDefs());
    Sim* sim = o.sim.get();
    CHECK(sim->melee().setParryRule("ai", 0.0));
    o.a = hitStopPawn(*sim, 30.5f, 30.5f, ask.weapon);
    o.player = ask.playerFrom > 0.0f ? hitStopPawn(*sim, 30.5f, 30.5f + ask.playerFrom, "Melee_Gladius") : o.a;
    sim->things().registry().emplace<Colonist>(o.player);
    sim->jobs().addWorker(o.player);
    sim->submit(ControlPawnCommand{o.player});
    SetCombatOptionsCommand options;
    options.hitStop = ask.strength;
    sim->submit(options);
    sim->step();
    o.b = hitStopPawn(*sim, 31.9f, 30.5f, "Melee_Gladius");
    sim->submit(SetFactionCommand{o.b, 2});
    sim->things().registry().get_or_emplace<Melee>(o.b).noDefendUntil = 1'000'000'000;
    sim->things().registry().get<Posture>(o.a).facingX = 1.0f;
    sim->things().registry().get<Posture>(o.b).facingX = -1.0f;  // or it is a backstab
    MeleeCommand press;
    press.pawn = o.a;
    press.target = o.b;
    press.heavy = ask.heavy;
    sim->submit(press);
    bool saved = false;
    for (int i = 0; i < 200; ++i) {
        const auto still = [&](Entity e) { return sim->things().struckStill(e); };
        const bool sa = still(o.a);
        const bool sb = still(o.b);
        const auto place = [&](Entity e) { return sim->things().registry().get<Position>(e); };
        const Position pa = place(o.a);
        const Position pb = place(o.b);
        const auto clipAt = [&](Entity e) {
            const BodyMotion* bm = sim->things().registry().try_get<BodyMotion>(e);
            return bm != nullptr ? bm->time : 0.0f;
        };
        const float ta = clipAt(o.a);
        sim->melee().holdAttacks(o.b, 10);  // one blow, none back
        sim->step();
        for (const Event& e : sim->events()) {
            if (e.type == EventType::MeleeHit && e.thing == o.a && o.hitAt < 0) {
                CHECK(e.message == "hit");
                o.hitAt = i;
            }
        }
        o.stillA += sa ? 1 : 0;
        o.stillB += sb ? 1 : 0;
        if (sa) {
            const Position now = place(o.a);
            o.moved = o.moved || now.x != pa.x || now.y != pa.y || clipAt(o.a) != ta;
        }
        if (sb) {
            const Position now = place(o.b);
            o.moved = o.moved || now.x != pb.x || now.y != pb.y;
        }
        if (ask.save && !saved && still(o.a)) {
            saved = true;
            SaveLoadResult loaded = loadSim(saveSim(*sim), hitStopDefs());
            CHECK(loaded.sim != nullptr);
            if (loaded.sim == nullptr) {
                return o;
            }
            CHECK(loaded.sim->stateHash() == sim->stateHash());
            o.sim = std::move(loaded.sim);
            sim = o.sim.get();
            sim->submit(options);
        }
        if (o.hitAt >= 0 && sim->melee().ready(o.a) && o.readyAt < 0) {
            o.readyAt = i;
            break;
        }
    }
    return o;
}

}  // namespace

TEST_CASE("Hitstop: seconds become whole steps, by strength, never past the most") {
    HitStopRules r;
    CHECK(hitStopSteps(r, 0.06f, 1.0f) == 0);  // no def, no hitstop
    r.enabled = true;
    CHECK(hitStopSteps(r, 0.06f, 1.0f) == 2);
    CHECK(hitStopSteps(r, 0.015f, 1.0f) == 0);
    CHECK(hitStopSteps(r, 0.09f, 1.0f) == 3);
    CHECK(hitStopSteps(r, 0.09f, 0.0f) == 0);
    CHECK(hitStopSteps(r, 1.0f, 2.0f) == 5);  // `most`
    double v = 0.0;
    CHECK(setHitStopRule(r, "hammer", 0.2));
    CHECK(getHitStopRule(r, "hammer", v));
    CHECK(v == doctest::Approx(0.2));
    CHECK_FALSE(setHitStopRule(r, "noSuchNumber", 1.0));
}

TEST_CASE("Hitstop: a great hammer's heavy blow stops both, and neither loses a step of their own by it") {
    const HitStopBout with = hitStopBout({});
    HitStopAsk none;
    none.strength = 0.0f;
    const HitStopBout off = hitStopBout(none);
    CHECK(with.stillA == 3);
    CHECK(with.stillB == 3);
    CHECK_FALSE(with.moved);
    CHECK(off.stillA == 0);
    CHECK(off.stillB == 0);
    CHECK(with.hitAt == off.hitAt);
    CHECK(with.readyAt == off.readyAt + 3);  // the same recovery, begun again where it stopped
}

TEST_CASE("Hitstop: by weapon and by how hard it was swung") {
    HitStopAsk ask;
    ask.weapon = "Melee_Knife";
    CHECK(hitStopBout(ask).stillA == 0);
    ask.weapon = "Melee_Longsword";
    CHECK(hitStopBout(ask).stillA == 2);
    ask.weapon = "Melee_Gladius";
    ask.heavy = false;
    CHECK(hitStopBout(ask).stillA == 0);
}

TEST_CASE("Hitstop: other people's fights stop near the player only") {
    HitStopAsk ask;
    ask.playerFrom = 12.0f;
    HitStopBout near = hitStopBout(ask);
    CHECK(near.stillA == 3);
    CHECK(near.stillB == 3);
    CHECK_FALSE(near.sim->things().struckStill(near.player));
    ask.playerFrom = 40.0f;
    CHECK(hitStopBout(ask).stillA == 0);
}

TEST_CASE("Hitstop: saved and loaded in the middle of one") {
    HitStopAsk ask;
    const HitStopBout whole = hitStopBout(ask);
    ask.save = true;
    const HitStopBout half = hitStopBout(ask);
    CHECK(half.stillA == whole.stillA);
    CHECK(half.readyAt == whole.readyAt);
}

TEST_CASE("Hitstop: a parry pressed while held still counts from the press, and its window waits with the body") {
    HitStopBout o = hitStopBout({});
    Sim& sim = *o.sim;
    for (int i = 0; i < 60; ++i) {
        sim.melee().holdAttacks(o.b, 200);
        sim.step();
    }
    sim.things().holdStill(o.a, 3, 1);
    std::string why;
    CHECK_MESSAGE(sim.melee().parry(o.a, &why), why);
    const Melee& m = sim.things().registry().get<Melee>(o.a);
    const int64_t from = m.parry.from;
    const int64_t until = m.parry.until;
    for (int i = 0; i < 3; ++i) {
        sim.step();
    }
    CHECK(m.parry.from == from + 3);
    CHECK(m.parry.until == until + 3);
    sim.step();
    CHECK(m.parry.until == until + 3);
}

TEST_CASE("Hitstop: one body is held once for many blows, and rests before the next") {
    Sim sim(SimSettings{5, 48, 0, 0, true}, hitStopDefs());
    const Entity a = sim.things().spawn("Human", CellPos{10, 10, 0});
    Things& things = sim.things();
    things.holdStill(a, 2, 3);
    things.holdStill(a, 4, 3);  // the longer one, not both
    int held = 0;
    for (int i = 0; i < 7; ++i) {
        things.stepStruck([&](Entity) { ++held; });
        things.holdStill(a, i == 5 ? 9 : 0, 3);  // too soon
    }
    CHECK(held == 4);
    CHECK_FALSE(things.struckStill(a));
}
