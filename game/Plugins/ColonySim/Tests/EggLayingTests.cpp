// Harpies', Serpentrix' and lizard-kin women's eggs (docs/design/egg-laying.md): when and where they are laid, what they are worth, and that nothing
// goes wrong when she is called away.
#include "ColonySim/Bills.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/EggLaying.h"
#include "ColonySim/EggPose.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define EGGS_REQUIRE(...)                                   \
    do {                                                    \
        const bool eggsOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(eggsOk, #__VA_ARGS__);                \
        if (!eggsOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> eggsDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        CHECK(DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors));
        return db;
    }();
    return defs;
}

constexpr CellPos kEggsBed{20, 20, 0};

Entity eggsSpawn(Sim& sim, const std::string& def, CellPos cell, int count = 1) {
    sim.submit(SpawnThingCommand{def, cell, count});
    sim.step();
    for (const Event& e : sim.events()) {
        if (e.type == EventType::ThingSpawned && e.cell == cell && sim.defs().get(e.def).defName() == def) {
            return e.thing;
        }
    }
    return kNoEntity;
}

Entity eggsPerson(Sim& sim, const char* lineage, bool female, CellPos cell) {
    const Entity e = eggsSpawn(sim, "Human", cell);
    if (e == kNoEntity) {
        return e;
    }
    entt::registry& reg = sim.things().registry();
    Colonist& who = reg.get_or_emplace<Colonist>(e);
    who.female = female;
    who.age = 25;
    reg.get_or_emplace<PawnLooks>(e).female = female;
    (void)reg.get_or_emplace<Mood>(e);
    sim.submit(SetLineageCommand{e, lineage});
    sim.step();
    return e;
}

// She has a bed, is well fed, and the next egg is due.
Entity eggsMother(Sim& sim, const char* lineage) {
    const Entity bed = eggsSpawn(sim, "Bed", kEggsBed);
    const Entity who = eggsPerson(sim, lineage, true, CellPos{24, 20, 0});
    std::string error;
    CHECK(sim.jobs().assignBed(bed, who, error));
    entt::registry& reg = sim.things().registry();
    reg.get<Needs>(who).food = 1.0f;
    EggClock clock;
    clock.laidAt = sim.time().seconds - 5 * kSecondsPerDay - 10;
    reg.emplace_or_replace<EggClock>(who, clock);
    return who;
}

JobType eggsJob(const Sim& sim, Entity who) { return sim.things().registry().get<Worker>(who).job.type; }

template <typename F>
bool eggsUntil(Sim& sim, int limit, F done) {
    for (int i = 0; i < limit && !done(); ++i) {
        sim.step();
    }
    return done();
}

Entity eggsFind(const Sim& sim, const char* def) {
    const DefId id = sim.defs().idOf("Things", def);
    for (const auto [e, thing] : sim.things().registry().view<const Thing>().each()) {
        if (thing.def == id) {
            return e;
        }
    }
    return kNoEntity;
}

Sim eggsSim() { return Sim(SimSettings{5, 48, 0, 0, true}, eggsDefs()); }

}  // namespace

