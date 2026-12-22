// Body zones (docs/design/body-health.md): sneed's head, torso, arm and leg hit points, downing, unconsciousness,
// bleeding by zone and the 3000 blood store, on the game's real Human body.
#include "ColonySim/Apparel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Patch.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Save.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> zoneTestDefs() {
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

// The game's defs with the outright-kill rule off (zones.dismember.outrightKill 0): for the tests of the overkill pile
// on bodies killed by a blow that took nothing off, as a pawn downed first and then killed is.
std::shared_ptr<const DefDatabase> zoneTestPileDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        namespace fs = std::filesystem;
        const fs::path root = fs::path(COLONY_DATA_DIR);
        std::vector<fs::path> files;
        for (const auto& entry : fs::recursive_directory_iterator(root / "defs")) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        std::vector<DefSource> sources;
        for (const fs::path& file : files) {
            std::ifstream in(file, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            std::string body = text.str();
            if (file.filename() == "Rules.json") {
                const std::string from = "\"outrightKill\": 1";
                const size_t at = body.find(from);
                CHECK(at != std::string::npos);
                if (at != std::string::npos) {
                    body.replace(at, from.size(), "\"outrightKill\": 0");
                }
            }
            sources.push_back(DefSource{file.parent_path().filename().string(), file.filename().string(), body});
        }
        std::ifstream tuningFile(root / "tuning.json", std::ios::binary);
        std::stringstream tuning;
        tuning << tuningFile.rdbuf();
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::build(sources, tuning.str(), *db, errors);
        for (const std::string& e : errors) {
            MESSAGE(e);
        }
        return db;
    }();
    return defs;
}

std::unique_ptr<Sim> zoneTestSim(bool outright = true) {
    SimSettings settings;
    settings.seed = 11;
    settings.mapSize = 64;
    settings.flatMap = true;
    settings.pawns = 0;
    settings.items = 0;
    return std::make_unique<Sim>(settings, outright ? zoneTestDefs() : zoneTestPileDefs());
}

// A parka keeps the weather off (C15).
// `held`: under the player's hand, so the AI doesn't patch it (part B) and a test can watch it bleed.
Entity zoneTestPawn(Sim& sim, int x = 10, int y = 10, bool held = false) {
    const Entity pawn = sim.things().spawn("Human", CellPos{x, y, 0});
    if (held) {
        sim.things().registry().emplace<Colonist>(pawn);
        sim.jobs().addWorker(pawn);
        sim.things().registry().emplace<PlayerControl>(pawn);
    }
    std::string why;
    const Entity parka =
        sim.apparel().make(sim.defs().idOf("Things", "Apparel_Parka"), sim.defs().idOf("Things", "Cloth"), -1, CellPos{x, y, 0}, &why);
    sim.apparel().putOn(pawn, parka, why);
    return pawn;
}

int zoneTestPart(const Sim& sim, Entity pawn, const std::string& label) {
    const std::vector<std::string> labels = sim.health().partLabels(sim.things().registry().get<Thing>(pawn).def);
    for (size_t i = 0; i < labels.size(); ++i) {
        if (labels[i] == label) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool zoneTestHit(Sim& sim, Entity pawn, const char* type, float amount, const std::string& label) {
    Rng rng(5);
    const int part = zoneTestPart(sim, pawn, label);
    return part >= 0 && sim.health().applyDamage(pawn, sim.health().damageTypeId(type), amount, part, rng);
}

// A bullet or blow on exactly that part, as combat lands one (applyHit), which a dead body still takes.
bool zoneTestCorpseHit(Sim& sim, Entity pawn, const char* type, float amount, const std::string& label) {
    const int part = zoneTestPart(sim, pawn, label);
    return part >= 0 && sim.health().applyHit(pawn, sim.health().damageTypeId(type), amount, part);
}

// The zone of that name, the first if there are two (the left arm, the left leg).
int zoneTestZone(const Sim& sim, Entity pawn, const std::string& name, int nth = 0) {
    const std::vector<std::string> names = sim.health().zoneNames(pawn);
    for (size_t i = 0; i < names.size(); ++i) {
        if (names[i] == name && nth-- == 0) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

const Health& zoneTestHealth(const Sim& sim, Entity pawn) { return sim.things().registry().get<Health>(pawn); }

void zoneTestRun(Sim& sim, int steps) {
    for (int i = 0; i < steps; ++i) {
        sim.step();
    }
}

}  // namespace

TEST_CASE("Body zones: a person has a head, a torso, two arms and two legs, with sneed's hit points") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim);
    std::vector<std::string> names = sim->health().zoneNames(pawn);
    std::sort(names.begin(), names.end());
    CHECK(names == std::vector<std::string>{"Arm", "Arm", "Head", "Leg", "Leg", "Torso"});
    // Each zone's root has the zone's hit points; the parts in it are scaled the same way, organs too.
    CHECK(sim->health().partMaxHitPoints(pawn, zoneTestPart(*sim, pawn, "torso")) == doctest::Approx(100.0f));
    CHECK(sim->health().partMaxHitPoints(pawn, zoneTestPart(*sim, pawn, "neck")) == doctest::Approx(50.0f));
    CHECK(sim->health().partMaxHitPoints(pawn, zoneTestPart(*sim, pawn, "left shoulder")) == doctest::Approx(50.0f));
    CHECK(sim->health().partMaxHitPoints(pawn, zoneTestPart(*sim, pawn, "left leg")) == doctest::Approx(75.0f));
    CHECK(sim->health().partMaxHitPoints(pawn, zoneTestPart(*sim, pawn, "heart")) == doctest::Approx(15.0f * 2.5f));
    for (size_t z = 0; z < names.size(); ++z) {
        CHECK(sim->health().zoneHealth(pawn, static_cast<int>(z)) == 1.0f);
    }
    CHECK(sim->health().blood(pawn) == doctest::Approx(3000.0f));
    CHECK_FALSE(sim->health().unconscious(pawn));
    // Each part knows its zone, the left arm and leg before the right (Unreal shows a hit on the zone it landed in).
    const std::vector<std::string> order = sim->health().zoneNames(pawn);
    const int leftArm = sim->health().partZone(pawn, zoneTestPart(*sim, pawn, "left shoulder"));
    const int rightArm = sim->health().partZone(pawn, zoneTestPart(*sim, pawn, "right shoulder"));
    const int leftLeg = sim->health().partZone(pawn, zoneTestPart(*sim, pawn, "left leg"));
    const int rightLeg = sim->health().partZone(pawn, zoneTestPart(*sim, pawn, "right leg"));
    CHECK(leftArm >= 0);
    CHECK(leftArm < rightArm);
    CHECK(leftLeg >= 0);
    CHECK(leftLeg < rightLeg);
    if (leftArm >= 0 && rightLeg >= 0 && static_cast<size_t>(rightLeg) < order.size()) {
        CHECK(order[static_cast<size_t>(leftArm)] == "Arm");
        CHECK(order[static_cast<size_t>(rightLeg)] == "Leg");
    }
    CHECK(order[static_cast<size_t>(sim->health().partZone(pawn, zoneTestPart(*sim, pawn, "heart")))] == "Torso");
    CHECK(sim->health().partZone(pawn, -1) == -1);

    // Animals keep RimWorld's rules.
    const Entity muffalo = sim->things().spawn("Muffalo", CellPos{20, 20, 0});
    if (muffalo != kNoEntity && sim->health().tracks(muffalo)) {
        CHECK(sim->health().zoneNames(muffalo).empty());
    }
}

TEST_CASE("Body zones: a hurt zone bleeds until it is patched, then the blood comes back") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim, 10, 10, true);
    const int arm = zoneTestZone(*sim, pawn, "Arm");
    // 10 of 50 on the arm: 80%, no bleeding.
    CHECK(zoneTestHit(*sim, pawn, "Cut", 10.0f, "left hand"));
    const float handHit = 50.0f - 50.0f * sim->health().zoneHealth(pawn, arm);
    CHECK(handHit == doctest::Approx(10.0f));
    CHECK(zoneTestHealth(*sim, pawn).bleedPerDay == 0.0f);
    zoneTestRun(*sim, 30);
    CHECK(sim->health().blood(pawn) == doctest::Approx(3000.0f));

    // 10 more on the arm: 60% (less the little it healed meanwhile), 1 blood a real second (30 steps).
    CHECK(zoneTestHit(*sim, pawn, "Cut", 10.0f, "left arm"));
    CHECK(sim->health().zoneHealth(pawn, arm) == doctest::Approx(0.6f).epsilon(0.01));
    zoneTestRun(*sim, 300);
    CHECK(sim->health().blood(pawn) == doctest::Approx(2990.0f).epsilon(0.0005));

    // 20 more: 20%, 3 a second.
    CHECK(zoneTestHit(*sim, pawn, "Cut", 20.0f, "left arm"));
    CHECK(sim->health().zoneHealth(pawn, arm) == doctest::Approx(0.2f).epsilon(0.03));
    const float before = sim->health().blood(pawn);
    zoneTestRun(*sim, 300);
    CHECK(before - sim->health().blood(pawn) == doctest::Approx(30.0f).epsilon(0.01));
    // An arm doesn't down anybody by itself.
    CHECK_FALSE(zoneTestHealth(*sim, pawn).downed);

    // Patched: the bleeding stops; the blood comes back at 10 a second from 30 seconds on.
    CHECK(sim->health().tendAll(pawn, 0.5f) > 0);
    zoneTestRun(*sim, 1);
    const float patched = sim->health().blood(pawn);
    CHECK(zoneTestHealth(*sim, pawn).bleedPerDay == 0.0f);
    zoneTestRun(*sim, 29 * 30);
    CHECK(sim->health().blood(pawn) == doctest::Approx(patched));
    zoneTestRun(*sim, 31 * 30);
    CHECK(sim->health().blood(pawn) > patched + 5.0f);
    zoneTestRun(*sim, 60 * 30);
    CHECK(sim->health().blood(pawn) == doctest::Approx(3000.0f));
}

TEST_CASE("Body zones: a leg, the torso or the head under a quarter downs a person, so do three zones under half") {
    SUBCASE("a leg") {
        auto sim = zoneTestSim();
        const Entity pawn = zoneTestPawn(*sim);
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 50.0f, "left leg"));
        CHECK_FALSE(zoneTestHealth(*sim, pawn).downed);  // a third left
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 10.0f, "left leg"));
        CHECK(zoneTestHealth(*sim, pawn).downed);  // a fifth
        CHECK_FALSE(sim->health().unconscious(pawn));
    }
    SUBCASE("the torso") {
        auto sim = zoneTestSim();
        const Entity pawn = zoneTestPawn(*sim);
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 70.0f, "torso"));
        CHECK_FALSE(zoneTestHealth(*sim, pawn).downed);
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 10.0f, "torso"));
        CHECK(zoneTestHealth(*sim, pawn).downed);
        CHECK_FALSE(zoneTestHealth(*sim, pawn).dead);
        CHECK_FALSE(sim->health().unconscious(pawn));
    }
    SUBCASE("the head knocks out") {
        auto sim = zoneTestSim();
        const Entity pawn = zoneTestPawn(*sim);
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 20.0f, "neck"));
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 20.0f, "jaw"));
        CHECK(zoneTestHealth(*sim, pawn).downed);
        CHECK(sim->health().unconscious(pawn));
        CHECK_FALSE(zoneTestHealth(*sim, pawn).dead);
    }
    SUBCASE("three zones under half") {
        auto sim = zoneTestSim();
        const Entity pawn = zoneTestPawn(*sim);
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 26.0f, "left arm"));
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 26.0f, "right arm"));
        CHECK_FALSE(zoneTestHealth(*sim, pawn).downed);
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 40.0f, "right leg"));
        CHECK(zoneTestHealth(*sim, pawn).downed);
        CHECK_FALSE(sim->health().unconscious(pawn));
    }
}

