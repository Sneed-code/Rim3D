// Tests for docs/design/gear-choice.md (sneed 2026-12-07): weapons by skill and damage per second from stockpiles,
// locks and weapon kinds, self-tending without medicine, tainted clothes stripped for materials, clothes' hidden
// owners, the nudist's own outfit and changing clothes for better quality.
#include "ColonySim/Apparel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/GearChoice.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Zones.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define GEAR_REQUIRE(...)                                   \
    do {                                                    \
        const bool gearOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                 \
        CHECK(gearOk);                                      \
        if (!gearOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> gearTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return db;
    }();
    return defs;
}

std::unique_ptr<Sim> gearTestSim(uint64_t seed = 31) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 96;
    settings.flatMap = true;
    settings.pawns = 0;
    settings.items = 0;
    return std::make_unique<Sim>(settings, gearTestDefs());
}

Entity gearColonist(Sim& sim, int x, int y, int shooting, int melee = 3, const char* trait = nullptr) {
    const Entity pawn = sim.things().spawn("Human", CellPos{x, y, 0});
    sim.jobs().addWorker(pawn);
    Colonist colonist;
    colonist.skills.push_back(SkillRecord{"Shooting", shooting});
    colonist.skills.push_back(SkillRecord{"Melee", melee});
    if (trait != nullptr) {
        colonist.traits.push_back(TraitRecord{trait, 0});
    }
    sim.things().registry().emplace<Colonist>(pawn, std::move(colonist));
    return pawn;
}

Entity gearItem(Sim& sim, const char* def, int x, int y) {
    return sim.things().spawn(def, CellPos{x, y, 0});
}

Entity gearHeld(const Sim& sim, Entity pawn, WeaponSlot slot = WeaponSlot::Primary) {
    return sim.combat().weaponIn(pawn, slot);
}

void gearRun(Sim& sim, int steps) {
    for (int i = 0; i < steps; ++i) {
        sim.step();
    }
}

int gearCountOf(const Sim& sim, const char* def) {
    const DefId id = sim.defs().idOf("Things", def);
    int count = 0;
    for (const auto [e, thing] : sim.things().registry().view<const Thing>().each()) {
        if (thing.def == id && sim.things().spawned(e)) {
            const StackCount* stack = sim.things().registry().try_get<StackCount>(e);
            count += stack != nullptr ? stack->count : 1;
        }
    }
    return count;
}

uint32_t gearOutfitId(const Sim& sim, const char* name) {
    for (const OutfitPolicy& o : sim.apparel().outfits()) {
        if (o.name == name) {
            return o.id;
        }
    }
    return 0;
}

}  // namespace

TEST_CASE("Gear choice: weapon kinds come from the def's name, or its own weaponKind") {
    const auto defs = gearTestDefs();
    const auto kindOf = [&](const char* name) { return weaponKindOf(*defs->find("Things", name)); };
    CHECK(kindOf("Gun_Revolver") == WeaponKind::Pistol);
    CHECK(kindOf("Gun_MachinePistol") == WeaponKind::Pistol);
    CHECK(kindOf("Gun_HeavySMG") == WeaponKind::Smg);
    CHECK(kindOf("Gun_AssaultRifle") == WeaponKind::Rifle);
    CHECK(kindOf("Gun_PumpShotgun") == WeaponKind::Shotgun);
    CHECK(kindOf("Gun_ChainShotgun") == WeaponKind::Shotgun);
    CHECK(kindOf("Gun_SniperRifle") == WeaponKind::Sniper);
    CHECK(kindOf("Gun_Minigun") == WeaponKind::Heavy);
    CHECK(kindOf("Gun_TripleRocketLauncher") == WeaponKind::Launcher);
    CHECK(kindOf("Gun_RecurveBow") == WeaponKind::Bow);
    CHECK(kindOf("Gun_Pila") == WeaponKind::Thrown);
    CHECK(kindOf("Melee_Longsword") == WeaponKind::Blade);
    CHECK(kindOf("Melee_Mace") == WeaponKind::Blunt);
    CHECK(kindOf("Melee_Spear") == WeaponKind::Spear);
    WeaponKind back = WeaponKind::Pistol;
    CHECK(weaponKindFromName(weaponKindName(WeaponKind::Launcher), back));
    CHECK(back == WeaponKind::Launcher);
}

