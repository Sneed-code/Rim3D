// Building and work tools (sneed 2026-11-30): doors face their walls, diagonal walls, windows on planned walls, floors on
// the Structure tab, and the Mineaxe / melee weapon / bare hands for felling and mining (docs/design/work-tools.md).
#include "ColonySim/BuildPlanner.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Events.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Windows.h"
#include "ColonySim/WorkTools.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define TOOLS_REQUIRE(...)                                   \
    do {                                                     \
        const bool toolsOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                  \
        CHECK(toolsOk);                                      \
        if (!toolsOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> toolsDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

Sim toolsSim() { return Sim(SimSettings{5, 48, 0, 0, true}, toolsDefs()); }

Entity toolsSpawn(Sim& sim, const std::string& def, CellPos cell, int count = 1) {
    sim.submit(SpawnThingCommand{def, cell, count});
    sim.step();
    for (const Event& e : sim.events()) {
        if (e.type == EventType::ThingSpawned && e.cell == cell && sim.defs().get(e.def).defName() == def) {
            return e.thing;
        }
    }
    return kNoEntity;
}

bool toolsRun(Sim& sim, Command command, std::string* error = nullptr) {
    const uint64_t id = sim.submit(std::move(command));
    sim.step();
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed && e.command == id) {
            if (error != nullptr) {
                *error = e.message;
            }
            return false;
        }
    }
    return true;
}

Entity toolsPlace(Sim& sim, const std::string& def, const std::string& stuff, CellPos cell, Rot4 rot = Rot4::North) {
    toolsRun(sim, PlaceBlueprintCommand{def, stuff, cell, rot});
    return sim.construction().siteAt(cell);
}

Rot4 toolsRotOf(const Sim& sim, Entity site) {
    return sim.things().registry().get<ConstructionSite>(site).rotation;
}

template <typename F>
int toolsRunUntil(Sim& sim, int limit, F done) {
    for (int i = 0; i < limit; ++i) {
        if (done()) {
            return i;
        }
        sim.step();
    }
    return done() ? limit : -1;
}

}  // namespace

TEST_CASE("Doors face their wall whatever way the player turned them") {
    Sim sim = toolsSim();
    // Walls planned north and south of the cell: the door turns to run north-south (East), though placed facing North.
    toolsPlace(sim, "Wall", "Steel", CellPos{10, 11, 0});
    toolsPlace(sim, "Wall", "Steel", CellPos{10, 9, 0});
    const Entity door = toolsPlace(sim, "Door", "Steel", CellPos{10, 10, 0}, Rot4::North);
    TOOLS_REQUIRE(door != kNoEntity);
    CHECK(toolsRotOf(sim, door) == Rot4::East);
    // Walls east and west: turned North, though placed facing West.
    toolsPlace(sim, "Wall", "Steel", CellPos{19, 20, 0});
    toolsPlace(sim, "Wall", "Steel", CellPos{21, 20, 0});
    const Entity other = toolsPlace(sim, "Door", "Steel", CellPos{20, 20, 0}, Rot4::West);
    TOOLS_REQUIRE(other != kNoEntity);
    CHECK(toolsRotOf(sim, other) == Rot4::North);
    // No walls about: the player's way stands.
    const Entity lone = toolsPlace(sim, "Door", "Steel", CellPos{30, 30, 0}, Rot4::South);
    TOOLS_REQUIRE(lone != kNoEntity);
    CHECK(toolsRotOf(sim, lone) == Rot4::South);
    CHECK(sim.construction().doorFacing(sim.defs().idOf("Things", "Wall"), CellPos{10, 10, 0}, Rot4::West) == Rot4::West);
}

TEST_CASE("Diagonal walls: the drag plans a 45 degree line of walls") {
    const std::vector<CellPos> up = BuildPlanner::dragCells(CellPos{5, 5, 0}, CellPos{9, 8, 0}, DragShape::Diagonal);
    TOOLS_REQUIRE(up.size() == 5);
    for (int i = 0; i < 5; ++i) {
        CHECK(up[static_cast<size_t>(i)].x == 5 + i);
        CHECK(up[static_cast<size_t>(i)].y == 5 + i);
    }
    const std::vector<CellPos> down = BuildPlanner::dragCells(CellPos{5, 5, 0}, CellPos{2, 8, 0}, DragShape::Diagonal);
    TOOLS_REQUIRE(down.size() == 4);
    CHECK(down.back().x == 2);
    CHECK(down.back().y == 8);
    DragShape shape = DragShape::Single;
    CHECK(dragShapeFromName("Diagonal", shape));
    CHECK(shape == DragShape::Diagonal);

    // Planned and built, the walls corner to corner close a room: nobody slips between them diagonally.
    Sim sim = toolsSim();
    const BuildPreview preview = BuildPlanner(sim).preview("Wall", "Steel", CellPos{10, 10, 0}, CellPos{14, 14, 0}, Rot4::North, DragShape::Diagonal);
    CHECK(preview.plannable == 5);
    for (const Command& command : BuildPlanner::commands(preview, "Wall", "Steel", Rot4::North)) {
        sim.submit(command);
    }
    sim.step();
    for (int i = 0; i < 5; ++i) {
        CHECK(sim.construction().siteAt(CellPos{10 + i, 10 + i, 0}) != kNoEntity);
    }
}