TEST_CASE("eggs: an egg feeds as much as twelve hen's eggs, and only grown women of the three races lay one") {
    Sim sim = eggsSim();
    const DefDatabase& defs = sim.defs();
    const double hen = defs.get(defs.idOf("Things", "EggChickenUnfertilized")).number("stats.nutrition");
    for (const char* egg : {"EggHarpy", "EggSerpentrix", "EggLizardKin"}) {
        CHECK(defs.get(defs.idOf("Things", egg)).number("stats.nutrition") == doctest::Approx(12.0 * hen));
        CHECK_FALSE(defs.get(defs.idOf("Things", egg)).has("hatches"));
    }
    const EggLaying& eggs = sim.eggLaying();
    const Entity harpy = eggsPerson(sim, "Harpy", true, CellPos{10, 10, 0});
    const Entity snake = eggsPerson(sim, "Serpentrix", true, CellPos{12, 10, 0});
    const Entity he = eggsPerson(sim, "Serpentrix", false, CellPos{14, 10, 0});
    const Entity buteos = eggsPerson(sim, "Buteos", true, CellPos{16, 10, 0});
    EGGS_REQUIRE(eggs.specOf(harpy) != nullptr && eggs.specOf(snake) != nullptr);
    CHECK(defs.get(eggs.specOf(harpy)->thing).defName() == "EggHarpy");
    CHECK(defs.get(eggs.specOf(snake)->thing).defName() == "EggSerpentrix");
    const Entity lizard = eggsPerson(sim, "LizardKin", true, CellPos{18, 10, 0});
    const Entity lizardMan = eggsPerson(sim, "LizardKin", false, CellPos{20, 10, 0});
    EGGS_REQUIRE(eggs.specOf(lizard) != nullptr);
    CHECK(defs.get(eggs.specOf(lizard)->thing).defName() == "EggLizardKin");
    CHECK(eggs.specOf(lizardMan) == nullptr);
    CHECK(eggs.specOf(harpy)->intervalSeconds == 5 * kSecondsPerDay);
    CHECK(eggs.specOf(he) == nullptr);
    CHECK(eggs.specOf(buteos) == nullptr);
    sim.things().registry().get<Colonist>(harpy).age = kAdultAge - 1;
    CHECK(eggs.specOf(harpy) == nullptr);
}

TEST_CASE("eggs: before going to bed she lays one beside it, looks, and carries it to the food store herself") {
    for (const char* lineage : {"Harpy", "Serpentrix", "LizardKin"}) {
        Sim sim = eggsSim();
        sim.submit(CreateStockpileCommand{CellRect{30, 30, 2, 2, 0}});
        const Entity who = eggsMother(sim, lineage);
        entt::registry& reg = sim.things().registry();
        reg.get<Needs>(who).rest = 0.2f;
        EGGS_REQUIRE(eggsUntil(sim, 200, [&] { return eggsJob(sim, who) == JobType::LayEgg; }));
        const CellPos at = reg.get<Worker>(who).job.cell;
        CHECK(std::max(std::abs(at.x - kEggsBed.x), std::abs(at.y - kEggsBed.y)) <= 2);

        // The parts come in order, and the egg is there from the drop on, not before.
        Snapshot shot;
        uint8_t last = 0;
        bool ordered = true;
        bool eggInTime = true;
        bool bareInTime = true;
        int pushes = 0;
        const bool done = eggsUntil(sim, 3000, [&] {
            sim.writeSnapshot(shot);
            for (const Event& e : sim.events()) {
                pushes += e.type == EventType::EggStrain && e.thing == who ? 1 : 0;
            }
            for (const ThingView& v : shot.things) {
                if (v.id == who && v.eggPhase != 0) {
                    ordered = ordered && (v.eggPhase == last || v.eggPhase == last + 1);
                    last = v.eggPhase;
                    bareInTime = bareInTime && (v.eggBare || last == static_cast<uint8_t>(EggPhase::Undress) || last == static_cast<uint8_t>(EggPhase::Dress));
                }
                if (v.id == who && v.eggPhase == 0) {
                    bareInTime = bareInTime && !v.eggBare;
                }
                if (v.id == who && v.eggPhase != 0) {
                    if (v.eggShare > 0.02f) {
                        eggInTime = eggInTime && (v.egg != kNoEntity) == (v.eggPhase >= static_cast<uint8_t>(EggPhase::Drop));
                    }
                }
            }
            return last != 0 && eggsJob(sim, who) != JobType::LayEgg;
        });
        EGGS_REQUIRE(done);
        CHECK(ordered);
        CHECK(eggInTime);
        CHECK(bareInTime);
        CHECK(pushes == kEggPushes);
        CHECK(last == static_cast<uint8_t>(EggPhase::Dress));
        const Entity egg = eggsFind(sim, ("Egg" + std::string(lineage)).c_str());
        EGGS_REQUIRE(egg != kNoEntity);

        // Straight to the store with it, although she is tired; then to bed.
        EGGS_REQUIRE(eggsUntil(sim, 30, [&] { return eggsJob(sim, who) == JobType::HaulToCell; }));
        CHECK(reg.get<Worker>(who).job.thing == egg);
        EGGS_REQUIRE(eggsUntil(sim, 400, [&] { return eggsJob(sim, who) == JobType::LayDown; }));
        const CellPos lies = cellOf(reg.get<Position>(egg));
        CHECK(CellRect{30, 30, 2, 2, 0}.contains(lies));
        CHECK_FALSE(sim.eggLaying().due(who));
        CHECK(sim.stats().failedJobs == 0);
        const auto thoughts = sim.mood().thoughts(who, sim.time().seconds);
        CHECK(std::any_of(thoughts.begin(), thoughts.end(), [](const ThoughtView& t) { return t.label == "laid an egg"; }));
    }
}

