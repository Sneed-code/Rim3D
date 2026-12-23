#include "ColonySim/Apparel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include "TestPlants.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define MB15_REQUIRE(...)                                   \
    do {                                                    \
        const bool mb15Ok = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                 \
        CHECK(mb15Ok);                                      \
        if (!mb15Ok) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

// Models batch 15 (sneed 2026-12-01): 20 Codex things and the Neon biosculpter pod, each a new def with its own model;
// face pieces worn beside hats and helmets; the remnant reaper's pounce; ship chunks at the Crash Landed landing.
namespace {

std::shared_ptr<const DefDatabase> mb15Defs() {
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

std::unique_ptr<Sim> mb15Sim(uint64_t seed) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 96;
    settings.flatMap = true;
    return withoutPlants(std::make_unique<Sim>(settings, mb15Defs()));
}

}  // namespace

TEST_CASE("models batch 15: every new def names its own model") {
    const DefDatabase& db = *mb15Defs();
    const auto model = [](const std::string& m) { return "/Game/Rim3D/Generated/Buildings/" + m + "/SM_" + m + ".SM_" + m; };
    for (const char* name : {"Apparel_Cyberscope", "Apparel_Gunlink", "Apparel_VisageMask", "Apparel_AirwireHeadset", "Apparel_Crown",
                             "Apparel_GasMask", "Apparel_HatTop", "Apparel_WarMask", "Apparel_Blindfold", "Apparel_TribalHeaddress",
                             "AIPersonaCore", "TechprofSubpersonaCore", "Neurotrainer", "MechSerumHealer", "MechSerumResurrector",
                             "Wastepack", "Sarcophagus", "GibbetCage", "ShipChunk", "NeuralSupercharger", "BiosculpterPod"}) {
        const Def* d = db.find("Things", name);
        CHECK_MESSAGE(d != nullptr, name);
        if (d == nullptr) {
            continue;
        }
        CHECK_MESSAGE(d->text("visual.mesh") == model(name), name);
        if (d->has("apparel")) {
            CHECK_MESSAGE(d->text("visual.headProp.mesh") == model(name), name);  // worn on the head as a rigid piece
        }
    }
    CHECK(db.find("Things", "Mech_Scyther")->has("pounce"));
    CHECK(db.find("Things", "Mech_Pikeman")->text("label") == "remnant dragoon");
}

TEST_CASE("models batch 15: goggles and masks go on beside a hat and a helmet, not beside each other") {
    auto sim = mb15Sim(3);
    const Entity pawn = sim->things().spawn("Human", CellPos{20, 20, 0});
    MB15_REQUIRE(pawn != kNoEntity);
    (void)sim->things().registry().get_or_emplace<Colonist>(pawn);
    const auto make = [&](const char* def, const char* stuff = nullptr) {
        const DefId id = sim->defs().idOf("Things", def);
        return stuff != nullptr ? sim->apparel().make(id, sim->defs().idOf("Things", stuff), -1, CellPos{21, 20, 0})
                                : sim->things().spawn(id, CellPos{21, 21, 0});
    };
    const auto wearing = [&](Entity piece) {
        const std::vector<Entity>& worn = sim->apparel().worn(pawn);
        return std::find(worn.begin(), worn.end(), piece) != worn.end();
    };
    const Entity helmet = make("Apparel_FlakHelmet", "Steel");
    const Entity goggles = make("Apparel_Cyberscope");
    const Entity mask = make("Apparel_GasMask");
    MB15_REQUIRE(helmet != kNoEntity);
    MB15_REQUIRE(goggles != kNoEntity);
    MB15_REQUIRE(mask != kNoEntity);
    std::string error;
    CHECK(sim->apparel().putOn(pawn, helmet, error));
    CHECK(sim->apparel().putOn(pawn, goggles, error));
    CHECK(wearing(helmet));
    CHECK(wearing(goggles));
    CHECK(sim->apparel().putOn(pawn, mask, error));  // both over the eyes: the mask takes the goggles' place
    CHECK(wearing(helmet));
    CHECK(wearing(mask));
    CHECK_FALSE(wearing(goggles));
    // A top hat is clothing and the helmet armour (a hat may sit under a helmet), the mask neither: all three stay.
    const Entity hat = make("Apparel_HatTop", "Cloth");
    MB15_REQUIRE(hat != kNoEntity);
    CHECK(sim->apparel().putOn(pawn, hat, error));
    CHECK(wearing(hat));
    CHECK(wearing(mask));
}

TEST_CASE("models batch 15: the remnant reaper pounces on its prey and strikes as it lands") {
    auto sim = mb15Sim(7);
    entt::registry& reg = sim->things().registry();
    const Entity prey = sim->things().spawn("Human", CellPos{40, 40, 0});
    const Entity reaper = sim->things().spawn("Mech_Scyther", CellPos{52, 40, 0});
    MB15_REQUIRE(prey != kNoEntity);
    MB15_REQUIRE(reaper != kNoEntity);
    (void)reg.get_or_emplace<Colonist>(prey);
    std::string error;
    MB15_REQUIRE(sim->fighters().setFaction(reaper, 2, error));
    sim->fighters().enlist(reaper, "test: a reaper hunting").advances = true;  // as a raid sends it in
    const float runPerStep = static_cast<float>(sim->defs().get(reg.get<Thing>(reaper).def).number("stats.moveSpeed"));
    float fastest = 0.0f;
    bool sawPounce = false;
    bool savedMidAir = false;
    for (int i = 0; i < 600 && !sim->health().incapacitated(prey); ++i) {
        // The prey stands still (stunned), so the reaper runs it down and springs from a few metres off.
        reg.emplace_or_replace<Stunned>(prey, Stunned{5});
        const Position before = reg.get<Position>(reaper);
        sim->step();
        const Position& after = reg.get<Position>(reaper);
        fastest = std::max(fastest, std::hypot(after.x - before.x, after.y - before.y));
        if (sim->fighters().pouncing(reaper)) {
            sawPounce = true;
            if (!savedMidAir) {
                savedMidAir = true;
                SaveLoadResult loaded = loadSim(saveSim(*sim), mb15Defs());
                MB15_REQUIRE(loaded.sim != nullptr);
                CHECK(loaded.sim->stateHash() == sim->stateHash());
                CHECK(loaded.sim->fighters().pouncing(reaper));
                sim->stepMany(20);
                loaded.sim->stepMany(20);
                CHECK(loaded.sim->stateHash() == sim->stateHash());
            }
        }
    }
    CHECK(sawPounce);
    CHECK(fastest > 2.0f * runPerStep);  // the spring is far faster than its run
    HealthReport report;
    MB15_REQUIRE(sim->healthReport(prey, report));
    CHECK((sim->health().incapacitated(prey) || !report.injuries.empty()));  // the blades cut it down
}

TEST_CASE("models batch 15: two ship chunks lie near the Crash Landed landing") {
    SimSettings settings;
    settings.seed = 42;
    settings.mapSize = 128;
    settings.checkpointEvery = 0;
    settings.scenario = "CrashLanded";
    Sim sim(settings, mb15Defs());
    CHECK(sim.setupErrors().empty());
    const DefId chunk = sim.defs().idOf("Things", "ShipChunk");
    int chunks = 0;
    for (const auto [e, thing] : sim.things().registry().view<const Thing>().each()) {
        (void)e;
        chunks += thing.def == chunk ? 1 : 0;
    }
    CHECK(chunks == 2);
}