TEST_CASE("Body zones: bleeding out knocks a person out at 1000 blood, kills at 0, and they wake above 1000") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim, 10, 10, true);
    Health& health = sim->things().registry().get<Health>(pawn);
    CHECK(zoneTestHit(*sim, pawn, "Cut", 20.0f, "left arm"));  // 60%: 1 a second
    health.bloodLoss = 1.0f - 1003.0f / 3000.0f;
    zoneTestRun(*sim, 30);
    CHECK_FALSE(sim->health().unconscious(pawn));
    zoneTestRun(*sim, 90);
    CHECK(sim->health().blood(pawn) <= 1000.0f);
    CHECK(sim->health().unconscious(pawn));
    CHECK(health.downed);

    // Patched, it wakes once the blood is back over 1000.
    sim->health().tendAll(pawn, 0.5f);
    zoneTestRun(*sim, 31 * 30);
    CHECK_FALSE(sim->health().unconscious(pawn));
    CHECK_FALSE(health.downed);

    // Not patched, it bleeds to death.
    auto sim2 = zoneTestSim();
    const Entity other = zoneTestPawn(*sim2, 10, 10, true);
    CHECK(zoneTestHit(*sim2, other, "Cut", 45.0f, "left leg"));  // 40%: 2 a second
    sim2->things().registry().get<Health>(other).bloodLoss = 1.0f - 60.0f / 3000.0f;
    zoneTestRun(*sim2, 31 * 30);
    CHECK(zoneTestHealth(*sim2, other).dead);
    CHECK(zoneTestHealth(*sim2, other).cause == DeathCause::BloodLoss);
}

TEST_CASE("Body zones: the protagonist is never downed and dies when 100 hit points are gone") {
    auto sim = zoneTestSim();
    const Entity hero = zoneTestPawn(*sim);
    sim->things().registry().get<Health>(hero).protagonist = true;
    sim->health().refresh(hero);
    CHECK(sim->health().partMaxHitPoints(hero, zoneTestPart(*sim, hero, "torso")) == doctest::Approx(100.0f));
    CHECK(zoneTestHit(*sim, hero, "Blunt", 60.0f, "left leg"));  // would down anybody else
    CHECK(zoneTestHit(*sim, hero, "Blunt", 30.0f, "torso"));
    CHECK_FALSE(zoneTestHealth(*sim, hero).downed);
    CHECK_FALSE(zoneTestHealth(*sim, hero).dead);
    CHECK(zoneTestHit(*sim, hero, "Blunt", 12.0f, "right arm"));
    CHECK(zoneTestHealth(*sim, hero).dead);
    CHECK(zoneTestHealth(*sim, hero).cause == DeathCause::Wounds);
}

TEST_CASE("Protagonist: knocked out by blood loss dies, an ordinary colonist stays downed") {
    auto sim = zoneTestSim();
    const Entity hero = zoneTestPawn(*sim);
    sim->things().registry().get<Health>(hero).protagonist = true;
    sim->health().refresh(hero);
    const Entity other = zoneTestPawn(*sim, 14, 10);
    // 900 of 3000 blood left: under the 1000 that knocks anybody out.
    for (const Entity pawn : {hero, other}) {
        sim->things().registry().get<Health>(pawn).bloodLoss = 1.0f - 900.0f / 3000.0f;
        sim->health().refresh(pawn);
    }
    CHECK(zoneTestHealth(*sim, hero).dead);
    CHECK(zoneTestHealth(*sim, hero).cause == DeathCause::BloodLoss);
    CHECK_FALSE(zoneTestHealth(*sim, other).dead);
    CHECK(zoneTestHealth(*sim, other).downed);
    CHECK(zoneTestHealth(*sim, other).unconscious);
}

TEST_CASE("Protagonist: a head blow that would knock anybody out kills it, other pawns stay downed") {
    auto sim = zoneTestSim();
    const Entity hero = zoneTestPawn(*sim);
    sim->things().registry().get<Health>(hero).protagonist = true;
    sim->health().refresh(hero);
    const Entity other = zoneTestPawn(*sim, 14, 10);
    for (const Entity pawn : {hero, other}) {
        const int head = zoneTestPart(*sim, pawn, "head");
        const float max = sim->health().partMaxHitPoints(pawn, head);
        CHECK(max > 0.0f);
        Rng rng(5);
        sim->health().applyDamage(pawn, sim->health().damageTypeId("Blunt"), max * 0.8f, head, rng);
    }
    CHECK(zoneTestHealth(*sim, hero).dead);
    CHECK_FALSE(zoneTestHealth(*sim, other).dead);
    CHECK(zoneTestHealth(*sim, other).downed);
}

TEST_CASE("Protagonist: a leg that downs anybody else still does not down or kill it") {
    auto sim = zoneTestSim();
    const Entity hero = zoneTestPawn(*sim);
    sim->things().registry().get<Health>(hero).protagonist = true;
    sim->health().refresh(hero);
    CHECK(zoneTestHit(*sim, hero, "Blunt", 60.0f, "left leg"));
    CHECK_FALSE(zoneTestHealth(*sim, hero).downed);
    CHECK_FALSE(zoneTestHealth(*sim, hero).dead);
}

TEST_CASE("Body zones: when the bleeding stopped is saved, so the blood comes back on time after a load") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim, 10, 10, true);
    CHECK(zoneTestHit(*sim, pawn, "Cut", 30.0f, "left arm"));
    zoneTestRun(*sim, 600);
    sim->health().tendAll(pawn, 0.5f);
    zoneTestRun(*sim, 300);
    const int64_t stopped = zoneTestHealth(*sim, pawn).bleedStoppedAt;
    CHECK(stopped >= 0);
    SaveLoadResult loaded = loadSim(saveSim(*sim), zoneTestDefs());
    CHECK(loaded.error.empty());
    if (loaded.sim == nullptr) {
        return;
    }
    CHECK(zoneTestHealth(*loaded.sim, pawn).bleedStoppedAt == stopped);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    zoneTestRun(*sim, 1200);
    zoneTestRun(*loaded.sim, 1200);
    CHECK(loaded.sim->health().blood(pawn) == sim->health().blood(pawn));
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}

// ---- Part B: patching ------------------------------------------------------------------------------

TEST_CASE("Patching: the player's pawn patches its worst bleeding zone on command, in 1 to 3 seconds") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim);
    sim->things().registry().emplace<Colonist>(pawn);
    sim->jobs().addWorker(pawn);
    sim->things().registry().emplace<PlayerControl>(pawn);
    // Nothing bleeds yet.
    sim->submit(PatchCommand{pawn});
    sim->step();
    bool failed = false;
    for (const Event& e : sim->events()) {
        failed = failed || e.type == EventType::CommandFailed;
    }
    CHECK(failed);

    CHECK(zoneTestHit(*sim, pawn, "Cut", 10.0f, "left hand"));  // 80%: the arm doesn't bleed
    CHECK(zoneTestHit(*sim, pawn, "Cut", 33.0f, "left leg"));   // 56%: light
    CHECK(zoneTestHit(*sim, pawn, "Cut", 20.0f, "right arm"));  // 60%: light
    CHECK(zoneTestHit(*sim, pawn, "Cut", 20.0f, "right arm"));  // 20%: heavy
    const int arm = zoneTestZone(*sim, pawn, "Arm", 1);
    const int leg = zoneTestZone(*sim, pawn, "Leg");
    CHECK(sim->health().zoneBleedLevel(pawn, arm) == 3);
    CHECK(sim->health().zoneBleedLevel(pawn, leg) == 1);
    CHECK(sim->health().worstBleedingZone(pawn) == arm);
    // The AI leaves the player's pawn alone.
    zoneTestRun(*sim, 40);
    CHECK_FALSE(sim->patches().patching(pawn));

    sim->submit(PatchCommand{pawn});
    sim->step();
    CHECK(sim->patches().patching(pawn));
    bool started = false;
    for (const Event& e : sim->events()) {
        started = started || (e.type == EventType::PawnAction && e.action == PawnAction::Patch && e.part == arm && e.amount == 90.0f);
    }
    CHECK(started);
    zoneTestRun(*sim, 88);
    CHECK(sim->health().zoneBleedLevel(pawn, arm) == 3);  // 3 seconds for a heavy bleed
    zoneTestRun(*sim, 2);
    CHECK_FALSE(sim->patches().patching(pawn));
    CHECK(sim->health().zoneBleedLevel(pawn, arm) == 0);
    CHECK(sim->health().zoneBleedLevel(pawn, leg) == 1);  // one zone at a time
    sim->submit(PatchCommand{pawn});
    zoneTestRun(*sim, 32);
    CHECK(sim->health().worstBleedingZone(pawn) < 0);
    CHECK(zoneTestHealth(*sim, pawn).bleedPerDay == 0.0f);
}

TEST_CASE("Patching: a colonist going about its work patches itself; a fighter only with no enemy seen near") {
    auto sim = zoneTestSim();
    const Entity worker = zoneTestPawn(*sim);
    CHECK(zoneTestHit(*sim, worker, "Cut", 30.0f, "left arm"));  // 40%: moderate, 2 seconds
    zoneTestRun(*sim, 15 + 60 + 2);
    CHECK(sim->health().worstBleedingZone(worker) < 0);

    // A fighter with an enemy in sight 10 m off waits; once it has seen none for 2 seconds it patches.
    const Entity fighter = zoneTestPawn(*sim, 20, 20);
    const Entity enemy = zoneTestPawn(*sim, 30, 20);
    entt::registry& reg = sim->things().registry();
    Fighter& f = reg.emplace<Fighter>(fighter);
    f.known.push_back(KnownEnemy{enemy, 30.5f, 20.5f, 0, sim->time().steps});
    CHECK(zoneTestHit(*sim, fighter, "Cut", 30.0f, "left arm"));
    CHECK_FALSE(sim->patches().safe(fighter));
    // An enemy seen far off (over 30 m) doesn't count.
    reg.get<Fighter>(fighter).known[0].x = 60.5f;
    CHECK(sim->patches().safe(fighter));
    reg.get<Fighter>(fighter).known[0].x = 30.5f;
    reg.get<Fighter>(fighter).known[0].seenAt = sim->time().steps - 61;
    CHECK(sim->patches().safe(fighter));
}

TEST_CASE("Patching: a fighter bleeding under 1500 blood falls back to patch; above it, it fights on") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim);
    Health& health = sim->things().registry().get<Health>(pawn);
    CHECK(zoneTestHit(*sim, pawn, "Cut", 20.0f, "left arm"));  // bleeding, light
    health.bloodLoss = 1.0f - 2200.0f / 3000.0f;
    sim->health().refresh(pawn);
    CHECK_FALSE(sim->fighters().badlyHurt(pawn));
    health.bloodLoss = 1.0f - 1400.0f / 3000.0f;
    sim->health().refresh(pawn);
    CHECK(sim->fighters().badlyHurt(pawn));
    sim->health().patchZone(pawn, sim->health().worstBleedingZone(pawn), 0.3f);
    health.bloodLoss = 1.0f - 2200.0f / 3000.0f;
    sim->health().refresh(pawn);
    CHECK_FALSE(sim->fighters().badlyHurt(pawn));  // patched
}

TEST_CASE("Patching: a patch under way saves and loads, and finishes the same") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim);
    sim->things().registry().emplace<Colonist>(pawn);
    sim->jobs().addWorker(pawn);
    sim->things().registry().emplace<PlayerControl>(pawn);
    CHECK(zoneTestHit(*sim, pawn, "Cut", 40.0f, "left arm"));  // 20%: heavy
    sim->submit(PatchCommand{pawn});
    zoneTestRun(*sim, 30);
    CHECK(sim->patches().patching(pawn));
    SaveLoadResult loaded = loadSim(saveSim(*sim), zoneTestDefs());
    CHECK_MESSAGE(loaded.error.empty(), loaded.error);
    if (loaded.sim == nullptr) {
        return;
    }
    CHECK(loaded.sim->patches().patching(pawn));
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    zoneTestRun(*sim, 100);
    zoneTestRun(*loaded.sim, 100);
    CHECK_FALSE(loaded.sim->patches().patching(pawn));
    CHECK(loaded.sim->health().worstBleedingZone(pawn) < 0);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}

// ---- Part C: poise, staggers and sweeping blows (docs/design/body-health.md "Part C as built").

