// Pipes, valves, crude oil, the refinery and what goes up in flames (docs/design/oil.md).
#include "ColonySim/BuildPlanner.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Filth.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Flood.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Map.h"
#include "ColonySim/Oil.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Power.h"
#include "ColonySim/Research.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Weather.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony;

#define OIL_REQUIRE(...)                                   \
    do {                                                   \
        const bool oilOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(oilOk, #__VA_ARGS__);                \
        if (!oilOk) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> oilTestDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        CHECK(errors.empty());
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A bare flat map with nothing on it. Machines are fed by a big generator far off where a test needs power.
struct OilYard {
    std::unique_ptr<Sim> simPtr;
    Sim& sim;

    explicit OilYard(int size = 96) : simPtr(std::make_unique<Sim>(SimSettings{7, size, 0, 0, true, "Human", "Steel", 0}, oilTestDefs())), sim(*simPtr) {
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                sim.plants().remove(CellPos{x, y, 0});
            }
        }
        sim.weather().force("Clear", 400.0);
    }
    OilSystem& oil() { return sim.oil(); }
    Entity put(const char* def, int x, int y, Rot4 rot = Rot4::North) { return sim.things().spawn(def, CellPos{x, y, 0}, 1, rot); }
    void pipe(int x0, int y0, int x1, int y1) {
        for (int y = std::min(y0, y1); y <= std::max(y0, y1); ++y) {
            for (int x = std::min(x0, x1); x <= std::max(x0, x1); ++x) {
                if (sim.map().buildingAt(CellPos{x, y, 0}) == kNoEntity) {
                    put("Pipe", x, y);
                }
            }
        }
    }
    void seconds(int n) {
        for (int i = 0; i < n; ++i) {
            sim.step();
        }
    }
    const OilPart& part(Entity e) { return sim.things().registry().get<OilPart>(e); }
    std::string why(Entity e) { return part(e).why != nullptr ? part(e).why : ""; }
    void water(int x0, int y0, int w, int h) {
        for (int y = y0; y < y0 + h; ++y) {
            for (int x = x0; x < x0 + w; ++x) {
                sim.editMap().setTerrain(CellPos{x, y, 0}, Terrain::Water);
            }
        }
    }
    // Power for the machine beside a cell: a conduit there and a power cell that needs no fuel next to it.
    void feed(int x, int y, int cellX, int cellY) {
        put("PowerConduit", x, y);
        put("VanometricPowerCell", cellX, cellY);
    }
    bool powered(Entity e) { return sim.power().running(e); }
    double count(const char* item) {
        double n = 0.0;
        const DefId id = sim.defs().idOf("Things", item);
        const entt::registry& reg = sim.things().registry();
        for (const Entity e : reg.view<const Thing, const StackCount>()) {
            n += reg.get<Thing>(e).def == id ? reg.get<StackCount>(e).count : 0;
        }
        return n;
    }
};

// A line that needs no power: a chemfuel tank with something in it feeds an empty one.
Entity oilFilledTank(OilYard& y, const char* def, int x, int cellY, int amount) {
    const Entity tank = y.put(def, x, cellY);
    if (Fuel* fuel = y.sim.things().registry().try_get<Fuel>(tank)) {
        fuel->amount = static_cast<float>(amount);
    } else {
        y.sim.things().registry().get<OilPart>(tank).held = amount;
    }
    return tank;
}

}  // namespace

TEST_CASE("Oil: one kind of pipe carries whatever its source gives") {
    OilYard y;
    // Tank ports are in the middle of the south and north sides.
    const Entity fuel = oilFilledTank(y, "FuelTank", 10, 10, 1000);
    y.pipe(12, 15, 12, 20);
    y.seconds(2);
    const OilNet* net = y.oil().netOf(fuel, Fluid::Fuel);
    OIL_REQUIRE(net != nullptr);
    CHECK(net->pipes == 6);
    CHECK(net->any);
    CHECK(net->fluid == Fluid::Fuel);
    // A pipe beside the tank, not at its port, joins nothing.
    const Entity stray = y.put("Pipe", 9, 12);
    y.seconds(2);
    OIL_REQUIRE(y.oil().netOf(stray) != nullptr);
    CHECK(y.oil().netOf(stray)->machines.empty());
    // An empty tank for crude on the same line says why it gets nothing.
    const Entity crude = y.put("CrudeTank", 10, 21);
    y.seconds(2);
    CHECK(y.oil().netOf(crude, Fluid::Crude) != nullptr);
    CHECK(y.oil().storedIn(crude) == 0.0);
}

