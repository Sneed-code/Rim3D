// Blizzard (sneed 2026-12-30, docs/design/abilities.md "Blizzard"): how cold, how slow, who is hurt, and that it all thaws.

#include "ColonySim/Abilities.h"
#include "ColonySim/Blizzard.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Thrown.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define BLIZZARD_REQUIRE(...)                                   \
    do {                                                    \
        const bool blizzardOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(blizzardOk, #__VA_ARGS__);                \
        if (!blizzardOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> blizzardTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct BlizzardScene {
    std::unique_ptr<Sim> sim;
    Entity caster = kNoEntity;

    explicit BlizzardScene(float x = 40.5f, float y = 40.5f) {
        sim = std::make_unique<Sim>(SimSettings{7, 128, 0, 0, true}, blizzardTestDefs());
        sim->spares().friends = false;  // the people struck here are colonists
        for (int cy = 0; cy < 128; ++cy) {
            for (int cx = 0; cx < 128; ++cx) {
                sim->plants().remove(CellPos{cx, cy, 0});
            }
        }
        caster = spawn("Human", x, y);
        (void)reg().get_or_emplace<Colonist>(caster);
        sim->step();
        sim->submit(DraftCommand{caster, true});
        for (const char* key : {"Blizzard", "TimeStop"}) {
            order(AbilityAction::Grant, key, 0, 0);
        }
        sim->step();
        put(caster, x, y);
    }
    entt::registry& reg() const { return sim->things().registry(); }
    void put(Entity e, float x, float y) const {
        reg().get<Position>(e).x = x;
        reg().get<Position>(e).y = y;
    }
    Entity spawn(const char* def, float x, float y) const {
        const Entity e = sim->things().spawn(def, CellPos{static_cast<int>(x), static_cast<int>(y), 0}, 1);
        CHECK(e != kNoEntity);
        if (e != kNoEntity && !reg().all_of<Footprint>(e)) {
            put(e, x, y);
        }
        return e;
    }
    Entity stand(float x, float y) const {
        const Entity e = spawn("Human", x, y);
        (void)reg().get_or_emplace<Colonist>(e);
        sim->submit(DraftCommand{e, true});
        sim->step();
        put(e, x, y);
        reg().get<Posture>(e).facingX = 1.0f;
        reg().get<Posture>(e).facingY = 0.0f;
        return e;
    }
    void order(AbilityAction action, const char* key, float ax, float ay, float az = -1.0e9f, Entity lock = kNoEntity, bool open = false) const {
        AbilityCommand c;
        c.action = action;
        c.pawn = caster;
        c.key = key;
        c.target = lock;
        c.aimX = ax;
        c.aimY = ay;
        c.aimZ = az > -1.0e8f ? az : action == AbilityAction::Grant ? 0.0f : sim->map().heightAt(ax, ay);
        c.open = open;
        sim->submit(c);
    }
    int until(const char* what, int most, Event* found = nullptr) const {
        for (int i = 1; i <= most; ++i) {
            sim->step();
            for (const Event& e : sim->events()) {
                if (e.type == EventType::Spell && e.message == what) {
                    if (found != nullptr) {
                        *found = e;
                    }
                    return i;
                }
            }
        }
        return -1;
    }
    void steps(int n) const {
        for (int i = 0; i < n; ++i) {
            sim->step();
        }
    }
    float hurt(Entity e, const char* hediff = nullptr) const {
        float sum = 0.0f;
        for (const Injury& i : reg().get<Health>(e).injuries) {
            sum += hediff == nullptr || sim->defs().get(i.hediff).defName() == hediff ? i.severity : 0.0f;
        }
        return sum;
    }
    const Position& at(Entity e) const { return reg().get<Position>(e); }
    // Those stay where they are however much they would like to leave.
    void hold(int n, std::initializer_list<Entity> who) const {
        std::vector<Position> spots;
        for (const Entity e : who) {
            spots.push_back(reg().get<Position>(e));
        }
        for (int i = 0; i < n; ++i) {
            size_t k = 0;
            for (const Entity e : who) {
                put(e, spots[k].x, spots[k].y);
                ++k;
            }
            sim->step();
        }
    }
    float slow(Entity e) const {
        const Chilled* c = sim->blizzards().find(e);
        return c != nullptr ? c->slow : 0.0f;
    }
    // Goes on the same after a save.
    bool sameAfterSave(int more) const {
        SaveLoadResult loaded = loadSim(saveSim(*sim), blizzardTestDefs());
        CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
        if (loaded.sim == nullptr) {
            return false;
        }
        bool same = loaded.sim->stateHash() == sim->stateHash();
        for (int i = 0; i < more; ++i) {
            sim->step();
            loaded.sim->step();
        }
        same = same && loaded.sim->stateHash() == sim->stateHash();
        return same;
    }
};

}  // namespace

TEST_CASE("Blizzard: a second to call, fifty below inside, a twentieth slower every second, and all of it gone ten seconds after") {
    BlizzardScene s;
    const Entity in = s.stand(56.5f, 40.5f);
    const Entity out = s.stand(56.5f, 50.5f);
    const float mana = s.sim->abilities().state(s.caster)->mana;
    s.order(AbilityAction::Cast, "Blizzard", 55.5f, 40.5f);
    const int opens = s.until("open", 60);
    CHECK(opens >= 28);
    CHECK(opens <= 36);
    CHECK(s.sim->abilities().state(s.caster)->mana < mana - 33.0f);
    BLIZZARD_REQUIRE(s.sim->blizzards().storms().size() == 1);
    CHECK(s.sim->blizzards().storms()[0].radius == doctest::Approx(5.0f));
    CHECK(s.sim->blizzards().storms()[0].high > 6.0f);
    CHECK(s.sim->temperature().temperatureAt(CellPos{56, 40, 0}) == doctest::Approx(-50.0f));
    CHECK(s.sim->temperature().temperatureAt(CellPos{56, 50, 0}) > -45.0f);
    s.hold(149, {in, out});
    CHECK(s.slow(in) == doctest::Approx(0.25f).epsilon(0.03));
    CHECK(s.sim->blizzards().moveFactor(in) < 0.80f * s.sim->blizzards().moveFactor(out));
    CHECK(s.slow(out) == doctest::Approx(0.0f));
    CHECK(s.sameAfterSave(40));
    s.hold(105, {in, out});
    const float most = s.slow(in);
    CHECK(most == doctest::Approx(0.50f).epsilon(0.04));
    CHECK(s.hurt(in) > 4.0f);  // light: ten small bites
    CHECK(s.hurt(in) < 24.0f);
    CHECK_FALSE(s.reg().get<Health>(in).dead);
    CHECK(s.hurt(out) == doctest::Approx(0.0f));
    s.hold(12, {in, out});
    CHECK_FALSE(s.sim->blizzards().storms()[0].blows());
    CHECK(s.sim->temperature().temperatureAt(CellPos{56, 40, 0}) > -45.0f);
    // It thaws evenly: half of it after five seconds.
    s.hold(150, {in, out});
    CHECK(s.slow(in) == doctest::Approx(0.5f * most).epsilon(0.10));
    CHECK(s.sameAfterSave(40));
    s.hold(115, {in, out});
    CHECK(s.slow(in) == doctest::Approx(0.0f));
    CHECK(s.sim->blizzards().chilled().empty());
    s.hold(20, {in, out});
    CHECK(s.sim->blizzards().storms().empty());
}

TEST_CASE("Blizzard: whoever gets out thaws at once, whoever goes back in gets colder again") {
    BlizzardScene s;
    const Entity in = s.stand(54.5f, 40.5f);
    s.order(AbilityAction::Cast, "Blizzard", 54.5f, 40.5f);
    BLIZZARD_REQUIRE(s.until("open", 60) > 0);
    s.hold(120, {in});
    const float cold = s.slow(in);
    CHECK(cold > 0.18f);
    s.put(in, 54.5f, 52.5f);
    s.hold(60, {in});
    CHECK(s.slow(in) == doctest::Approx(0.8f * cold).epsilon(0.03));
    s.put(in, 54.5f, 40.5f);
    s.hold(60, {in});
    CHECK(s.slow(in) == doctest::Approx(0.8f * cold + 0.1f).epsilon(0.04));
}

TEST_CASE("Blizzard: friend and foe get cold; the ice only hurts whom the switch doesn't spare, machines hardly, its caster never") {
    BlizzardScene s;
    s.sim->spares().friends = true;
    const Entity mate = s.stand(45.5f, 41.5f);
    const Entity foe = s.spawn("Human", 45.5f, 39.5f);
    s.reg().emplace_or_replace<Faction>(foe, Faction{2});
    const Entity machine = s.spawn("Mech_Centipede", 46.5f, 40.5f);
    s.reg().emplace_or_replace<Faction>(machine, Faction{2});
    s.order(AbilityAction::Cast, "Blizzard", 43.5f, 40.5f);
    BLIZZARD_REQUIRE(s.until("open", 60) > 0);
    s.hold(250, {s.caster, mate, foe, machine});
    CHECK(s.slow(mate) > 0.38f);
    CHECK(s.slow(foe) > 0.38f);
    CHECK(s.slow(s.caster) > 0.38f);
    CHECK(s.hurt(mate) == doctest::Approx(0.0f));
    CHECK(s.hurt(s.caster) == doctest::Approx(0.0f));
    CHECK(s.hurt(foe) > 4.0f);
    // Of the frost alone: her own people punch it as well.
    CHECK(s.hurt(machine, "Frostbite") < 0.35f * s.hurt(foe, "Frostbite"));
}

TEST_CASE("Blizzard: walls keep it out, and it puts out fires") {
    BlizzardScene s;
    for (int y = 30; y <= 50; ++y) {
        s.spawn("Wall", 57.5f, static_cast<float>(y) + 0.5f);
    }
    const Entity in = s.stand(54.5f, 41.5f);
    const Entity sheltered = s.stand(59.0f, 40.5f);
    const CellPos burns{53, 38, 0}, far{30, 70, 0};  // two heaps of wood alight, one of them well away
    for (const CellPos c : {burns, far}) {
        (void)s.sim->things().spawn("WoodLog", c, 60);
        BLIZZARD_REQUIRE(s.sim->fire().ignite(c, 0.5f, true));
    }
    s.order(AbilityAction::Cast, "Blizzard", 55.5f, 40.5f);
    BLIZZARD_REQUIRE(s.until("open", 60) > 0);
    s.hold(150, {in, sheltered});
    CHECK(s.slow(in) > 0.2f);
    CHECK(s.slow(sheltered) == doctest::Approx(0.0f));
    CHECK(s.hurt(sheltered) == doctest::Approx(0.0f));
    CHECK(s.sim->fire().sizeAt(burns) <= 0.0f);
    CHECK(s.sim->fire().sizeAt(far) > 0.0f);
}

TEST_CASE("Blizzard: two over one spot chill no faster than one; never more than three blow at once") {
    BlizzardScene s;
    const Entity in = s.stand(56.5f, 40.5f);
    BlizzardSystem& all = const_cast<BlizzardSystem&>(s.sim->blizzards());
    const float z = s.sim->map().heightAt(56.5f, 40.5f);
    for (uint32_t i = 0; i < 4; ++i) {
        all.open(s.caster, "Blizzard", 55.5f + static_cast<float>(i), 40.5f, z, 0, 7U + i);
    }
    int blowing = 0;
    for (const Blizzard& b : all.storms()) {
        blowing += b.blows() ? 1 : 0;
    }
    CHECK(blowing == 3);
    CHECK_FALSE(all.storms()[0].blows());  // the oldest gave way
    s.hold(60, {in});
    CHECK(s.slow(in) == doctest::Approx(0.10f).epsilon(0.05));
}

TEST_CASE("Blizzard: a roof brings its cloud down low") {
    BlizzardScene s;
    BlizzardSystem& all = const_cast<BlizzardSystem&>(s.sim->blizzards());
    const_cast<Map&>(s.sim->map()).setThickRoof(CellPos{56, 40, 0}, true);
    all.open(s.caster, "Blizzard", 56.5f, 40.5f, s.sim->map().heightAt(56.5f, 40.5f), 0, 3U);
    CHECK(all.storms()[0].high < 3.0f);
}

TEST_CASE("Blizzard: it stands still while time does") {
    BlizzardScene s;
    const Entity in = s.stand(54.5f, 40.5f);
    s.order(AbilityAction::Cast, "Blizzard", 54.5f, 40.5f);
    BLIZZARD_REQUIRE(s.until("open", 60) > 0);
    s.hold(30, {in});
    const_cast<Things&>(s.sim->things()).stopFor(s.caster);
    Rng rng(5);
    const int age = s.sim->blizzards().storms()[0].age;
    const float cold = s.slow(in);
    const_cast<BlizzardSystem&>(s.sim->blizzards()).step(rng);
    CHECK(s.sim->blizzards().storms()[0].age == age);
    CHECK(s.slow(in) == doctest::Approx(cold));
}

TEST_CASE("Blizzard: one formula for the wind, the frost and how hard it blows, and nothing in it jumps") {
    CHECK(blizzard::strength(0.0f, 10.0f) == doctest::Approx(0.0f));
    CHECK(blizzard::strength(1.0f, 10.0f) == doctest::Approx(1.0f));
    CHECK(blizzard::strength(10.5f, 10.0f) == doctest::Approx(0.0f));
    CHECK(blizzard::rime(9.0f, 10.0f, 10.0f) == doctest::Approx(1.0f));
    CHECK(blizzard::rime(20.0f, 10.0f, 10.0f) == doctest::Approx(0.0f));
    for (float t = 0.0f; t < 21.0f; t += 1.0f / 60.0f) {
        CHECK(std::abs(blizzard::strength(t + 1.0f / 60.0f, 10.0f) - blizzard::strength(t, 10.0f)) < 0.06f);
        CHECK(std::abs(blizzard::rime(t + 1.0f / 60.0f, 10.0f, 10.0f) - blizzard::rime(t, 10.0f, 10.0f)) < 0.02f);
    }
    float at[3], beside[3];
    blizzard::windAt(3.5f, 0.0f, 3.0f, 5.0f, 7.0f, 2.0f, 1.0f, 9U, at);
    CHECK(at[1] > 12.0f);  // round
    CHECK(at[2] < 0.0f);   // and down
    blizzard::windAt(3.52f, 0.0f, 3.0f, 5.0f, 7.0f, 2.0f, 1.0f, 9U, beside);
    CHECK(std::abs(at[1] - beside[1]) < 0.5f);
    blizzard::windAt(6.5f, 0.0f, 1.0f, 5.0f, 7.0f, 2.0f, 1.0f, 9U, at);
    CHECK(at[0] == doctest::Approx(0.0f));
    CHECK(at[1] == doctest::Approx(0.0f));
}
