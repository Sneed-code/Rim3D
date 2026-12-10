// Ceilings and pitched roofs (sneed 2026-12-07, docs/design/pitched-roofs.md): ceilings go on walls and reach 6 cells
// in a square, stairs poke a hole, slanted roofs on ceilings (one roof from touching tiles, its slope from its size),
// collapse at 51% of the ceiling gone, gaps planned again, shells bursting on the roof, saves; and the jump key at a
// wall climbing it.

#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Map.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/UpperFloors.h"

#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define PROOF_REQUIRE(...)                                   \
    do {                                                     \
        const bool proofOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(proofOk, #__VA_ARGS__);                \
        if (!proofOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> proofDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> proofSim() {
    return std::make_unique<Sim>(SimSettings{11, 48, 0, 0, true}, proofDefs());
}

// A walled 7 x 5 house (walls round 10..16 by 10..14) with a ceiling over all of it on level 1.
void proofHouse(Sim& sim) {
    for (int y = 10; y <= 14; ++y) {
        for (int x = 10; x <= 16; ++x) {
            if (x == 10 || x == 16 || y == 10 || y == 14) {
                CHECK(sim.things().spawn("Wall", CellPos{x, y, 0}) != kNoEntity);
            }
        }
    }
    sim.rooms().update();
    for (int y = 10; y <= 14; ++y) {
        for (int x = 10; x <= 16; ++x) {
            CHECK(sim.upperFloors().lay(CellPos{x, y, 1}));
        }
    }
}

int proofPlanRoof(Sim& sim, const char* def, int x0, int y0, int x1, int y1, Rot4 rot = Rot4::North) {
    int placed = 0;
    std::string error;
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const DefId d = sim.defs().idOf("Things", def);
            const DefId wood = sim.defs().idOf("Things", "WoodLog");
            if (sim.construction().placeBlueprint(d, wood, CellPos{x, y, 1}, rot, error) != kNoEntity) {
                ++placed;
            }
        }
    }
    return placed;
}

void proofBuildAll(Sim& sim, int x0, int y0, int x1, int y1, int level) {
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const Entity site = sim.construction().siteAt(CellPos{x, y, level});
            if (site != kNoEntity) {
                sim.construction().complete(site);
            }
        }
    }
}

}  // namespace

TEST_CASE("Ceilings: held up 6 cells from a wall in a square, never further") {
    auto sim = proofSim();
    CHECK(sim->things().spawn("Wall", CellPos{20, 20, 0}) != kNoEntity);
    sim->rooms().update();
    CHECK(sim->upperFloors().whyNotLay(CellPos{26, 26, 1}).empty());   // the square's corner (8.5 m away)
    CHECK(sim->upperFloors().whyNotLay(CellPos{14, 20, 1}).empty());
    CHECK_FALSE(sim->upperFloors().whyNotLay(CellPos{27, 20, 1}).empty());  // 7 cells off
    CHECK_FALSE(sim->upperFloors().whyNotLay(CellPos{20, 20, 0}).empty());  // never on the ground level
}

TEST_CASE("Ceilings: can't be planned without walls in reach, but can with walls planned") {
    auto sim = proofSim();
    const DefId ceiling = sim->defs().idOf("Things", "UpperFloor");
    const DefId wall = sim->defs().idOf("Things", "Wall");
    const DefId wood = sim->defs().idOf("Things", "WoodLog");
    std::string error;
    CHECK(sim->construction().placeBlueprint(ceiling, wood, CellPos{30, 30, 1}, Rot4::North, error) == kNoEntity);
    CHECK(error.find("nothing holds it up") != std::string::npos);
    PROOF_REQUIRE(sim->construction().placeBlueprint(wall, wood, CellPos{30, 26, 0}, Rot4::North, error) != kNoEntity);
    // Over open ground beside it: refused (sneed 2026-12-10: ceilings only on top of walls); on the planned wall it goes.
    CHECK(sim->construction().placeBlueprint(ceiling, wood, CellPos{30, 27, 1}, Rot4::North, error) == kNoEntity);
    CHECK(error.find("on top of walls") != std::string::npos);
    CHECK(sim->construction().placeBlueprint(ceiling, wood, CellPos{30, 26, 1}, Rot4::North, error) != kNoEntity);
    CHECK(sim->construction().waitingForSupport(sim->construction().siteAt(CellPos{30, 26, 1})));  // built once the wall is
}

