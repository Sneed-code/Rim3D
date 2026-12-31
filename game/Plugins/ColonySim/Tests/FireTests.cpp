// Fire and firefighting (task E4, docs/design/fire.md).
#include "ColonySim/Apparel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Filth.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Things.h"
#include "ColonySim/Weather.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// Exceptions are off, so doctest's REQUIRE can't be used: check, and leave the test on failure.
#define FIRE_REQUIRE(...)                                   \
    do {                                                    \
        const bool fireOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                 \
        CHECK(fireOk);                                      \
        if (!fireOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> fireDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A flat map with no plants, clear weather for days and mild air, so the fire is what is tested.
struct FireFixture {
    std::unique_ptr<Sim> simPtr;
    Sim& sim;
    std::vector<Event> seen;

    explicit FireFixture(int size = 64)
        : simPtr(std::make_unique<Sim>(SimSettings{5, size, 0, 0, true, "Human", "Steel", 0}, fireDefs())), sim(*simPtr) {
        for (int y = 0; y < sim.map().height(); ++y) {
            for (int x = 0; x < sim.map().width(); ++x) {
                sim.plants().remove(CellPos{x, y, 0});
            }
        }
        sim.setOutdoorOverride(20.0f);
        sim.weather().force("Clear", 400.0);
    }

    Fire& fire() { return sim.fire(); }
    entt::registry& reg() { return sim.things().registry(); }

    void run(int64_t seconds) {
        for (int64_t i = 0; i < seconds; ++i) {
            sim.step();
            for (const Event& e : sim.events()) {
                if (e.type == EventType::FireStarted || e.type == EventType::FireOut || e.type == EventType::PawnCaughtFire ||
                    e.type == EventType::PawnFireOut || e.type == EventType::PlantRemoved || e.type == EventType::ThingDestroyed) {
                    seen.push_back(e);
                }
            }
        }
    }
    // Steps until the condition holds or `limit` seconds pass; true if it held.
    template <typename F>
    bool runUntil(int64_t limit, F done) {
        for (int64_t i = 0; i < limit; ++i) {
            run(1);
            if (done()) {
                return true;
            }
        }
        return done();
    }
    int seenOf(EventType type, const char* message = nullptr) const {
        int n = 0;
        for (const Event& e : seen) {
            n += e.type == type && (message == nullptr || e.message == message) ? 1 : 0;
        }
        return n;
    }

    void grass(CellPos c) { sim.plants().place(c, sim.defs().idOf("Things", "Plant_Grass"), 1.0f); }
    void grassPatch(int x0, int y0, int w, int h) {
        for (int y = y0; y < y0 + h; ++y) {
            for (int x = x0; x < x0 + w; ++x) {
                grass(CellPos{x, y, 0});
            }
        }
    }
    int grassLeft() { return static_cast<int>(sim.plants().count()); }

    Entity colonist(CellPos cell, bool withNeeds = false) {
        const Entity pawn = sim.things().spawn("Human", cell);
        Colonist c;
        reg().emplace<Colonist>(pawn, c);
        sim.jobs().addWorker(pawn, {}, withNeeds);
        sim.submit(SetWorkPriorityCommand{pawn, "Firefighter", 1});
        return pawn;
    }

    // A ring of walls round x0..x1 by y0..y1, with a door at `door` if it is on the ring.
    void ring(int x0, int y0, int x1, int y1, CellPos door = CellPos{-1, -1, 0}) {
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                if (x == x0 || x == x1 || y == y0 || y == y1) {
                    sim.things().spawn(CellPos{x, y, 0} == door ? "Door" : "Wall", CellPos{x, y, 0});
                }
            }
        }
        sim.rooms().setInstantRoofs(true);  // roofed at once: these tests are about fire, not builders
        sim.rooms().update();
    }
};

}  // namespace

TEST_CASE("Fire: it starts only where something can burn") {
    FireFixture f;
    const CellPos bare{10, 10, 0};
    CHECK(!f.fire().ignite(bare));
    CHECK(f.fire().count() == 0);

    const CellPos grass{12, 10, 0};
    f.grass(grass);
    CHECK(f.fire().ignite(grass));
    CHECK(f.fire().burning(grass));
    CHECK(f.fire().sizeAt(grass) == doctest::Approx(f.fire().numbers().startSize));
    CHECK(!f.fire().ignite(grass));  // already burning

    // Steel, water and rock don't burn, however hard it is forced.
    const CellPos steel{14, 10, 0};
    f.sim.things().spawn("Steel", steel, 10);
    CHECK(f.fire().flammabilityAt(steel) == 0.0f);
    CHECK(!f.fire().ignite(steel));
    const_cast<Map&>(f.sim.map()).setTerrain(CellPos{16, 10, 0}, Terrain::Water);
    const_cast<Map&>(f.sim.map()).setTerrain(CellPos{18, 10, 0}, Terrain::Rock);
    CHECK(!f.fire().ignite(CellPos{16, 10, 0}, 0.0f, true));
    CHECK(!f.fire().ignite(CellPos{18, 10, 0}, 0.0f, true));
    CHECK(!f.fire().ignite(CellPos{-1, 10, 0}, 0.0f, true));

    // Wood does, and so does the table it makes.
    f.sim.things().spawn("WoodLog", CellPos{20, 10, 0}, 20);
    CHECK(f.fire().flammabilityAt(CellPos{20, 10, 0}) == doctest::Approx(1.0f));
    CHECK(f.fire().flammabilityAt(grass) == doctest::Approx(1.3f));
}

TEST_CASE("Fire: a command lights a cell or a pawn, and says why it could not") {
    FireFixture f;
    f.grass(CellPos{10, 10, 0});
    const Entity pawn = f.sim.things().spawn("Human", CellPos{30, 30, 0});
    const uint64_t good = f.sim.submit(IgniteCommand{CellPos{10, 10, 0}, 0.0f, kNoEntity, false});
    const uint64_t bad = f.sim.submit(IgniteCommand{CellPos{11, 11, 0}, 0.0f, kNoEntity, false});
    const uint64_t pawnCmd = f.sim.submit(IgniteCommand{CellPos{}, 0.0f, pawn, false});
    f.sim.step();
    bool badFailed = false;
    bool goodFailed = false;
    for (const Event& e : f.sim.events()) {
        if (e.type == EventType::CommandFailed) {
            badFailed = badFailed || e.command == bad;
            goodFailed = goodFailed || e.command == good || e.command == pawnCmd;
        }
    }
    CHECK(badFailed);
    CHECK(!goodFailed);
    bool started = false;
    for (const Event& e : f.sim.events()) {
        started = started || (e.type == EventType::FireStarted && e.cell == CellPos{10, 10, 0});
    }
    CHECK(started);
    CHECK(f.fire().burning(CellPos{10, 10, 0}));
    CHECK(f.fire().pawnBurning(pawn));
}

