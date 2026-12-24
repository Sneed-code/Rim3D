// Hanging power wires (docs/design/power-wires.md).
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Power.h"
#include "ColonySim/Random.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Roads.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Wires.h"
#include "FuelTestHelper.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define WIRE_REQUIRE(...)                                   \
    do {                                                    \
        const bool wireOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(wireOk, #__VA_ARGS__);                \
        if (!wireOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> wireDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        CHECK(errors.empty());
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct WireFixture {
    Sim sim;
    std::string error;
    explicit WireFixture(int size = 64) : sim(settings(size), wireDefs()) {
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                sim.plants().remove(CellPos{x, y, 0});
            }
        }
    }
    static SimSettings settings(int size) {
        SimSettings s;
        s.seed = 5;
        s.mapSize = size;
        s.wildAnimals = 0;
        s.flatMap = true;
        s.checkpointEvery = 0;
        return s;
    }
    Entity put(const char* def, int x, int y, int level = 0) { return testFueled(sim, sim.things().spawn(def, CellPos{x, y, level}, 1, Rot4::North)); }
    void run(int steps) {
        for (int i = 0; i < steps; ++i) {
            sim.step();
        }
    }
    uint32_t wire(int ax, int ay, int bx, int by) { return sim.wires().place(CellPos{ax, ay, 0}, CellPos{bx, by, 0}, error); }
    uint32_t strung(int ax, int ay, int bx, int by) {
        const uint32_t id = wire(ax, ay, bx, by);
        sim.wires().finish(id);
        return id;
    }
    Entity builder(int x, int y) {
        const Entity pawn = sim.things().spawn("Human", CellPos{x, y, 0});
        sim.jobs().addWorker(pawn);
        Colonist c;
        c.firstName = "Ada";
        c.lastName = "Vale";
        c.age = 31;
        c.skills.push_back(SkillRecord{"Construction", 8, Passion::None, 0.0f, false});
        sim.things().registry().emplace<Colonist>(pawn, c);
        for (int h = 0; h < 24; ++h) {
            sim.submit(SetScheduleCommand{pawn, h, ScheduleKind::Work});
        }
        return pawn;
    }
    bool sawEvent(EventType type) const {
        return std::any_of(sim.events().begin(), sim.events().end(), [&](const Event& e) { return e.type == type; });
    }
};

// A generator, a post beside a conduit from it, a wire over 12 m to another post, and a lamp beside that.
struct WireLine {
    Entity generator, postA, postB, lamp;
    uint32_t id = 0;
};

WireLine wireLine(WireFixture& f, bool strung = true) {
    WireLine l;
    l.generator = f.put("WoodFiredGenerator", 10, 10);
    f.put("PowerConduit", 12, 10);
    l.postA = f.put("PowerPost", 13, 10);
    l.postB = f.put("PowerPost", 25, 10);
    l.lamp = f.put("StandingLamp", 26, 10);
    l.id = strung ? f.strung(13, 10, 25, 10) : f.wire(13, 10, 25, 10);
    f.sim.step();
    return l;
}

}  // namespace

TEST_CASE("Wires: a strung wire joins two posts on the same grid as the conduits, and a planned one doesn't") {
    WireFixture f;
    const WireLine l = wireLine(f, false);
    WIRE_REQUIRE(l.id != 0);
    f.run(3);
    CHECK_FALSE(f.sim.power().powered(l.lamp));
    CHECK(f.sim.wires().finish(l.id));
    f.run(2);
    CHECK(f.sim.power().powered(l.lamp));
    CHECK(f.sim.power().netOf(l.lamp) == f.sim.power().netOf(l.generator));
    CHECK(f.sim.power().nets().size() == 1);
}

TEST_CASE("Wires: a machine needs no pole, a wall takes a bracket, and both are on the grid") {
    WireFixture f;
    const Entity generator = f.put("WoodFiredGenerator", 10, 10);
    f.sim.things().spawn("Wall", CellPos{22, 10, 0}, 1, Rot4::North);
    const Entity lamp = f.put("StandingLamp", 23, 10);
    const uint32_t id = f.strung(10, 10, 22, 10);
    WIRE_REQUIRE(id != 0);
    f.run(2);
    CHECK(f.sim.power().powered(lamp));
    CHECK(f.sim.power().netOf(lamp) == f.sim.power().netOf(generator));
    const Wire* w = f.sim.wires().find(id);
    CHECK(f.sim.wires().end(*w, 0).kind == WireEndKind::Machine);
    CHECK(f.sim.wires().end(*w, 1).kind == WireEndKind::Wall);
    // Nothing hangs from a conduit, a floor or a chair.
    CHECK_FALSE(f.sim.wires().whyNoEnd(CellPos{40, 40, 0}).empty());
}