TEST_CASE("Ceilings: stairs poke a hole, and the stairwell doesn't open the room above") {
    auto sim = proofSim();
    proofHouse(*sim);
    // Stairs inside, climbing east from (11, 12) on the ground to (15, 12) one level up.
    const DefId stairs = sim->defs().idOf("Things", "Stairs");
    const DefId wood = sim->defs().idOf("Things", "WoodLog");
    std::string error;
    const Entity site = sim->construction().placeBlueprint(stairs, wood, CellPos{12, 12, 0}, Rot4::East, error);
    PROOF_REQUIRE(site != kNoEntity);
    PROOF_REQUIRE(sim->construction().complete(site) != kNoEntity);
    int holes = 0;
    for (int y = 10; y <= 14; ++y) {
        for (int x = 10; x <= 16; ++x) {
            if (!sim->map().upperFloor(CellPos{x, y, 1})) {
                ++holes;
                CHECK(sim->map().stairwell(CellPos{x, y, 1}));
                CHECK_FALSE(sim->upperFloors().whyNotLay(CellPos{x, y, 1}).empty());
            }
        }
    }
    CHECK(holes == 3);
}

TEST_CASE("Pitched roofs: only on a ceiling; touching tiles make one roof whose ridge runs along the longer side") {
    auto sim = proofSim();
    proofHouse(*sim);
    std::string error;
    const DefId gable = sim->defs().idOf("Things", "RoofGable");
    const DefId wood = sim->defs().idOf("Things", "WoodLog");
    CHECK(sim->construction().placeBlueprint(gable, wood, CellPos{30, 30, 0}, Rot4::North, error) == kNoEntity);
    CHECK(sim->construction().placeBlueprint(gable, wood, CellPos{30, 30, 1}, Rot4::North, error) == kNoEntity);
    CHECK(error.find("ceiling") != std::string::npos);
    CHECK(proofPlanRoof(*sim, "RoofGable", 10, 10, 16, 14) == 35);
    const PitchedRoofs& roofs = sim->pitchedRoofs();
    PROOF_REQUIRE(roofs.roofs().size() == 1);
    CHECK(roofs.roofs()[0].rect.sizeX == 7);
    CHECK(roofs.roofs()[0].rect.sizeY == 5);
    // 5 wide across y: slopes along y up to a ridge in the middle row (an odd width: the ridge runs through it).
    const PitchedRoofShape eave = roofs.shapeAt(CellPos{12, 10, 1});
    const PitchedRoofShape ridge = roofs.shapeAt(CellPos{12, 12, 1});
    CHECK_FALSE(eave.slopeAlongX);
    CHECK(eave.h0 == doctest::Approx(0.0f));
    CHECK(eave.h1 > eave.h0);
    CHECK(ridge.peak);
    CHECK(ridge.rise == doctest::Approx(2.5f * std::tan(35.0f * 3.14159265f / 180.0f)).epsilon(0.01));
    CHECK(roofs.shapeAt(CellPos{10, 12, 1}).gableLow);
    CHECK(roofs.shapeAt(CellPos{16, 12, 1}).gableHigh);
    // A wider house gets a flatter roof: never over 3 m.
    CHECK(ridge.rise <= roofs.numbers().maxRiseM);
}

TEST_CASE("Pitched roofs: shells burst on the roof; half the ceiling gone brings it all down") {
    auto sim = proofSim();
    proofHouse(*sim);
    PROOF_REQUIRE(proofPlanRoof(*sim, "RoofGable", 10, 10, 16, 14) == 35);
    proofBuildAll(*sim, 10, 10, 16, 14, 1);
    int level = -1;
    float z = 0.0f;
    CHECK(sim->pitchedRoofs().coverAt(13.5f, 12.5f, 0, level, z));
    CHECK(level == 1);
    CHECK(z > sim->map().heightAt(13.5f, 12.5f, 1) + 1.0f);
    CHECK_FALSE(sim->pitchedRoofs().coverAt(30.5f, 30.5f, 0, level, z));
    // 18 of 35 ceiling cells gone (51%): the roof falls.
    int gone = 0;
    for (int y = 10; y <= 14 && gone < 18; ++y) {
        for (int x = 10; x <= 16 && gone < 18; ++x) {
            const Entity tile = sim->map().buildingAt(CellPos{x, y, 1});
            if (tile != kNoEntity) {
                sim->things().destroy(tile);
            }
            sim->upperFloors().remove(CellPos{x, y, 1});
            ++gone;
        }
    }
    for (int i = 0; i < 40; ++i) {
        sim->step();
    }
    CHECK(sim->pitchedRoofs().roofs().empty());
    CHECK(sim->pitchedRoofs().collapses() == 1);
    CHECK(sim->map().buildingAt(CellPos{16, 14, 1}) == kNoEntity);
}

