// Tests for the year run's survival fixes: colonists go to a warm room when the cold gets to them, and pick up loose weapons
// (docs/design/temperature.md "Seeking warmth", docs/design/weapons.md "Picking weapons up").
#include "ColonySim/Apparel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define COLDARMS_REQUIRE(...)                                   \
    do {                                                        \
        const bool coldarmsOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                     \
        CHECK(coldarmsOk);                                      \
        if (!coldarmsOk) {                                      \
            return;                                             \
        }                                                       \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> coldArmsDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return db;
    }();
    return defs;
}

std::unique_ptr<Sim> coldArmsSim(float outdoor) {
    SimSettings settings;
    settings.seed = 31;
    settings.mapSize = 64;
    settings.flatMap = true;
    auto sim = std::make_unique<Sim>(settings, coldArmsDefs());
    sim->setOutdoorOverride(outdoor);
    sim->temperature().setSourceRunning([](Entity) { return true; });
    return sim;
}

Entity coldArmsColonist(Sim& sim, int x, int y) {
    const Entity pawn = sim.things().spawn("Human", CellPos{x, y, 0});
    sim.jobs().addWorker(pawn);
    sim.things().registry().emplace<Colonist>(pawn, Colonist{});
    return pawn;
}

// A walled room 10..16 square with a door in the south wall, a campfire inside; warmed for a day.
void coldArmsWarmRoom(Sim& sim, bool fire) {
    const CellPos door{13, 16, 0};
    for (int y = 10; y <= 16; ++y) {
        for (int x = 10; x <= 16; ++x) {
            if ((x == 10 || x == 16 || y == 10 || y == 16) && !(x == door.x && y == door.y)) {
                sim.things().spawn("Wall", CellPos{x, y, 0});
            }
        }
    }
    sim.things().spawn("Door", door);
    sim.rooms().update();
    if (fire) {
        sim.things().spawn("Campfire", CellPos{12, 12, 0});
    }
    sim.stepMany(24 * 3600);
}

JobType coldArmsJob(Sim& sim, Entity pawn) { return sim.things().registry().get<Worker>(pawn).job.type; }

}  // namespace

TEST_CASE("Cold: a colonist with hypothermia setting in walks into the warm room and stays until it has recovered") {
    auto sim = coldArmsSim(-20.0f);
    coldArmsWarmRoom(*sim, true);
    COLDARMS_REQUIRE(sim->temperature().temperatureAt(CellPos{13, 13, 0}) > 20.0f);
    const Entity pawn = coldArmsColonist(*sim, 24, 24);
    const DefId hypothermia = sim->defs().idOf("Hediffs", "Hypothermia");
    COLDARMS_REQUIRE(sim->health().setEnvironmentSeverity(pawn, hypothermia, 0.3f));
    bool sought = false;
    for (int i = 0; i < 1200 && !sought; ++i) {
        sim->step();
        // Out in the frost it first seeks shelter (SeekShelter, outside its safe range); either job takes it to the warm room.
        sought = coldArmsJob(*sim, pawn) == JobType::SeekWarmth || coldArmsJob(*sim, pawn) == JobType::SeekShelter;
    }
    CHECK(sought);
    sim->stepMany(900);
    const Room* room = sim->rooms().roomOf(cellOf(sim->things().registry().get<Position>(pawn)));
    COLDARMS_REQUIRE(room != nullptr);
    CHECK(room->enclosed());
    CHECK(sim->temperature().ambientOf(pawn) > 16.0f);
    // It recovers (0.9 a day) and then goes about its business; in the end it is alive and its hypothermia gone.
    sim->stepMany(86400 / 2);
    CHECK(sim->health().environmentSeverity(pawn, hypothermia) < sim->temperature().numbers().warmEnoughSeverity + 0.001f);
    CHECK_FALSE(sim->health().incapacitated(pawn));
}

