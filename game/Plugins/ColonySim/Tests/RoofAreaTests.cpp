// Roof areas (sneed 2026-12-06, docs/design/roofs.md "Roof areas"): closed rooms are marked for a roof and builders put it
// up; the no-roof area keeps cells open and builders take a built roof off. Also the steam geysers a geothermal generator
// goes on, and the vanometric power cell's late research.

#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Map.h"
#include "ColonySim/Research.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define ROOFAREA_REQUIRE(...)                                   \
    do {                                                        \
        const bool roofAreaOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(roofAreaOk, #__VA_ARGS__);                \
        if (!roofAreaOk) {                                      \
            return;                                             \
        }                                                       \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> roofAreaDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> roofAreaSim() {
    auto sim = std::make_unique<Sim>(SimSettings{7, 64, 0, 0, true}, roofAreaDefs());
    sim->step();  // past the first step: from now on builders put roofs up
    return sim;
}

void roofAreaRing(Sim& sim, int x0, int y0, int x1, int y1) {
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (x == x0 || x == x1 || y == y0 || y == y1) {
                // A door in the left wall: builders reach the roof from inside, like RimWorld (a sealed room waits).
                const bool door = x == x0 && y == y0 + 2;
                CHECK(sim.things().spawn(door ? "Door" : "Wall", CellPos{x, y, 0}) != kNoEntity);
            }
        }
    }
}

int roofAreaThin(const Sim& sim, int x0, int y0, int x1, int y1) {
    int count = 0;
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            count += sim.map().roof(CellPos{x, y, 0}) == Roof::Thin ? 1 : 0;
        }
    }
    return count;
}

bool roofAreaRefused(const Sim& sim) {
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("Roof areas: a room walled in during the game is marked, and a builder roofs it") {
    auto sim = roofAreaSim();
    roofAreaRing(*sim, 20, 20, 26, 25);
    sim->step();
    // Marked over the room and its walls, but not roofed yet.
    CHECK(sim->rooms().roofMark(CellPos{23, 22, 0}) == RoofMark::Build);
    CHECK(sim->rooms().roofMark(CellPos{20, 20, 0}) == RoofMark::Build);
    CHECK(sim->rooms().roofMark(CellPos{30, 30, 0}) == RoofMark::None);
    CHECK(roofAreaThin(*sim, 21, 21, 25, 24) == 0);
    CHECK_FALSE(sim->rooms().roofWork().empty());
    Snapshot view;
    sim->writeSnapshot(view);
    CHECK_FALSE(view.roofAreaBuild.empty());

    sim->submit(SpawnThingCommand{"Human", CellPos{10, 10, 0}, 1});
    int steps = 0;
    while (steps < 3 * 3600 && roofAreaThin(*sim, 20, 20, 26, 25) < 7 * 6) {
        sim->step();
        ++steps;
    }
    CHECK(roofAreaThin(*sim, 20, 20, 26, 25) == 7 * 6);
    CHECK(sim->rooms().roofWork().empty());
    const Room* room = sim->rooms().roomOf(CellPos{23, 22, 0});
    ROOFAREA_REQUIRE(room != nullptr);
    CHECK_FALSE(room->outdoors());
    CHECK(sim->stats().failedJobs == 0);
}

TEST_CASE("Roof areas: the no-roof area takes a built roof off and keeps the room open") {
    auto sim = std::make_unique<Sim>(SimSettings{7, 64, 0, 0, true}, roofAreaDefs());
    roofAreaRing(*sim, 20, 20, 26, 25);
    sim->rooms().update();  // before the first step: roofed at once, like a new game's buildings
    ROOFAREA_REQUIRE(roofAreaThin(*sim, 21, 21, 25, 24) == 5 * 4);
    sim->step();

    sim->submit(SetRoofAreaCommand{CellRect{22, 22, 2, 2, 0}, 2});
    sim->step();
    CHECK(sim->rooms().roofMark(CellPos{22, 22, 0}) == RoofMark::Remove);
    // Again the same: nothing changes, so it is refused.
    sim->submit(SetRoofAreaCommand{CellRect{22, 22, 2, 2, 0}, 2});
    sim->step();
    CHECK(roofAreaRefused(*sim));

    sim->submit(SpawnThingCommand{"Human", CellPos{10, 10, 0}, 1});
    int steps = 0;
    while (steps < 2 * 3600 && roofAreaThin(*sim, 22, 22, 23, 23) > 0) {
        sim->step();
        ++steps;
    }
    CHECK(roofAreaThin(*sim, 22, 22, 23, 23) == 0);
    CHECK(roofAreaThin(*sim, 21, 21, 25, 24) == 5 * 4 - 4);
    for (int i = 0; i < 600; ++i) {
        sim->step();
    }
    CHECK(roofAreaThin(*sim, 22, 22, 23, 23) == 0);  // nobody puts it back
    const Room* room = sim->rooms().roomOf(CellPos{23, 22, 0});
    ROOFAREA_REQUIRE(room != nullptr);
    CHECK(room->outdoors());

    // Marking it for a roof again: the builder closes it up.
    sim->submit(SetRoofAreaCommand{CellRect{22, 22, 2, 2, 0}, 1});
    steps = 0;
    while (steps < 2 * 3600 && roofAreaThin(*sim, 22, 22, 23, 23) < 4) {
        sim->step();
        ++steps;
    }
    CHECK(roofAreaThin(*sim, 22, 22, 23, 23) == 4);
}

TEST_CASE("Roof areas: a roof needs a holder in reach, and the marks are saved") {
    auto sim = roofAreaSim();
    // Open ground far from any wall: marked, but nothing can hold a roof there.
    sim->submit(SetRoofAreaCommand{CellRect{40, 40, 2, 2, 0}, 1});
    sim->step();
    CHECK(sim->rooms().roofMark(CellPos{40, 40, 0}) == RoofMark::Build);
    bool build = true;
    CHECK_FALSE(sim->rooms().roofWorkWanted(CellPos{40, 40, 0}, build));
    sim->submit(SetRoofAreaCommand{CellRect{44, 44, 1, 1, 0}, 2});
    sim->step();

    const SaveLoadResult loaded = loadSim(saveSim(*sim), roofAreaDefs());
    ROOFAREA_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->rooms().roofMarks() == sim->rooms().roofMarks());
    CHECK(loaded.sim->stateHash() == sim->stateHash());

    // Taking the marks off.
    sim->submit(SetRoofAreaCommand{CellRect{40, 40, 5, 5, 0}, 0});
    sim->step();
    CHECK(sim->rooms().roofMarks().empty());
}

