// Star ports (sneed 2026-12-15, docs/design/star-port.md): pad slabs joined into landing pads, the fabrication bench
// that builds and mends flying machines on its pad, and the pre-made star port blueprint that comes with the
// "Flying machines" research.

#include "ColonySim/Aircraft.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Blueprints.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/StarPorts.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

#define STAR_REQUIRE(...)                                  \
    do {                                                   \
        const bool starOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(starOk, #__VA_ARGS__);               \
        if (!starOk) {                                     \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> starDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> starSim() { return std::make_unique<Sim>(SimSettings{11, 96, 0, 0, true}, starDefs()); }

// A 4 x 4 m pad of four slabs with its corner at (40, 40), and the bench beside it (kNoEntity if any failed).
Entity starBuildPad(Sim& sim) {
    for (int x = 40; x <= 42; x += 2) {
        for (int y = 40; y <= 42; y += 2) {
            if (sim.things().spawn("SP_Pad_Plain_A", CellPos{x, y, 0}) == kNoEntity) {
                return kNoEntity;
            }
        }
    }
    return sim.things().spawn("SP_P_FabBench", CellPos{48, 41, 0});
}

const Recipe* starRecipe(Sim& sim, const char* name) { return sim.jobs().bills().recipe(sim.defs().idOf("Recipes", name)); }

// The bench's bill done at once by god mode.
void starMake(Sim& sim, Entity bench, const char* recipe) {
    GodModeCommand on;
    on.action = GodModeAction::On;
    sim.submit(on);
    GodModeCommand make;
    make.action = GodModeAction::Make;
    make.building = bench;
    make.recipe = recipe;
    sim.submit(make);
    sim.step();
}

std::string starReadFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

}  // namespace

TEST_CASE("Star ports: slabs side by side make one pad, and the bench works for it") {
    auto sim = starSim();
    const Entity bench = starBuildPad(*sim);
    STAR_REQUIRE(bench != kNoEntity);
    const Recipe* make = starRecipe(*sim, "MakeDroneSkyrider");
    STAR_REQUIRE(make != nullptr);
    StarPad pad;
    STAR_REQUIRE(sim->starPorts().padOf(bench, pad));
    CHECK(pad.cells == 16);
    CHECK(pad.maxX - pad.minX + 1 == 4);
    CHECK(pad.maxY - pad.minY + 1 == 4);
    CHECK(pad.contains(pad.x, pad.y));
    StarPad free;
    CHECK(sim->starPorts().freePadNear(0.0f, 0.0f, 0.0f, free));
    CHECK(sim->starPorts().freePadNear(pad.x, pad.y, 5.0f, free));
    CHECK_FALSE(sim->starPorts().freePadNear(5.0f, 5.0f, 5.0f, free));  // too far

    // A bench with no pad in reach works nothing of the port's.
    const Entity lonely = sim->things().spawn("SP_P_FabBench", CellPos{90, 90, 0});
    STAR_REQUIRE(lonely != kNoEntity);
    std::string why;
    CHECK_FALSE(sim->starPorts().canWork(lonely, *make, &why));
    CHECK_FALSE(why.empty());
}

TEST_CASE("Star ports: a made machine stands on the pad, the pad is then busy, and mending heals it") {
    auto sim = starSim();
    const Entity bench = starBuildPad(*sim);
    STAR_REQUIRE(bench != kNoEntity);
    StarPortSystem& port = sim->starPorts();
    const Recipe* makeP = starRecipe(*sim, "MakeDroneSkyrider");
    const Recipe* mendP = starRecipe(*sim, "RepairAircraft");
    STAR_REQUIRE(makeP != nullptr && mendP != nullptr);
    const Recipe& make = *makeP;
    const Recipe& mend = *mendP;
    CHECK(port.canWork(bench, make));
    CHECK_FALSE(port.canWork(bench, mend));  // nothing to mend yet
    CHECK(sim->jobs().bills().gateOpen(bench, make));

    starMake(*sim, bench, "MakeDroneSkyrider");
    CHECK(port.made() == 1);
    STAR_REQUIRE(sim->aircraft().all().size() == 1);
    const Aircraft machine = sim->aircraft().all().back();
    StarPad pad;
    STAR_REQUIRE(port.padOf(bench, pad));
    CHECK(pad.contains(machine.x, machine.y));
    CHECK(machine.phase == AircraftPhase::Parked);
    CHECK(port.onPad(pad) != nullptr);
    CHECK_FALSE(port.canWork(bench, make));  // the pad is taken
    StarPad free;
    CHECK_FALSE(port.freePadNear(pad.x, pad.y, 0.0f, free));

    CHECK_FALSE(port.canWork(bench, mend));  // not damaged
    sim->aircraft().damage(machine.id, 10.0f, kNoEntity);
    const float hurt = sim->aircraft().find(machine.id)->hp;
    CHECK(port.canWork(bench, mend));
    starMake(*sim, bench, "RepairAircraft");
    CHECK(port.mended() == 1);
    CHECK(sim->aircraft().find(machine.id)->hp > hurt);

}

TEST_CASE("Star ports: the pre-made blueprint reads, comes with its research and only names real defs") {
    SavedBlueprint bp;
    std::string error;
    const bool read = blueprintFromJson(starReadFile(std::string(COLONY_DATA_DIR) + "/blueprints/StarPort.json"), bp, error);
    CHECK_MESSAGE(read, error);
    STAR_REQUIRE(read);
    CHECK(bp.research == "FlyingMachines");
    CHECK(bp.sizeX == 25);
    CHECK(bp.sizeY == 18);
    const DefDatabase& defs = *starDefs();
    CHECK(defs.idOf("Research", bp.research).valid());
    int benches = 0;
    int pads = 0;
    for (const BlueprintPart& part : bp.parts) {
        const DefId id = defs.idOf(part.floor ? "Terrain" : "Things", part.def);
        CHECK_MESSAGE(id.valid(), part.def);
        CHECK(part.x >= 0);
        CHECK(part.y >= 0);
        CHECK(part.x + part.sizeX <= bp.sizeX);
        CHECK(part.y + part.sizeY <= bp.sizeY);
        if (part.def == "SP_P_FabBench") {
            ++benches;
        }
        if (!part.floor && id.valid() && defs.get(id).flag("building.landingPad")) {
            ++pads;
        }
    }
    CHECK(benches == 1);
    CHECK(pads == 64);  // 16 x 16 m of 2 x 2 m slabs

    // The research survives a write and read back.
    SavedBlueprint again;
    STAR_REQUIRE(blueprintFromJson(blueprintToJson(bp), again, error));
    CHECK(again.research == "FlyingMachines");
    CHECK(again.parts.size() == bp.parts.size());
}
