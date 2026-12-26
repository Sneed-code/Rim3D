// Structure support (docs/design/structure-support.md): walls, columns and doors upstairs stand on one below or hang off
// their neighbours a limited way; past that they fall and break. Upper floor looks (floor styles), plans upstairs that
// wait for their floor (the pre-made blueprints), blueprint levels and doors that keep their outside.

#include "ColonySim/Blueprints.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Map.h"
#include "ColonySim/RoofCollapse.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/UpperFloors.h"

#include <doctest.h>

#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

#define STRUCT_REQUIRE(...)                                   \
    do {                                                      \
        const bool structOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                   \
        CHECK(structOk);                                      \
        if (!structOk) {                                      \
            return;                                           \
        }                                                     \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> structDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> structSim() {
    return std::make_unique<Sim>(SimSettings{5, 64, 0, 0, true}, structDefs());
}

std::vector<Entity> structRing(Sim& sim, int x0, int y0, int x1, int y1, int level = 0) {
    std::vector<Entity> walls;
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (x == x0 || x == x1 || y == y0 || y == y1) {
                const Entity wall = sim.things().spawn("Wall", CellPos{x, y, level});
                CHECK(wall != kNoEntity);
                walls.push_back(wall);
            }
        }
    }
    sim.rooms().update();
    return walls;
}

void structFloor(Sim& sim, int x0, int y0, int x1, int y1, int level) {
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            CHECK(sim.upperFloors().lay(CellPos{x, y, level}));
        }
    }
    sim.rooms().update();
}

int structEvents(const Sim& sim, EventType type, const char* message = nullptr) {
    int n = 0;
    for (const Event& e : sim.events()) {
        if (e.type == type && (message == nullptr || e.message == message)) {
            ++n;
        }
    }
    return n;
}

int structSubmit(Sim& sim, const std::vector<PlaceBlueprintCommand>& commands) {
    for (const PlaceBlueprintCommand& command : commands) {
        sim.submit(command);
    }
    sim.step();
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed) {
            MESSAGE(e.message);
        }
    }
    return structEvents(sim, EventType::CommandFailed);
}

}  // namespace

TEST_CASE("Structure: a wall upstairs hangs off a wall below at most structureSpanCells along its chain") {
    auto sim = structSim();
    const int limit = sim->rooms().numbers().structureSpanCells;
    STRUCT_REQUIRE(limit == 5);
    const std::vector<Entity> ground = structRing(*sim, 10, 8, 22, 16);
    structFloor(*sim, 10, 8, 22, 16, 1);
    // A row upstairs from over the west wall (10, 12) into the room: 0 there, one more each cell.
    for (int x = 10; x <= 16; ++x) {
        STRUCT_REQUIRE(sim->things().spawn("Wall", CellPos{x, 12, 1}) != kNoEntity);
    }
    // And one on its own in the middle of the floor.
    STRUCT_REQUIRE(sim->things().spawn("Wall", CellPos{17, 10, 1}) != kNoEntity);
    sim->rooms().update();
    CHECK(sim->rooms().holderSpan(CellPos{10, 12, 1}) == 0);
    CHECK(sim->rooms().holderSpan(CellPos{13, 12, 1}) == 3);
    CHECK(sim->rooms().holderSpan(CellPos{15, 12, 1}) == 5);
    CHECK(sim->rooms().holderSpan(CellPos{16, 12, 1}) == Rooms::kNoSpan);
    CHECK(sim->rooms().holderSpan(CellPos{17, 10, 1}) == Rooms::kNoSpan);
    CHECK(sim->rooms().unsupportedStructures().size() == 2);

    sim->step();
    // The two past the limit came down and broke; the rest stand.
    CHECK(sim->map().buildingAt(CellPos{16, 12, 1}) == kNoEntity);
    CHECK(sim->map().buildingAt(CellPos{17, 10, 1}) == kNoEntity);
    CHECK(sim->map().buildingAt(CellPos{15, 12, 1}) != kNoEntity);
    CHECK(structEvents(*sim, EventType::RoofCollapsed, "structure") == 2);
    CHECK(structEvents(*sim, EventType::BuildingWrecked) >= 2);
    sim->step();
    CHECK(structEvents(*sim, EventType::RoofCollapsed, "structure") == 0);

    // Its foot goes (the wall under (10, 12)): the whole row hangs off nothing and falls; the floor itself stays,
    // held by the other ground walls.
    for (const Entity wall : ground) {
        const CellPos at = cellOf(sim->things().registry().get<Position>(wall));
        if (at.x == 10 && at.y == 12) {
            sim->things().destroy(wall);
        }
    }
    sim->step();
    for (int x = 10; x <= 15; ++x) {
        CHECK(sim->map().buildingAt(CellPos{x, 12, 1}) == kNoEntity);
    }
    CHECK(sim->map().upperFloor(CellPos{13, 12, 1}));
}

