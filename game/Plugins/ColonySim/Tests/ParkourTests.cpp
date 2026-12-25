// Parkour (sneed 2026-11-29, docs/design/parkour.md): vault over low things, climb onto walls, roofs and rock tops (at
// most two storeys, stamina permitting: out of it, the climber falls), walk along tops, drop off edges and roll.

#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Health.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/UpperFloors.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define PARKOUR_REQUIRE(...)                                   \
    do {                                                       \
        const bool parkourOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(parkourOk, #__VA_ARGS__);                \
        if (!parkourOk) {                                      \
            return;                                            \
        }                                                      \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> parkourDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> parkourSim() { return std::make_unique<Sim>(SimSettings{11, 48, 0, 0, true}, parkourDefs()); }

// The player's colonist at `cell`, under direct control.
Entity parkourPlayer(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.things().registry().emplace<Colonist>(pawn);
    sim.jobs().addWorker(pawn);
    sim.submit(ControlPawnCommand{pawn});
    sim.step();
    return pawn;
}

// A wall from (x, y0) to (x, y1) on `level`.
void parkourWall(Sim& sim, int x, int y0, int y1, int level = 0) {
    for (int y = y0; y <= y1; ++y) {
        CHECK(sim.things().spawn("Wall", CellPos{x, y, level}) != kNoEntity);
    }
}

// Runs the player toward +x (or the way given) at `mps` metres a real second for `steps` steps.
void parkourRun(Sim& sim, Entity pawn, int steps, float dirX = 1.0f, float dirY = 0.0f, float mps = 4.5f) {
    entt::registry& reg = sim.things().registry();
    const float per = mps / 30.0f;
    for (int i = 0; i < steps; ++i) {
        const Position& pos = reg.get<Position>(pawn);
        sim.submit(DirectMoveCommand{pawn, pos.x + dirX * per, pos.y + dirY * per});
        sim.step();
    }
}

// Runs until the pawn is in no move and on what it ends on; false if that takes over `limit` steps.
bool parkourSettle(Sim& sim, Entity pawn, int limit = 400) {
    for (int i = 0; i < limit; ++i) {
        if (!sim.things().registry().all_of<Traverse>(pawn)) {
            return true;
        }
        sim.step();
    }
    return false;
}

TraverseKind parkourKind(Sim& sim, Entity pawn) {
    const Traverse* t = sim.things().registry().try_get<Traverse>(pawn);
    return t != nullptr ? t->kind : TraverseKind::None;
}

}  // namespace

TEST_CASE("Parkour: what a climber can stand on: wall tops, roofs, rock tops, floors") {
    auto sim = parkourSim();
    const ParkourSystem& parkour = sim->parkour();
    Map& map = sim->editMap();
    parkourWall(*sim, 10, 10, 12);
    // A closed room (roofed) 20..24 x 20..24.
    for (int y = 20; y <= 24; ++y) {
        for (int x = 20; x <= 24; ++x) {
            if (x == 20 || x == 24 || y == 20 || y == 24) {
                CHECK(sim->things().spawn("Wall", CellPos{x, y, 0}) != kNoEntity);
            }
        }
    }
    sim->rooms().update();
    map.setTerrain(CellPos{30, 30, 0}, Terrain::Rock);
    const float ground = map.groundHeight(CellPos{10, 11, 0});
    CHECK(std::isnan(parkour.topSurface(CellPos{5, 5, 1})));                          // open air over open ground
    CHECK(parkour.topSurface(CellPos{10, 11, 1}) == doctest::Approx(ground + 3.0f));  // a wall's top
    CHECK(parkour.topSurface(CellPos{22, 22, 1}) == doctest::Approx(map.groundHeight(CellPos{22, 22, 0}) + 3.0f));  // the roof
    CHECK(parkour.topSurface(CellPos{30, 30, 1}) == doctest::Approx(map.groundHeight(CellPos{30, 30, 0}) + 4.0f));  // rock

    // From the ground, the wall's column is a surface up a level (climbed); open ground is a floor; from a top, open
    // ground beside it is a drop.
    const ParkourColumn wall = parkour.column(10, 11, 0);
    CHECK(wall.kind == ParkourColumn::Kind::Surface);
    CHECK(wall.level == 1);
    CHECK_FALSE(wall.floor);
    const ParkourColumn open = parkour.column(9, 11, 0);
    CHECK(open.kind == ParkourColumn::Kind::Surface);
    CHECK(open.floor);
    CHECK(parkour.column(9, 11, 1).kind == ParkourColumn::Kind::Drop);

    // Sandbags are low: vaulted.
    CHECK(sim->things().spawn("Sandbags", CellPos{15, 15, 0}) != kNoEntity);
    CHECK(parkour.column(15, 15, 0).kind == ParkourColumn::Kind::Vault);
}

TEST_CASE("Parkour: the player runs into a wall, climbs it, walks along the top and rolls off the far side") {
    auto sim = parkourSim();
    parkourWall(*sim, 12, 4, 16);
    const Entity pawn = parkourPlayer(*sim, CellPos{8, 10, 0});
    entt::registry& reg = sim->things().registry();
    // Run at it: a climb starts at the face.
    bool climbed = false;
    for (int i = 0; i < 90 && !climbed; ++i) {
        parkourRun(*sim, pawn, 1);
        climbed = parkourKind(*sim, pawn) == TraverseKind::Climb;
    }
    PARKOUR_REQUIRE(climbed);
    const float before = sim->melee().stamina(pawn);
    // Drawn on the way: the snapshot follows the move (into the hand over hand: the catch only reaches up from standing).
    for (int i = 0; i < 40; ++i) {
        sim->step();
    }
    Snapshot snap;
    sim->writeSnapshot(snap);
    bool seen = false;
    for (const ThingView& v : snap.things) {
        if (v.id == pawn) {
            seen = v.traverse.kind == TraverseKind::Climb && v.traverse.seconds > 1.0f && v.z > sim->map().heightAt(v.x, v.y) + 0.1f;
        }
    }
    CHECK(seen);
    PARKOUR_REQUIRE(parkourSettle(*sim, pawn));
    // On top: a level up, standing on the wall's top at 3 m, a good deal of stamina spent.
    const Position& pos = reg.get<Position>(pawn);
    CHECK(pos.level == 1);
    CHECK(static_cast<int>(std::floor(pos.x)) == 12);
    PARKOUR_REQUIRE(reg.all_of<Perch>(pawn));
    CHECK(reg.get<Perch>(pawn).z == doctest::Approx(sim->map().groundHeight(CellPos{12, 10, 0}) + 3.0f));
    CHECK(sim->melee().stamina(pawn) < before - 20.0f);
    CHECK(sim->parkour().climbs() == 1);

    // Along the top (north), staying on it.
    parkourRun(*sim, pawn, 30, 0.0f, 1.0f, 2.0f);
    CHECK(reg.all_of<Perch>(pawn));
    CHECK(reg.get<Position>(pawn).y > 11.5f);
    CHECK(reg.get<Position>(pawn).level == 1);

    // Off the far side at a run: a drop, a roll, then on the ground beyond, moving on.
    bool dropped = false;
    for (int i = 0; i < 30 && !dropped; ++i) {
        parkourRun(*sim, pawn, 1);
        dropped = parkourKind(*sim, pawn) == TraverseKind::Drop;
    }
    PARKOUR_REQUIRE(dropped);
    CHECK(reg.get<Traverse>(pawn).landing == LandingKind::Roll);
    bool rolled = false;
    for (int i = 0; i < 200 && reg.all_of<Traverse>(pawn); ++i) {
        rolled = rolled || parkourKind(*sim, pawn) == TraverseKind::Land;
        sim->step();
    }
    CHECK(rolled);
    CHECK_FALSE(reg.all_of<Perch>(pawn));
    CHECK(reg.get<Position>(pawn).level == 0);
    CHECK(reg.get<Position>(pawn).x > 14.5f);  // the roll carried it on
    CHECK(sim->parkour().rolls() == 1);
}

TEST_CASE("Parkour: a slow frame's long step off the middle of a wall's top still drops, never sticks") {
    for (const float dir : {1.0f, -1.0f}) {
        auto sim = parkourSim();
        parkourWall(*sim, 12, 4, 16);
        const Entity pawn = parkourPlayer(*sim, CellPos{dir > 0.0f ? 8 : 16, 10, 0});
        entt::registry& reg = sim->things().registry();
        for (int i = 0; i < 90 && !reg.all_of<Traverse>(pawn); ++i) {
            parkourRun(*sim, pawn, 1, dir);
        }
        PARKOUR_REQUIRE(parkourKind(*sim, pawn) == TraverseKind::Climb);
        PARKOUR_REQUIRE(parkourSettle(*sim, pawn));
        PARKOUR_REQUIRE(reg.all_of<Perch>(pawn));
        CHECK(std::fabs(reg.get<Position>(pawn).x - 12.5f) < 0.2f);
        // A little past the middle of the top, the player's own body already most of a metre on (a 100 ms frame at a run,
        // and more): the sim is sent that place and steps its longest step for it, over the edge.
        const float from = 12.5f + dir * 0.05f;
        reg.get<Position>(pawn).x = from;
        sim->submit(DirectMoveCommand{pawn, from + dir * 0.9f, reg.get<Position>(pawn).y});
        sim->step();
        PARKOUR_REQUIRE(parkourKind(*sim, pawn) == TraverseKind::Drop);
        const Traverse& t = reg.get<Traverse>(pawn);
        CHECK((t.x1 - 12.5f) * dir > 0.5f + kPawnRadius);  // down clear of the wall
        PARKOUR_REQUIRE(parkourSettle(*sim, pawn));
        CHECK(reg.get<Position>(pawn).level == 0);
        CHECK_FALSE(reg.all_of<Perch>(pawn));
    }
}

TEST_CASE("Parkour: a body let go in the middle of a wide rock's top walks to the edge and gets down") {
    auto sim = parkourSim();
    for (int y = 10; y < 30; ++y) {
        for (int x = 10; x < 34; ++x) {
            sim->editMap().setTerrain(CellPos{x, y, 0}, Terrain::Rock);
        }
    }
    const Entity pawn = parkourPlayer(*sim, CellPos{4, 20, 0});
    entt::registry& reg = sim->things().registry();
    reg.get<Position>(pawn) = Position{22.5f, 21.5f, 1};
    int level = 0;
    float z = 0.0f;
    bool floor = true;
    PARKOUR_REQUIRE(sim->parkour().surfaceBelow(22.5f, 21.5f, 50.0f, level, z, floor));
    CHECK_FALSE(floor);
    reg.emplace<Perch>(pawn, Perch{z});
    sim->submit(ControlPawnCommand{kNoEntity});
    for (int i = 0; i < 300 && (reg.any_of<Perch, Traverse>(pawn) || !sim->map().walkable(cellOf(reg.get<Position>(pawn)))); ++i) {
        sim->step();
    }
    CHECK_FALSE(reg.all_of<Perch>(pawn));
    CHECK(reg.get<Position>(pawn).level == 0);
    CHECK(sim->map().walkable(cellOf(reg.get<Position>(pawn))));
}

TEST_CASE("Parkour: a body flung onto a mountain comes to rest on its top, not inside the rock, and gets down again") {
    auto sim = parkourSim();
    for (int y = 10; y < 30; ++y) {
        for (int x = 10; x < 34; ++x) {
            sim->editMap().setTerrain(CellPos{x, y, 0}, Terrain::Rock);
        }
    }
    const Entity pawn = parkourPlayer(*sim, CellPos{4, 20, 0});
    entt::registry& reg = sim->things().registry();
    sim->submit(ControlPawnCommand{kNoEntity});
    sim->step();
    reg.get<Position>(pawn) = Position{20.5f, 20.5f, 0};
    PARKOUR_REQUIRE(sim->thrown().fling(pawn, 2.0f, 0.0f, 1.0f, 5.5f, ThrowCause::Flight, kNoEntity));
    bool onTop = false;
    int i = 0;
    for (; i < 1500 && (reg.any_of<Thrown, Perch, Traverse, KnockedDown>(pawn) || !onTop); ++i) {
        sim->step();
        onTop = onTop || reg.all_of<Perch>(pawn);
    }
    CHECK(onTop);
    CHECK(i < 1500);
    CHECK(sim->map().walkable(cellOf(reg.get<Position>(pawn))));
}

TEST_CASE("Parkour: somebody on an upper floor with no stairs left lets themselves down, and others stay") {
    for (const bool stairs : {false, true}) {
        CAPTURE(stairs);
        auto sim = parkourSim();
        // A room of walls, the floor over it a cell wider all round (so nobody climbs down the walls), and the stairs up to it or none.
        for (int y = 12; y <= 20; ++y) {
            for (int x = 14; x <= 22; ++x) {
                if (x == 14 || x == 22 || y == 12 || y == 20) {
                    parkourWall(*sim, x, y, y);
                }
            }
        }
        sim->rooms().update();
        for (int round = 0; round < 6; ++round) {  // each piece needs a wall under it or one beside it
            for (int y = 11; y <= 21; ++y) {
                for (int x = 13; x <= 23; ++x) {
                    (void)sim->upperFloors().lay(CellPos{x, y, 1});
                }
            }
        }
        PARKOUR_REQUIRE(sim->map().walkable(CellPos{18, 16, 1}));
        CHECK_FALSE(sim->editMap().regions().canReach(CellPos{18, 16, 1}, CellPos{4, 4, 0}));
        if (stairs) {
            PARKOUR_REQUIRE(sim->things().spawn("Stairs", CellPos{18, 8, 0}, 1, Rot4::North) != kNoEntity);
            PARKOUR_REQUIRE(sim->editMap().regions().canReach(CellPos{18, 16, 1}, CellPos{4, 4, 0}));
        }
        const Entity pawn = parkourPlayer(*sim, CellPos{8, 8, 0});
        entt::registry& reg = sim->things().registry();
        reg.remove<PlayerControl>(pawn);
        Position& pos = reg.get<Position>(pawn);
        pos = Position{18.5f, 16.5f, 1};
        reg.get_or_emplace<Joy>(pawn).level = 0.05f;  // they would sooner play up there
        sim->stepMany(900);
        if (stairs) {
            CHECK(sim->parkour().drops() == 0);
        } else {
            CHECK(sim->parkour().drops() == 1);
            CHECK(reg.get<Position>(pawn).level == 0);
            CHECK_FALSE(reg.any_of<Perch, Traverse>(pawn));
            CHECK_FALSE(reg.get<Health>(pawn).downed);
        }
    }
}

TEST_CASE("Parkour: two storeys is the most, and a climber out of stamina lets go and falls") {
    auto sim = parkourSim();
    // A two-storey wall: a wall, an upper floor over it, a wall on that floor.
    parkourWall(*sim, 12, 4, 16);
    sim->rooms().update();
    for (int y = 4; y <= 16; ++y) {
        CHECK(sim->upperFloors().lay(CellPos{12, y, 1}));
    }
    parkourWall(*sim, 12, 4, 16, 1);
    sim->rooms().update();
    const ParkourColumn col = sim->parkour().column(12, 10, 0);
    CHECK(col.kind == ParkourColumn::Kind::Surface);
    CHECK(col.level == 2);
    CHECK(col.z == doctest::Approx(sim->map().groundHeight(CellPos{12, 10, 0}) + 6.0f));

    SUBCASE("with a full bar it gets to the top") {
        const Entity pawn = parkourPlayer(*sim, CellPos{8, 10, 0});
        bool climbed = false;
        for (int i = 0; i < 90 && !climbed; ++i) {
            parkourRun(*sim, pawn, 1);
            climbed = parkourKind(*sim, pawn) == TraverseKind::Climb;
        }
        PARKOUR_REQUIRE(climbed);
        CHECK(sim->things().registry().get<Traverse>(pawn).loopSteps > 0);  // hand over hand above the catch
        PARKOUR_REQUIRE(parkourSettle(*sim, pawn));
        CHECK(sim->things().registry().get<Position>(pawn).level == 2);
        CHECK(sim->melee().stamina(pawn) < 20.0f);  // it took nearly the whole bar
        CHECK(sim->parkour().fallsOff() == 0);
    }
    SUBCASE("with half a bar it falls off part way") {
        const Entity pawn = parkourPlayer(*sim, CellPos{8, 10, 0});
        sim->melee().spendStamina(pawn, 50.0f);
        bool climbed = false;
        for (int i = 0; i < 90 && !climbed; ++i) {
            parkourRun(*sim, pawn, 1);
            climbed = parkourKind(*sim, pawn) == TraverseKind::Climb;
        }
        PARKOUR_REQUIRE(climbed);
        PARKOUR_REQUIRE(parkourSettle(*sim, pawn));
        CHECK(sim->parkour().fallsOff() == 1);
        CHECK(sim->things().registry().get<Position>(pawn).level == 0);
        CHECK_FALSE(sim->things().registry().all_of<Perch>(pawn));
        CHECK(sim->things().registry().get<Position>(pawn).x < 12.0f);  // back down on its own side
    }
}

TEST_CASE("Parkour: three storeys is too high, and nobody climbs out from under a roof") {
    auto sim = parkourSim();
    parkourWall(*sim, 12, 4, 16);
    sim->rooms().update();
    for (int level = 1; level <= 2; ++level) {
        for (int y = 4; y <= 16; ++y) {
            CHECK(sim->upperFloors().lay(CellPos{12, y, level}));
        }
        parkourWall(*sim, 12, 4, 16, level);
        sim->rooms().update();
    }
    const Entity pawn = parkourPlayer(*sim, CellPos{8, 10, 0});
    parkourRun(*sim, pawn, 90);
    CHECK(sim->parkour().climbs() == 0);
    CHECK(sim->things().registry().get<Position>(pawn).x < 12.0f);

    // A roofed room: pushing into its wall from inside climbs nothing.
    auto inside = parkourSim();
    for (int y = 20; y <= 26; ++y) {
        for (int x = 20; x <= 26; ++x) {
            if (x == 20 || x == 26 || y == 20 || y == 26) {
                CHECK(inside->things().spawn("Wall", CellPos{x, y, 0}) != kNoEntity);
            }
        }
    }
    inside->rooms().update();
    const Entity indoors = parkourPlayer(*inside, CellPos{23, 23, 0});
    parkourRun(*inside, indoors, 60);
    CHECK(inside->parkour().climbs() == 0);
}

TEST_CASE("Parkour: running at sandbags vaults them in stride, and so does a walker whose path crosses them") {
    auto sim = parkourSim();
    for (int y = 4; y <= 16; ++y) {
        CHECK(sim->things().spawn("Sandbags", CellPos{12, y, 0}) != kNoEntity);
    }
    const Entity pawn = parkourPlayer(*sim, CellPos{8, 10, 0});
    entt::registry& reg = sim->things().registry();
    bool vaulted = false;
    for (int i = 0; i < 90 && !vaulted; ++i) {
        parkourRun(*sim, pawn, 1);
        vaulted = parkourKind(*sim, pawn) == TraverseKind::Vault;
    }
    PARKOUR_REQUIRE(vaulted);
    const Traverse t = reg.get<Traverse>(pawn);
    CHECK(t.topZ > sim->map().heightAt(12.5f, 10.5f) + 0.8f);
    CHECK(t.x1 > 13.0f);
    PARKOUR_REQUIRE(parkourSettle(*sim, pawn));
    CHECK(reg.get<Position>(pawn).x > 13.2f);
    CHECK(reg.get<Mover>(pawn).vx > 0.1f);  // still running

    // A colonist walking over to the far side vaults on the way.
    const Entity walker = sim->things().spawn("Human", CellPos{8, 6, 0});
    std::vector<CellPos> path;
    PARKOUR_REQUIRE(sim->pathfinder().findPath(CellPos{8, 6, 0}, CellPos{17, 6, 0}, path));
    smoothPath(sim->map(), 8.5f, 6.5f, path, 0);
    reg.get<Mover>(walker).walkTo(8.5f, 6.5f, std::move(path));
    const uint64_t vaultsBefore = sim->parkour().vaults();
    bool walkerVaulted = false;
    for (int i = 0; i < 400 && reg.get<Position>(walker).x < 16.5f; ++i) {
        sim->step();
        walkerVaulted = walkerVaulted || parkourKind(*sim, walker) == TraverseKind::Vault;
    }
    CHECK(walkerVaulted);
    CHECK(sim->parkour().vaults() > vaultsBefore);
    CHECK(reg.get<Position>(walker).x > 16.0f);
}

TEST_CASE("Parkour: jumping costs stamina, and an empty bar stops the jump") {
    auto sim = parkourSim();
    const Entity pawn = parkourPlayer(*sim, CellPos{8, 10, 0});
    const float full = sim->melee().stamina(pawn);
    const uint64_t first = sim->submit(JumpCommand{pawn});
    sim->step();
    for (const Event& e : sim->events()) {
        CHECK_FALSE((e.type == EventType::CommandFailed && e.command == first));
    }
    CHECK(sim->melee().stamina(pawn) < full);
    sim->melee().spendStamina(pawn, 1000.0f);
    const uint64_t second = sim->submit(JumpCommand{pawn});
    sim->step();
    bool failed = false;
    for (const Event& e : sim->events()) {
        failed = failed || (e.type == EventType::CommandFailed && e.command == second);
    }
    CHECK(failed);
}

TEST_CASE("Parkour: a climb in the middle survives a save and a load, and both go on the same") {
    auto sim = parkourSim();
    parkourWall(*sim, 12, 4, 16);
    const Entity pawn = parkourPlayer(*sim, CellPos{8, 10, 0});
    bool climbed = false;
    for (int i = 0; i < 90 && !climbed; ++i) {
        parkourRun(*sim, pawn, 1);
        climbed = parkourKind(*sim, pawn) == TraverseKind::Climb;
    }
    PARKOUR_REQUIRE(climbed);
    sim->stepMany(10);
    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult result = loadSim(bytes, parkourDefs());
    PARKOUR_REQUIRE(result.sim != nullptr);
    std::unique_ptr<Sim> loaded = std::move(result.sim);
    CHECK(loaded->stateHash() == sim->stateHash());
    sim->stepMany(130);  // the rest of the climb: hand over hand, then over the top
    loaded->stepMany(130);
    CHECK(loaded->stateHash() == sim->stateHash());
    CHECK(loaded->things().registry().all_of<Perch>(pawn));
}

TEST_CASE("Parkour: no climbing a wall while hauling a thing or carrying someone (sneed 2026-12-09)") {
    auto sim = parkourSim();
    parkourWall(*sim, 12, 4, 16);
    const Entity pawn = parkourPlayer(*sim, CellPos{8, 10, 0});
    entt::registry& reg = sim->things().registry();
    const Entity load = sim->things().spawn("Steel", CellPos{2, 2, 0});
    PARKOUR_REQUIRE(load != kNoEntity);
    CHECK_FALSE(parkourHandsFull(reg, pawn));
    reg.emplace_or_replace<Carrying>(pawn).thing = load;
    CHECK(parkourHandsFull(reg, pawn));
    parkourRun(*sim, pawn, 90);
    CHECK(sim->parkour().climbs() == 0);
    CHECK(reg.get<Position>(pawn).x < 12.0f);
    const uint64_t id = sim->submit(ClimbCommand{pawn, 1.0f, 0.0f});
    sim->step();
    std::string why;
    for (const Event& e : sim->events()) {
        if (e.type == EventType::CommandFailed && e.command == id) {
            why = e.message;
        }
    }
    CHECK(why == "you can't climb while carrying something");
    // Hands free again: the same push climbs it.
    reg.remove<Carrying>(pawn);
    bool climbed = false;
    for (int i = 0; i < 90 && !climbed; ++i) {
        parkourRun(*sim, pawn, 1);
        climbed = parkourKind(*sim, pawn) == TraverseKind::Climb;
    }
    CHECK(climbed);
}

TEST_CASE("Parkour: a high fall lands flat, hurt, then gets up; a medium one still rolls unhurt (sneed 2026-12-09)") {
    auto sim = parkourSim();
    const Entity pawn = parkourPlayer(*sim, CellPos{10, 10, 0});
    entt::registry& reg = sim->things().registry();
    const Position at = reg.get<Position>(pawn);
    const float ground = sim->map().heightAt(at.x, at.y);
    // Dropped from 6 m (over hardFromM): no roll, a knock-down, blunt wounds on the legs and torso.
    PARKOUR_REQUIRE(sim->parkour().dropFrom(pawn, at.x, at.y, ground + 6.0f, 1.0f, 0.0f, sim->time().steps));
    bool down = false;
    for (int i = 0; i < 120 && !down; ++i) {
        sim->step();
        down = reg.all_of<KnockedDown>(pawn);
    }
    CHECK(down);
    CHECK(sim->parkour().hardLandings() == 1);
    CHECK_FALSE(reg.all_of<Traverse>(pawn));
    CHECK_FALSE(reg.get<Health>(pawn).injuries.empty());
    CHECK_FALSE(sim->health().incapacitated(pawn));
    // Down a while (two seconds), then up again on its own.
    sim->stepMany(40);
    CHECK(reg.all_of<KnockedDown>(pawn));
    bool up = false;
    for (int i = 0; i < 600 && !up; ++i) {
        sim->step();
        up = !reg.all_of<KnockedDown>(pawn);
    }
    CHECK(up);
}

TEST_CASE("Parkour: a climb begun in the first step after loading is the same as in the game that went on") {
    auto sim = parkourSim();
    parkourWall(*sim, 12, 4, 16);
    const Entity pawn = parkourPlayer(*sim, CellPos{11, 10, 0});
    sim->things().registry().get<Position>(pawn).x = 11.6f;
    sim->stepMany(200);
    SaveLoadResult loaded = loadSim(saveSim(*sim), parkourDefs());
    INFO(loaded.error);
    PARKOUR_REQUIRE(loaded.sim != nullptr);
    for (Sim* s : {sim.get(), loaded.sim.get()}) {
        s->submit(ClimbCommand{pawn, 1.0f, 0.0f});
        s->step();
        PARKOUR_REQUIRE(s->things().registry().all_of<Traverse>(pawn));
        CHECK(s->things().registry().get<Traverse>(pawn).started >= 200);
    }
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    CHECK(loaded.sim->things().registry().get<Traverse>(pawn).started == sim->things().registry().get<Traverse>(pawn).started);
}

TEST_CASE("Parkour: every landing from a fall: light, crouched, rolled on at a run, flat from high (sneed 2026-12-14)") {
    struct Case {
        float height;
        float mps;
        LandingKind want;
    };
    const Case cases[] = {
        {1.0f, 0.0f, LandingKind::Light},
        {3.0f, 0.0f, LandingKind::Crouch},
        {3.0f, 4.0f, LandingKind::Roll},
        {3.0f, 6.5f, LandingKind::Roll},
    };
    for (const Case& c : cases) {
        auto sim = parkourSim();
        const Entity pawn = parkourPlayer(*sim, CellPos{10, 10, 0});
        entt::registry& reg = sim->things().registry();
        const Position at = reg.get<Position>(pawn);
        const float ground = sim->map().heightAt(at.x, at.y);
        PARKOUR_REQUIRE(sim->parkour().runOffFrom(pawn, at.x, at.y, ground + c.height, 1.0f, 0.0f, c.mps, sim->time().steps));
        PARKOUR_REQUIRE(reg.all_of<Traverse>(pawn));
        CHECK(reg.get<Traverse>(pawn).landing == c.want);
        // Down and done within a few seconds, unhurt.
        for (int i = 0; i < 300 && reg.all_of<Traverse>(pawn); ++i) {
            sim->step();
        }
        CHECK_FALSE(reg.all_of<Traverse>(pawn));
        CHECK(reg.get<Health>(pawn).injuries.empty());
    }
}
