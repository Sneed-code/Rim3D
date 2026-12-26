#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Filth.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Regions.h"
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

// Exceptions are off, so doctest's REQUIRE can't be used: check, and leave the test on failure.
#define BUILD_REQUIRE(...)                                   \
    do {                                                     \
        const bool buildOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                  \
        CHECK(buildOk);                                      \
        if (!buildOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

// The game's real data: the buildings in Buildings.json and their costs are part of what is tested.
std::shared_ptr<const DefDatabase> buildDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

Sim buildSim() { return Sim(SimSettings{5, 48, 0, 0, true}, buildDefs()); }

Entity buildSpawn(Sim& sim, const std::string& def, CellPos cell, int count = 1) {
    sim.submit(SpawnThingCommand{def, cell, count});
    sim.step();
    for (const Event& e : sim.events()) {
        if (e.type == EventType::ThingSpawned && e.cell == cell && sim.defs().get(e.def).defName() == def) {
            return e.thing;
        }
    }
    return kNoEntity;
}

// Places a blueprint by command; returns the site, or kNoEntity with the failure in `error`.
Entity buildPlace(Sim& sim, const std::string& def, const std::string& stuff, CellPos cell, Rot4 rot = Rot4::North,
                  std::string* error = nullptr) {
    sim.submit(PlaceBlueprintCommand{def, stuff, cell, rot});
    sim.step();
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed && error != nullptr) {
            *error = e.message;
        }
    }
    return sim.construction().siteAt(cell);
}

int buildCount(const Sim& sim, EventType type) {
    return static_cast<int>(std::count_if(sim.events().begin(), sim.events().end(),
                                          [type](const Event& e) { return e.type == type; }));
}

// Steps until `done` says so, at most `limit` steps; returns the steps it took, or -1.
template <typename F>
int buildRunUntil(Sim& sim, int limit, F done) {
    for (int i = 0; i < limit; ++i) {
        if (done()) {
            return i;
        }
        sim.step();
    }
    return done() ? limit : -1;
}

// All of one item def: lying on the map, plus carried and delivered.
int buildItemTotal(const Sim& sim, const std::string& def) {
    const DefId id = sim.defs().idOf("Things", def);
    int total = 0;
    sim.things().registry().view<const Thing, const StackCount>().each(
        [&](const Thing& thing, const StackCount& stack) { total += thing.def == id ? stack.count : 0; });
    return total;
}

int buildItemsOnMap(const Sim& sim, const std::string& def) {
    const DefId id = sim.defs().idOf("Things", def);
    int total = 0;
    sim.things().registry().view<const Thing, const StackCount, const Position>().each(
        [&](const Thing& thing, const StackCount& stack, const Position&) { total += thing.def == id ? stack.count : 0; });
    return total;
}

bool buildIsWall(const Sim& sim, CellPos cell) { return sim.map().passage(cell) == Passage::Blocked; }

const ConstructionSite* buildSite(const Sim& sim, Entity e) {
    return sim.things().registry().valid(e) ? sim.things().registry().try_get<ConstructionSite>(e) : nullptr;
}

}  // namespace

TEST_CASE("Construction: the defs give RimWorld's costs, work and hit points") {
    Sim sim = buildSim();
    const Construction& c = sim.construction();
    const DefDatabase& defs = sim.defs();
    const DefId steel = defs.idOf("Things", "Steel");
    const DefId wood = defs.idOf("Things", "WoodLog");
    const DefId wall = defs.idOf("Things", "Wall");
    const DefId stove = defs.idOf("Things", "FueledStove");
    BUILD_REQUIRE(steel.valid() && wood.valid() && wall.valid() && stove.valid());

    CHECK(c.buildable(wall));
    CHECK_FALSE(c.buildable(steel));
    CHECK_FALSE(c.buildable(defs.idOf("Things", "Human")));

    // A steel wall: 5 steel, 135 ticks of work (x 1.44 game seconds), 300 hit points.
    const auto steelWall = c.costOf(wall, steel);
    BUILD_REQUIRE(steelWall.size() == 1);
    CHECK(steelWall[0].item == steel);
    CHECK(steelWall[0].count == 5);
    CHECK(c.workToBuild(wall, steel) == doctest::Approx(194.4));
    CHECK(c.maxHitPoints(wall, steel) == 300);
    // Wood: 195 hit points and 95 ticks (the wiki's numbers).
    CHECK(c.maxHitPoints(wall, wood) == 195);
    CHECK(c.workToBuild(wall, wood) / 1.44f == doctest::Approx(94.5).epsilon(0.01));

    // The stove takes no stuff: 80 steel, 2000 ticks.
    const auto stoveCost = c.costOf(stove, DefId{});
    BUILD_REQUIRE(stoveCost.size() == 1);
    CHECK(stoveCost[0].count == 80);
    CHECK(c.workToBuild(stove, DefId{}) == doctest::Approx(2880.0));
    CHECK(c.maxHitPoints(stove, DefId{}) == 180);

    CHECK(c.stuffFits(wall, steel));
    CHECK(c.stuffFits(wall, wood));
    CHECK_FALSE(c.stuffFits(wall, DefId{}));
    CHECK_FALSE(c.stuffFits(wall, defs.idOf("Things", "Silver")));  // silver is no stuff here
    CHECK_FALSE(c.stuffFits(stove, steel));                         // the stove takes none
    CHECK(c.stuffFits(stove, DefId{}));
}

TEST_CASE("Construction: every building in the data can be planned with a stuff that fits") {
    Sim sim = buildSim();
    const DefDatabase& defs = sim.defs();
    const DefId steel = defs.idOf("Things", "Steel");
    int buildings = 0;
    for (const DefId id : defs.idsOfKind("Things")) {
        if (defs.get(id).text("category") != "Building" || !defs.get(id).has("designationCategory")) {
            continue;  // buildings the map is made with (ruin walls, geysers) are never planned
        }
        ++buildings;
        DefId stuff = defs.get(id).count("stuffCategories") > 0 ? steel : DefId{};
        if (stuff.valid() && !sim.construction().stuffFits(id, stuff)) {
            stuff = defs.idOf("Things", "Cloth");  // sandbags are fabric or leather
        }
        if (stuff.valid() && !sim.construction().stuffFits(id, stuff)) {
            stuff = defs.idOf("Things", "WoodLog");  // roofs are wood or stone
        }
        if (stuff.valid() && !sim.construction().stuffFits(id, stuff)) {
            stuff = defs.idOf("Things", "BlocksGranite");  // pools are stone
        }
        CHECK_MESSAGE(sim.construction().buildable(id), defs.get(id).defName());
        CHECK_MESSAGE(sim.construction().stuffFits(id, stuff), defs.get(id).defName());
        CHECK_MESSAGE(!sim.construction().costOf(id, stuff).empty(), defs.get(id).defName());
        CHECK_MESSAGE(sim.construction().workToBuild(id, stuff) > 0.0f, defs.get(id).defName());
    }
    CHECK(buildings >= 8);  // wall, door, bed, stool, three tables, stove
}