TEST_CASE("Gear choice: every weapon has a damage per second; better guns and better quality deal more") {
    auto sim = gearTestSim();
    const Entity rifle = gearItem(*sim, "Gun_AssaultRifle", 10, 10);
    const Entity bolt = gearItem(*sim, "Gun_BoltActionRifle", 11, 10);
    const Entity minigun = gearItem(*sim, "Gun_Minigun", 12, 10);
    const Entity sword = gearItem(*sim, "Melee_Longsword", 13, 10);
    const Entity knife = gearItem(*sim, "Melee_Knife", 14, 10);
    CHECK(sim->combat().weaponDps(rifle) > 0.0f);
    CHECK(sim->combat().weaponDps(rifle) > sim->combat().weaponDps(bolt));
    CHECK(sim->combat().weaponDps(minigun) > 0.0f);
    CHECK(sim->combat().weaponDps(sword) > sim->combat().weaponDps(knife));
    CHECK(sim->combat().weaponDps(knife) > 0.0f);
}

TEST_CASE("Gear choice: the best gun in the stockpile goes to the best shot, and the old one trickles down") {
    auto sim = gearTestSim();
    sim->submit(CreateStockpileCommand{CellRect{30, 30, 4, 4, 0}});
    sim->step();
    const Entity ace = gearColonist(*sim, 20, 20, 13);
    const Entity rookie = gearColonist(*sim, 22, 20, 7);
    const Entity bolt = gearItem(*sim, "Gun_BoltActionRifle", 20, 21);
    GEAR_REQUIRE(sim->combat().carryWeapon(ace, bolt));
    const Entity rifle = gearItem(*sim, "Gun_AssaultRifle", 31, 31);
    bool done = false;
    for (int i = 0; i < 4000 && !done; ++i) {
        sim->step();
        done = gearHeld(*sim, ace) == rifle && gearHeld(*sim, rookie) == bolt;
    }
    CHECK(gearHeld(*sim, ace) == rifle);
    CHECK(gearHeld(*sim, rookie) == bolt);

    // With no stockpile at all, a gun lying about is left alone.
    auto bare = gearTestSim();
    const Entity unarmed = gearColonist(*bare, 20, 20, 10);
    const Entity loose = gearItem(*bare, "Gun_AssaultRifle", 24, 20);
    gearRun(*bare, 1500);
    CHECK(gearHeld(*bare, unarmed) == kNoEntity);
    CHECK(bare->things().spawned(loose));
}

TEST_CASE("Gear choice: a locked slot and a forbidden kind of weapon are left alone") {
    auto sim = gearTestSim();
    sim->submit(CreateStockpileCommand{CellRect{30, 30, 4, 4, 0}});
    sim->step();
    const Entity locked = gearColonist(*sim, 20, 20, 13);
    const Entity shotgunsOnly = gearColonist(*sim, 22, 20, 10);
    GearChoiceCommand lock;
    lock.pawn = locked;
    lock.action = GearChoiceAction::LockWeapon;
    lock.slot = WeaponSlot::Primary;
    sim->submit(lock);
    GearChoiceCommand kinds;
    kinds.pawn = shotgunsOnly;
    kinds.action = GearChoiceAction::WeaponKinds;
    kinds.value = 1u << static_cast<unsigned>(WeaponKind::Shotgun);
    sim->submit(kinds);
    sim->step();
    const Entity rifle = gearItem(*sim, "Gun_AssaultRifle", 31, 31);
    gearRun(*sim, 1500);
    CHECK(gearHeld(*sim, locked) == kNoEntity);
    CHECK(gearHeld(*sim, shotgunsOnly) == kNoEntity);
    CHECK(sim->things().spawned(rifle));
    const Entity shotgun = gearItem(*sim, "Gun_PumpShotgun", 32, 31);
    bool got = false;
    for (int i = 0; i < 3000 && !got; ++i) {
        sim->step();
        got = gearHeld(*sim, shotgunsOnly) == shotgun;
    }
    CHECK(got);
    // Putting it back empties the slot and keeps it empty.
    GearChoiceCommand back;
    back.pawn = shotgunsOnly;
    back.action = GearChoiceAction::ReturnWeapon;
    back.slot = WeaponSlot::Primary;
    sim->submit(back);
    sim->step();
    CHECK(gearHeld(*sim, shotgunsOnly) == kNoEntity);
    CHECK(sim->things().spawned(shotgun));
    const GearChoice* choice = sim->things().registry().try_get<GearChoice>(shotgunsOnly);
    GEAR_REQUIRE(choice != nullptr);
    CHECK(choice->locked(WeaponSlot::Primary));
}

