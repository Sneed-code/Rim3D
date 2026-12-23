// Creatures on their own wings (sneed 2026-12-23, docs/design/flight.md) and the feral harpies (docs/design/harpies.md): the
// flight, the attacks from the air, whom they carry off, and the nests they keep.

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Health.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Nests.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define FLIGHT_REQUIRE(...)                                   \
    do {                                                      \
        const bool flightOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(flightOk, #__VA_ARGS__);                \
        if (!flightOk) {                                      \
            return;                                           \
        }                                                     \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> flightTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> flightTestSim(uint64_t seed = 7, int size = 160) {
    auto sim = std::make_unique<Sim>(SimSettings{seed, size, 0, 0, true}, flightTestDefs());
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            sim->plants().remove(CellPos{x, y, 0});
        }
    }
    return sim;
}

Entity flightTestHarpy(Sim& sim, float x, float y, const char* kind = "HarpySpear") {
    const Entity e = sim.raids().makeKeeper("HarpyFeral", kind, CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    if (e != kNoEntity) {
        Position& p = sim.things().registry().get<Position>(e);
        p.x = x;
        p.y = y;
    }
    return e;
}

// Set on whoever it finds, as a raider is.
void flightTestRouse(Sim& sim, Entity harpy, CellPos goal) {
    Fighter& f = sim.fighters().enlist(harpy, "raiding");
    f.mode = FightMode::Fight;
    f.advances = true;
    f.alert = Alert::Alerted;
    f.hasGoal = true;
    f.goal = goal;
    sim.fighters().replan(harpy);
}

Entity flightTestMan(Sim& sim, float x, float y) {
    const Entity e = sim.things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    if (e != kNoEntity) {
        Position& p = sim.things().registry().get<Position>(e);
        p.x = x;
        p.y = y;
    }
    return e;
}

bool flightTestUp(Sim& sim, Entity harpy, float x, float y) {
    if (!sim.flight().takeOff(harpy, x, y)) {
        return false;
    }
    for (int i = 0; i < 200 && sim.flight().of(harpy)->phase == FlightPhase::TakeOff; ++i) {
        sim.step();
    }
    return sim.flight().aloft(harpy) && sim.flight().of(harpy)->phase == FlightPhase::Fly;
}

int flightTestCount(const Sim& sim, const char* what) {
    int n = 0;
    for (const Event& e : sim.events()) {
        n += e.type == EventType::PawnFlew && e.message == what ? 1 : 0;
    }
    return n;
}

float flightTestHurt(Sim& sim, Entity e) {
    float sum = 0.0f;
    for (const Injury& i : sim.things().registry().get<Health>(e).injuries) {
        sum += i.severity;
    }
    return sum;
}

// Puts one in the air at a height, level, at its best glide, headed along x.
void flightTestSet(Sim& sim, Entity harpy, float x, float y, float lift, float speed) {
    entt::registry& reg = sim.things().registry();
    Position& p = reg.get<Position>(harpy);
    p.x = x;
    p.y = y;
    Flight& f = reg.get<Flight>(harpy);
    f.z = sim.map().heightAt(x, y) + lift;
    f.lift = lift;
    f.vx = speed;
    f.vy = f.vz = 0.0f;
    f.yaw = f.bank = 0.0f;
    f.spread = 1.0f;
    f.goalX = x + 60.0f;
    f.goalY = y;
    f.goalZ = f.z;
    f.phase = FlightPhase::Fly;
    f.step = 0;
}

}  // namespace

TEST_CASE("flight: a harpy is a woman of her own lineage in scraps with a crude weapon, and has wings") {
    auto sim = flightTestSim();
    const entt::registry& reg = sim->things().registry();
    for (int i = 0; i < 12; ++i) {
        const Entity h = flightTestHarpy(*sim, 40.5f + static_cast<float>(i) * 2.0f, 40.5f, i % 3 == 0 ? "HarpyBow" : "HarpySpear");
        FLIGHT_REQUIRE(h != kNoEntity);
        CHECK(reg.get<Colonist>(h).female);
        CHECK(reg.get<Colonist>(h).age >= 18);
        CHECK(reg.get<PawnLooks>(h).lineage == "Harpy");
        CHECK(sim->flight().canFly(h));
        const Gear* gear = reg.try_get<Gear>(h);
        FLIGHT_REQUIRE(gear != nullptr);
        CHECK(gear->weapon != kNoEntity);
        CHECK(gear->apparel.size() == 1);  // the scraps, and no shield
    }
    CHECK_FALSE(sim->flight().canFly(flightTestMan(*sim, 80.5f, 80.5f)));
}

