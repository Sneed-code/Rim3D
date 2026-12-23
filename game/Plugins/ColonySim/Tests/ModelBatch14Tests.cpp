#include "ColonySim/Commands.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include "TestPlants.h"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// Models batch 14 (assets/codex_art.json): 25 RimWorld things the game lacked, each a def with its own Codex model,
// and the bits of play they bring (beds, seats, music, hoopstone, braziers, four IED traps, lavish meal, slag, agave).
namespace {

std::shared_ptr<const DefDatabase> mb14Defs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        for (const std::string& e : errors) {
            MESSAGE(e);
        }
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> mb14Sim(uint64_t seed) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 96;
    settings.flatMap = true;
    return withoutPlants(std::make_unique<Sim>(settings, mb14Defs()));
}

int mb14Count(const Sim& sim, EventType type) {
    return static_cast<int>(std::count_if(sim.events().begin(), sim.events().end(), [&](const Event& e) { return e.type == type; }));
}

}  // namespace

TEST_CASE("models batch 14: every new def names its own Codex model") {
    const DefDatabase& db = *mb14Defs();
    const auto model = [](const std::string& m) { return "/Game/Rim3D/Generated/Buildings/" + m + "/SM_" + m + ".SM_" + m; };
    for (const char* name : {"Bedroll", "DoubleBedroll", "RoyalBed", "Throne", "GrandThrone", "Table3x3", "Shelf", "ShelfSmall",
                             "Drape", "ToolCabinet", "ShipLandingBeacon", "Brazier", "DarklightBrazier", "Piano", "Harp",
                             "Harpsichord", "Drum", "Hoopstone", "TrapIEDIncendiary", "TrapIEDEMP", "TrapIEDSmoke",
                             "TrapIEDFirefoam", "MealLavish", "ChunkSlagSteel", "RawAgave"}) {
        const Def* d = db.find("Things", name);
        CHECK_MESSAGE(d != nullptr, name);
        if (d == nullptr) {
            continue;
        }
        CHECK_MESSAGE(d->text("visual.mesh") == model(name), name);
    }
}

TEST_CASE("models batch 14: beds, seats, instruments and braziers carry the wiki's numbers") {
    const DefDatabase& db = *mb14Defs();
    const Def& bedroll = *db.find("Things", "Bedroll");
    CHECK(bedroll.flag("building.bed"));
    CHECK(bedroll.number("stats.bedRestEffectiveness") == doctest::Approx(0.95));
    CHECK(bedroll.number("stats.comfort") == doctest::Approx(0.68));
    CHECK(db.find("Things", "DoubleBedroll")->integer("building.sleepingSlots") == 2);
    CHECK(db.find("Things", "RoyalBed")->number("stats.bedRestEffectiveness") == doctest::Approx(1.05));
    CHECK(db.find("Things", "GrandThrone")->flag("building.isSittable"));
    for (const char* name : {"Piano", "Harp", "Harpsichord", "Drum"}) {
        CHECK_MESSAGE(db.find("Things", name)->flag("building.isInstrument"), name);
    }
    CHECK(db.find("RecreationKinds", "Music") != nullptr);
    CHECK(db.find("RecreationActivities", "PlayInstrument")->text("buildingFlag") == "isInstrument");
    CHECK(db.find("RecreationActivities", "Hoopstone")->text("building") == "Hoopstone");
    const Def& brazier = *db.find("Things", "Brazier");
    CHECK(brazier.number("glower.radius") == doctest::Approx(7.17));
    CHECK(brazier.number("heatPusher.heatPerSecond") == doctest::Approx(3.5));
    CHECK(brazier.text("fuel.item") == "WoodLog");
    CHECK(db.find("Recipes", "CookMealLavish")->number("minSkill") == doctest::Approx(10.0));
    CHECK(db.find("Recipes", "SmeltSlag")->number("products.Steel") == doctest::Approx(15.0));
    CHECK(db.find("Things", "Plant_Agave")->text("plant.harvestedThingDef") == "RawAgave");
}

TEST_CASE("models batch 14: an incendiary IED burns the enemy that steps on it") {
    auto sim = mb14Sim(41);
    const Entity trap = sim->things().spawn("TrapIEDIncendiary", CellPos{20, 20, 0});
    const Entity raider = sim->things().spawn("Human", CellPos{25, 20, 0});
    sim->submit(SetFactionCommand{raider, 2});
    sim->step();
    CHECK(sim->defense().isTrap(sim->defs().idOf("Things", "TrapIEDIncendiary")));
    Position& pos = sim->things().registry().get<Position>(raider);
    pos.x = 20.5f;
    pos.y = 20.5f;
    sim->step();
    CHECK(mb14Count(*sim, EventType::TrapSprung) == 1);
    CHECK(mb14Count(*sim, EventType::Explosion) == 1);
    CHECK_FALSE(sim->things().registry().valid(trap));
}

TEST_CASE("models batch 14: an EMP or smoke IED goes off harmlessly and is spent (no EMP or smoke in the sim yet)") {
    for (const char* name : {"TrapIEDEMP", "TrapIEDSmoke"}) {
        auto sim = mb14Sim(43);
        const Entity trap = sim->things().spawn(name, CellPos{20, 20, 0});
        const Entity raider = sim->things().spawn("Human", CellPos{25, 20, 0});
        sim->submit(SetFactionCommand{raider, 2});
        sim->step();
        CHECK_MESSAGE(sim->defense().isTrap(sim->defs().idOf("Things", name)), name);
        Position& pos = sim->things().registry().get<Position>(raider);
        pos.x = 20.5f;
        pos.y = 20.5f;
        sim->step();
        CHECK_MESSAGE(mb14Count(*sim, EventType::TrapSprung) == 1, name);
        CHECK_MESSAGE(mb14Count(*sim, EventType::Explosion) == 0, name);
        CHECK_FALSE_MESSAGE(sim->things().registry().valid(trap), name);
        const Health& h = sim->things().registry().get<Health>(raider);
        CHECK_MESSAGE(h.injuries.empty(), name);
    }
}