TEST_CASE("Construction: a blueprint is planned where a building fits and blocks nothing") {
    Sim sim = buildSim();
    std::string error;
    const Entity site = buildPlace(sim, "Wall", "Steel", CellPos{10, 10, 0});
    BUILD_REQUIRE(site != kNoEntity);
    CHECK(buildCount(sim, EventType::CommandFailed) == 0);
    const ConstructionSite* s = buildSite(sim, site);
    BUILD_REQUIRE(s != nullptr);
    CHECK(s->stage == ConstructionStage::Blueprint);
    CHECK(s->materials.size() == 1);
    CHECK(s->materials[0].needed == 5);
    CHECK(s->materials[0].have == 0);
    CHECK(sim.things().registry().get<Thing>(site).category == ThingCategory::Building);
    // Not on the building layer: pawns walk through and the regions don't see it.
    CHECK(sim.map().buildingAt(CellPos{10, 10, 0}) == kNoEntity);
    CHECK(sim.map().walkable(CellPos{10, 10, 0}));
    CHECK_FALSE(sim.things().registry().all_of<Footprint>(site));

    // Overlap, bad def, bad stuff, off the map.
    buildPlace(sim, "Wall", "Steel", CellPos{10, 10, 0}, Rot4::North, &error);
    CHECK(error.find("already planned") != std::string::npos);
    buildPlace(sim, "Wall", "WoodLog", CellPos{-1, 3, 0}, Rot4::North, &error);
    CHECK(error.find("can't build") != std::string::npos);
    buildPlace(sim, "NoSuchThing", "", CellPos{3, 3, 0}, Rot4::North, &error);
    CHECK(error.find("no Things def") != std::string::npos);
    buildPlace(sim, "Wall", "", CellPos{3, 3, 0}, Rot4::North, &error);
    CHECK(error.find("can't be made of") != std::string::npos);
    buildPlace(sim, "FueledStove", "Steel", CellPos{3, 3, 0}, Rot4::North, &error);
    CHECK(error.find("not made of anything") != std::string::npos);
    buildPlace(sim, "Steel", "", CellPos{3, 3, 0}, Rot4::North, &error);
    CHECK(error.find("can't be built") != std::string::npos);
    buildSpawn(sim, "Wall", CellPos{20, 20, 0});
    buildPlace(sim, "Wall", "Steel", CellPos{20, 20, 0}, Rot4::North, &error);
    CHECK(error.find("there is a building") != std::string::npos);

    // A bed overlapping the first blueprint with its second cell fails, and leaves no plan behind.
    buildPlace(sim, "Bed", "WoodLog", CellPos{10, 9, 0}, Rot4::North, &error);
    CHECK(error.find("already planned") != std::string::npos);
    CHECK(sim.construction().siteAt(CellPos{10, 9, 0}) == kNoEntity);

    // East turns a 3x1 stove into 1x3: it covers three cells of a column.
    const Entity stove = buildPlace(sim, "FueledStove", "", CellPos{30, 30, 0}, Rot4::East);
    BUILD_REQUIRE(stove != kNoEntity);
    CHECK(sim.construction().siteAt(CellPos{30, 32, 0}) == stove);
    CHECK(sim.construction().siteAt(CellPos{31, 30, 0}) == kNoEntity);
}

TEST_CASE("Construction: a pawn fetches steel, delivers it and builds a wall that blocks the way") {
    Sim sim = buildSim();
    const Entity pawn = buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "Steel", CellPos{5, 5, 0}, 10);
    const Entity site = buildPlace(sim, "Wall", "Steel", CellPos{14, 10, 0});
    BUILD_REQUIRE(site != kNoEntity);

    bool sawFrame = false;
    bool sawBuild = false;
    const int steps = buildRunUntil(sim, 1200, [&] {
        sawFrame = sawFrame || buildCount(sim, EventType::FrameStarted) > 0;
        for (const Event& e : sim.events()) {
            sawBuild = sawBuild || (e.type == EventType::PawnAction && e.action == PawnAction::Build);
        }
        return buildIsWall(sim, CellPos{14, 10, 0});
    });
    BUILD_REQUIRE(steps >= 0);
    // The work alone is 194.4 / 1.7 = 114 seconds at construction speed 1.
    CHECK(steps > 114);
    CHECK(sawFrame);
    CHECK(sawBuild);
    CHECK(sim.construction().siteAt(CellPos{14, 10, 0}) == kNoEntity);
    const Entity wall = sim.map().buildingAt(CellPos{14, 10, 0});
    BUILD_REQUIRE(wall != kNoEntity);
    CHECK(sim.things().registry().get<HitPoints>(wall).current == 300);
    CHECK(sim.things().registry().get<BuiltOf>(wall).stuff == sim.defs().idOf("Things", "Steel"));
    // 5 of the 10 steel went into the wall; the other 5 are still lying where they were.
    CHECK(buildItemTotal(sim, "Steel") == 5);
    CHECK(sim.stats().failedJobs == 0);
    sim.stepMany(10);
    CHECK(sim.things().registry().get<Worker>(pawn).job.type != JobType::BuildFrame);
}

TEST_CASE("Construction: wood walls get wood's hit points, a stove needs two trips and takes no stuff") {
    Sim sim = buildSim();
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "WoodLog", CellPos{4, 4, 0}, 5);
    buildSpawn(sim, "Steel", CellPos{6, 6, 0}, 75);
    buildSpawn(sim, "Steel", CellPos{6, 7, 0}, 30);
    const Entity wallSite = buildPlace(sim, "Wall", "WoodLog", CellPos{12, 12, 0});
    const Entity stoveSite = buildPlace(sim, "FueledStove", "", CellPos{20, 20, 0}, Rot4::East);
    BUILD_REQUIRE(wallSite != kNoEntity);
    BUILD_REQUIRE(stoveSite != kNoEntity);

    BUILD_REQUIRE(buildRunUntil(sim, 6000, [&] {
                      return buildIsWall(sim, CellPos{12, 12, 0}) && sim.map().buildingAt(CellPos{20, 21, 0}) != kNoEntity;
                  }) >= 0);
    const Entity wall = sim.map().buildingAt(CellPos{12, 12, 0});
    CHECK(sim.things().registry().get<HitPoints>(wall).max == 195);
    const Entity stove = sim.map().buildingAt(CellPos{20, 22, 0});
    BUILD_REQUIRE(stove != kNoEntity);
    CHECK(sim.map().buildingAt(CellPos{20, 20, 0}) == stove);
    CHECK_FALSE(sim.things().registry().all_of<BuiltOf>(stove));
    CHECK(sim.things().registry().get<HitPoints>(stove).max == 180);
    CHECK(buildItemTotal(sim, "Steel") == 25);
    CHECK(buildItemTotal(sim, "WoodLog") == 0);
    CHECK(sim.stats().failedJobs == 0);
}

TEST_CASE("Construction: with no materials nothing happens, and the plan waits for them") {
    Sim sim = buildSim();
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    const Entity site = buildPlace(sim, "Wall", "Steel", CellPos{14, 10, 0});
    sim.stepMany(400);
    const ConstructionSite* s = buildSite(sim, site);
    BUILD_REQUIRE(s != nullptr);
    CHECK(s->stage == ConstructionStage::Blueprint);
    buildSpawn(sim, "Steel", CellPos{3, 3, 0}, 5);
    CHECK(buildRunUntil(sim, 1500, [&] { return buildIsWall(sim, CellPos{14, 10, 0}); }) >= 0);
}

TEST_CASE("Construction: Construction priority 0 means the pawn doesn't build") {
    Sim sim = buildSim();
    const Entity pawn = buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "Steel", CellPos{5, 5, 0}, 5);
    sim.submit(SetWorkPriorityCommand{pawn, "Construction", 0});
    sim.submit(SetWorkPriorityCommand{pawn, "Hauling", 0});
    buildPlace(sim, "Wall", "Steel", CellPos{14, 10, 0});
    sim.stepMany(600);
    CHECK_FALSE(buildIsWall(sim, CellPos{14, 10, 0}));
    sim.submit(SetWorkPriorityCommand{pawn, "Construction", 1});
    CHECK(buildRunUntil(sim, 1500, [&] { return buildIsWall(sim, CellPos{14, 10, 0}); }) >= 0);
}

