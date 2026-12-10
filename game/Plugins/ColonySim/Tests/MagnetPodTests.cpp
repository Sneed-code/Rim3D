#include "doctest.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Magnet.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// Evaluates once (the shooting helpers step the sim), then stops the test case on failure.
#define MP_REQUIRE(...)                            \
    do {                                           \
        const bool mpOk_ = static_cast<bool>(__VA_ARGS__); \
        CHECK(mpOk_);                              \
        if (!mpOk_) {                              \
            return;                                \
        }                                          \
    } while (0)

// Tests for docs/design/magnet-gauntlets.md and docs/design/crash-landing.md (sneed 2026-12-09), on the real data.
namespace {

std::shared_ptr<const DefDatabase> magnetDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        for (const std::string& e : errors) {
            MESSAGE(e);
        }
        return db;
    }();
    return defs;
}

std::unique_ptr<Sim> magnetSim(uint64_t seed) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 64;
    settings.flatMap = true;
    auto sim = std::make_unique<Sim>(settings, magnetDefs());
    for (int x = 2; x < 62; ++x) {
        for (int y = 2; y < 62; ++y) {
            sim->plants().remove(CellPos{x, y, 0});
        }
    }
    return sim;
}

Entity magnetPawn(Sim& sim, float x, float y, const char* weapon, bool player) {
    const Entity pawn = sim.things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    Position& pos = sim.things().registry().get<Position>(pawn);
    pos.x = x;
    pos.y = y;
    if (weapon != nullptr) {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", weapon)));
    }
    Posture& p = sim.things().registry().get<Posture>(pawn);
    p.facingX = 1.0f;
    p.facingY = 0.0f;
    if (player) {
        sim.things().registry().emplace<Colonist>(pawn);
        sim.jobs().addWorker(pawn);
        sim.submit(ControlPawnCommand{pawn});
        sim.step();
    }
    return pawn;
}

bool magnetEvent(const Sim& sim, EventType type, Event* out = nullptr) {
    for (const Event& e : sim.events()) {
        if (e.type == type) {
            if (out != nullptr) *out = e;
            return true;
        }
    }
    return false;
}

