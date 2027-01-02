// The late jump (sneed 2026-12-31: "coyote time"; docs/design/parkour.md "The late jump"): a jump pressed just before or just
// after running off an edge carries over it.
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
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> lateJumpDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct LateJumpRun {
    bool leapt = false;
    float landX = 0.0f;
    float highest = -100.0f;  // of the feet, over the wall's top
    float start = 0.0f;       // stamina
    float end = 0.0f;
    bool onTop = false;
};

// Along the top of a wall from x 8 to `edge`, and off it; the jump key `press` steps after its feet left the edge (below 0:
// before that). `gap` cells further on another wall as high stands, if it is not 0.
LateJumpRun lateJumpRun(int press, int gap, bool on = true, float mps = 5.0f, bool save = false) {
    LateJumpRun out;
    auto sim = std::make_unique<Sim>(SimSettings{11, 48, 0, 0, true}, lateJumpDefs());
    for (int x = 8; x <= 14; ++x) {
        CHECK(sim->things().spawn("Wall", CellPos{x, 20, 0}) != kNoEntity);
    }
    if (gap > 0) {
        for (int x = 15 + gap; x <= 22 + gap; ++x) {
            CHECK(sim->things().spawn("Wall", CellPos{x, 20, 0}) != kNoEntity);
        }
    }
    const Entity pawn = sim->things().spawn("Human", CellPos{4, 20, 0});
    entt::registry* reg = &sim->things().registry();
    reg->get<Position>(pawn) = Position{9.5f, 20.5f, 1};
    reg->emplace<Colonist>(pawn);
    sim->jobs().addWorker(pawn);
    const float top = sim->editMap().groundHeight(CellPos{9, 20, 0}) + 3.0f;
    reg->emplace_or_replace<Perch>(pawn, Perch{top});
    sim->submit(ControlPawnCommand{pawn});
    SetCombatOptionsCommand options;
    options.lateJump = on;
    sim->submit(options);
    sim->step();
    out.start = sim->melee().stamina(pawn);
    const float per = mps / 30.0f;
    const int leaves = static_cast<int>((15.0f - reg->get<Position>(pawn).x) / per) + 1;  // the step that crosses the edge
    bool saved = false;
    for (int i = 1; i < 200; ++i) {
        const Position& pos = reg->get<Position>(pawn);
        const Traverse* t = reg->try_get<Traverse>(pawn);
        if (press > 0 ? t != nullptr && t->done == press : i == leaves + press) {
            sim->submit(JumpCommand{pawn});
        }
        if (t == nullptr) {
            if (i > leaves + 5) {
                break;
            }
            sim->submit(DirectMoveCommand{pawn, pos.x + per, pos.y});
        } else {
            out.leapt = out.leapt || t->kind == TraverseKind::Leap;
            out.highest = std::max(out.highest, t->zNow - top);
            if (save && !saved) {
                saved = true;
                SaveLoadResult loaded = loadSim(saveSim(*sim), lateJumpDefs());
                CHECK(loaded.sim != nullptr);
                if (loaded.sim == nullptr) {
                    return out;
                }
                sim = std::move(loaded.sim);
                reg = &sim->things().registry();
            }
        }
        sim->step();
    }
    out.landX = reg->get<Position>(pawn).x;
    out.onTop = reg->all_of<Perch>(pawn);
    out.end = sim->melee().stamina(pawn);
    return out;
}

}  // namespace

TEST_CASE("Late jump: just after the edge it still jumps, and lands further than a plain drop") {
    const LateJumpRun drop = lateJumpRun(500, 0);
    CHECK_FALSE(drop.leapt);
    for (int press = 1; press <= 3; ++press) {
        CAPTURE(press);
        const LateJumpRun late = lateJumpRun(press, 0);
        CHECK(late.leapt);
        CHECK(late.highest > 0.3f);
        CHECK(late.highest < 0.5f);
        CHECK(late.landX > drop.landX + 0.8f);
    }
    // After that it falls.
    const LateJumpRun tooLate = lateJumpRun(7, 0);
    CHECK_FALSE(tooLate.leapt);
    CHECK(tooLate.landX == doctest::Approx(drop.landX));
}

TEST_CASE("Late jump: pressed in time it carries over the edge as well") {
    for (int press : {-1, -4, -9}) {
        CAPTURE(press);
        const LateJumpRun early = lateJumpRun(press, 0);
        CHECK(early.leapt);
        CHECK(early.landX > lateJumpRun(500, 0).landX - 0.1f);  // from the top of the jump on it is as good as running off
        CHECK(early.highest > 0.0f);
    }
    CHECK_FALSE(lateJumpRun(-22, 0).leapt);  // down again before the edge
}

TEST_CASE("Late jump: over a gap from one top to the next") {
    CHECK_FALSE(lateJumpRun(500, 2).onTop);
    for (int press : {-2, 0, 1, 2}) {
        CAPTURE(press);
        const LateJumpRun over = lateJumpRun(press, 2);
        CHECK(over.leapt);
        CHECK(over.onTop);
    }
}

TEST_CASE("Late jump: switched off, a jump at an edge is a plain drop") {
    CHECK_FALSE(lateJumpRun(1, 0, false).leapt);
    CHECK_FALSE(lateJumpRun(-2, 0, false).leapt);
}

TEST_CASE("Late jump: the same after a save in the middle of it") {
    const LateJumpRun whole = lateJumpRun(2, 0);
    const LateJumpRun half = lateJumpRun(2, 0, true, 5.0f, true);
    CHECK(half.leapt);
    CHECK(half.landX == doctest::Approx(whole.landX));
}
