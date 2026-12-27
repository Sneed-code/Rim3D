// The pre-made buildings of the Frontier Tropical kit (sneed 2026-12-15, docs/design/preset-buildings.md): every blueprint is
// placed as the player places it, on flat and on sloping land and in every direction, builds up to its last piece, and
// then works: power, lamps, beds, storage, rooms people can walk into, cold rooms that are cold, repair by placing it again.

#include "ColonySim/Blueprints.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/Power.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

#define PRESET_REQUIRE(...)                                   \
    do {                                                      \
        const bool presetOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(presetOk, #__VA_ARGS__);                \
        if (!presetOk) {                                      \
            return;                                           \
        }                                                     \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> presetDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// The kit's blueprints that stand on dry land, by file name.
std::vector<std::string> presetFiles() {
    std::vector<std::string> out;
    for (const auto& entry : std::filesystem::directory_iterator(std::string(COLONY_DATA_DIR) + "/blueprints")) {
        const std::string name = entry.path().filename().string();
        if (name.rfind("FT_", 0) == 0 && name != "FT_Boathouse.json") {
            out.push_back(name);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool presetRead(const std::string& file, SavedBlueprint& out) {
    std::ifstream in(std::string(COLONY_DATA_DIR) + "/blueprints/" + file, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    std::string error;
    const bool ok = blueprintFromJson(ss.str(), out, error);
    CHECK_MESSAGE(ok, file, ": ", error);
    return ok;
}

struct Preset {
    SavedBlueprint shape;
    std::unique_ptr<Sim> sim;
    CellPos corner{16, 16, 0};
    std::map<std::string, int> refused;  // why -> how many
    int refusals = 0;
    std::map<uint64_t, std::string> sent;  // a command's id -> the piece
};

void presetRun(Preset& p, int steps) {
    for (int i = 0; i < steps; ++i) {
        p.sim->step();
        for (const Event& e : p.sim->events()) {
            if (e.type == EventType::CommandFailed) {
                ++p.refusals;
                const auto piece = p.sent.find(e.command);
                ++p.refused[(piece != p.sent.end() ? piece->second + ": " : std::string()) + e.message];
            }
        }
    }
}

// As UBlueprintSubsystem::PasteAt: the ground first, then what is missing in the file's order, then the zones.
void presetPlace(Preset& p) {
    Sim& sim = *p.sim;
    SavedBlueprint missing = p.shape;
    std::erase_if(missing.parts, [&](const BlueprintPart& part) { return blueprintPartStands(sim, part, p.corner); });
    if (missing.parts.size() == p.shape.parts.size()) {
        for (const LevelEarthCommand& c : blueprintGroundCommands(sim, p.shape, p.corner)) {
            sim.submit(c);
        }
    }
    for (const PlaceBlueprintCommand& c : blueprintCommands(missing, p.corner)) {
        const DefId def = sim.defs().idOf("Things", c.def);
        if (def.valid() && c.cell.level == p.corner.level) {  // upstairs the sim decides
            const DefId stuff = c.stuff.empty() ? DefId() : sim.defs().idOf("Things", c.stuff);
            const std::string why = sim.construction().whyNotInBlueprint(def, stuff, c.cell, c.rot);
            if (!why.empty()) {
                ++p.refusals;
                ++p.refused["before: " + c.def + ": " + why];
            }
        }
        p.sent[sim.submit(c)] = c.def;
    }
    for (const CreateStockpileCommand& c : blueprintZoneCommands(p.shape, p.corner)) {
        sim.submit(c);
    }
    presetRun(p, 1);
}

Preset presetStart(const std::string& file, int turns, bool slope) {
    Preset p;
    SavedBlueprint bp;
    if (!presetRead(file, bp)) {
        return p;
    }
    p.shape = turnBlueprint(bp, turns);
    p.sim = std::make_unique<Sim>(SimSettings{11, 64, 0, 0, true}, presetDefs());
    if (slope) {  // the land falls 1 m in 12
        Map& map = p.sim->editMap();
        for (int y = 0; y < map.height(); ++y) {
            for (int x = 0; x < map.width(); ++x) {
                const CellPos c{x, y, 0};
                map.setGroundHeight(c, map.groundHeight(c) + static_cast<float>(x + y) / 24.0f);
            }
        }
    }
    p.sim->submit(GodModeCommand{GodModeAction::On, kNoEntity, kNoEntity, {}});
    p.sim->step();
    presetPlace(p);
    return p;
}

int presetSites(const Sim& sim) {
    int n = 0;
    for ([[maybe_unused]] const Entity e : sim.things().registry().view<const ConstructionSite>()) {
        ++n;
    }
    return n;
}

void presetBuild(Preset& p) {
    for (int i = 0; i < 120 && (presetSites(*p.sim) > 0 || !p.sim->construction().deferredPlans().empty()); ++i) {
        presetRun(p, 25);
    }
}

std::string presetWhat(const Preset& p) {
    std::string out;
    for (const auto& [why, n] : p.refused) {
        out += "\n    " + std::to_string(n) + " x " + why;
    }
    std::map<std::string, int> gone;
    for (const BlueprintPart& part : p.shape.parts) {
        if (!blueprintPartStands(*p.sim, part, p.corner)) {
            ++gone[part.def + " level " + std::to_string(part.level)];
        }
    }
    for (const auto& [what, n] : gone) {
        out += "\n    missing " + std::to_string(n) + " x " + what;
    }
    return out;
}

int presetMissing(const Preset& p) {
    return static_cast<int>(std::count_if(p.shape.parts.begin(), p.shape.parts.end(),
                                          [&](const BlueprintPart& part) { return !blueprintPartStands(*p.sim, part, p.corner); }));
}

}  // namespace

TEST_CASE("Preset buildings: all of them build up to the last piece on flat land") {
    const std::vector<std::string> files = presetFiles();
    CHECK(files.size() >= 18);
    for (const std::string& file : files) {
        Preset p = presetStart(file, 0, false);
        PRESET_REQUIRE(p.sim != nullptr);
        presetBuild(p);
        const int missing = presetMissing(p);
        CHECK_MESSAGE(missing == 0, file, ": ", missing, " of ", p.shape.parts.size(), " pieces missing, ", presetSites(*p.sim), " unfinished, ",
                      p.sim->construction().deferredPlans().size(), " waiting", presetWhat(p));
        CHECK_MESSAGE(p.refusals == 0, file, ": ", p.refusals, " refused", presetWhat(p));
    }
}
TEST_CASE("Preset dbg") {
    Preset p = presetStart("FT_Gatehouse.json", 0, false);
    presetBuild(p);
    for (int l = 0; l < 3; ++l) for (int y = 16; y < 24; ++y) {
        std::string s;
        for (int x = 33; x < 40; ++x) { CellPos c{x, y, l}; const Entity b = p.sim->map().buildingAt(c);
            const int h = p.sim->rooms().holderSpan(c);
            s += (b == kNoEntity ? std::string("-") : p.sim->defs().get(p.sim->things().registry().get<Thing>(b).def).defName().substr(3, 7)) + (p.sim->map().upperFloor(c) ? "/f" : "/") + std::to_string(h > 99 ? 99 : h) + "  ";
        }
        MESSAGE("l", l, " y", y, " ", s);
    }
}