// Shoots (the player's own trigger) at (x, y) when the gauntlets are ready, stepping up to `steps` until `type` comes.
bool magnetShootUntil(Sim& sim, Entity pawn, float x, float y, float z, EventType type, int steps, Event* out = nullptr) {
    for (int i = 0; i < steps; ++i) {
        if (sim.combat().shotReadyIn(pawn) == 0) {
            sim.submit(ShootCommand{pawn, kNoEntity, x, y, z, true});
        }
        sim.step();
        if (magnetEvent(sim, type, out)) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("Magnet gauntlets: one energy for every fling, 10 kg at 10 m/s; the blow goes with momentum") {
    CHECK(magnetLaunchSpeed(10.0f) == doctest::Approx(10.0f));
    CHECK(magnetLaunchSpeed(5.0f) == doctest::Approx(14.142f).epsilon(0.001));
    CHECK(magnetLaunchSpeed(100.0f) == doctest::Approx(3.162f).epsilon(0.001));
    CHECK(magnetLaunchSpeed(500.0f) == doctest::Approx(magnetLaunchSpeed(100.0f)));  // past the limit: clamped
    CHECK(magnetDamageFactor(10.0f) == doctest::Approx(1.0f));
    CHECK(magnetDamageFactor(100.0f) == doctest::Approx(3.162f).epsilon(0.001));
    CHECK(magnetDamageFactor(5.0f) < magnetDamageFactor(10.0f));
    const auto defs = magnetDefs();
    const Def* gun = defs->find("Things", "Gun_MagnetGauntlets");
    MP_REQUIRE(gun != nullptr);
    CHECK(gun->text("researchPrerequisite") == "MagnetGauntlets");
    CHECK(defs->find("Research", "MagnetGauntlets") != nullptr);
    CHECK(defs->find("Research", "MagnetGauntlets")->text("techLevel") == "Spacer");
}

TEST_CASE("Magnet gauntlets: grab a steel stack near the crosshair, fling it, it lands down range") {
    auto sim = magnetSim(11);
    const Entity hero = magnetPawn(*sim, 20.5f, 30.5f, "Gun_MagnetGauntlets", true);
    MP_REQUIRE(sim->combat().isMagnet(sim->things().registry().get<Thing>(sim->things().registry().get<Gear>(hero).weapon).def));
    // 40 steel (0.5 kg each) is 20 kg: all of it comes. A 75 stack of 37.5 kg too.
    const Entity steel = sim->things().spawn("Steel", CellPos{23, 30, 0}, 40);
    MP_REQUIRE(steel != kNoEntity);
    Event grabbed;
    MP_REQUIRE(magnetShootUntil(*sim, hero, 23.5f, 30.5f, 0.2f, EventType::MagnetGrabbed, 300, &grabbed));
    Entity held = kNoEntity;
    float kg = 0.0f;
    MP_REQUIRE(sim->magnetHolding(hero, &held, &kg));
    CHECK(held == steel);
    CHECK(kg == doctest::Approx(20.0f));
    CHECK_FALSE(sim->things().spawned(steel));
    Snapshot snap;
    sim->writeSnapshot(snap);
    CHECK(snap.find(hero)->magnetHeld == sim->defs().idOf("Things", "Steel"));
    CHECK(snap.find(hero)->magnetHeldKg == doctest::Approx(20.0f));

    // Fling it 6 m east: it flies (drawn as the steel), comes down, lies there.
    Event landed;
    bool sawPayload = false;
    for (int i = 0; i < 400 && !magnetEvent(*sim, EventType::MagnetImpact, &landed); ++i) {
        if (sim->magnetHolding(hero) && sim->combat().shotReadyIn(hero) == 0) {
            sim->submit(ShootCommand{hero, kNoEntity, 26.5f, 30.5f, 0.0f, true});
        }
        sim->step();
        sim->writeSnapshot(snap);
        for (const ProjectileView& p : snap.projectiles) {
            sawPayload = sawPayload || p.payload == sim->defs().idOf("Things", "Steel");
        }
    }
    CHECK(sawPayload);
    MP_REQUIRE(landed.type == EventType::MagnetImpact);
    CHECK(landed.message == "metal");
    CHECK(landed.amount == doctest::Approx(magnetMomentum(20.0f)));
    MP_REQUIRE(sim->things().spawned(steel));
    const Position& at = sim->things().registry().get<Position>(steel);
    CHECK(at.x > 23.5f);  // down range from the hero
    CHECK(std::abs(at.y - 30.5f) < 2.0f);
    CHECK_FALSE(sim->magnetHolding(hero));
}

TEST_CASE("Magnet gauntlets: too light stays put; an oversized heap gives up one stack") {
    auto sim = magnetSim(12);
    const Entity hero = magnetPawn(*sim, 20.5f, 30.5f, "Gun_MagnetGauntlets", true);
    sim->things().spawn("Steel", CellPos{23, 30, 0}, 6);  // 3 kg: too light
    CHECK_FALSE(magnetShootUntil(*sim, hero, 23.5f, 30.5f, 0.2f, EventType::MagnetGrabbed, 120));
    // Granite blocks: 1 kg each? use a chunk (25 kg) instead and check the 100 kg cap on a big steel heap.
    const Entity heap = sim->things().spawn("Steel", CellPos{20, 34, 0}, 75);  // 37.5 kg
    MP_REQUIRE(heap != kNoEntity);
    StackCount& stack = sim->things().registry().get<StackCount>(heap);
    stack.count = 300;  // 150 kg, past the stack limit on purpose
    Event grabbed;
    MP_REQUIRE(magnetShootUntil(*sim, hero, 20.5f, 34.5f, 0.2f, EventType::MagnetGrabbed, 200, &grabbed));
    // Up to 100 kg but one stack at most: 75 steel (37.5 kg) comes, the rest stays.
    CHECK(grabbed.count == 75);
    CHECK(sim->things().registry().get<StackCount>(heap).count == 225);
    float kg = 0.0f;
    CHECK(sim->magnetHolding(hero, nullptr, &kg));
    CHECK(kg == doctest::Approx(37.5f));
}

TEST_CASE("Magnet gauntlets: a shock at arm's reach stuns a machine once, then it has adapted") {
    auto sim = magnetSim(13);
    const Entity hero = magnetPawn(*sim, 20.5f, 30.5f, "Gun_MagnetGauntlets", true);
    const Entity mech = sim->things().spawn("Mech_Lancer", CellPos{21, 30, 0});
    MP_REQUIRE(mech != kNoEntity);
    Position& mp = sim->things().registry().get<Position>(mech);
    mp.x = 21.9f;
    mp.y = 30.5f;
    Event shock;
    MP_REQUIRE(magnetShootUntil(*sim, hero, 21.9f, 30.5f, 1.0f, EventType::MagnetShock, 200, &shock));
    CHECK(shock.target == mech);
    CHECK(shock.count == 1);
    CHECK(sim->things().registry().all_of<Stunned>(mech));
    CHECK(sim->things().registry().all_of<MagnetAdapted>(mech));
    // Wait out the stun, shock again: damage, no stun.
    sim->stepMany(kMagnetStunSteps + 5);
    CHECK_FALSE(sim->things().registry().all_of<Stunned>(mech));
    MP_REQUIRE(magnetShootUntil(*sim, hero, 21.9f, 30.5f, 1.0f, EventType::MagnetShock, 200, &shock));
    CHECK(shock.count == 2);
    CHECK_FALSE(sim->things().registry().all_of<Stunned>(mech));
}

TEST_CASE("Crash landing: every colonist comes down in a damaged pod and steps out 1 to 3 s apart") {
    SimSettings settings;
    settings.seed = 7;
    settings.mapSize = 128;
    settings.checkpointEvery = 0;
    settings.scenario = "CrashLanded";
    Sim sim(settings, magnetDefs());
    for (const std::string& e : sim.setupErrors()) {
        MESSAGE(e);
    }
    MP_REQUIRE(sim.setupErrors().empty());
    const DefId podDef = sim.defs().idOf("Things", "DamagedPod");
    std::vector<Entity> people;
    for (const auto [e, c] : sim.things().registry().view<const Colonist>().each()) {
        (void)c;
        people.push_back(e);
    }
    MP_REQUIRE(people.size() == 3);
    std::vector<int> waits;
    for (const Entity pawn : people) {
        const InPod* in = sim.things().registry().try_get<InPod>(pawn);
        MP_REQUIRE(in != nullptr);
        MP_REQUIRE(sim.things().registry().valid(in->pod));
        CHECK(sim.things().registry().get<Thing>(in->pod).def == podDef);
        CHECK(sim.things().registry().all_of<Unowned>(in->pod));
        // The colonist sits in the pod (the back half of its footprint), its ramp's foot ahead (+y).
        const Position& pod = sim.things().registry().get<Position>(in->pod);
        const Position& me = sim.things().registry().get<Position>(pawn);
        CHECK(me.y < pod.y);
        CHECK(in->exitY > pod.y + 1.5f);
        CHECK(std::abs(pod.x - me.x) <= 0.6f);
        CHECK(sim.podStepOut(pawn) < 0.0f);
        waits.push_back(in->waitSteps);
    }
    std::sort(waits.begin(), waits.end());
    for (size_t i = 0; i < waits.size(); ++i) {
        const int gap = waits[i] - (i == 0 ? kPodHatchSteps : waits[i - 1]);
        CHECK(gap >= 30);
        CHECK(gap <= 90);
    }
    // Salvage only: the pod gives steel, components and copper.
    const Def& pod = sim.defs().get(podDef);
    CHECK(pod.number("costs.Steel") > 0.0);
    CHECK(pod.number("costs.ComponentIndustrial") > 0.0);
    CHECK(pod.number("costs.Copper") > 0.0);

    Snapshot snap;
    sim.writeSnapshot(snap);
    CHECK(snap.find(people[0])->inPod);

    // A save while they wait keeps them in their pods.
    {
        SaveLoadResult loaded = loadSim(saveSim(sim), magnetDefs());
        CHECK(loaded.error.empty());
        MP_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->things().registry().all_of<InPod>(people[1]));
        CHECK(loaded.sim->things().registry().get<InPod>(people[1]).waitSteps ==
              sim.things().registry().get<InPod>(people[1]).waitSteps);
    }

    int opened = 0;
    int exited = 0;
    for (int i = 0; i < waits.back() + kPodStepOutSteps + 10; ++i) {
        sim.step();
        for (const Event& e : sim.events()) {
            opened += e.type == EventType::PodOpened ? 1 : 0;
            exited += e.type == EventType::PodExited ? 1 : 0;
        }
        // Nobody works while still inside.
        for (const Entity pawn : people) {
            if (sim.things().registry().all_of<InPod>(pawn)) {
                const Worker* worker = sim.things().registry().try_get<Worker>(pawn);
                CHECK((worker == nullptr || worker->job.type == JobType::None));
            }
        }
    }
    CHECK(opened == 3);
    CHECK(exited == 3);
    for (const Entity pawn : people) {
        CHECK_FALSE(sim.things().registry().all_of<InPod>(pawn));
    }
    sim.writeSnapshot(snap);
    CHECK_FALSE(snap.find(people[0])->inPod);
}

TEST_CASE("Crash landing: the pods stand in one tidy row, solid with their ramps, and people walk down off the ramp") {
    SimSettings settings;
    settings.seed = 11;
    settings.mapSize = 128;
    settings.checkpointEvery = 0;
    settings.scenario = "CrashLanded";
    Sim sim(settings, magnetDefs());
    MP_REQUIRE(sim.setupErrors().empty());
    const entt::registry& reg = sim.things().registry();
    std::vector<std::pair<Entity, InPod>> podded;
    for (const auto [e, c] : reg.view<const Colonist>().each()) {
        (void)c;
        MP_REQUIRE(reg.all_of<InPod>(e));
        podded.emplace_back(e, reg.get<InPod>(e));
    }
    MP_REQUIRE(podded.size() == 3);
    std::sort(podded.begin(), podded.end(), [](const auto& a, const auto& b) { return a.second.exitX < b.second.exitX; });
    for (size_t i = 0; i < podded.size(); ++i) {
        const InPod& in = podded[i].second;
        // Same row, same facing (+y), evenly spaced.
        CHECK(in.exitY == doctest::Approx(podded[0].second.exitY));
        CHECK(reg.get<Footprint>(in.pod).rotation == Rot4::North);
        if (i > 0) {
            CHECK(in.exitX - podded[i - 1].second.exitX == doctest::Approx(static_cast<float>(kPodWidthCells + kPodGapCells)));
        }
        // The pod and its ramp are solid: the 2 x 4 cells behind the exit are blocked, the exit cell is open.
        const int footX = static_cast<int>(std::floor(in.exitX));
        const int footY = static_cast<int>(std::floor(in.exitY));
        for (int dy = 1; dy <= kPodDepthCells; ++dy) {
            CHECK_FALSE(sim.map().walkable(CellPos{footX, footY - dy, 0}));
            CHECK_FALSE(sim.map().walkable(CellPos{footX - 1, footY - dy, 0}));
        }
        CHECK(sim.map().walkable(CellPos{footX, footY, 0}));
    }
    // Drawn on the pod's floor inside, coming down the ramp, then on the ground.
    Snapshot snap;
    sim.writeSnapshot(snap);
    CHECK(snap.find(podded[0].first)->podLift == doctest::Approx(kPodFloorLift));
    for (int i = 0; i < 400 && reg.all_of<InPod>(podded[0].first); ++i) {
        sim.step();
    }
    CHECK_FALSE(reg.all_of<InPod>(podded[0].first));
    sim.writeSnapshot(snap);
    CHECK(snap.find(podded[0].first)->podLift == 0.0f);
    CHECK(podLiftAt(1.6f) > 0.0f);
    CHECK(podLiftAt(1.6f) < kPodFloorLift);
}

TEST_CASE("Crash landing: a starting colonist rerolled on the character screen keeps the pod and its wait") {
    SimSettings settings;
    settings.seed = 7;
    settings.mapSize = 128;
    settings.checkpointEvery = 0;
    settings.scenario = "CrashLanded";
    Sim sim(settings, magnetDefs());
    MP_REQUIRE(sim.setupErrors().empty());
    const std::vector<Entity> before = sim.startingColonistSlots();
    MP_REQUIRE(before.size() == 3);
    const InPod was = sim.things().registry().get<InPod>(before[2]);
    const Position seat = sim.things().registry().get<Position>(before[2]);
    sim.submit(RerollColonistCommand{2});
    sim.applyPregameCommands();
    CHECK(sim.time().steps == 0);
    const std::vector<Entity> after = sim.startingColonistSlots();
    MP_REQUIRE(after.size() == 3);
    Entity remade = kNoEntity;
    for (const Entity e : after) {
        if (std::find(before.begin(), before.end(), e) == before.end()) {
            remade = e;  // the one new colonist
        }
    }
    MP_REQUIRE(remade != kNoEntity);
    const InPod* now = sim.things().registry().try_get<InPod>(remade);
    MP_REQUIRE(now != nullptr);
    CHECK(now->pod == was.pod);
    CHECK(now->waitSteps == was.waitSteps);
    const Position& at = sim.things().registry().get<Position>(remade);
    CHECK(std::abs(at.x - seat.x) < 0.01f);
    CHECK(std::abs(at.y - seat.y) < 0.01f);
}
