// Coolers and vents as wall fittings (sneed 2026-12-15, docs/design/wall-fittings.md): a split cooler plans its outdoor unit
// on the tile behind the wall and needs it to cool; a fitting beaten to 0 hit points stays as a hole in the wall that a
// builder repairs. Also god mode ripening sown crops in 5 seconds.
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Power.h"
#include "ColonySim/Research.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define FIT_REQUIRE(...)                                   \
    do {                                                   \
        const bool fitOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                \
        CHECK(fitOk);                                      \
        if (!fitOk) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> fitDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

bool fitFailed(const Sim& sim) {
    for (const Event& e : sim.events())
        if (e.type == EventType::CommandFailed) MESSAGE(e.message);
    return std::any_of(sim.events().begin(), sim.events().end(), [](const Event& e) { return e.type == EventType::CommandFailed; });
}

DefId fitDefOf(const Sim& sim, Entity e) { return sim.things().registry().get<Thing>(e).def; }

}  // namespace

TEST_CASE("A cooler's plan brings its outdoor unit on the tile behind the wall, and cancelling takes both") {
    const auto defs = fitDefs();
    Sim sim(SimSettings{11, 48, 0, 0, true}, defs);
    std::string researchError;
    FIT_REQUIRE(sim.research().unlock("AirConditioning", researchError));
    const DefId compressor = defs->idOf("Things", "CoolerCompressor");
    FIT_REQUIRE(compressor.valid());
    // Facing north: cold side (the room) at y + 1, the outdoor unit at y - 1.
    CHECK(companionCellOf(CellPos{20, 20, 0}, Rot4::North) == CellPos{20, 19, 0});
    CHECK(companionCellOf(CellPos{20, 20, 0}, Rot4::West) == CellPos{21, 20, 0});
    sim.submit(PlaceBlueprintCommand{"Cooler", "", CellPos{20, 20, 0}, Rot4::North});
    sim.step();
    CHECK_FALSE(fitFailed(sim));
    const Entity cooler = sim.construction().siteAt(CellPos{20, 20, 0});
    const Entity unit = sim.construction().siteAt(CellPos{20, 19, 0});
    FIT_REQUIRE(cooler != kNoEntity);
    FIT_REQUIRE(unit != kNoEntity);
    CHECK(fitDefOf(sim, unit) == compressor);
    CHECK(sim.construction().companionOf(cooler) == unit);
    std::string error;
    CHECK(sim.construction().cancel(cooler, error));
    CHECK(sim.construction().siteAt(CellPos{20, 19, 0}) == kNoEntity);

    // Something on the tile behind: no cooler there.
    FIT_REQUIRE(sim.things().spawn("Wall", CellPos{30, 19, 0}) != kNoEntity);
    CHECK_FALSE(sim.construction().whyNotBlueprint(defs->idOf("Things", "Cooler"), DefId{}, CellPos{30, 20, 0}, Rot4::North).empty());
    sim.submit(PlaceBlueprintCommand{"Cooler", "", CellPos{30, 20, 0}, Rot4::North});
    sim.step();
    CHECK(fitFailed(sim));
    CHECK(sim.construction().siteAt(CellPos{30, 20, 0}) == kNoEntity);
}

TEST_CASE("A cooler or vent beaten to 0 hit points stays as a hole in the wall until repaired; a wall does not") {
    const auto defs = fitDefs();
    Sim sim(SimSettings{12, 48, 0, 0, true}, defs);
    entt::registry& reg = sim.things().registry();
    const Entity cooler = sim.things().spawn("Cooler", CellPos{20, 20, 0}, 1, Rot4::North);
    const Entity vent = sim.things().spawn("Vent", CellPos{22, 20, 0}, 1, Rot4::North);
    const Entity wall = sim.things().spawn("Wall", CellPos{24, 20, 0});
    FIT_REQUIRE(cooler != kNoEntity);
    FIT_REQUIRE(vent != kNoEntity);
    FIT_REQUIRE(wall != kNoEntity);
    CHECK_FALSE(sim.things().holed(cooler));
    for (const Entity fitting : {cooler, vent}) {
        CHECK_FALSE(sim.combat().damageBuilding(fitting, 100000));  // not destroyed
        FIT_REQUIRE(reg.valid(fitting));
        CHECK(reg.get<HitPoints>(fitting).current == 0);
        CHECK(sim.things().holed(fitting));
        // Still a wall cell: no walking through, and the roof is still held.
        CHECK(sim.map().passage(cellOf(reg.get<Position>(fitting))) == Passage::Blocked);
        CHECK(sim.map().buildingAt(cellOf(reg.get<Position>(fitting))) == fitting);
        CHECK_FALSE(sim.combat().damageBuilding(fitting, 10));  // more damage leaves the hole as it is
        CHECK(reg.get<HitPoints>(fitting).current == 0);
    }
    CHECK_FALSE(sim.power().running(cooler));
    // A builder's repair (hit points back) closes the hole.
    reg.get<HitPoints>(cooler).current = reg.get<HitPoints>(cooler).max;
    CHECK_FALSE(sim.things().holed(cooler));
    // An ordinary wall is destroyed.
    CHECK(sim.combat().damageBuilding(wall, 100000));
    CHECK_FALSE(reg.valid(wall));
}

TEST_CASE("In god mode sown crops ripen in 5 seconds") {
    const auto defs = fitDefs();
    Sim sim(SimSettings{13, 48, 0, 0, true}, defs);
    const DefId potato = defs->idOf("Things", "Plant_Potato");
    FIT_REQUIRE(potato.valid());
    std::string error;
    const GrowingZoneId zone = sim.farming().createZone(CellRect{10, 10, 3, 3, 0}, potato, error);
    FIT_REQUIRE(zone != kNoGrowingZone);
    const GrowingZone* z = sim.farming().find(zone);
    FIT_REQUIRE(z != nullptr);
    FIT_REQUIRE(!z->cells.empty());
    const CellPos c = z->cells.front();
    if (sim.plants().has(c)) {
        sim.plants().remove(c);
    }
    FIT_REQUIRE(sim.plants().place(c, potato, 0.0f));
    sim.step();
    CHECK(sim.plants().growth(c) < 0.05f);  // god mode is off: nothing much happens
    sim.submit(GodModeCommand{GodModeAction::On, kNoEntity, kNoEntity, {}});
    sim.step();
    for (int i = 0; i < GodModeState::kBuildSteps / 2; ++i) {
        sim.step();
    }
    CHECK(sim.plants().growth(c) > 0.4f);
    CHECK_FALSE(sim.plants().mature(c));
    for (int i = 0; i < GodModeState::kBuildSteps / 2 + 2; ++i) {
        sim.step();
    }
    CHECK(sim.plants().mature(c));
}