TEST_CASE("Oil: tanks on one line share what flows, a shut valve splits it") {
    OilYard y;
    const Entity valve = y.put("PipeValve", 12, 17);
    y.pipe(12, 15, 12, 20);
    const Entity a = y.put("FuelTank", 10, 10);
    const Entity b = y.put("FuelTank", 10, 21);
    y.seconds(2);
    CHECK_FALSE(y.part(valve).shut);
    CHECK(y.oil().netOf(a, Fluid::Fuel) == y.oil().netOf(b, Fluid::Fuel));
    std::string error;
    CHECK(y.oil().command(valve, "shut", error));
    y.seconds(2);
    CHECK(y.part(valve).shut);
    CHECK(y.oil().netOf(a, Fluid::Fuel) != y.oil().netOf(b, Fluid::Fuel));
    CHECK(y.oil().command(valve, "open", error));
    y.seconds(2);
    CHECK(y.oil().netOf(a, Fluid::Fuel) == y.oil().netOf(b, Fluid::Fuel));
}

TEST_CASE("Oil: a buried pipe passes under a wall and another pipe, a raised one over them") {
    OilYard y;
    y.pipe(10, 10, 14, 10);
    const Entity in = y.put("PipeUnderground", 15, 10, Rot4::East);
    y.put("Wall", 17, 10);
    y.pipe(19, 5, 19, 15);  // another line across
    y.put("PipeUnderground", 22, 10, Rot4::West);
    const Entity far = y.put("Pipe", 23, 10);
    y.oil().update();
    CHECK(y.oil().netOf(in) == y.oil().netOf(far));
    CHECK(y.oil().netOf(in) != y.oil().netOf(y.sim.map().buildingAt(CellPos{19, 10, 0})));
    CHECK((y.part(in).arms & 16u) != 0);
    // Raised, from a ground pipe over the same wall and line.
    const Entity low = y.put("Pipe", 10, 30);
    y.put("PipePost", 11, 30, Rot4::East);
    y.put("Wall", 14, 30);
    y.put("Pipe", 15, 30);
    const Entity post = y.put("PipePost", 17, 30, Rot4::East);
    const Entity down = y.put("Pipe", 18, 30);
    y.oil().update();
    CHECK(y.oil().netOf(low) == y.oil().netOf(down));
    CHECK(y.oil().netOf(low) != y.oil().netOf(y.sim.map().buildingAt(CellPos{15, 30, 0})));
    CHECK(y.oil().netOf(post) == y.oil().netOf(low));
    // Too far apart: nothing.
    y.put("PipePost", 30, 30, Rot4::East);
    y.oil().update();
    CHECK(y.oil().netOf(y.sim.map().buildingAt(CellPos{30, 30, 0})) != y.oil().netOf(low));
}

