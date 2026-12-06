// The autodoor, the flood light and the vitals monitor (docs/design/autodoor-lights-monitor.md).
#include "ColonySim/Defs.h"
#include "ColonySim/Doors.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Lights.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Power.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> moreDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A flat 64 m map in daylight, with a solar generator (4 x 4, 1700 W) at `solarAt` when `withPower`.
std::unique_ptr<Sim> moreSim(bool withPower, CellPos solarAt) {
    SimSettings s;
    s.seed = 5;
    s.mapSize = 64;
    s.wildAnimals = 0;
    s.flatMap = true;
    s.checkpointEvery = 0;
    auto owned = std::make_unique<Sim>(s, moreDefs());
    Sim& sim = *owned;
    for (int y = 0; y < sim.map().height(); ++y) {
        for (int x = 0; x < sim.map().width(); ++x) {
            sim.plants().remove(CellPos{x, y, 0});
        }
    }
    sim.setOutdoorOverride(20.0f);
    sim.power().setSun([](const GameTime&) { return 1.0; });
    if (withPower) {
        sim.things().spawn("SolarGenerator", solarAt);
    }
    return owned;
}

// Steps a pawn takes to walk from (20,20) to (20,28) through a wall along y = 24 with `doorDef` in it at x = 20 and a
// powered neighbour (the solar generator at 21..24 x 24..27 when `withPower`, else walls).
int moreDoorWalk(const char* doorDef, bool withPower) {
    auto owned = moreSim(withPower, CellPos{21, 24, 0});
    Sim& sim = *owned;
    for (int x = 10; x <= 30; ++x) {
        if (x != 20 && (!withPower || x < 21 || x > 24)) {
            sim.things().spawn("Wall", CellPos{x, 24, 0});
        }
    }
    sim.things().spawn(doorDef, CellPos{20, 24, 0});
    if (withPower) {
        sim.things().spawn("PowerConduit", CellPos{20, 25, 0});  // joins the generator's side to the door
    }
    sim.step();
    const Entity pawn = sim.things().spawn("Human", CellPos{20, 20, 0});
    std::vector<CellPos> path;
    if (!sim.pathfinder().findPath(CellPos{20, 20, 0}, CellPos{20, 28, 0}, path)) {
        return -1;
    }
    const Position start = sim.things().registry().get<Position>(pawn);
    sim.things().registry().get<Mover>(pawn).walkTo(start.x, start.y, path);
    for (int i = 0; i < 600; ++i) {
        if (sim.things().registry().get<Mover>(pawn).arrived()) {
            return i;
        }
        sim.step();
    }
    return -1;
}

}  // namespace

TEST_CASE("Autodoor: powered it opens four times faster than a door, unpowered it is a plain door") {
    const int plain = moreDoorWalk("Door", false);
    const int powered = moreDoorWalk("Autodoor", true);
    const int dark = moreDoorWalk("Autodoor", false);
    CHECK(plain > 0);
    CHECK(powered > 0);
    CHECK(dark > 0);
    if (plain <= 0 || powered <= 0 || dark <= 0) {
        return;
    }
    const int openSteps = DoorNumbers::read(*moreDefs()).openSteps;
    CHECK(plain - powered >= openSteps * 3 / 4 - 4);
    CHECK(dark >= plain - 2);
    CHECK(dark <= plain + 2);
}

TEST_CASE("Flood light: a powered one lights 14 m away, a dark one lights nothing") {
    for (const bool powered : {true, false}) {
        auto owned = moreSim(powered, CellPos{30, 30, 0});
        Sim& sim = *owned;
        const Entity light = sim.things().spawn("FloodLight", CellPos{29, 31, 0});
        sim.things().spawn("PowerConduit", CellPos{29, 30, 0});  // beside the generator and the lamp
        sim.stepMany(3);
        CHECK(sim.power().running(light) == powered);
        // Beyond a standing lamp's 10 m, within the flood light's 17.45.
        CHECK((sim.lights().lampLightAt(CellPos{29, 17, 0}) > 0.0f) == powered);
    }
    const Def& def = moreDefs()->get(moreDefs()->idOf("Things", "FloodLight"));
    CHECK(def.number("glower.radius") == doctest::Approx(17.45));
}

TEST_CASE("Vitals monitor: it counts only powered and beside the bed") {
    struct Case {
        CellPos monitor;
        bool power;
        bool expect;
    };
    // The bed covers (20,20) and (20,21); the solar generator (22..25 x 17..20) is joined to the monitor by a conduit.
    // A monitor at (21,19) is a diagonal neighbour of the bed; one at (25,25) is far from it.
    const Case cases[] = {{CellPos{21, 19, 0}, true, true}, {CellPos{21, 19, 0}, false, false}, {CellPos{25, 25, 0}, true, false}};
    for (const Case& c : cases) {
        auto owned = moreSim(c.power, CellPos{22, 17, 0});
        Sim& sim = *owned;
        const Entity bed = sim.things().spawn("HospitalBed", CellPos{20, 20, 0});
        sim.things().spawn("VitalsMonitor", c.monitor);
        sim.things().spawn("PowerConduit", CellPos{21, 18, 0});  // beside the generator and the monitor at (21,19)
        sim.stepMany(3);
        CHECK(sim.jobs().bedMonitored(bed) == c.expect);
    }
}