TEST_CASE("Structure: a row tied at both ends spans twice as far, and a wall on a wall on a wall stands") {
    auto sim = structSim();
    structRing(*sim, 10, 8, 22, 16);
    structFloor(*sim, 10, 8, 22, 16, 1);
    // From over the west wall (x = 10) to over the east wall (x = 22) along y = 12: the middle (16) is 6 from either
    // end, one too far; 5 cells each side of it hang off their own end.
    for (int x = 10; x <= 22; ++x) {
        STRUCT_REQUIRE(sim->things().spawn("Wall", CellPos{x, 12, 1}) != kNoEntity);
    }
    sim->rooms().update();
    sim->rooms().update();
    CHECK(sim->rooms().holderSpan(CellPos{16, 12, 1}) == Rooms::kNoSpan);  // 6 from either end
    CHECK(sim->rooms().holderSpan(CellPos{15, 12, 1}) == 5);
    sim->step();
    // Only the very middle falls, and then both halves hang off their own end.
    CHECK(sim->map().buildingAt(CellPos{16, 12, 1}) == kNoEntity);
    CHECK(sim->map().buildingAt(CellPos{15, 12, 1}) != kNoEntity);
    CHECK(sim->map().buildingAt(CellPos{17, 12, 1}) != kNoEntity);

    // A second storey on a first-storey ring stands straight down (the ring's ends on y = 12 are the row's own).
    for (int y = 8; y <= 16; ++y) {
        for (int x = 10; x <= 22; ++x) {
            if ((x == 10 || x == 22 || y == 8 || y == 16) && y != 12) {
                CHECK(sim->things().spawn("Wall", CellPos{x, y, 1}) != kNoEntity);
            }
        }
    }
    structFloor(*sim, 10, 8, 22, 16, 2);
    STRUCT_REQUIRE(sim->things().spawn("Wall", CellPos{10, 10, 2}) != kNoEntity);
    sim->rooms().update();
    CHECK(sim->rooms().holderSpan(CellPos{10, 10, 2}) == 0);
    sim->step();
    CHECK(sim->map().buildingAt(CellPos{10, 10, 2}) != kNoEntity);
}

TEST_CASE("Structure: a ceiling hung off a wall that hangs out reaches less far") {
    auto sim = structSim();
    structRing(*sim, 10, 8, 22, 16);
    structFloor(*sim, 10, 8, 22, 16, 1);
    for (int x = 10; x <= 14; ++x) {
        STRUCT_REQUIRE(sim->things().spawn("Wall", CellPos{x, 12, 1}) != kNoEntity);
    }
    sim->rooms().update();
    // (14, 12, 1) hangs 4 out: a ceiling over level 1 reaches 6 - 4 = 2 from it.
    CHECK(sim->rooms().holderSpan(CellPos{14, 12, 1}) == 4);
    CHECK(sim->rooms().ceilingSupported(CellPos{16, 12, 1}));   // 2 from (14, 12)
    CHECK_FALSE(sim->rooms().ceilingSupported(CellPos{17, 12, 1}));  // each holder of the row one cell too far
}