TEST_CASE("Cold: with no warm room, or a colonist that is not cold enough, nothing is sought") {
    {
        auto sim = coldArmsSim(-20.0f);
        coldArmsWarmRoom(*sim, false);  // the room is as cold as outside
        const Entity pawn = coldArmsColonist(*sim, 24, 24);
        const DefId hypothermia = sim->defs().idOf("Hediffs", "Hypothermia");
        COLDARMS_REQUIRE(sim->health().setEnvironmentSeverity(pawn, hypothermia, 0.3f));
        for (int i = 0; i < 600; ++i) {
            sim->step();
            CHECK(coldArmsJob(*sim, pawn) != JobType::SeekWarmth);
        }
    }
    {
        auto sim = coldArmsSim(-20.0f);
        coldArmsWarmRoom(*sim, true);
        const Entity pawn = coldArmsColonist(*sim, 24, 24);
        for (int i = 0; i < 100; ++i) {  // the illness has not set in yet: only a little over a game minute outside
            sim->step();
            CHECK(coldArmsJob(*sim, pawn) != JobType::SeekWarmth);
        }
    }
}

TEST_CASE("Heat: in a heat wave with nowhere cool a tired colonist still goes to sleep") {
    auto sim = coldArmsSim(45.0f);
    coldArmsWarmRoom(*sim, false);  // as hot as outside
    const Entity pawn = coldArmsColonist(*sim, 13, 13);
    entt::registry& reg = sim->things().registry();
    COLDARMS_REQUIRE(reg.all_of<Needs>(pawn));
    reg.get<Needs>(pawn).rest = 0.0f;
    reg.get<Needs>(pawn).food = 1.0f;
    COLDARMS_REQUIRE(sim->temperature().outsideSafeRange(pawn));
    sim->stepMany(180);
    CHECK(coldArmsJob(*sim, pawn) == JobType::LayDown);
    const float rest = reg.get<Needs>(pawn).rest;
    sim->stepMany(1800);
    CHECK(coldArmsJob(*sim, pawn) == JobType::LayDown);
    CHECK(reg.get<Needs>(pawn).rest > rest);
}

TEST_CASE("Cold: a colonist whose frozen hands no longer work lets go of its work, and takes it up again once it can") {
    auto sim = coldArmsSim(-60.0f);  // no warm room to go to
    const Entity pawn = coldArmsColonist(*sim, 26, 24);
    std::string error;
    const Entity frame =
        sim->construction().placeBlueprint(sim->defs().idOf("Things", "Wall"), sim->defs().idOf("Things", "Steel"), CellPos{28, 24, 0}, Rot4::North, error);
    COLDARMS_REQUIRE(frame != kNoEntity);
    COLDARMS_REQUIRE(sim->construction().deliver(frame, sim->defs().idOf("Things", "Steel"), 5) == 5);
    int waited = 0;
    while (coldArmsJob(*sim, pawn) != JobType::BuildFrame && waited < 300) {
        sim->step();
        ++waited;
    }
    COLDARMS_REQUIRE(coldArmsJob(*sim, pawn) == JobType::BuildFrame);
    const DefId hypothermia = sim->defs().idOf("Hediffs", "Hypothermia");
    COLDARMS_REQUIRE(sim->health().setEnvironmentSeverity(pawn, hypothermia, 0.75f));
    sim->stepMany(120);
    CHECK(sim->health().capacityValue(pawn, "Manipulation") <= 0.0f);
    CHECK_FALSE(sim->health().incapacitated(pawn));
    int working = 0;
    for (int i = 0; i < 600; ++i) {
        sim->step();
        working += coldArmsJob(*sim, pawn) == JobType::BuildFrame ? 1 : 0;
    }
    CHECK(working == 0);
    COLDARMS_REQUIRE(sim->health().setEnvironmentSeverity(pawn, hypothermia, 0.05f));
    sim->setOutdoorOverride(20.0f);
    sim->stepMany(3600);
    CHECK_FALSE(sim->things().registry().valid(frame));
    CHECK(sim->map().buildingAt(CellPos{28, 24, 0}) != kNoEntity);
}

