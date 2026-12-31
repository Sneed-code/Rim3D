// Harpies', Serpentrix' and lizard-kin women's eggs (docs/design/egg-laying.md): when and where they are laid, what they are worth, and that nothing
// goes wrong when she is called away.
#include "ColonySim/Bills.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/EggLaying.h"
#include "ColonySim/EggPose.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/RestPose.h"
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

TEST_CASE("eggs: before going to sleep she lays one on her bed, looks, and carries it to the food store herself") {
    for (const char* lineage : {"Harpy", "Serpentrix", "LizardKin"}) {
        Sim sim = eggsSim();
        sim.submit(CreateStockpileCommand{CellRect{30, 30, 2, 2, 0}});
        const Entity who = eggsMother(sim, lineage);
        entt::registry& reg = sim.things().registry();
        reg.get<Needs>(who).rest = 0.2f;
        EGGS_REQUIRE(eggsUntil(sim, 200, [&] { return eggsJob(sim, who) == JobType::LayEgg; }));
        const CellPos at = reg.get<Worker>(who).job.cell;
        const Entity bed = sim.jobs().bedOf(who);
        CHECK(reg.get<Worker>(who).job.site == bed);
        CHECK(sim.map().buildingAt(at) == bed);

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
                if (sim.defs().get(v.def).defName() == "Egg" + std::string(lineage) && cellOf(reg.get<Position>(v.id)) == at) {
                    CHECK(v.z == doctest::Approx(sim.map().heightAt(v.x, v.y, 0) + 0.45f));  // on the mattress
                }
                if (v.id == who && v.eggPhase != 0) {
                    ordered = ordered && (v.eggPhase == last || v.eggPhase == last + 1);
                    last = v.eggPhase;
                    bareInTime = bareInTime && (v.eggBare || last == static_cast<uint8_t>(EggPhase::Undress) || last == static_cast<uint8_t>(EggPhase::Dress));
                }
                if (v.id == who && v.eggPhase == 0) {
                    bareInTime = bareInTime && !v.eggBare;
                }
                if (v.id == who && v.eggPhase != 0) {
                    CHECK(v.eggBed == bed);
                    CHECK(std::fabs(v.facingX) + std::fabs(v.facingY) == doctest::Approx(1.0f));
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

TEST_CASE("eggs: after waking she lays it, and with no store it goes on the floor beside the bed") {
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
    EGGS_REQUIRE(eggsUntil(sim, 300, [&] { return reg.all_of<Position>(egg) && sim.map().buildingAt(cellOf(reg.get<Position>(egg))) == kNoEntity; }));
    const CellPos lies = cellOf(reg.get<Position>(egg));
    CHECK(std::max(std::abs(lies.x - kEggsBed.x), std::abs(lies.y - kEggsBed.y)) <= 2);
    sim.stepMany(300);
    CHECK(lies == cellOf(reg.get<Position>(egg)));
    CHECK(eggsJob(sim, who) != JobType::LayEgg);
    CHECK(sim.stats().failedJobs == 0);
}

TEST_CASE("eggs: a due egg is held for days without harm, through work and a fight, until she wakes or goes to sleep") {
    Sim sim = eggsSim();
    const Entity who = eggsMother(sim, "Harpy");
    entt::registry& reg = sim.things().registry();
    reg.get<EggClock>(who).laidAt = sim.time().seconds - 30 * kSecondsPerDay;
    const size_t thoughts = sim.mood().thoughts(who, sim.time().seconds).size();
    bool laid = false;
    // Ten hours of the day awake.
    for (int i = 0; i < 10 * 60; ++i) {
        reg.get<Needs>(who).rest = 0.9f;
        reg.get<Needs>(who).food = 0.9f;
        sim.stepMany(60);
        laid = laid || eggsJob(sim, who) == JobType::LayEgg;
    }
    CHECK_FALSE(laid);
    CHECK(sim.mood().thoughts(who, sim.time().seconds).size() <= thoughts + 3);
    // Woken by a call to arms: not then, and not when the fight is over, but at the next bedtime.
    reg.get<EggClock>(who).wokeAt = sim.time().seconds;
    sim.submit(DraftCommand{who, true});
    for (int i = 0; i < 60; ++i) {
        reg.get<Needs>(who).rest = 0.9f;
        sim.stepMany(60);
        laid = laid || eggsJob(sim, who) == JobType::LayEgg;
    }
    sim.submit(DraftCommand{who, false});
    sim.stepMany(300);
    CHECK_FALSE(laid);
    CHECK(eggsJob(sim, who) != JobType::LayEgg);
    CHECK(sim.eggLaying().due(who));
    reg.get<Needs>(who).rest = 0.1f;
    CHECK(eggsUntil(sim, 600, [&] { return eggsJob(sim, who) == JobType::LayEgg; }));
}

TEST_CASE("eggs: on every bed and either way round she squats at the foot of her own side; a bunk or a fallen bed is no place for it") {
    for (const char* def : {"Bed", "DoubleBed", "RoyalBed", "HospitalBed", "Bedroll", "DoubleBedroll", "TW_BedClan", "SS_MedBed", "SS_Berth"}) {
        for (const Rot4 turned : {Rot4::North, Rot4::East, Rot4::South, Rot4::West}) {
            CAPTURE(def);
            CAPTURE(static_cast<int>(turned));
            Sim sim = eggsSim();
            entt::registry& reg = sim.things().registry();
            const Entity bed = sim.things().spawn(def, kEggsBed, 1, turned);
            const Entity who = eggsPerson(sim, "Harpy", true, CellPos{24, 24, 0});
            std::string error;
            EGGS_REQUIRE(bed != kNoEntity && sim.jobs().assignBed(bed, who, error));
            EggClock clock;
            clock.laidAt = sim.time().seconds - 6 * kSecondsPerDay;
            clock.wokeAt = sim.time().seconds;
            reg.emplace_or_replace<EggClock>(who, clock);
            EGGS_REQUIRE(eggsUntil(sim, 60, [&] { return eggsJob(sim, who) == JobType::LayEgg; }));
            const Job& job = reg.get<Worker>(who).job;
            const bool bunk = std::string(def) == "SS_Berth";
            CHECK((job.site == bed) == !bunk);
            CHECK((sim.map().buildingAt(job.cell) == bed) == !bunk);
            float x = 0.0f;
            float y = 0.0f;
            CHECK(sim.eggLaying().faces(job, x, y) == !bunk);
            if (!bunk) {
                const Footprint& foot = reg.get<Footprint>(bed);
                float across = 0.0f;
                float along = 0.0f;
                footprintLocal(foot.rect(), foot.sizeX, foot.sizeY, foot.rotation, static_cast<float>(job.cell.x) + 0.5f, static_cast<float>(job.cell.y) + 0.5f, across, along);
                CHECK(along == doctest::Approx(1.5f));  // the pillow is at y 0
                // The way she faces is up the bed: the next cell that way is still on it.
                CHECK(foot.rect().contains(CellPos{job.cell.x + static_cast<int>(std::lround(x)), job.cell.y + static_cast<int>(std::lround(y)), 0}));
            }
        }
    }
}

TEST_CASE("eggs: called away before it is out there is none, and she holds it till the next waking; after it, the egg is there") {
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
            sim.stepMany(3600);
            CHECK(eggsFind(sim, "EggHarpy") == kNoEntity);  // she holds it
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

TEST_CASE("eggs: under a canopy she stays bent below it, and a bed's model says how high its bedding is and what hangs over it") {
    EggPoseIn in;
    in.legs = 1.16f;
    in.shin = 1.109f;
    const auto headTop = [&in](const FlightPose& pose) {
        PoseVec at = pose.hips;
        for (int i = 1; i <= 5; ++i) {
            const PoseTurn& t = pose.bone[static_cast<size_t>(i - 1)];
            const PoseVec& up = FlightPoser::jointAtRest(i);
            const PoseVec& low = FlightPoser::jointAtRest(i - 1);
            at.z += t.turn(PoseVec{up.x - low.x, up.y - low.y, up.z - low.z}).z;
        }
        return at.z + pose.bone[5].turn(PoseVec{0.0f, 0.0f, 0.19f}).z;
    };
    for (const float room : {1.9f, 1.5f, 1.35f, 1.25f}) {
        in.room = room;
        float highest = 0.0f;
        for (size_t p = 1; p < kEggPhases; ++p) {
            for (float share = 0.0f; share < 1.0f; share += 0.02f) {
                FlightPose pose;
                EggLook look;
                in.phase = static_cast<EggPhase>(p);
                in.share = share;
                eggPose(in, pose, look);
                highest = std::max(highest, headTop(pose));
            }
        }
        CAPTURE(room);
        CHECK(highest < room + 0.02f);
        if (room >= 1.9f) {
            CHECK(highest > 1.6f);  // room enough: upright
        }
    }

    SeatShape bed;
    bed.start(-0.5f, -1.0f, 0.5f, 1.0f);
    const auto sheet = [&bed](float z) {
        bed.triangle(PoseVec{-0.5f, -1.0f, z}, PoseVec{0.5f, -1.0f, z}, PoseVec{0.5f, 1.0f, z});
        bed.triangle(PoseVec{-0.5f, -1.0f, z}, PoseVec{0.5f, 1.0f, z}, PoseVec{-0.5f, 1.0f, z});
    };
    sheet(0.3f);
    CHECK(bed.roofAt(0.1f, 0.4f, 0.2f) == 0.0f);
    sheet(0.55f);
    sheet(1.8f);
    bed.triangle(PoseVec{0.1f, 0.4f, 0.0f}, PoseVec{0.1f, 0.4f, 1.05f}, PoseVec{0.12f, 0.4f, 1.05f});  // a post
    CHECK(bed.lyingAt(0.1f, 0.4f, 0.08f) == doctest::Approx(0.55f));
    CHECK(bed.roofAt(0.1f, 0.4f, 0.2f) == doctest::Approx(1.8f));
    CHECK(bed.lyingAt(3.0f, 0.4f, 0.08f) == 0.0f);
}

TEST_CASE("eggs: on a bed a bird's feet point straight on, a person's stay as they are") {
    EggPoseIn in;
    in.phase = EggPhase::Strain;
    in.share = 0.5f;
    in.legs = 1.16f;
    in.shin = 1.109f;
    for (const bool human : {false, true}) {
        FlightPose ground;
        FlightPose bed;
        EggLook look;
        in.human = human;
        in.onBed = false;
        eggPose(in, ground, look);
        in.onBed = true;
        eggPose(in, bed, look);
        for (const PoseBone foot : {PoseBone::ThighL, PoseBone::ThighR}) {
            const size_t f = static_cast<size_t>(foot) + 2;
            const float turned = std::fabs(bed.bone[f].turn(PoseVec{0.0f, -1.0f, 0.0f}).x);
            const float before = std::fabs(ground.bone[f].turn(PoseVec{0.0f, -1.0f, 0.0f}).x);
            CHECK(before > 0.3f);
            CHECK(turned == doctest::Approx(human ? before : 0.042f).epsilon(0.05));
        }
        CHECK(bed.hips.z == ground.hips.z);
    }
}

TEST_CASE("eggs: stepping onto a bed of any height and off it, the feet stay out of it and the body doesn't jump") {
    for (const float rise : {0.08f, 0.36f, 0.45f, 0.65f, 0.76f}) {
        for (const bool down : {false, true}) {
            for (const float legs : {0.9f, 1.0f, 1.16f}) {
                CAPTURE(rise);
                CAPTURE(down);
                CAPTURE(legs);
                EggPoseIn in;
                in.legs = legs;
                in.shin = legs > 1.1f ? 1.109f : 1.0f;
                in.human = legs <= 1.0f;
                EggStep step;
                step.rise = rise;
                step.down = down;
                FlightPose pose;
                FlightPose before;
                float turned = 0.0f;
                float through = 0.0f;
                float liftBefore = 0.0f;
                float rose = 0.0f;
                constexpr float kWay = 1.2f / 60.0f;  // metres a frame at a walk
                bool first = true;
                for (float at = -eggStepBefore(rise); at <= kEggStepReach; at += kWay) {
                    step.at = at;
                    eggStepPose(in, step, pose);
                    const float lift = eggStepLift(step);
                    for (const PoseVec& foot : pose.foot) {
                        // The sole reaches 6 cm behind the ankle and 18 cm before it.
                        const float over = at - (foot.y + 0.0271f) * (down ? -1.0f : 1.0f);
                        const float inmost = over + (down ? 0.06f : 0.18f);
                        const float sole = foot.z - 0.0668f + lift;
                        through = std::max(through, (inmost > 0.0f ? rise : 0.0f) - sole);
                    }
                    if (!first) {
                        rose = std::max(rose, std::fabs(lift - liftBefore));
                        for (size_t b = 0; b < pose.bone.size(); ++b) {
                            const PoseTurn& m = pose.bone[b];
                            const PoseTurn& n = before.bone[b];
                            turned = std::max(turned, 2.0f * std::acos(std::min(1.0f, std::fabs(m.x * n.x + m.y * n.y + m.z * n.z + m.w * n.w))));
                        }
                    }
                    first = false;
                    before = pose;
                    liftBefore = lift;
                }
                CHECK(eggStepLift(step) == doctest::Approx(rise));
                CHECK(through < 0.03f);
                CHECK(turned < 0.32f);
                CHECK(rose < 0.08f);
            }
        }
    }
}
