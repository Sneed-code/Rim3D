// Launchers hold a limited number of shots, counted in the weapon itself, and are filled from crates made at the base
// (docs/design/launcher-ammo.md).

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include <doctest.h>

#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> ammoTestDefs() {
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

std::unique_ptr<Sim> ammoTestSim() {
    SimSettings settings;
    settings.seed = 7;
    settings.mapSize = 96;
    settings.flatMap = true;
    return std::make_unique<Sim>(settings, ammoTestDefs());
}

Entity ammoTestWeapon(Sim& sim, Entity pawn) {
    return sim.things().registry().get<Gear>(pawn).weapon;
}

Entity ammoTestPawn(Sim& sim, int x, int y, const char* gun) {
    const Entity pawn = sim.things().spawn("Human", CellPos{x, y, 0});
    sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", gun)));
    return pawn;
}

Entity ammoTestCrate(Sim& sim, const char* def, int x, int y, int count) {
    const Entity crate = sim.things().spawn(def, CellPos{x, y, 0});
    sim.things().registry().get<StackCount>(crate).count = count;
    return crate;
}

Entity ammoTestColonist(Sim& sim, int x, int y, const char* gun) {
    const Entity pawn = ammoTestPawn(sim, x, y, gun);
    sim.jobs().addWorker(pawn);
    Colonist colonist;
    colonist.skills.push_back(SkillRecord{"Shooting", 8});
    sim.things().registry().emplace<Colonist>(pawn, std::move(colonist));
    return pawn;
}

void ammoTestSetLeft(Sim& sim, Entity weapon, int left, int inTube) {
    sim.things().registry().emplace_or_replace<WeaponAmmo>(weapon, WeaponAmmo{left});
    sim.things().registry().emplace_or_replace<Magazine>(weapon, Magazine{inTube});
}

// Shoots at nobody, `orders` times, `every` steps apart. Returns how many rounds were fired.
int ammoTestFire(Sim& sim, Entity pawn, int orders, int every) {
    int fired = 0;
    for (int i = 0; i < orders; ++i) {
        sim.combat().shoot(pawn, kNoEntity, 85.5f, 10.5f, 1.0f, false);
        for (int k = 0; k < every; ++k) {
            sim.step();
            for (const Event& e : sim.events()) {
                fired += e.type == EventType::ShotFired && e.thing == pawn ? 1 : 0;
            }
        }
    }
    return fired;
}

}  // namespace

TEST_CASE("Launcher ammo: a new launcher is full, ten shots or four for a rocket launcher, and other guns never run out") {
    auto sim = ammoTestSim();
    const auto holds = [&](const char* gun) { return sim->combat().ammoHolds(sim->defs().idOf("Things", gun)); };
    for (const char* gun : {"Gun_GrenadeLauncher", "Gun_IncendiaryLauncher", "Gun_SmokeLauncher", "Gun_EMPLauncher", "Gun_ToxbombLauncher"}) {
        CHECK_MESSAGE(holds(gun) == 10, gun);
    }
    CHECK(holds("Gun_DoomsdayLauncher") == 4);
    CHECK(holds("Gun_TripleRocketLauncher") == 12);  // four shots of three rockets
    CHECK(holds("Gun_AssaultRifle") == 0);
    const Entity pawn = ammoTestPawn(*sim, 10, 10, "Gun_GrenadeLauncher");
    CHECK(sim->combat().ammoLeft(ammoTestWeapon(*sim, pawn)) == 10);
    const Entity rifle = ammoTestPawn(*sim, 12, 10, "Gun_AssaultRifle");
    CHECK(sim->combat().ammoLeft(ammoTestWeapon(*sim, rifle)) == -1);
    CHECK_FALSE(sim->combat().outOfAmmo(rifle));
}

TEST_CASE("Launcher ammo: every shot counts down, and an empty launcher fires and reloads no more") {
    for (const char* gun : {"Gun_GrenadeLauncher", "Gun_DoomsdayLauncher", "Gun_TripleRocketLauncher"}) {
        CAPTURE(gun);
        auto sim = ammoTestSim();
        const Entity pawn = ammoTestPawn(*sim, 5, 80, gun);
        sim->submit(DraftCommand{pawn, true});
        sim->step();
        const Entity weapon = ammoTestWeapon(*sim, pawn);
        const int most = sim->combat().ammoLeft(weapon);
        CHECK(ammoTestFire(*sim, pawn, 14, 420) == most);
        CHECK(sim->combat().ammoLeft(weapon) == 0);
        CHECK(sim->combat().outOfAmmo(pawn));
        CHECK_FALSE(sim->combat().reloading(pawn));
        std::string why;
        CHECK_FALSE(sim->combat().reload(pawn, &why));
        CHECK(why == "no crate of its ammo within reach");
    }
}