TEST_CASE("Structure: a wall planned upstairs waits until it would be held") {
    auto sim = structSim();
    structRing(*sim, 10, 8, 22, 16);
    structFloor(*sim, 10, 8, 22, 16, 1);
    sim->step();
    CHECK(structSubmit(*sim, {PlaceBlueprintCommand{"Wall", "Steel", CellPos{17, 10, 1}, Rot4::North},
                              PlaceBlueprintCommand{"Wall", "Steel", CellPos{10, 10, 1}, Rot4::North}}) == 0);
    const Entity lone = sim->construction().siteAt(CellPos{17, 10, 1});
    const Entity footed = sim->construction().siteAt(CellPos{10, 10, 1});
    STRUCT_REQUIRE(lone != kNoEntity);
    STRUCT_REQUIRE(footed != kNoEntity);
    CHECK(sim->construction().waitingForSupport(lone));
    CHECK_FALSE(sim->construction().waitingForSupport(footed));
}

TEST_CASE("Structure: plans upstairs wait for their floor, then go down; floor looks and waiting plans are saved") {
    auto sim = structSim();
    const DefDatabase& defs = sim->defs();
    // Ground ring planned, ceilings planned over it, a wall planned upstairs over the west wall.
    std::vector<PlaceBlueprintCommand> plans;
    for (int y = 10; y <= 14; ++y) {
        for (int x = 10; x <= 14; ++x) {
            if (x == 10 || x == 14 || y == 10 || y == 14) {
                plans.push_back(PlaceBlueprintCommand{"Wall", "Steel", CellPos{x, y, 0}, Rot4::North});
            }
        }
    }
    CHECK(structSubmit(*sim, plans) == 0);
    plans.clear();
    for (int y = 10; y <= 14; ++y) {
        for (int x = 10; x <= 14; ++x) {
            plans.push_back(PlaceBlueprintCommand{"UpperFloor", "Steel", CellPos{x, y, 1}, Rot4::North});
        }
    }
    CHECK(structSubmit(*sim, plans) == 0);
    CHECK(structSubmit(*sim, {PlaceBlueprintCommand{"Wall", "Steel", CellPos{10, 12, 1}, Rot4::North}}) == 0);
    STRUCT_REQUIRE(sim->construction().deferredPlans().size() == 1);
    // Twice on one cell is refused.
    CHECK(structSubmit(*sim, {PlaceBlueprintCommand{"Wall", "Steel", CellPos{10, 12, 1}, Rot4::North}}) == 1);

    // Saved and loaded, it is still waiting.
    SaveLoadResult loaded = loadSim(saveSim(*sim), structDefs());
    STRUCT_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->construction().deferredPlans().size() == 1);

    // The floor comes (built straight away here): the plan goes down for real.
    for (const PlaceBlueprintCommand& c : plans) {
        const Entity site = sim->construction().siteAt(c.cell);
        if (site != kNoEntity) {
            sim->things().destroy(site);
        }
    }
    for (int y = 10; y <= 14; ++y) {
        for (int x = 10; x <= 14; ++x) {
            if (x == 10 || x == 14 || y == 10 || y == 14) {
                const Entity site = sim->construction().siteAt(CellPos{x, y, 0});
                if (site != kNoEntity) {
                    sim->things().destroy(site);
                }
                sim->things().spawn("Wall", CellPos{x, y, 0});
            }
        }
    }
    sim->rooms().update();
    structFloor(*sim, 10, 10, 14, 14, 1);
    sim->step();
    CHECK(sim->construction().deferredPlans().empty());
    const Entity wall = sim->construction().siteAt(CellPos{10, 12, 1});
    STRUCT_REQUIRE(wall != kNoEntity);
    CHECK(defs.get(sim->things().registry().get<Thing>(wall).def).defName() == "Wall");

    // A floor look: kept on the map and through a save.
    const DefId look = defs.idOf("Things", "UpperFloor");
    STRUCT_REQUIRE(look.valid());
    Map& map = const_cast<Map&>(sim->map());
    CHECK(map.upperFloorStyle(CellPos{11, 11, 1}) == DefId{});
    CHECK(map.setUpperFloorStyle(CellPos{11, 11, 1}, look));
    CHECK(map.upperFloorStyle(CellPos{11, 11, 1}) == look);
    CHECK(map.upperFloor(CellPos{11, 11, 1}));
    loaded = loadSim(saveSim(*sim), structDefs());
    STRUCT_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->map().upperFloorStyle(CellPos{11, 11, 1}) == look);
    CHECK(loaded.sim->map().upperFloorStyle(CellPos{12, 11, 1}) == DefId{});
}