TEST_CASE("Gear choice: a colonist tends its own wounds without medicine, unless switched off") {
    auto sim = gearTestSim();
    const Entity pawn = gearColonist(*sim, 20, 20, 5);
    const Entity medicine = sim->things().spawn("MedicineIndustrial", CellPos{21, 20, 0}, 5);
    sim->submit(DamagePawnCommand{pawn, "Cut", 6.0f, 0});
    sim->step();
    GEAR_REQUIRE(sim->health().needsTending(pawn));
    bool tended = false;
    for (int i = 0; i < 2000 && !tended; ++i) {
        sim->step();
        tended = !sim->health().needsTending(pawn);
    }
    CHECK(tended);
    if (medicine != kNoEntity) {
        CHECK(gearCountOf(*sim, "MedicineIndustrial") == 5);  // tending never uses medicine
    }

    auto other = gearTestSim();
    const Entity stoic = gearColonist(*other, 20, 20, 5);
    GearChoiceCommand off;
    off.pawn = stoic;
    off.action = GearChoiceAction::SelfTend;
    off.value = 0;
    other->submit(off);
    other->step();
    other->submit(DamagePawnCommand{stoic, "Cut", 6.0f, 0});
    other->step();
    gearRun(*other, 1500);
    CHECK(other->health().needsTending(stoic));
}

TEST_CASE("Gear choice: tainted clothes can't be worn; stripped off the dead they come back as materials") {
    auto sim = gearTestSim();
    const Entity dead = sim->things().spawn("Human", CellPos{30, 30, 0});
    sim->things().registry().emplace<Colonist>(dead, Colonist{});
    const Entity shirt = sim->apparel().make(sim->defs().idOf("Things", "Apparel_TShirt"), sim->defs().idOf("Things", "Cloth"), -1, CellPos{30, 30, 0});
    const Entity vest = sim->apparel().make(sim->defs().idOf("Things", "Apparel_FlakVest"), DefId{}, -1, CellPos{30, 30, 0});
    std::string why;
    GEAR_REQUIRE(sim->apparel().putOn(dead, shirt, why));
    GEAR_REQUIRE(sim->apparel().putOn(dead, vest, why));
    sim->submit(DamagePawnCommand{dead, "Cut", 200.0f, 0});
    sim->step();
    sim->step();
    GEAR_REQUIRE(sim->health().incapacitated(dead));
    CHECK(sim->things().registry().all_of<Tainted>(shirt));
    // Armour gives a tenth of what made it (the flak vest's recipe: 60 steel), other clothes a fifth (40 cloth).
    std::vector<std::pair<DefId, int>> fromShirt = sim->apparel().salvage(shirt);
    GEAR_REQUIRE(fromShirt.size() == 1);
    CHECK(fromShirt[0].first == sim->defs().idOf("Things", "Cloth"));
    CHECK(fromShirt[0].second == 8);
    const int clothBefore = gearCountOf(*sim, "Cloth");
    const int steelBefore = gearCountOf(*sim, "Steel");
    GEAR_REQUIRE(sim->apparel().strip(dead));
    CHECK_FALSE(sim->things().exists(shirt));
    CHECK_FALSE(sim->things().exists(vest));
    CHECK(gearCountOf(*sim, "Cloth") == clothBefore + 8);
    CHECK(gearCountOf(*sim, "Steel") == steelBefore + 6);

    // A tainted piece lying about can't go on anyone.
    const Entity colonist = gearColonist(*sim, 40, 40, 5);
    const Entity worn = sim->apparel().make(sim->defs().idOf("Things", "Apparel_Pants"), sim->defs().idOf("Things", "Cloth"), -1, CellPos{40, 40, 0});
    sim->things().registry().emplace<Tainted>(worn);
    CHECK_FALSE(sim->apparel().wearableBy(colonist, worn));
    CHECK_FALSE(sim->apparel().putOn(colonist, worn, why));
}

TEST_CASE("Gear choice: clothes stripped off a living enemy stay theirs until they join or die") {
    auto sim = gearTestSim();
    const Entity raider = sim->things().spawn("Human", CellPos{30, 30, 0});
    sim->things().registry().emplace<Colonist>(raider, Colonist{});
    sim->things().registry().emplace<Faction>(raider, Faction{7});
    const Entity shirt = sim->apparel().make(sim->defs().idOf("Things", "Apparel_TShirt"), sim->defs().idOf("Things", "Cloth"), -1, CellPos{30, 30, 0});
    std::string why;
    GEAR_REQUIRE(sim->apparel().putOn(raider, shirt, why));
    GEAR_REQUIRE(sim->apparel().strip(raider));
    CHECK_FALSE(sim->things().registry().all_of<Tainted>(shirt));
    const ApparelOwner* owner = sim->things().registry().try_get<ApparelOwner>(shirt);
    GEAR_REQUIRE(owner != nullptr);
    CHECK(owner->pawn == raider);
    const Entity colonist = gearColonist(*sim, 32, 30, 5);
    CHECK_FALSE(sim->apparel().wearableBy(colonist, shirt));
    CHECK(sim->apparel().wearableBy(raider, shirt));
    // Joined the colony: anyone's.
    sim->things().registry().remove<Faction>(raider);
    CHECK(sim->apparel().wearableBy(colonist, shirt));
    GEAR_REQUIRE(sim->apparel().putOn(colonist, shirt, why));
    CHECK_FALSE(sim->things().registry().all_of<ApparelOwner>(shirt));
}

