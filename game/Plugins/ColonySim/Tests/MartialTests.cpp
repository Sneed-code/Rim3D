// Martial arts, the one pushing rule, what spells spare and the master menu (sneed 2026-12-29, docs/design/martial-arts.md, pushing.md,
// ability-tuning.md).

#include "ColonySim/Abilities.h"
#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Martial.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Push.h"
#include "ColonySim/Random.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Surge.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#define MARTIAL_REQUIRE(...)                                   \
    do {                                                       \
        const bool martialOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(martialOk, #__VA_ARGS__);                \
        if (!martialOk) {                                      \
            return;                                            \
        }                                                      \
    } while (0)

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> martialTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct MartialScene {
    std::unique_ptr<Sim> sim;
    Entity hero = kNoEntity;

    explicit MartialScene(const char* weapon = "Melee_Longsword") {
        sim = std::make_unique<Sim>(SimSettings{11, 128, 0, 0, true}, martialTestDefs());
        for (int y = 0; y < 128; ++y) {
            for (int x = 0; x < 128; ++x) {
                sim->plants().remove(CellPos{x, y, 0});
            }
        }
        hero = put("Human", 40.5f, 40.5f);
        (void)reg().get_or_emplace<Colonist>(hero);
        sim->step();
        sim->submit(DraftCommand{hero, true});
        if (weapon != nullptr) {
            sim->combat().equip(hero, sim->things().make(sim->defs().idOf("Things", weapon)));
        }
        for (const char* a : {"Dash", "HeroicLeap", "Whirlwind", "SteelWindStrike"}) {
            send(AbilityAction::Grant, a, 0.0f, 0.0f);
        }
        steps(3);
    }
    entt::registry& reg() const { return sim->things().registry(); }
    Entity put(const char* def, float x, float y) const {
        const Entity e = sim->things().spawn(def, CellPos{static_cast<int>(x), static_cast<int>(y), 0}, 1);
        CHECK(e != kNoEntity);
        if (e != kNoEntity && !reg().all_of<Footprint>(e)) {
            reg().get<Position>(e).x = x;
            reg().get<Position>(e).y = y;
        }
        return e;
    }
    // An enemy who stands with his back to it all, so that he neither blocks nor runs.
    Entity foe(float x, float y, const char* def = "Human") const {
        const Entity e = put(def, x, y);
        sim->submit(SetFactionCommand{e, 3});
        sim->step();
        reg().get<Position>(e).x = x;
        reg().get<Position>(e).y = y;
        return e;
    }
    Entity mate(float x, float y) const {
        const Entity e = put("Human", x, y);
        (void)reg().get_or_emplace<Colonist>(e);
        sim->submit(DraftCommand{e, true});
        sim->step();
        reg().get<Position>(e).x = x;
        reg().get<Position>(e).y = y;
        return e;
    }
    void wallAt(int x, int y0, int y1, const char* stuff) const {
        for (int y = y0; y <= y1; ++y) {
            const Entity w = sim->things().spawn("Wall", CellPos{x, y, 0});
            const DefId of = sim->defs().idOf("Things", stuff);
            reg().emplace_or_replace<BuiltOf>(w, BuiltOf{of});
            const int hp = sim->construction().maxHitPoints(sim->defs().idOf("Things", "Wall"), of);
            reg().emplace_or_replace<HitPoints>(w, HitPoints{hp, hp});
            sim->submit(SetFactionCommand{w, 0});
        }
        sim->step();
    }
    void send(AbilityAction action, const char* key, float ax, float ay, Entity at = kNoEntity) const {
        AbilityCommand c;
        c.action = action;
        c.pawn = hero;
        c.key = key;
        c.aimX = ax;
        c.aimY = ay;
        c.aimZ = action == AbilityAction::Cast ? sim->map().heightAt(ax, ay) + 1.0f : 0.0f;
        c.target = at;
        sim->submit(c);
    }
    void steps(int n) const {
        for (int i = 0; i < n; ++i) {
            sim->step();
        }
    }
    int until(const char* what, int most, Event* found = nullptr) const {
        for (int i = 1; i <= most; ++i) {
            sim->step();
            for (const Event& e : sim->events()) {
                if (e.type == EventType::Martial && e.message == what) {
                    if (found != nullptr) {
                        *found = e;
                    }
                    return i;
                }
            }
        }
        return -1;
    }
    float x(Entity e) const { return reg().get<Position>(e).x; }
    float y(Entity e) const { return reg().get<Position>(e).y; }
    float hurt(Entity e) const {
        float sum = 0.0f;
        for (const Injury& i : reg().get<Health>(e).injuries) {
            sum += i.severity;
        }
        return sum;
    }
    float focus() const { return sim->abilities().state(hero)->focus; }
};

}  // namespace