TEST_CASE("Wires: sag grows with the square of the length, and the wire is longer than the gap") {
    WireFixture f(128);
    f.put("UtilityPole", 20, 10);
    f.put("UtilityPole", 20, 20);
    f.put("UtilityPole", 20, 40);
    const WirePlan a = f.sim.wires().plan(CellPos{20, 10, 0}, CellPos{20, 20, 0});
    const WirePlan b = f.sim.wires().plan(CellPos{20, 20, 0}, CellPos{20, 40, 0});
    CHECK(a.whyNot == "");
    CHECK(b.whyNot == "");
    CHECK(b.span.sag == doctest::Approx(a.span.sag * 4.0f).epsilon(0.02));
    CHECK(b.span.length > b.span.ground);
    CHECK(b.span.at(0.5f).z == doctest::Approx(b.span.a.z - b.span.sag).epsilon(0.01));
    CHECK(b.copper == static_cast<int>(std::ceil(b.span.length * 0.25f)));
    // Too far for one pole pair, and why.
    f.put("UtilityPole", 20, 80);
    CHECK(f.sim.wires().plan(CellPos{20, 40, 0}, CellPos{20, 80, 0}).whyNot.find("too far") == 0);
    // The longest is the shorter of the two ends'.
    f.put("PowerPost", 20, 90);
    CHECK(f.sim.wires().plan(CellPos{20, 80, 0}, CellPos{20, 90, 0}).maxSpan == doctest::Approx(14.0f));
}

TEST_CASE("Wires: every kind of pole reaches its longest span over flat ground") {
    WireFixture f(128);
    f.put("PowerPost", 10, 10);
    f.put("PowerPost", 24, 10);
    f.put("UtilityPole", 10, 20);
    f.put("UtilityPole", 40, 20);
    f.put("PowerPylon", 10, 40);
    f.put("PowerPylon", 80, 40);
    CHECK(f.sim.wires().plan(CellPos{10, 10, 0}, CellPos{24, 10, 0}).whyNot == "");
    CHECK(f.sim.wires().plan(CellPos{10, 20, 0}, CellPos{40, 20, 0}).whyNot == "");
    const WirePlan far = f.sim.wires().plan(CellPos{10, 40, 0}, CellPos{80, 40, 0});
    CHECK(far.whyNot == "");
    CHECK(far.clearance > 4.5f);
}

TEST_CASE("Wires: a wire is refused through a house and goes over it from a wall's mast or a taller pole") {
    WireFixture f(96);
    // A room 6 m wide between two posts.
    for (int x = 20; x <= 26; ++x) {
        for (int y = 20; y <= 26; ++y) {
            if (x == 20 || x == 26 || y == 20 || y == 26) {
                f.sim.things().spawn("Wall", CellPos{x, y, 0}, 1, Rot4::North);
            }
        }
    }
    f.run(2);
    f.put("Battery", 17, 23);
    f.put("Battery", 29, 23);
    CHECK(f.sim.wires().plan(CellPos{17, 23, 0}, CellPos{29, 23, 0}).whyNot.find("in the way") != std::string::npos);
    f.put("UtilityPole", 15, 23);
    f.put("UtilityPole", 31, 23);
    CHECK(f.sim.wires().plan(CellPos{15, 23, 0}, CellPos{31, 23, 0}).whyNot == "");
    // From the wall on the far side across the roof: up its mast.
    const WirePlan over = f.sim.wires().plan(CellPos{26, 23, 0}, CellPos{15, 23, 0});
    CHECK(over.whyNot == "");
    CHECK(over.a.high);
}

TEST_CASE("Wires: poles hold only so many, and a line running through shares its insulator") {
    WireFixture f;
    f.put("PowerPost", 20, 20);
    f.put("PowerPost", 20, 30);
    f.put("PowerPost", 20, 10);
    const uint32_t in = f.strung(20, 10, 20, 20);
    const uint32_t out = f.strung(20, 20, 20, 30);
    WIRE_REQUIRE(in != 0);
    WIRE_REQUIRE(out != 0);
    CHECK(f.sim.wires().find(in)->b.slot == f.sim.wires().find(out)->a.slot);
    CHECK(f.wire(20, 20, 20, 30) == 0);  // twice the same
    f.put("PowerPost", 30, 20);
    f.put("PowerPost", 12, 20);
    CHECK(f.wire(20, 20, 30, 20) != 0);
    CHECK(f.wire(20, 20, 12, 20) != 0);
    f.put("PowerPost", 28, 28);
    CHECK(f.wire(20, 20, 28, 28) == 0);
    CHECK(f.error.find("as many") != std::string::npos);
}