TEST_CASE("Health: a colonist poisoned to the brink drops an ordered haul instead of starting it again every step") {
    auto sim = coldArmsSim(20.0f);
    const Entity pawn = coldArmsColonist(*sim, 26, 24);
    sim->submit(CreateStockpileCommand{CellRect{10, 10, 3, 3, 0}});
    sim->things().spawn("WoodLog", CellPos{34, 24, 0}, 5);
    sim->submit(PrioritizeWorkCommand{pawn, CellPos{34, 24, 0}, {}});
    sim->stepMany(2);
    COLDARMS_REQUIRE(coldArmsJob(*sim, pawn) == JobType::HaulToCell);
    COLDARMS_REQUIRE(sim->health().setEnvironmentSeverity(pawn, sim->defs().idOf("Hediffs", "ToxicBuildup"), 0.85f));
    sim->stepMany(3);
    COLDARMS_REQUIRE(!sim->jobs().fitToWork(pawn));
    int started = 0;
    for (int i = 0; i < 60; ++i) {
        sim->step();
        for (const Event& e : sim->events()) {
            started += e.type == EventType::JobStarted && e.thing == pawn && e.job == JobType::HaulToCell ? 1 : 0;
        }
    }
    CHECK(started == 0);
    CHECK_FALSE(sim->things().registry().all_of<ForcedWork>(pawn));
}

TEST_CASE("Health: a colonist poisoned to the brink lets go of its work, and takes it up again once its head is clear") {
    // It would lie unconscious in RimWorld. Here it stays up, and as a doctor it held its patient for three hours (soak, 384
    // seed 7 day 4).
    auto sim = coldArmsSim(20.0f);
    const Entity pawn = coldArmsColonist(*sim, 26, 24);
    std::string error;
    const Entity frame =
        sim->construction().placeBlueprint(sim->defs().idOf("Things", "Wall"), sim->defs().idOf("Things", "Steel"), CellPos{28, 24, 0}, Rot4::North, error);
    COLDARMS_REQUIRE(frame != kNoEntity);
    COLDARMS_REQUIRE(sim->construction().deliver(frame, sim->defs().idOf("Things", "Steel"), 5) == 5);
    int waited = 0;
    while (coldArmsJob(*sim, pawn) != JobType::BuildFrame && waited < 300) {
        sim->step();
        ++waited;
    }
    COLDARMS_REQUIRE(coldArmsJob(*sim, pawn) == JobType::BuildFrame);
    const DefId toxic = sim->defs().idOf("Hediffs", "ToxicBuildup");
    COLDARMS_REQUIRE(sim->health().setEnvironmentSeverity(pawn, toxic, 0.85f));
    sim->stepMany(3);
    CHECK(sim->health().barelyConscious(pawn));
    CHECK(sim->jobs().canUseHands(pawn));
    CHECK_FALSE(sim->health().incapacitated(pawn));
    int working = 0;
    for (int i = 0; i < 300; ++i) {
        sim->step();
        working += coldArmsJob(*sim, pawn) == JobType::BuildFrame ? 1 : 0;
    }
    CHECK(working == 0);
    COLDARMS_REQUIRE(sim->health().setEnvironmentSeverity(pawn, toxic, 0.1f));
    sim->stepMany(3600);
    CHECK(sim->map().buildingAt(CellPos{28, 24, 0}) != kNoEntity);
    CHECK_FALSE(sim->things().registry().valid(frame));
}

TEST_CASE("Weapons: a colonist picks up a loose weapon for a slot it has nothing in, once, and two do not fight over one") {
    auto sim = coldArmsSim(15.0f);
    // Weapons are only taken from stockpiles (docs/design/gear-choice.md).
    sim->jobs().zones().createStockpile(CellRect{20, 23, 3, 8, 0});
    const Entity first = coldArmsColonist(*sim, 20, 20);
    const Entity second = coldArmsColonist(*sim, 22, 20);
    const Entity revolver = sim->things().spawn("Gun_Revolver", CellPos{21, 24, 0});
    COLDARMS_REQUIRE(revolver != kNoEntity);
    sim->stepMany(900);
    const Entity a = sim->combat().weaponIn(first, WeaponSlot::Sidearm);
    const Entity b = sim->combat().weaponIn(second, WeaponSlot::Sidearm);
    CHECK(((a == revolver) != (b == revolver)));  // exactly one of them has it
    // The other colonist takes the second one; a third is left lying, both having a sidearm.
    const Entity second2 = sim->things().spawn("Gun_Revolver", CellPos{21, 26, 0});
    sim->stepMany(900);
    CHECK_FALSE(sim->things().spawned(second2));
    CHECK(sim->combat().weaponIn(first, WeaponSlot::Sidearm) != kNoEntity);
    CHECK(sim->combat().weaponIn(second, WeaponSlot::Sidearm) != kNoEntity);
    const Entity spare = sim->things().spawn("Gun_Revolver", CellPos{21, 27, 0});
    sim->stepMany(900);
    CHECK(sim->things().spawned(spare));
    // Another gun slot is taken (a shotgun for the primary slot), and a melee weapon for the melee slot.
    const Entity shotgun = sim->things().spawn("Gun_PumpShotgun", CellPos{21, 28, 0});
    const Entity knife = sim->things().spawn("Melee_Knife", CellPos{21, 29, 0});
    sim->stepMany(2500);  // a colonist looks for clothes and weapons every 1,200 steps when it finds none
    CHECK_FALSE(sim->things().spawned(shotgun));
    CHECK_FALSE(sim->things().spawned(knife));
}