TEST_CASE("Windows can be marked on a planned wall and are cut as it is finished") {
    Sim sim = toolsSim();
    toolsSpawn(sim, "Human", CellPos{10, 10, 0});
    toolsSpawn(sim, "Steel", CellPos{8, 8, 0}, 10);
    const CellPos at{14, 10, 0};
    TOOLS_REQUIRE(toolsPlace(sim, "Wall", "Steel", at) != kNoEntity);
    // Nothing built yet: the old rule says no, the mark says yes.
    CHECK_FALSE(sim.windows().whyNotAdd(at).empty());
    CHECK(sim.windows().whyNotMark(at, sim.construction()).empty());
    CHECK(BuildPlanner(sim).preview("WindowTool", "", at, at, Rot4::North, DragShape::Line).plannable == 1);
    std::string error;
    CHECK(toolsRun(sim, PlaceBlueprintCommand{"WindowTool", "", at, Rot4::North}, &error));
    CHECK(sim.designations().at(at) == DesignationKind::AddWindow);
    // Bare ground still can't take one.
    CHECK_FALSE(toolsRun(sim, PlaceBlueprintCommand{"WindowTool", "", CellPos{20, 20, 0}, Rot4::North}));
    // The wall goes up with its window in it; the mark is gone and the hourly tidy-up kept it meanwhile.
    TOOLS_REQUIRE(toolsRunUntil(sim, 20000, [&] { return sim.windows().at(at) != nullptr; }) >= 0);
    CHECK(sim.windows().wallAt(at) != kNoEntity);
    CHECK(sim.designations().at(at) == DesignationKind::None);
}

TEST_CASE("Floors are on the Structure tab too") {
    Sim sim = toolsSim();
    bool structure = false;
    bool floors = false;
    for (const BuildMenuCategory& category : BuildPlanner(sim).menu()) {
        for (const BuildMenuEntry& entry : category.entries) {
            if (entry.defName == "WoodFloor") {
                structure = structure || category.name == "Structure";
                floors = floors || category.name == "Floors";
                CHECK(entry.floor);
            }
        }
    }
    CHECK(structure);
    CHECK(floors);
}

TEST_CASE("Work tools: hands, a melee weapon and a Mineaxe set the felling and mining speed") {
    Sim sim = toolsSim();
    const WorkToolRules& rules = sim.jobs().workToolRules();
    TOOLS_REQUIRE(rules.loaded);
    CHECK(rules.mineaxeFactor == doctest::Approx(5.0));
    const Entity pawn = toolsSpawn(sim, "Human", CellPos{10, 10, 0});
    TOOLS_REQUIRE(pawn != kNoEntity);
    // Bare hands: half the speed.
    WorkToolChoice tool = sim.jobs().workTool(pawn);
    CHECK(tool.kind == WorkToolKind::Hands);
    CHECK(tool.factor == doctest::Approx(rules.handsFactor));
    // A knife (spawned made of nothing: the default material, steel's 1): the baseline.
    const Entity knife = toolsSpawn(sim, "Melee_Knife", CellPos{10, 11, 0}, 1);
    TOOLS_REQUIRE(knife != kNoEntity);
    TOOLS_REQUIRE(toolsRun(sim, EquipCommand{pawn, knife}));
    tool = sim.jobs().workTool(pawn);
    CHECK(tool.kind == WorkToolKind::Melee);
    CHECK(tool.item == knife);
    CHECK(tool.factor == doctest::Approx(rules.meleeFactor * rules.defaultMaterial));
    CHECK(rules.materialFactor("Steel") == doctest::Approx(rules.defaultMaterial));
    // A steel Mineaxe in the bag: five times the knife (400% faster than a weapon of the same material).
    const Entity steelAxe = toolsSpawn(sim, "Mineaxe_Steel", CellPos{11, 10, 0});
    TOOLS_REQUIRE(steelAxe != kNoEntity);
    TOOLS_REQUIRE(toolsRun(sim, InventoryCommand{pawn, "Take", steelAxe, 0}));
    tool = sim.jobs().workTool(pawn);
    CHECK(tool.kind == WorkToolKind::Mineaxe);
    CHECK(tool.item == steelAxe);
    CHECK(tool.factor == doctest::Approx(rules.mineaxeFactor * rules.materialFactor("Steel")));
    // The stone one is slower than steel; with both the faster is used.
    const Entity stoneAxe = toolsSpawn(sim, "Mineaxe_Stone", CellPos{9, 10, 0});
    TOOLS_REQUIRE(toolsRun(sim, InventoryCommand{pawn, "Take", stoneAxe, 0}));
    CHECK(sim.jobs().workTool(pawn).item == steelAxe);
    CHECK(rules.materialFactor("Stone") < rules.materialFactor("Steel"));
    // A Mineaxe is no weapon: it can't be taken into the hands to fight.
    CHECK_FALSE(sim.defs().get(sim.defs().idOf("Things", "Mineaxe_Steel")).has("equipmentType"));
}