TEST_CASE("Poise: a blow harder than 50 knocks a person down, then nothing can for 30 seconds") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim, 10, 10, true);
    sim->step();
    const int torso = zoneTestPart(*sim, pawn, "torso");
    CHECK(torso >= 0);
    if (!(torso >= 0)) {
        return;
    }
    const DefId blunt = sim->defs().idOf("DamageTypes", "Blunt");
    const DefId cut = sim->defs().idOf("DamageTypes", "Cut");
    // Under the poise: no knock-down. A blunt blow counts half again (35 blunt is 52.5).
    CHECK(sim->combat().jolt(pawn, torso, cut, 45.0f, 1.0f));
    CHECK(sim->combat().knockedDownFor(pawn) == 0);
    sim->combat().jolt(pawn, torso, blunt, 35.0f, 1.0f);
    CHECK(sim->combat().knockedDownFor(pawn) > 0);
    CHECK(sim->combat().poiseImmuneFor(pawn) == 900);
    CHECK(std::any_of(sim->events().begin(), sim->events().end(), [](const Event& e) { return e.type == EventType::PawnKnockedDown; }));
    // It gets up, and for the rest of the 30 seconds an even harder blow doesn't knock it down again.
    while (sim->combat().knockedDownFor(pawn) > 0) {
        sim->step();
    }
    sim->combat().jolt(pawn, torso, cut, 200.0f, 1.0f);
    CHECK(sim->combat().knockedDownFor(pawn) == 0);
    while (sim->combat().poiseImmuneFor(pawn) > 0) {
        sim->step();
    }
    sim->combat().jolt(pawn, torso, cut, 60.0f, 1.0f);
    CHECK(sim->combat().knockedDownFor(pawn) > 0);
}

TEST_CASE("Poise: a hit staggers only if it took over a tenth of the zone, and at most once in 5 seconds") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim, 10, 10, true);
    sim->step();
    const int torso = zoneTestPart(*sim, pawn, "torso");
    const int leg = zoneTestPart(*sim, pawn, "left leg");
    CHECK(torso >= 0);
    if (!(torso >= 0)) {
        return;
    }
    CHECK(leg >= 0);
    if (!(leg >= 0)) {
        return;
    }
    const DefId cut = sim->defs().idOf("DamageTypes", "Cut");
    // Torso 100: 10 is not over a tenth, 11 is. Leg 75: 8 is.
    sim->combat().jolt(pawn, torso, cut, 10.0f, 10.0f);
    CHECK(sim->combat().staggeredFor(pawn) == 0);
    sim->combat().jolt(pawn, leg, cut, 8.0f, 8.0f);
    CHECK(sim->combat().staggeredFor(pawn) > 0);
    CHECK(sim->combat().staggerWaitFor(pawn) == 150);
    while (sim->combat().staggeredFor(pawn) > 0) {
        sim->step();
    }
    sim->combat().jolt(pawn, torso, cut, 30.0f, 30.0f);
    CHECK(sim->combat().staggeredFor(pawn) == 0);  // too soon
    while (sim->combat().staggerWaitFor(pawn) > 0) {
        sim->step();
    }
    sim->combat().jolt(pawn, torso, cut, 30.0f, 30.0f);
    CHECK(sim->combat().staggeredFor(pawn) > 0);
}

TEST_CASE("Poise: the knock-down and the stagger wait save and load") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim, 10, 10, true);
    sim->step();
    const int torso = zoneTestPart(*sim, pawn, "torso");
    sim->combat().jolt(pawn, torso, sim->defs().idOf("DamageTypes", "Blunt"), 60.0f, 20.0f);
    sim->stepMany(5);
    const int immune = sim->combat().poiseImmuneFor(pawn);
    CHECK(immune > 0);
    if (!(immune > 0)) {
        return;
    }
    SaveLoadResult loaded = loadSim(saveSim(*sim), zoneTestDefs());
    CHECK_MESSAGE(loaded.error.empty(), loaded.error);
    CHECK(loaded.sim != nullptr);
    if (!(loaded.sim != nullptr)) {
        return;
    }
    CHECK(loaded.sim->combat().poiseImmuneFor(pawn) == immune);
    CHECK(loaded.sim->combat().knockedDownFor(pawn) == sim->combat().knockedDownFor(pawn));
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}

TEST_CASE("Sweeping blows: a hammer or a mace meets a man beside its aimed line") {
    const auto swing = [](const char* weapon) {
        auto sim = zoneTestSim();
        const Entity hero = sim->things().spawn("Human", CellPos{30, 30, 0});
        const Entity dummy = sim->things().spawn("Human", CellPos{31, 30, 0});
        entt::registry& reg = sim->things().registry();
        reg.get<Position>(hero).x = 30.5f;
        reg.get<Position>(hero).y = 30.5f;
        reg.get<Position>(dummy).x = 31.3f;   // 0.9 m away, 27 degrees off the hero's facing
        reg.get<Position>(dummy).y = 30.91f;
        sim->combat().equip(hero, sim->things().make(sim->defs().idOf("Things", weapon)));
        reg.emplace<Colonist>(hero);
        sim->jobs().addWorker(hero);
        sim->submit(ControlPawnCommand{hero});
        sim->step();
        reg.get<Posture>(hero).facingX = 1.0f;
        reg.get<Posture>(hero).facingY = 0.0f;
        // Both tools of each are blunt, so every swing sweeps.
        sim->submit(MeleeCommand{hero, kNoEntity, MeleeMode::Attack});
        std::string outcome;
        for (int s = 0; s < 60 && outcome.empty(); ++s) {
            sim->step();
            for (const Event& e : sim->events()) {
                if (e.type == EventType::MeleeHit && e.thing == hero) {
                    outcome = e.message;
                }
            }
        }
        return outcome;
    };
    CHECK(swing("Melee_Zeushammer") == "hit");
    CHECK(swing("Melee_Mace") == "hit");
}

TEST_CASE("Body zones: a person on their feet limps at 40% or better, however much it hurts") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim, 10, 10, true);
    sim->step();
    // Bruises all over: lots of pain, nothing under a quarter, so still on their feet.
    for (int round = 0; round < 3; ++round) {
        for (const char* part : {"left leg", "right leg", "torso"}) {
            CHECK(zoneTestHit(*sim, pawn, "Blunt", 14.0f, part));
        }
    }
    const Health& h = sim->things().registry().get<Health>(pawn);
    MESSAGE("pain " << h.pain << ", moving " << h.movingFactor);
    CHECK_FALSE(sim->health().incapacitated(pawn));
    CHECK(h.movingFactor >= 0.4f * h.limbMove - 1e-4f);
}

// ---- Part D: crawling away.

TEST_CASE("Crawling: a person downed by the torso or a leg crawls away from an enemy near; with nobody near, lies still") {
    const auto run = [](const char* part, float amount, bool enemy) {
        auto sim = zoneTestSim();
        const Entity pawn = zoneTestPawn(*sim, 20, 20);
        Entity raider = kNoEntity;
        if (enemy) {
            raider = sim->things().spawn("Human", CellPos{15, 20, 0});
            sim->submit(SetFactionCommand{raider, 2});
        }
        sim->step();
        if (raider != kNoEntity) {
            sim->things().registry().emplace<Stunned>(raider).stepsLeft = 100000;  // stands where it is
        }
        CHECK(zoneTestHit(*sim, pawn, "Blunt", amount, part));
        sim->step();
        CHECK(sim->health().incapacitated(pawn));
        const Position start = sim->things().registry().get<Position>(pawn);
        sim->stepMany(600);
        const Position& end = sim->things().registry().get<Position>(pawn);
        return std::hypot(end.x - start.x, end.y - start.y) * (end.x >= start.x ? 1.0f : -1.0f);
    };
    const float crawled = run("torso", 80.0f, true);
    MESSAGE("crawled " << crawled << " m in 20 s");
    CHECK(crawled > 1.5f);   // away from the raider (it stands to the west)
    CHECK(crawled < 5.0f);   // and slowly (a twentieth of its walk, a cell at a time: sneed 2026-11-22, too fast)
    CHECK(std::abs(run("torso", 80.0f, false)) < 0.01f);
    // sneed 2026-11-24: "if they lose a leg they crawl and cannot fight".
    const float legCrawl = run("left leg", 60.0f, true);
    MESSAGE("downed by a leg, crawled " << legCrawl << " m in 20 s");
    CHECK(legCrawl > 1.5f);
}

TEST_CASE("One arm: a person who loses an arm drops a two-handed weapon and can't take one up, but keeps a one-handed one (sneed 2026-11-24)") {
    const auto lose = [](const char* weapon) {
        auto sim = zoneTestSim();
        const Entity pawn = zoneTestPawn(*sim, 20, 20);
        sim->step();
        entt::registry& reg = sim->things().registry();
        CHECK(sim->combat().equip(pawn, sim->things().make(sim->defs().idOf("Things", weapon))));
        sim->step();
        CHECK(reg.get<Gear>(pawn).weapon != kNoEntity);
        // The left arm off, the body alive (as "one limb at 0 never kills").
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 60.0f, "torso"));
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 500.0f, "left arm"));
        CHECK_FALSE(reg.get<Health>(pawn).dead);
        CHECK(sim->combat().oneArmed(pawn));
        sim->step();
        return std::make_pair(reg.get<Gear>(pawn).weapon != kNoEntity, std::move(sim));
    };
    auto [keptRifle, rifleSim] = lose("Gun_AssaultRifle");
    CHECK_FALSE(keptRifle);
    auto [keptPistol, pistolSim] = lose("Gun_Autopistol");
    CHECK(keptPistol);
    // Nor can it take one up again.
    auto [keptSword, swordSim] = lose("Melee_Longsword");
    CHECK_FALSE(keptSword);
    const Entity pawn = swordSim->things().registry().view<Gear>().front();
    std::string why;
    CHECK_FALSE(swordSim->combat().equip(pawn, swordSim->things().make(swordSim->defs().idOf("Things", "Gun_AssaultRifle")), &why));
    MESSAGE(why);
    CHECK(swordSim->combat().equip(pawn, swordSim->things().make(swordSim->defs().idOf("Things", "Melee_Gladius")), &why));
}

TEST_CASE("Crawling: a downed enemy crawls away from the player's own colonist, drafted or not") {
    // sneed (2026-11-18): downed raiders near the player lay there "trying to crawl" and never moved, because only
    // fighters counted as a threat and the player's colonist is no fighter until drafted.
    auto sim = zoneTestSim();
    const Entity downed = zoneTestPawn(*sim, 20, 20);
    sim->submit(SetFactionCommand{downed, 2});
    const Entity player = zoneTestPawn(*sim, 15, 20, true);
    sim->step();
    sim->things().registry().emplace<Stunned>(player).stepsLeft = 100000;  // stands where it is
    CHECK_FALSE(sim->things().registry().all_of<Fighter>(player));
    CHECK(zoneTestHit(*sim, downed, "Blunt", 80.0f, "torso"));
    sim->step();
    CHECK(sim->health().incapacitated(downed));
    const Position start = sim->things().registry().get<Position>(downed);
    sim->stepMany(600);
    const Position& end = sim->things().registry().get<Position>(downed);
    MESSAGE("crawled " << end.x - start.x << " m east in 20 s");
    CHECK(end.x - start.x > 1.5f);  // away from the player, who stands to the west
}