TEST_CASE("Wires: a builder fetches copper, climbs one post, walks over, climbs the other, and the lamp comes on") {
    WireFixture f;
    const Entity ada = f.builder(18, 14);
    const WireLine l = wireLine(f, false);
    WIRE_REQUIRE(l.id != 0);
    f.sim.things().spawn("Copper", CellPos{18, 12, 0}, 20);
    bool climbed = false;
    bool paidOut = false;
    float highest = 0.0f;
    int steps = 0;
    for (; steps < 20000 && !f.sim.power().powered(l.lamp); ++steps) {
        f.sim.step();
        const WirePose pose = f.sim.jobs().wirePose(ada);
        climbed = climbed || pose.climbing;
        paidOut = paidOut || (pose.carrying && !pose.at);
        highest = std::max(highest, pose.lift);
        if (pose.at) {  // hugging the post, never inside it
            const float d = std::sqrt(std::pow(pose.x - (pose.x < 19.0f ? 13.5f : 25.5f), 2.0f) + std::pow(pose.y - 10.5f, 2.0f));
            CHECK(d < 0.5f);
        }
    }
    CHECK(f.sim.power().powered(l.lamp));
    CHECK(climbed);
    CHECK(paidOut);
    CHECK(highest == doctest::Approx(4.42f - 1.65f).epsilon(0.03));
    const Wire* w = f.sim.wires().find(l.id);
    WIRE_REQUIRE(w != nullptr);
    CHECK(w->state == WireState::Strung);
    CHECK(f.sim.wires().copperMissing(*w) == 0);
    int copper = 0;
    for (const auto [e, thing, stack] : f.sim.things().registry().view<const Thing, const StackCount>().each()) {
        (void)e;
        copper += thing.def == f.sim.wires().material() ? stack.count : 0;
    }
    CHECK(copper + w->copper == 20);
    // It comes down again, and the pole is left to itself.
    f.run(600);
    CHECK_FALSE(f.sim.jobs().wirePose(ada).at);
}

TEST_CASE("Wires: shots tear a wire, its lamp goes dark, and a builder mends it for nothing") {
    WireFixture f;
    const WireLine l = wireLine(f);
    f.run(2);
    WIRE_REQUIRE(f.sim.power().powered(l.lamp));
    const Wire* w = f.sim.wires().find(l.id);
    const WirePoint mid = f.sim.wires().span(*w).at(0.6f);
    f.sim.wires().shot(mid.x, mid.y - 3.0f, mid.z, mid.x, mid.y + 3.0f, mid.z, 0.3f, 50.0f);
    CHECK(f.sim.wires().find(l.id)->state == WireState::Strung);  // stopped short of it
    f.sim.wires().shot(mid.x, mid.y - 3.0f, mid.z + 0.4f, mid.x, mid.y + 3.0f, mid.z + 0.4f, 1.0f, 50.0f);
    CHECK(f.sim.wires().find(l.id)->state == WireState::Strung);  // over it
    f.sim.wires().shot(mid.x, mid.y - 3.0f, mid.z, mid.x, mid.y + 3.0f, mid.z, 1.0f, 50.0f);
    CHECK(f.sim.wires().find(l.id)->state == WireState::Broken);
    CHECK(f.sim.wires().find(l.id)->breakAt == doctest::Approx(0.6f).epsilon(0.02));
    f.run(2);
    CHECK_FALSE(f.sim.power().powered(l.lamp));
    const WireTail a = f.sim.wires().tail(*f.sim.wires().find(l.id), 0);
    const WireTail b = f.sim.wires().tail(*f.sim.wires().find(l.id), 1);
    CHECK(a.there);
    CHECK(b.there);
    CHECK(a.live);         // the generator's side
    CHECK_FALSE(b.live);
    CHECK(a.onGround);
    f.builder(20, 16);
    int steps = 0;
    for (; steps < 20000 && !f.sim.power().powered(l.lamp); ++steps) {
        f.sim.step();
    }
    CHECK(f.sim.power().powered(l.lamp));
    CHECK(f.sim.wires().shocks() == 0);  // mending is done with insulated gloves
}

TEST_CASE("Wires: a real bullet through a wire hurts it") {
    WireFixture f;
    const WireLine l = wireLine(f);
    const WirePoint mid = f.sim.wires().span(*f.sim.wires().find(l.id)).at(0.5f);
    const Entity shooter = f.sim.things().spawn("Human", CellPos{19, 5, 0});
    const DefId rifle = f.sim.defs().idOf("Things", "Gun_BoltActionRifle");
    WIRE_REQUIRE(rifle.valid());
    Rng dice(7);
    const float before = f.sim.wires().find(l.id)->hp;
    f.sim.combat().fireFrom(shooter, rifle, mid.x, mid.y - 4.0f, mid.z, 0, CellPos{19, 6, 0}, mid.x, mid.y + 4.0f, mid.z, 0.0f, dice);
    f.run(8);
    const Wire* w = f.sim.wires().find(l.id);
    CHECK((w->hp < before || w->state == WireState::Broken));
}

