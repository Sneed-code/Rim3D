#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include "TestPlants.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

#define AIM_REQUIRE(...)                                   \
    do {                                                   \
        const bool aimOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                \
        CHECK(aimOk);                                      \
        if (!aimOk) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

// The game's real data plus a slow test projectile and the gun that fires it (no arrows or
// grenades are written yet), and two guns without a magazine, which have the hidden store of shots that turrets and
// machines still use (sneed's cooldown bursts). These tests check docs/design/aiming.md.
std::shared_ptr<const DefDatabase> aimTestDefs() {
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
        // 0.2 m a step before tuning's x3: 18 m/s, about a thrown grenade.
        sources.push_back(DefSource{"Projectiles", "zz_aim_test.json", R"([
            {"defName": "AimTestSlowShot", "projectile": {"damageDef": "Bullet", "damageAmountBase": 10, "armorPenetrationBase": 0.1, "speed": 0.2}}
        ])"});
        sources.push_back(DefSource{"Things", "zz_aim_test.json", R"([
            {"defName": "AimTestSlowGun", "category": "Item", "stackLimit": 1,
             "stats": {"rangedWeaponCooldown": 30, "accuracyTouch": 0.8, "accuracyShort": 0.8, "accuracyMedium": 0.8, "accuracyLong": 0.8},
             "verbs": [{"range": 30, "warmupTime": 9, "burstShotCount": 1, "defaultProjectile": "AimTestSlowShot"}]},
            {"defName": "AimTestStorePistol", "parent": "Gun_Autopistol", "magazineSize": 0},
            {"defName": "AimTestStoreRifle", "parent": "Gun_AssaultRifle", "magazineSize": 0}
        ])"});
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

std::unique_ptr<Sim> aimTestSim(uint64_t seed = 7) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 96;
    settings.flatMap = true;
    return withoutPlants(std::make_unique<Sim>(settings, aimTestDefs()));
}

Entity aimTestPawn(Sim& sim, int x, int y, const char* gun = nullptr) {
    const Entity pawn = sim.things().spawn("Human", CellPos{x, y, 0});
    if (gun != nullptr) {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", gun)));
    }
    return pawn;
}

void aimTestSkill(Sim& sim, Entity pawn, int level) {
    Colonist& c = sim.things().registry().get_or_emplace<Colonist>(pawn);
    c.skills.clear();
    c.skills.push_back(SkillRecord{"Shooting", level});
}

void aimTestHeal(Sim& sim, Entity pawn) {
    sim.things().registry().replace<Health>(pawn, Health{});
    sim.health().refresh(pawn);
}

// The player takes the pawn over so it moves only when the test moves it.
void aimTestHold(Sim& sim, Entity pawn) {
    if (!sim.things().registry().all_of<Colonist>(pawn)) {  // only colonists can be taken over
        sim.things().registry().emplace<Colonist>(pawn);
    }
    if (!sim.things().registry().all_of<Worker>(pawn)) {
        sim.jobs().addWorker(pawn);
    }
    sim.submit(ControlPawnCommand{pawn});
    sim.step();
}

bool aimTestEvent(const Sim& sim, EventType type, Entity thing) {
    return std::any_of(sim.events().begin(), sim.events().end(),
                       [&](const Event& e) { return e.type == type && e.thing == thing; });
}

bool aimTestHitOn(const Sim& sim, Entity pawn) {
    return std::any_of(sim.events().begin(), sim.events().end(), [&](const Event& e) {
        return e.type == EventType::ProjectileHit && e.hit == ProjectileHitKind::Pawn && e.target == pawn;
    });
}

// The share of `shots` aimed shots that hit a man 22 m away walking north and south past the
// shooter, or standing still side on.
double aimTestHitRate(int skill, bool walking, int shots) {
    auto sim = aimTestSim(23);
    const Entity shooter = aimTestPawn(*sim, 20, 40, "Gun_Autopistol");
    const Entity target = aimTestPawn(*sim, 42, 40);
    aimTestSkill(*sim, shooter, skill);
    aimTestHold(*sim, target);
    // Side on to the shooter either way, as a man walking past is.
    sim->things().registry().get<Posture>(target) = Posture{Stance::Standing, 0.0f, 1.0f};
    float y = 40.5f;
    float dy = 0.13f;  // a walk, metres a step
    int fired = 0;
    int hits = 0;
    for (int i = 0; i < 200000 && fired < shots; ++i) {
        if (walking) {
            if (y > 46.0f || y < 34.0f) {
                dy = -dy;
            }
            y += dy;
            sim->submit(DirectMoveCommand{target, 42.5f, y});
        }
        if (sim->combat().shotReadyIn(shooter) == 0 && !sim->combat().reloading(shooter)) {
            sim->submit(ShootCommand{shooter, target, 0.0f, 0.0f, 0.0f, false});
        }
        sim->step();
        fired += aimTestEvent(*sim, EventType::ShotFired, shooter) ? 1 : 0;
        if (aimTestHitOn(*sim, target)) {
            ++hits;
            aimTestHeal(*sim, target);
        }
    }
    return static_cast<double>(hits) / static_cast<double>(std::max(1, fired));
}

}  // namespace

