// Creatures on their own wings (sneed 2026-12-23, docs/design/flight.md) and the feral harpies (docs/design/harpies.md): the
// flight, the attacks from the air, whom they carry off, and the nests they keep.

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flight.h"
#include "ColonySim/FlightPose.h"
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
#include "ColonySim/SkyRocks.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <array>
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

// Reeling, as from a broken poise, for `steps`.
void flightTestReel(Sim& sim, Entity pawn, int steps) {
    sim.things().registry().get_or_emplace<Melee>(pawn).stunUntil = sim.time().steps + steps;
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
        float nearest = 100.0f;
        int bad = 0;
        for (int i = 0; i < 240 && sim->flight().of(h)->phase == FlightPhase::Dive; ++i) {
            sim->step();
            const Flight& f = *sim->flight().of(h);
            const auto& her = sim->things().registry().get<Position>(h);
            const auto& him = sim->things().registry().get<Position>(man);
            nearest = std::min(nearest, std::hypot(her.x - him.x, her.y - him.y));
            fastest = std::max(fastest, std::sqrt(f.vx * f.vx + f.vy * f.vy + f.vz * f.vz));
            low = std::min(low, f.lift);
            bad += f.lift < 0.2f ? 1 : 0;
        }
        CHECK(sim->flight().strikes() + static_cast<uint64_t>(flightTestCount(*sim, "dodged") + flightTestCount(*sim, "miss")) == 1);
        hit += sim->flight().strikes() == 1 ? 1 : 0;
        hurt += flightTestHurt(*sim, man);
        CHECK(bad == 0);
        CHECK(low < 2.0f);
        if (attack == FlightAttack::Weapon) {
            CHECK(nearest > 0.45f);  // beside him, not through him, and still in reach
            CHECK(nearest < 1.6f);
        }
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
        CHECK_FALSE(sim->flight().dive(h, man, FlightAttack::Grab));  // on his feet and in balance: not him
        flightTestReel(*sim, man, 240);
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
    // A second over him before she can leave with him, then up at half of what she could do, for ten seconds or so.
    const FlightRules& rules = sim->flight().rules();
    const Position from = reg.get<Position>(h);
    CHECK(sim->flight().gripping(h));
    for (int i = 0; i < rules.gripSteps - 1 && sim->flight().carries(h, man); ++i) {
        sim->flight().flyTo(h, 120.0f, 80.0f, 13.0f);
        sim->step();
    }
    FLIGHT_REQUIRE(sim->flight().carries(h, man));
    const float stayed = std::hypot(reg.get<Position>(h).x - from.x, reg.get<Position>(h).y - from.y);
    CHECK(stayed < 3.0f);
    CHECK(sim->flight().of(h)->lift < 1.4f);
    CHECK(std::hypot(sim->flight().of(h)->vx, sim->flight().of(h)->vy) < 1.0f);
    float fastest = 0.0f;
    float climbed = 0.0f;
    int slow = 0;
    for (; slow < rules.gripSlowSteps + 5 && sim->flight().carries(h, man) && sim->time().steps < sim->flight().of(h)->heavyUntil; ++slow) {
        sim->flight().flyTo(h, 20.0f, 80.0f, 13.0f);
        sim->step();
        fastest = std::max(fastest, std::hypot(sim->flight().of(h)->vx, sim->flight().of(h)->vy));
        climbed = std::max(climbed, sim->flight().of(h)->vz);
    }
    const FlightSpec& spec = *sim->flight().specOf(h);
    MESSAGE("stayed within ", stayed, " m; hauled for ", static_cast<float>(slow) / 30.0f, " s at up to ", fastest, " m/s, ", climbed, " m/s up");
    CHECK(slow > 200);
    CHECK(fastest > 4.0f);
    CHECK(fastest < spec.glideSpeed * 0.85f);
    CHECK(climbed < spec.climb * 0.4f);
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
    CHECK(slow + held > 240);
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
    for (uint64_t seed = 1; seed <= 8; ++seed) {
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

TEST_CASE("nests: a man reeling in the fight is snatched up for good, and his people go after her") {
    int taken = 0;
    int freed = 0;
    for (uint64_t seed = 42; seed <= 47; ++seed) {
        auto sim = flightTestJungle(seed);
        entt::registry& reg = sim->things().registry();
        sim->nests().place(CellPos{24, 96, 0}, 3.0f);
        std::vector<Entity> people;
        for (const auto [e, who, pos] : reg.view<Colonist, const Position>().each()) {
            (void)pos;
            if (sim->fighters().factionOf(e) == kPlayerFaction && !who.protagonist) {
                people.push_back(e);
            }
        }
        std::sort(people.begin(), people.end());
        FLIGHT_REQUIRE(people.size() >= 3);
        const Entity man = people[0];
        reg.get<Colonist>(man).female = false;
        reg.get<Colonist>(man).age = 30;
        for (size_t i = 0; i < people.size(); ++i) {
            Position& p = reg.get<Position>(people[i]);
            p.x = i == 0 ? 100.5f : 106.5f + static_cast<float>(i);
            p.y = 96.5f + 3.0f * static_cast<float>(i % 3);
            if (i > 0) {
                reg.get<Colonist>(people[i]).female = true;  // nobody else they would take
                const Entity gun = sim->things().spawn("Gun_Revolver", cellOf(p));
                sim->submit(EquipCommand{people[i], gun});
            }
        }
        sim->submit(StartStrategyRaidCommand{"HarpyFeral", 130.0f, -1, "Assault", -1.0f});
        sim->step();
        FLIGHT_REQUIRE(!sim->raids().state().squads.empty() && !sim->raids().state().squads.back().members.empty());
        // One of them over him, and he is off balance.
        Entity h = kNoEntity;
        for (int i = 0; i < 1800 && h == kNoEntity && !sim->raids().state().squads.empty(); ++i) {
            sim->step();
            for (const Squad& squad : sim->raids().state().squads) {
                for (const Entity m : squad.members) {
                    h = sim->flight().aloft(m) && sim->flight().of(m)->phase == FlightPhase::Fly ? m : h;
                }
            }
        }
        FLIGHT_REQUIRE(h != kNoEntity && reg.valid(man));
        bool lifted = false;
        for (int tries = 0; tries < 6 && !lifted; ++tries) {
            flightTestSet(*sim, h, 65.0f, 96.5f, 16.0f, 11.0f);
            reg.get<Position>(man).x = 100.5f;
            reg.get<Position>(man).y = 96.5f;
            flightTestReel(*sim, man, 240);
            if (sim->flight().dive(h, man, FlightAttack::Grab)) {
                for (int i = 0; i < 240 && sim->flight().of(h)->phase == FlightPhase::Dive; ++i) {
                    sim->step();
                }
            }
            lifted = sim->flight().carries(h, man);
        }
        if (!lifted) {
            continue;
        }
        sim->stepMany(29);
        FLIGHT_REQUIRE(reg.valid(h) && reg.valid(man));
        if (!reg.all_of<Kidnapped>(man)) {
            continue;  // she was shot off him first
        }
        ++taken;
        CHECK(captiveOf(reg, h) == man);
        CHECK(sim->flight().of(h)->dropAt == 0);
        sim->stepMany(60);
        int after = 0;
        for (size_t i = 1; i < people.size(); ++i) {
            const Fighter* f = reg.valid(people[i]) ? reg.try_get<Fighter>(people[i]) : nullptr;
            after += f != nullptr && f->target == h ? 1 : 0;
        }
        const bool still = reg.valid(man) && reg.all_of<Kidnapped>(man);
        CHECK((after > 0 || !still));
        for (int i = 0; i < 3000 && reg.valid(man) && reg.all_of<Kidnapped>(man); ++i) {
            sim->step();
        }
        const bool gone = !reg.valid(man) || sim->nests().holds(man);
        freed += gone ? 0 : 1;
        MESSAGE("seed ", seed, ": ", after, " after her; ", std::string(gone ? "carried home" : "set free"));
    }
    CHECK(taken >= 1);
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

// ---- The floating rocks (sky-rocks.md) -----------------------------------------------------------------------------

namespace {

// A jungle whose map has rocks with places for nests.
std::unique_ptr<Sim> flightTestSky() {
    for (uint64_t seed = 3; seed < 12; ++seed) {
        SimSettings s{seed, 384, 0, 0, false};
        s.scenario = "TitleBackdrop";
        s.world.enabled = true;
        s.ruins = false;
        auto sim = std::make_unique<Sim>(s, flightTestDefs());
        if (sim->map().hasSkyLevel() && !sim->map().skyRocks().nests().empty()) {
            return sim;
        }
    }
    return nullptr;
}

}  // namespace

TEST_CASE("flight: she flies up to a floating rock, goes round its side, lands on its top, and leaves it again") {
    auto sim = flightTestSky();
    FLIGHT_REQUIRE(sim != nullptr);
    const SkyRocks& sky = sim->map().skyRocks();
    const SkyNest nest = sky.nests()[0];
    const SkyRock& rock = sky.rock(nest.rock);
    // From beside the rock and below its top, so that its side is in the way.
    const float x = std::clamp(rock.x + rock.radiusM + 25.0f, 5.0f, 379.0f);
    const float y = std::clamp(rock.y, 5.0f, 379.0f);
    const Entity h = flightTestHarpy(*sim, x, y);
    FLIGHT_REQUIRE(h != kNoEntity);
    entt::registry& reg = sim->things().registry();
    sim->step();
    if (!flightTestUp(*sim, h, x, y)) {
        flightTestSet(*sim, h, x, y, 12.0f, 11.0f);
    }
    flightTestSet(*sim, h, x, y, (rock.topM + rock.bottomM) * 0.5f - sim->map().heightAt(x, y), 11.0f);
    bool inside = false;
    bool down = false;
    for (int i = 0; i < 6000 && !down; ++i) {
        const Flight& f = *sim->flight().of(h);
        const Position& at = reg.get<Position>(h);
        const float d = std::hypot(at.x - nest.x, at.y - nest.y);
        reg.get<Flight>(h).stamina = 1.0f;
        if (f.phase == FlightPhase::Fly && d < 18.0f && f.z > nest.z + 2.0f) {
            sim->flight().land(h, nest.x + 3.0f, nest.y, Map::kSkyLevel);
        } else if (f.phase == FlightPhase::Fly && i % 30 == 0) {
            sim->flight().flyTo(h, nest.x, nest.y, 8.0f);
        }
        sim->step();
        inside = inside || (sim->flight().aloft(h) && sky.solidAt(at.x, at.y, sim->flight().of(h)->z + 1.0f));
        down = i > 5 && !sim->flight().aloft(h);
    }
    CHECK_FALSE(inside);
    FLIGHT_REQUIRE(down);
    SaveLoadResult back = loadSim(saveSim(*sim), flightTestDefs());  // ...and a game saved while she is up there loads
    INFO(back.error);
    FLIGHT_REQUIRE(back.sim != nullptr);
    CHECK(back.sim->stateHash() == sim->stateHash());
    CHECK(reg.get<Position>(h).level == Map::kSkyLevel);
    CHECK(std::fabs(sim->map().heightAt(reg.get<Position>(h).x, reg.get<Position>(h).y, Map::kSkyLevel) - nest.z) < 6.0f);
    sim->stepMany(60);
    reg.get<Flight>(h).stamina = 1.0f;
    CHECK(flightTestUp(*sim, h, x, y));
    CHECK(reg.get<Position>(h).level == 0);
}

TEST_CASE("flight: shot down over a floating rock she falls on it, not through it") {
    auto sim = flightTestSky();
    FLIGHT_REQUIRE(sim != nullptr);
    const SkyNest nest = sim->map().skyRocks().nests()[0];
    const Entity h = flightTestHarpy(*sim, 20.5f, 20.5f);
    FLIGHT_REQUIRE(h != kNoEntity);
    entt::registry& reg = sim->things().registry();
    sim->step();
    if (!flightTestUp(*sim, h, 40.0f, 20.5f)) {
        flightTestSet(*sim, h, 20.5f, 20.5f, 12.0f, 11.0f);
    }
    flightTestSet(*sim, h, nest.x, nest.y, nest.z + 5.0f - sim->map().heightAt(nest.x, nest.y), 1.0f);
    sim->step();
    sim->submit(DamagePawnCommand{h, "Cut", 40.0f, -1});
    float lowest = 1.0e6f;
    for (int i = 0; i < 400; ++i) {
        sim->step();
        if (!reg.valid(h) || !sim->things().spawned(h)) {
            break;
        }
        if (const Thrown* t = reg.try_get<Thrown>(h)) {
            lowest = std::min(lowest, t->z);
        }
    }
    CHECK(sim->thrown().flings() > 0);
    CHECK(lowest > nest.z - 4.0f);
    if (reg.valid(h) && sim->things().spawned(h)) {
        CHECK(reg.get<Position>(h).level == Map::kSkyLevel);
    }
}

TEST_CASE("nests: every place the floating rocks offer has one, on its top") {
    auto sim = flightTestSky();
    FLIGHT_REQUIRE(sim != nullptr);
    const auto& places = sim->map().skyRocks().nests();
    FLIGHT_REQUIRE(!places.empty());
    if (sim->nests().faction().empty()) {
        CHECK(sim->nests().nests().empty());  // nobody lives in this country
        return;
    }
    FLIGHT_REQUIRE(sim->nests().nests().size() == places.size());
    for (size_t i = 0; i < places.size(); ++i) {
        const Nest& nest = sim->nests().nests()[i];
        CHECK(nest.cell.level == Map::kSkyLevel);
        CHECK(std::fabs(nest.z - places[i].z) < 3.0f);
    }
    SaveLoadResult back = loadSim(saveSim(*sim), flightTestDefs());  // a nest on the floating level comes back from a save
    INFO(back.error);
    FLIGHT_REQUIRE(back.sim != nullptr);
    CHECK(back.sim->nests().nests().size() == places.size());
    CHECK(back.sim->stateHash() == sim->stateHash());
}

// ---- The pose ------------------------------------------------------------------------------------------------------

namespace {

float flightTestTurnLength(const PoseTurn& t) { return std::sqrt(t.x * t.x + t.y * t.y + t.z * t.z + t.w * t.w); }

float flightTestApart(const PoseTurn& a, const PoseTurn& b) {
    return 2.0f * std::acos(std::min(1.0f, std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w)));
}

}  // namespace

TEST_CASE("flight pose: whatever she does, every bone is a real turn and nothing jumps from one moment to the next") {
    const FlightPoser poser(*flightTestDefs());
    for (const FlightAttack attack : {FlightAttack::None, FlightAttack::Talons, FlightAttack::Weapon, FlightAttack::Grab}) {
        for (const int kind : {0, 1, 2, 3}) {
            const float armed = kind % 2 == 1 ? 1.0f : 0.0f;
            FlightPose before;
            float most = 0.0f;
            for (int i = 0; i <= 480; ++i) {
                const float t = static_cast<float>(i) / 120.0f;
                FlightPoseIn in;
                in.armed = armed;
                in.beat = std::fmod(t * 2.4f, 1.0f);
                in.soft = kind >= 2;
                in.time = t;
                in.flap = 0.5f + 0.5f * std::sin(t);
                in.bank = 0.6f * std::sin(t * 1.3f);
                in.slope = 0.7f * std::sin(t * 0.9f);
                in.pitch = 0.7f + 0.6f * std::sin(t * 0.7f);
                in.attack = attack;
                in.blow = attack == FlightAttack::None ? -100.0f : t - 2.0f;
                FlightPose pose;
                poser.pose(in, pose);
                for (size_t b = 0; b < pose.bone.size(); ++b) {
                    CHECK(flightTestTurnLength(pose.bone[b]) == doctest::Approx(1.0f).epsilon(0.001));
                    if (i > 0) {
                        most = std::max(most, flightTestApart(before.bone[b], pose.bone[b]));
                    }
                }
                for (const WingPose& wing : pose.wing) {
                    for (size_t b = 0; b < wing.turn.size(); ++b) {
                        CHECK(flightTestTurnLength(wing.turn[b]) == doctest::Approx(1.0f).epsilon(0.001));
                        CHECK(std::fabs(wing.at[b].x) + std::fabs(wing.at[b].y) + std::fabs(wing.at[b].z) < 6.0f);
                    }
                }
                for (const ToePose& foot : pose.toe) {
                    for (const float toe : foot) {
                        CHECK(toe >= -1.001f);
                        CHECK(toe <= 1.001f);
                    }
                }
                before = pose;
            }
            CHECK(most < 0.6f);  // radians in a 120th of a second: a kick is quick, a jump is not one
        }
    }
}

TEST_CASE("flight pose: the soft beat runs out along the wing, slower, and gliding the wings are as they always were") {
    const FlightPoser poser(*flightTestDefs());
    FlightPoseIn in;
    in.pitch = 1.42f;
    in.flap = 0.0f;
    // Against her chest: the wings hang from it, and only the body under them is looser.
    for (const float bank : {0.0f, 0.4f}) {
        in.bank = bank;
        in.beat = 0.3f;
        in.soft = false;
        FlightPose first;
        poser.pose(in, first);
        in.soft = true;
        FlightPose soft;
        poser.pose(in, soft);
        const auto chest = static_cast<size_t>(PoseBone::Spine3);
        float most = 0.0f;
        for (size_t side = 0; side < 2; ++side) {
            for (size_t b = 0; b < soft.wing[side].turn.size(); ++b) {
                most = std::max(most, flightTestApart(first.bone[chest] * first.wing[side].turn[b], soft.bone[chest] * soft.wing[side].turn[b]));
            }
        }
        CHECK(most < 0.05f);
    }
    // Beating: every place further out reaches its highest later.
    in.bank = 0.0f;
    in.flap = 1.0f;
    std::array<int, 3> top{};
    std::array<float, 3> high{-9.0f, -9.0f, -9.0f};
    const std::array<size_t, 3> places{1, 3 + 8 + 4, 3 + 8 + 7};  // the arm's middle joint, two feather ends
    for (int i = 0; i < 100; ++i) {
        in.beat = std::fmod(0.7f + static_cast<float>(i) / 100.0f, 1.0f);
        FlightPose pose;
        poser.pose(in, pose);
        for (size_t k = 0; k < places.size(); ++k) {
            const float z = pose.wing[0].turn[places[k]].turn(PoseVec{0.0f, 1.0f, 0.0f}).z + pose.wing[0].at[places[k]].z;
            if (z > high[k]) {
                high[k] = z;
                top[k] = i;
            }
        }
    }
    MESSAGE("highest at ", top[0], ", ", top[1], ", ", top[2], " hundredths");
    CHECK(top[1] > top[0]);
    CHECK(top[2] > top[1]);
    float beat = 0.0f;
    float rounds = 0.0f;
    for (int i = 0; i < 300; ++i) {
        const float next = softBeat(beat, 1.0f, 1.0f / 30.0f);
        rounds += next >= beat ? next - beat : next + 1.0f - beat;
        beat = next;
    }
    CHECK(rounds > 15.0f);  // in ten seconds; the sim's own beats 28 times
    CHECK(rounds < 21.0f);
}

namespace {

// A whole flight as the sim shows one: up, along, a turn, a kick in passing, someone in her feet and dropped, down again.
FlightPoseIn flightTestShown(float t) {
    const auto over = [t](float from, float to) { return std::clamp((t - from) / (to - from), 0.0f, 1.0f); };
    FlightPoseIn in;
    in.armed = 1.0f;
    in.legs = 1.16f;
    in.beat = std::fmod(t * 2.4f, 1.0f);
    in.lift = t < 0.8f ? 0.0f : 12.0f * over(0.8f, 5.0f) - 11.88f * over(13.0f, 17.0f);
    in.spread = over(0.5f, 0.8f);
    in.flap = t < 0.8f ? 0.0f : t < 5.0f ? 1.0f : t < 8.0f ? 0.0f : t < 14.0f ? 0.7f : 0.8f;
    in.pitch = 1.2f * over(2.0f, 5.0f) - 1.1f * over(12.0f, 15.0f);
    in.slope = t > 1.0f && t < 5.0f ? 0.4f : t > 13.0f && t < 17.0f ? -0.5f : 0.0f;
    in.bank = t > 5.5f && t < 7.5f ? 0.6f : 0.0f;
    in.carries = t > 9.0f && t < 11.0f ? 1.0f : 0.0f;
    if (t > 7.5f && t < 9.4f) {
        in.attack = FlightAttack::Talons;
        in.blow = t - 8.5f;
    }
    in.phase = FlightPhase::Fly;
    in.seconds = t;
    if (t < 0.5f || t >= 17.0f) {
        in = FlightPoseIn{};
        in.phase = FlightPhase::Ground;
        in.lift = in.spread = 0.0f;
        in.armed = 1.0f;
        in.legs = 1.16f;
    } else if (t < 2.0f) {
        in.phase = FlightPhase::TakeOff;
        in.seconds = t - 0.5f;
    } else if (t > 13.0f) {
        in.phase = FlightPhase::Land;
    }
    return in;
}

float flightTestLowestFoot(const FlightPose& pose) { return std::min(pose.foot[0].z, pose.foot[1].z); }

}  // namespace

TEST_CASE("flight pose: in the fluid flight everything eases into the next thing, from the leap to standing with folded wings") {
    const FlightPoser poser(*flightTestDefs());
    for (const int rate : {120, 60, 20}) {
        const float dt = 1.0f / static_cast<float>(rate);
        FlightFlow flow;
        FlightFlow twin;
        flow.start(7);
        twin.start(7);
        FlightPose before;
        float turned = 0.0f;
        float tip = 0.0f;
        float sway = 0.0f;
        float crouched = 9.0f;
        float bent = 9.0f;
        for (int i = 0; i <= 19 * rate; ++i) {
            const float t = static_cast<float>(i) * dt;
            if (i == 12 * rate) {
                flow.hit(1.0f, 1.0f);
                twin.hit(1.0f, 1.0f);
            }
            FlightPoseIn in = flightTestShown(t);
            FlightPoseIn same = in;
            const float lift = in.lift;
            const bool blow = in.attack != FlightAttack::None;
            flow.follow(in, dt);
            twin.follow(same, dt);
            FlightPose pose;
            FlightPose other;
            poser.pose(in, pose);
            flow.settle(in, pose, dt);
            poser.pose(same, other);
            twin.settle(same, other, dt);
            CHECK(pose.hips.z == other.hips.z);  // nothing by chance
            for (size_t b = 0; b < pose.bone.size(); ++b) {
                CHECK(flightTestTurnLength(pose.bone[b]) == doctest::Approx(1.0f).epsilon(0.001));
                turned = i > 0 && !blow ? std::max(turned, flightTestApart(before.bone[b], pose.bone[b])) : turned;
            }
            for (size_t side = 0; side < 2; ++side) {
                for (size_t b = 0; b < pose.wing[side].turn.size(); ++b) {
                    CHECK(flightTestTurnLength(pose.wing[side].turn[b]) == doctest::Approx(1.0f).epsilon(0.001));
                }
                const PoseVec& a = before.wing[side].at[kWingBones - 1];
                const PoseVec& b = pose.wing[side].at[kWingBones - 1];
                tip = i > 0 ? std::max(tip, std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z))) : tip;
            }
            if (t > 0.5f && t < 0.75f) {
                crouched = std::min(crouched, pose.hips.z);
                CHECK(flightTestLowestFoot(pose) + lift > -0.01f);
            }
            if (t > 17.1f) {
                bent = std::min(bent, pose.hips.z);
                CHECK(flightTestLowestFoot(pose) > -0.01f);
                CHECK_MESSAGE(flightTestLowestFoot(pose) < 0.42f, "at ", t);  // the ankle, over the claws it comes down on
            }
            if (t > 12.0f && t < 12.6f) {
                const PoseVec side = pose.bone[static_cast<size_t>(PoseBone::Spine3)].turn(PoseVec{1.0f, 0.0f, 0.0f});
                sway = std::max(sway, std::fabs(side.z));
            }
            before = pose;
        }
        MESSAGE(rate, " a second: most ", turned, " rad a frame, tips ", tip, " m; hips ", crouched, " crouched, ", bent, " landing, ", before.hips.z, " standing; hit ", sway);
        CHECK(turned * static_cast<float>(rate) < 25.0f);
        CHECK(tip * static_cast<float>(rate) < 26.0f);
        CHECK(crouched < before.hips.z - 0.2f);
        CHECK(bent < before.hips.z - 0.12f);
        CHECK(sway > 0.2f);
        CHECK(flow.landed() > 1.5f);
        WingPose folded;
        FlightPoser::foldedWing(0.0f, folded);
        CHECK(flightTestApart(folded.turn[kWingBones - 1], before.wing[0].turn[kWingBones - 1]) < 0.05f);
    }
}