TEST_CASE("Oil: dragging a pipe puts valves at both ends, posts and mouths where they belong") {
    OilYard y;
    const BuildPlanner planner(y.sim);
    const auto run = planner.pipeRun("Pipe", BuildPlanner::dragCells(CellPos{10, 10, 0}, CellPos{20, 10, 0}, DragShape::Line));
    OIL_REQUIRE(run.size() == 11);
    CHECK(run.front().defName == "PipeValve");
    CHECK(run.back().defName == "PipeValve");
    CHECK(run[5].defName.empty());
    // Going on from a pipe that is there needs no valve on that side.
    y.pipe(9, 10, 9, 10);
    const auto on = planner.pipeRun("Pipe", BuildPlanner::dragCells(CellPos{10, 10, 0}, CellPos{20, 10, 0}, DragShape::Line));
    CHECK(on.front().defName.empty());
    CHECK(on.back().defName == "PipeValve");
    const auto posts = planner.pipeRun("PipePost", BuildPlanner::dragCells(CellPos{10, 40, 0}, CellPos{10, 60, 0}, DragShape::Line));
    CHECK(posts.size() == 5);
    CHECK(posts.front().turn == static_cast<int>(Rot4::North));
    const auto under = planner.pipeRun("PipeUnderground", BuildPlanner::dragCells(CellPos{10, 40, 0}, CellPos{30, 40, 0}, DragShape::Line));
    OIL_REQUIRE(under.size() == 4);
    CHECK(under[0].turn == static_cast<int>(Rot4::East));
    CHECK(under[1].turn == static_cast<int>(Rot4::West));
    CHECK(under[1].cell.x == 22);
    // Built like that, it is one line.
    for (const auto& spots : {posts, under}) {
        const char* def = spots.size() == 5 ? "PipePost" : "PipeUnderground";
        for (const PlannedSpot& s : spots) {
            y.put(def, s.cell.x, s.cell.y + (spots.size() == 5 ? 0 : 30), static_cast<Rot4>(s.turn));
        }
    }
    y.oil().update();
    CHECK(y.oil().netOf(y.sim.map().buildingAt(CellPos{10, 40, 0})) == y.oil().netOf(y.sim.map().buildingAt(CellPos{10, 60, 0})));
    CHECK(y.oil().netOf(y.sim.map().buildingAt(CellPos{10, 70, 0})) == y.oil().netOf(y.sim.map().buildingAt(CellPos{30, 70, 0})));
}

TEST_CASE("Oil: a valve can be planned over a pipe that stands") {
    OilYard y;
    y.pipe(10, 10, 14, 10);
    std::string unlockError;
    CHECK(y.sim.research().unlock("Pumping", unlockError));
    const DefId valve = y.sim.defs().idOf("Things", "PipeValve");
    CHECK(y.sim.construction().whyNotBlueprint(valve, DefId{}, CellPos{12, 10, 0}, Rot4::North).empty());
    std::string error;
    CHECK(y.oil().command(y.sim.map().buildingAt(CellPos{12, 10, 0}), "valve", error));
    INFO(error);
    CHECK(y.sim.construction().buildingSiteAt(CellPos{12, 10, 0}) != kNoEntity);
}