TEST_CASE("Steam geysers: about five on a standard map, and a geothermal generator goes right over one") {
    SimSettings settings;
    settings.seed = 42;
    settings.mapSize = 512;
    Sim sim(settings, roofAreaDefs());
    const DefId geyserDef = sim.defs().idOf("Things", "SteamGeyser");
    std::vector<Entity> geysers;
    for (const auto [e, thing] : sim.things().registry().view<const Thing>().each()) {
        if (thing.def == geyserDef) {
            geysers.push_back(e);
        }
    }
    CHECK(geysers.size() >= 4);
    CHECK(geysers.size() <= 7);
    ROOFAREA_REQUIRE(!geysers.empty());
    const CellPos vent = cellOf(sim.things().registry().get<Position>(geysers.front()));
    const CellRect rect = sim.things().registry().get<Footprint>(geysers.front()).rect();
    CHECK(sim.map().geyser(CellPos{rect.minX, rect.minY, 0}));
    CHECK(sim.map().geyser(CellPos{rect.minX + 1, rect.minY + 1, 0}));
    (void)vent;

    const DefId gen = sim.defs().idOf("Things", "GeothermalGenerator");
    ROOFAREA_REQUIRE(gen.valid());
    // Off the vent: refused; right over it: planned, and the geyser makes way.
    CHECK_FALSE(sim.construction().whyNotBlueprint(gen, DefId{}, CellPos{rect.minX + 1, rect.minY, 0}, Rot4::North).empty());
    CHECK(sim.construction().whyNotBlueprint(gen, DefId{}, CellPos{rect.minX, rect.minY, 0}, Rot4::North) == "");
    std::string unlockError;
    CHECK(sim.research().unlock("GeothermalPower", unlockError));
    sim.submit(PlaceBlueprintCommand{"GeothermalGenerator", "", CellPos{rect.minX, rect.minY, 0}, Rot4::North});
    sim.step();
    CHECK(sim.construction().siteAt(CellPos{rect.minX, rect.minY, 0}) != kNoEntity);
    CHECK(sim.map().buildingAt(CellPos{rect.minX, rect.minY, 0}) == kNoEntity);
    CHECK(sim.map().geyser(CellPos{rect.minX, rect.minY, 0}));

    // The plan cancelled: the geyser comes back, also in a game saved and loaded before it did.
    sim.submit(CancelBuildCommand{sim.construction().siteAt(CellPos{rect.minX, rect.minY, 0})});
    sim.step();
    CHECK(sim.map().buildingAt(CellPos{rect.minX, rect.minY, 0}) == kNoEntity);
    const SaveLoadResult loaded = loadSim(saveSim(sim), roofAreaDefs());
    ROOFAREA_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->map().geyser(CellPos{rect.minX, rect.minY, 0}));
    loaded.sim->stepMany(62);
    const Entity later = loaded.sim->map().buildingAt(CellPos{rect.minX, rect.minY, 0});
    CHECK(later != kNoEntity);
    CHECK((later != kNoEntity && loaded.sim->things().registry().get<Thing>(later).def == geyserDef));
    for (int i = 0; i < 62; ++i) {
        sim.step();
    }
    const Entity back = sim.map().buildingAt(CellPos{rect.minX, rect.minY, 0});
    ROOFAREA_REQUIRE(back != kNoEntity);
    CHECK(sim.things().registry().get<Thing>(back).def == geyserDef);

    // A geyser put down where there is no vent has none after loading either.
    CellPos bare{8, 8, 0};
    while (bare.x < 500 && (sim.map().geyser(bare) || sim.things().spawn(geyserDef, bare) == kNoEntity)) {
        bare.x += 3;
    }
    ROOFAREA_REQUIRE(bare.x < 500);
    CHECK_FALSE(sim.map().geyser(bare));
    const std::vector<uint8_t> bytes = saveSim(sim);
    const SaveLoadResult again = loadSim(bytes, roofAreaDefs());
    ROOFAREA_REQUIRE(again.sim != nullptr);
    CHECK_FALSE(again.sim->map().geyser(bare));
    const bool sameFile = saveSim(*again.sim) == bytes;
    CHECK(sameFile);
}

TEST_CASE("Vanometric power cell: very late research, after the starship reactor") {
    auto defs = roofAreaDefs();
    const Def* cell = defs->find("Things", "VanometricPowerCell");
    ROOFAREA_REQUIRE(cell != nullptr);
    CHECK(cell->text("researchPrerequisite") == "VanometricPower");
    const Def* project = defs->find("Research", "VanometricPower");
    ROOFAREA_REQUIRE(project != nullptr);
    bool afterReactor = false;
    for (size_t i = 0; i < project->count("prerequisites"); ++i) {
        afterReactor = afterReactor || project->textAt("prerequisites", i) == "StarshipReactor";
    }
    CHECK(afterReactor);
    CHECK(project->number("baseCost", 0.0) >= 5000.0);
}