namespace {

// A hand from its shoulder joint, seen from the chest (x to the left, y behind, z up).
PoseVec flightTestHand(const FlightPose& pose, size_t side) {
    const float way = side == 0 ? 1.0f : -1.0f;
    const auto upper = static_cast<size_t>(side == 0 ? PoseBone::UpperArmL : PoseBone::UpperArmR);
    const auto lower = static_cast<size_t>(side == 0 ? PoseBone::LowerArmL : PoseBone::LowerArmR);
    const PoseVec a = pose.bone[upper].turn(PoseVec{0.1543f * way, -0.0037f, -0.1683f});
    const PoseVec b = pose.bone[lower].turn(PoseVec{0.1074f * way, -0.1309f, -0.1177f});
    return pose.bone[static_cast<size_t>(PoseBone::Spine3)].back().turn(PoseVec{a.x + b.x, a.y + b.y, a.z + b.z});
}

// How far a bone's front points down (positive) or up, radians.
float flightTestDown(const FlightPose& pose, PoseBone bone) { return -std::asin(std::clamp(pose.bone[static_cast<size_t>(bone)].turn(PoseVec{0.0f, -1.0f, 0.0f}).z, -1.0f, 1.0f)); }

}  // namespace

TEST_CASE("flight pose: arms, chest and head leap and land with the rest of the body, on every flyer alike") {
    const FlightPoser poser(*flightTestDefs());
    for (const WingKind wings : {WingKind::Feather, WingKind::Leather}) {
        for (const bool human : {false, true}) {
            for (const float armed : {0.0f, 1.0f}) {
                constexpr float kFrame = 1.0f / 60.0f;
                FlightFlow flow;
                flow.start(11);
                FlightPose before;
                float behind = -9.0f;    // the hands, furthest back in the crouch...
                float ahead = 9.0f;      // ...and furthest ahead in the leap
                float up = 9.0f;         // where the eyes go in the leap
                float wide = 0.0f;       // the left hand out for balance on the way down
                float spot = -9.0f;      // the eyes on the ground
                float rounds = -9.0f;    // the chest over the hips when the knees give
                float uneven = 0.0f;     // no two arms alike
                float fastest = 0.0f;
                float jerk = 0.0f;
                PoseVec sped;
                for (int i = 0; i <= 20 * 60; ++i) {
                    const float t = static_cast<float>(i) * kFrame;
                    FlightPoseIn in = flightTestShown(t);
                    in.armed = armed;
                    in.wings = wings;
                    in.human = human;
                    flow.follow(in, kFrame);
                    FlightPose pose;
                    poser.pose(in, pose);
                    flow.settle(in, pose, kFrame);
                    const PoseVec left = flightTestHand(pose, 0);
                    const PoseVec right = flightTestHand(pose, 1);
                    const float landed = flow.landed();
                    if (t > 0.5f && t < 0.85f) {
                        behind = std::max(behind, left.y);
                    }
                    if (t > 0.6f && t < 1.3f) {
                        ahead = std::min(ahead, left.y);
                        up = std::min(up, flightTestDown(pose, PoseBone::Head));
                    }
                    if (t > 16.0f && landed < 0.6f) {
                        wide = std::max(wide, left.x);
                        spot = std::max(spot, flightTestDown(pose, PoseBone::Head));
                        uneven = std::max(uneven, std::fabs(left.x + right.x) + std::fabs(left.y - right.y));
                    }
                    if (t > 16.0f && landed > 0.05f && landed < 0.6f) {
                        rounds = std::max(rounds, flightTestDown(pose, PoseBone::Spine3) - flightTestDown(pose, PoseBone::Pelvis));
                    }
                    const bool near = t < 2.0f || t > 15.0f;
                    if (i > 1 && near) {
                        const PoseVec was = flightTestHand(before, 0);
                        const PoseVec speed{(left.x - was.x) / kFrame, (left.y - was.y) / kFrame, (left.z - was.z) / kFrame};
                        fastest = std::max(fastest, std::sqrt(speed.x * speed.x + speed.y * speed.y + speed.z * speed.z));
                        jerk = std::max(jerk, std::fabs(speed.x - sped.x) + std::fabs(speed.y - sped.y) + std::fabs(speed.z - sped.z));
                        sped = speed;
                    }
                    before = pose;
                }
                const PoseVec rests = flightTestHand(before, 0);
                MESSAGE("hands back ", behind, ", ahead ", ahead, ", out ", wide, " (at rest ", rests.x, " ", rests.y, "); eyes up ", up, ", down ", spot, "; chest rounds ", rounds, "; arms apart ",
                        uneven, "; hand at most ", fastest, " m/s, changing ", jerk, " in a frame");
                CHECK(behind > rests.y + 0.12f);
                CHECK(ahead < rests.y - 0.20f);
                CHECK(up < -0.15f);
                CHECK(wide > rests.x + 0.10f);
                CHECK(spot > 0.35f);
                CHECK(rounds > 0.20f);
                CHECK(uneven > 0.01f);
                CHECK(fastest < 9.0f);
                CHECK(jerk < 2.5f);
                CHECK(std::fabs(flightTestDown(before, PoseBone::Head)) < 0.15f);  // up again, looking ahead
            }
        }
    }
}