TEST_CASE("Structure: a blueprint keeps each part's level through its file") {
    SavedBlueprint blueprint;
    blueprint.name = "Two storeys";
    blueprint.sizeX = 2;
    blueprint.sizeY = 1;
    BlueprintPart low;
    low.def = "Wall";
    low.stuff = "Steel";
    BlueprintPart high = low;
    high.x = 1;
    high.level = 2;
    blueprint.parts = {low, high};
    const std::string text = blueprintToJson(blueprint);
    SavedBlueprint read;
    std::string error;
    STRUCT_REQUIRE(blueprintFromJson(text, read, error));
    STRUCT_REQUIRE(read.parts.size() == 2);
    CHECK(read.parts[0].level == 0);
    CHECK(read.parts[1].level == 2);
    const std::vector<PlaceBlueprintCommand> commands = blueprintCommands(read, CellPos{20, 20, 1});
    STRUCT_REQUIRE(commands.size() == 2);
    CHECK(commands[0].cell.level == 1);
    CHECK(commands[1].cell.level == 3);
}

namespace {

SavedBlueprint structWorkshop() {
    SavedBlueprint out;
    std::ifstream file(std::string(COLONY_DATA_DIR) + "/blueprints/VehicleWorkshop.json");
    std::stringstream text;
    text << file.rdbuf();
    std::string error;
    CHECK_MESSAGE(blueprintFromJson(text.str(), out, error), error);
    return out;
}

}  // namespace

TEST_CASE("Structure: the pre-made vehicle workshop stands when built, and falls in part when its walls are blown") {
    auto sim = structSim();
    const SavedBlueprint workshop = structWorkshop();
    STRUCT_REQUIRE(workshop.parts.size() > 900);
    STRUCT_REQUIRE(workshop.sizeX == 20);
    const CellPos corner{20, 20, 0};
    const DefDatabase& defs = sim->defs();
    Map& map = const_cast<Map&>(sim->map());
    int placed = 0;
    for (int level = 0; level < 4; ++level) {
        // Each level's floors first (they need the walls below), then what stands on them.
        for (int pass = 0; pass < 2; ++pass) {
            for (const BlueprintPart& part : workshop.parts) {
                if (part.level != level || part.floor) {
                    continue;
                }
                const DefId def = defs.idOf("Things", part.def);
                STRUCT_REQUIRE(def.valid());
                const bool floor = defs.get(def).flag("building.upperFloor");
                if (floor != (pass == 0)) {
                    continue;
                }
                const CellPos at{corner.x + part.x, corner.y + part.y, corner.level + part.level};
                if (floor) {
                    std::string why;
                    CHECK_MESSAGE(sim->upperFloors().lay(at, &why), part.def, " at ", at.x, ",", at.y, ",", at.level, ": ", why);
                    map.setUpperFloorStyle(at, def);
                } else {
                    const Entity e = sim->things().spawn(def, at, 1, part.rot);
                    CHECK_MESSAGE(e != kNoEntity, part.def, " at ", at.x, ",", at.y, ",", at.level);
                }
                ++placed;
            }
            sim->rooms().update();
        }
    }
    CHECK(placed > 900);
    CHECK(sim->rooms().unsupportedStructures().empty());
    for (int i = 0; i < 5; ++i) {
        sim->step();
        CHECK(structEvents(*sim, EventType::RoofCollapsed) == 0);
    }
    // The roof's middle column comes down: nothing else is lost if its neighbours still reach (they don't: the roof over
    // the bay's middle falls).
    const CellPos column{corner.x + 12, corner.y + 3, 0};
    const Entity post = sim->map().buildingAt(column);
    STRUCT_REQUIRE(post != kNoEntity);
    sim->things().destroy(post);
    sim->step();
    CHECK(structEvents(*sim, EventType::RoofCollapsed) > 0);
}