TEST_CASE("Fire: grass burns up, the fire dies, and the ground is left burnt") {
    FireFixture f;
    const CellPos c{20, 20, 0};
    f.grass(c);
    f.fire().ignite(c);
    CHECK(f.runUntil(3 * kSecondsPerHour, [&] { return f.fire().count() == 0; }));
    CHECK(!f.sim.plants().has(c));
    CHECK(f.fire().burnt(c));
    CHECK(f.seenOf(EventType::PlantRemoved) == 1);
    CHECK(f.seenOf(EventType::FireOut) == 1);
    CHECK(f.fire().started() == 1);
    // The snapshot shows the burnt ground, and the ground fades back after the days the rules say.
    Snapshot snap;
    f.sim.writeSnapshot(snap);
    CHECK(std::find(snap.burnt.begin(), snap.burnt.end(), c) != snap.burnt.end());
    f.run(8 * kSecondsPerDay);
    CHECK(!f.fire().burnt(c));
}

TEST_CASE("Fire: it spreads over grass and burns the patch") {
    FireFixture f;
    f.grassPatch(20, 20, 15, 15);
    CHECK(f.grassLeft() == 225);
    f.fire().ignite(CellPos{27, 27, 0});
    size_t peak = 0;
    CHECK(f.runUntil(8 * kSecondsPerHour, [&] {
        peak = std::max(peak, f.fire().count());
        return f.fire().count() == 0;
    }));
    CHECK(peak > 10);
    CHECK(f.grassLeft() < 10);
    // The bare ground round the patch never caught.
    CHECK(!f.fire().burnt(CellPos{15, 27, 0}));
    CHECK(f.fire().started() > 100);
}

TEST_CASE("Fire: sparks don't jump a stone wall, but do jump open ground") {
    // RimWorld's sparks need a clear line (Fire.TrySpread): logs burning against a granite wall can't light the logs
    // stacked on the other side, two cells away, while the same pair with nothing between them catches. (A steel wall
    // burns, at 40% of wood's flammability, so a fire can still eat through one.)
    FireFixture f(64);
    f.ring(20, 20, 30, 30);
    for (int y = 20; y <= 30; ++y) {
        for (int x = 20; x <= 30; ++x) {
            const Entity wall = f.sim.map().buildingAt(CellPos{x, y, 0});
            if (wall != kNoEntity) {
                f.reg().emplace_or_replace<BuiltOf>(wall, BuiltOf{f.sim.defs().idOf("Things", "BlocksGranite")});
            }
        }
    }
    FIRE_REQUIRE(f.fire().flammabilityAt(CellPos{20, 25, 0}) == 0.0f);
    std::vector<Entity> inside;
    std::vector<Entity> across;
    for (int y = 22; y <= 28; ++y) {
        f.sim.things().spawn("WoodLog", CellPos{19, y, 0}, 75);   // against the wall, outside
        inside.push_back(f.sim.things().spawn("WoodLog", CellPos{21, y, 0}, 75));
        f.sim.things().spawn("WoodLog", CellPos{40, y, 0}, 75);   // the same, two cells apart in the open
        across.push_back(f.sim.things().spawn("WoodLog", CellPos{42, y, 0}, 75));
    }
    for (int y = 22; y <= 28; ++y) {
        const bool lit = f.fire().ignite(CellPos{19, y, 0}) && f.fire().ignite(CellPos{40, y, 0});
        FIRE_REQUIRE(lit);
    }
    bool insideCaught = false;
    bool acrossCaught = false;
    f.runUntil(12 * kSecondsPerHour, [&] {
        for (int y = 22; y <= 28; ++y) {
            insideCaught = insideCaught || f.fire().burning(CellPos{21, y, 0});
            acrossCaught = acrossCaught || f.fire().burning(CellPos{42, y, 0});
        }
        return f.fire().count() == 0;
    });
    CHECK_FALSE(insideCaught);
    CHECK(acrossCaught);
    for (const Entity e : inside) {
        CHECK(f.sim.things().exists(e));
    }
}

TEST_CASE("Fire: a table burns down to ash") {
    FireFixture f;
    const Entity table = f.sim.things().spawn("Table1x2", CellPos{30, 30, 0});
    FIRE_REQUIRE(table != kNoEntity);
    const CellPos c = cellOf(f.reg().get<Position>(table));
    CHECK(f.fire().flammabilityAt(c) > 0.0f);
    FIRE_REQUIRE(f.fire().ignite(c));
    CHECK(f.runUntil(12 * kSecondsPerHour, [&] { return !f.sim.things().exists(table); }));
    CHECK(f.fire().burntUp() >= 1);
    CHECK(f.sim.filth().cellCount() > 0);
    CHECK(f.runUntil(2 * kSecondsPerHour, [&] { return f.fire().count() == 0; }));
}

// Soak, home map 500 seed 515 day 4: four cells of wood floor burned for a day and more, with nothing else left on them.
TEST_CASE("Fire: a fire on a bare wood floor burns the floor away in three hours and goes out") {
    FireFixture f;
    const CellPos c{30, 30, 0};
    f.sim.floors().set(c, f.sim.defs().idOf("Terrain", "WoodFloor"));
    FIRE_REQUIRE(f.sim.floors().at(c).valid());
    FIRE_REQUIRE(f.fire().ignite(c));
    f.run(2 * kSecondsPerHour);
    CHECK(f.fire().burning(c));  // a floor lasts a while
    CHECK(f.sim.floors().at(c).valid());
    CHECK(f.runUntil(3 * kSecondsPerHour, [&] { return f.fire().count() == 0; }));
    CHECK_FALSE(f.sim.floors().at(c).valid());
    CHECK(f.fire().burnt(c));
}

TEST_CASE("Fire: rain keeps a fire from starting in the open and puts out one that is lit, but not under a roof") {
    FireFixture f;
    f.grass(CellPos{10, 10, 0});
    f.fire().ignite(CellPos{10, 10, 0});
    f.sim.weather().force("Rain", 100.0);
    f.run(3 * kSecondsPerHour);  // the rain takes over from the clear sky
    CHECK(f.sim.weather().effects().extinguishesFire);
    CHECK(f.sim.weather().effects().rainRate > 0.4f);

    f.grass(CellPos{40, 40, 0});
    CHECK(!f.fire().ignite(CellPos{40, 40, 0}));
    // Forced, it fades in a few minutes without eating the grass.
    CHECK(f.fire().ignite(CellPos{40, 40, 0}, 0.0f, true));
    CHECK(f.runUntil(kSecondsPerHour, [&] { return !f.fire().burning(CellPos{40, 40, 0}); }));
    CHECK(f.sim.plants().has(CellPos{40, 40, 0}));

    // In a roofed room the rain doesn't reach.
    f.ring(10, 30, 16, 36);
    f.grass(CellPos{13, 33, 0});
    CHECK(f.fire().ignite(CellPos{13, 33, 0}));
    f.run(5 * 60);
    CHECK(f.fire().burning(CellPos{13, 33, 0}));
}

TEST_CASE("Fire: deep snow stops a fire starting") {
    FireFixture f;
    f.sim.setOutdoorOverride(-5.0f);
    f.sim.weather().force("SnowHard", 100.0);
    f.grass(CellPos{40, 40, 0});
    CHECK(f.fire().ignite(CellPos{40, 40, 0}));  // a clear sky so far: it takes
    f.fire().extinguish(CellPos{40, 40, 0}, 10.0f);
    f.run(24 * kSecondsPerHour);
    CHECK(f.sim.weather().snowDepth(CellPos{40, 40, 0}) >= f.fire().numbers().snowBlocksAt);
    CHECK(!f.fire().ignite(CellPos{40, 40, 0}));
}