namespace {

// How high the lower end of a foot's sole is over the ground.
float flightTestSole(const FlightPoseIn& in, const FlightPose& pose, size_t side) {
    const PoseTurn& turn = pose.bone[static_cast<size_t>(side == 0 ? PoseBone::FootL : PoseBone::FootR)];
    float low = 9.0f;
    for (const float along : {0.03f, -0.15f}) {
        const PoseVec p = turn.turn(PoseVec{0.0f, along, -0.067f - in.heel});
        const PoseVec at{pose.foot[side].x + p.x, pose.foot[side].y + p.y, pose.foot[side].z + p.z};
        low = std::min(low, at.x * in.ground.x + at.y * in.ground.y + at.z * in.ground.z);
    }
    return low;
}

}  // namespace

TEST_CASE("flight pose: her toes hang curled, touch first and lie down one after another, and leave the ground the other way round") {
    const FlightPoser poser(*flightTestDefs());
    for (const float slope : {0.0f, 0.4f, -0.3f}) {
        FlightFlow flow;
        flow.start(3);
        std::array<std::array<float, kPoseToes>, 2> lies{};
        std::array<float, kPoseToes> left{};
        FlightPose before;
        for (int i = 0; i <= 19 * 60; ++i) {
            const float t = static_cast<float>(i) / 60.0f;
            FlightPoseIn in = flightTestShown(t);
            in.shin = 1.11f;
            const float size = std::sqrt(1.0f + slope * slope + 0.04f);
            in.ground = PoseVec{0.2f / size, slope / size, 1.0f / size};
            const float lift = in.lift;
            flow.follow(in, 1.0f / 60.0f);
            FlightPose pose;
            poser.pose(in, pose);
            flow.settle(in, pose, 1.0f / 60.0f);
            const bool down = t >= 17.0f && flow.landed() >= 0.0f;
            for (size_t side = 0; side < 2; ++side) {
                if (t < 0.75f || down) {
                    CHECK(flightTestSole(in, pose, side) + lift > -0.005f);  // never through the ground
                }
                for (size_t k = 0; k < lies[side].size(); ++k) {
                    const float toe = pose.toe[side][k];
                    if (i > 0 && (t < 7.4f || t > 9.6f)) {  // not in the kick, which is quick
                        CHECK_MESSAGE(std::fabs(toe - before.toe[side][k]) < 0.18f, "at ", t);
                    }
                    if (t > 15.5f && t < 16.6f) {
                        CHECK(toe > 0.6f);  // on her way down they are curled
                    }
                    if (down && lies[side][k] <= 0.0f && toe < 0.15f) {
                        lies[side][k] = t;
                    }
                    if (side == 0 && t > 0.5f && t < 2.0f && left[k] <= 0.0f && toe > 0.45f) {
                        left[k] = t;
                    }
                }
            }
            if (down && flow.landed() < 0.02f) {
                CHECK(in.swing.heel[0] > 0.5f);  // the heels are still up when the claws touch
            }
            if (t > 18.5f || t < 0.4f) {
                // She stands: both soles flat on the ground as it lies, in their places.
                for (size_t side = 0; side < 2; ++side) {
                    CHECK(std::fabs(flightTestSole(in, pose, side)) < 0.004f);
                    const PoseVec up = pose.bone[static_cast<size_t>(side == 0 ? PoseBone::FootL : PoseBone::FootR)].turn(PoseVec{0.0f, 0.0f, 1.0f});
                    CHECK(up.x * in.ground.x + up.y * in.ground.y + up.z * in.ground.z > 0.999f);
                    CHECK(pose.toe[side][0] == doctest::Approx(0.0f).epsilon(0.01));
                }
            }
            before = pose;
        }
        for (const auto& foot : lies) {
            MESSAGE("toes down at ", foot[0], ", ", foot[1], ", ", foot[2], ", hind ", foot[3], "; off at ", left[0], ", ", left[1], ", ", left[2], ", hind ", left[3]);
            CHECK(foot[0] > 17.0f);
            CHECK(foot[1] > foot[0]);
            CHECK(foot[2] > foot[1]);
            CHECK(foot[3] > foot[2]);
        }
        CHECK(lies[1][0] > lies[0][0]);  // one foot, then the other
        CHECK(left[3] > 0.5f);
        CHECK(left[2] > left[3]);
        CHECK(left[1] > left[2]);
        CHECK(left[0] > left[1]);
    }
}