TEST_CASE("Crawling: a crawler turns round slowly, about 4 s for a half turn, crawling on in an arc, never spinning on the spot") {
    // sneed (2026-11-30): "crawl turn should be extremely slow ... crawl turn is like 4 seconds to do 180".
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim, 20, 20);
    const Entity raider = sim->things().spawn("Human", CellPos{15, 20, 0});
    sim->submit(SetFactionCommand{raider, 2});
    sim->step();
    entt::registry& reg = sim->things().registry();
    reg.emplace<Stunned>(raider).stepsLeft = 100000;
    CHECK(zoneTestHit(*sim, pawn, "Blunt", 80.0f, "torso"));
    sim->step();
    CHECK(sim->health().incapacitated(pawn));
    // It faces the raider (west) and must turn round to crawl away east.
    reg.get<Posture>(pawn).facingX = -1.0f;
    reg.get<Posture>(pawn).facingY = 0.0f;
    const Position start = reg.get<Position>(pawn);
    float lastX = -1.0f;
    float lastY = 0.0f;
    float turnedTotal = 0.0f;
    float maxPerStep = 0.0f;
    float turnedAt60 = -1.0f;
    float movedWhileTurning = 0.0f;
    int started = -1;
    for (int s = 0; s < 600; ++s) {
        sim->step();
        const Posture& posture = reg.get<Posture>(pawn);
        const float dot = std::clamp(posture.facingX * lastX + posture.facingY * lastY, -1.0f, 1.0f);
        const float degrees = std::acos(dot) * 180.0f / 3.14159265f;
        turnedTotal += degrees;
        maxPerStep = std::max(maxPerStep, degrees);
        lastX = posture.facingX;
        lastY = posture.facingY;
        if (started < 0 && degrees > 0.0f) {
            started = s;
        }
        if (started >= 0 && s - started == 60) {
            turnedAt60 = turnedTotal;
        }
        const Position& at = reg.get<Position>(pawn);
        if (turnedTotal < 120.0f) {
            movedWhileTurning = std::hypot(at.x - start.x, at.y - start.y);
        }
    }
    const Position& end = reg.get<Position>(pawn);
    MESSAGE("turned " << turnedAt60 << " degrees in the first 2 s, at most " << maxPerStep << " a step, " << movedWhileTurning
                      << " m crawled turning; then " << end.x - start.x << " m east");
    CHECK(maxPerStep < 1.6f);
    CHECK(turnedAt60 > 55.0f);  // about 90 degrees in 2 real seconds (60 steps at 1x)
    CHECK(turnedAt60 < 95.0f);
    CHECK(movedWhileTurning > 0.02f);  // it crawls round in an arc, not on the spot
    CHECK(movedWhileTurning < 0.5f);   // and not off toward the raider
    CHECK(end.x - start.x > 1.0f);     // then away
}

TEST_CASE("Crawling: the snapshot tells Unreal who crawls") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim, 20, 20);
    sim->step();
    CHECK(zoneTestHit(*sim, pawn, "Blunt", 80.0f, "torso"));
    sim->step();
    Snapshot snap;
    sim->writeSnapshot(snap);
    const ThingView* view = snap.find(pawn);
    CHECK(view != nullptr);
    CHECK((view != nullptr && view->crawling));
}

// ---- Part F: dismemberment -------------------------------------------------------------------------

namespace {

// The messages of the events of one type about one pawn, in order.
std::vector<std::string> zoneTestMessages(const Sim& sim, Entity pawn, EventType type) {
    std::vector<std::string> out;
    for (const Event& e : sim.events()) {
        if (e.type == type && e.thing == pawn) {
            out.push_back(e.message);
        }
    }
    return out;
}

}  // namespace

// How much of a zone is left, 0 to 1.
float zoneTestLeft(const Sim& sim, Entity pawn, const std::string& name, int nth = 0) {
    const int zone = zoneTestZone(sim, pawn, name, nth);
    const Health& health = zoneTestHealth(sim, pawn);
    return zone >= 0 && static_cast<size_t>(zone) < health.zones.size() ? health.zones[static_cast<size_t>(zone)] : -1.0f;
}

TEST_CASE("Death (sneed's rule): the head or the torso at 0 kills; so do two limbs at 0 with the head or torso at half") {
    SUBCASE("the torso at 0") {
        auto sim = zoneTestSim();
        const Entity pawn = zoneTestPawn(*sim, 10, 10, true);
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 90.0f, "torso"));
        CHECK_FALSE(zoneTestHealth(*sim, pawn).dead);
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 12.0f, "torso"));
        CHECK(zoneTestHealth(*sim, pawn).dead);
        CHECK(zoneTestMessages(*sim, pawn, EventType::PawnDied).size() == 1);
        // 2 over what was left: nothing comes off.
        CHECK(zoneTestMessages(*sim, pawn, EventType::PawnDismembered).empty());
        CHECK(sim->health().severed(pawn) == 0);
    }
    SUBCASE("the head at 0") {
        auto sim = zoneTestSim();
        const Entity pawn = zoneTestPawn(*sim, 10, 10, true);
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 45.0f, "head"));
        CHECK_FALSE(zoneTestHealth(*sim, pawn).dead);
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 8.0f, "head"));
        CHECK(zoneTestHealth(*sim, pawn).dead);
        CHECK(sim->health().severed(pawn) == 0);
    }
    SUBCASE("two limbs at 0 are not enough with the head and the torso over half") {
        auto sim = zoneTestSim();
        const Entity pawn = zoneTestPawn(*sim, 10, 10, true);
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 60.0f, "left arm"));
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 60.0f, "right arm"));
        CHECK(zoneTestLeft(*sim, pawn, "Arm", 0) == doctest::Approx(0.0f));
        CHECK(zoneTestLeft(*sim, pawn, "Arm", 1) == doctest::Approx(0.0f));
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 49.0f, "torso"));
        CHECK_FALSE(zoneTestHealth(*sim, pawn).dead);
        // The arms are still on: nothing is cut from the living.
        CHECK(sim->health().severed(pawn) == 0);
        CHECK(zoneTestMessages(*sim, pawn, EventType::PawnDismembered).empty());
        // The torso at half: dead.
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 1.0f, "torso"));
        CHECK(zoneTestHealth(*sim, pawn).dead);
    }
    SUBCASE("the torso at half, then an arm and a leg") {
        auto sim = zoneTestSim();
        const Entity pawn = zoneTestPawn(*sim, 10, 10, true);
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 50.0f, "torso"));
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 55.0f, "left arm"));
        CHECK_FALSE(zoneTestHealth(*sim, pawn).dead);
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 80.0f, "right leg"));
        CHECK(zoneTestHealth(*sim, pawn).dead);
        // Only 5 over a leg's 75, but it killed a pawn that was on its feet: the leg comes off (sneed, 2026-11-30).
        CHECK(sim->health().severed(pawn) == kSeveredRightLeg);
    }
    SUBCASE("one limb at 0 never kills") {
        auto sim = zoneTestSim();
        const Entity pawn = zoneTestPawn(*sim, 10, 10, true);
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 60.0f, "torso"));
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 500.0f, "left arm"));
        CHECK_FALSE(zoneTestHealth(*sim, pawn).dead);
        CHECK(sim->health().severed(pawn) == kSeveredLeftArm);  // off, but the body lives (sneed, 2026-11-20)
    }
}

TEST_CASE("Hurt limbs (sneed's rule): arms under half slow attacks, legs under half the walk, half a percent a percent") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim, 10, 10, true);
    CHECK(sim->health().attackSpeedFactor(pawn) == doctest::Approx(1.0f));
    // Half an arm left: nothing yet.
    CHECK(zoneTestHit(*sim, pawn, "Blunt", 25.0f, "left arm"));
    CHECK(sim->health().attackSpeedFactor(pawn) == doctest::Approx(1.0f));
    // 40% left: 10 under, 5% slower.
    CHECK(zoneTestHit(*sim, pawn, "Blunt", 5.0f, "left arm"));
    CHECK(sim->health().attackSpeedFactor(pawn) == doctest::Approx(0.95f));
    // Both arms at 25%: 25% slower (sneed's example).
    CHECK(zoneTestHit(*sim, pawn, "Blunt", 7.5f, "left arm"));
    CHECK(zoneTestHit(*sim, pawn, "Blunt", 37.5f, "right arm"));
    CHECK(sim->health().attackSpeedFactor(pawn) == doctest::Approx(0.75f));
    const float armourOnly = sim->combat().attackTimeFactor(zoneTestPawn(*sim, 20, 20, true));
    CHECK(sim->combat().attackTimeFactor(pawn) == doctest::Approx(armourOnly / 0.75f));
    // Arms don't slow the walk.
    CHECK(zoneTestHealth(*sim, pawn).limbMove == doctest::Approx(1.0f));

    const Entity walker = zoneTestPawn(*sim, 14, 10, true);
    const float before = zoneTestHealth(*sim, walker).movingFactor;
    CHECK(zoneTestHit(*sim, walker, "Blunt", 45.0f, "left leg"));  // 40% left
    CHECK(zoneTestHealth(*sim, walker).limbMove == doctest::Approx(0.95f));
    CHECK(zoneTestHealth(*sim, walker).movingFactor < before);
    CHECK(sim->health().attackSpeedFactor(walker) == doctest::Approx(1.0f));
}

TEST_CASE("Healing (sneed's rule): a zone left alone for 10 seconds, not bleeding, gets back 0.1% of what it lost a second") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim, 10, 10, true);
    const Entity sleeper = zoneTestPawn(*sim, 14, 10, true);
    const Entity cut = zoneTestPawn(*sim, 18, 10, true);
    sim->health().setAsleep([sleeper](Entity e) { return e == sleeper; });
    zoneTestRun(*sim, 2);
    CHECK(zoneTestHit(*sim, pawn, "Blunt", 20.0f, "left arm"));
    CHECK(zoneTestHit(*sim, sleeper, "Blunt", 20.0f, "left arm"));
    CHECK(zoneTestHit(*sim, cut, "Cut", 20.0f, "left arm"));
    const int zoneTestArm = zoneTestZone(*sim, cut, "Arm");
    const auto lost = [&](Entity e) { return (1.0f - zoneTestLeft(*sim, e, "Arm")) * 50.0f; };
    CHECK(lost(pawn) == doctest::Approx(20.0f));
    // Nothing for the first 10 real seconds (300 steps).
    zoneTestRun(*sim, 290);
    CHECK(lost(pawn) == doctest::Approx(20.0f).epsilon(0.0005));
    // Then 10 more: 0.999 ten times over awake, 0.998 asleep.
    zoneTestRun(*sim, 310);
    CHECK(lost(pawn) == doctest::Approx(20.0f * std::pow(0.999f, 10.0f)).epsilon(0.002));
    CHECK(lost(sleeper) == doctest::Approx(20.0f * std::pow(0.998f, 10.0f)).epsilon(0.002));
    // The bleeding arm does not heal until it is patched.
    CHECK(sim->health().zoneBleedLevel(cut, zoneTestArm) > 0);
    CHECK(lost(cut) == doctest::Approx(20.0f).epsilon(0.0005));
    CHECK(sim->health().patchZone(cut, zoneTestArm, 0.3f) > 0);
    zoneTestRun(*sim, 300);
    CHECK(lost(cut) < 19.9f);
    // A new hit starts the wait again.
    CHECK(zoneTestHit(*sim, pawn, "Blunt", 5.0f, "left arm"));
    const float after = lost(pawn);
    zoneTestRun(*sim, 290);
    CHECK(lost(pawn) == doctest::Approx(after).epsilon(0.0005));

    // The wait is saved.
    sim->things().registry().remove<PlayerControl>(sleeper);
    sim->things().registry().remove<PlayerControl>(cut);
    SaveLoadResult loaded = loadSim(saveSim(*sim), zoneTestDefs());
    CHECK(loaded.error == "");
    if (loaded.sim == nullptr) {
        return;
    }
    CHECK(zoneTestHealth(*loaded.sim, pawn).zoneHurtAt == zoneTestHealth(*sim, pawn).zoneHurtAt);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}

TEST_CASE("Healing: a limb at 0 is still on, and comes back") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim, 10, 10, true);
    // 10 past 0: under the 12.5 that takes a living arm off (zones.dismember.livingLimbs).
    CHECK(zoneTestHit(*sim, pawn, "Blunt", 60.0f, "left arm"));
    CHECK(zoneTestLeft(*sim, pawn, "Arm") == doctest::Approx(0.0f));
    CHECK(sim->health().severed(pawn) == 0);
    zoneTestRun(*sim, 900);
    CHECK(zoneTestLeft(*sim, pawn, "Arm") > 0.0f);
}