TEST_CASE("Work tools: a colonist with no Mineaxe fetches the best one lying about into its bag") {
    Sim sim = toolsSim();
    const Entity pawn = toolsSpawn(sim, "Human", CellPos{10, 10, 0});
    TOOLS_REQUIRE(pawn != kNoEntity);
    sim.things().registry().emplace_or_replace<Colonist>(pawn, Colonist{});
    toolsSpawn(sim, "Mineaxe_Stone", CellPos{14, 10, 0});
    const Entity steelAxe = toolsSpawn(sim, "Mineaxe_Steel", CellPos{18, 12, 0});
    TOOLS_REQUIRE(steelAxe != kNoEntity);
    TOOLS_REQUIRE(toolsRunUntil(sim, 6000, [&] { return sim.jobs().workTool(pawn).kind == WorkToolKind::Mineaxe; }) >= 0);
    CHECK(sim.jobs().workTool(pawn).item == steelAxe);
    const Gear& gear = sim.things().registry().get<Gear>(pawn);
    CHECK(std::find(gear.inventory.begin(), gear.inventory.end(), steelAxe) != gear.inventory.end());
    // It stays out of the hands: the bag holds it and the pawn holds no weapon.
    CHECK(gear.weapon != steelAxe);
    // One is enough: it leaves the stone one lying.
    for (int i = 0; i < 600; ++i) {
        sim.step();
    }
    CHECK(gear.inventory.size() == 1);
}

TEST_CASE("Work tools: a tree falls faster to a Mineaxe than to a knife, and to a knife than to fists") {
    const auto fellSteps = [](const std::string& tool) {
        Sim sim = toolsSim();
        const Entity pawn = toolsSpawn(sim, "Human", CellPos{10, 10, 0});
        if (!tool.empty()) {
            const Entity item = toolsSpawn(sim, tool, CellPos{10, 11, 0}, 1);
            if (sim.defs().get(sim.defs().idOf("Things", tool)).has("equipmentType")) {
                toolsRun(sim, EquipCommand{pawn, item});
            } else {
                toolsRun(sim, InventoryCommand{pawn, "Take", item, 0});
            }
        }
        const CellPos tree{13, 10, 0};
        sim.plants().remove(tree);  // the flat map may have grass there
        if (!sim.plants().place(tree, sim.defs().idOf("Things", "Plant_TreePoplar"), 1.0f)) {
            return -2;
        }
        sim.submit(DesignateCommand{CellRect{tree.x, tree.y, 1, 1, 0}, DesignationKind::CutPlant});
        sim.step();
        return toolsRunUntil(sim, 60000, [&] { return !sim.plants().has(tree); });
    };
    const int knife = fellSteps("Melee_Knife");
    const int axe = fellSteps("Mineaxe_Steel");
    const int hands = fellSteps("");
    MESSAGE("felling steps: hands " << hands << ", steel knife " << knife << ", steel mineaxe " << axe);
    TOOLS_REQUIRE(knife > 0);
    TOOLS_REQUIRE(axe > 0);
    CHECK(axe < knife);
    CHECK(knife < hands);
}