TEST_CASE("flight pose: the feet go by the ground there is, and the toes shut round an edge") {
    SimSettings settings;
    settings.seed = 11;
    settings.mapSize = 128;
    const Sim sim(settings, flightTestDefs());
    const Map& map = sim.map();
    float steepest = 0.0f;
    for (int i = 0; i < 400; ++i) {
        const float x = 10.0f + static_cast<float>((i * 37) % 107) + 0.3f;
        const float y = 10.0f + static_cast<float>((i * 53) % 103) + 0.6f;
        const float yaw = 0.7f * static_cast<float>(i);
        FlightPoseIn in;
        flightPoseGround(map, x, y, 0, yaw, in);
        const float under = map.heightAt(x, y);
        for (size_t side = 0; side < 2; ++side) {
            // Where the ends of her toes are, from the lie of the ground and how far it falls away there: the ground itself.
            const float left = side == 0 ? 0.17f : -0.17f;
            const float there = map.heightAt(x + 0.33f * std::cos(yaw) + left * std::sin(yaw), y + 0.33f * std::sin(yaw) - left * std::cos(yaw));
            const float lies = under - (in.ground.x * left - in.ground.y * 0.33f) / in.ground.z;
            if (in.ground.z > 0.9f && std::fabs(in.falls[side]) < 0.2f) {
                CHECK(lies - in.falls[side] == doctest::Approx(there).epsilon(0.0005));
            }
        }
        steepest = std::max(steepest, 1.0f - in.ground.z);
    }
    CHECK(steepest > 0.005f);

    // Standing at an edge: the front toes close round it, the hind toe lies flat, and bent back they lie against a step.
    const FlightPoser poser(*flightTestDefs());
    for (const float falls : {0.15f, -0.1f}) {
        FlightFlow flow;
        flow.start(1);
        FlightPoseIn in;
        in.phase = FlightPhase::Ground;
        in.lift = in.spread = 0.0f;
        in.falls = {falls, 0.0f};
        flow.follow(in, 0.0f);
        FlightPose pose;
        poser.pose(in, pose);
        CHECK((falls > 0.0f ? pose.toe[0][0] > 0.6f : pose.toe[0][0] < -0.4f));
        CHECK(pose.toe[0][3] == doctest::Approx(0.0f));
        CHECK(pose.toe[1][0] == doctest::Approx(0.0f));
    }
}