TEST_CASE("Dismemberment: only the hit that kills, a quarter of the zone over what it had left; an arm whole or below the elbow") {
    auto sim = zoneTestSim();
    // Torso at half and a leg at 0, so the next limb at 0 kills. An arm has 50: 62 is 12 over (no), 63 is 13 over (yes).
    const auto ready = [&](int x, int y) {
        const Entity pawn = zoneTestPawn(*sim, x, y, true);
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 50.0f, "torso"));
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 75.0f, "right leg"));
        CHECK_FALSE(zoneTestHealth(*sim, pawn).dead);
        return pawn;
    };
    const Entity whole = ready(6, 6);
    CHECK(zoneTestHit(*sim, whole, "Cut", 62.0f, "left arm"));
    CHECK(zoneTestHealth(*sim, whole).dead);
    CHECK(sim->health().severed(whole) == 0);

    const Entity upper = ready(10, 6);
    CHECK(zoneTestHit(*sim, upper, "Cut", 63.0f, "left arm"));
    CHECK(zoneTestHealth(*sim, upper).dead);
    CHECK(zoneTestMessages(*sim, upper, EventType::PawnDismembered) == std::vector<std::string>{"left arm"});
    CHECK(sim->health().severed(upper) == kSeveredLeftArm);
    CHECK(zoneTestMessages(*sim, upper, EventType::PawnDied).size() == 1);

    const Entity lower = ready(14, 6);
    // A hand takes no more than a hand's worth: the arm is nearly gone first (5 left), then 18 on the hand is 13 over.
    CHECK(zoneTestHit(*sim, lower, "Blunt", 45.0f, "right arm"));
    CHECK_FALSE(zoneTestHealth(*sim, lower).dead);
    CHECK(zoneTestHit(*sim, lower, "Cut", 18.0f, "right hand"));
    CHECK(zoneTestHealth(*sim, lower).dead);
    CHECK(zoneTestMessages(*sim, lower, EventType::PawnDismembered) == std::vector<std::string>{"right forearm"});
    CHECK(sim->health().severed(lower) == kSeveredRightForearm);

    // A hurt arm comes off more easily: 20 left, 33 is 13 over.
    const Entity hurt = ready(18, 6);
    CHECK(zoneTestHit(*sim, hurt, "Blunt", 30.0f, "left arm"));
    CHECK(zoneTestHit(*sim, hurt, "Cut", 33.0f, "left shoulder"));
    CHECK(zoneTestHealth(*sim, hurt).dead);
    CHECK(sim->health().severed(hurt) == kSeveredLeftArm);

    Snapshot snap;
    sim->writeSnapshot(snap);
    const ThingView* view = snap.find(lower);
    CHECK(view != nullptr);
    if (view != nullptr) {
        CHECK(view->severed == kSeveredRightForearm);
    }
    // A corpse can still be cut up (sneed, 2026-11-19): a hit on a dead body goes in, and past 0 it piles up; what is
    // left over after the leg comes off goes on to the torso, which sheds everything else (sneed, 2026-11-22).
    CHECK(zoneTestCorpseHit(*sim, lower, "Cut", 200.0f, "left leg"));
    CHECK((sim->health().severed(lower) & kSeveredLeftLeg) != 0);
    CHECK((sim->health().severed(lower) & kSeveredHead) != 0);
}

TEST_CASE("Dismemberment: a leg whole or below the knee, the head off, a torso comes apart") {
    auto sim = zoneTestSim();
    const auto ready = [&](int x, int y) {
        const Entity pawn = zoneTestPawn(*sim, x, y, true);
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 50.0f, "torso"));
        CHECK(zoneTestHit(*sim, pawn, "Blunt", 50.0f, "left arm"));
        return pawn;
    };
    // A leg has 75: 19 over is a quarter.
    const Entity leg = ready(6, 6);
    CHECK(zoneTestHit(*sim, leg, "Cut", 94.0f, "right leg"));
    CHECK(zoneTestMessages(*sim, leg, EventType::PawnDismembered) == std::vector<std::string>{"right leg"});
    CHECK(sim->health().severed(leg) == kSeveredRightLeg);
    const Entity foot = ready(10, 6);
    CHECK(zoneTestHit(*sim, foot, "Blunt", 70.0f, "left leg"));
    CHECK_FALSE(zoneTestHealth(*sim, foot).dead);
    CHECK(zoneTestHit(*sim, foot, "Cut", 24.0f, "left foot"));
    CHECK(zoneTestMessages(*sim, foot, EventType::PawnDismembered) == std::vector<std::string>{"left lower leg"});
    CHECK(sim->health().severed(foot) == kSeveredLeftLowerLeg);

    // A head has 50: on a downed pawn 62 kills with the head on, 63 takes it off, cut or blunt.
    const Entity kept = zoneTestPawn(*sim, 14, 6, true);
    CHECK(zoneTestHit(*sim, kept, "Blunt", 70.0f, "right leg"));
    CHECK(zoneTestHealth(*sim, kept).downed);
    CHECK(zoneTestHit(*sim, kept, "Blunt", 62.0f, "head"));
    CHECK(zoneTestHealth(*sim, kept).dead);
    CHECK(sim->health().severed(kept) == 0);
    const Entity beheaded = zoneTestPawn(*sim, 18, 6, true);
    CHECK(zoneTestHit(*sim, beheaded, "Blunt", 63.0f, "head"));
    CHECK(zoneTestHealth(*sim, beheaded).dead);
    CHECK(zoneTestMessages(*sim, beheaded, EventType::PawnDismembered) == std::vector<std::string>{"head"});
    CHECK(sim->health().severed(beheaded) == kSeveredHead);
    CHECK(zoneTestMessages(*sim, beheaded, EventType::PawnDied).size() == 1);

    // A torso has 100: on a downed pawn 125 takes the head and all four limbs off, 124 nothing.
    const Entity dead = zoneTestPawn(*sim, 22, 6, true);
    CHECK(zoneTestHit(*sim, dead, "Blunt", 70.0f, "right leg"));
    CHECK(zoneTestHealth(*sim, dead).downed);
    CHECK(zoneTestHit(*sim, dead, "Blunt", 124.0f, "torso"));
    CHECK(zoneTestHealth(*sim, dead).dead);
    CHECK(sim->health().severed(dead) == 0);
    const Entity apart = zoneTestPawn(*sim, 26, 6, true);
    CHECK(zoneTestHit(*sim, apart, "Blunt", 125.0f, "torso"));
    CHECK(zoneTestHealth(*sim, apart).dead);
    CHECK(zoneTestMessages(*sim, apart, EventType::PawnDismembered).size() == 5);
    CHECK(sim->health().severed(apart) == (kSeveredHead | kSeveredLeftArm | kSeveredRightArm | kSeveredLeftLeg | kSeveredRightLeg));
    CHECK(zoneTestMessages(*sim, apart, EventType::PawnDied).size() == 1);

    for (const Entity e : {leg, foot, kept, beheaded, dead}) {
        sim->things().registry().remove<PlayerControl>(e);
    }
    SaveLoadResult loaded = loadSim(saveSim(*sim), zoneTestDefs());
    CHECK(loaded.error == "");
    if (loaded.sim == nullptr) {
        return;
    }
    CHECK(loaded.sim->health().severed(apart) == sim->health().severed(apart));
    CHECK(loaded.sim->health().severed(foot) == kSeveredLeftLowerLeg);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}

TEST_CASE("Dismemberment: damage past 0 piles up over many hits, on the living and the dead, until the piece comes off") {
    auto sim = zoneTestSim(false);  // the pile on bodies killed with nothing off
    // Killed by the head with 12 over: the head stays on (13 is a quarter of 50) and keeps those 12.
    const Entity pawn = zoneTestPawn(*sim, 6, 6, true);
    CHECK(zoneTestHit(*sim, pawn, "Blunt", 62.0f, "head"));
    CHECK(zoneTestHealth(*sim, pawn).dead);
    CHECK(sim->health().severed(pawn) == 0);
    const int head = zoneTestZone(*sim, pawn, "Head");
    CHECK(sim->health().zoneOverkill(pawn, head) == doctest::Approx(12.0f));
    // One more small blow on the dead head takes it off.
    CHECK(zoneTestCorpseHit(*sim, pawn, "Cut", 1.0f, "head"));
    CHECK(sim->health().severed(pawn) == kSeveredHead);
    CHECK(zoneTestMessages(*sim, pawn, EventType::PawnDismembered) == std::vector<std::string>{"head"});

    // A knife at a corpse's arm: the arm's 50 first, then 4 a blow past 0; the fourth blow past 0 (16) takes it off at
    // the shoulder, and further blows have nothing there to hit.
    const int leftArm = zoneTestZone(*sim, pawn, "Arm");
    for (int i = 0; i < 12; ++i) {
        CHECK(zoneTestCorpseHit(*sim, pawn, "Stab", 4.0f, "left arm"));  // 48 hit points
    }
    CHECK(zoneTestLeft(*sim, pawn, "Arm") > 0.0f);
    CHECK(zoneTestCorpseHit(*sim, pawn, "Stab", 4.0f, "left arm"));  // 2 left, 2 past 0
    CHECK(sim->health().zoneOverkill(pawn, leftArm) == doctest::Approx(2.0f));
    for (int i = 0; i < 2; ++i) {
        CHECK(zoneTestCorpseHit(*sim, pawn, "Stab", 4.0f, "left arm"));
    }
    CHECK(sim->health().severed(pawn) == kSeveredHead);  // 10 past 0: not yet
    CHECK(zoneTestCorpseHit(*sim, pawn, "Stab", 4.0f, "left arm"));
    CHECK(sim->health().severed(pawn) == (kSeveredHead | kSeveredLeftArm));
    CHECK(sim->health().zoneOverkill(pawn, leftArm) == doctest::Approx(0.0f));
    CHECK_FALSE(zoneTestCorpseHit(*sim, pawn, "Stab", 4.0f, "left arm"));

    // Below the elbow first, then the rest of the arm: the pile starts again after each cut.
    CHECK(zoneTestCorpseHit(*sim, pawn, "Cut", 50.0f, "right arm"));
    CHECK(zoneTestCorpseHit(*sim, pawn, "Cut", 13.0f, "right hand"));
    CHECK(sim->health().severed(pawn) == (kSeveredHead | kSeveredLeftArm | kSeveredRightForearm));
    CHECK(zoneTestCorpseHit(*sim, pawn, "Cut", 12.0f, "right arm"));
    CHECK(sim->health().severed(pawn) == (kSeveredHead | kSeveredLeftArm | kSeveredRightForearm));
    CHECK(zoneTestCorpseHit(*sim, pawn, "Cut", 1.0f, "right arm"));
    CHECK(sim->health().severed(pawn) == (kSeveredHead | kSeveredLeftArm | kSeveredRightArm));

    // On the living a limb at 0 piles up too, and comes off at the same quarter (sneed, 2026-11-20: shooting an arm
    // again and again must take it off); the body lives on.
    const Entity living = zoneTestPawn(*sim, 10, 6, true);
    CHECK(zoneTestHit(*sim, living, "Blunt", 75.0f, "left leg"));
    CHECK(zoneTestCorpseHit(*sim, living, "Blunt", 15.0f, "left leg"));
    CHECK_FALSE(zoneTestHealth(*sim, living).dead);
    CHECK(sim->health().severed(living) == 0);
    CHECK(sim->health().zoneOverkill(living, zoneTestZone(*sim, living, "Leg")) == doctest::Approx(15.0f));
    CHECK(zoneTestCorpseHit(*sim, living, "Blunt", 4.0f, "left leg"));  // 19 past 0: a quarter of 75
    CHECK_FALSE(zoneTestHealth(*sim, living).dead);
    CHECK(sim->health().severed(living) == kSeveredLeftLeg);
    CHECK(zoneTestMessages(*sim, living, EventType::PawnDismembered) == std::vector<std::string>{"left leg"});
    // An arm shot again and again: 5 a shot, the eleventh shot past 50 takes it off at the shoulder.
    const Entity shot = zoneTestPawn(*sim, 12, 8, true);
    for (int i = 0; i < 12; ++i) {
        CHECK(zoneTestCorpseHit(*sim, shot, "Bullet", 5.0f, "left arm"));
    }
    CHECK(sim->health().severed(shot) == 0);  // 10 past 0
    CHECK(zoneTestCorpseHit(*sim, shot, "Bullet", 5.0f, "left arm"));
    CHECK(sim->health().severed(shot) == kSeveredLeftArm);
    CHECK_FALSE(zoneTestHealth(*sim, shot).dead);
    // The head is never cut from the living, however much piles on it short of death.
    const Entity head2 = zoneTestPawn(*sim, 16, 8, true);
    CHECK(zoneTestHit(*sim, head2, "Blunt", 30.0f, "torso"));
    CHECK(sim->health().severed(head2) == 0);

    // A limb that heals back above 0 starts again from nothing.
    const Entity healing = zoneTestPawn(*sim, 14, 6, true);
    CHECK(zoneTestHit(*sim, healing, "Blunt", 50.0f, "left arm"));
    CHECK(zoneTestCorpseHit(*sim, healing, "Blunt", 10.0f, "left arm"));
    const int healingArm = zoneTestZone(*sim, healing, "Arm");
    CHECK(sim->health().zoneOverkill(healing, healingArm) == doctest::Approx(10.0f));
    zoneTestRun(*sim, 900);
    CHECK(zoneTestLeft(*sim, healing, "Arm") > 0.0f);
    CHECK(sim->health().zoneOverkill(healing, healingArm) == doctest::Approx(0.0f));

    // Blows piling up on a corpse's chest take a limb off for every quarter of the torso (25) past 0 (sneed,
    // 2026-11-22); one hit 25 past 0 on its own takes the head and every limb at once.
    const Entity chest = zoneTestPawn(*sim, 22, 6, true);
    CHECK(zoneTestHit(*sim, chest, "Blunt", 124.0f, "torso"));
    CHECK(zoneTestHealth(*sim, chest).dead);
    CHECK(sim->health().severed(chest) == 0);  // 24 past 0
    CHECK(zoneTestCorpseHit(*sim, chest, "Stab", 10.0f, "torso"));
    CHECK(sim->health().severed(chest) == kSeveredLeftArm);  // 34: one limb, 9 left on the pile
    CHECK(zoneTestCorpseHit(*sim, chest, "Bomb", 25.0f, "torso"));
    CHECK(sim->health().severed(chest) == (kSeveredHead | kSeveredLeftArm | kSeveredRightArm | kSeveredLeftLeg | kSeveredRightLeg));

    // A blast at a corpse (a rocket) piles all it does past 0, whatever the part had left: 13 takes a whole arm off.
    const Entity blown = zoneTestPawn(*sim, 26, 10, true);
    CHECK(zoneTestHit(*sim, blown, "Blunt", 62.0f, "head"));
    CHECK(zoneTestHealth(*sim, blown).dead);
    CHECK(sim->health().applyHit(blown, sim->health().damageTypeId("Bomb"), 12.0f, zoneTestPart(*sim, blown, "left arm"), true));
    CHECK((sim->health().severed(blown) & kSeveredLeftArm) == 0);
    CHECK(sim->health().applyHit(blown, sim->health().damageTypeId("Bomb"), 13.0f, zoneTestPart(*sim, blown, "right arm"), true));
    CHECK((sim->health().severed(blown) & kSeveredRightArm) != 0);
    sim->things().registry().remove<PlayerControl>(blown);

    // The piles save and load.
    for (const Entity e : {pawn, living, shot, head2, healing, chest}) {
        sim->things().registry().remove<PlayerControl>(e);
    }
    const Entity piled = zoneTestPawn(*sim, 18, 6, false);
    CHECK(zoneTestHit(*sim, piled, "Blunt", 62.0f, "head"));
    SaveLoadResult loaded = loadSim(saveSim(*sim), zoneTestDefs());
    CHECK(loaded.error == "");
    if (loaded.sim == nullptr) {
        return;
    }
    CHECK(loaded.sim->health().zoneOverkill(piled, head) == doctest::Approx(12.0f));
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}