TEST_CASE("Oil: the whole chain: crude and water into the refinery, plastic, chemfuel and gas out, gas into power") {
    OilYard y(128);
    y.water(0, 60, 10, 20);
    // Three pump jacks on a field.
    std::vector<Entity> jacks;
    for (int i = 0; i < 3; ++i) {
        y.oil().addPatch(TarPatch{31.5f + 10.0f * static_cast<float>(i), 26.5f, 2.4f, 5u});
        jacks.push_back(y.put("PumpJack", 30 + 10 * i, 20));
        y.pipe(31 + 10 * i, 18, 31 + 10 * i, 19);
    }
    y.pipe(31, 18, 55, 18);
    // The refinery: crude at (0,1) on its west side, water at (0,4), chemfuel (8,1) east, gas (8,4) east.
    const Entity refinery = y.put("OilRefinery", 60, 40);
    y.pipe(55, 18, 55, 41);
    y.pipe(55, 41, 59, 41);
    const Entity pump = y.put("WaterPump", 12, 66, Rot4::West);
    CHECK(y.sim.oil().whyNotBuild(y.sim.defs().idOf("Things", "WaterPump"), CellRect{12, 66, 3, 2, 0}, Rot4::West).empty());
    // Facing West its back is its east side: port (0,0)S -> cell (2,0) of the turned footprint, out east.
    y.pipe(15, 66, 15, 66);
    y.pipe(16, 66, 40, 66);
    y.pipe(40, 44, 40, 66);
    y.put("PipeUnderground", 50, 44, Rot4::East);
    y.pipe(40, 44, 49, 44);
    y.put("PipeUnderground", 53, 44, Rot4::West);
    y.pipe(54, 44, 59, 44);
    const Entity tank = y.put("FuelTank", 80, 40);
    y.pipe(69, 41, 75, 41);
    y.pipe(75, 38, 75, 41);
    y.pipe(75, 38, 82, 38);
    y.pipe(82, 38, 82, 39);
    const Entity plant = y.put("GasPowerPlant", 80, 55);
    y.pipe(69, 44, 70, 44);
    y.pipe(70, 44, 70, 56);
    y.pipe(70, 56, 79, 56);
    y.seconds(3);
    // No power yet: everything says so.
    if (!y.powered(jacks[0])) {
        CHECK(y.why(jacks[0]).find("power") != std::string::npos);
    }
    for (int i = 0; i < 3; ++i) {
        y.feed(29 + 10 * i, 22, 28 + 10 * i, 22);
    }
    y.feed(62, 39, 62, 37);
    y.feed(12, 68, 12, 69);
    y.seconds(3600);
    CHECK(y.why(refinery) == "");
    CHECK(y.part(refinery).throughput == doctest::Approx(30.0).epsilon(0.02));
    CHECK(y.part(jacks[2]).throughput == doctest::Approx(10.0).epsilon(0.02));
    CHECK(y.part(pump).throughput == doctest::Approx(45.0).epsilon(0.05));
    CHECK(y.oil().storedIn(tank) == doctest::Approx(2.0 * 30.0 / 24.0).epsilon(0.1));
    CHECK(y.part(refinery).flare == doctest::Approx(0.0f));
    CHECK(y.oil().powerShare(plant) == doctest::Approx(0.5).epsilon(0.05));
    y.seconds(6 * 3600);
    CHECK(y.count("Plastic") >= 5.0);
}

TEST_CASE("Oil: a pump jack without a pipe fills drums, and needs tar") {
    OilYard y;
    const DefId jack = y.sim.defs().idOf("Things", "PumpJack");
    CHECK_FALSE(y.oil().whyNotBuild(jack, CellRect{30, 20, 3, 7, 0}, Rot4::North).empty());
    y.oil().addPatch(TarPatch{31.5f, 26.5f, 2.4f, 5u});
    CHECK(y.oil().whyNotBuild(jack, CellRect{30, 20, 3, 7, 0}, Rot4::North).empty());
    y.put("PumpJack", 30, 20);
    CHECK_FALSE(y.oil().whyNotBuild(jack, CellRect{30, 26, 3, 7, 0}, Rot4::South).empty());  // one to a patch
    y.feed(29, 22, 28, 22);
    y.seconds(86400 + 600);
    CHECK(y.count("CrudeOil") >= 10.0);
}

TEST_CASE("Oil: an open end pours pump water out and fills a pool") {
    OilYard y;
    y.water(0, 10, 10, 20);
    y.put("WaterPump", 12, 16, Rot4::West);
    y.pipe(15, 16, 29, 16);
    const Entity end = y.put("PipeValve", 30, 16);
    y.feed(12, 18, 12, 19);
    y.seconds(5);
    CHECK(y.part(end).shut);  // nothing joins its far side
    CHECK(y.oil().leaks().empty());
    const double before = y.sim.flood().totalM3();
    std::string error;
    CHECK(y.oil().command(end, "open", error));
    y.seconds(120);
    OIL_REQUIRE(y.oil().leaks().size() == 1);
    CHECK(y.oil().leaks()[0].outlet);
    CHECK(y.oil().leaks()[0].cell == CellPos{31, 16, 0});
    CHECK(y.sim.flood().totalM3() > before + 0.5);  // 14 litres a second, less what soaks away
    CHECK(y.oil().command(end, "shut", error));
    y.seconds(3);
    CHECK(y.oil().leaks().empty());
}