TEST_CASE("Wires: a live torn end burns and stuns who touches it, and reaches further through water") {
    WireFixture f;
    const WireLine l = wireLine(f);
    f.run(2);
    f.sim.wires().hurt(l.id, 1000.0f, 0.95f, "test");
    f.run(2);
    const WireTail tail = f.sim.wires().tail(*f.sim.wires().find(l.id), 0);
    WIRE_REQUIRE(tail.live);
    WIRE_REQUIRE(tail.onGround);
    const CellPos on{static_cast<int>(std::floor(tail.tip.x)), static_cast<int>(std::floor(tail.tip.y)), 0};
    const Entity near = f.sim.things().spawn("Human", CellPos{on.x, on.y, 0});
    const Entity away = f.sim.things().spawn("Human", CellPos{on.x, on.y + 3, 0});
    f.run(6);
    CHECK(f.sim.wires().shocks() == 1);
    CHECK(f.sim.things().registry().all_of<Stunned>(near));
    CHECK_FALSE(f.sim.things().registry().all_of<Stunned>(away));
    CHECK(f.sim.wires().dangerAt(tail.tip.x, tail.tip.y, 0));
    CHECK_FALSE(f.sim.wires().dangerLayer().empty());
    f.sim.things().destroy(near);
    for (int y = on.y; y <= on.y + 4; ++y) {
        for (int x = on.x - 1; x <= on.x + 1; ++x) {
            f.sim.editMap().setTerrain(CellPos{x, y, 0}, Terrain::ShallowWater);
        }
    }
    f.run(6);
    CHECK(f.sim.things().registry().all_of<Stunned>(away));
    // The generator's power off: safe.
    f.sim.things().destroy(l.generator);
    f.run(3);
    CHECK_FALSE(f.sim.wires().tail(*f.sim.wires().find(l.id), 0).live);
    CHECK(f.sim.wires().dangerLayer().empty());
}

TEST_CASE("Wires: nobody works beside a live torn end by themselves, who stands there steps off, and whom it knocks out lies clear of it") {
    WireFixture f;
    const WireLine l = wireLine(f);
    f.run(2);
    f.sim.wires().hurt(l.id, 1000.0f, 0.95f, "test");
    f.run(2);
    const WireTail tail = f.sim.wires().tail(*f.sim.wires().find(l.id), 0);
    WIRE_REQUIRE(tail.live);
    WIRE_REQUIRE(tail.onGround);
    entt::registry& reg = f.sim.things().registry();
    const CellPos on{static_cast<int>(std::floor(tail.tip.x)), static_cast<int>(std::floor(tail.tip.y)), 0};
    // Things to haul, on the wire and well away from it, and two people who would, one of them standing on it.
    f.sim.things().spawn("Steel", on, 20);
    const Entity far = f.sim.things().spawn("Steel", CellPos{on.x, on.y + 12, 0}, 20);
    f.sim.submit(CreateStockpileCommand{CellRect{on.x - 3, on.y + 16, 6, 3, 0}, StoragePriority::Normal});
    const Entity stands = f.builder(on.x, on.y);
    const Entity helper = f.builder(on.x + 2, on.y + 8);
    for (const Entity pawn : {stands, helper}) {
        f.sim.submit(SetWorkPriorityCommand{pawn, "Construction", 0});  // or they mend it
    }
    f.run(3000);  // the burn is tended first
    CHECK(f.sim.wires().shocks() <= 1);
    CHECK_FALSE(f.sim.wires().dangerAt(reg.get<Position>(stands).x, reg.get<Position>(stands).y, 0));
    CHECK((!reg.valid(far) || reg.get<Position>(far).y > static_cast<float>(on.y + 14)));  // the rest of the work goes on

    // Somebody whose legs hardly carry them is knocked out by it: thrown clear, shocked no more, and helped without anybody
    // else being hurt.
    const Entity weak = f.builder(on.x, on.y + 6);
    f.sim.submit(SetWorkPriorityCommand{weak, "Construction", 0});
    const Health& health = reg.get<Health>(weak);
    const std::vector<std::string> parts = f.sim.health().partLabels(reg.get<Thing>(weak).def);
    Rng rng(3);
    for (const char* leg : {"left leg", "right leg"}) {
        const auto part = static_cast<int>(std::find(parts.begin(), parts.end(), leg) - parts.begin());
        for (int n = 0; n < 60 && !health.downed; ++n) {
            const Health before = health;
            f.sim.health().applyDamage(weak, f.sim.health().damageTypeId("Blunt"), 1.0f, part, rng);
            if (health.downed) {
                reg.get<Health>(weak) = before;  // one blow less
                break;
            }
        }
    }
    CHECK_FALSE(health.downed);
    for (int i = 0; i < 60 && !health.downed && !health.dead; ++i) {
        reg.get<Position>(weak) = Position{tail.tip.x, tail.tip.y, 0};
        f.run(95);
    }
    f.run(300);
    const uint64_t after = f.sim.wires().shocks();
    CHECK(health.downed);
    CHECK_FALSE(health.dead);
    CHECK_FALSE(f.sim.wires().dangerAt(reg.get<Position>(weak).x, reg.get<Position>(weak).y, 0));
    f.run(1500);
    CHECK(f.sim.wires().shocks() == after);
    CHECK_FALSE(health.dead);
}