TEST_CASE("Aiming: guns and rules have magazines, reload times and skill curves") {
    auto sim = aimTestSim();
    const Entity pawn = aimTestPawn(*sim, 10, 10, "Gun_Revolver");
    CHECK(sim->combat().magazineSize(pawn) == 6);
    CHECK(sim->combat().roundsLeft(pawn) == 6);
    aimTestSkill(*sim, pawn, 0);
    CHECK(sim->combat().reactionSteps(pawn) == 15);
    aimTestSkill(*sim, pawn, 20);
    CHECK(sim->combat().reactionSteps(pawn) == 5);
    aimTestSkill(*sim, pawn, 10);
    CHECK(sim->combat().reactionSteps(pawn) == 10);
    const Entity rifleman = aimTestPawn(*sim, 12, 10, "Gun_AssaultRifle");
    CHECK(sim->combat().magazineSize(rifleman) == 30);
    CHECK(sim->combat().magazineSize(aimTestPawn(*sim, 14, 10)) == 0);  // no gun
}

TEST_CASE("Aiming: a gun runs dry, reloads by itself, faster with skill, and keeps its rounds") {
    for (const int skill : {0, 20}) {
        auto sim = aimTestSim();
        const Entity pawn = aimTestPawn(*sim, 20, 40, "Gun_Revolver");
        aimTestSkill(*sim, pawn, skill);
        int fired = 0;
        int64_t emptyAt = -1;
        bool reloadEvent = false;
        bool refused = false;
        for (int i = 0; i < 600 && emptyAt < 0; ++i) {
            if (sim->combat().shotReadyIn(pawn) == 0) {
                sim->submit(ShootCommand{pawn, kNoEntity, 60.5f, 40.5f, 1.0f, true});
            }
            sim->step();
            fired += aimTestEvent(*sim, EventType::ShotFired, pawn) ? 1 : 0;
            for (const Event& e : sim->events()) {
                if (e.type == EventType::PawnAction && e.action == PawnAction::Reload && e.thing == pawn) {
                    reloadEvent = true;
                    emptyAt = sim->time().seconds;
                }
            }
        }
        CHECK(fired == 6);
        CHECK(reloadEvent);
        CHECK(sim->combat().reloading(pawn));
        CHECK(sim->combat().roundsLeft(pawn) == 0);
        // The gun settles 6 steps, then 120 x 1.3 at skill 0 or x 0.7 at skill 20.
        const int expected = 6 + (skill == 0 ? 156 : 84);
        CHECK(sim->combat().shotReadyIn(pawn) == expected);
        sim->submit(ShootCommand{pawn, kNoEntity, 60.5f, 40.5f, 1.0f, true});
        sim->step();
        for (const Event& e : sim->events()) {
            refused = refused || (e.type == EventType::CommandFailed && e.message.find("reloading") != std::string::npos);
        }
        CHECK(refused);
        Snapshot snap;
        sim->writeSnapshot(snap);
        CHECK(snap.find(pawn)->reloading);
        CHECK(snap.find(pawn)->rounds == 0);
        CHECK(snap.find(pawn)->magazineSize == 6);
        sim->stepMany(expected - 2);
        CHECK(sim->combat().reloading(pawn));
        sim->step();
        CHECK(!sim->combat().reloading(pawn));
        CHECK(sim->combat().roundsLeft(pawn) == 6);
        CHECK(sim->time().seconds - emptyAt == expected);
    }

    // A reload on order: refused while full, done after one shot; the gun keeps its count.
    auto sim = aimTestSim();
    const Entity a = aimTestPawn(*sim, 20, 40, "Gun_BoltActionRifle");
    sim->submit(ReloadCommand{a});
    sim->step();
    bool failed = false;
    for (const Event& e : sim->events()) {
        failed = failed || (e.type == EventType::CommandFailed && e.message.find("full") != std::string::npos);
    }
    CHECK(failed);
    sim->submit(ShootCommand{a, kNoEntity, 60.5f, 40.5f, 1.0f, true});
    sim->stepMany(2);
    CHECK(sim->combat().roundsLeft(a) == 4);
    const Entity gun = sim->things().registry().get<Gear>(a).weapon;
    const Entity b = aimTestPawn(*sim, 20, 41);
    sim->combat().dropGear(a);
    AIM_REQUIRE(sim->combat().equip(b, gun));
    CHECK(sim->combat().roundsLeft(b) == 4);
    sim->stepMany(60);  // b's trigger has nothing to do with a's cooldown
    sim->submit(ReloadCommand{b});
    sim->step();
    CHECK(sim->combat().reloading(b));
}

TEST_CASE("Aiming: a perfectly led shot meets a walking target, an unled one misses") {
    for (const bool lead : {true, false}) {
        auto sim = aimTestSim();
        const Entity shooter = aimTestPawn(*sim, 10, 40, "Gun_BoltActionRifle");
        const Entity target = aimTestPawn(*sim, 46, 37);
        aimTestHold(*sim, target);
        float y = 37.5f;
        const auto walk = [&] {
            y += 0.15f;
            sim->submit(DirectMoveCommand{target, 46.5f, y});
            sim->step();
        };
        for (int i = 0; i < 5; ++i) {
            walk();  // under way, facing north
        }
        float x = 0.0f;
        float yy = 0.0f;
        float z = 0.0f;
        if (lead) {
            AIM_REQUIRE(sim->combat().leadPoint(shooter, target, 1.0f, x, yy, z));
        } else {
            AIM_REQUIRE(sim->combat().aimPoint(target, x, yy, z));
        }
        Rng rng(3);
        sim->combat().fire(shooter, x, yy, z, 0.0f, rng);
        // In the game a shot is fired after the target's move in that step and flies its first
        // stretch at once; here it was fired between steps, so the target waits one step.
        sim->step();
        bool hit = aimTestHitOn(*sim, target);
        for (int i = 0; i < 30 && !sim->things().registry().view<Projectile>().empty(); ++i) {
            walk();
            hit = hit || aimTestHitOn(*sim, target);
        }
        CHECK(hit == lead);
    }
}

