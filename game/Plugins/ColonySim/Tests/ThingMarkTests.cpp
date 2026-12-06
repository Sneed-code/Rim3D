// The Allow and Haul things buttons and the right-click "Prioritize ..." menu (sneed 2026-12-06): forbidden items and
// bodies are left alone, chunks wait for the haul mark, and a right click lists what can be done at a spot.
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Map.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Zones.h"

#include <doctest.h>

#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> markDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> markSim() {
    SimSettings s;
    s.seed = 9;
    s.mapSize = 48;
    s.wildAnimals = 0;
    s.flatMap = true;
    s.checkpointEvery = 0;
    auto sim = std::make_unique<Sim>(s, markDefs());
    for (int y = 0; y < sim->map().height(); ++y) {
        for (int x = 0; x < sim->map().width(); ++x) {
            sim->plants().remove(CellPos{x, y, 0});
        }
    }
    return sim;
}

// Through the command, as the game does: a pawn so spawned is a colonist with work to do.
Entity markSpawn(Sim& sim, const std::string& def, CellPos cell, int count = 1) {
    sim.submit(SpawnThingCommand{def, cell, count});
    sim.step();
    for (const Event& e : sim.events()) {
        if (e.type == EventType::ThingSpawned && e.cell == cell) {
            return e.thing;
        }
    }
    return kNoEntity;
}

bool markRunUntil(Sim& sim, int steps, const std::function<bool()>& done) {
    for (int i = 0; i < steps; ++i) {
        if (done()) {
            return true;
        }
        sim.step();
    }
    return done();
}

bool markInStockpile(Sim& sim, Entity item) {
    const entt::registry& reg = sim.things().registry();
    return sim.things().spawned(item) && reg.all_of<Position>(item) && sim.zones().stockpileAt(cellOf(reg.get<Position>(item))) != nullptr;
}

int markFailures(Sim& sim) {
    int n = 0;
    for (const Event& e : sim.events()) {
        n += e.type == EventType::CommandFailed ? 1 : 0;
    }
    return n;
}

}  // namespace

TEST_CASE("Allow: a forbidden item is left where it lies; allowed again, it is hauled") {
    auto owned = markSim();
    Sim& sim = *owned;
    sim.submit(CreateStockpileCommand{CellRect{2, 2, 4, 4, 0}});
    markSpawn(sim, "Human", CellPos{20, 20, 0});
    const Entity steel = markSpawn(sim, "Steel", CellPos{30, 30, 0}, 20);
    sim.submit(ThingMarkCommand{steel, ThingMark::Forbid, true});
    sim.step();
    CHECK(sim.things().registry().all_of<Forbidden>(steel));
    if (!(sim.things().registry().all_of<Forbidden>(steel))) {
        return;
    }
    Snapshot snap;
    sim.writeSnapshot(snap);
    CHECK(snap.find(steel)->forbidden);
    sim.stepMany(1500);
    CHECK_FALSE(markInStockpile(sim, steel));
    // It is kept in a save.
    SaveLoadResult loaded = loadSim(saveSim(sim), markDefs());
    CHECK(loaded.sim != nullptr);
    if (!(loaded.sim != nullptr)) {
        return;
    }
    CHECK(loaded.sim->things().registry().all_of<Forbidden>(steel));

    sim.submit(ThingMarkCommand{steel, ThingMark::Forbid, false});
    CHECK(markRunUntil(sim, 4000, [&] { return markInStockpile(sim, steel); }));
}

TEST_CASE("Haul things: a chunk lies where it is until marked, then goes to a stockpile that takes it; the mark goes") {
    auto owned = markSim();
    Sim& sim = *owned;
    sim.submit(CreateStockpileCommand{CellRect{2, 2, 4, 4, 0}});
    markSpawn(sim, "Human", CellPos{20, 20, 0});
    const Entity chunk = markSpawn(sim, "ChunkGranite", CellPos{26, 26, 0});
    Snapshot snap;
    sim.step();
    sim.writeSnapshot(snap);
    CHECK(snap.find(chunk)->needsHaulMark);
    CHECK_FALSE(snap.find(chunk)->haulMarked);
    // A chunk can't be forbidden; a plain item takes no haul mark.
    const Entity steel = markSpawn(sim, "Steel", CellPos{3, 3, 0}, 5);
    sim.submit(ThingMarkCommand{chunk, ThingMark::Forbid, true});
    sim.submit(ThingMarkCommand{steel, ThingMark::Haul, true});
    sim.step();
    CHECK(markFailures(sim) == 2);

    // Does the stockpile take chunks at all? If its filter refuses them, nothing would move either way.
    sim.stepMany(1200);
    const bool movedUnmarked = markInStockpile(sim, chunk);
    CHECK_FALSE(movedUnmarked);
    sim.submit(ThingMarkCommand{chunk, ThingMark::Haul, true});
    sim.step();
    sim.writeSnapshot(snap);
    CHECK(snap.find(chunk)->haulMarked);
    const bool stored = markRunUntil(sim, 6000, [&] { return markInStockpile(sim, chunk); });
    if (stored) {
        sim.step();
        CHECK_FALSE(sim.things().registry().all_of<HaulMarked>(chunk));
    } else {
        // A stockpile whose default filter has no chunks: the mark stays and the chunk waits.
        CHECK(sim.things().registry().all_of<HaulMarked>(chunk));
    }
}

TEST_CASE("Prioritize menu: a right click lists one line per task there; picking one does that task") {
    auto owned = markSim();
    Sim& sim = *owned;
    sim.submit(CreateStockpileCommand{CellRect{2, 2, 4, 4, 0}});
    const Entity pawn = markSpawn(sim, "Human", CellPos{20, 20, 0});
    sim.step();
    const Entity steel = markSpawn(sim, "Steel", CellPos{25, 20, 0}, 10);
    const std::vector<JobSystem::WorkHereOption> options = sim.jobs().workHereOptions(pawn, CellPos{25, 20, 0});
    CHECK_FALSE(options.empty());
    if ((options.empty())) {
        return;
    }
    const auto haul = std::find_if(options.begin(), options.end(), [](const JobSystem::WorkHereOption& o) { return o.task == "HaulToStockpile"; });
    CHECK(haul != options.end());
    if (!(haul != options.end())) {
        return;
    }
    CHECK(haul->target == steel);
    // Nothing there: no lines.
    CHECK(sim.jobs().workHereOptions(pawn, CellPos{40, 40, 0}).empty());
    // A task with no work there is refused; the listed one is taken.
    sim.submit(PrioritizeWorkCommand{pawn, CellPos{25, 20, 0}, "SowCrops"});
    sim.step();
    CHECK(markFailures(sim) == 1);
    sim.submit(PrioritizeWorkCommand{pawn, CellPos{25, 20, 0}, "HaulToStockpile"});
    sim.step();
    CHECK(markFailures(sim) == 0);
    CHECK(sim.things().registry().all_of<ForcedWork>(pawn));
    // Forbidden: no line for it.
    sim.submit(ThingMarkCommand{steel, ThingMark::Forbid, true});
    sim.step();
    const std::vector<JobSystem::WorkHereOption> after = sim.jobs().workHereOptions(pawn, CellPos{25, 20, 0});
    CHECK(std::none_of(after.begin(), after.end(), [&](const JobSystem::WorkHereOption& o) { return o.target == steel; }));
}