TEST_CASE("Wires: a wire torn over an upper floor lies on that floor, and not past its edge") {
    WireFixture f;
    for (const int x : {11, 15, 24, 27}) {  // walls that carry it
        for (int y = 7; y <= 13; ++y) {
            f.put("Wall", x, y);
        }
    }
    for (int y = 7; y <= 13; ++y) {
        for (int x = 11; x <= 27; ++x) {
            f.sim.editMap().setUpperFloor(CellPos{x, y, 1}, x < 16 || x > 23);
        }
    }
    f.put("PowerPost", 13, 10, 1);
    f.put("PowerPost", 25, 10, 1);
    const uint32_t id = f.sim.wires().place(CellPos{13, 10, 1}, CellPos{25, 10, 1}, f.error);
    CHECK_MESSAGE(id != 0, f.error);
    f.sim.wires().finish(id);
    f.run(2);
    f.sim.wires().hurt(id, 1000.0f, 0.95f, "test");
    f.run(2);
    const Wire* w = f.sim.wires().find(id);
    WIRE_REQUIRE(w != nullptr);
    const WireTail tail = f.sim.wires().tail(*w, 0);
    WIRE_REQUIRE(tail.onGround);
    const float floor = f.sim.map().groundHeight(CellPos{14, 10, 1});
    CHECK(tail.level == 1);
    CHECK(tail.foot.z == doctest::Approx(floor));
    CHECK(tail.tip.z == doctest::Approx(floor));
    CHECK(tail.tip.x < 16.0f);
    CHECK(wireGround(f.sim.map(), 20.5f, 10.5f, tail.top.z) == doctest::Approx(f.sim.map().heightAt(20.5f, 10.5f, 0)));
}

TEST_CASE("Wires: a blast, a falling tree, a fire and a lost pole each bring one down") {
    SUBCASE("blast") {
        WireFixture f;
        const WireLine l = wireLine(f);
        const WirePoint mid = f.sim.wires().span(*f.sim.wires().find(l.id)).at(0.5f);
        ExplodeCommand boom;
        boom.x = mid.x;
        boom.y = mid.y;
        boom.radius = 5.0f;
        f.sim.submit(boom);
        f.run(3);
        CHECK(f.sim.wires().find(l.id)->state == WireState::Broken);
    }
    SUBCASE("pole gone, and built again") {
        WireFixture f;
        const WireLine l = wireLine(f);
        f.sim.things().destroy(l.postB);
        f.run(2);
        WIRE_REQUIRE(f.sim.wires().find(l.id) != nullptr);
        CHECK(f.sim.wires().find(l.id)->state == WireState::Broken);
        CHECK(f.sim.wires().tail(*f.sim.wires().find(l.id), 0).there);
        CHECK_FALSE(f.sim.wires().tail(*f.sim.wires().find(l.id), 1).there);
        CHECK_FALSE(f.sim.wires().wantsWork(*f.sim.wires().find(l.id)));
        f.put("PowerPost", 25, 10);
        f.run(2);
        CHECK(f.sim.wires().wantsWork(*f.sim.wires().find(l.id)));
    }
    SUBCASE("pole gone for good: coiled up, half the copper back") {
        WireFixture f;
        const WireLine l = wireLine(f);
        const int in = f.sim.wires().find(l.id)->copper;
        f.sim.things().destroy(l.postB);
        f.run(2520);
        CHECK(f.sim.wires().find(l.id) == nullptr);
        int copper = 0;
        for (const auto [e, thing, stack] : f.sim.things().registry().view<const Thing, const StackCount>().each()) {
            (void)e;
            copper += thing.def == f.sim.wires().material() ? stack.count : 0;
        }
        CHECK(copper >= in / 2);
    }
    SUBCASE("both ends gone, one after the other: the copper lies in the same place in a loaded game") {
        // The played game knew how big the first one had been, a loaded one didn't (soak, jungle 384 seed 603 day 3).
        WireFixture f;
        const Entity generator = f.put("WoodFiredGenerator", 10, 10);  // 2 by 2 cells
        const Entity post = f.put("PowerPost", 22, 10);
        const uint32_t id = f.strung(22, 10, 10, 10);
        WIRE_REQUIRE(id != 0);
        f.run(2);
        f.sim.things().destroy(generator);
        f.run(3);
        SaveLoadResult loaded = loadSim(saveSim(f.sim), wireDefs());
        WIRE_REQUIRE(loaded.sim != nullptr);
        for (Sim* sim : {&f.sim, loaded.sim.get()}) {
            sim->things().destroy(post);
            sim->stepMany(3);
            CHECK(sim->wires().find(id) == nullptr);
        }
        CHECK(saveSim(*loaded.sim) == saveSim(f.sim));
    }
    SUBCASE("something built into it") {
        WireFixture f;
        f.put("PowerPost", 10, 10);
        f.put("PowerPost", 22, 10);
        const uint32_t id = f.strung(10, 10, 22, 10);
        f.run(2);
        CHECK(f.sim.wires().find(id)->state == WireState::Strung);
        // A column of walls two storeys high under its middle.
        f.sim.things().spawn("PowerPylon", CellPos{16, 10, 0}, 1, Rot4::North);
        f.run(3);
        const Wire* w = f.sim.wires().find(id);
        std::string why;
        CHECK((w->state == WireState::Strung || !f.sim.wires().wantsWork(*w, &why)));
    }
}