TEST_CASE("flight: she leaps, climbs, circles at her height and comes down where she was told") {
    auto sim = flightTestSim();
    const entt::registry& reg = sim->things().registry();
    const Entity h = flightTestHarpy(*sim, 40.5f, 80.5f);
    FLIGHT_REQUIRE(h != kNoEntity);
    FLIGHT_REQUIRE(sim->flight().takeOff(h, 90.0f, 80.0f));
    CHECK(sim->flight().aloft(h));
    sim->stepMany(5);
    CHECK(sim->flight().of(h)->lift == doctest::Approx(0.0f));  // still in the crouch
    sim->flight().circle(h, 80.0f, 80.0f, 15.0f, 20.0f);
    int upAt = -1;
    float most = 0.0f;
    float steepest = 0.0f;
    float ring = 0.0f;
    int ringed = 0;
    float bank = 0.0f;
    for (int i = 0; i < 1200; ++i) {
        const Position before = reg.get<Position>(h);
        const float z = sim->flight().of(h)->z;
        sim->step();
        const Flight& f = *sim->flight().of(h);
        if (f.phase == FlightPhase::Fly) {
            sim->flight().circle(h, 80.0f, 80.0f, 15.0f, 20.0f);
        }
        upAt = upAt < 0 && f.lift > 12.0f ? i : upAt;
        most = std::max(most, f.lift);
        const Position& at = reg.get<Position>(h);
        const float moved = std::hypot(at.x - before.x, at.y - before.y);
        CHECK(moved < 24.0f / 30.0f + 0.01f);  // never a jump
        CHECK(std::fabs(f.z - z) < 24.0f / 30.0f + 0.01f);
        steepest = std::max(steepest, f.vz);
        if (i > 700) {
            ring += std::hypot(at.x - 80.0f, at.y - 80.0f);
            bank += std::fabs(f.bank);
            ++ringed;
        }
    }
    MESSAGE("12 m up after ", static_cast<float>(upAt) / 30.0f, " s, most ", most, " m, ring ", ring / static_cast<float>(ringed), " m, bank ",
            bank / static_cast<float>(ringed));
    CHECK(upAt > 60);
    CHECK(upAt < 420);
    CHECK(most < 20.0f);
    CHECK(steepest < 5.0f);
    CHECK(ring / static_cast<float>(ringed) == doctest::Approx(20.0f).epsilon(0.25));
    CHECK(bank / static_cast<float>(ringed) > 0.25f);  // v^2 / (g r): about 31 degrees
    CHECK(bank / static_cast<float>(ringed) < 0.9f);
    FLIGHT_REQUIRE(sim->flight().land(h, 100.5f, 60.5f));
    for (int i = 0; i < 900 && sim->flight().aloft(h); ++i) {
        sim->step();
    }
    CHECK_FALSE(sim->flight().aloft(h));
    CHECK(std::hypot(reg.get<Position>(h).x - 100.5f, reg.get<Position>(h).y - 60.5f) < 1.0f);
    CHECK_FALSE(reg.any_of<Thrown, KnockedDown>(h));
    CHECK(flightTestHurt(*sim, h) == doctest::Approx(0.0f));
}

TEST_CASE("flight: with no breath left she sinks, and is down before she drops") {
    auto sim = flightTestSim();
    entt::registry& reg = sim->things().registry();
    const Entity h = flightTestHarpy(*sim, 20.5f, 80.5f);
    FLIGHT_REQUIRE(flightTestUp(*sim, h, 100.0f, 80.0f));
    flightTestSet(*sim, h, 20.0f, 80.0f, 15.0f, 11.0f);
    // Hovering is the hardest work there is.
    sim->flight().hover(h, 60.0f, 80.0f, 15.0f);
    float least = 1.0f;
    int64_t aloftFor = 0;
    for (int i = 0; i < 9000 && sim->flight().aloft(h); ++i) {
        sim->step();
        least = std::min(least, sim->flight().of(h)->stamina);
        ++aloftFor;
    }
    MESSAGE("hovered for ", static_cast<float>(aloftFor) / 30.0f, " s");
    CHECK(least < 0.01f);
    CHECK_FALSE(sim->flight().aloft(h));
    CHECK(aloftFor > 60 * 30);
    CHECK(aloftFor < 240 * 30);
    CHECK_FALSE(sim->flight().canTakeOff(h));  // she must get her breath back
    CHECK(flightTestHurt(*sim, h) < 5.0f);
    CHECK_FALSE(reg.get<Health>(h).dead);
    sim->stepMany(30 * 30);
    CHECK(sim->flight().canTakeOff(h));
}