TEST_CASE("Gear choice: a nudist starts on the nudist outfit; clothes come from stockpiles, better quality wins") {
    {
        auto nudists = gearTestSim();
        const Entity nudist = gearColonist(*nudists, 20, 20, 5, 3, "Nudist");
        CHECK(nudists->apparel().outfitOf(nudist) == gearOutfitId(*nudists, "Nudist, dressed for fights"));
    }
    auto sim = gearTestSim();
    const Entity plain = gearColonist(*sim, 22, 20, 5);
    CHECK(sim->apparel().outfitOf(plain) == gearOutfitId(*sim, "Anything"));

    const DefId cloth = sim->defs().idOf("Things", "Cloth");
    const DefId pantsDef = sim->defs().idOf("Things", "Apparel_Pants");
    const Entity worn = sim->apparel().make(pantsDef, cloth, 2, CellPos{22, 20, 0});
    std::string why;
    GEAR_REQUIRE(sim->apparel().putOn(plain, worn, why));
    // Fine pants outside a stockpile are left; in one, they are worn.
    const Entity outside = sim->apparel().make(pantsDef, cloth, 5, CellPos{26, 20, 0});
    gearRun(*sim, 1300);
    CHECK(sim->things().spawned(outside));
    sim->submit(CreateStockpileCommand{CellRect{26, 20, 1, 1, 0}});
    bool changed = false;
    for (int i = 0; i < 3000 && !changed; ++i) {
        sim->step();
        const std::vector<Entity>& on = sim->apparel().worn(plain);
        changed = std::find(on.begin(), on.end(), outside) != on.end();
    }
    CHECK(changed);
}

TEST_CASE("Gear choice: choices save, load and replay") {
    auto sim = gearTestSim();
    const Entity pawn = gearColonist(*sim, 20, 20, 9);
    const Entity raider = sim->things().spawn("Human", CellPos{30, 30, 0});
    sim->things().registry().emplace<Colonist>(raider, Colonist{});
    sim->things().registry().emplace<Faction>(raider, Faction{7});
    const Entity shirt = sim->apparel().make(sim->defs().idOf("Things", "Apparel_TShirt"), sim->defs().idOf("Things", "Cloth"), -1, CellPos{30, 30, 0});
    std::string why;
    GEAR_REQUIRE(sim->apparel().putOn(raider, shirt, why));
    sim->apparel().strip(raider);
    GearChoiceCommand c;
    c.pawn = pawn;
    c.action = GearChoiceAction::LockWeapon;
    c.slot = WeaponSlot::Melee;
    sim->submit(c);
    c.action = GearChoiceAction::SelfTend;
    c.value = 0;
    sim->submit(c);
    c.action = GearChoiceAction::WeaponKinds;
    c.value = 5;
    sim->submit(c);
    GearChoiceCommand up;
    up.action = GearChoiceAction::OutfitUpgrades;
    up.value = gearOutfitId(*sim, "Worker");
    up.flags = 2;
    sim->submit(up);
    gearRun(*sim, 30);
    const GearChoice* choice = sim->things().registry().try_get<GearChoice>(pawn);
    GEAR_REQUIRE(choice != nullptr);
    CHECK(choice->locked(WeaponSlot::Melee));
    CHECK_FALSE(choice->selfTend);
    CHECK(choice->weaponKinds == 5u);
    const OutfitPolicy* worker = sim->apparel().outfit(up.value);
    GEAR_REQUIRE(worker != nullptr);
    CHECK_FALSE(worker->upgradeQuality);
    CHECK(worker->upgradeMaterial);

    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult loaded = loadSim(bytes, gearTestDefs());
    GEAR_REQUIRE(loaded.error.empty());
    GEAR_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    CHECK(saveSim(*loaded.sim) == bytes);
    const GearChoice* copied = loaded.sim->things().registry().try_get<GearChoice>(pawn);
    GEAR_REQUIRE(copied != nullptr);
    CHECK(copied->weaponKinds == 5u);
    CHECK(loaded.sim->things().registry().all_of<ApparelOwner>(shirt));
    CHECK_FALSE(loaded.sim->apparel().outfit(up.value)->upgradeQuality);

    const Replay recorded = recordReplay(*sim);
    Replay parsed;
    GEAR_REQUIRE(readReplay(writeReplay(recorded), parsed, why));
    CHECK(parsed.commands.size() == recorded.commands.size());
    Command command;
    CHECK(commandFromName("GearChoice", command));
    CHECK(std::string(commandName(command)) == "GearChoice");
}