TEST_CASE("Aiming: a good shot leads a walking man about as well as it hits a standing one") {
    const double standing = aimTestHitRate(20, false, 300);
    const double walking = aimTestHitRate(20, true, 300);
    const double walkingNovice = aimTestHitRate(0, true, 300);
    MESSAGE("skill 20: standing " << standing << ", walking " << walking << "; skill 0 walking " << walkingNovice);
    CHECK(standing > 0.15);
    CHECK(walking > 0.8 * standing);
    CHECK(walkingNovice < walking);
}

TEST_CASE("Aiming: a fighter waits its reaction time before shooting a new target") {
    int64_t firstShot[2] = {-1, -1};
    for (const int skill : {0, 20}) {
        auto sim = aimTestSim();
        const Entity colonist = aimTestPawn(*sim, 30, 40, "Gun_Revolver");
        const Entity raider = aimTestPawn(*sim, 45, 40);
        aimTestSkill(*sim, colonist, skill);
        aimTestHold(*sim, raider);  // stands in the open, unarmed
        sim->submit(SetFactionCommand{raider, 2});
        sim->submit(DraftCommand{colonist, true});
        int64_t reactUntil = -1;
        int64_t pickedAt = -1;
        for (int i = 0; i < 200 && firstShot[skill / 20] < 0; ++i) {
            sim->step();
            const Fighter& f = sim->things().registry().get<Fighter>(colonist);
            if (pickedAt < 0 && f.target == raider) {
                pickedAt = sim->time().seconds - 1;  // the plan ran in the step just taken
                reactUntil = f.reactUntil;
            }
            if (aimTestEvent(*sim, EventType::ShotFired, colonist)) {
                firstShot[skill / 20] = sim->time().seconds - 1;
            }
        }
        AIM_REQUIRE(pickedAt >= 0);
        CHECK(reactUntil - pickedAt == (skill == 0 ? 15 : 5));
        // Then the revolver's warm-up of 9 steps.
        CHECK(firstShot[skill / 20] >= reactUntil + 8);
    }
    CHECK(firstShot[1] < firstShot[0]);
}

TEST_CASE("Aiming: a drafted fighter tops up its magazine when there is nothing to shoot") {
    auto sim = aimTestSim();
    const Entity colonist = aimTestPawn(*sim, 30, 40, "Gun_AssaultRifle");
    const Entity gun = sim->things().registry().get<Gear>(colonist).weapon;
    sim->things().registry().emplace<Magazine>(gun, Magazine{20});
    sim->submit(DraftCommand{colonist, true});
    sim->stepMany(40);
    CHECK(sim->combat().reloading(colonist));
    sim->stepMany(200);
    CHECK(!sim->combat().reloading(colonist));
    CHECK(sim->combat().roundsLeft(colonist) == 30);
}

TEST_CASE("Aiming: a fighter sidesteps a slow projectile but not a bullet") {
    for (const bool slow : {true, false}) {
        auto sim = aimTestSim();
        const Entity colonist = aimTestPawn(*sim, 40, 40, "Gun_Revolver");
        const Entity thrower = aimTestPawn(*sim, 22, 40, slow ? "AimTestSlowGun" : "Gun_BoltActionRifle");
        aimTestHold(*sim, thrower);
        sim->submit(DraftCommand{colonist, true});
        sim->stepMany(20);  // drafted and standing
        const CellPos before = cellOf(sim->things().registry().get<Position>(colonist));
        float x = 0.0f, y = 0.0f, z = 0.0f;
        AIM_REQUIRE(sim->combat().aimPoint(colonist, x, y, z));
        Rng rng(5);
        AIM_REQUIRE(sim->combat().fire(thrower, x, y, z, 0.0f, rng) != kNoEntity);
        bool dodged = false;
        bool hit = false;
        for (int i = 0; i < 150 && !sim->things().registry().view<Projectile>().empty(); ++i) {
            sim->step();
            for (const Event& e : sim->events()) {
                dodged = dodged || (e.type == EventType::PawnAction && e.action == PawnAction::Dodge && e.thing == colonist);
            }
            hit = hit || aimTestHitOn(*sim, colonist);
        }
        CHECK(dodged == slow);
        CHECK(hit == !slow);
        if (slow) {
            CHECK(cellOf(sim->things().registry().get<Position>(colonist)) != before);
            sim->stepMany(60);  // and back to its place
            CHECK(cellOf(sim->things().registry().get<Position>(colonist)) == before);
        }
    }
}

