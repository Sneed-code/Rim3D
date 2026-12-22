// What the Workshop page says about gear (docs/design/workshop-screen.md), and the ways it hands gear to the bench.
#include "ColonySim/Apparel.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Repair.h"
#include "ColonySim/RepairInfo.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "FuelTestHelper.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define WORKSHOP_REQUIRE(...)                  \
    do {                                       \
        const bool workshopOk = (__VA_ARGS__); \
        CHECK(workshopOk);                     \
        if (!workshopOk) {                     \
            return;                            \
        }                                      \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> workshopDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

Sim workshopSim() { return Sim(SimSettings{5, 64, 0, 0, true}, workshopDefs()); }

Entity workshopSpawn(Sim& sim, const std::string& def, CellPos cell, int count = 1) {
    return testFueled(sim, sim.things().spawn(def, cell, count));
}

Entity workshopPawn(Sim& sim, CellPos cell, const char* name, int crafting) {
    const Entity pawn = sim.things().spawn("Human", cell);
    Colonist colonist;
    colonist.firstName = name;
    colonist.skills.push_back(SkillRecord{"Crafting", crafting, Passion::None, 0.0f, false});
    colonist.skills.push_back(SkillRecord{"Construction", 0, Passion::None, 0.0f, false});
    sim.things().registry().emplace<Colonist>(pawn, std::move(colonist));
    sim.jobs().addWorker(pawn, {}, false);
    return pawn;
}

bool workshopFailed(const Sim& sim) {
    return std::any_of(sim.events().begin(), sim.events().end(), [](const Event& e) { return e.type == EventType::CommandFailed; });
}

bool workshopHas(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

const GearEntry* workshopFind(const std::vector<GearEntry>& list, Entity item) {
    for (const GearEntry& entry : list) {
        if (entry.item == item) {
            return &entry;
        }
    }
    return nullptr;
}

const FitOutlook* workshopPart(const Sim& sim, const std::vector<FitOutlook>& list, const char* name) {
    for (const FitOutlook& fit : list) {
        if (sim.defs().get(fit.part).defName() == name) {
            return &fit;
        }
    }
    return nullptr;
}

// Puts an item into the pawn's bag and on it (a weapon in hand, clothes worn).
void workshopWear(Sim& sim, Entity pawn, Entity item) {
    sim.submit(InventoryCommand{pawn, "Take", item, 0});
    sim.step();
    sim.submit(InventoryCommand{pawn, "Wear", item, 0});
    sim.step();
}

}  // namespace

TEST_CASE("Workshop: the outlook says in order what a repair lacks, and says nothing once the job can start") {
    Sim sim = workshopSim();
    entt::registry& reg = sim.things().registry();
    const Entity rifle = workshopSpawn(sim, "Gun_BoltActionRifle", CellPos{19, 19, 0});
    WORKSHOP_REQUIRE(rifle != kNoEntity);
    sim.step();
    CHECK(repairOutlook(sim, rifle).repairable);
    CHECK(repairOutlook(sim, rifle).problem.empty());  // like new: nothing to say
    CHECK(repairOutlook(sim, rifle).count == 0);
    reg.get<HitPoints>(rifle).current = 40;

    CHECK(workshopHas(repairOutlook(sim, rifle).problem, "Build a bench"));
    CHECK(workshopHas(repairOutlook(sim, rifle).problem, "smithy"));
    const Entity smithy = workshopSpawn(sim, "FueledSmithy", CellPos{20, 20, 0});
    WORKSHOP_REQUIRE(smithy != kNoEntity);
    workshopSpawn(sim, "TorchLamp", CellPos{17, 17, 0});
    sim.step();
    RepairOutlook look = repairOutlook(sim, rifle);
    CHECK(look.count == 7);
    CHECK(look.near == 0);
    CHECK(workshopHas(look.problem, "7 steel within 12 m"));
    workshopSpawn(sim, "Steel", CellPos{22, 22, 0}, 30);
    CHECK(workshopHas(repairOutlook(sim, rifle).problem, "Nobody does"));

    const Entity ana = workshopPawn(sim, CellPos{18, 18, 0}, "Ana", 4);
    const Entity bo = workshopPawn(sim, CellPos{17, 18, 0}, "Bo", 9);
    sim.step();
    look = repairOutlook(sim, rifle);
    CHECK_MESSAGE(look.problem.empty(), look.problem);
    CHECK(look.worker == "Bo");  // the better crafter
    CHECK(look.near == 30);
    CHECK(look.minutes > 0.0f);

    // Bo steered by the player: Ana is the best left. Only a steered one left: it says so.
    reg.emplace<PlayerControl>(bo);
    CHECK(repairOutlook(sim, rifle).worker == "Ana");
    reg.emplace<PlayerControl>(ana);
    CHECK(workshopHas(repairOutlook(sim, rifle).problem, "Only you"));
    reg.remove<PlayerControl>(ana);

    // An empty problem is a promise: the job is taken and finished.
    sim.submit(RepairGearCommand{rifle, true});
    sim.step();
    CHECK(!workshopFailed(sim));
    int steps = 0;
    while (steps < 4000 && reg.get<HitPoints>(rifle).current < 100) {
        sim.step();
        ++steps;
    }
    CHECK(reg.get<HitPoints>(rifle).current == 100);
}

TEST_CASE("Workshop: the list holds what the pawn has on it, what is at the bench and what lies within reach") {
    Sim sim = workshopSim();
    entt::registry& reg = sim.things().registry();
    const CellPos here{30, 30, 0};
    const Entity me = workshopPawn(sim, here, "Ada", 0);
    reg.emplace<PlayerControl>(me);
    const Entity shirt = workshopSpawn(sim, "Apparel_TShirt", here);
    const Entity rifle = workshopSpawn(sim, "Gun_BoltActionRifle", here);
    const Entity revolver = workshopSpawn(sim, "Gun_Revolver", here);
    const Entity helmet = workshopSpawn(sim, "Apparel_SimpleHelmet", here);
    sim.step();
    workshopWear(sim, me, shirt);
    workshopWear(sim, me, rifle);
    sim.submit(InventoryCommand{me, "Take", helmet, 0});
    sim.step();
    const Entity wholeKnife = workshopSpawn(sim, "Melee_Knife", here);
    const Entity farRifle = workshopSpawn(sim, "Gun_BoltActionRifle", CellPos{50, 50, 0});
    const Entity marked = workshopSpawn(sim, "Melee_Knife", CellPos{48, 50, 0});
    reg.get<HitPoints>(marked).current = 10;
    sim.submit(RepairGearCommand{marked, true});
    sim.step();

    const std::vector<GearEntry> list = workshopGear(sim, me);
    const GearEntry* entry = workshopFind(list, shirt);
    WORKSHOP_REQUIRE(entry != nullptr);
    CHECK(entry->place == GearPlace::Worn);
    CHECK(!entry->gun);
    entry = workshopFind(list, rifle);
    WORKSHOP_REQUIRE(entry != nullptr);
    CHECK(entry->place == GearPlace::Weapon);
    CHECK(entry->gun);
    entry = workshopFind(list, helmet);
    WORKSHOP_REQUIRE(entry != nullptr);
    CHECK(entry->place == GearPlace::Bag);
    entry = workshopFind(list, marked);
    WORKSHOP_REQUIRE(entry != nullptr);
    CHECK(entry->place == GearPlace::Bench);
    CHECK(entry->repairMarked);
    entry = workshopFind(list, revolver);
    WORKSHOP_REQUIRE(entry != nullptr);
    CHECK(entry->place == GearPlace::Ground);
    CHECK(workshopFind(list, wholeKnife) == nullptr);  // nothing to mend, takes no parts
    CHECK(workshopFind(list, farRifle) == nullptr);    // lying about far away
    CHECK(std::is_sorted(list.begin(), list.end(), [](const GearEntry& a, const GearEntry& b) { return a.place < b.place; }));
}

TEST_CASE("Workshop: PutDown lays worn, held and bagged gear on the ground, and the mark takes in the same step") {
    Sim sim = workshopSim();
    entt::registry& reg = sim.things().registry();
    const CellPos here{30, 30, 0};
    const Entity me = workshopPawn(sim, here, "Ada", 0);
    reg.emplace<PlayerControl>(me);
    const Entity shirt = workshopSpawn(sim, "Apparel_TShirt", here);
    const Entity rifle = workshopSpawn(sim, "Gun_BoltActionRifle", here);
    const Entity helmet = workshopSpawn(sim, "Apparel_SimpleHelmet", here);
    sim.step();
    workshopWear(sim, me, shirt);
    workshopWear(sim, me, rifle);
    sim.submit(InventoryCommand{me, "Take", helmet, 0});
    sim.step();
    for (const Entity item : {shirt, rifle, helmet}) {
        CHECK(!sim.things().spawned(item));
        reg.get<HitPoints>(item).current = reg.get<HitPoints>(item).max / 2;
        sim.submit(InventoryCommand{me, "PutDown", item, 0});
        sim.submit(RepairGearCommand{item, true});
        sim.step();
        CHECK(!workshopFailed(sim));
        CHECK(sim.things().spawned(item));
        CHECK(reg.all_of<RepairMark>(item));
    }
    sim.submit(InventoryCommand{me, "PutDown", rifle, 0});  // no longer on it
    sim.step();
    CHECK(workshopFailed(sim));
}

TEST_CASE("Workshop: a worn piece is mended by its wearer, who is told to let go of the controls") {
    Sim sim = workshopSim();
    entt::registry& reg = sim.things().registry();
    const CellPos here{30, 30, 0};
    const Entity me = workshopPawn(sim, here, "Ada", 0);
    const Entity shirt = workshopSpawn(sim, "Apparel_TShirt", here);
    workshopSpawn(sim, "TailorBenchHand", CellPos{33, 33, 0});
    workshopSpawn(sim, "Cloth", CellPos{34, 30, 0}, 20);
    sim.step();
    reg.emplace<PlayerControl>(me);
    workshopWear(sim, me, shirt);
    reg.emplace_or_replace<Durability>(shirt, Durability{0.5f});
    RepairOutlook look = repairOutlook(sim, shirt);
    CHECK(look.worker == "Ada");
    CHECK(look.count == 2);
    CHECK(workshopHas(look.problem, "let go of the controls"));
    reg.remove<PlayerControl>(me);
    look = repairOutlook(sim, shirt);
    CHECK_MESSAGE(look.problem.empty(), look.problem);
}

TEST_CASE("Workshop: the parts for a gun, what they change and what they lack") {
    Sim sim = workshopSim();
    entt::registry& reg = sim.things().registry();
    const Entity rifle = workshopSpawn(sim, "Gun_BoltActionRifle", CellPos{19, 19, 0});
    const Entity revolver = workshopSpawn(sim, "Gun_Revolver", CellPos{18, 19, 0});
    const Entity knife = workshopSpawn(sim, "Melee_Knife", CellPos{17, 19, 0});
    sim.step();
    CHECK(fitOutlooks(sim, knife).empty());
    std::vector<FitOutlook> parts = fitOutlooks(sim, rifle);
    CHECK(parts.size() == sim.repair().upgrades().size());
    const FitOutlook* scope = workshopPart(sim, parts, "WeaponPart_Scope");
    WORKSHOP_REQUIRE(scope != nullptr);
    CHECK(scope->slot == "Optic");
    CHECK(scope->blocker.empty());
    CHECK(workshopHas(scope->problem, "Build a bench"));
    CHECK(scope->good == std::vector<std::string>{"+25% range", "+5% accuracy"});
    CHECK(scope->bad == std::vector<std::string>{"+10% aiming time"});
    // Less recoil is better, and reads so.
    const FitOutlook* compensator = workshopPart(sim, parts, "WeaponPart_Compensator");
    WORKSHOP_REQUIRE(compensator != nullptr);
    CHECK(compensator->good == std::vector<std::string>{"-30% recoil"});
    CHECK(compensator->bad.empty());

    // A sidearm takes no scope.
    parts = fitOutlooks(sim, revolver);
    scope = workshopPart(sim, parts, "WeaponPart_Scope");
    WORKSHOP_REQUIRE(scope != nullptr);
    CHECK(!scope->blocker.empty());

    // Fitted: it says so, and the slot is taken.
    reg.emplace<FitOrder>(rifle, FitOrder{sim.defs().idOf("Things", "WeaponPart_Scope")});
    parts = fitOutlooks(sim, rifle);
    CHECK(workshopPart(sim, parts, "WeaponPart_Scope")->ordered);
    sim.repair().finishFit(rifle, sim.defs().idOf("Things", "WeaponPart_Scope"));
    parts = fitOutlooks(sim, rifle);
    CHECK(workshopPart(sim, parts, "WeaponPart_Scope")->fitted);
    CHECK(!workshopPart(sim, parts, "WeaponPart_Scope")->ordered);
    CHECK(workshopPart(sim, parts, "WeaponPart_Scope")->blocker.empty());
}