TEST_CASE("eggs: after waking she lays it, and with no store it stays where it is") {
    Sim sim = eggsSim();
    const Entity who = eggsMother(sim, "Harpy");
    entt::registry& reg = sim.things().registry();
    reg.get<Needs>(who).rest = 1.0f;
    sim.stepMany(120);
    CHECK(eggsJob(sim, who) != JobType::LayEgg);  // wide awake, some time in the day: it waits
    reg.get<EggClock>(who).wokeAt = sim.time().seconds;
    EGGS_REQUIRE(eggsUntil(sim, 200, [&] { return eggsJob(sim, who) == JobType::LayEgg; }));
    EGGS_REQUIRE(eggsUntil(sim, 2000, [&] { return eggsJob(sim, who) != JobType::LayEgg; }));
    const Entity egg = eggsFind(sim, "EggHarpy");
    EGGS_REQUIRE(egg != kNoEntity);
    const CellPos lies = cellOf(reg.get<Position>(egg));
    sim.stepMany(300);
    CHECK(lies == cellOf(reg.get<Position>(egg)));
    CHECK(eggsJob(sim, who) != JobType::LayEgg);
}

TEST_CASE("eggs: called away before it is out there is none, and she tries again; after it, the egg is there") {
    for (const EggPhase when : {EggPhase::Strain, EggPhase::Look}) {
        Sim sim = eggsSim();
        const Entity who = eggsMother(sim, "Harpy");
        entt::registry& reg = sim.things().registry();
        reg.get<EggClock>(who).wokeAt = sim.time().seconds;
        EGGS_REQUIRE(eggsUntil(sim, 2000, [&] {
            float share = 0.0f;
            return sim.eggLaying().phase(reg.get<Worker>(who).job, share) == when;
        }));
        sim.submit(DraftCommand{who, true});
        sim.stepMany(5);
        CHECK(eggsJob(sim, who) != JobType::LayEgg);
        CHECK((eggsFind(sim, "EggHarpy") != kNoEntity) == (when == EggPhase::Look));
        CHECK(sim.eggLaying().due(who) == (when == EggPhase::Strain));
        sim.submit(DraftCommand{who, false});
        sim.stepMany(5);
        if (when == EggPhase::Strain) {
            CHECK(eggsJob(sim, who) != JobType::LayEgg);  // not at once
            sim.stepMany(3600);
            reg.get<EggClock>(who).wokeAt = sim.time().seconds;
            CHECK(eggsUntil(sim, 2000, [&] { return eggsFind(sim, "EggHarpy") != kNoEntity; }));
        }
    }
}