TEST_CASE("Toolkit: the right tool for the job, 50% faster, and its hatchet fells trees without a Mineaxe") {
    Sim sim = toolsSim();
    const WorkToolRules& rules = sim.jobs().workToolRules();
    TOOLS_REQUIRE(rules.loaded);
    CHECK(rules.toolkitFactor == doctest::Approx(1.5));
    CHECK(rules.toolkitForJob("BuildFrame") == ToolkitTool::Hammer);
    CHECK(rules.toolkitForJob("SowCrop") == ToolkitTool::SowingBag);
    CHECK(rules.toolkitSowSecond == ToolkitTool::WateringCan);
    CHECK(rules.toolkitForBench("FueledSmithy") == ToolkitTool::Blowtorch);
    CHECK(rules.toolkitForBench("ResearchBench") == ToolkitTool::None);
    for (int i = 1; i < kToolkitToolCount; ++i) {
        const ToolkitTool tool = static_cast<ToolkitTool>(i);
        CHECK(toolkitToolFromName(toolkitToolName(tool)) == tool);
        // Every tool has something to draw.
        const std::string parts = std::string("toolkitTools.") + toolkitToolName(tool) + ".visual.parts";
        CHECK(sim.defs().find("Rules", "WorkTools")->count(parts.c_str()) > 0);
    }
    const Entity pawn = toolsSpawn(sim, "Human", CellPos{10, 10, 0});
    TOOLS_REQUIRE(pawn != kNoEntity);
    CHECK(sim.jobs().toolkitTool(pawn) == ToolkitTool::None);
    const Entity kit = toolsSpawn(sim, "Toolkit", CellPos{10, 11, 0});
    TOOLS_REQUIRE(kit != kNoEntity);
    CHECK(isToolkit(sim.defs(), sim.things().registry().get<Thing>(kit).def));
    TOOLS_REQUIRE(toolsRun(sim, InventoryCommand{pawn, "Take", kit, 0}));
    CHECK(carriedToolkit(sim.things(), sim.defs(), pawn) == kit);
    // Idle: no tool out, no speed-up.
    CHECK(sim.jobs().toolkitTool(pawn) == ToolkitTool::None);
    CHECK(sim.jobs().toolkitFactor(pawn) == doctest::Approx(1.0));
    // Trees and rock: the hatchet and hammer beat bare hands, at a steel weapon's pace x 1.5.
    WorkToolChoice tool = sim.jobs().workTool(pawn);
    CHECK(tool.kind == WorkToolKind::Toolkit);
    CHECK(tool.factor == doctest::Approx(rules.meleeFactor * rules.materialFactor("Steel") * rules.toolkitFactor));
    // A Mineaxe still wins.
    const Entity axe = toolsSpawn(sim, "Mineaxe_Steel", CellPos{11, 10, 0});
    TOOLS_REQUIRE(toolsRun(sim, InventoryCommand{pawn, "Take", axe, 0}));
    CHECK(sim.jobs().workTool(pawn).kind == WorkToolKind::Mineaxe);
}

TEST_CASE("Toolkit: a colonist builds a wall faster with a toolkit, the hammer out while it works") {
    const auto buildSteps = [](bool withKit, bool& sawHammer) {
        Sim sim = toolsSim();
        const Entity pawn = toolsSpawn(sim, "Human", CellPos{10, 10, 0});
        sim.things().registry().emplace_or_replace<Colonist>(pawn, Colonist{});
        if (withKit) {
            const Entity kit = toolsSpawn(sim, "Toolkit", CellPos{10, 11, 0});
            toolsRun(sim, InventoryCommand{pawn, "Take", kit, 0});
        }
        toolsSpawn(sim, "WoodLog", CellPos{12, 12, 0}, 75);
        const Entity site = toolsPlace(sim, "Wall", "WoodLog", CellPos{14, 10, 0});
        if (site == kNoEntity) {
            return -2;
        }
        sawHammer = false;
        return toolsRunUntil(sim, 40000, [&] {
            if (sim.jobs().toolkitTool(pawn) == ToolkitTool::Hammer) {
                sawHammer = true;
            }
            return sim.construction().siteAt(CellPos{14, 10, 0}) == kNoEntity;
        });
    };
    bool hammerWith = false;
    bool hammerWithout = false;
    const int with = buildSteps(true, hammerWith);
    const int without = buildSteps(false, hammerWithout);
    MESSAGE("wall build steps: toolkit " << with << ", none " << without);
    TOOLS_REQUIRE(with > 0);
    TOOLS_REQUIRE(without > 0);
    CHECK(with < without);
    CHECK(hammerWith);
    CHECK_FALSE(hammerWithout);
}