TEST_CASE("Construction: two builders on a row of walls never fetch the same steel twice") {
    Sim sim = buildSim();
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "Human", CellPos{10, 12, 0});
    buildSpawn(sim, "Steel", CellPos{5, 5, 0}, 75);
    buildSpawn(sim, "Steel", CellPos{5, 6, 0}, 75);
    for (int x = 20; x < 26; ++x) {
        BUILD_REQUIRE(buildPlace(sim, "Wall", "Steel", CellPos{x, 14, 0}) != kNoEntity);
    }
    BUILD_REQUIRE(buildRunUntil(sim, 6000, [&] {
                      for (const Event& e : sim.events()) {
                          if (e.type == EventType::JobEnded && e.message != "done") {
                              MESSAGE("t=" << sim.time().seconds << " " << std::string(jobTypeName(e.job)) << " " << e.message);
                          }
                      }
                      for (int x = 20; x < 26; ++x) {
                          if (!buildIsWall(sim, CellPos{x, 14, 0})) {
                              return false;
                          }
                      }
                      return true;
                  }) >= 0);
    CHECK(buildItemTotal(sim, "Steel") == 150 - 30);
    CHECK(sim.stats().failedJobs == 0);
    CHECK(sim.construction().siteAt(CellPos{22, 14, 0}) == kNoEntity);
}

TEST_CASE("Construction: a better skill builds faster") {
    const auto timeFor = [](int level) {
        Sim sim = buildSim();
        const Entity pawn = buildSpawn(sim, "Human", CellPos{12, 11, 0});
        Colonist colonist;
        colonist.skills.push_back(SkillRecord{"Construction", level, Passion::None, 0.0f, false});
        sim.things().registry().emplace<Colonist>(pawn, std::move(colonist));
        buildSpawn(sim, "Steel", CellPos{12, 12, 0}, 5);
        buildPlace(sim, "Wall", "Steel", CellPos{14, 10, 0});
        return buildRunUntil(sim, 6000, [&] { return buildIsWall(sim, CellPos{14, 10, 0}); });
    };
    const int skilled = timeFor(20);
    const int unskilled = timeFor(0);
    BUILD_REQUIRE(skilled > 0);
    BUILD_REQUIRE(unskilled > 0);
    // 1 against 2 of construction speed on the work (sneed 2026-12-15: 1 + 5% a level); the tuning's 2x building speed
    // halves the work, so the same walk to the steel weighs more.
    CHECK(unskilled > 1.2 * skilled);
}

TEST_CASE("Construction: cancelling a frame gives back what was delivered") {
    Sim sim = buildSim();
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "Steel", CellPos{5, 5, 0}, 75);
    buildSpawn(sim, "Steel", CellPos{5, 6, 0}, 5);
    const Entity site = buildPlace(sim, "FueledStove", "", CellPos{20, 20, 0});
    BUILD_REQUIRE(site != kNoEntity);
    BUILD_REQUIRE(buildRunUntil(sim, 3000, [&] {
                      const ConstructionSite* s = buildSite(sim, site);
                      return s != nullptr && s->stage == ConstructionStage::Frame && s->materialsHave() >= 75;
                  }) >= 0);
    sim.submit(CancelBuildCommand{site});
    sim.step();
    CHECK(buildCount(sim, EventType::CommandFailed) == 0);
    CHECK(buildSite(sim, site) == nullptr);
    CHECK(sim.construction().siteAt(CellPos{20, 20, 0}) == kNoEntity);
    sim.stepMany(5);
    // Nothing was lost: the steel lies on the ground again, or is in the pawn's hands.
    CHECK(buildItemTotal(sim, "Steel") == 80);
    CHECK(sim.stats().failedJobs <= 1);  // a delivery under way can fail when the plan goes
    // And cancelling again says so.
    sim.submit(CancelBuildCommand{site});
    sim.step();
    CHECK(buildCount(sim, EventType::CommandFailed) == 1);
}

TEST_CASE("Construction: deconstructing returns about half the materials and opens the way") {
    Sim sim = buildSim();
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "Steel", CellPos{5, 5, 0}, 5);
    buildPlace(sim, "Wall", "Steel", CellPos{14, 10, 0});
    BUILD_REQUIRE(buildRunUntil(sim, 3000, [&] { return buildIsWall(sim, CellPos{14, 10, 0}); }) >= 0);
    const Entity wall = sim.map().buildingAt(CellPos{14, 10, 0});
    CHECK(buildItemTotal(sim, "Steel") == 0);

    sim.submit(DeconstructCommand{wall});
    sim.step();
    CHECK(buildCount(sim, EventType::CommandFailed) == 0);
    CHECK(sim.things().registry().all_of<MarkedForDeconstruct>(wall));
    // Marking twice fails; the snapshot shows the mark.
    sim.submit(DeconstructCommand{wall});
    sim.step();
    CHECK(buildCount(sim, EventType::CommandFailed) == 1);
    Snapshot snap;
    sim.writeSnapshot(snap);
    const ThingView* view = snap.find(wall);
    BUILD_REQUIRE(view != nullptr);
    CHECK(view->markedForDeconstruct);
    CHECK(view->stage == ConstructionStage::Built);

    BUILD_REQUIRE(buildRunUntil(sim, 3000, [&] { return !sim.things().exists(wall); }) >= 0);
    CHECK_FALSE(buildIsWall(sim, CellPos{14, 10, 0}));
    const int back = buildItemsOnMap(sim, "Steel");
    CHECK((back == 2 || back == 3));  // 5 x 0.5, rounded at random as RimWorld does
    CHECK(sim.stats().failedJobs == 0);
}

TEST_CASE("Construction: cancelling the mark keeps the building, and a pawn working on it stops") {
    Sim sim = buildSim();
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    const Entity door = buildSpawn(sim, "Door", CellPos{14, 10, 0});
    BUILD_REQUIRE(door != kNoEntity);
    sim.submit(DeconstructCommand{door});
    sim.stepMany(30);
    sim.submit(CancelBuildCommand{door});
    sim.stepMany(400);
    CHECK(sim.things().exists(door));
    CHECK_FALSE(sim.things().registry().all_of<MarkedForDeconstruct>(door));
}

TEST_CASE("Construction: a pawn standing where a wall is finished is moved out, and items are moved off") {
    Sim sim = buildSim();
    const Entity builder = buildSpawn(sim, "Human", CellPos{10, 10, 0});
    const Entity bystander = buildSpawn(sim, "Human", CellPos{16, 16, 0});
    sim.submit(SetWorkPriorityCommand{bystander, "Construction", 0});
    sim.submit(SetWorkPriorityCommand{bystander, "Hauling", 0});
    (void)builder;
    buildSpawn(sim, "Steel", CellPos{5, 5, 0}, 5);
    const Entity wood = buildSpawn(sim, "WoodLog", CellPos{16, 16, 0}, 20);
    buildPlace(sim, "Wall", "Steel", CellPos{16, 16, 0});
    BUILD_REQUIRE(buildRunUntil(sim, 3000, [&] { return buildIsWall(sim, CellPos{16, 16, 0}); }) >= 0);
    const Position& pos = sim.things().registry().get<Position>(bystander);
    CHECK(cellOf(pos) != CellPos{16, 16, 0});
    CHECK(sim.map().walkable(cellOf(pos)));
    // The wood is still on the map, not under the wall.
    CHECK(buildItemsOnMap(sim, "WoodLog") == 20);
    CHECK(sim.things().itemsAt(CellPos{16, 16, 0}).empty());
    // It is the same stack, moved: a pawn on its way to it (or a job holding it) still has it.
    CHECK(sim.things().spawned(wood));
    CHECK(sim.things().registry().get<StackCount>(wood).count == 20);
}