TEST_CASE("Aiming: magazines, reloads and reaction times survive a save and load") {
    auto sim = aimTestSim();
    const Entity colonist = aimTestPawn(*sim, 30, 40, "Gun_Revolver");
    const Entity raider = aimTestPawn(*sim, 45, 40, "Gun_AssaultRifle");
    sim->submit(SetFactionCommand{raider, 2});
    sim->submit(DraftCommand{colonist, true});
    bool sawReload = false;
    for (int i = 0; i < 2000 && !sawReload; ++i) {
        aimTestHeal(*sim, colonist);
        aimTestHeal(*sim, raider);
        sim->step();
        sawReload = sim->combat().reloading(colonist) || sim->combat().reloading(raider);
    }
    AIM_REQUIRE(sawReload);
    const std::string json = saveToJson(*sim);
    CHECK(json.find("\"magazine\"") != std::string::npos);
    CHECK(json.find("\"reactUntil\"") != std::string::npos);
    SaveLoadResult loaded = loadSim(saveSim(*sim), aimTestDefs());
    AIM_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    CHECK(loaded.sim->combat().reloading(colonist) == sim->combat().reloading(colonist));
    CHECK(loaded.sim->combat().roundsLeft(raider) == sim->combat().roundsLeft(raider));
    sim->stepMany(300);
    loaded.sim->stepMany(300);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}

namespace {

// The steps (counted from the start) at which `pawn` fired, over `steps` steps, the player's trigger held down
// (a shot ordered whenever the gun takes one) or, for a fighter, one aimed order at the start.
std::vector<int> aimTestShotSteps(Sim& sim, Entity pawn, int steps, bool player) {
    std::vector<int> at;
    for (int i = 0; i < steps; ++i) {
        if (player ? sim.combat().shotReadyIn(pawn) == 0 : i == 0) {
            sim.submit(ShootCommand{pawn, kNoEntity, 80.5f, 40.5f, 1.0f, player});
        }
        sim.step();
        if (aimTestEvent(sim, EventType::ShotFired, pawn)) {
            at.push_back(i);
        }
    }
    return at;
}

}  // namespace

TEST_CASE("Cooldown bursts: three times the shots, bows one, half the ranged damage") {
    auto sim = aimTestSim();
    int stored = 0, size = 0, left = 0, from = 0;
    const auto storeOf = [&](const char* gun, int x) {
        const Entity pawn = aimTestPawn(*sim, x, 10, gun);
        CHECK(sim->combat().magazineSize(pawn) == 0);
        CHECK(sim->combat().shotStore(pawn, stored, size, left, from));
        CHECK(stored == size);
        CHECK(left == 0);
        return size;
    };
    CHECK(storeOf("AimTestStorePistol", 10) == 3);  // fired one
    CHECK(storeOf("AimTestStoreRifle", 12) == 9);   // fired three
    CHECK(storeOf("Gun_RecurveBow", 20) == 1);
    const Entity pawn = aimTestPawn(*sim, 22, 10, "AimTestStoreRifle");
    sim->submit(ReloadCommand{pawn});
    sim->step();
    CHECK(!sim->combat().reloading(pawn));
    // tuning.json halves every projectile's damage for now: RimWorld's 11 for the assault rifle bullet, rounded.
    const Def& bullet = sim->defs().get(sim->defs().idOf("Projectiles", "Bullet_AssaultRifle"));
    CHECK(bullet.number("projectile.damageAmountBase") == doctest::Approx(6.0));
}

TEST_CASE("Cooldown bursts: a pistol without a magazine fires every half cooldown and never runs dry") {
    auto sim = aimTestSim();
    const Entity pawn = aimTestPawn(*sim, 20, 40, "AimTestStorePistol");
    const std::vector<int> at = aimTestShotSteps(*sim, pawn, 300, true);
    AIM_REQUIRE(at.size() >= 10);
    // Cooldown 30, so a shot every 15 steps (the gap), on and on: the store refills 30 steps after its first shot.
    for (size_t i = 1; i < at.size(); ++i) {
        CHECK(at[i] - at[i - 1] == 15);
    }
}

TEST_CASE("Cooldown bursts: the cooldown counts from the first shot and later shots don't add to it") {
    auto sim = aimTestSim();
    const Entity pawn = aimTestPawn(*sim, 20, 40, "AimTestStoreRifle");
    int stored = 0, size = 0, left = 0, from = 0;
    // One shot: the cooldown (51 steps) starts.
    sim->submit(ShootCommand{pawn, kNoEntity, 80.5f, 40.5f, 1.0f, true});
    sim->step();
    AIM_REQUIRE(aimTestEvent(*sim, EventType::ShotFired, pawn));
    AIM_REQUIRE(sim->combat().shotStore(pawn, stored, size, left, from));
    CHECK(stored == 8);
    CHECK(from == 50);  // the cooldown, less the step the next order takes
    const int afterFirst = left;
    // Half way through it, two more shots: the refill is as far on as if they hadn't been fired.
    sim->stepMany(25);
    for (int shots = 0; shots < 2;) {
        if (sim->combat().shotReadyIn(pawn) == 0) {
            sim->submit(ShootCommand{pawn, kNoEntity, 80.5f, 40.5f, 1.0f, true});
        }
        sim->step();
        shots += aimTestEvent(*sim, EventType::ShotFired, pawn) ? 1 : 0;
    }
    AIM_REQUIRE(sim->combat().shotStore(pawn, stored, size, left, from));
    CHECK(stored == 6);
    CHECK(from == 50);
    const int since = 50 - left;
    CHECK(left == afterFirst - since);
    sim->stepMany(left);
    AIM_REQUIRE(sim->combat().shotStore(pawn, stored, size, left, from));
    CHECK(stored == 9);  // full again 51 steps after the first shot
    CHECK(left == 0);
    Snapshot snap;
    sim->writeSnapshot(snap);
    CHECK(snap.find(pawn)->shotStore == 9);
    CHECK(snap.find(pawn)->shotStoreSize == 9);
}

