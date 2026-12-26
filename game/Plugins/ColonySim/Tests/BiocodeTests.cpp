#include "ColonySim/Animals.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

// These tests check docs/design/biocode.md.

#define BIOC_REQUIRE(...)      \
    do {                       \
        CHECK(__VA_ARGS__);    \
        if (!(__VA_ARGS__)) {  \
            return;            \
        }                      \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> biocDefs() {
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

std::unique_ptr<Sim> biocSim(uint64_t seed = 21) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 96;
    settings.flatMap = true;
    settings.checkpointEvery = 50;
    return std::make_unique<Sim>(settings, biocDefs());
}

Entity biocPawn(Sim& sim, float x, float y) {
    const Entity pawn = sim.things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    Position& pos = sim.things().registry().get<Position>(pawn);
    pos.x = x;
    pos.y = y;
    return pawn;
}

Entity biocItem(Sim& sim, const char* def) {
    return sim.things().make(sim.defs().idOf("Things", def));
}

}  // namespace

TEST_CASE("Biocode: a locked gun answers only to the first person who takes it in hand") {
    auto sim = biocSim();
    entt::registry& reg = sim->things().registry();
    const Entity owner = biocPawn(*sim, 30.5f, 30.5f);
    const Entity thief = biocPawn(*sim, 32.5f, 30.5f);
    const Entity gun = biocItem(*sim, "Gun_ConcordCarbine");
    BIOC_REQUIRE(gun != kNoEntity);
    CHECK(!reg.all_of<Biocode>(gun));
    CHECK(sim->combat().biocodeAllows(thief, gun));  // nobody's yet

    std::string why;
    BIOC_REQUIRE(sim->combat().equip(owner, gun, &why));
    BIOC_REQUIRE(reg.all_of<Biocode>(gun));
    CHECK(reg.get<Biocode>(gun).owner == owner);

    // Put down, it is still the owner's: someone else can neither hold it nor sling it.
    BIOC_REQUIRE(sim->combat().unequip(owner, gun));
    CHECK(!sim->combat().equip(thief, gun, &why));
    CHECK(why.find("locked") != std::string::npos);
    CHECK(!sim->combat().carryWeapon(thief, gun, &why));
    CHECK(sim->things().spawned(gun));  // and the try changed nothing
    CHECK(sim->combat().carryWeapon(owner, gun, &why));
}

TEST_CASE("Biocode: an ordinary gun never locks") {
    auto sim = biocSim();
    const Entity one = biocPawn(*sim, 30.5f, 30.5f);
    const Entity two = biocPawn(*sim, 32.5f, 30.5f);
    const Entity gun = biocItem(*sim, "Gun_ChargeRifle");
    BIOC_REQUIRE(sim->combat().equip(one, gun));
    CHECK(!sim->things().registry().all_of<Biocode>(gun));
    BIOC_REQUIRE(sim->combat().unequip(one, gun));
    CHECK(sim->combat().equip(two, gun));
}

TEST_CASE("Biocode: slinging a gun on the back locks it too") {
    auto sim = biocSim();
    const Entity pawn = biocPawn(*sim, 30.5f, 30.5f);
    const Entity gun = biocItem(*sim, "Gun_ConcordRotaryCannon");
    BIOC_REQUIRE(sim->combat().carryWeapon(pawn, gun));
    BIOC_REQUIRE(sim->things().registry().all_of<Biocode>(gun));
    CHECK(sim->things().registry().get<Biocode>(gun).owner == pawn);
}

TEST_CASE("Biocode: the lock survives a save, also when the owner is gone") {
    auto sim = biocSim();
    const Entity owner = biocPawn(*sim, 30.5f, 30.5f);
    const Entity other = biocPawn(*sim, 32.5f, 30.5f);
    const Entity gun = biocItem(*sim, "Gun_ConcordCarbine");
    BIOC_REQUIRE(sim->combat().equip(owner, gun));
    sim->step();

    SaveLoadResult held = loadSim(saveSim(*sim), biocDefs());
    BIOC_REQUIRE(held.sim != nullptr);
    CHECK(held.sim->stateHash() == sim->stateHash());
    BIOC_REQUIRE(held.sim->things().registry().all_of<Biocode>(gun));
    CHECK(held.sim->things().registry().get<Biocode>(gun).owner == owner);

    BIOC_REQUIRE(sim->combat().unequip(owner, gun));
    sim->things().destroy(owner);
    CHECK(!sim->combat().equip(other, gun));
    SaveLoadResult loaded = loadSim(saveSim(*sim), biocDefs());
    BIOC_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    CHECK(!loaded.sim->combat().equip(other, gun));
}