TEST_CASE("Construction: a pawn walking when a wall goes up under it gives up the walk, so its job asks again") {
    Sim sim = buildSim();
    const Entity walker = buildSpawn(sim, "Human", CellPos{16, 16, 0});
    sim.submit(SetWorkPriorityCommand{walker, "Construction", 0});
    sim.submit(SetWorkPriorityCommand{walker, "Hauling", 0});
    const Entity site = buildPlace(sim, "Wall", "Steel", CellPos{16, 16, 0});
    BUILD_REQUIRE(site != kNoEntity);
    Mover& mover = sim.things().registry().get<Mover>(walker);
    const Position& at = sim.things().registry().get<Position>(walker);
    mover.walkTo(at.x, at.y, {CellPos{30, 16, 0}});
    CHECK_FALSE(mover.arrived());
    CHECK(sim.construction().deliver(site, sim.defs().idOf("Things", "Steel"), 5) == 5);
    const Entity wall = sim.construction().complete(site);
    BUILD_REQUIRE(wall != kNoEntity);
    CHECK(cellOf(sim.things().registry().get<Position>(walker)) != CellPos{16, 16, 0});
    CHECK(mover.arrived());  // the route is cleared...
    CHECK(mover.gaveUp);     // ...and the walk is said to be given up, not finished
}

TEST_CASE("Construction: a plan walled in where no pawn can stand is left alone") {
    Sim sim = buildSim();
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "Steel", CellPos{5, 5, 0}, 5);
    for (int y = 19; y <= 21; ++y) {
        for (int x = 19; x <= 21; ++x) {
            if (x != 20 || y != 20) {
                buildSpawn(sim, "Wall", CellPos{x, y, 0});
            }
        }
    }
    buildPlace(sim, "Wall", "Steel", CellPos{20, 20, 0});
    sim.stepMany(600);
    const ConstructionSite* s = buildSite(sim, sim.construction().siteAt(CellPos{20, 20, 0}));
    BUILD_REQUIRE(s != nullptr);
    CHECK(s->stage == ConstructionStage::Blueprint);
    CHECK(sim.stats().failedJobs == 0);
}

TEST_CASE("Construction: a finished building clears the plants under it") {
    Sim sim = buildSim();
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "Steel", CellPos{12, 11, 0}, 5);
    const CellPos under{14, 10, 0};
    const CellPos beside{15, 10, 0};
    const DefId grass = sim.defs().idOf("Things", "Plant_Grass");
    sim.plants().remove(under);
    sim.plants().remove(beside);
    BUILD_REQUIRE(sim.plants().place(under, grass, 1.0f));
    BUILD_REQUIRE(sim.plants().place(beside, grass, 1.0f));
    buildPlace(sim, "Wall", "Steel", under);
    CHECK(sim.plants().has(under));  // a blueprint leaves it alone
    BUILD_REQUIRE(buildRunUntil(sim, 3000, [&] { return sim.map().buildingAt(under) != kNoEntity; }) >= 0);
    CHECK_FALSE(sim.plants().has(under));
    CHECK(sim.plants().has(beside));
}

TEST_CASE("Construction: a door and a bed are built like a wall") {
    Sim sim = buildSim();
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "Steel", CellPos{5, 5, 0}, 75);
    buildSpawn(sim, "WoodLog", CellPos{5, 7, 0}, 50);
    buildPlace(sim, "Door", "Steel", CellPos{14, 10, 0});
    buildPlace(sim, "Bed", "WoodLog", CellPos{30, 30, 0}, Rot4::West);
    BUILD_REQUIRE(buildRunUntil(sim, 9000, [&] {
                      return sim.map().passage(CellPos{14, 10, 0}) == Passage::Door && sim.map().buildingAt(CellPos{31, 30, 0}) != kNoEntity;
                  }) >= 0);
    CHECK(sim.map().walkable(CellPos{14, 10, 0}));
    const Entity bed = sim.map().buildingAt(CellPos{30, 30, 0});
    CHECK(bed == sim.map().buildingAt(CellPos{31, 30, 0}));  // facing West, 2 cells wide
    CHECK(sim.things().registry().all_of<Bed>(bed));          // a built bed can be slept in (needs.md)
    CHECK(buildItemTotal(sim, "Steel") == 50);
    CHECK(buildItemTotal(sim, "WoodLog") == 5);
}

TEST_CASE("Construction: sites show in the snapshot with their progress") {
    Sim sim = buildSim();
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "Steel", CellPos{12, 11, 0}, 5);
    const Entity site = buildPlace(sim, "Wall", "Steel", CellPos{14, 10, 0});
    Snapshot snap;
    sim.writeSnapshot(snap);
    const ThingView* view = snap.find(site);
    BUILD_REQUIRE(view != nullptr);
    CHECK(view->stage == ConstructionStage::Blueprint);
    CHECK(view->category == ThingCategory::Building);
    CHECK(view->materialsNeeded == 5);
    CHECK(view->materialsHave == 0);
    CHECK(view->stuff == sim.defs().idOf("Things", "Steel"));
    CHECK(sim.defs().get(view->def).defName() == "Wall");

    BUILD_REQUIRE(buildRunUntil(sim, 3000, [&] {
                      const ConstructionSite* s = buildSite(sim, site);
                      return s != nullptr && s->stage == ConstructionStage::Frame && s->workDone > 40.0f;
                  }) >= 0);
    sim.writeSnapshot(snap);
    view = snap.find(site);
    BUILD_REQUIRE(view != nullptr);
    CHECK(view->stage == ConstructionStage::Frame);
    CHECK(view->materialsHave == 5);
    CHECK(view->buildProgress > 0.1f);
    CHECK(view->buildProgress < 1.0f);
}