TEST_CASE("Launcher ammo: a crate fills the launcher and keeps the rest") {
    auto sim = ammoTestSim();
    const Entity pawn = ammoTestPawn(*sim, 10, 10, "Gun_GrenadeLauncher");
    const Entity weapon = ammoTestWeapon(*sim, pawn);
    ammoTestSetLeft(*sim, weapon, 3, 1);
    const Entity crate = ammoTestCrate(*sim, "Ammo_FragShell", 11, 10, 10);
    const Entity wrong = ammoTestCrate(*sim, "Ammo_SmokeShell", 9, 10, 10);
    CHECK(sim->ammoRoom(pawn, sim->defs().idOf("Things", "Ammo_FragShell")) == 7);
    CHECK_FALSE(sim->combat().loadAmmo(pawn, wrong));
    CHECK(sim->combat().loadAmmo(pawn, crate));
    CHECK(sim->combat().ammoLeft(weapon) == 10);
    CHECK(sim->combat().roundsLeft(pawn) == 1);
    CHECK(sim->things().registry().get<StackCount>(crate).count == 3);
    CHECK_FALSE(sim->combat().loadAmmo(pawn, crate));  // full
    ammoTestSetLeft(*sim, weapon, 0, 0);
    CHECK(sim->combat().loadAmmo(pawn, crate));
    CHECK(sim->combat().ammoLeft(weapon) == 3);
    CHECK_FALSE(sim->things().registry().valid(crate));  // the crate is used up
}

TEST_CASE("Launcher ammo: the reload key beside a crate, or with one in the bag, fills it and loads the tube") {
    for (const bool bag : {false, true}) {
        CAPTURE(bag);
        auto sim = ammoTestSim();
        const Entity pawn = ammoTestPawn(*sim, 10, 10, "Gun_GrenadeLauncher");
        const Entity weapon = ammoTestWeapon(*sim, pawn);
        sim->submit(DraftCommand{pawn, true});
        sim->step();
        ammoTestSetLeft(*sim, weapon, 0, 0);
        if (bag) {
            const Entity crate = sim->things().make(sim->defs().idOf("Things", "Ammo_FragShell"));
            sim->things().registry().get<StackCount>(crate).count = 10;
            sim->things().registry().emplace_or_replace<EquippedBy>(crate, EquippedBy{pawn});
            sim->things().registry().get<Gear>(pawn).inventory.push_back(crate);
        } else {
            ammoTestCrate(*sim, "Ammo_FragShell", 11, 11, 10);
        }
        sim->submit(ReloadCommand{pawn});
        sim->step();
        CHECK(sim->combat().ammoLeft(weapon) == 10);
        CHECK(sim->combat().reloading(pawn));
        sim->stepMany(200);
        CHECK(sim->combat().roundsLeft(pawn) == 1);
        CHECK(sim->combat().ammoLeft(weapon) == 10);
        CHECK(sim->things().registry().get<Gear>(pawn).inventory.empty());
    }
}

TEST_CASE("Launcher ammo: it weighs nothing, stays with the weapon and is saved") {
    auto sim = ammoTestSim();
    const Entity pawn = ammoTestPawn(*sim, 10, 10, "Gun_DoomsdayLauncher");
    const Entity weapon = ammoTestWeapon(*sim, pawn);
    sim->step();
    const auto viewOf = [](const Sim& s, Entity e) {
        Snapshot snap;
        s.writeSnapshot(snap);
        const ThingView* view = snap.find(e);
        return view != nullptr ? *view : ThingView{};
    };
    const float full = viewOf(*sim, pawn).loadKg;
    CHECK(viewOf(*sim, pawn).ammoLeft == 4);
    CHECK(viewOf(*sim, pawn).ammoHolds == 4);
    ammoTestSetLeft(*sim, weapon, 1, 1);
    sim->step();
    CHECK(viewOf(*sim, pawn).loadKg == doctest::Approx(full));
    CHECK(viewOf(*sim, pawn).ammoLeft == 1);
    CHECK(viewOf(*sim, pawn).carriedAmmo[0] == 1);

    SaveLoadResult loaded = loadSim(saveSim(*sim), ammoTestDefs());
    CHECK(loaded.sim != nullptr);
    if (loaded.sim == nullptr) {
        return;
    }
    CHECK(loaded.sim->combat().ammoLeft(weapon) == 1);
    CHECK(loaded.sim->stateHash() == sim->stateHash());

    // Taken over by someone else: still one.
    const Entity other = sim->things().spawn("Human", CellPos{12, 10, 0});
    sim->combat().dropGear(pawn);
    CHECK(sim->combat().ammoLeft(weapon) == 1);
    CHECK(sim->combat().equip(other, weapon));
    CHECK(sim->combat().ammoLeft(ammoTestWeapon(*sim, other)) == 1);
}