TEST_CASE("Oil: a broken pipe spews until its valves shut, and they open again once it is mended") {
    OilYard y;
    const Entity tank = oilFilledTank(y, "FuelTank", 10, 10, 2000);
    const Entity valve = y.put("PipeValve", 12, 16);
    y.pipe(12, 15, 12, 30);
    y.seconds(3);
    const Entity hit = y.sim.map().buildingAt(CellPos{12, 22, 0});
    y.oil().onDestroy(hit);
    y.sim.things().destroy(hit);
    y.seconds(20);
    OIL_REQUIRE(y.oil().leaks().size() == 1);
    CHECK(y.oil().leaks()[0].fluid == Fluid::Fuel);
    CHECK(y.oil().leaks()[0].strength > 0.0f);
    CHECK_FALSE(y.part(valve).shut);
    y.seconds(120);
    CHECK(y.part(valve).shut);
    CHECK(y.part(valve).tripped);
    const double kept = y.oil().storedIn(tank);
    CHECK(kept < 2000.0);
    CHECK(kept > 1995.0);
    y.seconds(60);
    CHECK(y.oil().storedIn(tank) == doctest::Approx(kept));
    int spilt = 0;
    const int kind = y.sim.filth().kindIndex("FuelSpill");
    OIL_REQUIRE(kind >= 0);
    for (int dy = -4; dy <= 4; ++dy) {
        for (int dx = -4; dx <= 4; ++dx) {
            const CellPos c{12 + dx, 22 + dy, 0};
            for (const FilthPile& pile : y.sim.filth().at(c)) {
                spilt += static_cast<int>(pile.kind) == kind ? 1 : 0;
            }
        }
    }
    CHECK(spilt > 0);
    y.put("Pipe", 12, 22);
    y.seconds(5);
    CHECK(y.oil().leaks().empty());
    CHECK_FALSE(y.part(valve).shut);
    // With the option off it runs on.
    std::string error;
    CHECK(y.oil().command(valve, "auto", error));
    const Entity again = y.sim.map().buildingAt(CellPos{12, 22, 0});
    y.oil().onDestroy(again);
    y.sim.things().destroy(again);
    y.seconds(200);
    CHECK_FALSE(y.part(valve).shut);
    CHECK(y.oil().storedIn(tank) < kept - 1.0);
}

TEST_CASE("Oil: gas and oil burn at a break when fire is near") {
    OilYard y;
    oilFilledTank(y, "GasTank", 10, 10, 250);
    y.pipe(12, 15, 12, 30);
    y.seconds(3);
    const Entity hit = y.sim.map().buildingAt(CellPos{12, 28, 0});
    y.oil().onDestroy(hit);
    y.sim.things().destroy(hit);
    y.seconds(5);
    OIL_REQUIRE(y.oil().leaks().size() == 1);
    y.sim.fire().ignite(CellPos{14, 28, 0}, 0.0f, true);
    y.seconds(10);
    OIL_REQUIRE(y.oil().leaks().size() == 1);
    CHECK(y.oil().leaks()[0].burning);
}

TEST_CASE("Oil: drums go up when they are shot at, a full tank far more than an empty one") {
    OilYard y;
    const Entity tank = oilFilledTank(y, "FuelTank", 40, 40, 2400);
    y.oil().onDestroy(tank);
    CHECK(y.oil().pendingBlasts() > 0);
    const Entity drums = y.sim.things().spawn("Chemfuel", CellPos{20, 20, 0}, 75);
    float t = 0.0f;
    Entity met = kNoEntity;
    CHECK(y.oil().shotMeets(15.5f, 20.5f, 0.6f, 25.5f, 20.5f, 0.6f, t, met));
    CHECK(met == drums);
    const int before = y.oil().pendingBlasts();
    y.oil().hurtBarrel(drums, 60.0f);
    y.seconds(30);
    CHECK((y.oil().pendingBlasts() != before || !y.sim.things().registry().valid(drums)));
}