TEST_CASE("Cooldown bursts: held down, a rifle without a magazine fires nine quick shots, then waits for the refill") {
    auto sim = aimTestSim();
    const Entity pawn = aimTestPawn(*sim, 20, 40, "AimTestStoreRifle");
    const std::vector<int> at = aimTestShotSteps(*sim, pawn, 120, true);
    AIM_REQUIRE(at.size() >= 10);
    // Gap 5 halved: 3 steps (2.5 rounded up).
    for (size_t i = 1; i < 9; ++i) {
        CHECK(at[i] - at[i - 1] == 3);
    }
    // The tenth waits for the store to fill, 51 steps after the first.
    CHECK(at[9] - at[0] == 51);
}

TEST_CASE("Cooldown bursts: a sniper rifle fires one shot a cooldown; a fighter empties its store in one burst") {
    {
        auto sim = aimTestSim();
        const Entity pawn = aimTestPawn(*sim, 20, 40, "Gun_SniperRifle");
        const std::vector<int> at = aimTestShotSteps(*sim, pawn, 200, true);
        AIM_REQUIRE(at.size() >= 3);
        CHECK(at[1] - at[0] == 45);
        CHECK(at[2] - at[1] == 45);
    }
    auto sim = aimTestSim();
    const Entity pawn = aimTestPawn(*sim, 20, 40, "AimTestStoreRifle");
    const std::vector<int> at = aimTestShotSteps(*sim, pawn, 140, false);
    AIM_REQUIRE(at.size() == 9);  // one order: the whole store, after the warm-up
    CHECK(at.front() >= 29);
    CHECK(at.back() - at.front() == 24);
    CHECK(sim->combat().shotReadyIn(pawn) == 0);  // refilled by now
}

TEST_CASE("Cooldown bursts: the gun's store survives a save and load") {
    auto sim = aimTestSim();
    const Entity pawn = aimTestPawn(*sim, 20, 40, "AimTestStoreRifle");
    aimTestShotSteps(*sim, pawn, 12, true);
    int stored = 0, size = 0, left = 0, from = 0;
    AIM_REQUIRE(sim->combat().shotStore(pawn, stored, size, left, from));
    CHECK(stored < 9);
    CHECK(left > 0);
    SaveLoadResult loaded = loadSim(saveSim(*sim), aimTestDefs());
    AIM_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    int stored2 = 0, left2 = 0;
    AIM_REQUIRE(loaded.sim->combat().shotStore(pawn, stored2, size, left2, from));
    CHECK(stored2 == stored);
    CHECK(left2 == left);
    sim->stepMany(100);
    loaded.sim->stepMany(100);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}

// --- Magazines and reloading (sneed 2026-12-15, docs/design/reloading.md) ---

namespace {

// Orders a reload and counts the steps until the gun is ready again.
int aimTestReloadSteps(Sim& sim, Entity pawn) {
    sim.submit(ReloadCommand{pawn});
    sim.step();
    int steps = 1;
    while (sim.combat().reloading(pawn) && steps < 2000) {
        sim.step();
        ++steps;
    }
    return steps;
}

void aimTestRounds(Sim& sim, Entity pawn, int rounds) {
    sim.things().registry().emplace_or_replace<Magazine>(sim.things().registry().get<Gear>(pawn).weapon, Magazine{rounds});
}

}  // namespace

TEST_CASE("Reloading: held down, the assault rifle fires its whole magazine at one pace, then reloads by itself") {
    auto sim = aimTestSim();
    const Entity pawn = aimTestPawn(*sim, 20, 40, "Gun_AssaultRifle");
    aimTestSkill(*sim, pawn, 10);
    const std::vector<int> at = aimTestShotSteps(*sim, pawn, 240, true);
    AIM_REQUIRE(at.size() > 30);
    for (size_t i = 1; i < 30; ++i) {
        CHECK(at[i] - at[i - 1] == 3);  // the gap of 5, halved
    }
    CHECK(at[30] - at[29] >= 60);  // the magazine is empty: a reload
    CHECK(at[30] - at[29] <= 100);
}

TEST_CASE("Reloading: with rounds left it is quicker than from empty, and the new magazine is in before the hands are back") {
    auto sim = aimTestSim();
    const Entity pawn = aimTestPawn(*sim, 20, 40, "Gun_AssaultRifle");
    aimTestSkill(*sim, pawn, 10);
    aimTestRounds(*sim, pawn, 12);
    const int tactical = aimTestReloadSteps(*sim, pawn);
    CHECK(sim->combat().roundsLeft(pawn) == 30);
    aimTestRounds(*sim, pawn, 0);
    const int empty = aimTestReloadSteps(*sim, pawn);
    CHECK(empty > tactical);

    aimTestRounds(*sim, pawn, 12);
    sim->submit(ReloadCommand{pawn});
    sim->step();
    int left = 0, total = 0;
    bool dry = true, perRound = true;
    AIM_REQUIRE(sim->combat().reloadInfo(pawn, left, total, dry, perRound));
    CHECK(!dry);
    CHECK(!perRound);
    while (sim->combat().roundsLeft(pawn) == 12) {
        sim->step();
        AIM_REQUIRE(sim->combat().reloadInfo(pawn, left, total, dry, perRound));
    }
    CHECK(sim->combat().roundsLeft(pawn) == 30);
    CHECK(static_cast<double>(total - left) / total == doctest::Approx(0.65).epsilon(0.05));
}

