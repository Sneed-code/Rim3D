// Walk, run and sprint (sneed 2026-11-29, docs/design/gait.md): the player's gait, stamina drained while sprinting, the
// breather after a sprint (no stamina back for a third of the sprint's time), and the gait numbers from data.

#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Gait.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define GAIT_REQUIRE(...)                                   \
    do {                                                    \
        const bool gaitOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(gaitOk, #__VA_ARGS__);                \
        if (!gaitOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> gaitDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> gaitSim() { return std::make_unique<Sim>(SimSettings{17, 96, 0, 0, true}, gaitDefs()); }

Entity gaitPlayer(Sim& sim) {
    const Entity pawn = sim.things().spawn("Human", CellPos{3, 48, 0});
    sim.things().registry().emplace<Colonist>(pawn);
    sim.jobs().addWorker(pawn);
    sim.submit(ControlPawnCommand{pawn});
    sim.step();
    return pawn;
}

// The pawn's view in a fresh snapshot (kept so the pointer stays good until the next call).
const ThingView* gaitView(const Sim& sim, Entity pawn) {
    static Snapshot snap;
    sim.writeSnapshot(snap);
    return snap.find(pawn);
}

bool gaitFailed(const Sim& sim, uint64_t id) {
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed && e.command == id) {
            return true;
        }
    }
    return false;
}

// Moves the player straight along +x at `mps` metres a real second for `steps` steps (no hard turns: a turn at a
// sprint skids, parkour.md, and a skid stops the sprint).
void gaitMove(Sim& sim, Entity pawn, int steps, float mps) {
    entt::registry& reg = sim.things().registry();
    const float per = mps / 30.0f;
    for (int i = 0; i < steps; ++i) {
        const Position& pos = reg.get<Position>(pawn);
        sim.submit(DirectMoveCommand{pawn, pos.x + per, pos.y});
        sim.step();
    }
}

}  // namespace

TEST_CASE("Gait: the numbers come from GaitRules (sneed: walk 40%, run 140%, sprint 210%, 10 stamina a second)") {
    auto sim = gaitSim();
    const GaitRules& r = sim->gaitRules();
    CHECK(r.walkFactor == doctest::Approx(0.4f));
    CHECK(r.runFactor == doctest::Approx(1.4f));
    CHECK(r.sprintFactor == doctest::Approx(2.1f));
    CHECK(r.sprintStaminaPerSecond == doctest::Approx(10.0f));
    CHECK(r.breatherShare == doctest::Approx(0.33f));
    CHECK(r.factor(Gait::Walk) == doctest::Approx(0.4f));
    CHECK(r.factor(Gait::Sprint) == doctest::Approx(2.1f));
}

TEST_CASE("Gait: the player's pick shows in the snapshot, and only a controlled pawn takes one") {
    auto sim = gaitSim();
    const Entity pawn = gaitPlayer(*sim);
    CHECK(gaitView(*sim, pawn)->gait == Gait::Run);
    sim->submit(SetGaitCommand{pawn, Gait::Walk});
    sim->step();
    CHECK(gaitView(*sim, pawn)->gait == Gait::Walk);
    sim->submit(SetGaitCommand{pawn, Gait::Sprint});
    sim->step();
    CHECK(gaitView(*sim, pawn)->gait == Gait::Sprint);
    CHECK(gaitView(*sim, pawn)->sprinting);
    sim->submit(SetGaitCommand{pawn, Gait::Run});
    sim->step();
    CHECK(gaitView(*sim, pawn)->gait == Gait::Run);
    // Running is the default: nothing is kept for it.
    CHECK_FALSE(sim->things().registry().all_of<GaitState>(pawn));

    const Entity other = sim->things().spawn("Human", CellPos{20, 20, 0});
    const uint64_t id = sim->submit(SetGaitCommand{other, Gait::Sprint});
    sim->step();
    CHECK(gaitFailed(*sim, id));
}