TEST_CASE("flight pose: no two strokes of the fluid flight are quite the same, and two flyers beat each their own way") {
    std::array<std::vector<float>, 2> took;
    for (size_t who = 0; who < 2; ++who) {
        FlightFlow flow;
        flow.start(static_cast<uint32_t>(11 + who));
        float beat = 0.0f;
        int frames = 0;
        for (int i = 0; i < 120 * 12; ++i) {
            FlightPoseIn in;
            in.flap = 0.9f;
            flow.follow(in, 1.0f / 120.0f);
            ++frames;
            if (in.beat < beat) {
                took[who].push_back(static_cast<float>(frames) / 120.0f);
                frames = 0;
            }
            beat = in.beat;
        }
        FLIGHT_REQUIRE(took[who].size() > 12);
        const auto [least, most] = std::minmax_element(took[who].begin() + 1, took[who].end());
        CHECK(*most > *least * 1.05f);
        CHECK(*most < *least * 1.35f);
    }
    CHECK(took[0] != took[1]);
}

TEST_CASE("flight pose: a kick reaches ahead of her, whoever she carries hangs under her, and a shaft points where she goes") {
    const FlightPoser poser(*flightTestDefs());
    FlightPoseIn in;
    in.attack = FlightAttack::Talons;
    in.blow = 0.0f;
    FlightPose pose;
    poser.pose(in, pose);
    CHECK((pose.foot[0].y + pose.foot[1].y) * 0.5f < pose.hips.y - 0.3f);  // ahead is -y
    CHECK((pose.foot[0].z + pose.foot[1].z) * 0.5f > pose.hips.z - 0.75f);

    in = FlightPoseIn{};
    in.carries = 1.0f;
    poser.pose(in, pose);
    CHECK(pose.foot[0].z < pose.hips.z - 0.45f);
    CHECK(pose.foot[0].z == doctest::Approx(pose.foot[1].z).epsilon(0.5));

    in = FlightPoseIn{};
    in.armed = 1.0f;
    in.pitch = 1.3f;
    poser.pose(in, pose);
    const PoseVec shaft = pose.bone[static_cast<size_t>(PoseBone::HandR)].turn(PoseVec{0.39f, -0.84f, 0.38f});
    CHECK(shaft.y < -0.7f);

    // Striking in passing, the wing over whoever is struck is held up out of their way; the weapon is in the right hand.
    in = FlightPoseIn{};
    in.armed = 1.0f;
    in.attack = FlightAttack::Weapon;
    in.blow = 0.0f;
    poser.pose(in, pose);
    const PoseTurn& back = pose.bone[static_cast<size_t>(PoseBone::Spine3)];
    const PoseVec right = pose.wing[1].at[2];  // given as a left one
    CHECK(back.turn(PoseVec{-right.x, right.y, right.z}).z > 0.35f);  // the blow rolls her right side down, the wing stays up
}