TEST_CASE("Reloading: shells go in one at a time, and the trigger ends it with what is in") {
    auto sim = aimTestSim();
    const Entity pawn = aimTestPawn(*sim, 20, 40, "Gun_PumpShotgun");
    aimTestSkill(*sim, pawn, 10);
    aimTestRounds(*sim, pawn, 1);
    sim->submit(ReloadCommand{pawn});
    sim->step();
    int seen = 1;
    for (int i = 0; i < 400 && sim->combat().roundsLeft(pawn) < 3; ++i) {
        sim->step();
        CHECK(sim->combat().roundsLeft(pawn) <= seen + 1);
        seen = std::max(seen, sim->combat().roundsLeft(pawn));
    }
    AIM_REQUIRE(sim->combat().roundsLeft(pawn) == 3);
    CHECK(sim->combat().reloading(pawn));
    sim->submit(ShootCommand{pawn, kNoEntity, 60.5f, 40.5f, 1.0f, true});
    sim->stepMany(2);
    CHECK(!sim->combat().reloading(pawn));
    CHECK(sim->combat().roundsLeft(pawn) == 2);
}

TEST_CASE("Reloading: the bolt-action takes a clip from empty and single rounds otherwise") {
    auto sim = aimTestSim();
    const Entity pawn = aimTestPawn(*sim, 20, 40, "Gun_BoltActionRifle");
    aimTestSkill(*sim, pawn, 10);
    aimTestRounds(*sim, pawn, 0);
    sim->submit(ReloadCommand{pawn});
    sim->step();
    while (sim->combat().roundsLeft(pawn) == 0 && sim->combat().reloading(pawn)) {
        sim->step();
    }
    CHECK(sim->combat().roundsLeft(pawn) == 5);  // all of it at once
    sim->stepMany(200);
    aimTestRounds(*sim, pawn, 4);
    const int one = aimTestReloadSteps(*sim, pawn);
    aimTestRounds(*sim, pawn, 2);
    const int three = aimTestReloadSteps(*sim, pawn);
    CHECK(three > 2 * one);
}

TEST_CASE("Reloading: machines feed from their own body, people reload the same gun") {
    auto sim = aimTestSim();
    const Entity man = aimTestPawn(*sim, 20, 40, "Gun_Minigun");
    CHECK(sim->combat().magazineSize(man) == 250);
    const Entity mech = sim->things().spawn("Mech_Lancer", CellPos{30, 40, 0});
    sim->combat().equip(mech, sim->things().make(sim->defs().idOf("Things", "Gun_Minigun")));
    CHECK(sim->combat().magazineSize(mech) == 0);
    int stored = 0, size = 0, left = 0, from = 0;
    CHECK(sim->combat().shotStore(mech, stored, size, left, from));
    CHECK(size > 1);
}

TEST_CASE("Reloading: another weapon drops the reload, a stun only pauses it") {
    auto sim = aimTestSim();
    const Entity pawn = aimTestPawn(*sim, 20, 40, "Gun_AssaultRifle");
    aimTestSkill(*sim, pawn, 10);
    entt::registry& reg = sim->things().registry();
    aimTestRounds(*sim, pawn, 5);
    sim->submit(ReloadCommand{pawn});
    sim->stepMany(20);
    int left = 0, total = 0, before = 0;
    bool dry = false, perRound = false;
    AIM_REQUIRE(sim->combat().reloadInfo(pawn, before, total, dry, perRound));
    reg.emplace_or_replace<Stunned>(pawn, Stunned{10});
    sim->stepMany(8);
    AIM_REQUIRE(sim->combat().reloadInfo(pawn, left, total, dry, perRound));
    CHECK(left >= before - 1);
    sim->stepMany(200);
    CHECK(sim->combat().roundsLeft(pawn) == 30);

    aimTestRounds(*sim, pawn, 5);
    const Entity rifle = reg.get<Gear>(pawn).weapon;
    const Entity pistol = sim->things().spawn("Gun_Autopistol", CellPos{21, 40, 0});
    AIM_REQUIRE(sim->combat().carryWeapon(pawn, pistol));
    AIM_REQUIRE(reg.get<Gear>(pawn).weapon == rifle);
    sim->submit(ReloadCommand{pawn});
    sim->stepMany(10);
    CHECK(sim->combat().reloading(pawn));
    sim->submit(SwitchWeaponCommand{pawn, WeaponSlot::Sidearm});
    sim->stepMany(90);
    CHECK(!sim->combat().reloading(pawn));
    CHECK(reg.get<Gear>(pawn).weapon != rifle);
    CHECK(reg.get<Magazine>(rifle).rounds == 5);
}