TEST_CASE("Wires: a pole marked to come down waits until its wires are off it") {
    WireFixture f;
    const Entity ada = f.builder(19, 14);
    (void)ada;
    const WireLine l = wireLine(f);
    f.sim.submit(DeconstructCommand{l.postB});
    f.run(2);
    CHECK(f.sim.wires().takingDown(*f.sim.wires().find(l.id)));
    CHECK(f.sim.wires().wantsWork(*f.sim.wires().find(l.id)));
    bool wireFirst = true;
    for (int i = 0; i < 20000 && f.sim.things().registry().valid(l.postB); ++i) {
        f.sim.step();
        wireFirst = wireFirst && (f.sim.things().registry().valid(l.postB) || f.sim.wires().find(l.id) == nullptr);
    }
    CHECK_FALSE(f.sim.things().registry().valid(l.postB));
    CHECK(wireFirst);
    CHECK(f.sim.wires().all().empty());
}

TEST_CASE("Wires: the builder hurt on the pole falls, and one called away slides down before walking") {
    for (const bool hurt : {true, false}) {
        WireFixture f;
        const Entity ada = f.builder(18, 14);
        const WireLine l = wireLine(f, false);
        f.sim.things().spawn("Copper", CellPos{18, 12, 0}, 20);
        for (int i = 0; i < 9000 && f.sim.jobs().wirePose(ada).lift < 2.0f; ++i) {
            f.sim.step();
        }
        WIRE_REQUIRE(f.sim.jobs().wirePose(ada).lift >= 2.0f);
        const entt::registry& reg = f.sim.things().registry();
        // Whoever shoots at her aims up there, not at the foot of the pole.
        float x = 0.0f, y = 0.0f, z = 0.0f;
        CHECK(f.sim.combat().aimPoint(ada, x, y, z));
        const Position& where = reg.get<Position>(ada);
        CHECK(z > f.sim.map().heightAt(where.x, where.y) + 2.0f + 0.5f);
        f.sim.jobs().interrupt(ada, "called away");
        CHECK(reg.all_of<OffPole>(ada));
        if (hurt) {
            continue;
        }
        const Position at = reg.get<Position>(ada);
        f.run(10);
        CHECK(reg.get<Position>(ada).x == at.x);
        f.run(25);
        CHECK_FALSE(reg.all_of<OffPole>(ada));
        CHECK(f.sim.wires().find(l.id) != nullptr);
    }
}

TEST_CASE("Wires: saves, hashes and replays keep them") {
    WireFixture f;
    f.builder(18, 14);
    const WireLine l = wireLine(f, false);
    f.sim.things().spawn("Copper", CellPos{18, 12, 0}, 20);
    f.put("PowerPost", 25, 22);
    f.sim.submit(UnlockResearchCommand{"Electricity"});
    f.sim.submit(WireCommand{WireAction::Place, CellPos{25, 10, 0}, CellPos{25, 22, 0}, 0});
    for (const int steps : {300, 700, 900, 900}) {  // while it fetches, climbs, walks over
        f.run(steps);
        const std::vector<uint8_t> bytes = saveSim(f.sim);
        SaveLoadResult loaded = loadSim(bytes, wireDefs());
        CHECK_MESSAGE(loaded.error.empty(), loaded.error);
        WIRE_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == f.sim.stateHash());
        CHECK(saveSim(*loaded.sim) == bytes);
        Sim& copy = *loaded.sim;
        f.run(150);
        copy.stepMany(150);
        CHECK(copy.stateHash() == f.sim.stateHash());
    }
    CHECK(f.sim.wires().all().size() == 2);
    // Torn and live, then saved.
    f.sim.wires().finish(l.id);
    f.run(3);
    f.sim.wires().hurt(l.id, 1000.0f, 0.9f, "test");
    f.run(20);
    SaveLoadResult torn = loadSim(saveSim(f.sim), wireDefs());
    WIRE_REQUIRE(torn.sim != nullptr);
    f.run(200);
    torn.sim->stepMany(200);
    CHECK(torn.sim->stateHash() == f.sim.stateHash());
    // The replay file.
    Replay back;
    std::string error;
    CHECK_MESSAGE(readReplay(writeReplay(recordReplay(f.sim)), back, error), error);
    const bool found = std::any_of(back.commands.begin(), back.commands.end(), [](const LoggedCommand& c) {
        const auto* w = std::get_if<WireCommand>(&c.command);
        return w != nullptr && w->a == CellPos{25, 10, 0} && w->b == CellPos{25, 22, 0};
    });
    CHECK(found);
}

