// God mode for testing (sneed 2026-12-14, docs/design/god-mode.md): every tech, every weapon in the bag, plans that build
// themselves in 5 seconds, Make instantly on bills, and off putting it all back.
#include "ColonySim/Bills.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Research.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define GOD_REQUIRE(...)                                   \
    do {                                                   \
        const bool godOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(godOk, #__VA_ARGS__);                \
        if (!godOk) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> godDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

bool godFailed(const Sim& sim) {
    return std::any_of(sim.events().begin(), sim.events().end(), [](const Event& e) { return e.type == EventType::CommandFailed; });
}

size_t godBagSize(const Sim& sim, Entity pawn) {
    const Gear* gear = sim.things().registry().try_get<Gear>(pawn);
    return gear != nullptr ? gear->inventory.size() : 0;
}

}  // namespace

TEST_CASE("God mode unlocks every tech and fills the bag with weapons; off puts both back") {
    const auto defs = godDefs();
    Sim sim(SimSettings{7, 48, 0, 0, true}, defs);
    const Entity hero = sim.things().spawn("Human", CellPos{24, 24, 0});
    GOD_REQUIRE(hero != kNoEntity);
    Colonist colonist;
    colonist.protagonist = true;
    sim.things().registry().emplace_or_replace<Colonist>(hero, std::move(colonist));
    sim.step();
    const auto projects = sim.research().projects();
    GOD_REQUIRE(!projects.empty());
    // The colony has one project done and one half done before god mode.
    std::string error;
    CHECK(sim.research().unlock(projects.front().defName, error));
    sim.research().state().progress[projects.back().defName] = 12.5;
    const std::vector<std::string> doneBefore = sim.research().state().done;
    const size_t bagBefore = godBagSize(sim, hero);
    const uint64_t hashOff = sim.stateHash();

    sim.submit(GodModeCommand{GodModeAction::On, kNoEntity, kNoEntity, {}});
    sim.step();
    CHECK_FALSE(godFailed(sim));
    CHECK(sim.godMode());
    for (const ResearchProject& project : projects) {
        CHECK(sim.research().isDone(project.defName));
    }
    // Weapons in the bag, as many as fit, none of them machine-only.
    const size_t gifts = sim.godModeState().gifts.size();
    CHECK(gifts >= 10);
    CHECK(godBagSize(sim, hero) == bagBefore + gifts);
    for (const Entity gift : sim.godModeState().gifts) {
        const DefId def = sim.things().registry().get<Thing>(gift).def;
        CHECK_FALSE(sim.defs().get(def).flag("mechOnly"));
    }
    CHECK(sim.jobs().loadMass(hero) <= sim.jobs().carryCapacity(hero) + 1e-6);
    CHECK(sim.stateHash() != hashOff);

    // It survives a save.
    const std::vector<uint8_t> bytes = saveSim(sim);
    SaveLoadResult loaded = loadSim(bytes, defs);
    GOD_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->godMode());
    CHECK(loaded.sim->godModeState().gifts.size() == gifts);
    CHECK(loaded.sim->stateHash() == sim.stateHash());

    // Off on the loaded game: the research is as it was, the weapons are gone.
    Sim& back = *loaded.sim;
    back.submit(GodModeCommand{GodModeAction::Off, kNoEntity, kNoEntity, {}});
    back.step();
    CHECK_FALSE(godFailed(back));
    CHECK_FALSE(back.godMode());
    CHECK(back.research().state().done == doneBefore);
    CHECK(back.research().state().progress.at(projects.back().defName) == doctest::Approx(12.5));
    CHECK(godBagSize(back, hero) == bagBefore);
    CHECK(back.godModeState().gifts.empty());
}

TEST_CASE("In god mode a plan builds itself in 5 seconds with no builders or materials") {
    const auto defs = godDefs();
    Sim sim(SimSettings{8, 48, 0, 0, true}, defs);
    const DefId wall = defs->idOf("Things", "Wall");
    const DefId steel = defs->idOf("Things", "Steel");
    GOD_REQUIRE(wall.valid());
    GOD_REQUIRE(steel.valid());
    sim.submit(GodModeCommand{GodModeAction::On, kNoEntity, kNoEntity, {}});
    sim.step();
    sim.submit(PlaceBlueprintCommand{"Wall", "Steel", CellPos{30, 30, 0}, Rot4::North});
    sim.step();
    CHECK_FALSE(godFailed(sim));
    const Entity site = sim.construction().siteAt(CellPos{30, 30, 0});
    GOD_REQUIRE(site != kNoEntity);
    // Half way it is a frame part built, then it stands.
    for (int i = 0; i < GodModeState::kBuildSteps / 2; ++i) {
        sim.step();
    }
    const ConstructionSite* half = sim.things().registry().try_get<ConstructionSite>(site);
    GOD_REQUIRE(half != nullptr);
    CHECK(half->stage == ConstructionStage::Frame);
    CHECK(half->workDone > 0.3f * half->workTotal);
    CHECK(half->workDone < 0.8f * half->workTotal);
    for (int i = 0; i < GodModeState::kBuildSteps / 2 + 2; ++i) {
        sim.step();
    }
    CHECK(sim.construction().siteAt(CellPos{30, 30, 0}) == kNoEntity);
    const Entity built = sim.map().buildingAt(CellPos{30, 30, 0});
    GOD_REQUIRE(built != kNoEntity);
    CHECK(sim.things().registry().get<Thing>(built).def == wall);
}