TEST_CASE("Dismemberment: an arm at 0 keeps its hitbox, so shots and blows still land on it and pile up (sneed, 2026-11-22)") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim, 20, 20, true);
    const int arm = zoneTestPart(*sim, pawn, "left arm");
    CHECK(arm >= 0);
    const auto armBox = [&](HitboxView& out) {
        std::vector<HitboxView> boxes;
        CHECK(sim->combat().hitboxesOf(pawn, boxes));
        for (const HitboxView& b : boxes) {
            if (b.part == arm) {
                out = b;
                return true;
            }
        }
        return false;
    };
    HitboxView before;
    if (arm < 0 || !armBox(before)) {
        CHECK(false);
        return;
    }
    // The arm at 0 (alive: an arm alone doesn't kill): the box is still there.
    CHECK(zoneTestHit(*sim, pawn, "Blunt", 50.0f, "left arm"));
    CHECK_FALSE(zoneTestHealth(*sim, pawn).dead);
    CHECK(zoneTestLeft(*sim, pawn, "Arm") == doctest::Approx(0.0f));
    HitboxView after;
    const bool kept = armBox(after);
    CHECK(kept);
    if (!kept) {
        return;
    }
    // A bullet's line from the side through the middle of the arm meets the arm, not the torso behind it.
    const Position& pos = sim->things().registry().get<Position>(pawn);
    const float mx = 0.5f * (after.ax + after.bx);
    const float my = 0.5f * (after.ay + after.by);
    const float mz = 0.5f * (after.az + after.bz);
    float sx = mx - pos.x;
    float sy = my - pos.y;
    const float len = std::sqrt(sx * sx + sy * sy);
    CHECK(len > 0.01f);
    sx /= len;
    sy /= len;
    const TraceHit hit = sim->combat().trace(mx + sx * 2.0f, my + sy * 2.0f, mz, mx - sx * 0.05f, my - sy * 0.05f, mz, 0, kNoEntity,
                                             CellPos{-1000, -1000, 0});
    CHECK(hit.kind == ProjectileHitKind::Pawn);
    CHECK(hit.thing == pawn);
    CHECK(hit.part == arm);
    // Shot again and again where it is at 0, it comes off.
    for (int i = 0; i < 3 && sim->health().severed(pawn) == 0; ++i) {
        CHECK(zoneTestCorpseHit(*sim, pawn, "Bullet", 5.0f, "left arm"));
    }
    CHECK(sim->health().severed(pawn) == kSeveredLeftArm);
    // Once it is off there is nothing left to hit.
    HitboxView gone;
    CHECK_FALSE(armBox(gone));
}

TEST_CASE("Dismemberment: never the protagonist, never an animal") {
    auto sim = zoneTestSim();
    const Entity hero = zoneTestPawn(*sim);
    sim->things().registry().get<Health>(hero).protagonist = true;
    sim->health().refresh(hero);
    CHECK(zoneTestHit(*sim, hero, "Cut", 300.0f, "torso"));
    CHECK(zoneTestHealth(*sim, hero).dead);
    CHECK(zoneTestMessages(*sim, hero, EventType::PawnDismembered).empty());
    CHECK(sim->health().severed(hero) == 0);

    const Entity muffalo = sim->things().spawn("Muffalo", CellPos{20, 20, 0});
    if (muffalo != kNoEntity && sim->health().tracks(muffalo)) {
        Rng rng(3);
        sim->health().applyDamage(muffalo, sim->health().damageTypeId("Blunt"), 500.0f, -1, rng);
        CHECK(zoneTestMessages(*sim, muffalo, EventType::PawnDismembered).empty());
        CHECK(sim->health().severed(muffalo) == 0);
    }
}

TEST_CASE("Severed pieces: what the killing blow took off lies where the body was for 2 days, and saves and loads") {
    auto sim = zoneTestSim();
    const Entity apart = zoneTestPawn(*sim, 26, 6);
    const Entity beheaded = zoneTestPawn(*sim, 18, 6);
    sim->step();
    CHECK(sim->health().severedPieces().empty());
    CHECK(zoneTestHit(*sim, apart, "Blunt", 125.0f, "torso"));
    CHECK(zoneTestHit(*sim, beheaded, "Cut", 63.0f, "head"));
    const std::vector<SeveredPiece>& pieces = sim->health().severedPieces();
    CHECK(pieces.size() == 6);
    if (pieces.size() != 6) {
        return;
    }
    uint16_t bits = 0;
    for (size_t i = 0; i < 5; ++i) {
        CHECK(pieces[i].from == apart);
        CHECK(pieces[i].id == static_cast<uint32_t>(i + 1));
        CHECK(cellOf(Position{pieces[i].x, pieces[i].y, pieces[i].level}) == CellPos{26, 6, 0});
        bits = static_cast<uint16_t>(bits | pieces[i].bit);
    }
    CHECK(bits == (kSeveredHead | kSeveredLeftArm | kSeveredRightArm | kSeveredLeftLeg | kSeveredRightLeg));
    CHECK(pieces[5].from == beheaded);
    CHECK(pieces[5].bit == kSeveredHead);

    Snapshot snap;
    sim->writeSnapshot(snap);
    CHECK(snap.severedPieces.size() == 6);
    if (snap.severedPieces.size() == 6) {
        CHECK(snap.severedPieces[5].from == beheaded);
        CHECK(snap.severedPieces[5].bit == kSeveredHead);
        CHECK(snap.severedPieces[5].decay == doctest::Approx(0.0f).epsilon(0.01));
    }

    SaveLoadResult loaded = loadSim(saveSim(*sim), zoneTestDefs());
    CHECK(loaded.error == "");
    if (loaded.sim == nullptr) {
        return;
    }
    CHECK(loaded.sim->health().severedPieces().size() == 6);
    CHECK(loaded.sim->stateHash() == sim->stateHash());

    // A day on they are half gone, after two they are gone; the next piece gets a new id.
    zoneTestRun(*sim, 86400);
    sim->writeSnapshot(snap);
    CHECK(snap.severedPieces.size() == 6);
    if (!snap.severedPieces.empty()) {
        CHECK(snap.severedPieces[0].decay == doctest::Approx(0.5f).epsilon(0.01));
    }
    zoneTestRun(*sim, 86400 + 60);  // (looked at once a game minute)
    CHECK(sim->health().severedPieces().empty());
    const Entity late = zoneTestPawn(*sim, 30, 6);
    CHECK(zoneTestHit(*sim, late, "Cut", 63.0f, "head"));
    CHECK(sim->health().severedPieces().size() == 1);
    if (!sim->health().severedPieces().empty()) {
        CHECK(sim->health().severedPieces()[0].id == 7);
    }
}

TEST_CASE("Dismemberment: a blast a metre from a corpse throws it and tears a part off (smoke gore)") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim, 20, 20, true);
    sim->submit(DamagePawnCommand{pawn, "Blunt", 62.0f, zoneTestPart(*sim, pawn, "head")});
    zoneTestRun(*sim, 3);
    CHECK(zoneTestHealth(*sim, pawn).dead);
    const uint16_t before = sim->health().severed(pawn);
    MESSAGE("severed after the blow " << before);
    const Position at = sim->things().registry().get<Position>(pawn);
    sim->submit(ExplodeCommand{at.x + 1.0f, at.y, 3.9f, 50.0f, "Bomb", 0.1f, ""});
    zoneTestRun(*sim, 60);
    const Position after = sim->things().registry().get<Position>(pawn);
    const float moved = std::hypot(after.x - at.x, after.y - at.y);
    MESSAGE("severed after the blast " << sim->health().severed(pawn) << ", moved " << moved);
    CHECK(sim->health().severed(pawn) != before);
    CHECK(moved > 0.3f);
    CHECK(after.x < at.x);
}

TEST_CASE("Body zones: a person down from a leg is downed and awake, one knocked out is not (downed voices)") {
    const auto viewOf = [](Sim& sim, Entity pawn) {
        Snapshot snap;
        sim.writeSnapshot(snap);
        const auto it = std::find_if(snap.things.begin(), snap.things.end(), [&](const ThingView& v) { return v.id == pawn; });
        return it == snap.things.end() ? ThingView{} : *it;
    };
    auto sim = zoneTestSim();
    const Entity legs = zoneTestPawn(*sim, 10, 10);
    const Entity head = zoneTestPawn(*sim, 20, 10);
    CHECK_FALSE(sim->health().downedAwake(legs));
    CHECK_FALSE(viewOf(*sim, legs).downedAwake);
    CHECK(zoneTestHit(*sim, legs, "Blunt", 60.0f, "left leg"));
    CHECK(sim->health().downedAwake(legs));
    CHECK(viewOf(*sim, legs).downed);
    CHECK(viewOf(*sim, legs).downedAwake);
    CHECK(zoneTestHit(*sim, head, "Blunt", 20.0f, "neck"));
    CHECK(zoneTestHit(*sim, head, "Blunt", 20.0f, "jaw"));
    CHECK(viewOf(*sim, head).downed);
    CHECK_FALSE(viewOf(*sim, head).downedAwake);
}