TEST_CASE("Pitched roofs: a blown-out tile and the ceiling under it are planned again while repair is on") {
    auto sim = proofSim();
    proofHouse(*sim);
    PROOF_REQUIRE(proofPlanRoof(*sim, "RoofGable", 10, 10, 16, 14) == 35);
    proofBuildAll(*sim, 10, 10, 16, 14, 1);
    const Entity tile = sim->map().buildingAt(CellPos{13, 12, 1});
    PROOF_REQUIRE(tile != kNoEntity);
    sim->things().destroy(tile);
    for (int i = 0; i < 20; ++i) {
        sim->step();
    }
    const Entity plan = sim->construction().siteAt(CellPos{13, 12, 1});
    PROOF_REQUIRE(plan != kNoEntity);
    CHECK(sim->things().registry().get<Thing>(plan).def == sim->defs().idOf("Things", "RoofGable"));
    // Cancelled by the player: the cell leaves the roof and stays open.
    std::string error;
    CHECK(sim->construction().cancel(plan, error));
    for (int i = 0; i < 20; ++i) {
        sim->step();
    }
    CHECK(sim->construction().siteAt(CellPos{13, 12, 1}) == kNoEntity);
    CHECK_FALSE(sim->pitchedRoofs().roofs()[0].wants(CellPos{13, 12, 1}));
}

TEST_CASE("Pitched roofs: a lean-to rises the way it faces, and roofs come back from a save") {
    auto sim = proofSim();
    proofHouse(*sim);
    PROOF_REQUIRE(proofPlanRoof(*sim, "RoofShed", 10, 10, 16, 14, Rot4::North) == 35);
    const PitchedRoofShape low = sim->pitchedRoofs().shapeAt(CellPos{12, 10, 1});
    const PitchedRoofShape high = sim->pitchedRoofs().shapeAt(CellPos{12, 14, 1});
    CHECK(low.h0 == doctest::Approx(0.0f));
    CHECK(high.h1 > high.h0);
    CHECK(high.h1 == doctest::Approx(high.rise));
    proofBuildAll(*sim, 10, 10, 16, 14, 1);
    sim->step();
    const uint64_t hash = sim->stateHash();
    SaveLoadResult loaded = loadSim(saveSim(*sim), proofDefs());
    PROOF_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->pitchedRoofs().roofs().size() == 1);
    CHECK(loaded.sim->pitchedRoofs().roofs()[0].wanted() == 35);
    CHECK(loaded.sim->stateHash() == hash);
}

TEST_CASE("Climbing: the jump key facing a wall climbs it (a wall with a ceiling by its wall link, a bare one by parkour)") {
    auto sim = proofSim();
    proofHouse(*sim);
    for (int x = 25; x <= 29; ++x) {
        CHECK(sim->things().spawn("Wall", CellPos{x, 30, 0}) != kNoEntity);
    }
    sim->rooms().update();
    const Entity pawn = sim->things().spawn("Human", CellPos{13, 8, 0});
    PROOF_REQUIRE(pawn != kNoEntity);
    sim->things().registry().emplace<Colonist>(pawn);
    sim->jobs().addWorker(pawn);
    sim->submit(ControlPawnCommand{pawn});
    sim->step();
    Position& pos = sim->things().registry().get<Position>(pawn);
    // Against the house's south wall (a ceiling on it): climbed up its wall link.
    pos.x = 13.5f;
    pos.y = 9.6f;
    CHECK(sim->parkour().canClimbAhead(pawn, 0.0f, 1.0f));
    CHECK_FALSE(sim->parkour().canClimbAhead(pawn, 0.0f, -1.0f));  // facing away: nothing to climb
    sim->submit(ClimbCommand{pawn, 0.0f, 1.0f});
    sim->step();
    const Mover& mover = sim->things().registry().get<Mover>(pawn);
    CHECK((sim->parkour().busy(pawn) || mover.climbing(0)));
}