// What the game's smoke test `suits` (SmokeTestSuits.cpp) asks of the sim, so that it can't fail there for a reason found here.
TEST_CASE("Concord: a stranger can be dressed in every suit, handed its weapon, drafted, walked through a door and undressed") {
    struct Kit {
        const char* armour;
        const char* helmet;
        const char* weapon;
    };
    const Kit kits[] = {
        {"Apparel_ConcordGuardArmor", "Apparel_ConcordGuardHelmet", "Gun_ConcordCarbine"},
        {"Apparel_ConcordTrooperArmor", "Apparel_ConcordTrooperHelmet", "Gun_ConcordCarbine"},
        {"Apparel_ConcordGunnerArmor", "Apparel_ConcordGunnerHelmet", "Gun_ConcordMachineGun"},
        {"Apparel_ConcordBreakerArmor", "Apparel_ConcordBreakerHelmet", "Gun_ConcordPlasmaGun"},
        {"Apparel_ConcordAssaultArmor", "Apparel_ConcordAssaultHelmet", "Gun_ConcordShotgun"},
        {"Apparel_ConcordCataphractArmor", "Apparel_ConcordCataphractHelmet", "Gun_ConcordRotaryCannon"},
    };
    auto sim = biocSim(42);
    for (int y = 40; y <= 75; ++y) {
        for (int x = 40; x <= 60; ++x) {
            sim->plants().remove(CellPos{x, y, 0});
        }
    }
    int y = 45;
    Entity last = kNoEntity;
    Entity lastArmour = kNoEntity;
    std::string error;
    for (const Kit& kit : kits) {
        CAPTURE(kit.armour);
        sim->submit(SpawnThingCommand{"Human", CellPos{48, y, 0}});
        sim->step();
        Entity pawn = kNoEntity;
        for (const Entity e : sim->things().registry().view<const Mover, const Position>()) {
            const Position& at = sim->things().registry().get<Position>(e);
            if (static_cast<int>(at.x) == 48 && static_cast<int>(at.y) == y && !sim->things().registry().all_of<Animal>(e)) {
                pawn = e;
            }
        }
        BIOC_REQUIRE(pawn != kNoEntity);
        const Entity armour = sim->things().spawn(kit.armour, CellPos{44, y, 0});
        const Entity helmet = sim->things().spawn(kit.helmet, CellPos{43, y, 0});
        const Entity weapon = sim->things().spawn(kit.weapon, CellPos{45, y, 0});
        CHECK(sim->apparel().putOn(pawn, armour, error));
        CHECK(sim->apparel().putOn(pawn, helmet, error));
        CHECK(sim->combat().equip(pawn, weapon, &error));
        CAPTURE(error);
        sim->submit(DraftCommand{pawn, true});
        last = pawn;
        lastArmour = armour;
        y += 3;
    }
    const int lastY = y - 3;
    for (int wall = lastY - 3; wall <= lastY + 3; ++wall) {
        sim->submit(SpawnThingCommand{wall == lastY ? "Door" : "Wall", CellPos{53, wall, 0}, 1, Rot4::East});
    }
    sim->step();
    sim->submit(MoveOrderCommand{last, CellPos{57, lastY, 0}});
    float furthest = 0.0f;
    for (int i = 0; i < 300; ++i) {  // ten seconds of the smoke test
        sim->step();
        const Position& at = sim->things().registry().get<Position>(last);
        furthest = std::max(furthest, at.x);
        if (static_cast<int>(at.x) == 53) {
            CHECK(static_cast<int>(at.y) == lastY);  // through the door, not round the wall
        }
    }
    CHECK(furthest > 55.0f);
    CHECK(sim->apparel().takeOff(last, lastArmour, error));
}