TEST_CASE("Reloading: a reload under way, one round at a time or by magazine, survives a save") {
    for (const char* gun : {"Gun_AssaultRifle", "Gun_PumpShotgun"}) {
        auto sim = aimTestSim();
        const Entity pawn = aimTestPawn(*sim, 20, 40, gun);
        aimTestRounds(*sim, pawn, 2);
        sim->submit(ReloadCommand{pawn});
        sim->stepMany(30);
        AIM_REQUIRE(sim->combat().reloading(pawn));
        SaveLoadResult loaded = loadSim(saveSim(*sim), aimTestDefs());
        AIM_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == sim->stateHash());
        for (int i = 0; i < 150; ++i) {
            sim->step();
            loaded.sim->step();
            CHECK(loaded.sim->combat().roundsLeft(pawn) == sim->combat().roundsLeft(pawn));
        }
        CHECK(!sim->combat().reloading(pawn));
        CHECK(loaded.sim->stateHash() == sim->stateHash());
    }
}

// --- Shots go where the crosshair is (sneed 2026-11-18, docs/design/aiming.md) ---

namespace {

// Is `part` the labelled part or under it?
bool aimTestUnder(const Sim& sim, Entity pawn, int part, const std::string& label) {
    const std::vector<BodyPartInfo> parts = sim.health().bodyParts(sim.things().registry().get<Thing>(pawn).def);
    for (int p = part; p >= 0 && static_cast<size_t>(p) < parts.size(); p = parts[static_cast<size_t>(p)].parent) {
        if (parts[static_cast<size_t>(p)].label == label) {
            return true;
        }
    }
    return false;
}

// A target standing at (42, 40) facing west, toward a shooter at (20, 40).
Entity aimTestFacingTarget(Sim& sim) {
    const Entity target = aimTestPawn(sim, 42, 40);
    aimTestHold(sim, target);
    sim.things().registry().get<Posture>(target) = Posture{Stance::Standing, -1.0f, 0.0f};
    return target;
}

}  // namespace

TEST_CASE("Crosshair: the player's own spread is small with every gun") {
    auto sim = aimTestSim();
    const char* guns[] = {"Gun_Revolver", "Gun_Autopistol", "Gun_BoltActionRifle", "Gun_PumpShotgun", "Gun_AssaultRifle"};
    float bolt = 1.0f;
    for (const char* gun : guns) {
        const DefId id = sim->defs().idOf("Things", gun);
        const float slope = sim->combat().spread(id, 8, 30.0f, true, 1.0f);
        MESSAGE(std::string(gun) << ": the player's cone is " << slope * 3000.0f << " cm wide at 30 m (radius)");
        // A head is about 20 cm across: at 30 m every gun's cone stays well inside it.
        CHECK(slope * 30.0f < 0.05f);
        if (std::string(gun) == "Gun_BoltActionRifle") {
            bolt = slope;
        }
    }
    CHECK(bolt > 0.0f);
    // Fighters keep RimWorld's spread: much wider.
    CHECK(sim->combat().spread(sim->defs().idOf("Things", "Gun_BoltActionRifle"), 8, 30.0f, false, 1.0f) > bolt * 3.0f);
}

TEST_CASE("Crosshair: a bullet passing the drawn spot hits that part, a miss falls back on the hitboxes") {
    auto sim = aimTestSim();
    const Entity target = aimTestFacingTarget(*sim);
    const Position pos = sim->things().registry().get<Position>(target);
    const int head = sim->combat().hitboxPart(target, "head");
    AIM_REQUIRE(head >= 0);
    CHECK(sim->combat().hitboxPart(target, "left arm") >= 0);
    CHECK(sim->combat().hitboxPart(target, "tail") == -1);
    // The drawn head leans 0.3 m to the pawn's left of where the stock hitbox is (a clip leaning it over).
    const DrawnAim drawn{target, head, 0.0f, -0.3f, 1.65f};  // facing west, its left is south
    const float y = pos.y - 0.3f;  // facing west, its left is south
    const CellPos nowhere{-1, -1, 0};
    const TraceHit plain = sim->combat().trace(20.5f, y, 1.65f, 60.0f, y, 1.65f, 0, kNoEntity, nowhere);
    CHECK(plain.kind == ProjectileHitKind::None);
    const TraceHit hit = sim->combat().trace(20.5f, y, 1.65f, 60.0f, y, 1.65f, 0, kNoEntity, nowhere, true, &drawn);
    CHECK(hit.kind == ProjectileHitKind::Pawn);
    CHECK(hit.thing == target);
    CHECK(hit.part == head);
    CHECK(hit.x == doctest::Approx(pos.x));  // on the spot itself, not the edge of the allowance
    CHECK(hit.y == doctest::Approx(y));
    CHECK(hit.z == doctest::Approx(1.65f));
    // A line through the chest misses the spot: the stock torso box takes it.
    const TraceHit chest = sim->combat().trace(20.5f, pos.y, 1.15f, 60.0f, pos.y, 1.15f, 0, kNoEntity, nowhere, true, &drawn);
    CHECK(chest.kind == ProjectileHitKind::Pawn);
    CHECK(aimTestUnder(*sim, target, chest.part, "torso"));
    // The trace's own pawn (the shooter's skip) is never hit, drawn spot or not.
    const TraceHit other = sim->combat().trace(20.5f, y, 1.65f, 60.0f, y, 1.65f, 0, target, nowhere, true, &drawn);
    CHECK(other.kind == ProjectileHitKind::None);
}

