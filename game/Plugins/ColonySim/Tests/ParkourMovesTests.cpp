// More moves (sneed 2026-11-29, docs/design/parkour.md "More moves"): wall runs, running up a wall, slides that stop at
// whatever is in the way, skids, hanging from an edge (shimmy, pull up, climb down, let go) and taking cover
// (docs/design/take-cover.md).

#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/TakeCover.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define MOVES_REQUIRE(...)                                   \
    do {                                                     \
        const bool movesOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                  \
        CHECK(movesOk);                                      \
        if (!movesOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> movesDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A small flat map with no tree trunks in the way (trees would stop slides and cover moves on their own).
std::unique_ptr<Sim> movesSim() {
    auto sim = std::make_unique<Sim>(SimSettings{11, 48, 0, 0, true}, movesDefs());
    for (int y = 0; y < 48; ++y) {
        for (int x = 0; x < 48; ++x) {
            sim->editMap().setTrunk(CellPos{x, y, 0}, 0.0f);
        }
    }
    return sim;
}

Entity movesPlayer(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.things().registry().emplace<Colonist>(pawn);
    sim.jobs().addWorker(pawn);
    sim.submit(ControlPawnCommand{pawn});
    sim.step();
    return pawn;
}

void movesWallX(Sim& sim, int x, int y0, int y1) {
    for (int y = y0; y <= y1; ++y) {
        CHECK(sim.things().spawn("Wall", CellPos{x, y, 0}) != kNoEntity);
    }
}

// The body's height as drawn.
float movesZ(Sim& sim, Entity pawn) {
    Snapshot snap;
    sim.writeSnapshot(snap);
    for (const ThingView& v : snap.things) {
        if (v.id == pawn) {
            return v.z;
        }
    }
    return 0.0f;
}

// One step of the player's move by (dirX, dirY) at `mps` metres a real second.
void movesStep(Sim& sim, Entity pawn, float dirX, float dirY, float mps) {
    const Position& pos = sim.things().registry().get<Position>(pawn);
    sim.submit(DirectMoveCommand{pawn, pos.x + dirX * mps / 30.0f, pos.y + dirY * mps / 30.0f});
    sim.step();
}

TraverseKind movesKind(Sim& sim, Entity pawn) {
    const Traverse* t = sim.things().registry().try_get<Traverse>(pawn);
    return t != nullptr ? t->kind : TraverseKind::None;
}

// Runs (dirX, dirY) at `mps` until a move of `kind` starts; false after `limit` steps.
bool movesRunUntil(Sim& sim, Entity pawn, TraverseKind kind, float dirX, float dirY, float mps, int limit = 120) {
    for (int i = 0; i < limit; ++i) {
        movesStep(sim, pawn, dirX, dirY, mps);
        if (movesKind(sim, pawn) == kind) {
            return true;
        }
    }
    return false;
}

bool movesSettle(Sim& sim, Entity pawn, int limit = 400) {
    for (int i = 0; i < limit; ++i) {
        if (!sim.things().registry().all_of<Traverse>(pawn)) {
            return true;
        }
        sim.step();
    }
    return false;
}

// Climbs the player onto a wall at x = 12 from the west; true when perched on top.
bool movesClimbOnto(Sim& sim, Entity pawn) {
    if (!movesRunUntil(sim, pawn, TraverseKind::Climb, 1.0f, 0.0f, 4.5f, 120)) {
        return false;
    }
    return movesSettle(sim, pawn) && sim.things().registry().all_of<Perch>(pawn);
}

}  // namespace

TEST_CASE("Parkour moves: sprinting at a tall wall at a glance runs along it and kicks off") {
    auto sim = movesSim();
    movesWallX(*sim, 12, 2, 30);
    const Entity pawn = movesPlayer(*sim, CellPos{10, 6, 0});
    entt::registry& reg = sim->things().registry();
    const float dx = 0.6f;
    const float dy = 0.8f;  // about 53 degrees off the wall's face: a glance, not straight at it
    MOVES_REQUIRE(movesRunUntil(*sim, pawn, TraverseKind::WallRun, dx, dy, 6.8f, 90));
    const float startY = reg.get<Position>(pawn).y;
    float highest = 0.0f;
    const float ground = sim->map().groundHeight(CellPos{11, 8, 0});
    for (int i = 0; i < 200 && reg.all_of<Traverse>(pawn); ++i) {
        highest = std::max(highest, movesZ(*sim, pawn) - ground);
        sim->step();
    }
    CHECK(highest > 0.5f);                                // up the face
    CHECK(reg.get<Position>(pawn).y > startY + 1.5f);     // along it
    CHECK(reg.get<Position>(pawn).x < 12.0f - kPawnRadius + 0.01f);  // never into it
    CHECK(reg.get<Position>(pawn).level == 0);
    CHECK(sim->parkour().wallRuns() == 1);
}

TEST_CASE("Parkour moves: a sprint straight at a wall runs up it in one go") {
    auto sim = movesSim();
    movesWallX(*sim, 12, 4, 16);
    const Entity pawn = movesPlayer(*sim, CellPos{6, 10, 0});
    MOVES_REQUIRE(movesRunUntil(*sim, pawn, TraverseKind::Climb, 1.0f, 0.0f, 6.8f, 90));
    CHECK(sim->things().registry().get<Traverse>(pawn).runUp);
    Snapshot snap;
    sim->writeSnapshot(snap);
    for (const ThingView& v : snap.things) {
        if (v.id == pawn) {
            CHECK(v.traverse.runUp);
        }
    }
    MOVES_REQUIRE(movesSettle(*sim, pawn));
    CHECK(sim->things().registry().all_of<Perch>(pawn));
}

TEST_CASE("Parkour moves: a slide stops at the wall in its way, crouched, never through it") {
    auto sim = movesSim();
    movesWallX(*sim, 14, 4, 16);
    const Entity pawn = movesPlayer(*sim, CellPos{6, 10, 0});
    entt::registry& reg = sim->things().registry();
    // Walking: too slow to slide.
    movesStep(*sim, pawn, 1.0f, 0.0f, 1.5f);
    sim->submit(SlideCommand{pawn});
    sim->step();
    CHECK(movesKind(*sim, pawn) == TraverseKind::None);
    // Sprint up to about 3 m short of the wall, then slide.
    while (reg.get<Position>(pawn).x < 10.6f) {
        movesStep(*sim, pawn, 1.0f, 0.0f, 6.8f);
    }
    movesStep(*sim, pawn, 1.0f, 0.0f, 6.8f);
    sim->submit(SlideCommand{pawn});
    sim->step();
    MOVES_REQUIRE(movesKind(*sim, pawn) == TraverseKind::Slide);
    CHECK(reg.get<Traverse>(pawn).bumped);
    for (int i = 0; i < 200 && reg.all_of<Traverse>(pawn); ++i) {
        CHECK(reg.get<Position>(pawn).x <= 14.0f - kPawnRadius + 0.01f);
        sim->step();
    }
    CHECK(reg.get<Position>(pawn).x <= 14.0f - kPawnRadius + 0.01f);
    CHECK(reg.get<Position>(pawn).x > 12.5f);
    CHECK(sim->parkour().slides() == 1);

    // In open ground the slide goes its full length.
    auto open = movesSim();
    const Entity runner = movesPlayer(*open, CellPos{6, 30, 0});
    for (int i = 0; i < 20; ++i) {
        movesStep(*open, runner, 1.0f, 0.0f, 6.8f);
    }
    const float from = open->things().registry().get<Position>(runner).x;
    open->submit(SlideCommand{runner});
    open->step();
    MOVES_REQUIRE(movesKind(*open, runner) == TraverseKind::Slide);
    CHECK_FALSE(open->things().registry().get<Traverse>(runner).bumped);
    MOVES_REQUIRE(movesSettle(*open, runner));
    CHECK(open->things().registry().get<Position>(runner).x - from ==
          doctest::Approx(open->parkour().rules().slideDistanceM).epsilon(0.15));
}

TEST_CASE("Parkour moves: turning hard back from a sprint skids first") {
    auto sim = movesSim();
    const Entity pawn = movesPlayer(*sim, CellPos{6, 10, 0});
    entt::registry& reg = sim->things().registry();
    for (int i = 0; i < 20; ++i) {
        movesStep(*sim, pawn, 1.0f, 0.0f, 6.8f);
    }
    const float x = reg.get<Position>(pawn).x;
    movesStep(*sim, pawn, -1.0f, 0.0f, 6.8f);
    MOVES_REQUIRE(movesKind(*sim, pawn) == TraverseKind::Skid);
    MOVES_REQUIRE(movesSettle(*sim, pawn));
    CHECK(reg.get<Position>(pawn).x > x + 0.5f);  // carried on the old way
    CHECK(sim->parkour().skids() == 1);
    // A walker turning round doesn't.
    for (int i = 0; i < 20; ++i) {
        movesStep(*sim, pawn, 1.0f, 0.0f, 1.5f);
    }
    movesStep(*sim, pawn, -1.0f, 0.0f, 1.5f);
    CHECK(movesKind(*sim, pawn) == TraverseKind::None);
}

TEST_CASE("Parkour moves: walking off a wall's top lowers into a hang: shimmy, pull up, climb down") {
    auto sim = movesSim();
    movesWallX(*sim, 12, 4, 16);
    const Entity pawn = movesPlayer(*sim, CellPos{8, 10, 0});
    entt::registry& reg = sim->things().registry();
    MOVES_REQUIRE(movesClimbOnto(*sim, pawn));
    // Walk slowly east off the top: a hang on the far face (the wall is under the hands, so braced).
    MOVES_REQUIRE(movesRunUntil(*sim, pawn, TraverseKind::HangDown, 1.0f, 0.0f, 1.2f, 90));
    MOVES_REQUIRE(movesSettle(*sim, pawn));
    MOVES_REQUIRE(sim->parkour().hanging(pawn));
    const Hang hang = reg.get<Hang>(pawn);
    CHECK_FALSE(hang.freeHang);
    CHECK(hang.fx == doctest::Approx(-1.0f));  // facing the wall, back west
    CHECK(sim->parkour().hangs() == 1);
    Snapshot snap;
    sim->writeSnapshot(snap);
    for (const ThingView& v : snap.things) {
        if (v.id == pawn) {
            CHECK(v.hang.on);
        }
    }
    // Shimmy north along the edge.
    const float y = reg.get<Position>(pawn).y;
    for (int i = 0; i < 30; ++i) {
        movesStep(*sim, pawn, 0.0f, 1.0f, 2.0f);
    }
    CHECK(reg.get<Position>(pawn).y > y + 0.3f);
    MOVES_REQUIRE(sim->parkour().hanging(pawn));
    // Pull back up (toward the wall): on the top again.
    movesStep(*sim, pawn, -1.0f, 0.0f, 2.0f);
    MOVES_REQUIRE(movesKind(*sim, pawn) == TraverseKind::HangUp);
    MOVES_REQUIRE(movesSettle(*sim, pawn));
    CHECK(reg.all_of<Perch>(pawn));
    CHECK_FALSE(sim->parkour().hanging(pawn));
    // Hang again and climb down the face (away from it) to the ground.
    MOVES_REQUIRE(movesRunUntil(*sim, pawn, TraverseKind::HangDown, 1.0f, 0.0f, 1.2f, 90));
    MOVES_REQUIRE(movesSettle(*sim, pawn));
    movesStep(*sim, pawn, 1.0f, 0.0f, 2.0f);
    MOVES_REQUIRE(movesKind(*sim, pawn) == TraverseKind::DownFace);
    MOVES_REQUIRE(movesSettle(*sim, pawn));
    CHECK_FALSE(reg.all_of<Perch>(pawn));
    CHECK_FALSE(sim->parkour().hanging(pawn));
    CHECK(reg.get<Position>(pawn).level == 0);
    CHECK(reg.get<Position>(pawn).x > 13.0f);
    CHECK(movesZ(*sim, pawn) == doctest::Approx(sim->map().heightAt(reg.get<Position>(pawn).x, reg.get<Position>(pawn).y)).epsilon(0.02));
}

TEST_CASE("Parkour moves: a hang survives a save and a load, and a jump lets go") {
    auto sim = movesSim();
    movesWallX(*sim, 12, 4, 16);
    const Entity pawn = movesPlayer(*sim, CellPos{8, 10, 0});
    MOVES_REQUIRE(movesClimbOnto(*sim, pawn));
    MOVES_REQUIRE(movesRunUntil(*sim, pawn, TraverseKind::HangDown, 1.0f, 0.0f, 1.2f, 90));
    sim->stepMany(10);
    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult result = loadSim(bytes, movesDefs());
    MOVES_REQUIRE(result.sim != nullptr);
    std::unique_ptr<Sim> loaded = std::move(result.sim);
    CHECK(loaded->stateHash() == sim->stateHash());
    sim->stepMany(60);
    loaded->stepMany(60);
    CHECK(loaded->stateHash() == sim->stateHash());
    CHECK(loaded->parkour().hanging(pawn));
    sim->submit(JumpCommand{pawn});
    sim->step();
    CHECK_FALSE(sim->parkour().hanging(pawn));
    CHECK(movesKind(*sim, pawn) == TraverseKind::Drop);
}

TEST_CASE("Take cover: behind a wall, slide along it, lean out at the end to aim, leave by holding away") {
    auto sim = movesSim();
    movesWallX(*sim, 12, 8, 12);
    const Entity pawn = movesPlayer(*sim, CellPos{11, 10, 0});
    entt::registry& reg = sim->things().registry();
    CoverTaker& cover = sim->coverTaker();
    sim->submit(CoverCommand{pawn, true});
    sim->stepMany(20);
    MOVES_REQUIRE(cover.inCover(pawn));
    const CoverView in = cover.view(pawn);
    CHECK(in.on);
    CHECK_FALSE(in.low);
    CHECK(in.nx == doctest::Approx(-1.0f));  // the way out is west, away from the wall
    CHECK(reg.get<Position>(pawn).x == doctest::Approx(12.0f - cover.rules().wallGapM).epsilon(0.01));
    // Slide north along it: it stops short of the wall's end, never past it.
    for (int i = 0; i < 120; ++i) {
        movesStep(*sim, pawn, 0.0f, 1.0f, 3.0f);
    }
    MOVES_REQUIRE(cover.inCover(pawn));
    CHECK(reg.get<Position>(pawn).y < 13.0f);
    CHECK(reg.get<Position>(pawn).y > 12.5f);
    CHECK(cover.view(pawn).edge != 0);
    // Aim: leans out round the end, back in when let go.
    sim->submit(CoverAimCommand{pawn, true});
    sim->stepMany(15);
    CHECK(cover.view(pawn).peek != 0);
    CHECK(cover.view(pawn).peekShare > 0.9f);
    CHECK(reg.get<Position>(pawn).y > 13.0f);
    sim->submit(CoverAimCommand{pawn, false});
    sim->stepMany(15);
    CHECK(cover.view(pawn).peekShare < 0.1f);
    CHECK(reg.get<Position>(pawn).y < 13.0f);
    CHECK(cover.peeks() == 1);
    // A short push away does nothing; two seconds of it breaks cover.
    for (int i = 0; i < 20; ++i) {
        movesStep(*sim, pawn, -1.0f, 0.0f, 3.0f);
    }
    CHECK(cover.inCover(pawn));
    for (int i = 0; i < 60; ++i) {
        movesStep(*sim, pawn, -1.0f, 0.0f, 3.0f);
    }
    CHECK_FALSE(cover.inCover(pawn));
    CHECK(reg.get<Position>(pawn).x < 11.3f);
}

TEST_CASE("Take cover: low cover crouches, the key again or a roll leaves, and nothing in reach fails") {
    auto sim = movesSim();
    for (int y = 8; y <= 12; ++y) {
        CHECK(sim->things().spawn("Sandbags", CellPos{12, y, 0}) != kNoEntity);
    }
    const Entity pawn = movesPlayer(*sim, CellPos{11, 10, 0});
    CoverTaker& cover = sim->coverTaker();
    sim->submit(CoverCommand{pawn, true});
    sim->stepMany(20);
    MOVES_REQUIRE(cover.inCover(pawn));
    CHECK(cover.view(pawn).low);
    sim->submit(CoverCommand{pawn, false});
    sim->step();
    CHECK_FALSE(cover.inCover(pawn));
    // Back in, then a roll out.
    sim->submit(CoverCommand{pawn, true});
    sim->stepMany(20);
    MOVES_REQUIRE(cover.inCover(pawn));
    sim->submit(DodgeRollCommand{pawn, -1.0f, 0.0f});
    sim->step();
    CHECK_FALSE(cover.inCover(pawn));
    // A survives-save check while in cover.
    sim->stepMany(90);
    sim->submit(CoverCommand{pawn, true});
    sim->stepMany(5);
    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult result = loadSim(bytes, movesDefs());
    MOVES_REQUIRE(result.sim != nullptr);
    CHECK(result.sim->stateHash() == sim->stateHash());
    sim->stepMany(30);
    result.sim->stepMany(30);
    CHECK(result.sim->stateHash() == sim->stateHash());

    // Out in the open there is nothing to take.
    auto open = movesSim();
    const Entity alone = movesPlayer(*open, CellPos{30, 30, 0});
    open->submit(CoverCommand{alone, true});
    open->stepMany(5);
    CHECK_FALSE(open->coverTaker().inCover(alone));
}

TEST_CASE("Take cover: anyone standing still beside cover toward its target is drawn in it") {
    auto sim = movesSim();
    movesWallX(*sim, 12, 8, 12);
    CHECK(sim->things().spawn("Sandbags", CellPos{20, 10, 0}) != kNoEntity);
    const Entity behindWall = sim->things().spawn("Human", CellPos{11, 10, 0});
    const Entity behindBags = sim->things().spawn("Human", CellPos{19, 10, 0});
    const Entity open = sim->things().spawn("Human", CellPos{30, 30, 0});
    sim->step();
    const CoverTaker& cover = sim->coverTaker();
    const CoverView wall = cover.viewToward(behindWall, 10.0f, 1.0f);
    CHECK(wall.on);
    CHECK_FALSE(wall.low);
    CHECK(wall.nx == doctest::Approx(-1.0f));
    const CoverView bags = cover.viewToward(behindBags, 10.0f, -2.0f);
    CHECK(bags.on);
    CHECK(bags.low);
    CHECK_FALSE(cover.viewToward(behindWall, -10.0f, 0.0f).on);  // the target is on its open side
    CHECK_FALSE(cover.viewToward(open, 10.0f, 0.0f).on);
    CHECK_FALSE(cover.inCover(behindWall));  // drawn only
}

TEST_CASE("Parkour moves: a slow frame's short step doesn't cost the player a slide") {
    // The player's moves come unevenly (a slow frame: one step a long move, the next a short one); the run is kept.
    auto sim = movesSim();
    const Entity runner = movesPlayer(*sim, CellPos{6, 30, 0});
    entt::registry& reg = sim->things().registry();
    for (int i = 0; i < 20; ++i) {
        movesStep(*sim, runner, 1.0f, 0.0f, 6.8f);
    }
    movesStep(*sim, runner, 1.0f, 0.0f, 1.0f);  // a short catch-up step
    movesStep(*sim, runner, 1.0f, 0.0f, 0.5f);
    sim->submit(SlideCommand{runner});
    sim->step();
    CHECK(movesKind(*sim, runner) == TraverseKind::Slide);
    MOVES_REQUIRE(movesSettle(*sim, runner));
    // Stopped for good (more than a few short steps): no slide from a standstill.
    for (int i = 0; i < 10; ++i) {
        movesStep(*sim, runner, 1.0f, 0.0f, 0.3f);
    }
    sim->submit(SlideCommand{runner});
    sim->step();
    CHECK(movesKind(*sim, runner) == TraverseKind::None);
    CHECK(reg.all_of<Position>(runner));
}