TEST_CASE("Dismemberment: overkill on a corpse is kept until it is all in pieces, a limb a quarter of the torso (sneed, 2026-11-22)") {
    auto sim = zoneTestSim(false);  // the pile on bodies killed with nothing off
    const Entity pawn = zoneTestPawn(*sim, 6, 6, true);
    CHECK(zoneTestHit(*sim, pawn, "Blunt", 100.0f, "torso"));
    CHECK(zoneTestHealth(*sim, pawn).dead);
    const int torso = zoneTestZone(*sim, pawn, "Torso");
    // The right leg battered first: it is the first to go when the torso's pile fills.
    CHECK(zoneTestCorpseHit(*sim, pawn, "Blunt", 80.0f, "right leg"));  // 5 past 0, not yet off
    CHECK(sim->health().severed(pawn) == 0);
    CHECK(zoneTestCorpseHit(*sim, pawn, "Stab", 24.0f, "torso"));
    CHECK(sim->health().severed(pawn) == 0);
    CHECK(zoneTestCorpseHit(*sim, pawn, "Stab", 2.0f, "torso"));  // 26
    CHECK(sim->health().severed(pawn) == kSeveredRightLeg);
    CHECK(sim->health().zoneOverkill(pawn, torso) == doctest::Approx(1.0f));
    // Small blows on the trunk: the other 3 limbs, then the head (100 more piled; 1 + 100 = 101, 1 left over).
    for (int i = 0; i < 8; ++i) {
        CHECK(zoneTestCorpseHit(*sim, pawn, "Stab", 12.5f, "torso"));
    }
    const uint16_t all = kSeveredHead | kSeveredLeftArm | kSeveredRightArm | kSeveredLeftLeg | kSeveredRightLeg;
    CHECK(sim->health().severed(pawn) == all);
    CHECK_FALSE(sim->health().gibbed(pawn));
    CHECK(sim->health().zoneOverkill(pawn, torso) == doctest::Approx(1.0f));
    const std::vector<std::string> messages = zoneTestMessages(*sim, pawn, EventType::PawnDismembered);
    CHECK(messages.size() == 5);
    if (messages.size() != 5) {
        return;
    }
    CHECK(messages.front() == "right leg");
    CHECK(messages.back() == "head");  // the head goes last, once no limb is left

    // What a cut limb piled past its quarter goes on to the torso: a 40 blow on a dead arm at 0 takes it off (13) and
    // leaves 27 for the torso, which takes another limb.
    const Entity second = zoneTestPawn(*sim, 12, 6, true);
    CHECK(zoneTestHit(*sim, second, "Blunt", 100.0f, "torso"));
    CHECK(zoneTestCorpseHit(*sim, second, "Blunt", 50.0f, "left arm"));
    CHECK(sim->health().severed(second) == 0);
    CHECK(zoneTestCorpseHit(*sim, second, "Blunt", 40.0f, "left arm"));
    CHECK((sim->health().severed(second) & kSeveredLeftArm) != 0);
    int pieces = 0;
    for (uint16_t bits = sim->health().severed(second); bits != 0; bits = static_cast<uint16_t>(bits & (bits - 1))) {
        ++pieces;
    }
    CHECK(pieces == 2);
}

TEST_CASE("Dismemberment: the bare trunk bursts into gibs at another quarter piled past 0; nothing is left to hit (sneed, 2026-11-22)") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim, 6, 6, true);
    CHECK(zoneTestHit(*sim, pawn, "Blunt", 125.0f, "torso"));  // 25 past 0 in one hit: head and every limb off
    const uint16_t all = kSeveredHead | kSeveredLeftArm | kSeveredRightArm | kSeveredLeftLeg | kSeveredRightLeg;
    CHECK(sim->health().severed(pawn) == all);
    const int torso = zoneTestZone(*sim, pawn, "Torso");
    CHECK(sim->health().zoneOverkill(pawn, torso) == doctest::Approx(0.0f));
    CHECK(zoneTestCorpseHit(*sim, pawn, "Stab", 24.0f, "torso"));
    CHECK_FALSE(sim->health().gibbed(pawn));
    CHECK(sim->health().takesCorpseHits(pawn));
    CHECK(zoneTestCorpseHit(*sim, pawn, "Stab", 2.0f, "torso"));  // 26: it bursts
    CHECK(sim->health().gibbed(pawn));
    CHECK(sim->health().severed(pawn) == (all | kSeveredTrunk));
    CHECK(zoneTestMessages(*sim, pawn, EventType::PawnGibbed).size() == 1);
    CHECK(zoneTestMessages(*sim, pawn, EventType::PawnDied).size() <= 1);  // it died once, not again as it burst
    // Nothing is left to hit: no hitbox, no corpse hits, no second burst.
    CHECK_FALSE(sim->health().takesCorpseHits(pawn));
    CHECK_FALSE(sim->health().hasPart(pawn, 0));
    CHECK_FALSE(zoneTestCorpseHit(*sim, pawn, "Stab", 50.0f, "torso"));
    CHECK(zoneTestMessages(*sim, pawn, EventType::PawnGibbed).size() == 1);
    zoneTestRun(*sim, 60);
    CHECK(sim->health().gibbed(pawn));
    // The snapshot tells Unreal (it hides the body and throws the gibs), and a save keeps it.
    Snapshot snap;
    sim->writeSnapshot(snap);
    bool seen = false;
    for (const ThingView& view : snap.things) {
        if (view.id == pawn) {
            seen = true;
            CHECK((view.severed & kSeveredTrunk) != 0);
        }
    }
    CHECK(seen);
    SaveLoadResult loaded = loadSim(saveSim(*sim), zoneTestDefs());
    CHECK(loaded.error == "");
    if (loaded.sim != nullptr) {
        CHECK(loaded.sim->health().gibbed(pawn));
        CHECK(loaded.sim->stateHash() == sim->stateHash());
    }

    // One hit far past 0 (a rocket in the chest): everything off and the trunk burst at once (125 + 25 past 0).
    const Entity blown = zoneTestPawn(*sim, 12, 6, true);
    CHECK(zoneTestHit(*sim, blown, "Bomb", 150.0f, "torso"));
    CHECK(sim->health().gibbed(blown));
    CHECK(zoneTestMessages(*sim, blown, EventType::PawnDismembered).size() == 5);
}

TEST_CASE("Dismemberment: a hard blast piece tears a living arm or leg off; never the head (sneed, 2026-11-22)") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim, 6, 6, true);
    const int arm = zoneTestPart(*sim, pawn, "left arm");
    CHECK_FALSE(sim->health().blastTear(pawn, arm, 14.0f));  // under 0.3 of 50
    CHECK(sim->health().blastTear(pawn, arm, 15.0f));
    CHECK(sim->health().severed(pawn) == kSeveredLeftArm);
    CHECK_FALSE(zoneTestHealth(*sim, pawn).dead);
    CHECK_FALSE(sim->health().blastTear(pawn, zoneTestPart(*sim, pawn, "head"), 50.0f));
    CHECK_FALSE(sim->health().blastTear(pawn, zoneTestPart(*sim, pawn, "torso"), 100.0f));
    // A foot: below the knee.
    CHECK(sim->health().blastTear(pawn, zoneTestPart(*sim, pawn, "left foot"), 30.0f));
    CHECK((sim->health().severed(pawn) & kSeveredLeftLowerLeg) != 0);
}

TEST_CASE("Blasts: a rocket at people's feet throws them down metres away and tears limbs off some of them") {
    int torn = 0;
    int thrown = 0;
    const int people = 12;
    for (int i = 0; i < people; ++i) {
        SimSettings settings;
        settings.seed = 500 + static_cast<uint64_t>(i);
        settings.mapSize = 64;
        settings.flatMap = true;
        settings.pawns = 0;
        settings.items = 0;
        auto sim = std::make_unique<Sim>(settings, zoneTestDefs());
        const Entity pawn = zoneTestPawn(*sim, 20, 20, false);
        zoneTestRun(*sim, 2);
        const Position at = sim->things().registry().get<Position>(pawn);
        const float angle = 6.2831853f * static_cast<float>(i) / static_cast<float>(people);
        const float bx = at.x + 0.8f * std::cos(angle);
        const float by = at.y + 0.8f * std::sin(angle);
        sim->submit(ExplodeCommand{bx, by, 3.9f, 50.0f, "Bomb", 0.1f, ""});
        zoneTestRun(*sim, 90);
        const Position after = sim->things().registry().get<Position>(pawn);
        const float moved = std::hypot(after.x - at.x, after.y - at.y);
        const float away = (after.x - at.x) * (at.x - bx) + (after.y - at.y) * (at.y - by);
        thrown += moved > 1.5f && away > 0.0f ? 1 : 0;
        for (uint16_t bits = sim->health().severed(pawn); bits != 0; bits = static_cast<uint16_t>(bits & (bits - 1))) {
            ++torn;
        }
        MESSAGE("person " << i << ": moved " << moved << ", severed " << sim->health().severed(pawn) << ", dead "
                          << zoneTestHealth(*sim, pawn).dead);
    }
    MESSAGE(torn << " pieces off, " << thrown << " of " << people << " thrown past 1.5 m");
    CHECK(torn >= people / 3);
    CHECK(thrown >= people * 3 / 4);
}

TEST_CASE("Dismemberment: rockets on a corpse burst its trunk (smoke gore phase gibs)") {
    int burst = 0;
    for (int seed = 0; seed < 8; ++seed) {
        SimSettings settings;
        settings.seed = 900 + static_cast<uint64_t>(seed);
        settings.mapSize = 64;
        settings.flatMap = true;
        settings.pawns = 0;
        settings.items = 0;
        auto sim = std::make_unique<Sim>(settings, zoneTestDefs());
        const Entity pawn = zoneTestPawn(*sim, 20, 20, true);
        sim->submit(DamagePawnCommand{pawn, "Blunt", 62.0f, zoneTestPart(*sim, pawn, "head")});
        zoneTestRun(*sim, 3);
        Position at = sim->things().registry().get<Position>(pawn);
        sim->submit(ExplodeCommand{at.x + 1.0f, at.y, 3.9f, 50.0f, "Bomb", 0.1f, ""});
        zoneTestRun(*sim, 60);
        int blasts = 0;
        for (; blasts < 4 && !sim->health().gibbed(pawn); ++blasts) {
            at = sim->things().registry().get<Position>(pawn);
            sim->submit(ExplodeCommand{at.x + 0.3f, at.y, 1.6f, 120.0f, "Bomb", 0.1f, ""});
            zoneTestRun(*sim, 18);
        }
        MESSAGE("seed " << seed << ": severed " << sim->health().severed(pawn) << " after " << blasts << " blasts, torso pile "
                        << sim->health().zoneOverkill(pawn, zoneTestZone(*sim, pawn, "Torso")));
        burst += sim->health().gibbed(pawn) ? 1 : 0;
    }
    CHECK(burst == 8);
}

TEST_CASE("Dismemberment: a rocket a metre from a dressed corpse tears something off every time, from any side") {
    for (int i = 0; i < 8; ++i) {
        SimSettings settings;
        settings.seed = 700 + static_cast<uint64_t>(i);
        settings.mapSize = 64;
        settings.flatMap = true;
        settings.pawns = 0;
        settings.items = 0;
        auto sim = std::make_unique<Sim>(settings, zoneTestPileDefs());
        const Entity pawn = zoneTestPawn(*sim, 20, 20, false);
        sim->submit(DamagePawnCommand{pawn, "Blunt", 62.0f, zoneTestPart(*sim, pawn, "head")});
        zoneTestRun(*sim, 3);
        CHECK(zoneTestHealth(*sim, pawn).dead);
        const uint16_t before = sim->health().severed(pawn);
        const Position at = sim->things().registry().get<Position>(pawn);
        const float angle = 6.2831853f * static_cast<float>(i) / 8.0f;
        sim->submit(ExplodeCommand{at.x + std::cos(angle), at.y + std::sin(angle), 3.9f, 50.0f, "Bomb", 0.1f, ""});
        zoneTestRun(*sim, 10);
        MESSAGE("side " << i << ": severed " << before << " -> " << sim->health().severed(pawn));
        CHECK((sim->health().severed(pawn) != before || sim->health().gibbed(pawn)));
    }
}