// The powered autodoor opens ahead (sneed 2026-12-06): for a friend walking at it, it is open before the pawn reaches
// it, so the pawn never stops; a raider still waits at its edge. Once nobody needs it, it slides shut slowly, and a pawn
// coming meanwhile opens it again from where it is.
namespace {

struct MoreAheadRun {
    bool waited = false;       // the pawn stood still before the door with its walk not done
    float openAtEdge = -1.0f;  // how far open the door was when the pawn was a metre off
    Entity door = kNoEntity;
};

MoreAheadRun moreAheadWalk(bool raider, std::unique_ptr<Sim>* keep = nullptr) {
    MoreAheadRun run;
    // A wall with the door its only way through; the solar generator stands south of it, joined by conduit.
    auto owned = moreSim(true, CellPos{30, 31, 0});
    Sim& sim = *owned;
    for (int x = 4; x <= 40; ++x) {
        if (x != 20) {
            sim.things().spawn("Wall", CellPos{x, 24, 0});
        }
    }
    run.door = sim.things().spawn("Autodoor", CellPos{20, 24, 0});
    for (int x = 20; x <= 30; ++x) {
        sim.things().spawn("PowerConduit", CellPos{x, 25, 0});
    }
    for (int y = 26; y <= 30; ++y) {
        sim.things().spawn("PowerConduit", CellPos{30, y, 0});  // up to the generator's corner at (30,31)
    }
    sim.step();
    const Entity pawn = sim.things().spawn("Human", CellPos{20, 20, 0});
    if (raider) {
        sim.things().registry().emplace_or_replace<Faction>(pawn, Faction{7});
    }
    std::vector<CellPos> path;
    if (!sim.pathfinder().findPath(CellPos{20, 20, 0}, CellPos{20, 28, 0}, path)) {
        return run;
    }
    const Position start = sim.things().registry().get<Position>(pawn);
    sim.things().registry().get<Mover>(pawn).walkTo(start.x, start.y, path);
    Snapshot snap;
    for (int i = 0; i < 600 && !sim.things().registry().get<Mover>(pawn).arrived(); ++i) {
        sim.step();
        const Position& at = sim.things().registry().get<Position>(pawn);
        const Mover& mover = sim.things().registry().get<Mover>(pawn);
        if (at.y < 24.0f && at.y > 21.0f && i > 5 && mover.vx * mover.vx + mover.vy * mover.vy < 1.0e-8f) {
            run.waited = true;
        }
        if (run.openAtEdge < 0.0f && at.y >= 23.0f - 0.3f) {
            sim.writeSnapshot(snap);
            run.openAtEdge = snap.find(run.door)->doorOpen;
        }
    }
    if (keep != nullptr) {
        *keep = std::move(owned);
    }
    return run;
}

}  // namespace

TEST_CASE("Autodoor: powered, it opens ahead of a friend walking at it, not of a raider") {
    const MoreAheadRun friendRun = moreAheadWalk(false);
    CHECK(friendRun.openAtEdge == doctest::Approx(1.0f));
    CHECK_FALSE(friendRun.waited);
    const MoreAheadRun raiderRun = moreAheadWalk(true);
    CHECK(raiderRun.openAtEdge < 0.5f);
    CHECK(raiderRun.waited);
}

TEST_CASE("Autodoor: it slides shut slowly, and opens again from where it is for someone coming") {
    std::unique_ptr<Sim> owned;
    const MoreAheadRun run = moreAheadWalk(false, &owned);
    CHECK(owned != nullptr);
    if (!(owned != nullptr)) {
        return;
    }
    Sim& sim = *owned;
    const DoorNumbers n = DoorNumbers::read(sim.defs());
    for (int i = 0; i < n.closeDelaySteps + 3 && sim.things().registry().get<Door>(run.door).open; ++i) {
        sim.step();
    }
    Door door = sim.things().registry().get<Door>(run.door);
    CHECK_FALSE(door.open);
    sim.stepMany(n.autoCloseSteps / 2);
    door = sim.things().registry().get<Door>(run.door);
    const int half = door.progress;
    CHECK(half > 0);
    CHECK(half < n.openSteps * Door::kUnits);
    // Someone walks back through: the door opens on from half way (faster than from shut).
    const Entity pawn = sim.things().spawn("Human", CellPos{20, 21, 0});
    std::vector<CellPos> path;
    CHECK(sim.pathfinder().findPath(CellPos{20, 21, 0}, CellPos{20, 28, 0}, path));
    if (!(sim.pathfinder().findPath(CellPos{20, 21, 0}, CellPos{20, 28, 0}, path))) {
        return;
    }
    const Position start = sim.things().registry().get<Position>(pawn);
    sim.things().registry().get<Mover>(pawn).walkTo(start.x, start.y, path);
    sim.step();
    CHECK(sim.things().registry().get<Door>(run.door).progress > half);
}