TEST_CASE("flight: a dive strikes home, and the speed of it carries her up again") {
    int hit = 0;
    float hurt = 0.0f;
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        auto sim = flightTestSim(seed);
        const Entity h = flightTestHarpy(*sim, 40.5f, 80.5f);
        const Entity man = flightTestMan(*sim, 100.5f, 80.5f);
        FLIGHT_REQUIRE(flightTestUp(*sim, h, 100.0f, 80.0f));
        flightTestSet(*sim, h, 65.0f, 80.5f, 16.0f, 11.0f);
        const FlightAttack attack = seed % 2 == 0 ? FlightAttack::Weapon : FlightAttack::Talons;
        FLIGHT_REQUIRE(sim->flight().dive(h, man, attack));
        float fastest = 0.0f;
        float low = 100.0f;
        int bad = 0;
        for (int i = 0; i < 240 && sim->flight().of(h)->phase == FlightPhase::Dive; ++i) {
            sim->step();
            const Flight& f = *sim->flight().of(h);
            fastest = std::max(fastest, std::sqrt(f.vx * f.vx + f.vy * f.vy + f.vz * f.vz));
            low = std::min(low, f.lift);
            bad += f.lift < 0.2f ? 1 : 0;
        }
        CHECK(sim->flight().strikes() + static_cast<uint64_t>(flightTestCount(*sim, "dodged") + flightTestCount(*sim, "miss")) == 1);
        hit += sim->flight().strikes() == 1 ? 1 : 0;
        hurt += flightTestHurt(*sim, man);
        CHECK(bad == 0);
        CHECK(low < 2.0f);
        CHECK(fastest > 13.0f);
        CHECK(fastest < 24.1f);
        float after = 0.0f;
        for (int i = 0; i < 90; ++i) {
            sim->step();
            after = std::max(after, sim->flight().of(h)->lift);
        }
        CHECK(after > 4.0f);
        MESSAGE("seed ", seed, ": ", fastest, " m/s, passed ", low, " m up, ", after, " m up 3 s later, hurt ", flightTestHurt(*sim, man));
    }
    CHECK(hit >= 4);
    CHECK(hurt > 30.0f);
}

TEST_CASE("flight: she takes a man in her feet, lifts him and lets him fall; one too heavy she can't") {
    auto sim = flightTestSim(3);
    entt::registry& reg = sim->things().registry();
    const Entity h = flightTestHarpy(*sim, 40.5f, 80.5f);
    FLIGHT_REQUIRE(flightTestUp(*sim, h, 100.0f, 80.0f));
    bool lifted = false;
    Entity man = kNoEntity;
    for (int tries = 0; tries < 8 && !lifted; ++tries) {
        man = flightTestMan(*sim, 100.5f, 80.5f);
        flightTestSet(*sim, h, 65.0f, 80.5f, 16.0f, 11.0f);
        reg.get<Flight>(h).stamina = 1.0f;
        FLIGHT_REQUIRE(sim->flight().dive(h, man, FlightAttack::Grab));
        for (int i = 0; i < 240 && sim->flight().of(h)->phase == FlightPhase::Dive; ++i) {
            sim->step();
        }
        lifted = sim->flight().carries(h, man);
        if (!lifted) {
            sim->things().destroy(man);
        }
    }
    FLIGHT_REQUIRE(lifted);
    Snapshot snap;
    sim->writeSnapshot(snap);
    const ThingView* prey = snap.find(man);
    const ThingView* wing = snap.find(h);
    CHECK((prey != nullptr && prey->heldBy == h));
    CHECK((wing != nullptr && wing->flying.on && wing->flying.prey == man));
    float highest = 0.0f;
    int held = 0;
    const float before = flightTestHurt(*sim, man);
    for (int i = 0; i < 900 && sim->flight().carries(h, man); ++i) {
        if (sim->flight().of(h)->phase == FlightPhase::Fly) {
            const Position& p = reg.get<Position>(h);
            const float yaw = sim->flight().of(h)->yaw;
            const bool turn = p.x < 20.0f || p.x > 140.0f || p.y < 20.0f || p.y > 140.0f;
            sim->flight().flyTo(h, turn ? 80.0f : p.x + 40.0f * std::cos(yaw), turn ? 80.0f : p.y + 40.0f * std::sin(yaw), 13.0f);
        }
        sim->step();
        if (sim->flight().carries(h, man)) {
            highest = std::max(highest, reg.get<Held>(man).z);
            ++held;
        }
    }
    MESSAGE("held ", static_cast<float>(held) / 30.0f, " s, up to ", highest, " m");
    CHECK(held > 30);
    CHECK(highest > 1.5f);
    CHECK(reg.all_of<Thrown>(man));  // falling, like any body in the air
    for (int i = 0; i < 300 && reg.valid(man) && reg.all_of<Thrown>(man); ++i) {
        sim->step();
    }
    FLIGHT_REQUIRE(reg.valid(man));
    CHECK(flightTestHurt(*sim, man) > before);

    const Entity rex = flightTestMan(*sim, 80.5f, 80.5f);
    const Entity plate = sim->things().spawn("Apparel_CataphractArmor", CellPos{82, 82, 0});
    (void)plate;
    const Entity beast = sim->things().spawn("TRex", CellPos{100, 80, 0});
    FLIGHT_REQUIRE(beast != kNoEntity);
    (void)rex;
    flightTestSet(*sim, h, 65.0f, 80.5f, 16.0f, 11.0f);
    CHECK_FALSE(sim->flight().dive(h, beast, FlightAttack::Grab));
}