TEST_CASE("Fire: a pawn standing in a fire catches fire, is hurt and burns out") {
    FireFixture f;
    f.grassPatch(30, 30, 3, 3);
    const Entity pawn = f.sim.things().spawn("Human", CellPos{31, 31, 0});
    FIRE_REQUIRE(pawn != kNoEntity);
    f.fire().ignite(CellPos{31, 31, 0});
    CHECK(f.runUntil(3 * kSecondsPerHour, [&] { return f.fire().pawnBurning(pawn); }));
    CHECK(f.seenOf(EventType::PawnCaughtFire) == 1);
    Snapshot snap;
    f.sim.writeSnapshot(snap);
    const ThingView* view = snap.find(pawn);
    FIRE_REQUIRE(view != nullptr);
    CHECK(view->onFire);
    f.run(20 * 60);
    CHECK(!f.reg().get<Health>(pawn).injuries.empty());
    // It burns out by itself within the time the rules give (up to 1.25 times 300 ticks).
    CHECK(f.runUntil(2 * kSecondsPerHour, [&] { return !f.fire().pawnBurning(pawn); }));
    CHECK(f.seenOf(EventType::PawnFireOut) >= 1);  // standing in the burning grass it may catch again
}

TEST_CASE("Fire: a pawn that cannot burn does not catch fire") {
    FireFixture f;
    f.fire().setPawnFactor([](Entity) { return 0.0f; });
    f.grass(CellPos{30, 30, 0});
    const Entity pawn = f.sim.things().spawn("Human", CellPos{30, 30, 0});
    f.fire().ignite(CellPos{30, 30, 0});
    f.run(2 * kSecondsPerHour);
    CHECK(!f.fire().pawnBurning(pawn));
    CHECK(!f.fire().setPawnAlight(pawn, f.sim.time().seconds));
    CHECK(f.fire().setPawnAlight(pawn, f.sim.time().seconds, true));
}

TEST_CASE("Fire: wading in past the knees puts out a burning body") {
    FireFixture f;
    for (int x = 2; x < 6; ++x) {
        const_cast<Map&>(f.sim.map()).setTerrain(CellPos{x, 5, 0}, Terrain::ShallowWater);  // 0.5 m deep (docs/design/water.md)
    }
    const Entity wet = f.sim.things().spawn("Human", CellPos{3, 5, 0});
    const Entity dry = f.sim.things().spawn("Human", CellPos{40, 40, 0});
    CHECK(f.fire().setPawnAlight(wet, f.sim.time().seconds, true));
    CHECK(f.fire().setPawnAlight(dry, f.sim.time().seconds, true));
    for (int i = 0; i < 400 && f.fire().pawnBurning(wet); ++i) {
        f.sim.step();
    }
    CHECK(!f.fire().pawnBurning(wet));
    CHECK(f.fire().pawnBurning(dry));  // the one on dry ground burns on
}

TEST_CASE("Fire: a colonist with the Firefighter work type beats out a fire in the home area, and ignores one outside") {
    FireFixture f;
    f.sim.submit(SetHomeAreaCommand{CellRect{8, 8, 20, 20, 0}, true});
    f.sim.step();
    CHECK(f.fire().home(CellPos{10, 10, 0}));
    CHECK(!f.fire().home(CellPos{40, 40, 0}));
    f.colonist(CellPos{16, 16, 0});

    f.grass(CellPos{12, 12, 0});
    f.grass(CellPos{45, 45, 0});
    f.fire().ignite(CellPos{12, 12, 0});
    f.fire().ignite(CellPos{45, 45, 0});
    CHECK(f.runUntil(1200, [&] { return !f.fire().burning(CellPos{12, 12, 0}); }));
    CHECK(f.seenOf(EventType::FireOut, "beaten") == 1);
    CHECK(f.sim.plants().has(CellPos{12, 12, 0}));  // put out before it ate the grass
    // The one outside the home area was left alone.
    CHECK(f.fire().burning(CellPos{45, 45, 0}));
}

TEST_CASE("Fire: one colonist beats a full-size fire out in minutes, at RimWorld's beat") {
    // RimWorld's beat takes 0.32 off the fire every 66 ticks: a fire of the largest size (1.75) is out in about six
    // beats, under ten game minutes, so a firefighter keeps ahead of a burning room instead of losing it cell by cell.
    FireFixture f;
    f.sim.submit(SetHomeAreaCommand{CellRect{8, 8, 30, 30, 0}, true});
    f.sim.step();
    const Entity table = f.sim.things().spawn("Table1x2", CellPos{20, 20, 0});
    FIRE_REQUIRE(table != kNoEntity);
    const CellPos c = cellOf(f.reg().get<Position>(table));
    FIRE_REQUIRE(f.fire().ignite(c, 1.75f));
    f.colonist(CellPos{c.x + 2, c.y, 0});
    CHECK(f.runUntil(12 * 60, [&] { return !f.fire().burning(c); }));
    CHECK(f.seenOf(EventType::FireOut, "beaten") >= 1);
}

TEST_CASE("Fire: a colonist whose hands barely work still beats a fire out") {
    // At 7% hands the fire grew faster than it was beaten, and the pawn stood at it for hours (soak, tropical swamp 256 seed 6 day 4).
    FireFixture f;
    f.sim.submit(SetHomeAreaCommand{CellRect{8, 8, 30, 30, 0}, true});
    f.sim.step();
    const Entity table = f.sim.things().spawn("Table1x2", CellPos{20, 20, 0});
    FIRE_REQUIRE(table != kNoEntity);
    const CellPos c = cellOf(f.reg().get<Position>(table));
    const Entity pawn = f.colonist(CellPos{c.x + 2, c.y, 0});
    // Bruise after bruise on both arms, until they hardly do anything.
    const std::vector<std::string> labels = f.sim.health().partLabels(f.reg().get<Thing>(pawn).def);
    Rng rng(99);
    for (int i = 0; i < 60 && f.sim.health().capacityValue(pawn, "Manipulation") >= 0.08f; ++i) {
        for (const char* arm : {"left arm", "right arm"}) {
            const int part = static_cast<int>(std::find(labels.begin(), labels.end(), arm) - labels.begin());
            f.sim.health().applyDamage(pawn, f.sim.health().damageTypeId("Blunt"), 1.0f, part, rng);
        }
    }
    const float hands = f.sim.health().capacityValue(pawn, "Manipulation");
    CAPTURE(hands);
    FIRE_REQUIRE((hands > 0.0f && hands < 0.08f));
    FIRE_REQUIRE(f.fire().ignite(c, 0.5f));
    CHECK(f.runUntil(12 * 60, [&] { return !f.fire().burning(c); }));
    CHECK(f.seenOf(EventType::FireOut, "beaten") >= 1);
}