TEST_SUITE("martial") {

TEST_CASE("push rule: by weight, speed and poise, from a shove to straight through") {
    const PushRules r;
    PushMover m;
    m.kg = 80.0f;
    m.speed = 16.0f;
    m.force = 2.0f;
    const auto at = [&](float kg, float steady) { return push::meet(r, m, PushTarget{kg, steady, false}); };
    CHECK(at(75.0f, 1.0f).outcome == PushOutcome::Through);
    CHECK(at(75.0f, 3.0f).outcome != PushOutcome::Through);  // a man of iron poise keeps his feet
    CHECK(at(5000.0f, 1.0f).outcome == PushOutcome::Stop);
    float last = 100.0f;
    for (const float kg : {10.0f, 40.0f, 75.0f, 150.0f, 400.0f, 1500.0f}) {
        const PushResult p = at(kg, 1.0f);
        CHECK(p.speed <= last + 1e-4f);  // the heavier, the slower it goes
        CHECK(p.keeps >= 0.0f);
        CHECK(p.keeps <= 1.0f);
        last = p.speed;
    }
    float harmWeak = 0.0f, harmStrong = 0.0f;
    CHECK(push::meetFixed(r, m, 60.0f, harmWeak).outcome == PushOutcome::Through);
    CHECK(push::meetFixed(r, m, 3000.0f, harmStrong).outcome == PushOutcome::Stop);
    CHECK(harmStrong > 0.0f);  // it is harmed all the same
}

TEST_CASE("dash: three times a thrust's way, ten focus, two in a row, each back after fifteen seconds") {
    MartialScene s;
    CHECK(s.focus() == doctest::Approx(100.0f));
    s.send(AbilityAction::Cast, "Dash", 60.0f, 40.5f);
    s.steps(1);
    CHECK(s.focus() == doctest::Approx(90.0f).epsilon(0.01));
    CHECK(s.sim->martial().moves().size() == 1);
    s.steps(34);
    CHECK(s.sim->martial().moves().empty());
    CHECK(s.x(s.hero) == doctest::Approx(47.1f).epsilon(0.02));
    CHECK(s.y(s.hero) == doctest::Approx(40.5f).epsilon(0.01));
    const AbilityDef* dash = s.sim->abilities().find("Dash");
    MARTIAL_REQUIRE(dash != nullptr);
    CHECK(s.sim->abilities().chargesLeft(s.hero, *dash) == 1);
    s.send(AbilityAction::Cast, "Dash", 60.0f, 40.5f);
    s.steps(35);
    CHECK(s.x(s.hero) == doctest::Approx(53.7f).epsilon(0.02));
    CHECK(s.sim->abilities().chargesLeft(s.hero, *dash) == 0);
    s.send(AbilityAction::Cast, "Dash", 60.0f, 40.5f);
    s.steps(2);
    CHECK(s.sim->martial().moves().empty());  // a third has to wait
    s.steps(450 - 72 + 3);
    CHECK(s.sim->abilities().chargesLeft(s.hero, *dash) == 1);
    s.steps(450);
    CHECK(s.sim->abilities().chargesLeft(s.hero, *dash) == 2);
}

TEST_CASE("dash: through people of ordinary size, stopped by a giant, each struck once") {
    MartialScene s;
    const Entity one = s.foe(43.0f, 40.5f);
    const Entity two = s.foe(45.0f, 40.7f);
    s.send(AbilityAction::Cast, "Dash", 60.0f, 40.5f);
    s.steps(40);
    MESSAGE("man ", s.hurt(one), " second ", s.hurt(two), " at ", s.x(s.hero));
    CHECK(s.hurt(one) > 3.0f);
    CHECK(s.x(s.hero) > 44.0f);
    MartialScene big;
    const Entity giant = big.foe(44.5f, 40.5f, "Elephant");
    const float was = big.x(giant);
    big.send(AbilityAction::Cast, "Dash", 60.0f, 40.5f);
    Event e;
    CHECK(big.until("stopped", 30, &e) > 0);
    CHECK(std::any_of(big.sim->events().begin(), big.sim->events().end(),
                      [&](const Event& b) { return b.type == EventType::MeleeHit && b.target == giant && b.amount > 5.0f; }));  // struck all the same (its hide may turn it)
    big.steps(30);
    CHECK(big.x(big.hero) < 44.5f);
    CHECK(std::fabs(big.x(giant) - was) < 1.5f);
}

TEST_CASE("dash: breaks a wooden wall and goes through, a stone one stops it; told to spare buildings it stops short") {
    MartialScene wood;
    wood.wallAt(43, 38, 43, "WoodLog");
    wood.send(AbilityAction::Cast, "Dash", 60.0f, 40.5f);
    wood.steps(36);
    CHECK(wood.sim->map().buildingAt(CellPos{43, 40, 0}) == kNoEntity);
    CHECK(wood.x(wood.hero) > 44.0f);
    MESSAGE("through wood to ", wood.x(wood.hero));

    MartialScene stone;
    stone.wallAt(43, 38, 43, "BlocksGranite");
    const Entity w = stone.sim->map().buildingAt(CellPos{43, 40, 0});
    MARTIAL_REQUIRE(w != kNoEntity);
    const int hp = stone.reg().get<HitPoints>(w).current;
    stone.send(AbilityAction::Cast, "Dash", 60.0f, 40.5f);
    stone.steps(36);
    MARTIAL_REQUIRE(stone.reg().valid(w));
    CHECK(stone.reg().get<HitPoints>(w).current < hp);  // an attack on it too
    CHECK(stone.x(stone.hero) < 43.0f);

    MartialScene spare;
    spare.wallAt(43, 38, 43, "WoodLog");
    AbilityCommand leaves;
    leaves.action = AbilityAction::Spare;
    leaves.key = "buildings";
    leaves.open = true;
    spare.sim->submit(leaves);
    const Entity safe = spare.sim->map().buildingAt(CellPos{43, 40, 0});
    const int before = spare.reg().get<HitPoints>(safe).current;
    spare.send(AbilityAction::Cast, "Dash", 60.0f, 40.5f);
    spare.steps(36);
    MARTIAL_REQUIRE(spare.reg().valid(safe));
    CHECK(spare.reg().get<HitPoints>(safe).current == before);
    CHECK(spare.x(spare.hero) < 43.0f);
}

TEST_CASE("friends are spared unless the switch is off") {
    for (const bool on : {true, false}) {
        MartialScene s;
        s.sim->spares().friends = on;
        const Entity mate = s.mate(43.0f, 40.5f);
        s.send(AbilityAction::Cast, "Dash", 60.0f, 40.5f);
        s.steps(36);
        CAPTURE(on);
        CHECK((s.hurt(mate) > 0.5f) == !on);
        CHECK(s.x(s.hero) > 44.0f);
    }
    // The same for a spell.
    for (const bool on : {true, false}) {
        MartialScene s;
        s.sim->spares().friends = on;
        s.send(AbilityAction::Grant, "BlastWave", 0.0f, 0.0f);
        s.steps(2);
        const Entity mate = s.mate(43.0f, 40.5f);
        s.send(AbilityAction::Cast, "BlastWave", 50.0f, 40.5f);
        s.steps(90);
        CAPTURE(on);
        CHECK((s.hurt(mate) > 0.5f) == !on);
    }
}

TEST_CASE("heroic leap: up, down on them, and whoever stands round is thrown") {
    MartialScene s;
    const Entity near = s.foe(48.5f, 40.5f);
    const Entity side = s.foe(47.5f, 42.8f);
    const Entity off = s.foe(47.5f, 47.5f);
    s.send(AbilityAction::Cast, "HeroicLeap", 47.5f, 40.5f);
    s.steps(2);
    CHECK(s.focus() == doctest::Approx(80.0f).epsilon(0.01));
    CHECK(s.reg().all_of<Traverse>(s.hero));
    Event land;
    const int after = s.until("land", 90, &land);
    CHECK(after > 15);
    CHECK(land.x == doctest::Approx(47.5f).epsilon(0.03));
    CHECK(s.hurt(near) > 3.0f);
    CHECK(s.hurt(side) > 0.5f);
    CHECK((s.reg().all_of<Thrown>(side) || s.reg().all_of<KnockedDown>(side)));
    CHECK(s.hurt(off) == doctest::Approx(0.0f));
    MESSAGE("lands after ", after, " near ", s.hurt(near), " side ", s.hurt(side));
}

TEST_CASE("whirlwind: three seconds, a blow every time round to everyone in reach, two-handed weapons only") {
    MartialScene s;
    const Entity foe = s.foe(41.7f, 40.5f, "Elephant");
    s.reg().emplace_or_replace<Stunned>(foe, Stunned{1000});  // or it knocks them out of reach
    s.send(AbilityAction::Cast, "Whirlwind", 50.0f, 40.5f);
    int blows = 0, turns = 0, whirls = 0;
    for (int i = 0; i < 130; ++i) {
        s.sim->step();
        s.reg().replace<Health>(foe, Health{});  // whole again, to be struck every time
        s.sim->health().refresh(foe);
        for (const Event& e : s.sim->events()) {
            blows += e.type == EventType::MeleeHit && e.target == foe && e.thing == s.hero ? 1 : 0;
            turns += e.type == EventType::Martial && e.message == "swing" ? 1 : 0;
        }
        const MartialMove* m = s.sim->martial().moveOf(s.hero);
        whirls += m != nullptr && m->phase == MartialPhase::Go ? 1 : 0;
    }
    CHECK(whirls >= 89);
    CHECK(whirls <= 91);
    CHECK(turns >= 8);
    CHECK(blows >= 8);
    CHECK(blows <= 10);
    MartialScene knife("Melee_Knife");
    knife.send(AbilityAction::Cast, "Whirlwind", 50.0f, 40.5f);
    knife.steps(3);
    CHECK(knife.sim->martial().moves().empty());
    CHECK(knife.focus() == doctest::Approx(100.0f));
    MartialScene bare(nullptr);
    bare.send(AbilityAction::Cast, "Dash", 50.0f, 40.5f);
    bare.steps(3);
    CHECK(bare.sim->martial().moves().empty());
}

TEST_CASE("steel wind strike: from one to the next, five at most, not through walls, none out of reach") {
    MartialScene s;
    std::vector<Entity> foes;
    for (const auto& [x, y] : std::vector<std::pair<float, float>>{{43.5f, 41.0f}, {46.0f, 43.0f}, {48.5f, 40.0f}, {46.5f, 37.0f}, {43.0f, 36.0f}, {38.0f, 34.0f}, {36.0f, 45.0f}}) {
        foes.push_back(s.foe(x, y));
    }
    const Entity mate = s.mate(45.0f, 40.0f);
    const Entity far = s.foe(60.5f, 40.5f);
    s.send(AbilityAction::Cast, "SteelWindStrike", 50.0f, 40.5f);
    s.steps(2);
    CHECK(s.focus() == doctest::Approx(50.0f).epsilon(0.01));
    int cuts = 0, took = 0;
    for (int i = 0; i < 120 && !s.sim->martial().moves().empty(); ++i) {
        s.sim->step();
        ++took;
        for (const Event& e : s.sim->events()) {
            cuts += e.type == EventType::Martial && e.message == "cut" ? 1 : 0;
        }
    }
    CHECK(cuts == 5);
    CHECK(took < 70);
    CHECK(std::count_if(foes.begin(), foes.end(), [&](Entity e) { return s.hurt(e) > 0.5f; }) >= 4);
    CHECK(s.hurt(mate) == doctest::Approx(0.0f));
    CHECK(s.hurt(far) == doctest::Approx(0.0f));
    MESSAGE("five in ", took, " steps");
    MartialScene lone;
    lone.send(AbilityAction::Cast, "SteelWindStrike", 50.0f, 40.5f);
    lone.steps(3);
    CHECK(lone.sim->martial().moves().empty());
    CHECK(lone.focus() == doctest::Approx(100.0f));
}

TEST_CASE("dash: its wind blows light things aside, heavy ones less, none when switched off or told to spare") {
    const auto blown = [](bool spare, float wind, const char* what, int many) {
        MartialScene s;
        if (spare) {
            AbilityCommand leaves;
            leaves.action = AbilityAction::Spare;
            leaves.key = "buildings";
            leaves.open = true;
            s.sim->submit(leaves);
        }
        if (wind >= 0.0f) {
            s.sim->submit(AbilityTuningCommand{{AbilityTune{"Abilities/Dash/move.wind", wind}}});
        }
        const Entity left = s.sim->things().spawn(what, CellPos{43, 41, 0}, many);
        const Entity right = s.sim->things().spawn(what, CellPos{44, 39, 0}, many);
        const Entity away = s.sim->things().spawn(what, CellPos{43, 45, 0}, many);
        s.steps(2);
        const float l = s.y(left), r = s.y(right), a = s.y(away);
        s.send(AbilityAction::Cast, "Dash", 60.0f, 40.5f);
        s.steps(90);
        CHECK(s.y(away) == doctest::Approx(a));
        CHECK(s.y(left) >= l - 0.01f);  // each to its own side
        CHECK(s.y(right) <= r + 0.01f);
        return s.y(left) - l + r - s.y(right);
    };
    const float light = blown(false, -1.0f, "Steel", 1), heavy = blown(false, -1.0f, "Steel", 60);
    MESSAGE("one piece of steel ", light, " m, sixty ", heavy);
    CHECK(light > 1.5f);
    CHECK(heavy < light);
    CHECK(blown(false, 0.0f, "Steel", 1) < 0.3f);
    CHECK(blown(true, -1.0f, "Steel", 1) == doctest::Approx(0.0f));
}

TEST_CASE("heroic leap: air goes out all round, past those the blow reached, and blows things about") {
    MartialScene s;
    const Entity off = s.foe(47.5f, 45.4f);  // out of the blow, in the wave
    const Entity gone = s.foe(47.5f, 52.5f);
    const Entity thing = s.sim->things().spawn("Steel", CellPos{50, 42, 0}, 1);
    const float lay = s.x(thing);
    s.send(AbilityAction::Cast, "HeroicLeap", 47.5f, 40.5f);
    MARTIAL_REQUIRE(s.until("land", 90) > 0);
    CHECK(s.sim->surge().all().size() == 1);
    s.sim->melee().holdAttacks(off, 60);
    const float was = s.y(off);
    float most = was;
    for (int i = 0; i < 20; ++i) {
        s.sim->step();
        most = std::max(most, s.y(off));
    }
    CHECK(s.hurt(off) == doctest::Approx(0.0f));
    CHECK(s.sim->martial().moves().empty());  // up again at once
    s.steps(100);  // till it lies again
    MARTIAL_REQUIRE(s.reg().valid(thing));
    MARTIAL_REQUIRE(s.reg().all_of<Position>(thing));
    MESSAGE("man ", most - was, " m, thing ", s.x(thing) - lay, " m");
    CHECK(most > was + 0.15f);
    CHECK(s.x(thing) > lay + 0.5f);
    CHECK(s.hurt(gone) == doctest::Approx(0.0f));
}

TEST_CASE("steel wind strike: can be parried, but nothing is won by it") {
    int met = 0;
    for (int wait = 5; wait <= 13; ++wait) {
        CAPTURE(wait);
        MartialScene s;
        const Entity foe = s.foe(43.0f, 40.5f);
        s.sim->combat().equip(foe, s.sim->things().make(s.sim->defs().idOf("Things", "Melee_Longsword")));
        s.send(AbilityAction::Cast, "SteelWindStrike", 50.0f, 40.5f, foe);
        s.sim->melee().holdAttacks(foe, 60);
        s.steps(wait);
        s.reg().get<Posture>(foe).facingX = -1.0f;
        s.reg().get<Posture>(foe).facingY = 0.0f;
        s.reg().get_or_emplace<Melee>(foe).defense = MeleeDefense::None;
        const float before = s.hurt(foe);
        std::string why;
        if (!s.sim->melee().parry(foe, &why)) {
            MESSAGE("after ", wait, ": ", why);
            continue;
        }
        bool parried = false;
        for (int i = 0; i < 20 && !parried; ++i) {
            s.sim->step();
            for (const Event& e : s.sim->events()) {
                parried = parried || (e.type == EventType::MeleeParried && e.thing == foe);
            }
        }
        if (!parried) {
            MESSAGE("after ", wait, ": not met, hurt ", s.hurt(foe) - before);
            continue;
        }
        ++met;
        CHECK(s.hurt(foe) == doctest::Approx(before));
        CHECK(s.reg().get<Melee>(foe).counterUntil <= s.sim->time().steps);
        CHECK(!s.sim->melee().soulsStunned(s.hero));
        CHECK(s.sim->martial().moveOf(s.hero) != nullptr);  // it goes on
    }
    MESSAGE("parried in ", met, " of 9");
    CHECK(met >= 2);
}

TEST_CASE("focus comes back by itself and with blows that land") {
    MartialScene s;
    s.sim->abilities().states()[s.hero].focus = 10.0f;
    s.steps(60);
    CHECK(s.focus() == doctest::Approx(13.0f).epsilon(0.02));
    std::vector<Event> hits(1);
    hits[0].type = EventType::MeleeHit;
    hits[0].thing = s.hero;
    hits[0].hit = ProjectileHitKind::Pawn;
    hits[0].message = "hit";
    s.sim->martial().gain(hits, 0);
    CHECK(s.focus() == doctest::Approx(16.0f).epsilon(0.02));
}

TEST_CASE("a move under way is saved and goes on the same") {
    for (const char* a : {"Dash", "HeroicLeap", "Whirlwind", "SteelWindStrike"}) {
        CAPTURE(a);
        MartialScene s;
        (void)s.foe(43.0f, 40.5f);
        (void)s.foe(45.5f, 41.5f);
        s.sim->submit(AbilityTuningCommand{{AbilityTune{"Abilities/Dash/range", 9.0f}, AbilityTune{"Rules/PushRules/downSpeed.value", 5.0f}}});
        s.sim->spares().built = true;
        s.send(AbilityAction::Cast, a, 47.0f, 40.5f);
        s.steps(9);
        MARTIAL_REQUIRE(s.sim->martial().moves().size() == 1);
        SaveLoadResult loaded = loadSim(saveSim(*s.sim), martialTestDefs());
        MESSAGE(loaded.error);
        MARTIAL_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == s.sim->stateHash());
        CHECK(loaded.sim->spares().built);
        CHECK(loaded.sim->push().rules().downSpeed == doctest::Approx(5.0f));
        for (int i = 0; i < 80; ++i) {
            s.sim->step();
            loaded.sim->step();
        }
        CHECK(loaded.sim->stateHash() == s.sim->stateHash());
    }
}