TEST_CASE("flight: a wing hacked off is a wound she lives with, but she never flies again") {
    auto sim = flightTestSim();
    const entt::registry& reg = sim->things().registry();
    const DefId cut = sim->defs().idOf("DamageTypes", "Cut");
    const DefId blunt = sim->defs().idOf("DamageTypes", "Blunt");
    const auto lost = [&](Entity e) { return reg.all_of<Wings>(e) && (reg.get<Wings>(e).lost[0] || reg.get<Wings>(e).lost[1]); };
    // Small cuts to the trunk until one is off: most of each blow goes into the wing it meets.
    int survived = 0;
    int flew = 0;
    Entity one = kNoEntity;
    for (int n = 0; n < 12; ++n) {
        const Entity h = flightTestHarpy(*sim, 40.5f, 80.5f);  // (open sky there)
        FLIGHT_REQUIRE(h != kNoEntity);
        FLIGHT_REQUIRE(flightTestUp(*sim, h, 60.5f, 120.5f));
        flightTestSet(*sim, h, 20.5f + 8.0f * static_cast<float>(n), 60.5f, 12.0f, 10.0f);
        ++flew;
        for (int i = 0; i < 40 && !lost(h) && !reg.get<Health>(h).dead && !reg.get<Health>(h).downed; ++i) {
            sim->health().applyHit(h, cut, 14.0f, 0);
        }
        if (!lost(h) || reg.get<Health>(h).dead) {
            continue;
        }
        ++survived;
        one = h;
        CHECK((sim->health().severed(h) & kSeveredWings) != 0);
        CHECK_FALSE(sim->flight().canFly(h));
        sim->step();
        CHECK_FALSE(sim->flight().aloft(h));  // out of the air at once, a thrown body like any other
        CHECK(reg.all_of<Thrown>(h));
    }
    CHECK(flew == 12);
    CHECK(survived >= 4);
    FLIGHT_REQUIRE(one != kNoEntity);
    CHECK_FALSE(sim->health().severedPieces().empty());
    // Saved and loaded, it is still off, and the two go on alike.
    SaveLoadResult back = loadSim(saveSim(*sim), flightTestDefs());
    FLIGHT_REQUIRE(back.sim != nullptr);
    Sim* const again = back.sim.get();
    CHECK(again->stateHash() == sim->stateHash());
    for (int i = 0; i < 300; ++i) {
        sim->step();
        again->step();
    }
    CHECK(again->stateHash() == sim->stateHash());
    CHECK_FALSE(sim->flight().canTakeOff(one));

    // A blunt blow breaks one, and it mends.
    const Entity h = flightTestHarpy(*sim, 60.5f, 100.5f);
    FLIGHT_REQUIRE(h != kNoEntity);
    for (int i = 0; i < 400 && sim->flight().canFly(h) && !reg.get<Health>(h).dead; ++i) {
        sim->health().applyHit(h, blunt, 4.0f, 0);
        sim->health().patchUp(h);
    }
    CHECK_FALSE(sim->flight().canFly(h));
    CHECK_FALSE(lost(h));
    // It is drawn as hurt as it is (WingWoundShader.h), and less and less as it mends; a lost one stays gone.
    const auto shown = [&](Entity e, int at) {
        Snapshot now;
        sim->writeSnapshot(now);
        const ThingView* const view = now.find(e);
        return view != nullptr ? static_cast<int>(view->wingHurt[at]) : -1;
    };
    const int side = reg.get<Wings>(h).hurt[0] > reg.get<Wings>(h).hurt[1] ? 0 : 1;
    const int before = shown(h, side);
    CHECK(before >= 50);
    CHECK(before <= 100);
    CHECK(std::max(shown(one, 0), shown(one, 1)) == 100);
    for (int i = 0; i < 24000 && shown(h, side) >= before; ++i) {  // (a broken one is a little past its hit points at first)
        sim->step();
        if (i % 100 == 0) {
            sim->health().patchUp(h);
        }
    }
    CHECK(shown(h, side) < before);
    // A man has none to lose.
    const Entity man = flightTestMan(*sim, 100.5f, 100.5f);
    sim->health().applyHit(man, cut, 14.0f, 0);
    CHECK_FALSE(reg.all_of<Wings>(man));
}