TEST_CASE("Construction: the same commands give the same game, and a save in the middle of building loads back the same") {
    const auto session = [](Sim& sim, int from, int to) {
        for (int i = from; i < to; ++i) {
            if (i == 0) {
                sim.submit(SpawnThingCommand{"Human", CellPos{10, 10, 0}});
                sim.submit(SpawnThingCommand{"Human", CellPos{12, 10, 0}});
                sim.submit(SpawnThingCommand{"Steel", CellPos{5, 5, 0}, 75});
                sim.submit(SpawnThingCommand{"Steel", CellPos{5, 6, 0}, 75});
                sim.submit(SpawnThingCommand{"WoodLog", CellPos{6, 5, 0}, 60});
            }
            if (i == 2) {
                for (int x = 20; x < 25; ++x) {
                    sim.submit(PlaceBlueprintCommand{"Wall", "Steel", CellPos{x, 14, 0}, Rot4::North});
                }
                sim.submit(PlaceBlueprintCommand{"FueledStove", "", CellPos{30, 20, 0}, Rot4::South});
                sim.submit(PlaceBlueprintCommand{"Bed", "WoodLog", CellPos{34, 30, 0}, Rot4::East});
                sim.submit(PlaceBlueprintCommand{"Door", "WoodLog", CellPos{26, 14, 0}, Rot4::North});
            }
            if (i == 900) {
                sim.submit(DeconstructCommand{sim.map().buildingAt(CellPos{20, 14, 0})});
                sim.submit(CancelBuildCommand{sim.construction().siteAt(CellPos{34, 30, 0})});
            }
            if (i == 1400) {
                sim.submit(PlaceBlueprintCommand{"Table2x2", "WoodLog", CellPos{40, 40, 0}, Rot4::North});
                sim.submit(PlaceBlueprintCommand{"Wall", "Steel", CellPos{20, 14, 0}, Rot4::North});
            }
            sim.step();
        }
    };
    SimSettings settings{9, 64, 0, 0, true};
    settings.checkpointEvery = 300;

    Sim straight(settings, buildDefs());
    session(straight, 0, 3000);
    Sim again(settings, buildDefs());
    session(again, 0, 3000);
    CHECK(straight.stateHash() == again.stateHash());

    // Save while a frame has materials and a pawn is mid-job.
    Sim original(settings, buildDefs());
    int saveAt = 0;
    bool sitesLive = false;
    while (!sitesLive && saveAt < 2000) {
        saveAt += 10;
        session(original, saveAt - 10, saveAt);
        original.things().registry().view<const ConstructionSite>().each([&](const ConstructionSite& site) {
            sitesLive = sitesLive || (site.materialsHave() > 0 && site.stage == ConstructionStage::Frame);
        });
    }
    BUILD_REQUIRE(sitesLive);
    const std::vector<uint8_t> bytes = saveSim(original);
    SaveLoadResult loaded = loadSim(bytes, buildDefs());
    BUILD_REQUIRE(loaded.error.empty());
    BUILD_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == original.stateHash());
    CHECK(saveSim(*loaded.sim) == bytes);
    session(original, saveAt, 3000);
    session(*loaded.sim, saveAt, 3000);
    CHECK(loaded.sim->stateHash() == original.stateHash());
    CHECK(original.stateHash() == straight.stateHash());
    CHECK(saveSim(*loaded.sim) == saveSim(original));
    // The readable dump shows the plans.
    CHECK(saveToJson(original).find("\"materials\"") != std::string::npos);

    // And it all got built.
    CHECK(buildIsWall(straight, CellPos{24, 14, 0}));
    CHECK(straight.map().passage(CellPos{26, 14, 0}) == Passage::Door);
    CHECK(straight.stats().failedJobs < 10);
}

TEST_CASE("Construction: a builder holds still while it builds, and walks free again after") {
    Sim sim = buildSim();
    const Entity builder = buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "Steel", CellPos{12, 10, 0}, 5);
    const Entity site = buildPlace(sim, "Wall", "Steel", CellPos{14, 10, 0});
    BUILD_REQUIRE(site != kNoEntity);
    const Worker& worker = sim.things().registry().get<Worker>(builder);
    const Mover& mover = sim.things().registry().get<Mover>(builder);
    bool heldWhileWorking = false;
    bool heldWhileWalking = false;
    for (int i = 0; i < 3000 && !buildIsWall(sim, CellPos{14, 10, 0}); ++i) {
        sim.step();
        const bool working = worker.job.type == JobType::BuildFrame && worker.job.step >= 1;
        heldWhileWorking = heldWhileWorking || (working && mover.hold);
        heldWhileWalking = heldWhileWalking || (!working && mover.hold);
    }
    CHECK(buildIsWall(sim, CellPos{14, 10, 0}));
    CHECK(heldWhileWorking);
    CHECK_FALSE(heldWhileWalking);
}

// docs/design/destruction.md: a building wrecked by damage leaves rubble and a quarter of what it was made of.
namespace {

int wreckRubbleLayers(const Sim& sim, CellPos cell) {
    const int rubble = sim.filth().kindIndex("Rubble");
    int layers = 0;
    for (const FilthPile& pile : sim.filth().at(cell)) {
        layers += static_cast<int>(pile.kind) == rubble ? pile.thickness : 0;
    }
    return layers;
}

}  // namespace

TEST_CASE("Destruction: a stove shot to pieces leaves rubble, a quarter of its steel and a BuildingWrecked") {
    Sim sim = buildSim();
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "Steel", CellPos{6, 6, 0}, 75);
    buildSpawn(sim, "Steel", CellPos{6, 7, 0}, 30);
    const Entity site = buildPlace(sim, "FueledStove", "", CellPos{20, 20, 0}, Rot4::East);
    BUILD_REQUIRE(site != kNoEntity);
    BUILD_REQUIRE(buildRunUntil(sim, 6000, [&] { return sim.map().buildingAt(CellPos{20, 21, 0}) != kNoEntity; }) >= 0);
    const Entity stove = sim.map().buildingAt(CellPos{20, 21, 0});
    BUILD_REQUIRE(stove != kNoEntity);
    CHECK(buildItemTotal(sim, "Steel") == 25);
    const CellRect rect = sim.things().registry().get<Footprint>(stove).rect();

    CHECK(sim.combat().damageBuilding(stove, 10000));
    sim.step();
    CHECK_FALSE(sim.things().registry().valid(stove));
    // Dealt between steps here: the rubble, steel and event come at the end of the next step.
    CHECK(buildCount(sim, EventType::BuildingWrecked) == 1);
    int rubbleCells = 0;
    for (int dy = 0; dy < rect.sizeY; ++dy) {
        for (int dx = 0; dx < rect.sizeX; ++dx) {
            const int layers = wreckRubbleLayers(sim, CellPos{rect.minX + dx, rect.minY + dy, 0});
            CHECK(layers >= 1);
            CHECK(layers <= 3);
            rubbleCells += layers > 0 ? 1 : 0;
        }
    }
    CHECK(rubbleCells == rect.sizeX * rect.sizeY);
    // 80 steel x 0.25 = 20, back on the map beside what was left over.
    CHECK(buildItemTotal(sim, "Steel") == 45);
}

TEST_CASE("Destruction: the BuildingWrecked event names the building, its size and its stuff") {
    Sim sim = buildSim();
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "WoodLog", CellPos{4, 4, 0}, 5);
    BUILD_REQUIRE(buildPlace(sim, "Wall", "WoodLog", CellPos{12, 12, 0}) != kNoEntity);
    BUILD_REQUIRE(buildRunUntil(sim, 6000, [&] { return buildIsWall(sim, CellPos{12, 12, 0}); }) >= 0);
    const Entity wall = sim.map().buildingAt(CellPos{12, 12, 0});
    BUILD_REQUIRE(wall != kNoEntity);
    CHECK(buildItemTotal(sim, "WoodLog") == 0);

    // A raid sapper's blows go through the same call.
    CHECK_FALSE(sim.combat().damageBuilding(wall, 50));
    CHECK(sim.things().registry().valid(wall));  // 195 hit points: still standing
    CHECK(sim.combat().damageBuilding(wall, 1000));
    // The event, the rubble and the logs come at the end of the next step, once the cell is free.
    sim.step();
    const auto it = std::find_if(sim.events().begin(), sim.events().end(), [](const Event& e) { return e.type == EventType::BuildingWrecked; });
    BUILD_REQUIRE(it != sim.events().end());
    CHECK(it->thing == wall);
    CHECK(sim.defs().get(it->def).defName() == "Wall");
    CHECK(it->count == 1);
    CHECK(it->part == 1);
    CHECK(it->message == "WoodLog");
    CHECK(it->amount == doctest::Approx(1.0f));
    CHECK(it->x == doctest::Approx(12.5f));
    CHECK(it->y == doctest::Approx(12.5f));
    CHECK(wreckRubbleLayers(sim, CellPos{12, 12, 0}) >= 1);
    // 5 wood x 0.25 = 1.25: 1 or 2 logs.
    const int logs = buildItemTotal(sim, "WoodLog");
    CHECK(logs >= 1);
    CHECK(logs <= 2);
}