TEST_CASE("flight: shot down, she falls as a body does and is hurt by it") {
    auto sim = flightTestSim(5);
    entt::registry& reg = sim->things().registry();
    const Entity h = flightTestHarpy(*sim, 40.5f, 80.5f);
    FLIGHT_REQUIRE(flightTestUp(*sim, h, 100.0f, 80.0f));
    flightTestSet(*sim, h, 60.0f, 80.5f, 9.0f, 11.0f);
    sim->step();
    Rng rng(4);
    const DefId bullet = sim->health().damageTypeId("Bullet");
    const int leg = sim->combat().hitboxPart(h, "left leg");
    sim->health().applyDamage(h, bullet, 27.0f, leg, rng);
    const float before = flightTestHurt(*sim, h);
    sim->step();
    CHECK_FALSE(sim->flight().aloft(h));
    FLIGHT_REQUIRE(reg.valid(h));
    CHECK(reg.all_of<Thrown>(h));
    for (int i = 0; i < 200 && reg.valid(h) && reg.all_of<Thrown>(h); ++i) {
        sim->step();
    }
    FLIGHT_REQUIRE(reg.valid(h));
    CHECK(flightTestHurt(*sim, h) > before + 5.0f);  // nine metres
}

TEST_CASE("flight: nobody on foot reaches her with a blade while she is up") {
    auto sim = flightTestSim(9);
    const Entity h = flightTestHarpy(*sim, 40.5f, 80.5f);
    const Entity man = flightTestMan(*sim, 60.5f, 80.5f);
    FLIGHT_REQUIRE(flightTestUp(*sim, h, 100.0f, 80.0f));
    flightTestSet(*sim, h, 60.5f, 80.5f, 8.0f, 11.0f);
    CHECK_FALSE(sim->melee().inReach(man, h));
    flightTestSet(*sim, h, 60.5f, 80.5f, 0.6f, 11.0f);
    CHECK(sim->melee().inReach(man, h));
}

TEST_CASE("flight: left to herself she fights from the air, in more ways than one") {
    int strikes = 0;
    int stones = 0;
    int lifts = 0;
    int dives = 0;
    for (uint64_t seed = 1; seed <= 4; ++seed) {
        auto sim = flightTestSim(seed);
        entt::registry& reg = sim->things().registry();
        for (int i = 0; i < 3; ++i) {
            const Entity h = flightTestHarpy(*sim, 30.5f, 74.5f + 4.0f * static_cast<float>(i));
            FLIGHT_REQUIRE(h != kNoEntity);
            flightTestRouse(*sim, h, CellPos{90, 80, 0});
        }
        std::vector<Entity> men;
        for (int i = 0; i < 4; ++i) {
            men.push_back(flightTestMan(*sim, 88.5f + 3.0f * static_cast<float>(i), 80.5f));
        }
        for (int i = 0; i < 30 * 90; ++i) {
            if (i % 30 == 0) {
                for (const Entity m : men) {
                    if (reg.valid(m)) {
                        reg.replace<Health>(m, Health{});
                        sim->health().refresh(m);
                    }
                }
            }
            sim->step();
            stones += flightTestCount(*sim, "stone");
            dives += flightTestCount(*sim, "dive") + flightTestCount(*sim, "dive with weapon") + flightTestCount(*sim, "dive to grab");
        }
        strikes += static_cast<int>(sim->flight().strikes());
        lifts += static_cast<int>(sim->flight().lifts());
    }
    MESSAGE("dives ", dives, ", struck ", strikes, ", lifted ", lifts, ", stones ", stones);
    CHECK(dives >= 12);
    CHECK(strikes >= 8);
    CHECK(lifts >= 1);
    CHECK(stones >= 1);
}