namespace {

float flightTestWrap(float a) { return std::remainder(a, 6.2831853f); }

PoseVec flightTestJoint(const FlightPose& pose, PoseBone bone) {
    int b = static_cast<int>(bone);
    PoseVec at{0.0f, 0.0f, 0.0f};
    while (b >= 0) {
        const int up = poseBoneParent(b);
        if (up < 0) {
            at = PoseVec{at.x + pose.hips.x, at.y + pose.hips.y, at.z + pose.hips.z};
        } else {
            const PoseVec a = FlightPoser::jointAtRest(b);
            const PoseVec c = FlightPoser::jointAtRest(up);
            const PoseVec o = pose.bone[static_cast<size_t>(up)].turn(PoseVec{a.x - c.x, a.y - c.y, a.z - c.z});
            at = PoseVec{at.x + o.x, at.y + o.y, at.z + o.z};
        }
        b = up;
    }
    return at;
}

// How near a point comes to the line from `a` on along `way`, `length` long.
float flightTestOffLine(const PoseVec& p, const PoseVec& a, const PoseVec& way, float length) {
    const PoseVec d{p.x - a.x, p.y - a.y, p.z - a.z};
    const float t = std::clamp(d.x * way.x + d.y * way.y + d.z * way.z, 0.0f, length);
    const PoseVec o{d.x - way.x * t, d.y - way.y * t, d.z - way.z * t};
    return std::sqrt(o.x * o.x + o.y * o.y + o.z * o.z);
}

}  // namespace

TEST_CASE("flight pose: aiming on the wing the weapon points at the target, clear of wings and legs, and lowers without a jump") {
    const FlightPoser poser(*flightTestDefs());
    FlightPoseIn plain;
    plain.armed = 1.0f;
    FlightPose was;
    poser.pose(plain, was);
    FlightPoseIn none = plain;
    flightPoseAim(none, FlightAimKind::Long, 3.0f, 9.0f, -4.0f, 0.0f);
    none.aim = 0.0f;
    FlightPose same;
    poser.pose(none, same);
    CHECK(same.hips.z == was.hips.z);  // the flight as it was approved, to the bit, when nobody aims
    for (size_t b = 0; b < was.bone.size(); ++b) {
        CHECK(flightTestApart(same.bone[b], was.bone[b]) < 1.0e-6f);
    }
    const float arc = flightTestSim()->flight().rules().fireArc;
    for (const FlightAimKind kind : {FlightAimKind::Long, FlightAimKind::Pistol, FlightAimKind::Bow}) {
        float off = 0.0f;
        float wing = 9.0f;
        float legs = 9.0f;
        float hand = 0.0f;
        for (const WingKind wings : {WingKind::Feather, WingKind::Leather}) {
            for (const float side : {-arc, -0.8f, 0.0f, 0.8f, arc}) {
                for (const float down : {0.25f, 0.6f, 1.1f}) {
                    for (int beat = 0; beat < 8; ++beat) {
                        FlightPoseIn in;
                        in.soft = in.swing.on = true;
                        in.armed = 1.0f;
                        in.wings = wings;
                        in.human = wings == WingKind::Leather;
                        in.beat = static_cast<float>(beat) / 8.0f;
                        flightPoseAim(in, kind, 10.0f * std::cos(side) * std::cos(down), 10.0f * std::sin(side) * std::cos(down), -10.0f * std::sin(down), 0.0f);
                        FlightPose pose;
                        poser.pose(in, pose);
                        off = std::max(off, std::acos(std::clamp(pose.aimWay.x * in.aimAt.x + pose.aimWay.y * in.aimAt.y + pose.aimWay.z * in.aimAt.z, -1.0f, 1.0f)));
                        const PoseVec grip = flightTestJoint(pose, PoseBone::HandR);
                        if (kind == FlightAimKind::Long) {
                            hand = std::max(hand, flightTestOffLine(flightTestJoint(pose, PoseBone::HandL), grip, pose.aimWay, 0.7f));
                        }
                        if (kind != FlightAimKind::Bow) {
                            const float length = kind == FlightAimKind::Long ? 0.65f : 0.25f;
                            const PoseTurn& back = pose.bone[static_cast<size_t>(PoseBone::Spine3)];
                            const PoseVec chest = flightTestJoint(pose, PoseBone::Spine3);
                            const PoseVec rest = FlightPoser::jointAtRest(static_cast<int>(PoseBone::Spine3));
                            for (size_t s = 0; s < 2; ++s) {
                                for (size_t w = 1; w < kWingBones; ++w) {
                                    const PoseVec p = pose.wing[s].at[w];
                                    const PoseVec o = back.turn(PoseVec{(s == 0 ? 1.0f : -1.0f) * (p.x + 0.055f), p.y + 0.075f - rest.y, p.z + 1.215f - rest.z});
                                    wing = std::min(wing, flightTestOffLine(PoseVec{chest.x + o.x, chest.y + o.y, chest.z + o.z}, grip, pose.aimWay, length));
                                }
                            }
                            legs = std::min(legs, flightTestOffLine(flightTestJoint(pose, PoseBone::CalfL), grip, pose.aimWay, length));
                            legs = std::min(legs, flightTestOffLine(flightTestJoint(pose, PoseBone::CalfR), grip, pose.aimWay, length));
                        }
                    }
                }
            }
        }
        MESSAGE("weapon ", static_cast<int>(kind), ": ", off, " rad off, ", wing, " m from the wings, ", legs, " m from the knees, other hand ", hand, " m off it");
        CHECK(off < 0.02f);
        CHECK(wing > 0.12f);
        CHECK(legs > 0.15f);
        CHECK(hand < 0.09f);
    }
    // Up, across from one side to the other, and down again.
    FlightFlow flow;
    flow.start(11);
    FlightPose before;
    float turned = 0.0f;
    for (int i = 0; i < 60 * 6; ++i) {
        FlightPoseIn in;
        in.armed = 1.0f;
        in.seconds = static_cast<float>(i) / 60.0f + 3.0f;
        in.lift = 10.0f;
        if (i > 60 && i < 270) {
            flightPoseAim(in, FlightAimKind::Long, 5.0f, i < 160 ? 9.0f : -9.0f, -6.0f, 0.0f);
        }
        flow.follow(in, 1.0f / 60.0f);
        FlightPose pose;
        poser.pose(in, pose);
        flow.settle(in, pose, 1.0f / 60.0f);
        for (size_t b = 0; i > 1 && b < pose.bone.size(); ++b) {
            turned = std::max(turned, flightTestApart(before.bone[b], pose.bone[b]) * 60.0f);
        }
        before = pose;
    }
    MESSAGE("quickest bone ", turned, " rad a second");
    CHECK(turned < 25.0f);
}

