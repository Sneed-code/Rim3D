// Saved blueprints (sneed 2026-12-05, docs/design/blueprints.md): captured from the snapshot, written to and read from
// their file format, turned, and pasted as ordinary plans.

#include "ColonySim/Blueprints.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define BLUEPRINT_REQUIRE(...)                                   \
    do {                                                         \
        const bool blueprintOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(blueprintOk, #__VA_ARGS__);                \
        if (!blueprintOk) {                                      \
            return;                                              \
        }                                                        \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> blueprintTestDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// Submits the commands, steps once, and returns how many failed (the first failure in `firstError`).
int blueprintTestSubmit(Sim& sim, const std::vector<PlaceBlueprintCommand>& commands, std::string& firstError) {
    for (const PlaceBlueprintCommand& command : commands) {
        sim.submit(command);
    }
    sim.step();
    int failed = 0;
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed) {
            if (failed == 0) {
                firstError = e.message;
            }
            ++failed;
        }
    }
    return failed;
}

// A small room planned at (10, 10): a 4 x 4 wall outline with a door in its south side, a bed and one wood floor.
void blueprintTestRoom(Sim& sim) {
    std::vector<PlaceBlueprintCommand> plans;
    for (int x = 10; x <= 13; ++x) {
        for (int y = 10; y <= 13; ++y) {
            const bool edge = x == 10 || x == 13 || y == 10 || y == 13;
            if (edge && !(x == 12 && y == 10)) {
                plans.push_back(PlaceBlueprintCommand{"Wall", "WoodLog", CellPos{x, y, 0}, Rot4::North});
            }
        }
    }
    plans.push_back(PlaceBlueprintCommand{"Door", "WoodLog", CellPos{12, 10, 0}, Rot4::North});
    plans.push_back(PlaceBlueprintCommand{"Bed", "WoodLog", CellPos{11, 11, 0}, Rot4::North});
    plans.push_back(PlaceBlueprintCommand{"WoodFloor", "", CellPos{12, 12, 0}, Rot4::North});
    std::string error;
    const int failed = blueprintTestSubmit(sim, plans, error);
    INFO(error);
    CHECK(failed == 0);
}

const BlueprintPart* blueprintTestFind(const SavedBlueprint& blueprint, const std::string& def) {
    for (const BlueprintPart& part : blueprint.parts) {
        if (part.def == def) {
            return &part;
        }
    }
    return nullptr;
}

}  // namespace

TEST_CASE("Blueprints: a planned room is captured, saved, read back, turned and pasted as plans elsewhere") {
    Sim sim(SimSettings{5, 64, 0, 0, true}, blueprintTestDefs());
    blueprintTestRoom(sim);
    Snapshot snap;
    sim.writeSnapshot(snap);

    // A box a little bigger than the room takes the whole room, trimmed to its 4 x 4.
    SavedBlueprint room = captureBlueprint(snap, sim.defs(), CellRect{8, 8, 8, 8, 0});
    room.name = "Small room";
    CHECK(room.sizeX == 4);
    CHECK(room.sizeY == 4);
    CHECK(room.parts.size() == 14);  // 11 walls, the door, the bed, the floor
    const BlueprintPart* bed = blueprintTestFind(room, "Bed");
    BLUEPRINT_REQUIRE(bed != nullptr);
    CHECK(bed->x == 1);
    CHECK(bed->y == 1);
    CHECK(bed->sizeY == 2);
    CHECK(bed->stuff == "WoodLog");
    const BlueprintPart* floor = blueprintTestFind(room, "WoodFloor");
    BLUEPRINT_REQUIRE(floor != nullptr);
    CHECK(floor->floor);
    CHECK(room.parts.back().floor);  // floors after the buildings

    // A box over part of it takes only what stands inside; one over empty ground takes nothing.
    CHECK(captureBlueprint(snap, sim.defs(), CellRect{10, 10, 1, 4, 0}).parts.size() == 4);
    CHECK(captureBlueprint(snap, sim.defs(), CellRect{40, 40, 5, 5, 0}).parts.empty());

    // The file round trip keeps everything.
    const std::string text = blueprintToJson(room);
    SavedBlueprint read;
    std::string error;
    BLUEPRINT_REQUIRE(blueprintFromJson(text, read, error));
    CHECK(read.name == "Small room");
    CHECK(read.sizeX == 4);
    CHECK(read.parts.size() == room.parts.size());
    CHECK(blueprintToJson(read) == text);
    SavedBlueprint untouched = read;
    CHECK_FALSE(blueprintFromJson("{\"format\": \"rim3d-replay\"}", untouched, error));
    CHECK_FALSE(error.empty());
    CHECK_FALSE(blueprintFromJson("not json", untouched, error));
    CHECK(untouched.parts.size() == read.parts.size());

    // Four quarter turns are no turn; one turns the bed to face East and swaps the box.
    CHECK(blueprintToJson(turnBlueprint(room, 4)) == text);
    const SavedBlueprint turned = turnBlueprint(room, 1);
    const BlueprintPart* turnedBed = blueprintTestFind(turned, "Bed");
    BLUEPRINT_REQUIRE(turnedBed != nullptr);
    CHECK(turnedBed->rot == Rot4::East);
    CHECK(turnedBed->sizeX == 2);
    CHECK(turnedBed->sizeY == 1);
    // (1, 1) of a 4 wide box, 1 x 2: starts at (y, W - x - sx) = (1, 2).
    CHECK(turnedBed->x == 1);
    CHECK(turnedBed->y == 2);

    // Pasted as is and turned, on open ground: every plan goes down.
    CHECK(blueprintTestSubmit(sim, blueprintCommands(read, CellPos{30, 10, 0}), error) == 0);
    const Entity pastedBed = sim.construction().siteAt(CellPos{31, 11, 0});
    BLUEPRINT_REQUIRE(pastedBed != kNoEntity);
    CHECK(sim.defs().get(sim.things().registry().get<Thing>(pastedBed).def).defName() == "Bed");
    CHECK(blueprintTestSubmit(sim, blueprintCommands(turned, CellPos{30, 30, 0}), error) == 0);
    const Entity turnedSite = sim.construction().siteAt(CellPos{31, 32, 0});
    BLUEPRINT_REQUIRE(turnedSite != kNoEntity);
    CHECK(sim.things().registry().get<ConstructionSite>(turnedSite).rotation == Rot4::East);
    CHECK(sim.construction().siteAt(CellPos{32, 32, 0}) == turnedSite);

    // Pasted over itself, nothing more is planned: the sim refuses each plan.
    CHECK(blueprintTestSubmit(sim, blueprintCommands(read, CellPos{30, 10, 0}), error) == static_cast<int>(read.parts.size()));
}

TEST_CASE("Blueprints: file names are made safe") {
    CHECK(blueprintFileStem("Small room #2!") == "Small room 2");
    CHECK(blueprintFileStem("../..") == "Blueprint");
    CHECK(blueprintFileStem("  ") == "Blueprint");
    CHECK(blueprintFileStem(std::string(80, 'a')).size() == 40);
}