TEST_CASE("Climbing: the jump key at a bare wall climbs onto its top") {
    auto sim = proofSim();
    for (int x = 25; x <= 29; ++x) {
        CHECK(sim->things().spawn("Wall", CellPos{x, 30, 0}) != kNoEntity);
    }
    sim->rooms().update();
    const Entity pawn = sim->things().spawn("Human", CellPos{27, 29, 0});
    PROOF_REQUIRE(pawn != kNoEntity);
    sim->things().registry().emplace<Colonist>(pawn);
    sim->jobs().addWorker(pawn);
    sim->submit(ControlPawnCommand{pawn});
    sim->step();
    Position& pos = sim->things().registry().get<Position>(pawn);
    pos.x = 27.5f;
    pos.y = 29.6f;
    PROOF_REQUIRE(sim->parkour().canClimbAhead(pawn, 0.1f, 1.0f));
    sim->submit(ClimbCommand{pawn, 0.1f, 1.0f});
    sim->step();
    CHECK(sim->parkour().busy(pawn));
}

// sneed 2026-12-09: "I can't build ceilings, I can't see roofs, I can't walk up stairs, the climb goes into the wall".

TEST_CASE("Pitched roofs: dragged straight onto bare walls, the ceiling is planned first and the tiles once it is built") {
    auto sim = proofSim();
    for (int y = 10; y <= 14; ++y) {
        for (int x = 10; x <= 16; ++x) {
            if (x == 10 || x == 16 || y == 10 || y == 14) {
                CHECK(sim->things().spawn("Wall", CellPos{x, y, 0}) != kNoEntity);
            }
        }
    }
    sim->rooms().update();
    const DefId ceiling = sim->defs().idOf("Things", "UpperFloor");
    const DefId gable = sim->defs().idOf("Things", "RoofGable");
    const DefId wood = sim->defs().idOf("Things", "WoodLog");
    CHECK(sim->construction().whyNotBlueprint(gable, wood, CellPos{12, 12, 1}, Rot4::North).empty());
    CHECK(proofPlanRoof(*sim, "RoofGable", 10, 10, 16, 14) == 35);
    for (int y = 10; y <= 14; ++y) {
        for (int x = 10; x <= 16; ++x) {
            const Entity site = sim->construction().siteAt(CellPos{x, y, 1});
            PROOF_REQUIRE(site != kNoEntity);
            CHECK(sim->things().registry().get<Thing>(site).def == ceiling);  // the ceilings come first
        }
    }
    PROOF_REQUIRE(sim->pitchedRoofs().roofs().size() == 1);
    sim->pitchedRoofs().step(0);
    CHECK(sim->pitchedRoofs().roofs().size() == 1);  // planned ceilings aren't missing ones: nothing falls
    proofBuildAll(*sim, 10, 10, 16, 14, 1);
    sim->pitchedRoofs().step(0);
    int tiles = 0;
    for (int y = 10; y <= 14; ++y) {
        for (int x = 10; x <= 16; ++x) {
            const Entity site = sim->construction().siteAt(CellPos{x, y, 1});
            tiles += site != kNoEntity && sim->things().registry().get<Thing>(site).def == gable ? 1 : 0;
        }
    }
    CHECK(tiles == 35);
    // Far from any wall: still refused, with the ceiling's reason.
    std::string error;
    CHECK(sim->construction().placeBlueprint(gable, wood, CellPos{40, 40, 1}, Rot4::North, error) == kNoEntity);
    CHECK(error.find("ceiling") != std::string::npos);
}

TEST_CASE("Pitched roofs: a roof over planned ceilings whose plans are cancelled is dropped, not collapsed") {
    auto sim = proofSim();
    // A closed ring round 10..14 by 11..12 (ceilings go only over walls or closed rooms, sneed 2026-12-10).
    for (int y = 10; y <= 13; ++y) {
        for (int x = 9; x <= 15; ++x) {
            if (x == 9 || x == 15 || y == 10 || y == 13) {
                CHECK(sim->things().spawn("Wall", CellPos{x, y, 0}) != kNoEntity);
            }
        }
    }
    sim->rooms().update();
    CHECK(proofPlanRoof(*sim, "RoofGable", 10, 11, 14, 12) == 10);
    std::string error;
    for (int y = 11; y <= 12; ++y) {
        for (int x = 10; x <= 14; ++x) {
            CHECK(sim->construction().cancel(sim->construction().siteAt(CellPos{x, y, 1}), error));
        }
    }
    const uint64_t before = sim->pitchedRoofs().collapses();
    sim->pitchedRoofs().step(0);
    CHECK(sim->pitchedRoofs().roofs().empty());
    CHECK(sim->pitchedRoofs().collapses() == before);
}