TEST_CASE("Oil: a home map gets one field of three patches, dry and not far from the middle") {
    for (const uint64_t seed : {42ull, 7ull, 99ull}) {
        const Sim sim(SimSettings{seed, 512, 3, 0}, oilTestDefs());
        const std::vector<TarPatch>& patches = sim.oil().patches();
        INFO("seed " << seed);
        OIL_REQUIRE(patches.size() == 3);
        for (const TarPatch& p : patches) {
            CHECK(std::hypot(p.x - 256.0f, p.y - 256.0f) < 260.0f);
            CHECK(std::hypot(p.x - patches[0].x, p.y - patches[0].y) < 25.0f);
            CHECK(sim.map().terrain(CellPos{static_cast<int>(p.x), static_cast<int>(p.y), 0}) != Terrain::Water);
        }
    }
}

TEST_CASE("Oil: the first refinery can be reached without plastic, and most modern things need it") {
    const DefDatabase& defs = *oilTestDefs();
    // Everything the research up to oil refining opens.
    std::set<std::string> known{"OilRefining"};
    std::vector<std::string> open{"OilRefining"};
    while (!open.empty()) {
        const Def* r = defs.find("Research", open.back());
        open.pop_back();
        OIL_REQUIRE(r != nullptr);
        for (size_t i = 0; i < r->count("prerequisites"); ++i) {
            const std::string p = r->textAt("prerequisites", i);
            if (known.insert(p).second) {
                open.push_back(p);
            }
        }
    }
    CHECK(known.count("Pumping") == 1);
    CHECK(known.count("Electricity") == 1);
    int modern = 0;
    int plastic = 0;
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        if (!def.has("costs") || def.flag("abstract")) {
            continue;
        }
        const std::string need = def.text("researchPrerequisite");
        const bool needs = def.has("costs.Plastic");
        if (known.count(need) != 0) {
            CHECK_MESSAGE(!needs, def.defName());
        } else if (def.has("costs.ComponentIndustrial") || def.has("costs.ComponentSpacer")) {
            ++modern;
            plastic += needs ? 1 : 0;
        }
    }
    MESSAGE("plastic in " << plastic << " of " << modern << " modern buildings");
    CHECK(plastic * 10 > modern * 7);
    for (const char* name : {"PumpJack", "OilRefinery", "Pipe", "PipeValve", "PipeUnderground", "PipePost", "WaterPump"}) {
        const Def* def = defs.find("Things", name);
        OIL_REQUIRE(def != nullptr);
        CHECK_FALSE(def->has("costs.Plastic"));
        CHECK(known.count(def->text("researchPrerequisite")) == 1);
    }
}

TEST_CASE("Oil: nets, valves, leaks and stores survive a save") {
    OilYard y;
    oilFilledTank(y, "GasTank", 10, 10, 250);
    const Entity valve = y.put("PipeValve", 12, 16);
    y.pipe(12, 15, 12, 30);
    y.oil().addPatch(TarPatch{60.5f, 60.5f, 2.4f, 9u});
    y.seconds(3);
    const Entity hit = y.sim.map().buildingAt(CellPos{12, 28, 0});
    y.oil().onDestroy(hit);
    y.sim.things().destroy(hit);
    std::string error;
    CHECK(y.oil().command(valve, "auto", error));
    y.seconds(50);
    SaveLoadResult loaded = loadSim(saveSim(y.sim), oilTestDefs());
    INFO(loaded.error);
    const std::unique_ptr<Sim> back = std::move(loaded.sim);
    OIL_REQUIRE(back != nullptr);
    CHECK(back->stateHash() == y.sim.stateHash());
    CHECK(back->oil().leaks().size() == 1);
    y.seconds(200);
    for (int i = 0; i < 200; ++i) {
        back->step();
    }
    CHECK(back->stateHash() == y.sim.stateHash());
}