TEST_CASE("Make instantly puts one run of a bill's product beside the bench, only in god mode") {
    const auto defs = godDefs();
    Sim sim(SimSettings{9, 48, 0, 0, true}, defs);
    const Entity bench = sim.things().spawn("TailorBenchHand", CellPos{20, 20, 0});
    GOD_REQUIRE(bench != kNoEntity);
    const DefId tuque = defs->idOf("Things", "Apparel_Tuque");
    GOD_REQUIRE(tuque.valid());
    sim.submit(GodModeCommand{GodModeAction::Make, kNoEntity, bench, "Make_Apparel_Tuque"});
    sim.step();
    CHECK(godFailed(sim));  // off: refused
    CHECK(sim.jobs().bills().stockOf(tuque) == 0);

    sim.submit(GodModeCommand{GodModeAction::On, kNoEntity, kNoEntity, {}});
    sim.step();
    sim.submit(GodModeCommand{GodModeAction::Make, kNoEntity, bench, "Make_Apparel_Tuque"});
    sim.step();
    CHECK_FALSE(godFailed(sim));
    CHECK(sim.jobs().bills().stockOf(tuque) == 1);
    // A recipe the bench can't make is refused.
    sim.submit(GodModeCommand{GodModeAction::Make, kNoEntity, bench, "CookMealSimple"});
    sim.step();
    CHECK(godFailed(sim));
}

TEST_CASE("In god mode a growing zone is full of its ripe crop at once, unsown, and fills again") {
    const auto defs = godDefs();
    Sim sim(SimSettings{13, 48, 0, 0, true}, defs);
    const DefId potato = defs->idOf("Things", "Plant_Potato");
    const DefId corn = defs->idOf("Things", "Plant_Corn");
    const DefId oak = defs->idOf("Things", "Plant_TreeOak");
    GOD_REQUIRE(potato.valid() && corn.valid() && oak.valid());
    std::string error;
    const GrowingZoneId id = sim.farming().createZone(CellRect{10, 10, 8, 8, 0}, potato, error);
    GOD_REQUIRE(id != kNoGrowingZone);
    const std::vector<CellPos> cells = sim.farming().find(id)->cells;
    GOD_REQUIRE(cells.size() > 20);
    const auto ripe = [&](DefId crop) {
        return std::count_if(cells.begin(), cells.end(), [&](CellPos c) { return sim.plants().mature(c) && sim.plants().defAt(c) == crop; });
    };
    const auto all = static_cast<std::ptrdiff_t>(cells.size());
    const CellPos c = cells.front();
    sim.plants().remove(c);
    GOD_REQUIRE(sim.plants().place(c, oak, 1.0f));  // a wild tree in the way
    sim.step();
    CHECK(ripe(potato) == 0);  // god mode is off
    sim.submit(GodModeCommand{GodModeAction::On, kNoEntity, kNoEntity, {}});
    sim.step();
    CHECK(ripe(potato) == all);
    CHECK(std::any_of(sim.events().begin(), sim.events().end(), [&](const Event& e) { return e.type == EventType::PlantSown && e.cell == c; }));
    sim.step();
    CHECK(std::none_of(sim.events().begin(), sim.events().end(), [](const Event& e) { return e.type == EventType::PlantSown; }));  // nothing left to do
    // Harvested or half grown: ripe again in a step. Another crop takes its place.
    sim.plants().remove(cells[1]);
    sim.plants().setGrowth(cells[2], 0.2f);
    sim.step();
    CHECK(ripe(potato) == all);
    CHECK(sim.farming().setCrop(id, corn, error));
    sim.step();
    CHECK(ripe(corn) == all);
    // Trees keep their gaps.
    CHECK(sim.farming().setCrop(id, oak, error));
    sim.step();
    sim.step();
    CHECK(ripe(oak) > 4);
    CHECK(ripe(oak) <= 16);
    CHECK(sim.farming().setCrop(id, potato, error));
    sim.step();
    CHECK(ripe(potato) == all);
    // Off: what grew stays, a harvested cell stays empty.
    sim.submit(GodModeCommand{GodModeAction::Off, kNoEntity, kNoEntity, {}});
    sim.step();
    sim.plants().remove(cells[1]);
    sim.step();
    CHECK(ripe(potato) == all - 1);
    CHECK_FALSE(sim.plants().has(cells[1]));
}

TEST_CASE("In god mode a huge growing zone fills over a few steps, not all in one") {
    const auto defs = godDefs();
    Sim sim(SimSettings{13, 256, 0, 0, true}, defs);
    const DefId rice = defs->idOf("Things", "Plant_Rice");
    std::string error;
    const GrowingZoneId id = sim.farming().createZone(CellRect{0, 0, 256, 256, 0}, rice, error);
    GOD_REQUIRE(id != kNoGrowingZone);
    const std::vector<CellPos> cells = sim.farming().find(id)->cells;
    GOD_REQUIRE(cells.size() > 10000);
    const auto ripe = [&] {
        return static_cast<size_t>(std::count_if(cells.begin(), cells.end(), [&](CellPos c) { return sim.plants().mature(c) && sim.plants().defAt(c) == rice; }));
    };
    sim.submit(GodModeCommand{GodModeAction::On, kNoEntity, kNoEntity, {}});
    sim.step();
    CHECK(ripe() > 0);
    CHECK(ripe() <= 1000);
    for (size_t i = 0; i <= cells.size() / 1000 + 2; ++i) {
        sim.step();
    }
    CHECK(ripe() == cells.size());
}