TEST_CASE("Stairs plan the ceiling they lead onto, and the player is told when stairs lead to open air") {
    auto sim = proofSim();
    for (int y = 10; y <= 14; ++y) {
        for (int x = 10; x <= 16; ++x) {
            if (x == 10 || x == 16 || y == 10 || y == 14) {
                CHECK(sim->things().spawn("Wall", CellPos{x, y, 0}) != kNoEntity);
            }
        }
    }
    sim->rooms().update();
    const DefId stairs = sim->defs().idOf("Things", "Stairs");
    const DefId ceiling = sim->defs().idOf("Things", "UpperFloor");
    const DefId wood = sim->defs().idOf("Things", "WoodLog");
    std::string error;
    // Climbing east from (11, 12) on the ground to (15, 12) one level up.
    const Entity site = sim->construction().placeBlueprint(stairs, wood, CellPos{12, 12, 0}, Rot4::East, error);
    PROOF_REQUIRE(site != kNoEntity);
    const Entity landing = sim->construction().siteAt(CellPos{15, 12, 1});
    PROOF_REQUIRE(landing != kNoEntity);
    CHECK(sim->things().registry().get<Thing>(landing).def == ceiling);

    // Built stairs with no floor at the top: the climb is refused with the reason.
    std::string ignored;
    CHECK(sim->construction().cancel(landing, ignored));
    PROOF_REQUIRE(sim->construction().complete(site) != kNoEntity);
    const Entity pawn = sim->things().spawn("Human", CellPos{11, 12, 0});
    PROOF_REQUIRE(pawn != kNoEntity);
    sim->things().registry().emplace<Colonist>(pawn);
    sim->jobs().addWorker(pawn);
    sim->submit(ControlPawnCommand{pawn});
    sim->step();
    Position& pos = sim->things().registry().get<Position>(pawn);
    pos.x = 11.5f;
    pos.y = 12.5f;
    pos.level = 0;
    const uint64_t id = sim->submit(ClimbCommand{pawn, 1.0f, 0.0f});
    sim->step();
    std::string why;
    for (const Event& e : sim->events()) {
        if (e.type == EventType::CommandFailed && e.command == id) {
            why = e.message;
        }
    }
    CHECK(why.find("ceiling") != std::string::npos);
}

TEST_CASE("Climbing: a one-storey wall is climbed hand over hand from a standing reach, then over the top") {
    auto sim = proofSim();
    for (int x = 25; x <= 29; ++x) {
        CHECK(sim->things().spawn("Wall", CellPos{x, 30, 0}) != kNoEntity);
    }
    sim->rooms().update();
    const Entity pawn = sim->things().spawn("Human", CellPos{27, 29, 0});
    PROOF_REQUIRE(pawn != kNoEntity);
    sim->things().registry().emplace<Colonist>(pawn);
    sim->jobs().addWorker(pawn);
    sim->submit(ControlPawnCommand{pawn});
    sim->step();
    Position& pos = sim->things().registry().get<Position>(pawn);
    pos.x = 27.5f;
    pos.y = 29.6f;
    sim->submit(ClimbCommand{pawn, 0.0f, 1.0f});
    sim->step();
    const Traverse* t = sim->things().registry().try_get<Traverse>(pawn);
    PROOF_REQUIRE(t != nullptr);
    CHECK(t->kind == TraverseKind::Climb);
    CHECK(t->loopSteps > 0);  // hand over hand, not a stretched ledge clip
    const ParkourRules& rules = sim->parkour().rules();
    // The loop climbs what a standing reach doesn't: about one cycle of the hand-over-hand clip for a 3 m wall.
    float cx = 0.0f, cy = 0.0f, cz = 0.0f, px = 0.0f, py = 0.0f, pz = 0.0f;
    traversePoint(*t, t->catchSteps, cx, cy, cz);
    traversePoint(*t, t->catchSteps + t->loopSteps, px, py, pz);
    CHECK(pz - cz > 0.5f);
    CHECK(pz - cz <= rules.climbCycleM + 0.01f);
    // The body never goes nearer the face than faceGapM while it climbs (the wall's face is y = 30).
    for (int step = 0; step < t->catchSteps + t->loopSteps; ++step) {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        traversePoint(*t, step, x, y, z);
        CHECK(30.0f - y >= rules.faceGapM - 0.02f);
    }
}