namespace {

// A dead body lying at (x, y), killed by a blow that leaves its head and limbs on with nothing piled past 0 (the torso at
// exactly 0).
Entity zoneTestCorpse(Sim& sim, int x, int y) {
    const Entity body = zoneTestPawn(sim, x, y, false);
    sim.submit(DamagePawnCommand{body, "Blunt", 100.0f, zoneTestPart(sim, body, "torso")});
    zoneTestRun(sim, 3);
    return body;
}

// The player's gun fired again and again at a spot on a corpse as Unreal draws it (its ragdoll, DrawnAim), until `bit`
// comes off or `most` shots have gone. Returns the shots it took, or -1 if the piece never came off.
int zoneTestShootCorpse(Sim& sim, Entity shooter, Entity body, const std::string& label, float dx, float dy, float up,
                        uint16_t bit, int most) {
    const int part = sim.combat().hitboxPart(body, label);
    if (part < 0) {
        return -1;
    }
    int fired = 0;
    for (int step = 0; step < 40000; ++step) {
        const bool off = (sim.health().severed(body) & bit) != 0;
        if (off || fired >= most) {
            if (sim.things().registry().view<Projectile>().empty()) {
                break;
            }
        } else if (sim.combat().shotReadyIn(shooter) == 0) {
            const Position& at = sim.things().registry().get<Position>(body);
            ShootCommand shot{shooter, kNoEntity, at.x + dx, at.y + dy, up, true};
            shot.aimPawn = body;
            shot.aimPart = part;
            shot.aimDx = dx;
            shot.aimDy = dy;
            shot.aimUp = up;
            sim.submit(shot);
        }
        sim.step();
        for (const Event& e : sim.events()) {
            fired += e.type == EventType::ShotFired && e.thing == shooter ? 1 : 0;
        }
    }
    return (sim.health().severed(body) & bit) != 0 ? fired : -1;
}

}  // namespace

TEST_CASE("Dismemberment: a pistol shot again and again at a corpse's leg, then its head, takes them off (sneed, 2026-11-23)") {
    auto sim = zoneTestSim(false);  // the pile on bodies killed with nothing off
    const Entity shooter = sim->things().spawn("Human", CellPos{20, 20, 0});
    sim->combat().equip(shooter, sim->things().make(sim->defs().idOf("Things", "Gun_Autopistol")));
    const Entity body = zoneTestCorpse(*sim, 26, 20);
    CHECK(zoneTestHealth(*sim, body).dead);
    CHECK(sim->health().severed(body) == 0);
    if (!zoneTestHealth(*sim, body).dead) {
        return;
    }
    // The drawn leg and head lie well off where the sim's lying body has them (a ragdoll falls its own way): only the
    // crosshair's spot on the drawn body (DrawnAim) brings the bullet to that part. Before the fix a dead body's spot was
    // dropped, the bullet went to the ground or the chest, and the leg's pile never grew.
    // An autopistol bullet does 5 (RimWorld's 10, halved by tuning): the leg's 75, then 19 past 0, about 19 shots.
    const int legShots = zoneTestShootCorpse(*sim, shooter, body, "left leg", -0.2f, 0.75f, 0.12f, kSeveredLeftLeg, 60);
    MESSAGE("the leg came off after " << legShots << " pistol shots");
    CHECK(legShots > 0);
    CHECK(legShots <= 40);
    CHECK((sim->health().severed(body) & kSeveredLeftLeg) != 0);
    // The head the same way: 50, then 13 past 0.
    const int headShots = zoneTestShootCorpse(*sim, shooter, body, "head", 0.55f, -0.6f, 0.15f, kSeveredHead, 60);
    MESSAGE("the head came off after " << headShots << " pistol shots");
    CHECK(headShots > 0);
    CHECK(headShots <= 30);
    CHECK((sim->health().severed(body) & kSeveredHead) != 0);
}

TEST_CASE("Dismemberment: a knife hacking at a corpse takes a piece off within a few dozen blows (sneed, 2026-11-23)") {
    auto sim = zoneTestSim(false);  // the pile on bodies killed with nothing off
    const Entity hero = sim->things().spawn("Human", CellPos{30, 30, 0});
    sim->combat().equip(hero, sim->things().make(sim->defs().idOf("Things", "Melee_Knife")));
    sim->things().registry().emplace<Colonist>(hero);
    sim->jobs().addWorker(hero);
    sim->submit(ControlPawnCommand{hero});
    sim->step();
    const Entity body = zoneTestCorpse(*sim, 31, 30);
    CHECK(zoneTestHealth(*sim, body).dead);
    Posture& facing = sim->things().registry().get<Posture>(hero);
    facing.facingX = 1.0f;
    facing.facingY = 0.0f;
    CHECK(sim->melee().corpseAhead(hero) == body);
    if (sim->melee().corpseAhead(hero) != body) {
        return;
    }
    int swings = 0;
    int hits = 0;
    for (; swings < 80 && sim->health().severed(body) == 0; ++swings) {
        std::string why;
        sim->things().registry().remove<Stamina>(hero);  // back to back blows: a fresh bar each time
        if (!sim->melee().attack(hero, kNoEntity, true, &why)) {
            MESSAGE(why);
            break;
        }
        for (int s = 0; s < 200 && !(s > 2 && sim->melee().ready(hero)); ++s) {
            sim->step();
            for (const Event& e : sim->events()) {
                hits += e.type == EventType::MeleeHit && e.target == body && e.message == "hit" ? 1 : 0;
            }
        }
    }
    MESSAGE("knife: " << hits << " of " << swings << " swings landed before a piece came off (severed "
                      << sim->health().severed(body) << ")");
    CHECK(sim->health().severed(body) != 0);
    CHECK(swings <= 60);
}

TEST_CASE("Dismemberment: a pawn killed outright, never downed, loses the part struck; a torso blow every limb and the head (sneed, 2026-11-30)") {
    auto sim = zoneTestSim();
    // One blow to the head of a pawn on its feet, only 1 past 0: the head comes off.
    const Entity head = zoneTestPawn(*sim, 6, 6, true);
    CHECK(zoneTestHit(*sim, head, "Blunt", 51.0f, "head"));
    CHECK(zoneTestHealth(*sim, head).dead);
    CHECK(sim->health().severed(head) == kSeveredHead);
    CHECK(zoneTestMessages(*sim, head, EventType::PawnDismembered) == std::vector<std::string>{"head"});

    // The torso at half and an arm at 0 (on its feet, not downed): a blow on the other arm's hand kills, and takes the
    // forearm off.
    const Entity hand = zoneTestPawn(*sim, 10, 6, true);
    CHECK(zoneTestHit(*sim, hand, "Blunt", 50.0f, "torso"));
    CHECK(zoneTestHit(*sim, hand, "Blunt", 50.0f, "left arm"));
    CHECK_FALSE(zoneTestHealth(*sim, hand).downed);
    CHECK(zoneTestHit(*sim, hand, "Blunt", 45.0f, "right arm"));
    CHECK_FALSE(zoneTestHealth(*sim, hand).dead);
    const bool handDowned = zoneTestHealth(*sim, hand).downed;
    CHECK(zoneTestHit(*sim, hand, "Cut", 6.0f, "right hand"));
    CHECK(zoneTestHealth(*sim, hand).dead);
    CHECK(sim->health().severed(hand) == (handDowned ? 0 : kSeveredRightForearm));

    // A torso blow that kills a pawn on its feet: the head and all four limbs, even only 1 past 0.
    const Entity torso = zoneTestPawn(*sim, 14, 6, true);
    CHECK(zoneTestHit(*sim, torso, "Blunt", 101.0f, "torso"));
    CHECK(zoneTestHealth(*sim, torso).dead);
    CHECK(sim->health().severed(torso) == (kSeveredHead | kSeveredLeftArm | kSeveredRightArm | kSeveredLeftLeg | kSeveredRightLeg));
    CHECK(zoneTestMessages(*sim, torso, EventType::PawnDismembered).size() == 5);
    CHECK(zoneTestMessages(*sim, torso, EventType::PawnDied).size() == 1);

    // Downed first, then killed with little to spare: nothing comes off (the old rule).
    const Entity downed = zoneTestPawn(*sim, 18, 6, true);
    CHECK(zoneTestHit(*sim, downed, "Blunt", 70.0f, "left leg"));
    CHECK(zoneTestHealth(*sim, downed).downed);
    CHECK(zoneTestHit(*sim, downed, "Blunt", 51.0f, "head"));
    CHECK(zoneTestHealth(*sim, downed).dead);
    CHECK(sim->health().severed(downed) == 0);

    // The protagonist is never cut up.
    const Entity me = zoneTestPawn(*sim, 22, 6, true);
    sim->things().registry().get<Health>(me).protagonist = true;
    CHECK(zoneTestHit(*sim, me, "Blunt", 200.0f, "head"));
    CHECK(sim->health().severed(me) == 0);
}

TEST_CASE("Crawling: a blast punts a crawler along the ground (no knock-down clip), it lies still, then crawls on (sneed 2026-12-09)") {
    auto sim = zoneTestSim();
    const Entity pawn = zoneTestPawn(*sim, 20, 20);
    const Entity raider = sim->things().spawn("Human", CellPos{15, 20, 0});
    sim->submit(SetFactionCommand{raider, 2});
    sim->step();
    entt::registry& reg = sim->things().registry();
    reg.emplace<Stunned>(raider).stepsLeft = 100000;
    CHECK(zoneTestHit(*sim, pawn, "Blunt", 80.0f, "torso"));
    sim->step();
    if (!sim->health().incapacitated(pawn)) {
        FAIL_CHECK("not downed");
        return;
    }
    sim->stepMany(60);
    const Position before = reg.get<Position>(pawn);
    Explosion ex;
    ex.x = before.x - 1.2f;
    ex.y = before.y;
    ex.z = sim->map().heightAt(ex.x, ex.y) + 0.2f;
    ex.radius = 3.0f;
    ex.damage = 4.0f;
    ex.damageType = sim->defs().idOf("DamageTypes", "Bomb");
    const ExplosionResult result = sim->combat().explode(ex);
    if (reg.get<Health>(pawn).dead) {
        return;  // the blast finished it: nothing to crawl on
    }
    CHECK(result.pawnsPunted == 1);
    CHECK_FALSE(reg.all_of<KnockedDown>(pawn));
    CHECK(reg.all_of<BlastPunted>(pawn));
    // A game saved while it lies still knows it: the copy waits just as long before the pawn crawls on.
    SaveLoadResult loaded = loadSim(saveSim(*sim), zoneTestPileDefs());
    CHECK_MESSAGE(loaded.error.empty(), loaded.error);
    if (loaded.sim != nullptr) {
        const BlastPunted* kept = loaded.sim->things().registry().try_get<BlastPunted>(pawn);
        CHECK((kept != nullptr && kept->stepsLeft == reg.get<BlastPunted>(pawn).stepsLeft));
    }
    const BodyMotion* bm = reg.try_get<BodyMotion>(pawn);
    CHECK((bm == nullptr || !bm->clip.valid()));  // no standing knock-down clip
    sim->stepMany(20);
    const Position thrown = reg.get<Position>(pawn);
    CHECK(thrown.x > before.x + 0.1f);  // slid away from the blast
    // Lies still through the rest, then crawls on.
    sim->stepMany(40);
    const Position resting = reg.get<Position>(pawn);
    CHECK(std::hypot(resting.x - thrown.x, resting.y - thrown.y) < 0.05f);
    // A save made during the rest keeps it: the copy doesn't crawl off early.
    SaveLoadResult copy = loadSim(saveSim(*sim), zoneTestDefs());
    CHECK(copy.sim != nullptr);
    if (copy.sim != nullptr) {
        const BlastPunted* kept = copy.sim->things().registry().try_get<BlastPunted>(pawn);
        CHECK((kept != nullptr && kept->stepsLeft == reg.get<BlastPunted>(pawn).stepsLeft));
    }
    sim->stepMany(kBlastPuntRestSteps);
    CHECK_FALSE(reg.all_of<BlastPunted>(pawn));
    sim->stepMany(300);
    const Position later = reg.get<Position>(pawn);
    CHECK(std::hypot(later.x - resting.x, later.y - resting.y) > 0.3f);
}