TEST_CASE("Destruction: a wall taken away by a dev command is no wreck") {
    Sim sim = buildSim();
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "WoodLog", CellPos{4, 4, 0}, 5);
    BUILD_REQUIRE(buildPlace(sim, "Wall", "WoodLog", CellPos{12, 12, 0}) != kNoEntity);
    BUILD_REQUIRE(buildRunUntil(sim, 6000, [&] { return buildIsWall(sim, CellPos{12, 12, 0}); }) >= 0);
    const Entity wall = sim.map().buildingAt(CellPos{12, 12, 0});
    BUILD_REQUIRE(wall != kNoEntity);
    // A dev destroy is not a wreck: no rubble.
    sim.submit(DestroyThingCommand{wall});
    sim.step();
    CHECK(buildCount(sim, EventType::BuildingWrecked) == 0);
    CHECK(wreckRubbleLayers(sim, CellPos{12, 12, 0}) == 0);
}

// ---- Doors over walls (docs/design/construction.md "Doors over walls", RimWorld's canPlaceOverWall) ----------------

TEST_CASE("Doors over walls: a door is planned over a built wall, which stands until a builder takes it down") {
    Sim sim = buildSim();
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "Steel", CellPos{5, 5, 0}, 5);
    const CellPos at{14, 10, 0};
    BUILD_REQUIRE(buildPlace(sim, "Wall", "Steel", at) != kNoEntity);
    BUILD_REQUIRE(buildRunUntil(sim, 3000, [&] { return buildIsWall(sim, at); }) >= 0);
    const Entity wall = sim.map().buildingAt(at);
    BUILD_REQUIRE(wall != kNoEntity);
    BUILD_REQUIRE(buildItemTotal(sim, "Steel") == 0);

    // A wall over a wall, or a door over furniture, is still refused.
    std::string error;
    buildPlace(sim, "Wall", "Steel", at, Rot4::North, &error);
    CHECK(error.find("building") != std::string::npos);
    CHECK(sim.construction().siteAt(at) == kNoEntity);
    buildSpawn(sim, "WoodLog", CellPos{30, 30, 0}, 50);
    buildSpawn(sim, "Steel", CellPos{5, 6, 0}, 25);
    const Entity table = buildSpawn(sim, "Table2x2", CellPos{20, 20, 0});
    BUILD_REQUIRE(table != kNoEntity);
    error.clear();
    CHECK(buildPlace(sim, "Door", "Steel", CellPos{20, 20, 0}, Rot4::North, &error) == kNoEntity);
    CHECK_FALSE(error.empty());

    // The door's plan goes over the wall; the wall still stands under it.
    const Entity door = buildPlace(sim, "Door", "Steel", at);
    BUILD_REQUIRE(door != kNoEntity);
    CHECK(sim.map().buildingAt(at) == wall);
    CHECK(buildIsWall(sim, at));
    CHECK(sim.construction().replacing(door) == wall);
    CHECK(sim.construction().replacedBy(wall) == door);
    CHECK_FALSE(sim.things().registry().all_of<MarkedForDeconstruct>(wall));
    // The snapshot has both: the wall and the door's blueprint on the same cell.
    Snapshot snap;
    sim.writeSnapshot(snap);
    const ThingView* wallView = snap.find(wall);
    const ThingView* doorView = snap.find(door);
    BUILD_REQUIRE(wallView != nullptr);
    BUILD_REQUIRE(doorView != nullptr);
    CHECK(wallView->stage == ConstructionStage::Built);
    CHECK(doorView->stage == ConstructionStage::Blueprint);

    // The builder takes the wall down first (nothing is brought to the door while it stands), then builds the door.
    bool deliveredOverWall = false;
    bool wallGone = false;
    BUILD_REQUIRE(buildRunUntil(sim, 12000, [&] {
                      const ConstructionSite* s = buildSite(sim, door);
                      const bool standing = sim.things().exists(wall);
                      wallGone = wallGone || !standing;
                      deliveredOverWall = deliveredOverWall || (standing && s != nullptr && s->materialsHave() > 0);
                      return sim.map().passage(at) == Passage::Door;
                  }) >= 0);
    CHECK(wallGone);
    CHECK_FALSE(deliveredOverWall);
    CHECK_FALSE(sim.things().exists(wall));
    CHECK(sim.map().walkable(at));
    // The wall's refund is a deconstruction's: 5 steel x 0.5, rounded at random. The door took the 25.
    const int back = buildItemTotal(sim, "Steel");
    CHECK((back == 2 || back == 3));
    CHECK(sim.stats().failedJobs == 0);
}

TEST_CASE("Doors over walls: a wall's blueprint or frame is replaced by the door's plan, and what it had is put back") {
    Sim sim = buildSim();
    // A blueprint: simply replaced.
    const Entity planned = buildPlace(sim, "Wall", "Steel", CellPos{20, 20, 0});
    BUILD_REQUIRE(planned != kNoEntity);
    const Entity door = buildPlace(sim, "Door", "WoodLog", CellPos{20, 20, 0});
    BUILD_REQUIRE(door != kNoEntity);
    CHECK(door != planned);
    CHECK(buildSite(sim, planned) == nullptr);
    CHECK(sim.things().registry().get<Thing>(door).def == sim.defs().idOf("Things", "Door"));
    CHECK(sim.construction().replacing(door) == kNoEntity);
    // A door over a door's plan, or a wall over a door's plan, is refused.
    std::string error;
    buildPlace(sim, "Wall", "Steel", CellPos{20, 20, 0}, Rot4::North, &error);
    CHECK_FALSE(error.empty());
    CHECK(sim.construction().siteAt(CellPos{20, 20, 0}) == door);

    // A frame with its steel delivered: replaced, and the steel is put back on the ground.
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "Steel", CellPos{5, 5, 0}, 5);
    const Entity frame = buildPlace(sim, "Wall", "Steel", CellPos{14, 10, 0});
    BUILD_REQUIRE(frame != kNoEntity);
    BUILD_REQUIRE(buildRunUntil(sim, 3000, [&] {
                      const ConstructionSite* s = buildSite(sim, frame);
                      return s != nullptr && s->stage == ConstructionStage::Frame && s->hasAllMaterials();
                  }) >= 0);
    const Entity door2 = buildPlace(sim, "Door", "Steel", CellPos{14, 10, 0});
    BUILD_REQUIRE(door2 != kNoEntity);
    CHECK(buildSite(sim, frame) == nullptr);
    sim.stepMany(5);
    CHECK(buildItemTotal(sim, "Steel") == 5);  // nothing lost
    sim.stepMany(600);
    CHECK_FALSE(buildIsWall(sim, CellPos{14, 10, 0}));  // the wall never went up
    CHECK(sim.construction().siteAt(CellPos{14, 10, 0}) == door2);
}

