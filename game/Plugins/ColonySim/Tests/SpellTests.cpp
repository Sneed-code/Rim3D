// Fireball, Thunderbolt and the two rules every spell shares: the weapon goes away for a cast and comes back, and whoever can see a
// charged attack coming gets clear of it (sneed 2026-12-24, docs/design/abilities.md).

#include "ColonySim/Abilities.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Lightning.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define SPELL_REQUIRE(...)                                   \
    do {                                                     \
        const bool spellOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(spellOk, #__VA_ARGS__);                \
        if (!spellOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> spellTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct SpellScene {
    std::unique_ptr<Sim> sim;
    Entity caster = kNoEntity;

    Entity spawn(const char* def, float x, float y) {
        const Entity e = sim->things().spawn(def, CellPos{static_cast<int>(x), static_cast<int>(y), 0}, 1);
        if (e != kNoEntity && !sim->things().registry().all_of<Footprint>(e)) {
            Position& p = sim->things().registry().get<Position>(e);
            p.x = x;
            p.y = y;
        }
        return e;
    }
    float ground(float x, float y) const { return sim->map().heightAt(x, y); }
    void order(AbilityAction action, const char* key, float ax, float ay, float az = -1.0e9f, Entity lock = kNoEntity) {
        AbilityCommand c;
        c.action = action;
        c.pawn = caster;
        c.key = key;
        c.target = lock;
        c.aimX = ax;
        c.aimY = ay;
        c.aimZ = az < -1.0e8f ? ground(ax, ay) : az;
        sim->submit(c);
    }
    int until(EventType type, const char* what, int most, Event* found = nullptr) {
        for (int i = 1; i <= most; ++i) {
            sim->step();
            for (const Event& e : sim->events()) {
                if (e.type == type && (what == nullptr || e.message == what)) {
                    if (found != nullptr) {
                        *found = e;
                    }
                    return i;
                }
            }
        }
        return -1;
    }
    float hurt(Entity e) const {
        float sum = 0.0f;
        for (const Injury& i : sim->things().registry().get<Health>(e).injuries) {
            sum += i.severity;
        }
        return sum;
    }
    template <typename T>
    bool has(Entity e) const {
        return sim->things().registry().all_of<T>(e);
    }
    void steps(int n) {
        for (int i = 0; i < n; ++i) {
            sim->step();
        }
    }
};

SpellScene spellTestScene(uint64_t seed = 7) {
    SpellScene s;
    s.sim = std::make_unique<Sim>(SimSettings{seed, 128, 0, 0, true}, spellTestDefs());
    s.sim->spares().friends = false;  // the people struck here are colonists
    for (int y = 0; y < 128; ++y) {
        for (int x = 0; x < 128; ++x) {
            s.sim->plants().remove(CellPos{x, y, 0});
        }
    }
    s.caster = s.spawn("Human", 40.5f, 40.5f);
    (void)s.sim->things().registry().get_or_emplace<Colonist>(s.caster);
    s.sim->step();
    s.sim->submit(DraftCommand{s.caster, true});
    s.order(AbilityAction::Grant, "Fireball", 0, 0);
    s.order(AbilityAction::Grant, "Thunderbolt", 0, 0);
    s.sim->step();
    return s;
}

// Stands there drafted, looking at the caster (or away).
Entity spellTestWatcher(SpellScene& s, float x, float y, bool looks) {
    const Entity e = s.spawn("Human", x, y);
    (void)s.sim->things().registry().get_or_emplace<Colonist>(e);
    s.sim->submit(DraftCommand{e, true});
    s.sim->step();
    Posture& p = s.sim->things().registry().get<Posture>(e);
    p.facingX = looks ? -1.0f : 1.0f;
    p.facingY = 0.0f;
    return e;
}

Entity spellTestArm(SpellScene& s, Entity pawn, const char* weapon) {
    const Entity gun = s.spawn(weapon, 41.5f, 41.5f);
    CHECK(gun != kNoEntity);
    CHECK(s.sim->combat().equip(pawn, gun));
    return gun;
}

}  // namespace

TEST_CASE("Fireball: swells in the hand, is held two seconds at most, and burns what it comes down on") {
    SpellScene s = spellTestScene();
    const Entity foe = s.spawn("Human", 60.5f, 40.5f);
    const float mana = s.sim->abilities().state(s.caster)->mana;
    s.order(AbilityAction::Cast, "Fireball", 60.5f, 40.5f);
    s.sim->step();
    SPELL_REQUIRE(s.sim->spells().castOf(s.caster) != nullptr);
    CHECK(s.sim->abilities().state(s.caster)->mana < mana - 38.0f);
    const int full = s.until(EventType::Spell, "full", 90);
    CHECK(full > 40);
    CHECK(full < 60);
    Snapshot snap;
    s.sim->writeSnapshot(snap);
    SPELL_REQUIRE(snap.spellCasts.size() == 1);
    CHECK(snap.spellCasts[0].power == doctest::Approx(1.0f));
    CHECK(snap.spellCasts[0].ball > 0.2f);
    const int thrown = s.until(EventType::Spell, "throw", 90);
    CHECK(thrown >= 58);
    CHECK(thrown <= 62);  // it goes whether they like it or not
    Event burst;
    SPELL_REQUIRE(s.until(EventType::Spell, "burst", 120, &burst) > 0);
    CHECK(std::hypot(burst.x - 60.5f, burst.y - 40.5f) < 1.2f);
    CHECK(burst.amount == doctest::Approx(1.0f));
    s.steps(2);
    CHECK(s.hurt(foe) > 12.0f);
    CHECK(s.sim->fire().count() > 0);
    CHECK(s.sim->abilities().state(s.caster)->known.at("Fireball") > 700);
    CHECK(s.sim->spells().balls().empty());
}

TEST_CASE("Fireball: let go early it is smaller; put out it costs nothing; a stun loses it") {
    SpellScene s = spellTestScene();
    s.order(AbilityAction::Cast, "Fireball", 58.5f, 40.5f);
    s.steps(16);
    s.order(AbilityAction::Release, "Fireball", 58.5f, 40.5f);
    Event burst;
    SPELL_REQUIRE(s.until(EventType::Explosion, nullptr, 150, &burst) > 0);
    CHECK(burst.amount < 2.9f);
    CHECK(burst.amount > 1.4f);

    s.order(AbilityAction::Options, "", 0, 0);
    AbilityCommand free;
    free.action = AbilityAction::Options;
    free.y = 1.0f;  // no waiting
    s.sim->submit(free);
    s.steps(3);
    float mana = s.sim->abilities().state(s.caster)->mana;
    s.order(AbilityAction::Cast, "Fireball", 58.5f, 40.5f);
    s.steps(20);
    s.order(AbilityAction::PutOut, "Fireball", 0, 0);
    s.steps(2);
    CHECK(s.sim->spells().castOf(s.caster) == nullptr);
    CHECK(s.sim->abilities().state(s.caster)->mana >= mana - 0.1f);

    mana = s.sim->abilities().state(s.caster)->mana;
    s.order(AbilityAction::Cast, "Fireball", 58.5f, 40.5f);
    s.steps(20);
    s.sim->things().registry().emplace_or_replace<Stunned>(s.caster, Stunned{20});
    s.steps(2);
    CHECK(s.sim->spells().castOf(s.caster) == nullptr);
    CHECK(s.sim->spells().balls().empty());
    CHECK(s.sim->abilities().state(s.caster)->mana < mana - 35.0f);
}

TEST_CASE("Fireball: the way shown is the way it flies, over a low wall too") {
    SpellScene s = spellTestScene();
    for (const float tx : {46.5f, 55.5f, 68.5f}) {
        const SpellNumbers& n = *s.sim->spells().numbers("Fireball");
        const ThrowPath p = s.sim->spells().path(s.caster, n, 1.0f, tx, 47.5f, s.ground(tx, 47.5f), false, kNoEntity);
        CHECK(p.reaches);
        CHECK(p.lands);
        CHECK(std::hypot(p.x - tx, p.y - 47.5f) < 0.8f);
        float top = 0.0f;
        for (const ThrowPath::Point& q : p.points) {
            top = std::max(top, q.z - s.ground(q.x, q.y));
        }
        CHECK(top > (tx > 50.0f ? 2.4f : 1.5f));  // a lob
        CHECK(p.speed < 24.1f);
    }
    // Far beyond an arm's reach: as far as it goes that way.
    const ThrowPath far = s.sim->spells().path(s.caster, *s.sim->spells().numbers("Fireball"), 1.0f, 125.5f, 40.5f, s.ground(125, 40), false, kNoEntity);
    CHECK_FALSE(far.reaches);
    CHECK(far.metres > 30.0f);
}

TEST_CASE("Thunderbolt: two seconds, the spot stays where it was called, and it hits hard") {
    SpellScene s = spellTestScene();
    const Entity foe = s.spawn("Human", 60.5f, 40.5f);
    const Entity near = s.spawn("Human", 60.5f, 46.5f);
    s.order(AbilityAction::Cast, "Thunderbolt", 60.5f, 40.5f);
    s.sim->step();
    SPELL_REQUIRE(s.sim->spells().castOf(s.caster) != nullptr);
    s.order(AbilityAction::Aim, "Thunderbolt", 70.5f, 50.5f);  // looking elsewhere meanwhile
    s.sim->things().registry().get<Position>(s.caster).x += 3.0f;  // and walking
    Event bolt;
    const int took = s.until(EventType::LightningStrike, nullptr, 100, &bolt);
    CHECK(took >= 57);
    CHECK(took <= 61);
    CHECK(bolt.x == doctest::Approx(60.5f));
    CHECK(bolt.y == doctest::Approx(40.5f));
    s.sim->step();
    CHECK(s.hurt(foe) > 25.0f);
    CHECK((s.sim->things().registry().get<Health>(foe).dead || s.has<Stunned>(foe)));
    CHECK(s.hurt(near) == doctest::Approx(0.0f));
}

TEST_CASE("Thunderbolt: not under a roof, not out of reach; machines are hurt more and stop") {
    SpellScene s = spellTestScene();
    const AbilityDef& a = *s.sim->abilities().find("Thunderbolt");
    std::string why;
    int level = 0;
    CHECK(s.sim->spells().canStrike(s.caster, a, 50.5f, 40.5f, s.ground(50, 40), level, why));
    const_cast<Map&>(s.sim->map()).setThickRoof(CellPos{50, 40, 0}, true);
    CHECK_FALSE(s.sim->spells().canStrike(s.caster, a, 50.5f, 40.5f, s.ground(50, 40), level, why));
    CHECK(why == "there's a roof over that spot");
    CHECK_FALSE(s.sim->spells().canStrike(s.caster, a, 100.5f, 40.5f, s.ground(100, 40), level, why));

    const Entity machine = s.spawn("Mech_Lancer", 60.5f, 40.5f);
    if (machine != kNoEntity) {
        s.order(AbilityAction::Cast, "Thunderbolt", 60.5f, 40.5f);
        // It would step out from under it: hold it there.
        for (int i = 0; i < 100; ++i) {
            Position& p = s.sim->things().registry().get<Position>(machine);
            p.x = 60.5f;
            p.y = 40.5f;
            s.sim->step();
            if (std::any_of(s.sim->events().begin(), s.sim->events().end(), [](const Event& e) { return e.type == EventType::LightningStrike; })) {
                break;
            }
        }
        s.sim->step();
        const bool dead = s.sim->things().registry().get<Health>(machine).dead;
        CHECK((dead || s.has<Stunned>(machine)));
        CHECK((dead || s.hurt(machine) > 25.0f));
    }
}

TEST_CASE("Free hands: the weapon goes away for a cast and the same one comes back") {
    SpellScene s = spellTestScene();
    const Entity gun = spellTestArm(s, s.caster, "Gun_AssaultRifle");
    const auto& gear = [&]() -> const Gear& { return s.sim->things().registry().get<Gear>(s.caster); };
    SPELL_REQUIRE(gear().weapon == gun);
    s.order(AbilityAction::Cast, "Fireball", 58.5f, 40.5f);
    s.steps(2);
    Snapshot snap;
    s.sim->writeSnapshot(snap);
    const ThingView* view = nullptr;
    for (const ThingView& p : snap.things) {
        view = p.id == s.caster ? &p : view;
    }
    SPELL_REQUIRE(view != nullptr);
    CHECK(view->hands == 1);
    SPELL_REQUIRE(s.until(EventType::Spell, "charge", 40) > 0);  // nothing burns in a hand that holds a rifle
    CHECK(gear().weapon == kNoEntity);
    CHECK(std::find(gear().stowed.begin(), gear().stowed.end(), gun) != gear().stowed.end());
    std::string why;
    CHECK_FALSE(s.sim->combat().switchWeapon(s.caster, WeaponSlot::Primary, &why));
    s.steps(20);
    s.order(AbilityAction::Release, "Fireball", 58.5f, 40.5f);
    SPELL_REQUIRE(s.until(EventType::Spell, "away", 40) > 0);
    s.steps(45);
    CHECK(gear().weapon == gun);
    CHECK_FALSE(s.has<HandsFree>(s.caster));
    CHECK_FALSE(s.sim->combat().switching(s.caster));
}

TEST_CASE("Getting clear: who sees a fireball aimed at them runs, who looks away doesn't") {
    for (const bool looks : {true, false}) {
        SpellScene s = spellTestScene();
        const Entity target = spellTestWatcher(s, 58.5f, 40.5f, looks);
        const Position from = s.sim->things().registry().get<Position>(target);
        s.order(AbilityAction::Cast, "Fireball", 58.5f, 40.5f);
        float farthest = 0.0f;
        for (int i = 0; i < 115; ++i) {
            s.sim->step();
            const Position& now = s.sim->things().registry().get<Position>(target);
            farthest = std::max(farthest, std::hypot(now.x - from.x, now.y - from.y));
        }
        CAPTURE(looks);
        if (looks) {
            CHECK(farthest > 3.5f);
        } else {
            CHECK(farthest < 1.0f);
        }
    }
}

TEST_CASE("Getting clear: someone at work leaves the spot lightning is about to strike, then goes back to work") {
    SpellScene s = spellTestScene();
    const Entity worker = s.spawn("Human", 58.5f, 40.5f);
    (void)s.sim->things().registry().get_or_emplace<Colonist>(worker);
    (void)s.sim->things().registry().get_or_emplace<Worker>(worker);
    s.sim->step();
    const Position from = s.sim->things().registry().get<Position>(worker);
    s.order(AbilityAction::Cast, "Thunderbolt", from.x, from.y);
    bool ran = false;
    for (int i = 0; i < 62; ++i) {
        s.sim->step();
        ran = ran || s.has<GettingClear>(worker);
    }
    CHECK(ran);
    CHECK_FALSE(s.has<Fighter>(worker));
    s.steps(90);
    CHECK_FALSE(s.has<GettingClear>(worker));
}

TEST_CASE("Spells: a saved game goes on the same") {
    SpellScene s = spellTestScene();
    spellTestArm(s, s.caster, "Gun_AssaultRifle");
    (void)spellTestWatcher(s, 58.5f, 40.5f, true);
    s.order(AbilityAction::Cast, "Fireball", 58.5f, 40.5f);
    for (const int more : {8, 22, 45}) {  // the weapon half away, the fire half grown, the ball in the air
        s.steps(more);
        if (more == 22) {
            s.order(AbilityAction::Release, "Fireball", 58.5f, 40.5f);
        }
        SaveLoadResult loaded = loadSim(saveSim(*s.sim), spellTestDefs());
        CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
        SPELL_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == s.sim->stateHash());
        for (int i = 0; i < 4; ++i) {
            s.sim->step();
            loaded.sim->step();
        }
        CHECK(loaded.sim->stateHash() == s.sim->stateHash());
    }
    SaveLoadResult loaded = loadSim(saveSim(*s.sim), spellTestDefs());
    SPELL_REQUIRE(loaded.sim != nullptr);
    s.steps(120);
    for (int i = 0; i < 120; ++i) {
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == s.sim->stateHash());
}

TEST_CASE("Lightning's shape: one channel from the cloud to the spot, branches that never reach the ground") {
    for (uint64_t seed = 1; seed <= 60; ++seed) {
        const BoltShape bolt = lightningBolt(seed, 320.0f, 60.0f);
        CHECK(bolt.strands.size() > 8);
        const BoltStrand& channel = bolt.strands.front();
        CHECK(channel.depth == 0);
        CHECK(channel.points.front().z == doctest::Approx(320.0f));
        CHECK(std::hypot(channel.points.back().x, channel.points.back().y) < 0.01f);
        CHECK(channel.points.back().z == doctest::Approx(0.0f));
        size_t points = 0;
        for (const BoltStrand& s : bolt.strands) {
            points += s.points.size();
            if (s.depth > 0) {
                CHECK(s.points.back().z > 1.5f);
                CHECK(s.points.back().width < 0.01f);
            }
        }
        CHECK(points > 300);
        CHECK(points < 9000);  // drawn again every frame it is lit
        const BoltShape same = lightningBolt(seed, 320.0f, 60.0f);
        CHECK(same.strands.size() == bolt.strands.size());
        CHECK(same.strands.back().points.back().x == bolt.strands.back().points.back().x);
    }
}

TEST_CASE("Lightning's style: every bolt its own, by one rule from its seed") {
    int strokes[7] = {};
    int bare = 0;
    int thick = 0;
    int glowing = 0;
    for (uint64_t seed = 1; seed <= 400; ++seed) {
        const BoltStyle a = boltStyle(seed);
        const BoltStyle b = boltStyle(seed);
        CHECK(a.rough == b.rough);
        CHECK(a.hue == b.hue);
        CHECK(a.strokes >= 1);
        CHECK(a.strokes <= 6);
        CHECK(a.lean <= 1.0f);
        ++strokes[std::clamp(a.strokes, 0, 6)];
        bare += a.forks < 0.7f ? 1 : 0;
        thick += a.forks > 1.4f ? 1 : 0;
        glowing += a.burnsOn > 0.0f ? 1 : 0;
    }
    for (int n = 1; n <= 5; ++n) {
        CHECK(strokes[n] > 0);
    }
    CHECK(bare > 40);
    CHECK(thick > 40);
    CHECK(glowing > 80);
    // More forks in the style, more strands in the bolt.
    BoltStyle few;
    few.forks = 0.35f;
    BoltStyle many;
    many.forks = 2.0f;
    CHECK(lightningBolt(7, 320.0f, 60.0f, many).strands.size() > 2 * lightningBolt(7, 320.0f, 60.0f, few).strands.size());
}