TEST_CASE("Fire: a colonist puts out a burning friend wherever they are") {
    FireFixture f;
    f.sim.submit(SetHomeAreaCommand{CellRect{0, 0, 5, 5, 0}, true});
    const Entity victim = f.colonist(CellPos{40, 40, 0});
    f.colonist(CellPos{44, 40, 0});
    f.grass(CellPos{40, 40, 0});
    f.sim.submit(IgniteCommand{CellPos{}, 0.0f, victim, false});
    f.run(1);
    FIRE_REQUIRE(f.fire().pawnBurning(victim));
    CHECK(f.runUntil(20 * 60, [&] { return !f.fire().pawnBurning(victim); }));
    CHECK(f.seenOf(EventType::PawnFireOut) == 1);
    CHECK(f.reg().get<Health>(victim).dead == false);
}

TEST_CASE("Fire: a burning room warms up, and a room that gets hot enough sets everything in it alight") {
    FireFixture f;
    f.ring(10, 10, 16, 16);
    for (int y = 11; y <= 15; ++y) {
        for (int x = 11; x <= 15; ++x) {
            f.grass(CellPos{x, y, 0});
        }
    }
    const Room* room = f.sim.rooms().roomOf(CellPos{13, 13, 0});
    FIRE_REQUIRE(room != nullptr);
    FIRE_REQUIRE(room->enclosed() && !room->outdoors());
    f.fire().ignite(CellPos{13, 13, 0});
    const float before = f.sim.temperature().temperatureAt(CellPos{13, 13, 0});
    f.run(40 * 60);
    CHECK(f.sim.temperature().temperatureAt(CellPos{13, 13, 0}) > before + 3.0f);
    CHECK(f.sim.temperature().temperatureAt(CellPos{30, 30, 0}) == doctest::Approx(20.0f));  // outdoors didn't change

    // A room above 235 degrees: one fire is enough to light the table in the far corner.
    FireFixture g;
    g.ring(10, 10, 16, 16);
    g.grass(CellPos{11, 11, 0});
    const Entity table = g.sim.things().spawn("Table1x2", CellPos{15, 14, 0});
    FIRE_REQUIRE(table != kNoEntity);
    const Room* hot = g.sim.rooms().roomOf(CellPos{13, 13, 0});
    FIRE_REQUIRE(hot != nullptr);
    g.sim.temperature().restore({RoomTemperature{hot->anchor, 300.0f}});
    g.fire().ignite(CellPos{11, 11, 0});
    const CellPos tableCell = cellOf(g.reg().get<Position>(table));
    CHECK(g.runUntil(30 * 60, [&] { return g.fire().burning(tableCell); }));
}

TEST_CASE("Fire: a blast of burn damage starts fires and sets pawns alight, an ordinary one does not") {
    FireFixture f;
    f.grassPatch(30, 30, 7, 7);
    const Entity pawn = f.sim.things().spawn("Human", CellPos{33, 33, 0});
    f.sim.submit(ExplodeCommand{33.5f, 33.5f, 2.5f, 20.0f, "Bomb", 0.1f, ""});
    f.run(2);
    CHECK(f.fire().count() == 0);
    CHECK(!f.fire().pawnBurning(pawn));

    FireFixture g;
    g.grassPatch(30, 30, 7, 7);
    const Entity victim = g.sim.things().spawn("Human", CellPos{33, 33, 0});
    g.sim.submit(ExplodeCommand{33.5f, 33.5f, 2.5f, 1.0f, "Burn", 0.1f, ""});
    g.run(2);
    CHECK(g.fire().count() >= 5);
    CHECK(g.fire().burning(CellPos{33, 33, 0}));
    CHECK(g.fire().pawnBurning(victim));
}

TEST_CASE("Fire: the home area grows round new buildings until the player paints it") {
    FireFixture f;
    f.sim.things().spawn("Wall", CellPos{30, 30, 0});
    f.sim.step();
    CHECK(f.fire().home(CellPos{30, 30, 0}));
    CHECK(f.fire().home(CellPos{34, 30, 0}));
    CHECK(!f.fire().home(CellPos{40, 30, 0}));

    f.sim.submit(SpawnThingCommand{"Wall", CellPos{10, 10, 0}, 1, Rot4::North});
    f.sim.step();
    CHECK(f.fire().home(CellPos{10, 14, 0}));

    // Painting turns the automatic growth off.
    const uint64_t first = f.sim.submit(SetHomeAreaCommand{CellRect{50, 50, 3, 3, 0}, true});
    f.sim.submit(SpawnThingCommand{"Wall", CellPos{20, 50, 0}, 1, Rot4::North});
    f.sim.step();
    CHECK(f.fire().home(CellPos{51, 51, 0}));
    CHECK(!f.fire().home(CellPos{20, 50, 0}));
    CHECK(!f.fire().autoHome());
    (void)first;

    // Taking cells off, and a command that changes nothing fails.
    const uint64_t remove = f.sim.submit(SetHomeAreaCommand{CellRect{50, 50, 3, 3, 0}, false});
    const uint64_t again = f.sim.submit(SetHomeAreaCommand{CellRect{50, 50, 3, 3, 0}, false});
    f.sim.step();
    CHECK(!f.fire().home(CellPos{51, 51, 0}));
    bool removeFailed = false;
    bool againFailed = false;
    for (const Event& e : f.sim.events()) {
        if (e.type == EventType::CommandFailed) {
            removeFailed = removeFailed || e.command == remove;
            againFailed = againFailed || e.command == again;
        }
    }
    CHECK(!removeFailed);
    CHECK(againFailed);
    Snapshot snap;
    f.sim.writeSnapshot(snap);
    CHECK(snap.homeArea.size() == f.fire().homeCount());
}

TEST_CASE("Fire: saves keep fires, burnt ground, the home area and burning pawns, and the game goes on the same") {
    FireFixture f;
    f.grassPatch(20, 20, 9, 9);
    f.sim.submit(SetHomeAreaCommand{CellRect{10, 10, 30, 30, 0}, true});
    const Entity pawn = f.sim.things().spawn("Human", CellPos{40, 40, 0});
    f.fire().ignite(CellPos{24, 24, 0});
    f.sim.submit(IgniteCommand{CellPos{}, 0.0f, pawn, false});
    f.run(40 * 60);
    FIRE_REQUIRE(f.fire().count() > 3);
    f.fire().setPawnAlight(pawn, f.sim.time().seconds, true);  // a pawn burns for minutes: light it again to save it alight
    FIRE_REQUIRE(f.fire().pawnBurning(pawn));

    const std::vector<uint8_t> bytes = saveSim(*f.simPtr);
    SaveLoadResult loaded = loadSim(bytes, fireDefs());
    FIRE_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.error.empty());
    CHECK(loaded.warnings.empty());
    Sim& copy = *loaded.sim;
    CHECK(copy.stateHash() == f.sim.stateHash());
    CHECK(saveSim(copy) == bytes);
    CHECK(saveToJson(*f.simPtr).find("\"fire\"") != std::string::npos);
    CHECK(copy.fire().count() == f.fire().count());
    CHECK(copy.fire().pawnBurning(pawn));
    CHECK(copy.fire().homeCount() == f.fire().homeCount());
    CHECK(copy.fire().burntCells().size() == f.fire().burntCells().size());

    copy.setOutdoorOverride(20.0f);  // the override is a test aid and is not saved
    for (int i = 0; i < 90 * 60; ++i) {
        f.sim.step();
        copy.step();
    }
    CHECK(copy.stateHash() == f.sim.stateHash());
    const std::string a = saveToJson(copy);
    const std::string b = saveToJson(*f.simPtr);
    size_t at = 0;
    while (at < a.size() && at < b.size() && a[at] == b[at]) {
        ++at;
    }
    const bool same = a == b;
    if (!same) {
        FILE* out = fopen("/tmp/firediff.txt", "w");
        if (out != nullptr) {
            fprintf(out, "%s\n=====\n%s\n", a.substr(at > 600 ? at - 600 : 0, 1200).c_str(), b.substr(at > 600 ? at - 600 : 0, 1200).c_str());
            fclose(out);
        }
    }
    CHECK(same);
    CHECK(f.fire().started() > 5);
}