TEST_CASE("Weapons: an equip order takes a loose gun from a colonist that is only walking over to pick it up") {
    auto sim = coldArmsSim(15.0f);
    const Entity walker = coldArmsColonist(*sim, 20, 10);
    const Entity player = sim->things().spawn("Human", CellPos{40, 40, 0});
    sim->jobs().zones().createStockpile(CellRect{20, 50, 1, 1, 0});
    const Entity rifle = sim->things().spawn("Gun_BoltActionRifle", CellPos{20, 50, 0});
    COLDARMS_REQUIRE(rifle != kNoEntity);
    const auto walking = [&] {
        const Job& job = sim->things().registry().get<Worker>(walker).job;
        return job.type == JobType::EquipWeapon && job.thing == rifle;
    };
    for (int i = 0; i < 600 && !walking(); ++i) {
        sim->step();
    }
    COLDARMS_REQUIRE(walking());
    sim->submit(EquipCommand{player, rifle});
    sim->step();
    CHECK(sim->things().registry().get<Gear>(player).weapon == rifle);
    CHECK_FALSE(walking());
    sim->stepMany(300);
    CHECK(sim->combat().weaponIn(walker, WeaponSlot::Primary) == kNoEntity);
    CHECK(sim->things().registry().get<Gear>(player).weapon == rifle);
}

TEST_CASE("Cold: raiders and visitors come dressed for the weather") {
    // In the soak runs sixteen visitors froze to death in the tundra in shirt and trousers.
    for (const float outdoor : {-20.0f, 21.0f}) {
        auto sim = coldArmsSim(outdoor);
        coldArmsColonist(*sim, 32, 32);
        uint32_t id = 0;
        std::string error;
        const bool visiting = sim->trade().startVisit("FrayCompact", VisitKind::Visitors, "", 3, id, error);
        INFO(error);
        COLDARMS_REQUIRE(visiting);
        sim->submit(StartRaidCommand{"Pirate", 150.0f, 0});
        sim->step();
        const entt::registry& reg = sim->things().registry();
        int guests = 0;
        int warm = 0;
        for (const auto [pawn, person, gear] : reg.view<const Colonist, const Gear>().each()) {
            if (sim->fighters().factionOf(pawn) == kPlayerFaction) {
                continue;
            }
            ++guests;
            float min = 0.0f;
            float max = 0.0f;
            CHECK(sim->temperature().safeRange(pawn, min, max));
            CHECK(min <= outdoor);
            for (const Entity worn : gear.apparel) {
                warm += sim->defs().get(reg.get<Thing>(worn).def).defName() == "Apparel_Tuque" ? 1 : 0;
                if (sim->defs().get(reg.get<Thing>(worn).def).text("gear.kind") == "Clothing") {
                    CHECK(sim->apparel().stats().insulationCold(reg, worn) > 5.0f);  // never clothes of nothing at all
                }
                CHECK(reg.get<EquippedBy>(worn).pawn == pawn);
            }
        }
        CHECK(guests >= 3);
        CHECK((warm > 0) == (outdoor < 0.0f));
    }
}