TEST_CASE("flight: a save made in the middle of it goes on the same") {
    auto sim = flightTestSim(2);
    for (int i = 0; i < 2; ++i) {
        const Entity h = flightTestHarpy(*sim, 40.5f, 78.5f + 4.0f * static_cast<float>(i));
        FLIGHT_REQUIRE(h != kNoEntity);
        flightTestRouse(*sim, h, CellPos{90, 80, 0});
    }
    for (int i = 0; i < 3; ++i) {
        flightTestMan(*sim, 88.5f + 3.0f * static_cast<float>(i), 80.5f);
    }
    for (const int more : {260, 200, 333}) {
        sim->stepMany(more);
        const std::vector<uint8_t> bytes = saveSim(*sim);
        SaveLoadResult back = loadSim(bytes, flightTestDefs());
        FLIGHT_REQUIRE(back.sim != nullptr);
        CHECK(saveSim(*back.sim) == bytes);
        CHECK(back.sim->stateHash() == sim->stateHash());
        back.sim->stepMany(300);
        auto again = loadSim(bytes, flightTestDefs());
        FLIGHT_REQUIRE(again.sim != nullptr);
        again.sim->stepMany(300);
        CHECK(back.sim->stateHash() == again.sim->stateHash());
    }
}

namespace {

// A colony in the rainforest, with a nest on open ground (the map maker puts them on the floating mountains).
std::unique_ptr<Sim> flightTestJungle(uint64_t seed) {
    const World w = World::generate(*flightTestDefs(), seed);
    StartCriteria c;
    c.biome = "TropicalRainforest";
    SimSettings s;
    s.seed = seed;
    s.mapSize = 192;
    s.flatMap = true;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    s.world.startTile = w.suggestStartTile(c);
    auto sim = std::make_unique<Sim>(s, flightTestDefs());
    for (int y = 0; y < s.mapSize; ++y) {
        for (int x = 0; x < s.mapSize; ++x) {
            sim->plants().remove(CellPos{x, y, 0});
        }
    }
    return sim;
}

}  // namespace

TEST_CASE("nests: the flock is out when somebody comes near, and back in it when they have gone") {
    auto sim = flightTestJungle(42);
    entt::registry& reg = sim->things().registry();
    FLIGHT_REQUIRE(sim->biome() == "TropicalRainforest");
    CHECK(sim->nests().faction() == "HarpyFeral");
    sim->nests().place(CellPos{24, 24, 0}, 3.0f);
    FLIGHT_REQUIRE(sim->nests().nests().size() == 1);
    const int flock = sim->nests().nests()[0].home;
    CHECK(flock >= 3);
    CHECK(flock <= 6);
    sim->stepMany(60);
    CHECK(sim->nests().nests()[0].out.empty());
    const Entity scout = flightTestMan(*sim, 40.5f, 24.5f);
    sim->stepMany(20);
    CHECK(static_cast<int>(sim->nests().nests()[0].out.size()) == flock);
    CHECK(sim->nests().nests()[0].home == 0);
    sim->stepMany(200);
    CHECK(sim->flight().takeOffs() > 0);
    if (reg.valid(scout)) {
        sim->things().destroy(scout);
    }
    int still = flock;
    for (int i = 0; i < 6000 && still > 0; ++i) {
        sim->step();
        still = static_cast<int>(sim->nests().nests()[0].out.size());
    }
    CHECK(sim->nests().nests()[0].home >= flock - 1);
}