TEST_CASE("Fire: a game with nothing alight stays quiet") {
    FireFixture f;
    f.sim.things().spawn("Human", CellPos{20, 20, 0});
    f.run(3000);
    CHECK(f.fire().count() == 0);
    CHECK(f.fire().burningPawns() == 0);
    CHECK(f.fire().started() == 0);
}

TEST_CASE("Fire: a burning colonist runs about in panic instead of working, and stops when the fire is out") {
    FireFixture f;
    const CellPos start{30, 30, 0};
    const Entity pawn = f.colonist(start);
    f.fire().setPawnAlight(pawn, f.sim.time().seconds, true);
    FIRE_REQUIRE(f.fire().pawnBurning(pawn));
    std::vector<CellPos> cells;
    for (int i = 0; i < 40 && f.fire().pawnBurning(pawn); ++i) {
        f.run(1);
        const CellPos c = cellOf(f.reg().get<Position>(pawn));
        if (cells.empty() || cells.back() != c) {
            cells.push_back(c);
        }
    }
    CHECK(cells.size() > 4);  // it moved about
    CHECK(f.reg().get<Worker>(pawn).job.type == JobType::None);
    // Put out, it thinks again and stands still (nothing to do).
    f.fire().putOutPawn(pawn);
    f.run(3);
    const CellPos still = cellOf(f.reg().get<Position>(pawn));
    f.run(10);
    CHECK(cellOf(f.reg().get<Position>(pawn)) == still);
}

TEST_CASE("Fire: a drafted fighter and an animal that are alight run about too, and go back to what they did once it is out") {
    // Eight colonists stood at their posts and shot on until they had burned to death (soak, swamp seed 6 day 5).
    FireFixture f;
    const Entity fighter = f.colonist(CellPos{30, 30, 0});
    f.sim.submit(DraftCommand{fighter, true});
    const Entity cow = f.sim.things().spawn("Cow", CellPos{50, 50, 0});
    f.run(2);
    for (const Entity pawn : {fighter, cow}) {
        INFO(std::string(pawn == cow ? "the cow" : "the fighter"));
        f.fire().setPawnAlight(pawn, f.sim.time().seconds, true);
        const bool alight = f.fire().pawnBurning(pawn);
        FIRE_REQUIRE(alight);
        std::vector<CellPos> cells;
        for (int i = 0; i < 40 && f.fire().pawnBurning(pawn); ++i) {
            f.run(1);
            const CellPos c = cellOf(f.reg().get<Position>(pawn));
            if (cells.empty() || cells.back() != c) {
                cells.push_back(c);
            }
        }
        CHECK(cells.size() > 2);  // a cow is slow
        f.fire().putOutPawn(pawn);
    }
    const bool drafted = f.reg().all_of<Fighter>(fighter) && f.reg().get<Fighter>(fighter).drafted;
    FIRE_REQUIRE(drafted);
    f.run(120);  // back at its post, standing
    const CellPos still = cellOf(f.reg().get<Position>(fighter));
    f.run(20);
    CHECK(cellOf(f.reg().get<Position>(fighter)) == still);
}

TEST_CASE("Fire: people walk round a fire when there is a way round, straightened or not, and through it when there is none") {
    // Nobody saw a grass fire on the way: they walked into the flames one after another (soak, seed 12 day 2).
    FireFixture f;
    for (int y = 25; y <= 35; ++y) {
        f.fire().ignite(CellPos{30, y, 0}, 0.5f, true);
    }
    const auto alightOn = [&](std::vector<CellPos> path, float x, float y) {
        int cells = 0;
        smoothPath(f.sim.map(), x, y, path);
        for (const CellPos& c : path) {
            const float tx = static_cast<float>(c.x) + 0.5f;
            const float ty = static_cast<float>(c.y) + 0.5f;
            for (int i = 0; i <= 200; ++i) {
                const float t = static_cast<float>(i) / 200.0f;
                cells += f.fire().burning(CellPos{static_cast<int>(x + (tx - x) * t), static_cast<int>(y + (ty - y) * t), 0}) ? 1 : 0;
            }
            x = tx;
            y = ty;
        }
        return cells;
    };
    std::vector<CellPos> path;
    CHECK(f.sim.pathfinder().findPath(CellPos{20, 30, 0}, CellPos{40, 30, 0}, path));
    CHECK(alightOn(path, 20.5f, 30.5f) == 0);
    // A save in the middle of it plays on the same.
    SaveLoadResult loaded = loadSim(saveSim(f.sim), fireDefs());
    const bool ok = loaded.sim != nullptr;
    FIRE_REQUIRE(ok);
    CHECK(loaded.sim->fire().layer().cells == f.fire().layer().cells);
    CHECK(loaded.sim->fire().layer().alight == 11);
    // The whole way across alight: through it all the same.
    for (int y = 0; y < f.sim.map().height(); ++y) {
        f.fire().ignite(CellPos{30, y, 0}, 0.5f, true);
    }
    CHECK(f.sim.pathfinder().findPath(CellPos{20, 30, 0}, CellPos{40, 30, 0}, path));
    CHECK(alightOn(path, 20.5f, 30.5f) > 0);
    // Out again, nothing of it is left.
    for (int y = 0; y < f.sim.map().height(); ++y) {
        f.fire().extinguish(CellPos{30, y, 0}, 99.0f);
    }
    CHECK(f.fire().count() == 0);
    CHECK(f.sim.map().fireLayer() == nullptr);
    CHECK(std::all_of(f.fire().layer().cells.begin(), f.fire().layer().cells.end(), [](uint8_t c) { return c == 0; }));
    CHECK(f.sim.pathfinder().findPath(CellPos{20, 30, 0}, CellPos{40, 30, 0}, path));
    CHECK(path.size() == 20);
}