TEST_CASE("the master menu: a knob for every number, changed while it runs, back again, as text") {
    MartialScene s;
    const AbilityTuning& t = s.sim->abilityTuning();
    CHECK(t.knobs().size() > 200);
    for (const char* key : {"Abilities/Dash/range", "Abilities/Dash/charges", "Abilities/Dash/move.force", "Abilities/Dash/move.wind", "Abilities/Dash/move.wake", "Abilities/HeroicLeap/air.reach", "Abilities/HeroicLeap/air.fling",
                            "Abilities/Whirlwind/move.turns", "Abilities/SteelWindStrike/move.speed", "Abilities/SteelWindStrike/move.strike", "Rules/ParryRules/noAnswerMoves.value", "Abilities/Fireball/mana", "Rules/MartialRules/focusMost.value",
                            "Rules/PushRules/throughShare.value", "Rules/AbilityRules/waitCheap"}) {
        CAPTURE(key);
        CHECK(t.knob(key) != nullptr);
    }
    for (const AbilityKnob& k : t.knobs()) {
        CAPTURE(k.key);
        CHECK(!k.label.empty());
        CHECK(!k.page.empty());
        CHECK(k.low <= k.usual);
        CHECK(k.high >= k.usual);
        CHECK(k.high > k.low);
        CHECK(k.step > 0.0f);
    }
    s.sim->submit(AbilityTuningCommand{{AbilityTune{"Abilities/Dash/range", 9.0f}, AbilityTune{"Abilities/Fireball/mana", 5.0f}, AbilityTune{"Rules/MartialRules/focusMost.value", 150.0f},
                                        AbilityTune{"Abilities/Nothing/range", 3.0f}}});
    s.steps(2);
    CHECK(t.changed().size() == 3);
    CHECK(s.sim->abilities().find("Dash")->range == doctest::Approx(9.0f));
    CHECK(s.sim->abilities().find("Fireball")->mana == doctest::Approx(5.0f));
    CHECK(s.sim->abilities().rules().focusMost == doctest::Approx(150.0f));
    s.send(AbilityAction::Cast, "Dash", 60.0f, 40.5f);
    s.steps(36);
    CHECK(s.x(s.hero) == doctest::Approx(49.5f).epsilon(0.02));
    std::vector<AbilityTune> back;
    std::string error;
    CHECK(abilityTuningRead(abilityTuningText(t.changed()), back, error));
    CHECK(t.tidy(back).size() == 3);
    CHECK(!abilityTuningRead("Abilities/Dash/range = far", back, error));
    // The timed parry's, on/off ones too.
    MARTIAL_REQUIRE(t.knob("Rules/ParryRules/opensRiposte.value") != nullptr);
    CHECK(t.knob("Rules/ParryRules/opensRiposte.value")->onOff);
    CHECK(t.knob("Rules/ParryRules/windowSteps.value")->step == 1.0f);
    s.sim->submit(AbilityTuningCommand{{AbilityTune{"Rules/ParryRules/windowSteps.value", 15.0f}, AbilityTune{"Rules/ParryRules/opensRiposte.value", 1.0f}, AbilityTune{"Rules/ParryRules/ai.value", 0.0f}}});
    s.steps(2);
    CHECK(s.sim->melee().parryRules().windowSteps == 15);
    CHECK(s.sim->melee().parryRules().opensRiposte);
    CHECK(!s.sim->melee().parryRules().ai);
    s.sim->submit(AbilityTuningCommand{});
    s.steps(2);
    CHECK(t.changed().empty());
    CHECK(s.sim->abilities().find("Dash")->range == doctest::Approx(6.6f));
    CHECK(s.sim->melee().parryRules().windowSteps == 9);
    CHECK(s.sim->melee().parryRules().ai);
}

}

TEST_CASE("Martial: a move stands still while time is stopped for somebody else, and goes on after") {
    MartialScene s;
    const Entity other = s.put("Human", 60.5f, 60.5f);
    s.send(AbilityAction::Cast, "Dash", 55.0f, 40.5f);
    s.steps(6);
    const MartialMove* m = s.sim->martial().moveOf(s.hero);
    CHECK(m != nullptr);
    if (m == nullptr) {
        return;
    }
    const int before = m->step;
    const MartialPhase phase = m->phase;
    Rng rng(3);
    s.sim->things().stopFor(other);
    for (int i = 0; i < 20; ++i) {
        s.sim->martial().step(rng);
    }
    m = s.sim->martial().moveOf(s.hero);
    CHECK(m != nullptr);
    CHECK((m != nullptr && m->step == before && m->phase == phase));
    s.sim->things().runOn();
    s.steps(60);
    CHECK(s.sim->martial().moveOf(s.hero) == nullptr);
    CHECK(s.reg().get<Position>(s.hero).x > 44.0f);
}