TEST_CASE("Gait: sprinting drains 10 stamina a second, and standing with the sprint on drains none") {
    auto sim = gaitSim();
    GAIT_REQUIRE(sim->melee().soulsOn());
    const Entity pawn = gaitPlayer(*sim);
    sim->submit(SetGaitCommand{pawn, Gait::Sprint});
    sim->step();
    const float full = sim->melee().stamina(pawn);
    CHECK(full == doctest::Approx(100.0f));
    gaitMove(*sim, pawn, 30, 9.0f);
    CHECK(sim->melee().stamina(pawn) == doctest::Approx(90.0f).epsilon(0.02));
    // Standing still: no drain (and the breather holds the bar where it is for a while).
    const float held = sim->melee().stamina(pawn);
    sim->stepMany(5);
    CHECK(sim->melee().stamina(pawn) <= held + 0.01f);
    CHECK(sim->melee().stamina(pawn) >= held - 0.01f);
}

TEST_CASE("Gait: after a sprint no stamina comes back for a third of its time (5 s sprinting, about 1.66 s)") {
    auto sim = gaitSim();
    GAIT_REQUIRE(sim->melee().soulsOn());
    const Entity pawn = gaitPlayer(*sim);
    sim->submit(SetGaitCommand{pawn, Gait::Sprint});
    sim->step();
    gaitMove(*sim, pawn, 150, 9.0f);  // 5 s
    const float after = sim->melee().stamina(pawn);
    CHECK(after == doctest::Approx(50.0f).epsilon(0.03));
    sim->submit(SetGaitCommand{pawn, Gait::Run});
    gaitMove(*sim, pawn, 1, 6.0f);
    CHECK(gaitView(*sim, pawn)->breathing);
    // 50 steps (1.66 s): still where it was.
    gaitMove(*sim, pawn, 47, 6.0f);
    CHECK(sim->melee().stamina(pawn) == doctest::Approx(after).epsilon(0.001));
    // Then it comes back.
    gaitMove(*sim, pawn, 20, 6.0f);
    CHECK(sim->melee().stamina(pawn) > after + 5.0f);
    CHECK_FALSE(gaitView(*sim, pawn)->breathing);
}

TEST_CASE("Gait: a sprint that runs the bar out turns into a run, and no sprint starts on an empty bar") {
    auto sim = gaitSim();
    GAIT_REQUIRE(sim->melee().soulsOn());
    const Entity pawn = gaitPlayer(*sim);
    sim->melee().spendStamina(pawn, 95.0f);
    sim->submit(SetGaitCommand{pawn, Gait::Sprint});
    sim->step();
    // 15 steps at 10 a second: empty, and the sprint is a run from then on.
    for (int i = 0; i < 40 && sim->melee().stamina(pawn) > 0.0f; ++i) {
        gaitMove(*sim, pawn, 1, 9.0f);
    }
    CHECK(sim->melee().stamina(pawn) == doctest::Approx(0.0f));
    CHECK(gaitView(*sim, pawn)->gait == Gait::Run);
    CHECK_FALSE(gaitView(*sim, pawn)->sprinting);
    const uint64_t id = sim->submit(SetGaitCommand{pawn, Gait::Sprint});
    sim->step();
    CHECK(gaitFailed(*sim, id));
}

TEST_CASE("Gait: a breather survives a save and a load, and both go on the same") {
    auto sim = gaitSim();
    const Entity pawn = gaitPlayer(*sim);
    sim->submit(SetGaitCommand{pawn, Gait::Sprint});
    sim->step();
    gaitMove(*sim, pawn, 90, 9.0f);
    sim->submit(SetGaitCommand{pawn, Gait::Walk});
    gaitMove(*sim, pawn, 3, 1.8f);
    GAIT_REQUIRE(sim->things().registry().all_of<GaitState>(pawn));
    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult result = loadSim(bytes, gaitDefs());
    GAIT_REQUIRE(result.sim != nullptr);
    std::unique_ptr<Sim> loaded = std::move(result.sim);
    CHECK(loaded->stateHash() == sim->stateHash());
    CHECK(gaitView(*loaded, pawn)->gait == Gait::Walk);
    sim->stepMany(60);
    loaded->stepMany(60);
    CHECK(loaded->stateHash() == sim->stateHash());
}

TEST_CASE("Gait: an AI pawn at work keeps RimWorld's pace and runs its legs") {
    auto sim = gaitSim();
    const Entity pawn = sim->things().spawn("Human", CellPos{20, 20, 0});
    sim->step();
    CHECK(gaitView(*sim, pawn)->gait == Gait::Run);
    CHECK_FALSE(gaitView(*sim, pawn)->sprinting);
}