TEST_CASE("Wires: a crowd round a live torn end gets away from it, and nobody sleeps, eats or builds beside it") {
    // Five who came to put out a fire stood round one, shocked again each time the stun was over, until some were dead (soak, jungle 384 seed 604).
    WireFixture f;
    const WireLine l = wireLine(f);
    f.run(2);
    f.sim.wires().hurt(l.id, 1000.0f, 0.95f, "test");
    f.run(2);
    const WireTail tail = f.sim.wires().tail(*f.sim.wires().find(l.id), 0);
    WIRE_REQUIRE(tail.live);
    WIRE_REQUIRE(tail.onGround);
    entt::registry& reg = f.sim.things().registry();
    const CellPos on{static_cast<int>(std::floor(tail.tip.x)), static_cast<int>(std::floor(tail.tip.y)), 0};
    // The only bed and the only meals lie beside it.
    f.sim.things().spawn("MealSimple", CellPos{on.x, on.y, 0}, 10);
    f.sim.things().spawn("Bed", CellPos{on.x, on.y + 1, 0});
    std::vector<Entity> crowd;
    for (const float side : {-0.3f, -0.15f, 0.0f, 0.15f, 0.3f}) {
        const Entity pawn = f.builder(on.x, on.y);
        reg.get<Position>(pawn) = Position{tail.tip.x + side, tail.tip.y - side, 0};
        f.sim.submit(SetWorkPriorityCommand{pawn, "Construction", 0});  // or they mend it
        reg.get<Needs>(pawn).food = 0.15f;
        reg.get<Needs>(pawn).rest = 0.1f;
        crowd.push_back(pawn);
    }
    f.run(4 * 3600);
    CHECK(f.sim.wires().shocks() <= 15);
    for (const Entity pawn : crowd) {
        CHECK_FALSE(reg.get<Health>(pawn).dead);
        CHECK_FALSE(reg.get<Health>(pawn).downed);
        CHECK_FALSE(f.sim.wires().dangerAt(reg.get<Position>(pawn).x, reg.get<Position>(pawn).y, 0));
    }
}

TEST_CASE("Wires: a live torn end is as live on the first step after loading, and wires wait for the same looks") {
    WireFixture f;
    const WireLine l = wireLine(f);
    f.run(2);
    f.sim.wires().hurt(l.id, 1000.0f, 0.95f, "test");
    f.run(2);
    const WireTail tail = f.sim.wires().tail(*f.sim.wires().find(l.id), 0);
    WIRE_REQUIRE(tail.live);
    WIRE_REQUIRE(tail.onGround);
    f.sim.things().spawn("Human", CellPos{static_cast<int>(std::floor(tail.tip.x)), static_cast<int>(std::floor(tail.tip.y)), 0});
    const std::vector<uint8_t> bytes = saveSim(f.sim);
    SaveLoadResult loaded = loadSim(bytes, wireDefs());
    WIRE_REQUIRE(loaded.sim != nullptr);
    CHECK(saveSim(*loaded.sim) == bytes);
    CHECK(loaded.sim->wires().tail(*loaded.sim->wires().find(l.id), 0).live);
    CHECK_FALSE(loaded.sim->wires().dangerLayer().empty());
    f.run(1);
    loaded.sim->step();
    CHECK(f.sim.wires().shocks() == 1);
    CHECK(loaded.sim->wires().shocks() == 1);
    CHECK(saveSim(*loaded.sim) == saveSim(f.sim));
}

TEST_CASE("Wires: several hundred cost little") {
    WireFixture f(256);
    int made = 0;
    for (int y = 10; y < 240; y += 10) {
        for (int x = 10; x < 240; x += 10) {
            f.put("PowerPost", x, y);
            if (x > 10) {
                made += f.strung(x - 10, y, x, y) != 0 ? 1 : 0;
            }
        }
    }
    CHECK(made > 480);
    f.run(3);
    CHECK(f.sim.power().rebuilds() < 40);
    StepProfile profile;
    f.sim.setProfile(&profile);
    f.run(100);
    f.sim.setProfile(nullptr);
    for (size_t i = 0; i < profile.names.size(); ++i) {
        if (std::string(profile.names[i]) == "wires") {
            MESSAGE("wires: " << profile.ms[i] * 10.0 << " us a step for " << made);
            CHECK(profile.ms[i] / 100.0 < 2.0);
        }
    }
}