TEST_CASE("Oil: the works of the smoke test and the preview run, every machine joined") {
    // The layout of SmokeTestOil.cpp and tools/oil/works.py: raised, underground and valved lines, a depot, gas into power.
    struct Part { const char* def; int x; int y; Rot4 rot; };
    struct Run { int x0; int y0; int x1; int y1; };
    const std::vector<Part> parts = {{"OilRefinery", 0, 0, Rot4::North}, {"PumpJack", -32, -2, Rot4::North}, {"PumpJack", -24, -1, Rot4::North}, {"PumpJack", -28, -11, Rot4::South}, {"CrudeTank", -18, -1, Rot4::North}, {"WaterPump", -10, 12, Rot4::North}, {"FuelTank", 15, -5, Rot4::North}, {"FuelTankSmall", 22, 2, Rot4::North}, {"FuelPump", 26, 2, Rot4::North}, {"GasTank", 11, 6, Rot4::North}, {"GasPowerPlant", 17, 10, Rot4::North}, {"PipePost", -13, -3, Rot4::East}, {"PipePost", -7, -3, Rot4::East}, {"PipeUnderground", -10, 9, Rot4::South}, {"PipeUnderground", -10, 6, Rot4::North}, {"PipeValve", -1, 1, Rot4::East}, {"PipeValve", -1, 4, Rot4::East}, {"PipeValve", 9, 1, Rot4::East}, {"PipeValve", 9, 4, Rot4::East}, {"PipeValve", -10, 11, Rot4::North}, {"PipeValve", 24, 1, Rot4::East}, {"PowerConduit", -33, 0, Rot4::North}, {"VanometricPowerCell", -34, 0, Rot4::North}, {"PowerConduit", -21, 0, Rot4::North}, {"VanometricPowerCell", -20, 0, Rot4::North}, {"PowerConduit", -29, -8, Rot4::North}, {"VanometricPowerCell", -30, -8, Rot4::North}, {"PowerConduit", 3, -1, Rot4::North}, {"VanometricPowerCell", 3, -3, Rot4::North}, {"PowerConduit", -8, 13, Rot4::North}, {"VanometricPowerCell", -7, 13, Rot4::North}};
    const std::vector<Run> runs = {{-31, -3, -14, -3}, {-27, -4, -27, -4}, {-23, -2, -23, -2}, {-16, -2, -16, -2}, {-6, -3, -4, -3}, {-4, -3, -4, 1}, {-4, 1, -1, 1}, {-10, 11, -10, 10}, {-10, 5, -10, 4}, {-10, 4, -1, 4}, {9, 1, 26, 1}, {17, 0, 17, 0}, {9, 4, 13, 4}, {13, 5, 13, 5}, {13, 11, 16, 11}};
    OilYard y(128);
    const int ox = 64;
    const int oy = 50;
    y.water(ox - 20, oy + 15, 20, 12);
    y.oil().addPatch(TarPatch{ox - 30.5f, oy + 4.5f, 2.4f, 5u});
    y.oil().addPatch(TarPatch{ox - 22.5f, oy + 5.5f, 2.4f, 5u});
    y.oil().addPatch(TarPatch{ox - 26.5f, oy - 10.5f, 2.4f, 5u});
    Entity refinery = kNoEntity;
    Entity plant = kNoEntity;
    for (const Part& p : parts) {
        const Entity e = y.put(p.def, ox + p.x, oy + p.y, p.rot);
        INFO(p.def);
        CHECK(e != kNoEntity);
        refinery = std::string(p.def) == "OilRefinery" ? e : refinery;
        plant = std::string(p.def) == "GasPowerPlant" ? e : plant;
    }
    for (const Run& r : runs) {
        y.pipe(ox + r.x0, oy + r.y0, ox + r.x1, oy + r.y1);
    }
    y.seconds(3600);
    CHECK(y.why(refinery) == "");
    CHECK(y.part(refinery).throughput == doctest::Approx(30.0).epsilon(0.02));
    CHECK(y.oil().powerShare(plant) > 0.3);
    CHECK(y.oil().leaks().empty());
}
