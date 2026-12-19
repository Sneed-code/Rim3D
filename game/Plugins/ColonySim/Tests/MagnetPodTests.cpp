#include "doctest.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Landings.h"
#include "ColonySim/Magnet.h"
#include "ColonySim/Solids.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <set>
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
        // The colonist sits in the pod (the back half of its footprint), its ramp's foot ahead, off the footprint.
        const Position& pod = sim.things().registry().get<Position>(in->pod);
        const Position& me = sim.things().registry().get<Position>(pawn);
        const CellRect rect = sim.things().registry().get<Footprint>(in->pod).rect();
        CHECK(rect.contains(cellOf(me)));
        CHECK_FALSE(rect.contains(cellOf(Position{in->exitX, in->exitY, 0})));
        CHECK(std::hypot(in->exitX - pod.x, in->exitY - pod.y) > 1.5f);
        CHECK(std::hypot(me.x - pod.x, me.y - pod.y) < std::hypot(in->exitX - pod.x, in->exitY - pod.y));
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

TEST_CASE("Crash landing: the pods scatter facing every way, people walk up and down their ramps") {
    int turnsSeen = 0;
    for (uint64_t seed : {11ULL, 12ULL, 13ULL, 14ULL}) {
        SimSettings settings;
        settings.seed = seed;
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
        std::set<float> exitYs;
        for (const auto& [pawn, in] : podded) {
            const Footprint& fp = reg.get<Footprint>(in.pod);
            turnsSeen |= 1 << static_cast<int>(fp.rotation);
            exitYs.insert(in.exitY);
            const CellRect rect = fp.rect();
            // The back row is solid; the pod's inside and the ramp are open to walk; the ramp's foot is open ground.
            for (int lx = 0; lx < 2; ++lx) {
                CHECK_FALSE(sim.map().walkable(footprintCell(rect, 2, 4, fp.rotation, lx, 0)));
                for (int ly = 1; ly < 4; ++ly) {
                    CHECK(sim.map().walkable(footprintCell(rect, 2, 4, fp.rotation, lx, ly)));
                }
            }
            const CellPos foot{static_cast<int>(std::floor(in.exitX)), static_cast<int>(std::floor(in.exitY)), 0};
            CHECK_FALSE(rect.contains(foot));
            CHECK(sim.map().walkable(foot));
            // Seated inside, on the pod's floor; the hatch faces the ramp's foot.
            const Position& me = reg.get<Position>(pawn);
            CHECK(rect.contains(cellOf(me)));
            // (Its real floor, measured from the model: solids.md "Walk-in models"; kPodFloorLift is only the unmeasured guess.)
            const float floorLift = walkLiftAt(sim.map(), sim.things(), sim.defs(), me.x, me.y, 0);
            CHECK(floorLift > 0.05f);
            CHECK(floorLift <= kSolidStepOverM + 0.05f);
            CHECK(walkLiftAt(sim.map(), sim.things(), sim.defs(), in.exitX, in.exitY, 0) == 0.0f);
        }
        // Not a tidy row: the ramps' feet are not all on one line.
        CHECK(exitYs.size() > 1);
        // Gaps: no two footprints touch.
        for (size_t i = 0; i < podded.size(); ++i) {
            for (size_t j = i + 1; j < podded.size(); ++j) {
                const CellRect a = reg.get<Footprint>(podded[i].second.pod).rect();
                const CellRect b = reg.get<Footprint>(podded[j].second.pod).rect();
                const bool apart = a.minX + a.sizeX + 2 <= b.minX || b.minX + b.sizeX + 2 <= a.minX || a.minY + a.sizeY + 2 <= b.minY ||
                                   b.minY + b.sizeY + 2 <= a.minY;
                CHECK(apart);
            }
        }
        // Down the ramp and off its foot: drawn on the floor, then partway down the slope, then on the ground.
        Snapshot snap;
        sim.writeSnapshot(snap);
        const Position& seat0 = reg.get<Position>(podded[0].first);
        const float floor0 = walkLiftAt(sim.map(), sim.things(), sim.defs(), seat0.x, seat0.y, 0);
        CHECK(snap.find(podded[0].first)->podLift == doctest::Approx(floor0));
        float midway = -1.0f;
        for (int i = 0; i < 400 && reg.all_of<InPod>(podded[0].first); ++i) {
            sim.step();
            sim.writeSnapshot(snap);
            const float lift = snap.find(podded[0].first)->podLift;
            if (lift > 0.0f && lift < floor0 * 0.9f) {
                midway = lift;
            }
        }
        CHECK(midway > 0.0f);
        CHECK_FALSE(reg.all_of<InPod>(podded[0].first));
        sim.writeSnapshot(snap);
        CHECK(snap.find(podded[0].first)->podLift == 0.0f);
    }
    // Over a few landings, pods have faced at least three different ways.
    CHECK(((turnsSeen & 1) + ((turnsSeen >> 1) & 1) + ((turnsSeen >> 2) & 1) + ((turnsSeen >> 3) & 1)) >= 3);
}

TEST_CASE("Landings: a building's own frame turns the way the game draws it") {
    const CellRect north = footprintRect(CellPos{10, 20, 0}, 2, 4, Rot4::North);
    float x = 0.0f;
    float y = 0.0f;
    footprintPoint(north, 2, 4, Rot4::North, 1.0f, 4.35f, x, y);
    CHECK(x == doctest::Approx(11.0f));
    CHECK(y == doctest::Approx(24.35f));
    // East: a quarter turn, the front (+y) now facing -x.
    const CellRect east = footprintRect(CellPos{10, 20, 0}, 2, 4, Rot4::East);
    footprintPoint(east, 2, 4, Rot4::East, 1.0f, 4.0f, x, y);
    CHECK(x == doctest::Approx(10.0f));
    CHECK(y == doctest::Approx(21.0f));
    for (Rot4 rot : {Rot4::North, Rot4::East, Rot4::South, Rot4::West}) {
        const CellRect r = footprintRect(CellPos{3, 5, 0}, 2, 4, rot);
        for (int ly = 0; ly < 4; ++ly) {
            for (int lx = 0; lx < 2; ++lx) {
                CHECK(r.contains(footprintCell(r, 2, 4, rot, lx, ly)));
                float px = 0.0f;
                float py = 0.0f;
                footprintPoint(r, 2, 4, rot, static_cast<float>(lx) + 0.3f, static_cast<float>(ly) + 0.6f, px, py);
                float bx = 0.0f;
                float by = 0.0f;
                footprintLocal(r, 2, 4, rot, px, py, bx, by);
                CHECK(bx == doctest::Approx(static_cast<float>(lx) + 0.3f));
                CHECK(by == doctest::Approx(static_cast<float>(ly) + 0.6f));
            }
        }
    }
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