TEST_CASE("flight: a flyer with a gun moves about them like a crow, never on a ring, and only fires where its arms reach") {
    int shots = 0;
    for (uint64_t seed = 1; seed <= 3; ++seed) {
        auto sim = flightTestSim(seed);
        entt::registry& reg = sim->things().registry();
        const Entity h = flightTestHarpy(*sim, 40.5f, 80.5f, "HarpyBow");
        FLIGHT_REQUIRE(h != kNoEntity);
        flightTestRouse(*sim, h, CellPos{90, 80, 0});
        const Entity man = flightTestMan(*sim, 90.5f, 80.5f);
        float near = 999.0f;
        float far = 0.0f;
        float low = 999.0f;
        float high = 0.0f;
        int lefts = 0;
        int rights = 0;
        int aims = 0;
        int behind = 0;
        for (int i = 0; i < 30 * 80; ++i) {
            reg.replace<Health>(man, Health{});
            sim->health().refresh(man);
            const Shooter* s = reg.try_get<Shooter>(h);
            const bool fired = s != nullptr && s->phase == ShotPhase::Firing;
            sim->step();
            if (!reg.valid(h) || sim->flight().of(h) == nullptr) {
                break;
            }
            const Flight& f = *sim->flight().of(h);
            const Position& her = reg.get<Position>(h);
            const Position& him = reg.get<Position>(man);
            const float off = std::fabs(flightTestWrap(std::atan2(him.y - her.y, him.x - her.x) - f.yaw));
            const Shooter* now = reg.try_get<Shooter>(h);
            if (f.phase == FlightPhase::Fly && !fired && now != nullptr && now->phase == ShotPhase::Firing) {
                ++shots;
                CHECK(off < sim->flight().rules().fireArc + 0.45f);
            }
            const FighterSystem::FlyAim aim = sim->fighters().flyAim(h);
            aims += aim.on ? 1 : 0;
            if (aim.on) {
                CHECK(aim.kind == FlightAimKind::Bow);
                CHECK(aim.z < 0.0f);
                behind += off > sim->flight().rules().fireArc + 0.4f ? 1 : 0;
            }
            const float d = std::hypot(her.x - him.x, her.y - him.y);
            if (i > 30 * 20 && f.phase == FlightPhase::Fly) {
                near = std::min(near, d);
                far = std::max(far, d);
                low = std::min(low, f.lift);
                high = std::max(high, f.lift);
                lefts += f.bank > 0.15f ? 1 : 0;
                rights += f.bank < -0.15f ? 1 : 0;
            }
        }
        MESSAGE("seed ", seed, ": ", near, " to ", far, " m off, ", low, " to ", high, " m up, banked left ", lefts, ", right ", rights, ", aimed ", aims, " steps");
        CHECK(far - near > 12.0f);
        CHECK(high - low > 4.0f);
        CHECK(lefts > 60);
        CHECK(rights > 60);
        CHECK(aims > 200);
        CHECK(behind == 0);
    }
    CHECK(shots >= 6);
}

TEST_CASE("flight: one with a blade goes round to their side or their back before it dives, and they see it less") {
    int behind = 0;
    int flank = 0;
    int all = 0;
    for (uint64_t seed = 1; seed <= 8; ++seed) {
        auto sim = flightTestSim(seed);
        entt::registry& reg = sim->things().registry();
        const Entity h = flightTestHarpy(*sim, 50.5f, 80.5f);
        FLIGHT_REQUIRE(h != kNoEntity);
        flightTestRouse(*sim, h, CellPos{90, 80, 0});
        const Entity man = flightTestMan(*sim, 90.5f, 80.5f);
        float before = 0.0f;
        for (int i = 0; i < 30 * 70; ++i) {
            reg.replace<Health>(man, Health{});
            sim->health().refresh(man);
            Posture& p = reg.get_or_emplace<Posture>(man);
            p.facingX = -1.0f;  // he looks to where she first came from
            p.facingY = 0.0f;
            const Position& her = reg.get<Position>(h);
            const Position& him = reg.get<Position>(man);
            before = std::fabs(flightTestWrap(std::atan2(her.y - him.y, her.x - him.x) - 3.1415927f));
            sim->step();
            const int dives = flightTestCount(*sim, "dive") + flightTestCount(*sim, "dive with weapon");
            if (dives > 0) {
                ++all;
                behind += before >= sim->flight().rules().behindFrom - 0.1f ? 1 : 0;
                flank += before >= sim->flight().rules().flankFrom - 0.1f && before < sim->flight().rules().behindFrom - 0.1f ? 1 : 0;
            }
        }
    }
    MESSAGE(all, " dives, from behind ", behind, ", from the side ", flank);
    CHECK(all >= 12);
    CHECK(behind * 3 >= all);
    CHECK(flank >= 1);
    CHECK((behind + flank) * 3 >= all * 2);
}