TEST_CASE("Fire: a path search half done while something burns comes back the same after a load") {
    FireFixture f;
    f.fire().ignite(CellPos{30, 30, 0}, 0.5f, true);
    const PathTicket ticket = f.sim.pathfinder().request(CellPos{5, 30, 0}, CellPos{60, 30, 0});
    CHECK(ticket.valid());
    f.sim.pathfinder().update(20);
    CHECK(f.sim.pathfinder().saveState().activeWork > 0);
    SaveLoadResult loaded = loadSim(saveSim(f.sim), fireDefs());
    bool ok = loaded.sim != nullptr;
    FIRE_REQUIRE(ok);
    CHECK(loaded.sim->stateHash() == f.sim.stateHash());
    // Another fire: the search counts as not begun, in the game that goes on as in the one that is loaded.
    f.fire().ignite(CellPos{31, 30, 0}, 0.5f, true);
    CHECK(f.sim.pathfinder().saveState().activeWork == 0);
    loaded = loadSim(saveSim(f.sim), fireDefs());
    ok = loaded.sim != nullptr;
    FIRE_REQUIRE(ok);
    CHECK(loaded.sim->stateHash() == f.sim.stateHash());
    f.run(30);
    for (int i = 0; i < 30; ++i) {
        loaded.sim->step();
    }
    CHECK(loaded.sim->pathfinder().status(ticket) == f.sim.pathfinder().status(ticket));
    CHECK(loaded.sim->pathfinder().status(ticket) == PathStatus::Found);
}

TEST_CASE("Fire: a large fire hurries the weather on and brings rain") {
    // Wildfires burned for days: nothing told the weather (soak, seed 5 day 2). Rain is 15 times likelier, weather a quarter as long.
    int rain[2] = {0, 0};
    int64_t took[2] = {0, 0};
    for (const size_t alight : {size_t{0}, size_t{1}}) {
        FireFixture f;
        Weather& weather = f.sim.weather();
        weather.force("Clear", 0.0);
        weather.setFireDanger([alight] { return alight != 0 ? 90.0 : 89.0; });
        const int64_t from = f.sim.time().seconds;
        int64_t since = weather.weatherStartedAt();
        int turns = 0;
        for (int64_t t = from + 1; turns < 60; ++t) {
            weather.step(t);
            if (weather.weatherStartedAt() != since) {
                since = weather.weatherStartedAt();
                ++turns;
                rain[alight] += f.sim.defs().get(weather.current()).number("rainRate", 0.0) > 0.1 ? 1 : 0;
            }
        }
        took[alight] = since - from;
    }
    INFO(rain[0], " and ", rain[1], " of 60 were rain, in ", took[0] / 3600, " and ", took[1] / 3600, " hours");
    CHECK(rain[1] > rain[0]);
    CHECK(took[1] * 2 < took[0]);

    FireFixture f;
    CHECK(f.fire().danger() == doctest::Approx(0.0));
    f.fire().ignite(CellPos{20, 20, 0}, 0.4f, true);
    CHECK(f.fire().danger() == doctest::Approx(0.9));
}

TEST_CASE("Fire: a firefoam popper puts out every fire and burning pawn round it, and is used up") {
    FireFixture f;
    const CellPos at{30, 30, 0};
    const Entity popper = f.sim.things().spawn("FirefoamPopper", at);
    FIRE_REQUIRE(f.reg().valid(popper));
    // Fires near and far, a burning pawn inside the foam, and a fire outside it.
    f.grassPatch(32, 30, 3, 3);
    f.grassPatch(36, 36, 2, 2);
    f.grassPatch(50, 50, 2, 2);
    const Entity pawn = f.sim.things().spawn("Human", CellPos{34, 34, 0});
    f.fire().ignite(CellPos{32, 30, 0});
    f.fire().ignite(CellPos{36, 36, 0});
    f.fire().ignite(CellPos{50, 50, 0});
    f.fire().setPawnAlight(pawn, f.sim.time().seconds, true);
    f.run(2);
    CHECK(!f.reg().valid(popper));
    CHECK(f.fire().poppersUsed() == 1);
    CHECK(!f.fire().burning(CellPos{32, 30, 0}));
    CHECK(!f.fire().burning(CellPos{36, 36, 0}));
    CHECK(f.fire().burning(CellPos{50, 50, 0}));
    CHECK(!f.fire().pawnBurning(pawn));
    CHECK(f.seenOf(EventType::FireOut, "foamed") == 2);
}

TEST_CASE("Fire: a firefoam popper stays quiet while the fire is out of its reach") {
    FireFixture f;
    const Entity popper = f.sim.things().spawn("FirefoamPopper", CellPos{30, 30, 0});
    f.grassPatch(40, 30, 2, 2);
    f.fire().ignite(CellPos{40, 30, 0});
    f.run(2);
    CHECK(f.reg().valid(popper));
    CHECK(f.fire().poppersUsed() == 0);
}

TEST_CASE("Fire: a firefoam popper leaves foam on the ground that nothing catches on, until it fades") {
    FireFixture f;
    f.sim.things().spawn("FirefoamPopper", CellPos{30, 30, 0});
    f.grassPatch(32, 30, 3, 3);
    f.fire().ignite(CellPos{32, 30, 0});
    f.run(2);
    const CellPos foamed{33, 31, 0};
    FIRE_REQUIRE(f.sim.filth().has(foamed));
    CHECK(!f.fire().ignite(foamed));
    CHECK(!f.fire().ignite(foamed, 0.1f, false));
    CHECK(!f.sim.filth().has(CellPos{45, 45, 0}));  // outside the radius
    // It fades over hours.
    f.run(2 * 24 * 3600);
    CHECK(!f.sim.filth().has(foamed));
}

TEST_CASE("Fire: a firefoam popper that is destroyed bursts even with no fire near") {
    FireFixture f;
    const Entity popper = f.sim.things().spawn("FirefoamPopper", CellPos{30, 30, 0});
    FIRE_REQUIRE(f.reg().valid(popper));
    const Entity pawn = f.sim.things().spawn("Human", CellPos{32, 32, 0});
    f.fire().setPawnAlight(pawn, f.sim.time().seconds, true);
    f.fire().onDestroy(popper);
    CHECK(f.fire().poppersUsed() == 1);
    CHECK(!f.fire().pawnBurning(pawn));
    CHECK(f.sim.filth().has(CellPos{31, 30, 0}));
}

TEST_CASE("Fire: a foam turret shoots a fire in range, lays foam and does not touch fires out of range") {
    FireFixture f;
    const Entity turret = f.sim.things().spawn("FoamTurret", CellPos{30, 30, 0});
    FIRE_REQUIRE(f.reg().valid(turret));
    f.fire().setRunning([](Entity) { return true; });
    f.grassPatch(40, 30, 2, 2);
    f.grassPatch(60, 30, 2, 2);
    f.fire().ignite(CellPos{40, 30, 0});
    f.fire().ignite(CellPos{60, 30, 0});
    f.run(12);
    CHECK(!f.fire().burning(CellPos{40, 30, 0}));
    CHECK(f.sim.filth().has(CellPos{40, 30, 0}));
    CHECK(f.fire().burning(CellPos{60, 30, 0}));
    CHECK(f.reg().valid(turret));  // not used up
}

TEST_CASE("Fire: a foam turret without power stays quiet") {
    FireFixture f;
    f.sim.things().spawn("FoamTurret", CellPos{30, 30, 0});
    f.fire().setRunning([](Entity) { return false; });
    f.grassPatch(40, 30, 2, 2);
    f.fire().ignite(CellPos{40, 30, 0});
    f.run(12);
    CHECK(f.fire().burning(CellPos{40, 30, 0}));
}