TEST_CASE("Structure: the pre-made vehicle workshop pastes as plans, the upstairs ones waiting for their floors") {
    auto sim = structSim();
    const SavedBlueprint workshop = structWorkshop();
    STRUCT_REQUIRE(!workshop.parts.empty());
    for (const PlaceBlueprintCommand& command : blueprintCommands(workshop, CellPos{20, 20, 0})) {
        sim->submit(command);
    }
    sim->step();
    int failed = 0;
    for (const Event& e : sim->events()) {
        // The concrete floor needs Stonecutting researched; everything else goes down.
        if (e.type == EventType::CommandFailed && e.message.find("research") == std::string::npos) {
            if (failed < 5) {
                MESSAGE(e.message);
            }
            ++failed;
        }
    }
    CHECK(failed == 0);
    CHECK(sim->construction().deferredPlans().size() > 100);
}

TEST_CASE("Structure: a pre-made building placed again over itself snaps to it and brings back only what is missing") {
    auto sim = structSim();
    const SavedBlueprint workshop = structWorkshop();
    STRUCT_REQUIRE(!workshop.parts.empty());
    const CellPos corner{20, 20, 0};
    CHECK(blueprintSnap(*sim, workshop, corner) == corner);  // nothing there: where the player points
    for (const PlaceBlueprintCommand& command : blueprintCommands(workshop, corner)) {
        sim->submit(command);
    }
    sim->step();
    // Pointed three cells off, it finds the building, and everything planned (upstairs too) counts as there.
    CHECK(blueprintSnap(*sim, workshop, CellPos{23, 18, 0}) == corner);
    CHECK(blueprintSnap(*sim, workshop, CellPos{60, 60, 0}) == CellPos{60, 60, 0});
    int gone = 0;
    for (const BlueprintPart& part : workshop.parts) {
        const bool floorResearch = part.floor;  // concrete waits for its research
        if (!floorResearch && !blueprintPartStands(*sim, part, corner)) {
            if (gone < 5) {
                MESSAGE(part.def, " ", part.x, ",", part.y, ",", part.level);
            }
            ++gone;
        }
    }
    CHECK(gone == 0);
    // One wall piece is lost: it alone is missing, and planning it again brings it back.
    const BlueprintPart* lost = nullptr;
    for (const BlueprintPart& part : workshop.parts) {
        if (part.level == 0 && !part.floor && part.sizeX == 1 && part.sizeY == 1) {
            lost = &part;
            break;
        }
    }
    STRUCT_REQUIRE(lost != nullptr);
    std::string error;
    const CellPos at{corner.x + lost->x, corner.y + lost->y, 0};
    CHECK(sim->construction().cancel(sim->construction().buildingSiteAt(at), error));
    CHECK_FALSE(blueprintPartStands(*sim, *lost, corner));
    CHECK(blueprintSnap(*sim, workshop, CellPos{18, 21, 0}) == corner);
    sim->submit(PlaceBlueprintCommand{lost->def, lost->stuff, at, lost->rot});
    sim->step();
    CHECK(blueprintPartStands(*sim, *lost, corner));
}
