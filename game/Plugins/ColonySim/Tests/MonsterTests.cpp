#include "ColonySim/Animals.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Health.h"
#include "ColonySim/Monsters.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Save.h"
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

// These tests check docs/design/monsters.md.

#define MONSTER_REQUIRE(...)                                   \
    do {                                                       \
        const bool monsterOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(monsterOk, #__VA_ARGS__);                \
        if (!monsterOk) {                                      \
            return;                                            \
        }                                                      \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> monsterDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        namespace fs = std::filesystem;
        const fs::path root = fs::path(COLONY_DATA_DIR);
        std::vector<DefSource> sources;
        std::vector<fs::path> files;
        for (const auto& entry : fs::recursive_directory_iterator(root / "defs")) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        for (const fs::path& file : files) {
            std::ifstream in(file, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            sources.push_back(DefSource{file.parent_path().filename().string(), file.filename().string(), text.str()});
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

std::unique_ptr<Sim> monsterSim(uint64_t seed = 11, int size = 128, bool colonists = true) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = size;
    settings.flatMap = true;
    settings.scenario = colonists ? "Crashlanded" : "";
    return std::make_unique<Sim>(settings, monsterDefs());
}

size_t monsterCount(Sim& sim, const char* def) {
    const DefId id = sim.defs().idOf("Things", def);
    size_t n = 0;
    for (const auto [e, thing] : sim.things().registry().view<const Thing>().each()) {
        n += thing.def == id && sim.things().spawned(e) ? 1 : 0;
    }
    return n;
}

int monsterJelly(Sim& sim) {
    const DefId id = sim.defs().idOf("Things", "InsectJelly");
    int n = 0;
    for (const auto [e, thing, stack] : sim.things().registry().view<const Thing, const StackCount>().each()) {
        n += thing.def == id && sim.things().spawned(e) ? stack.count : 0;
    }
    return n;
}

std::vector<Entity> monsterPawnsOf(Sim& sim, FactionId side) {
    std::vector<Entity> out;
    for (const auto [e, faction] : sim.things().registry().view<const Faction>().each()) {
        if (faction.id == side) {
            out.push_back(e);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

}  // namespace

TEST_CASE("Monsters: the wiki's numbers are in the defs") {
    const auto defs = monsterDefs();
    const Def& scyther = defs->get(defs->idOf("Things", "Mech_Scyther"));
    CHECK(scyther.number("race.baseHealthScale") == doctest::Approx(1.32));
    CHECK(scyther.number("naturalMitigation.sharp") == doctest::Approx(20.0));  // half RimWorld's 40% (docs/design/armour.md)
    CHECK(scyther.number("race.combatPower") == 150);
    CHECK(scyther.number("stats.moveSpeed") * 30 == doctest::Approx(4.7).epsilon(0.001));
    CHECK(defs->get(defs->idOf("Things", "Mech_Lancer")).text("race.weapon") == "Gun_ChargeLance");
    CHECK(defs->get(defs->idOf("Things", "Mech_Centipede")).number("race.baseBodySize") == doctest::Approx(3.0));
    CHECK(defs->get(defs->idOf("Things", "Megaspider")).number("race.combatPower") == 150);
    CHECK(defs->get(defs->idOf("Things", "Megascarab")).number("naturalMitigation.sharp") == doctest::Approx(36.0));
    CHECK(defs->get(defs->idOf("Things", "Hive")).number("stats.maxHitPoints") == 130);
}

TEST_CASE("Monsters: mechanoids neither bleed nor hurt, and their hulls turn blows") {
    auto sim = monsterSim();
    const Entity mech = sim->things().spawn("Mech_Scyther", CellPos{20, 20, 0});
    const Entity human = sim->things().spawn("Human", CellPos{25, 20, 0});
    MONSTER_REQUIRE(mech != kNoEntity);
    MONSTER_REQUIRE(human != kNoEntity);
    Rng rng(5);
    const DefId cut = sim->health().damageTypeId("Cut");
    const std::vector<std::string> labels = sim->health().partLabels(sim->things().registry().get<Thing>(human).def);
    const int humanArm = static_cast<int>(std::find(labels.begin(), labels.end(), "left arm") - labels.begin());
    for (int i = 0; i < 3; ++i) {
        sim->health().applyDamage(mech, cut, 6.0f, -1, rng);
        sim->health().applyDamage(human, cut, 6.0f, humanArm, rng);  // 18 of the arm's 50: it bleeds (body zones)
    }
    sim->step();
    HealthReport mechReport, humanReport;
    MONSTER_REQUIRE(sim->healthReport(mech, mechReport));
    MONSTER_REQUIRE(sim->healthReport(human, humanReport));
    CHECK(humanReport.bleedPerDay > 0.0f);
    CHECK(mechReport.bleedPerDay == 0.0f);
    CHECK(mechReport.pain == 0.0f);
    // Hull: a scyther's 10% blunt and 20% sharp take a bullet (75% blunt, 25% sharp) down every time, never to 0.
    const DefId bullet = sim->health().damageTypeId("Bullet");
    for (uint64_t seed = 1; seed <= 50; ++seed) {
        const PawnHitResult r = sim->combat().hitPawn(mech, 0, bullet, 10.0f, 0.0f, seed);
        CHECK_FALSE(r.deflected);
        CHECK(r.amount == doctest::Approx(7.5f / 1.1f + 2.5f / 1.2f));
        const PawnHitResult h = sim->combat().hitPawn(human, 0, bullet, 10.0f, 0.0f, seed);
        CHECK(h.amount == doctest::Approx(10.0f));
    }
}

TEST_CASE("Monsters: an infestation grows mounds and sends insects after the colony") {
    auto sim = monsterSim();
    MONSTER_REQUIRE(sim->setupErrors().empty());
    std::string error;
    MONSTER_REQUIRE(sim->monsters().infest(900.0f, error));
    CHECK(sim->monsters().hiveCount() == 1);  // in the open: only the first mound may stand without a roof
    const size_t insects = monsterCount(*sim, "Megascarab") + monsterCount(*sim, "Spelopede") + monsterCount(*sim, "Megaspider");
    CHECK(insects >= 3);
    sim->step();
    // No jelly yet; a day and a half later every mound has made some, and the nest has bred.
    CHECK(monsterJelly(*sim) == 0);
    const size_t hives = sim->monsters().hiveCount();
    sim->stepMany(kSecondsPerDay * 3 / 2);
    CHECK(monsterJelly(*sim) >= 20 * static_cast<int>(hives));
}

TEST_CASE("Monsters: insects guard their mound: they go for a colonist who comes near it and leave one far off alone") {
    // RimWorld's insects defend their hive; ours hunted every colonist within 60 m, and the year run's infestations killed
    // colonies that never went near the mound (docs/design/colony-scenario.md "Sixth pass").
    auto sim = monsterSim(11, 128, false);
    const Entity hive = sim->monsters().spawnHive(CellPos{60, 60, 0});
    const Entity insect = sim->things().spawn("Megaspider", CellPos{72, 60, 0});  // 12 m from its mound
    const Entity colonist = sim->things().spawn("Human", CellPos{110, 110, 0});
    MONSTER_REQUIRE(hive != kNoEntity);
    MONSTER_REQUIRE(insect != kNoEntity);
    MONSTER_REQUIRE(colonist != kNoEntity);
    (void)sim->things().registry().get_or_emplace<Colonist>(colonist);
    entt::registry& reg = sim->things().registry();
    const auto hold = [&](float x, float y, int seconds) {
        for (int i = 0; i < seconds; ++i) {
            Position& p = reg.get<Position>(colonist);
            p.x = x;
            p.y = y;
            reg.emplace_or_replace<Stunned>(colonist, Stunned{5});
            reg.replace<Health>(colonist, Health{});
            sim->health().refresh(colonist);
            sim->step();
        }
    };
    const auto fromMound = [&]() {
        const Position& p = reg.get<Position>(insect);
        return std::hypot(p.x - 60.5f, p.y - 60.5f);
    };
    hold(110.5f, 110.5f, 900);  // 70 m off
    CHECK(reg.get<Animal>(insect).temper == AnimalTemper::Calm);
    CHECK_FALSE(sim->animals().hostile(insect));
    CHECK(fromMound() < 11.0f);  // it walked home
    hold(70.5f, 60.5f, 120);     // 10 m from the mound
    CHECK(reg.get<Animal>(insect).temper == AnimalTemper::Manhunter);
    hold(110.5f, 110.5f, 900);   // gone again, far off
    CHECK(reg.get<Animal>(insect).temper == AnimalTemper::Calm);
    CHECK(fromMound() < 11.0f);
}

TEST_CASE("Monsters: a destroyed mound leaves 30 jelly, and a mound takes no more than 40 around it") {
    // No colonists: they pick up the landing's guns and shoot the mound down in the first hour.
    auto sim = monsterSim(11, 128, false);
    const Entity hive = sim->monsters().spawnHive(CellPos{60, 60, 0});
    MONSTER_REQUIRE(hive != kNoEntity);
    sim->stepMany(kSecondsPerDay * 4);
    CHECK_FALSE(sim->fire().home(CellPos{61, 60, 0}));  // no home area round a mound, so nobody cleans or repairs there
    CHECK(monsterJelly(*sim) <= 60);  // 40 cap plus at most one batch that came in as the cap was checked
    CHECK(monsterJelly(*sim) >= 20);
    // Forbidden till the player says otherwise, as in RimWorld, so no cook walks into the nest for it.
    const DefId jelly = sim->defs().idOf("Things", "InsectJelly");
    for (const auto [e, thing, stack] : sim->things().registry().view<const Thing, const StackCount>().each()) {
        if (thing.def == jelly && sim->things().spawned(e)) {
            CHECK(sim->things().registry().all_of<Forbidden>(e));
        }
    }
    const int before = monsterJelly(*sim);
    sim->submit(ExplodeCommand{60.5f, 60.5f, 1.9f, 400.0f, "Bomb", 0.1f, ""});  // a blast kills it inside a step
    sim->stepMany(3);
    CHECK(monsterJelly(*sim) == before + 30);
    CHECK(sim->monsters().hiveCount() == 0);
}

TEST_CASE("Monsters: a Remnant cluster walks in armed and fights the colony") {
    auto sim = monsterSim();
    std::string error;
    MONSTER_REQUIRE(sim->monsters().remnantCluster(1200.0f, 3, error));  // the dearest costs 400
    const FactionId side = sim->raids().factionId("Remnant");
    const std::vector<Entity> mechs = monsterPawnsOf(*sim, side);
    MONSTER_REQUIRE(mechs.size() >= 2);
    bool armed = false;
    for (const Entity m : mechs) {
        armed = armed || sim->things().registry().all_of<Gear>(m);
    }
    CHECK(armed);
    CHECK(sim->homeFought());
    const Position start = sim->things().registry().get<Position>(mechs[0]);
    sim->stepMany(1200);
    const Position now = sim->things().registry().get<Position>(mechs[0]);
    CHECK(std::hypot(now.x - start.x, now.y - start.y) > 5.0f);
    // The colonists see them and the alarm sounds.
    sim->stepMany(1800);
    CHECK(sim->raids().state().alarm);
}

TEST_CASE("Monsters: the threat command, a bad kind, and saving") {
    auto sim = monsterSim();
    sim->submit(StartThreatCommand{"Infestation", 500.0f, -1});
    sim->submit(StartThreatCommand{"Locusts", 0.0f, -1});
    sim->step();
    size_t failed = 0;
    for (const Event& e : sim->events()) {
        failed += e.type == EventType::CommandFailed ? 1 : 0;
    }
    CHECK(failed == 1);
    CHECK(sim->monsters().hiveCount() >= 1);
    sim->stepMany(100);
    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult loaded = loadSim(bytes, monsterDefs());
    MONSTER_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->monsters().hiveCount() == sim->monsters().hiveCount());
    sim->stepMany(200);
    loaded.sim->stepMany(200);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}

TEST_CASE("Monsters: a machine is never downed; it fights on until destroyed, and sheds by its whole health") {
    // sneed 2026-11-30: "machines never get downed. they just reach a point where they are eventually destroyed".
    auto sim = monsterSim(11, 128, false);
    sim->submit(SpawnThingCommand{"Mech_Militor", CellPos{30, 30, 0}});
    sim->submit(SpawnThingCommand{"Mech_Centipede", CellPos{40, 30, 0}});
    sim->step();
    const entt::registry& reg = sim->things().registry();
    Entity trooper = kNoEntity;
    Entity centroid = kNoEntity;
    for (const auto [e, thing] : reg.view<const Thing>().each()) {
        const std::string& name = sim->defs().get(thing.def).defName();
        trooper = name == "Mech_Militor" ? e : trooper;
        centroid = name == "Mech_Centipede" ? e : centroid;
    }
    MONSTER_REQUIRE(trooper != kNoEntity);
    MONSTER_REQUIRE(centroid != kNoEntity);
    // The spawn command arms a machine with its own gun and makes no colonist of it.
    const Gear* gear = reg.try_get<Gear>(trooper);
    MONSTER_REQUIRE(gear != nullptr);
    MONSTER_REQUIRE(gear->weapon != kNoEntity);
    CHECK(sim->defs().get(reg.get<Thing>(gear->weapon).def).defName() == "Gun_MiniShotgun");
    CHECK(sim->defs().get(reg.get<Thing>(reg.get<Gear>(centroid).weapon).def).defName() == "Gun_Minigun");
    CHECK(sim->wholeHealth(centroid) == doctest::Approx(1.0f));

    // Blow by blow: never downed on the way; destroyed in the end; its whole health falls as it goes.
    float last = 1.0f;
    bool everDowned = false;
    bool fell = false;
    for (int i = 0; i < 400 && !reg.get<Health>(trooper).dead; ++i) {
        sim->submit(DamagePawnCommand{trooper, "Bullet", 4.0f, -1});
        sim->step();
        everDowned = everDowned || reg.get<Health>(trooper).downed;
        const float now = sim->wholeHealth(trooper);
        fell = fell || now < last;
        last = now;
    }
    CHECK_FALSE(everDowned);
    CHECK(fell);
    CHECK(reg.get<Health>(trooper).dead);
    CHECK(sim->wholeHealth(trooper) == doctest::Approx(0.0f));
}

TEST_CASE("Monsters: the gun range's reaper and dragoon: armed, hull armour, a blade arm shot off, never downed, destroyed") {
    // sneed 2026-12-01: the slasher (reaper) and dragoon in the gun range, with destructible parts and working hit points.
    auto sim = monsterSim(11, 128, false);
    sim->submit(SpawnThingCommand{"Mech_Scyther", CellPos{30, 30, 0}});
    sim->submit(SpawnThingCommand{"Mech_Pikeman", CellPos{40, 30, 0}});
    sim->step();
    const entt::registry& reg = sim->things().registry();
    Entity reaper = kNoEntity;
    Entity dragoon = kNoEntity;
    for (const auto [e, thing] : reg.view<const Thing>().each()) {
        const std::string& name = sim->defs().get(thing.def).defName();
        reaper = name == "Mech_Scyther" ? e : reaper;
        dragoon = name == "Mech_Pikeman" ? e : dragoon;
    }
    MONSTER_REQUIRE(reaper != kNoEntity);
    MONSTER_REQUIRE(dragoon != kNoEntity);
    const Gear* gear = reg.try_get<Gear>(dragoon);
    MONSTER_REQUIRE(gear != nullptr);
    MONSTER_REQUIRE(gear->weapon != kNoEntity);
    CHECK(sim->defs().get(reg.get<Thing>(gear->weapon).def).defName() == "Gun_NeedleGun");

    // The hull takes every bullet down (10% blunt, 20% sharp), on both.
    const DefId bullet = sim->health().damageTypeId("Bullet");
    for (const Entity mech : {reaper, dragoon}) {
        const PawnHitResult r = sim->combat().hitPawn(mech, 0, bullet, 10.0f, 0.0f, 3);
        CHECK(r.amount == doctest::Approx(7.5f / 1.1f + 2.5f / 1.2f));
    }

    // A blade arm shot through comes off (Unreal hides it by `severed`), and the reaper fights on.
    const std::vector<std::string> labels = sim->health().partLabels(reg.get<Thing>(reaper).def);
    const auto arm = std::find(labels.begin(), labels.end(), "left arm");
    MONSTER_REQUIRE(arm != labels.end());
    for (int i = 0; i < 12 && sim->health().severed(reaper) == 0; ++i) {
        sim->submit(DamagePawnCommand{reaper, "Cut", 15.0f, static_cast<int>(arm - labels.begin())});
        sim->step();
    }
    CHECK((sim->health().severed(reaper) & (kSeveredLeftArm | kSeveredLeftForearm)) != 0);
    CHECK_FALSE(reg.get<Health>(reaper).downed);
    CHECK_FALSE(reg.get<Health>(reaper).dead);

    // Shot to pieces: never downed on the way, destroyed in the end, its whole health falling.
    for (const Entity mech : {reaper, dragoon}) {
        bool everDowned = false;
        float last = sim->wholeHealth(mech);
        bool fell = false;
        for (int i = 0; i < 600 && !reg.get<Health>(mech).dead; ++i) {
            sim->submit(DamagePawnCommand{mech, "Bullet", 5.0f, -1});
            sim->step();
            everDowned = everDowned || (reg.get<Health>(mech).downed && !reg.get<Health>(mech).dead);
            fell = fell || sim->wholeHealth(mech) < last;
            last = sim->wholeHealth(mech);
        }
        CHECK_FALSE(everDowned);
        CHECK(fell);
        CHECK(reg.get<Health>(mech).dead);
    }
}