TEST_CASE("Fire: a burning colonist runs to water and jumps in") {
    FireFixture f;
    for (int y = 28; y <= 32; ++y) {
        const_cast<Map&>(f.sim.map()).setTerrain(CellPos{36, y, 0}, Terrain::Water);
    }
    const Entity pawn = f.colonist(CellPos{30, 30, 0});
    f.fire().setPawnAlight(pawn, f.sim.time().seconds, true);
    FIRE_REQUIRE(f.fire().pawnBurning(pawn));
    for (int i = 0; i < 150 && f.fire().pawnBurning(pawn); ++i) {
        f.run(1);
    }
    CHECK(!f.fire().pawnBurning(pawn));
    CHECK(cellOf(f.reg().get<Position>(pawn)).x >= 34);  // it ran east, to the water
}

TEST_CASE("Fire: elemental mitigation on a burning pawn softens the flames and the clothes wear down") {
    // Two pawns burn for the same time; one wears a hyperweave duster and cowboy hat (12% and 6% elemental):
    // fire damage / 1.12 / 1.06, about 84% (docs/design/armour.md).
    FireFixture f;
    const Entity bare = f.sim.things().spawn("Human", CellPos{10, 10, 0});
    const Entity clad = f.sim.things().spawn("Human", CellPos{40, 40, 0});
    FIRE_REQUIRE(bare != kNoEntity);
    FIRE_REQUIRE(clad != kNoEntity);
    const auto wear = [&](const char* name) -> Entity {
        const DefId def = f.sim.defs().idOf("Things", name);
        const Entity item = f.sim.apparel().make(def, f.sim.defs().idOf("Things", "Hyperweave"), -1, CellPos{40, 40, 0});
        std::string why;
        CHECK(item != kNoEntity);
        CHECK(f.sim.apparel().putOn(clad, item, why));
        return item;
    };
    const Entity duster = wear("Apparel_Duster");
    wear("Apparel_CowboyHat");
    const int hpBefore = f.reg().get<HitPoints>(duster).current;
    CHECK(f.fire().setPawnAlight(bare, f.sim.time().seconds, true));
    CHECK(f.fire().setPawnAlight(clad, f.sim.time().seconds, true));
    // Both kept alight the whole half hour (a pawn puts itself out after minutes, at a random time).
    for (int i = 0; i < 30 * 60; ++i) {
        for (const Entity pawn : {bare, clad}) {
            if (!f.fire().pawnBurning(pawn)) {
                f.fire().setPawnAlight(pawn, f.sim.time().seconds, true);
            }
        }
        f.run(1);
    }
    const auto total = [&](Entity pawn) {
        float sum = 0.0f;
        for (const Injury& injury : f.reg().get<Health>(pawn).injuries) {
            sum += injury.severity;
        }
        return sum;
    };
    CHECK(total(bare) > 0.0f);
    CHECK(total(clad) < total(bare) * 0.92f);
    // Worn clothes wear their durability, not their hit points (docs/design/apparel-durability.md).
    CHECK(f.reg().get<HitPoints>(duster).current == hpBefore);
    CHECK(ApparelStats::condition(f.reg(), duster) < 1.0f);
}

TEST_CASE("Fire: a burning pawn puts itself out within minutes, not most of an hour") {
    // RimWorld wiki: burning pawns run about for several seconds, then slowly put themselves out. 300 ticks of 1.44
    // game seconds, times 0.75 to 1.25: 5.4 to 9 game minutes (C25: it was 1,800 ticks, which burned colonists to death).
    FireFixture f;
    const Entity pawn = f.sim.things().spawn("Human", CellPos{30, 30, 0});
    FIRE_REQUIRE(f.fire().setPawnAlight(pawn, f.sim.time().seconds, true));
    f.run(5 * 60);
    CHECK(f.fire().pawnBurning(pawn));
    CHECK(f.runUntil(5 * 60, [&] { return !f.fire().pawnBurning(pawn); }));
    CHECK(f.reg().get<Health>(pawn).dead == false);
}

TEST_CASE("Fire: a tired colonist gets up when a fire starts beside it and won't lie down by one") {
    FireFixture f;
    const Entity pawn = f.colonist(CellPos{30, 30, 0}, true);
    f.reg().get<Needs>(pawn).rest = 0.1f;  // game second 0 is midnight: a Sleep hour
    FIRE_REQUIRE(f.runUntil(600, [&] { return jobIsLyingDown(f.reg().get<Worker>(pawn).job); }));
    const CellPos bed = f.reg().get<Worker>(pawn).job.cell;
    const CellPos beside{bed.x + 1, bed.y, 0};
    f.grassPatch(beside.x, beside.y - 1, 3, 3);
    f.fire().ignite(beside);
    CHECK(f.runUntil(60, [&] { return !jobIsLyingDown(f.reg().get<Worker>(pawn).job); }));
    // While the grass burns it lies down only well away from the flames.
    bool lyingByFire = false;
    for (int i = 0; i < 10 * 60; ++i) {
        f.run(1);
        const Job& job = f.reg().get<Worker>(pawn).job;
        lyingByFire = lyingByFire || (jobIsLyingDown(job) && f.sim.jobs().fireNear(job.cell, JobSystem::kFireBedRadius));
    }
    CHECK(!lyingByFire);
}

TEST_CASE("Fire: a sleeper in a room a fire has made too hot gets up and walks out") {
    FireFixture f;
    f.ring(10, 10, 16, 16, CellPos{13, 10, 0});
    const Room* room = f.sim.rooms().roomOf(CellPos{13, 13, 0});
    FIRE_REQUIRE(room != nullptr);
    const RoomId inside = room->id;
    const Entity pawn = f.colonist(CellPos{13, 13, 0}, true);
    f.reg().get<Needs>(pawn).rest = 0.1f;
    FIRE_REQUIRE(f.runUntil(600, [&] { return jobIsLyingDown(f.reg().get<Worker>(pawn).job); }));
    f.sim.temperature().restore({RoomTemperature{f.sim.rooms().roomOf(CellPos{13, 13, 0})->anchor, 90.0f}});
    CHECK(f.runUntil(10 * 60, [&] {
        const Room* at = f.sim.rooms().roomOf(cellOf(f.reg().get<Position>(pawn)));
        return at == nullptr || at->id != inside;
    }));
}

TEST_CASE("Fire: a serious heatstroke drops any job of the colonist's own to find a cooler spot") {
    FireFixture f;
    const Entity pawn = f.colonist(CellPos{30, 30, 0});
    f.ring(36, 26, 42, 34, CellPos{36, 30, 0});
    f.grassPatch(24, 24, 6, 6);
    f.sim.submit(SetHomeAreaCommand{CellRect{20, 20, 35, 35, 0}, true});
    f.fire().ignite(CellPos{26, 26, 0});
    FIRE_REQUIRE(f.runUntil(120, [&] { return f.reg().get<Worker>(pawn).job.type == JobType::ExtinguishFire; }));
    // A heatwave outside, a cool room to the east, and the colonist at the serious stage of heatstroke: it leaves the
    // fire for the room.
    f.sim.setOutdoorOverride(70.0f);
    f.sim.temperature().restore({RoomTemperature{f.sim.rooms().roomOf(CellPos{39, 30, 0})->anchor, 22.0f}});
    const DefId heatstroke = f.sim.defs().idOf("Hediffs", "Heatstroke");
    f.sim.health().setEnvironmentSeverity(pawn, heatstroke, TemperatureSystem::kSeriousTemperatureInjury + 0.05f);
    CHECK(f.runUntil(60, [&] { return f.reg().get<Worker>(pawn).job.type == JobType::SeekShelter; }));
}