TEST_CASE("Wires: the line to a pole not planned yet is the line it gets, and wires are picked by looking at them") {
    WireFixture f;
    const Entity post = f.put("PowerPost", 13, 10);
    CHECK(post != kNoEntity);
    const DefId kind = f.sim.defs().idOf("Things", "PowerPost");
    const WirePlan before = f.sim.wires().planToNew(CellPos{13, 10, 0}, kind, CellPos{24, 12, 0});
    CHECK_MESSAGE(before.whyNot.empty(), before.whyNot);
    CHECK(f.sim.wires().planToNew(CellPos{13, 10, 0}, kind, CellPos{40, 10, 0}).whyNot.rfind("too far", 0) == 0);
    CHECK_FALSE(f.sim.wires().planToNew(CellPos{30, 30, 0}, kind, CellPos{40, 10, 0}).whyNot.empty());
    // Planned together, in one go: the pole's plan, then the wire to it.
    f.sim.submit(UnlockResearchCommand{"Electricity"});
    f.sim.submit(PlaceBlueprintCommand{"PowerPost", "", CellPos{24, 12, 0}, Rot4::North});
    f.sim.submit(WireCommand{WireAction::Place, CellPos{13, 10, 0}, CellPos{24, 12, 0}, 0});
    f.run(2);
    WIRE_REQUIRE(f.sim.wires().all().size() == 1);
    const WireSpan s = f.sim.wires().span(f.sim.wires().all()[0]);
    CHECK(s.length == doctest::Approx(before.span.length).epsilon(0.03));
    CHECK(s.b.z == doctest::Approx(before.span.b.z));
    // From an eye 3 m to the side, through the middle of the wire, and past it.
    const WirePoint mid = s.at(0.5f);
    float along = 0.0f;
    const uint32_t id = f.sim.wires().all()[0].id;
    CHECK(f.sim.wires().nearest(WirePoint{mid.x, mid.y - 3.0f, 1.7f}, WirePoint{mid.x, mid.y + 3.0f, 2.0f * mid.z - 1.7f}, 0.1f, &along) == id);
    CHECK(along == doctest::Approx(0.5f).epsilon(0.05));
    CHECK(f.sim.wires().nearest(WirePoint{mid.x, mid.y - 3.0f, 1.7f}, WirePoint{mid.x, mid.y + 3.0f, 1.7f}, 0.5f, nullptr) == 0);
}

TEST_CASE("Wires: the smoke test's line, from a generator over every kind of pole to a wall, carries power the whole way") {
    WireFixture f(128);
    const int y = 40;
    f.put("WoodFiredGenerator", 10, y);
    f.put("PowerPost", 19, y);
    f.put("UtilityPole", 31, y + 1);
    f.put("UtilityPole", 56, y);
    f.put("PowerPylon", 84, y);
    f.put("Wall", 96, y);
    const int xs[] = {10, 19, 31, 56, 84, 96};
    const int ys[] = {y, y, y + 1, y, y, y};
    for (int i = 1; i < 6; ++i) {
        CHECK_MESSAGE(f.strung(xs[i - 1], ys[i - 1], xs[i], ys[i]) != 0, f.error);
    }
    f.run(3);
    CHECK(f.sim.wires().all().size() == 5);
    CHECK(f.sim.wires().live(f.sim.wires().all().back(), 1));
}

TEST_CASE("Wires: a planned pole turns square to its line, and no wire runs through the pole that holds it") {
    WireFixture f(96);
    f.sim.submit(UnlockResearchCommand{"Electricity"});
    f.sim.submit(PlaceBlueprintCommand{"UtilityPole", "", CellPos{20, 20, 0}, Rot4::North});
    f.sim.submit(PlaceBlueprintCommand{"UtilityPole", "", CellPos{40, 22, 0}, Rot4::North});
    f.sim.submit(WireCommand{WireAction::Place, CellPos{20, 20, 0}, CellPos{40, 22, 0}, 0});
    f.run(2);
    WIRE_REQUIRE(f.sim.wires().all().size() == 1);
    for (const CellPos c : {CellPos{20, 20, 0}, CellPos{40, 22, 0}}) {
        const Entity site = f.sim.construction().buildingSiteAt(c);
        WIRE_REQUIRE(site != kNoEntity);
        CHECK(f.sim.things().registry().get<ConstructionSite>(site).rotation == Rot4::East);
    }
    // A finished pole stays as it is, whichever way its wires leave: eight ways round each kind.
    for (const char* kind : {"PowerPost", "UtilityPole", "PowerPylon"}) {
        const WirePoleSpec* spec = f.sim.wires().pole(f.sim.defs().idOf("Things", kind));
        WIRE_REQUIRE(spec != nullptr);
        for (int k = 0; k < 8; ++k) {
            WireFixture g(96);
            g.put(kind, 48, 48);
            const int dx = static_cast<int>(std::lround(12.0 * std::cos(k * 0.7853982)));
            const int dy = static_cast<int>(std::lround(12.0 * std::sin(k * 0.7853982)));
            g.put(kind, 48 + dx, 48 + dy);
            const WirePlan p = g.sim.wires().plan(CellPos{48, 48, 0}, CellPos{48 + dx, 48 + dy, 0});
            CHECK_MESSAGE(p.whyNot.empty(), p.whyNot);
            const float half = std::string(kind) == "PowerPylon" ? 1.0f : 0.5f;
            for (int i = 0; i <= 200; ++i) {
                const WirePoint q = p.span.at(static_cast<float>(i) / 200.0f);
                CHECK(std::hypot(q.x - 48.0f - half, q.y - 48.0f - half) > spec->core * 0.8f);
                CHECK(std::hypot(q.x - 48.0f - half - static_cast<float>(dx), q.y - 48.0f - half - static_cast<float>(dy)) > spec->core * 0.8f);
            }
        }
    }
}