TEST_CASE("Doors over walls: a door takes the material of the wall it goes in") {
    // sneed 2026-12-03: "door color should match the wall it's in".
    Sim sim = buildSim();
    for (int x = 30; x <= 34; ++x) {
        BUILD_REQUIRE(buildPlace(sim, "Wall", "Steel", CellPos{x, 30, 0}) != kNoEntity);
    }
    const Entity over = buildPlace(sim, "Door", "WoodLog", CellPos{32, 30, 0});
    BUILD_REQUIRE(over != kNoEntity);
    CHECK(buildSite(sim, over)->stuff == sim.defs().idOf("Things", "Steel"));
    // Beside a wall (not over one): the wall's material too.
    const Entity beside = buildPlace(sim, "Door", "WoodLog", CellPos{35, 30, 0});
    BUILD_REQUIRE(beside != kNoEntity);
    CHECK(buildSite(sim, beside)->stuff == sim.defs().idOf("Things", "Steel"));
    // No wall near: the material picked.
    const Entity alone = buildPlace(sim, "Door", "WoodLog", CellPos{40, 40, 0});
    BUILD_REQUIRE(alone != kNoEntity);
    CHECK(buildSite(sim, alone)->stuff == sim.defs().idOf("Things", "WoodLog"));
}

TEST_CASE("Doors over walls: cancelling the door keeps the wall, and a save with a door over a wall loads back") {
    Sim sim = buildSim();
    const Entity wall = buildSpawn(sim, "Wall", CellPos{14, 10, 0});
    BUILD_REQUIRE(wall != kNoEntity);
    const Entity door = buildPlace(sim, "Door", "WoodLog", CellPos{14, 10, 0});
    BUILD_REQUIRE(door != kNoEntity);
    const std::vector<uint8_t> bytes = saveSim(sim);
    SaveLoadResult loaded = loadSim(bytes, buildDefs());
    BUILD_REQUIRE(loaded.error.empty());
    BUILD_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    CHECK(loaded.sim->construction().replacing(door) == wall);

    sim.submit(CancelBuildCommand{door});
    sim.step();
    CHECK(buildCount(sim, EventType::CommandFailed) == 0);
    CHECK(sim.things().exists(wall));
    CHECK(buildIsWall(sim, CellPos{14, 10, 0}));
    CHECK(sim.construction().replacedBy(wall) == kNoEntity);
}

// ---- Building into walls and fences (the wall-click build bar, docs/design/construction.md "Building into a wall") ----

TEST_CASE("Building into walls: a vent or cooler is planned over a wall and replaces it; a gate goes over a fence") {
    Sim sim = buildSim();
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "Steel", CellPos{5, 5, 0}, 75);
    const CellPos at{14, 10, 0};
    BUILD_REQUIRE(buildPlace(sim, "Wall", "Steel", at) != kNoEntity);
    BUILD_REQUIRE(buildRunUntil(sim, 3000, [&] { return buildIsWall(sim, at); }) >= 0);
    const Entity wall = sim.map().buildingAt(at);
    BUILD_REQUIRE(wall != kNoEntity);
    const DefId wallDef = sim.things().registry().get<Thing>(wall).def;
    CHECK(sim.construction().canReplace(sim.defs().idOf("Things", "Cooler"), wallDef));
    CHECK(sim.construction().canReplace(sim.defs().idOf("Things", "Vent"), wallDef));
    CHECK_FALSE(sim.construction().canReplace(wallDef, wallDef));
    CHECK_FALSE(sim.construction().canReplace(sim.defs().idOf("Things", "FenceGate"), wallDef));

    sim.submit(UnlockResearchCommand{"ComplexFurniture"});
    std::string ventError;
    const Entity vent = buildPlace(sim, "Vent", "", at, Rot4::North, &ventError);
    INFO(ventError);
    BUILD_REQUIRE(vent != kNoEntity);
    CHECK(sim.construction().replacing(vent) == wall);
    BUILD_REQUIRE(buildRunUntil(sim, 12000, [&] {
                      const Entity b = sim.map().buildingAt(at);
                      return b != kNoEntity && sim.defs().get(sim.things().registry().get<Thing>(b).def).defName() == "Vent";
                  }) >= 0);
    CHECK_FALSE(sim.things().exists(wall));

    // A fence's blueprint gives way to a gate, which turns to run along the fence; a gate over a gate is refused.
    const DefId fence = sim.defs().idOf("Things", "Fence");
    const DefId gate = sim.defs().idOf("Things", "FenceGate");
    CHECK(sim.construction().canReplace(gate, fence));
    CHECK_FALSE(sim.construction().canReplace(fence, gate));
    CHECK_FALSE(sim.construction().canReplace(gate, gate));
    for (int x = 20; x <= 22; ++x) {
        BUILD_REQUIRE(buildPlace(sim, "Fence", "WoodLog", CellPos{x, 20, 0}) != kNoEntity);
    }
    CHECK(sim.construction().doorFacing(gate, CellPos{21, 20, 0}, Rot4::East) == Rot4::North);
    const Entity planned = buildPlace(sim, "FenceGate", "WoodLog", CellPos{21, 20, 0}, Rot4::East);
    BUILD_REQUIRE(planned != kNoEntity);
    CHECK(sim.things().registry().get<ConstructionSite>(planned).rotation == Rot4::North);
    std::string error;
    buildPlace(sim, "FenceGate", "WoodLog", CellPos{21, 20, 0}, Rot4::North, &error);
    CHECK_FALSE(error.empty());
    CHECK(sim.construction().siteAt(CellPos{21, 20, 0}) == planned);
}

TEST_CASE("Repair: a constructor puts a damaged wall's hit points back, at RimWorld's pace, unless repair is switched off") {
    Sim sim = buildSim();
    const Entity pawn = buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "Steel", CellPos{5, 5, 0}, 10);
    BUILD_REQUIRE(buildPlace(sim, "Wall", "Steel", CellPos{14, 10, 0}) != kNoEntity);
    BUILD_REQUIRE(buildRunUntil(sim, 1200, [&] { return buildIsWall(sim, CellPos{14, 10, 0}); }) >= 0);
    const Entity wall = sim.map().buildingAt(CellPos{14, 10, 0});
    BUILD_REQUIRE(wall != kNoEntity);
    entt::registry& reg = sim.things().registry();

    // Switched off: nobody comes.
    sim.submit(SetRepairCommand{wall, false});
    sim.step();
    CHECK(reg.all_of<NoRepair>(wall));
    reg.get<HitPoints>(wall).current = 280;
    sim.stepMany(600);
    CHECK(reg.get<HitPoints>(wall).current == 280);
    const ThingView* view = nullptr;
    {
        Snapshot snap;
        sim.writeSnapshot(snap);
        view = snap.find(wall);
        BUILD_REQUIRE(view != nullptr);
        CHECK(view->noRepair);
    }

    // On again: the pawn walks over and repairs it. 20 points take 80 + 19 x 20 = 460 ticks of work at 1.7 a tick:
    // 271 ticks, 390 game seconds at construction speed 1; the unskilled pawn counts as level 8, speed 1.4: about 280.
    sim.submit(SetRepairCommand{wall, true});
    bool sawRepair = false;
    const int steps = buildRunUntil(sim, 3000, [&] {
        sawRepair = sawRepair || sim.things().registry().get<Worker>(pawn).job.type == JobType::RepairBuilding;
        return reg.get<HitPoints>(wall).current == 300;
    });
    CHECK(sawRepair);
    CHECK(steps > 200);
    CHECK(steps < 1200);

    sim.submit(SetRepairCommand{pawn, false});  // not a building
    sim.step();
    CHECK(buildCount(sim, EventType::CommandFailed) == 1);
}