TEST_CASE("Crosshair: the player's bolt-action shots at a drawn head hit the head") {
    auto sim = aimTestSim();
    const Entity shooter = aimTestPawn(*sim, 20, 40, "Gun_BoltActionRifle");
    const Entity target = aimTestFacingTarget(*sim);
    const int head = sim->combat().hitboxPart(target, "head");
    AIM_REQUIRE(head >= 0);
    const Position pos = sim->things().registry().get<Position>(target);
    int fired = 0;
    int heads = 0;
    for (int i = 0; i < 4000 && (fired < 12 || !sim->things().registry().view<Projectile>().empty()); ++i) {
        if (fired < 12 && sim->combat().shotReadyIn(shooter) == 0) {
            // Unreal's crosshair on the drawn head, 0.25 m left of the stock hitbox's head.
            ShootCommand shot{shooter, kNoEntity, pos.x, pos.y - 0.25f, 1.62f, true};
            shot.aimPawn = target;
            shot.aimPart = head;
            shot.aimDx = 0.0f;
            shot.aimDy = -0.25f;
            shot.aimUp = 1.62f;
            sim->submit(shot);
        }
        sim->step();
        fired += aimTestEvent(*sim, EventType::ShotFired, shooter) ? 1 : 0;
        for (const Event& e : sim->events()) {
            if (e.type == EventType::ProjectileHit && e.hit == ProjectileHitKind::Pawn && e.target == target) {
                heads += aimTestUnder(*sim, target, e.part, "head") ? 1 : 0;
                aimTestHeal(*sim, target);
            }
        }
    }
    AIM_REQUIRE(fired == 12);
    MESSAGE("bolt-action at 22 m: " << heads << " of 12 on the head");
    CHECK(heads == 12);
}

TEST_CASE("Crosshair: hitboxes grow and shrink with the body's height") {
    auto sim = aimTestSim();
    const Entity target = aimTestFacingTarget(*sim);
    const Position pos = sim->things().registry().get<Position>(target);
    const CellPos nowhere{-1, -1, 0};
    const auto at = [&](float z) { return sim->combat().trace(20.5f, pos.y, z, 60.0f, pos.y, z, 0, kNoEntity, nowhere); };
    CHECK(at(1.7f).kind == ProjectileHitKind::Pawn);  // the stock 1.80 m man
    PawnLooks looks;
    looks.height = 0.8f;  // 1.44 m
    sim->things().registry().emplace_or_replace<PawnLooks>(target, looks);
    CHECK(sim->combat().hitboxScale(target) == doctest::Approx(0.8f));
    CHECK(at(1.6f).kind == ProjectileHitKind::None);
    const TraceHit head = at(1.33f);
    CHECK(head.kind == ProjectileHitKind::Pawn);
    CHECK(aimTestUnder(*sim, target, head.part, "head"));
    float x = 0.0f, y = 0.0f, z = 0.0f;
    AIM_REQUIRE(sim->combat().aimPoint(target, x, y, z));
    CHECK(z == doctest::Approx(1.15f * 0.8f).epsilon(0.01));
}

TEST_CASE("Crosshair: a shot at a drawn part survives a save, a load and a replay") {
    auto sim = aimTestSim();
    const Entity shooter = aimTestPawn(*sim, 20, 40, "Gun_BoltActionRifle");
    const Entity target = aimTestFacingTarget(*sim);
    const Position pos = sim->things().registry().get<Position>(target);
    ShootCommand shot{shooter, kNoEntity, pos.x, pos.y - 0.25f, 1.62f, true};
    shot.aimPawn = target;
    shot.aimPart = sim->combat().hitboxPart(target, "head");
    shot.aimDy = -0.25f;
    shot.aimUp = 1.62f;
    sim->submit(shot);
    // Saved with the command still waiting, then again with the bullet in the air.
    SaveLoadResult waiting = loadSim(saveSim(*sim), aimTestDefs());
    AIM_REQUIRE(waiting.sim != nullptr);
    sim->step();
    waiting.sim->step();
    CHECK(waiting.sim->stateHash() == sim->stateHash());
    SaveLoadResult flying = loadSim(saveSim(*sim), aimTestDefs());
    AIM_REQUIRE(flying.sim != nullptr);
    sim->stepMany(20);
    flying.sim->stepMany(20);
    waiting.sim->stepMany(20);
    CHECK(flying.sim->stateHash() == sim->stateHash());
    CHECK(waiting.sim->stateHash() == sim->stateHash());
    // The replay file keeps the drawn spot.
    Replay read;
    std::string error;
    AIM_REQUIRE(readReplay(writeReplay(recordReplay(*sim)), read, error));
    bool found = false;
    for (const LoggedCommand& logged : read.commands) {
        if (const auto* s = std::get_if<ShootCommand>(&logged.command)) {
            found = true;
            CHECK(s->aimPawn == target);
            CHECK(s->aimPart == shot.aimPart);
            CHECK(s->aimDy == doctest::Approx(-0.25f));
            CHECK(s->aimUp == doctest::Approx(1.62f));
        }
    }
    CHECK(found);
}