TEST_CASE("eggs: without a bed she finds a quiet place near by, and a save in the middle goes on the same") {
    Sim sim = eggsSim();
    const Entity who = eggsPerson(sim, "Serpentrix", true, CellPos{24, 24, 0});
    entt::registry& reg = sim.things().registry();
    reg.get<Needs>(who).food = 1.0f;
    EggClock clock;
    clock.laidAt = sim.time().seconds - 5 * kSecondsPerDay - 10;
    clock.wokeAt = sim.time().seconds;
    reg.emplace_or_replace<EggClock>(who, clock);
    EGGS_REQUIRE(eggsUntil(sim, 2000, [&] {
        float share = 0.0f;
        return sim.eggLaying().phase(reg.get<Worker>(who).job, share) == EggPhase::Strain;
    }));
    CHECK(reg.get<Worker>(who).job.site == kNoEntity);
    const std::vector<uint8_t> bytes = saveSim(sim);
    const SaveLoadResult back = loadSim(bytes, eggsDefs());
    Sim* loaded = back.sim.get();
    CHECK_MESSAGE(loaded != nullptr, back.error);
    if (loaded != nullptr) {
        sim.stepMany(900);
        loaded->stepMany(900);
        CHECK(sim.stateHash() == loaded->stateHash());
        CHECK(eggsFind(*loaded, "EggSerpentrix") != kNoEntity);
    }
}

TEST_CASE("eggs: a cook makes six simple meals of one, not one") {
    Sim sim = eggsSim();
    const BillSystem& bills = sim.jobs().bills();
    const DefDatabase& defs = sim.defs();
    const Recipe* simple = bills.recipe(defs.idOf("Recipes", "CookMealSimple"));
    const Recipe* fine = bills.recipe(defs.idOf("Recipes", "CookMealFine"));
    EGGS_REQUIRE(simple != nullptr && fine != nullptr);
    const DefId egg = defs.idOf("Things", "EggHarpy");
    CHECK(bills.batches(*simple, {BillUsed{egg, 1}}) == 6);
    CHECK(bills.batches(*simple, {BillUsed{defs.idOf("Things", "RawBerries"), 10}}) == 1);
    CHECK(bills.batches(*simple, {}) == 1);
    CHECK(bills.batches(*fine, {BillUsed{egg, 1}}) == 1);
}

TEST_CASE("eggs: her body moves without a jump from the first bend to the last, feet flat on the ground") {
    const EggLayingRules rules = EggLayingRules::read(*eggsDefs());
    for (const float legs : {0.9f, 1.0f, 1.16f}) {
        EggPoseIn in;
        in.legs = legs;
        in.shin = legs > 1.1f ? 1.109f : 1.0f;
        in.human = legs <= 1.0f;
        FlightPose pose;
        FlightPose before;
        EggLook look;
        bool first = true;
        float turned = 0.0f;
        float sank = 0.0f;
        float lowest = 9.0f;
        constexpr float kFrame = 1.0f / 60.0f;
        float time = 0.0f;
        for (size_t p = 1; p < kEggPhases; ++p) {
            in.phase = static_cast<EggPhase>(p);
            const float seconds = rules.seconds[p];
            for (float t = 0.0f; t < seconds; t += kFrame) {
                in.share = t / seconds;
                in.time = time;
                time += kFrame;
                eggPose(in, pose, look);
                lowest = std::min(lowest, pose.hips.z);
                for (const PoseTurn& b : pose.bone) {
                    CHECK(std::fabs(b.x * b.x + b.y * b.y + b.z * b.z + b.w * b.w - 1.0f) < 1e-3f);
                }
                if (!first) {
                    sank = std::max(sank, std::fabs(pose.hips.z - before.hips.z));
                    for (size_t b = 0; b < pose.bone.size(); ++b) {
                        const PoseTurn& m = pose.bone[b];
                        const PoseTurn& n = before.bone[b];
                        turned = std::max(turned, 2.0f * std::acos(std::min(1.0f, std::fabs(m.x * n.x + m.y * n.y + m.z * n.z + m.w * n.w))));
                    }
                }
                first = false;
                before = pose;
            }
        }
        CHECK(turned < 0.16f);  // radians in a sixtieth of a second
        CHECK(sank < 0.03f);
        CHECK(lowest > 0.15f);
        CHECK(lowest < 0.45f);
        PoseVec at;
        PoseVec speed;
        eggStart(in, at, speed);
        CHECK(at.z > 0.08f);
        CHECK(at.z < 0.35f);
    }
}