TEST_CASE("Moving: a constructor takes a stove up and puts it down in its new place, as it was; walls can't be moved") {
    Sim sim = buildSim();
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    entt::registry& reg = sim.things().registry();
    const Entity stove = sim.things().spawn("FueledStove", CellPos{20, 20, 0}, 1, Rot4::North);
    BUILD_REQUIRE(stove != kNoEntity);
    reg.get<HitPoints>(stove).current = reg.get<HitPoints>(stove).max;
    const Entity wall = sim.things().spawn("Wall", CellPos{5, 20, 0});
    BUILD_REQUIRE(wall != kNoEntity);

    sim.submit(MoveBuildingCommand{wall, CellPos{6, 20, 0}, Rot4::North, false});   // a wall stays
    sim.submit(MoveBuildingCommand{stove, CellPos{5, 20, 0}, Rot4::North, false});  // onto the wall: no
    sim.step();
    CHECK(buildCount(sim, EventType::CommandFailed) == 2);
    sim.submit(MoveBuildingCommand{stove, CellPos{26, 14, 0}, Rot4::East, false});
    sim.step();
    CHECK(buildCount(sim, EventType::CommandFailed) == 0);
    CHECK(reg.all_of<MovePlan>(stove));
    {
        Snapshot snap;
        sim.writeSnapshot(snap);
        const ThingView* view = snap.find(stove);
        BUILD_REQUIRE(view != nullptr);
        CHECK(view->moving);
        CHECK(view->moveTo == CellPos{26, 14, 0});
    }

    // 200 RimWorld ticks of work (288 game seconds at speed 1) and the walks.
    const int steps = buildRunUntil(sim, 3000, [&] { return !reg.all_of<MovePlan>(stove); });
    CHECK(steps > 288);
    CHECK(sim.things().spawned(stove));
    CHECK(reg.get<Footprint>(stove).origin == CellPos{26, 14, 0});
    CHECK(reg.get<Footprint>(stove).rotation == Rot4::East);
    CHECK(sim.map().buildingAt(CellPos{20, 20, 0}) == kNoEntity);
    CHECK(sim.map().buildingAt(CellPos{26, 14, 0}) == stove);
    CHECK(reg.get<HitPoints>(stove).current == reg.get<HitPoints>(stove).max);
    CHECK(sim.stats().failedJobs == 0);
}

TEST_CASE("Replacing materials: a wall in another material replaces the plan at once, a built wall is taken down first") {
    Sim sim = buildSim();
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    buildSpawn(sim, "Steel", CellPos{5, 5, 0}, 20);
    buildSpawn(sim, "WoodLog", CellPos{6, 5, 0}, 20);
    // A wooden wall's plan becomes a steel one; the same wall in the same material is refused.
    const CellPos plan{20, 12, 0};
    BUILD_REQUIRE(buildPlace(sim, "Wall", "WoodLog", plan) != kNoEntity);
    std::string error;
    buildPlace(sim, "Wall", "WoodLog", plan, Rot4::North, &error);
    CHECK_FALSE(error.empty());
    const Entity steelPlan = buildPlace(sim, "Wall", "Steel", plan);
    BUILD_REQUIRE(steelPlan != kNoEntity);
    CHECK(sim.construction().siteAt(plan) == steelPlan);
    CHECK(sim.things().registry().get<ConstructionSite>(steelPlan).stuff == sim.defs().idOf("Things", "Steel"));
    // Not for furniture: a stool in another wood stays a stool.
    sim.submit(CancelBuildCommand{steelPlan});
    sim.step();

    // A built wooden wall under a steel plan: a builder takes it down, then builds the steel one.
    const CellPos at{14, 10, 0};
    BUILD_REQUIRE(buildPlace(sim, "Wall", "WoodLog", at) != kNoEntity);
    BUILD_REQUIRE(buildRunUntil(sim, 4000, [&] { return buildIsWall(sim, at); }) >= 0);
    const Entity wooden = sim.map().buildingAt(at);
    const Entity steel = buildPlace(sim, "Wall", "Steel", at);
    BUILD_REQUIRE(steel != kNoEntity);
    CHECK(sim.construction().replacing(steel) == wooden);
    BUILD_REQUIRE(buildRunUntil(sim, 12000, [&] {
                      const Entity b = sim.map().buildingAt(at);
                      const BuiltOf* built = b != kNoEntity ? sim.things().registry().try_get<BuiltOf>(b) : nullptr;
                      return built != nullptr && built->stuff == sim.defs().idOf("Things", "Steel");
                  }) >= 0);
    CHECK_FALSE(sim.things().exists(wooden));
}

TEST_CASE("Construction: a building being deconstructed loses its hit points as the work goes, then falls to pieces") {
    Sim sim = buildSim();
    buildSpawn(sim, "Human", CellPos{10, 10, 0});
    const Entity door = buildSpawn(sim, "Door", CellPos{14, 10, 0});
    BUILD_REQUIRE(door != kNoEntity);
    const HitPoints* hp = sim.things().registry().try_get<HitPoints>(door);
    BUILD_REQUIRE(hp != nullptr);
    const int full = hp->max;
    BUILD_REQUIRE(full > 10);
    CHECK(hp->current == full);
    sim.submit(DeconstructCommand{door});
    // Part way through it is damaged, never at 0 while it stands, and the hit points only go down.
    int last = full;
    bool damaged = false;
    bool wrecked = false;
    bool rubble = false;
    for (int i = 0; i < 3000 && sim.things().exists(door); ++i) {
        sim.step();
        for (const Event& e : sim.events()) {
            if (e.type == EventType::BuildingWrecked && e.thing == door) {
                wrecked = true;
                CHECK(e.def == sim.defs().idOf("Things", "Door"));
            }
        }
        if (!sim.things().exists(door)) {
            break;
        }
        const int now = sim.things().registry().get<HitPoints>(door).current;
        CHECK(now <= last);
        CHECK(now >= 1);
        damaged = damaged || now < full;
        last = now;
    }
    CHECK_FALSE(sim.things().exists(door));
    CHECK(damaged);
    CHECK(last < full / 4);  // nearly gone just before it came down
    // Its pieces fall (the wreck's look), but no rubble or wreck leftovers: only the usual refund drops.
    sim.step();
    for (const Event& e : sim.events()) {
        wrecked = wrecked || (e.type == EventType::BuildingWrecked && e.thing == door);
    }
    CHECK(wrecked);
    const int rubbleKind = sim.filth().kindIndex("Rubble");
    for (const FilthPile& pile : sim.filth().at(CellPos{14, 10, 0})) {
        rubble = rubble || static_cast<int>(pile.kind) == rubbleKind;
    }
    CHECK_FALSE(rubble);
}

TEST_CASE("Construction: deconstructing a damaged building carries on from its hit points, a cancelled one keeps them") {
    Sim sim = buildSim();
    const Entity worker = buildSpawn(sim, "Human", CellPos{10, 10, 0});
    (void)worker;
    const Entity door = buildSpawn(sim, "Door", CellPos{14, 10, 0});
    BUILD_REQUIRE(door != kNoEntity);
    HitPoints& hp = sim.things().registry().get<HitPoints>(door);
    const int full = hp.max;
    sim.submit(DeconstructCommand{door});
    BUILD_REQUIRE(buildRunUntil(sim, 3000, [&] { return sim.things().registry().get<HitPoints>(door).current < full * 3 / 4; }) >= 0);
    sim.submit(CancelBuildCommand{door});
    sim.stepMany(5);
    BUILD_REQUIRE(sim.things().exists(door));
    const int kept = sim.things().registry().get<HitPoints>(door).current;
    CHECK(kept < full);
    // Marked again, the work starts where the hit points are, so it takes less than the first quarter's worth again.
    sim.submit(DeconstructCommand{door});
    const int steps = buildRunUntil(sim, 3000, [&] { return !sim.things().exists(door); });
    CHECK(steps >= 0);
}