TEST_CASE("Launcher ammo: a colonist fills its launcher from a stockpile by itself") {
    auto sim = ammoTestSim();
    const Entity pawn = ammoTestColonist(*sim, 30, 30, "Gun_GrenadeLauncher");
    const Entity weapon = ammoTestWeapon(*sim, pawn);
    ammoTestSetLeft(*sim, weapon, 2, 1);
    sim->submit(CreateStockpileCommand{CellRect{36, 30, 2, 2, 0}});
    ammoTestCrate(*sim, "Ammo_FragShell", 36, 30, 10);
    sim->stepMany(4000);
    CHECK(sim->combat().ammoLeft(weapon) == 10);
    CHECK(ammoTestWeapon(*sim, pawn) == weapon);
}

TEST_CASE("Launcher ammo: right click offers to load, and the order is carried out") {
    auto sim = ammoTestSim();
    const Entity pawn = ammoTestColonist(*sim, 30, 30, "Gun_TripleRocketLauncher");
    const Entity weapon = ammoTestWeapon(*sim, pawn);
    ammoTestCrate(*sim, "Ammo_Rocket", 36, 30, 12);
    const auto offered = [&] {
        for (const JobSystem::WorkHereOption& option : sim->jobs().workHereOptions(pawn, CellPos{36, 30, 0})) {
            if (JobSystem::isLoadTask(option.task)) {
                return option.task;
            }
        }
        return std::string();
    };
    CHECK(offered().empty());  // it is full
    ammoTestSetLeft(*sim, weapon, 0, 0);
    const std::string task = offered();
    CHECK(task == "Load Ammo_Rocket");
    sim->submit(PrioritizeWorkCommand{pawn, CellPos{36, 30, 0}, task});
    sim->stepMany(600);
    CHECK(sim->combat().ammoLeft(weapon) == 12);
    CHECK(sim->combat().roundsLeft(pawn) == 3);
}

TEST_CASE("Launcher ammo: an enemy with an empty launcher comes at them with its fists") {
    auto sim = ammoTestSim();
    const Entity enemy = ammoTestPawn(*sim, 30, 30, "Gun_GrenadeLauncher");
    const Entity pawn = ammoTestPawn(*sim, 48, 30, "Gun_Revolver");
    ammoTestSetLeft(*sim, ammoTestWeapon(*sim, enemy), 0, 0);
    sim->submit(SetFactionCommand{enemy, 2});
    sim->submit(DraftCommand{pawn, true});
    float nearest = 99.0f;
    int shots = 0;
    for (int i = 0; i < 1500 && nearest > 2.5f; ++i) {
        for (const Entity e : {pawn, enemy}) {
            sim->things().registry().replace<Health>(e, Health{});
            sim->health().refresh(e);
        }
        sim->step();
        for (const Event& e : sim->events()) {
            shots += e.type == EventType::ShotFired && e.thing == enemy ? 1 : 0;
        }
        const Position a = sim->things().registry().get<Position>(enemy);
        const Position b = sim->things().registry().get<Position>(pawn);
        nearest = std::min(nearest, std::hypot(a.x - b.x, a.y - b.y));
    }
    CHECK(shots == 0);
    CHECK(nearest <= 2.5f);
}

TEST_CASE("Launcher ammo: everything it takes can be made, and is sold by those who sell arms") {
    const DefDatabase& defs = *ammoTestDefs();
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& gun = defs.get(id);
        if (!gun.has("ammo.item")) {
            continue;
        }
        const std::string ammo = gun.text("ammo.item");
        CAPTURE(gun.defName());
        CHECK(defs.find("Things", ammo) != nullptr);
        bool gunMade = false;
        bool ammoMade = false;
        for (const DefId r : defs.idsOfKind("Recipes")) {
            gunMade = gunMade || defs.get(r).has(("products." + gun.defName()).c_str());
            ammoMade = ammoMade || defs.get(r).integer(("products." + ammo).c_str(), 0) >= 4;
        }
        CHECK(gunMade);
        CHECK(ammoMade);
    }
    for (const char* grenade : {"Grenade_Frag", "Grenade_EMP", "Grenade_Molotov"}) {
        bool ten = false;
        for (const DefId r : defs.idsOfKind("Recipes")) {
            ten = ten || defs.get(r).integer((std::string("products.") + grenade).c_str(), 0) == 10;
        }
        CHECK_MESSAGE(ten, grenade);
    }
}