TEST_CASE("Fire: nobody goes into a burning room for a meal, and a fire there is left to those the heat hasn't got to") {
    // People ran out of a burning dining room with heatstroke and went straight back in for their meal, again and again,
    // until 31 of 40 were dead (soak, tropical swamp 256 seed 6 day 2).
    FireFixture f;
    f.ring(10, 10, 16, 16, CellPos{16, 13, 0});
    const CellPos inside{12, 13, 0};
    const Entity meal = f.sim.things().spawn("MealSimple", inside);
    FIRE_REQUIRE(meal != kNoEntity);
    const Entity pawn = f.colonist(CellPos{22, 13, 0}, true);
    f.reg().get<Needs>(pawn).food = 0.1f;
    bool wentIn = false;
    for (int i = 0; i < 1800; ++i) {
        f.sim.temperature().addHeat(inside, 1.0e6, 1.0, 400.0f);
        f.run(1);
        wentIn = wentIn || f.sim.rooms().indoors(cellOf(f.reg().get<Position>(pawn)));
    }
    CHECK_FALSE(wentIn);
    FIRE_REQUIRE(f.sim.temperature().temperatureAt(inside) > 200.0f);
    // A fire in there: a fit colonist still goes for it, one with a serious heatstroke doesn't.
    const bool table = f.sim.things().spawn("Table1x2", CellPos{12, 14, 0}) != kNoEntity;
    FIRE_REQUIRE(table);
    const bool lit = f.fire().ignite(CellPos{12, 14, 0}, 0.5f);
    FIRE_REQUIRE(lit);
    const JobTarget flames{kNoEntity, CellPos{12, 14, 0}};
    CHECK_FALSE(f.sim.jobs().avoiding(pawn, flames));
    // A wall is in no room itself, but mending one means standing in that heat.
    const JobTarget wall{f.sim.map().buildingAt(CellPos{10, 13, 0}), CellPos{}};
    FIRE_REQUIRE(wall.thing != kNoEntity);
    CHECK(f.sim.jobs().avoiding(pawn, wall));
    const DefId heatstroke = f.sim.defs().idOf("Hediffs", "Heatstroke");
    f.sim.health().setEnvironmentSeverity(pawn, heatstroke, TemperatureSystem::kSeriousTemperatureInjury + 0.05f);
    CHECK(f.sim.jobs().avoiding(pawn, flames));
    // The room has cooled down: now it goes and eats.
    f.sim.health().setEnvironmentSeverity(pawn, heatstroke, 0.0f);
    f.fire().extinguish(CellPos{12, 14, 0}, 10.0f);
    f.sim.temperature().restore({RoomTemperature{f.sim.rooms().roomOf(inside)->anchor, 22.0f}});
    CHECK(f.runUntil(1800, [&] { return f.reg().get<Needs>(pawn).food > 0.3f; }));
}

TEST_CASE("Fire: a room hot enough to set everything alight lights the same things after a load") {
    // Which things caught hung on the room's id, and a loaded game numbers its rooms anew (soak, swamp 256 seed 6 day 2).
    FireFixture f;
    f.run(1);
    f.ring(33, 33, 45, 45);  // the hot room, then others before it on the map: a loaded game counts those first
    f.run(1);
    f.ring(2, 2, 6, 6);
    f.run(1);
    f.ring(18, 2, 22, 6);
    f.run(1);
    f.grassPatch(34, 34, 11, 11);
    const Room* hot = f.sim.rooms().roomOf(CellPos{38, 38, 0});
    FIRE_REQUIRE(hot != nullptr);
    const RoomId id = hot->id;
    f.sim.temperature().restore({RoomTemperature{hot->anchor, 300.0f}});
    const bool lit = f.fire().ignite(CellPos{34, 34, 0});
    FIRE_REQUIRE(lit);
    SaveLoadResult loaded = loadSim(saveSim(f.sim), fireDefs());
    FIRE_REQUIRE(loaded.sim != nullptr);
    Sim& copy = *loaded.sim;
    copy.setOutdoorOverride(20.0f);  // a test aid, not saved
    const Room* again = copy.rooms().roomOf(CellPos{38, 38, 0});
    FIRE_REQUIRE(again != nullptr);
    FIRE_REQUIRE(again->id != id);  // otherwise this test shows nothing
    bool same = true;
    for (int i = 0; i < 300 && same; ++i) {
        f.sim.step();
        copy.step();
        same = f.fire().count() == copy.fire().count() && f.sim.stateHash() == copy.stateHash();
    }
    CHECK(same);
    CHECK(f.fire().count() > 5);
}

TEST_CASE("Fire: a burning house whose wall gives way does not light the cool house beside it") {
    // The hot rooms were kept by id through a pass that can burn a wall down, and the rooms get new ids when one goes
    // (soak, swamp 256 seed 6 day 1).
    FireFixture f;
    f.ring(10, 10, 16, 16);
    f.ring(30, 10, 36, 16);
    f.run(1);
    f.grassPatch(11, 11, 5, 1);
    f.grassPatch(31, 11, 5, 5);
    const Room* hot = f.sim.rooms().roomOf(CellPos{13, 13, 0});
    const Room* cool = f.sim.rooms().roomOf(CellPos{33, 13, 0});
    FIRE_REQUIRE(hot != nullptr);
    FIRE_REQUIRE(cool != nullptr);
    const RoomId hotId = hot->id;
    f.sim.temperature().restore({RoomTemperature{hot->anchor, 300.0f}, RoomTemperature{cool->anchor, 20.0f}});
    const bool lit = f.fire().ignite(CellPos{11, 11, 0});
    const CellPos wallCell{13, 16, 0};
    const bool wallLit = f.fire().ignite(wallCell, 1.0f, true);
    FIRE_REQUIRE(lit);
    FIRE_REQUIRE(wallLit);
    f.reg().get<HitPoints>(f.sim.map().buildingAt(wallCell)).current = 1;
    const bool fell = f.runUntil(60, [&] { return f.sim.map().buildingAt(wallCell) == kNoEntity; });
    FIRE_REQUIRE(fell);
    f.sim.rooms().update();
    cool = f.sim.rooms().roomOf(CellPos{33, 13, 0});
    FIRE_REQUIRE(cool != nullptr);
    CHECK(cool->id == hotId);  // otherwise this test shows nothing
    int burningNext = 0;
    for (int y = 11; y <= 15; ++y) {
        for (int x = 31; x <= 35; ++x) {
            burningNext += f.fire().burning(CellPos{x, y, 0}) ? 1 : 0;
        }
    }
    CHECK(burningNext == 0);
}