TEST_CASE("nests: harpies carry off a man, never a woman, keep him alive, and he can be fetched back") {
    auto sim = flightTestJungle(42);
    entt::registry& reg = sim->things().registry();
    sim->nests().place(CellPos{24, 96, 0}, 3.0f);
    Entity man = kNoEntity;
    Entity woman = kNoEntity;
    std::vector<Entity> rest;
    for (const auto [e, who, pos] : reg.view<Colonist, const Position>().each()) {
        (void)pos;
        if (sim->fighters().factionOf(e) != kPlayerFaction || who.protagonist) {
            continue;
        }
        if (man == kNoEntity) {
            who.female = false;
            who.age = 30;
            man = e;
        } else if (woman == kNoEntity) {
            who.female = true;
            woman = e;
        } else {
            rest.push_back(e);
        }
    }
    FLIGHT_REQUIRE(man != kNoEntity && woman != kNoEntity);
    for (const Entity e : {man, woman}) {
        for (int i = 0; i < 200 && !sim->health().incapacitated(e); ++i) {
            sim->submit(DamagePawnCommand{e, "Blunt", 4.0f, -1});
            sim->step();
        }
        FLIGHT_REQUIRE(sim->health().incapacitated(e) && !reg.get<Health>(e).dead);
        reg.get<Position>(e).x = e == man ? 70.5f : 66.5f;
        reg.get<Position>(e).y = 96.5f;
    }
    sim->submit(StartStrategyRaidCommand{"HarpyFeral", 130.0f, -1, "Kidnappers", -1.0f});
    sim->step();
    FLIGHT_REQUIRE(!sim->raids().state().squads.empty());
    bool flown = false;
    for (int i = 0; i < 9000 && !sim->nests().holds(man); ++i) {
        sim->step();
        flown = flown || (reg.valid(man) && reg.all_of<Held>(man) && reg.get<Held>(man).z > 3.0f);
        CHECK_FALSE((reg.valid(woman) && reg.all_of<Kidnapped>(woman)));
    }
    CHECK(flown);
    FLIGHT_REQUIRE(sim->nests().holds(man));
    CHECK_FALSE(reg.all_of<Kidnapped>(man));
    CHECK(std::hypot(reg.get<Position>(man).x - 24.5f, reg.get<Position>(man).y - 96.5f) < 11.0f);
    const float blood = reg.get<Health>(man).bloodLoss;
    sim->stepMany(3000);
    FLIGHT_REQUIRE(reg.valid(man));
    CHECK(sim->nests().holds(man));
    CHECK(reg.get<Health>(man).bloodLoss <= blood + 0.001f);

    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult back = loadSim(bytes, flightTestDefs());
    FLIGHT_REQUIRE(back.sim != nullptr);
    CHECK(back.sim->nests().holds(man));
    CHECK(back.sim->stateHash() == sim->stateHash());

    // Somebody comes for him: once nobody keeps the nest he is one of the colony's again.
    const Entity friendly = flightTestMan(*sim, reg.get<Position>(man).x + 1.5f, reg.get<Position>(man).y);
    std::string ignored;
    Colonist rescuer = reg.get<Colonist>(woman);
    rescuer.protagonist = false;
    reg.emplace<Colonist>(friendly, rescuer);
    for (int i = 0; i < 900 && sim->nests().holds(man); ++i) {
        for (const Entity h : sim->nests().nests()[0].out) {
            if (reg.valid(h)) {
                sim->submit(DamagePawnCommand{h, "Cut", 60.0f, -1});
            }
        }
        reg.replace<Health>(friendly, Health{});
        sim->health().refresh(friendly);
        sim->step();
    }
    CHECK_FALSE(sim->nests().holds(man));
    CHECK(sim->fighters().factionOf(man) == kPlayerFaction);
    CHECK_FALSE(reg.all_of<Visitor>(man));
}

TEST_CASE("nests: harpies raid only their own country, and no wall keeps them out") {
    auto sim = flightTestJungle(42);
    const Def* people = sim->defs().find("Factions", "HarpyFeral");
    FLIGHT_REQUIRE(people != nullptr);
    int kidnaps = 0;
    for (int i = 0; i < 200; ++i) {
        const RaidStrategy way = sim->raids().pickStrategy(400.0f, "HarpyFeral");
        CHECK(way != RaidStrategy::Siege);
        CHECK(way != RaidStrategy::Sappers);
        CHECK(way != RaidStrategy::DropPods);
        kidnaps += way == RaidStrategy::Kidnappers ? 1 : 0;
    }
    CHECK(kidnaps > 40);
    auto elsewhere = flightTestSim();
    CHECK(elsewhere->nests().faction().empty());
    elsewhere->nests().place(CellPos{24, 24, 0}, 3.0f);
    CHECK(elsewhere->nests().nests().empty());
}
