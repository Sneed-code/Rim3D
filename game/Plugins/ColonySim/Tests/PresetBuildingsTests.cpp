// The pre-made buildings of the Frontier Tropical kit (sneed 2026-12-15, docs/design/preset-buildings.md): every blueprint is
// placed as the player places it, on flat and on sloping land and in every direction, builds up to its last piece, and
// then works: power, lamps, beds, storage, rooms people can walk into, cold rooms that are cold, repair by placing it again.

#include "ColonySim/Blueprints.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Lights.h"
#include "ColonySim/Map.h"
#include "ColonySim/Needs.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/Power.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Solids.h"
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
    const bool ownGround = missing.parts.size() == p.shape.parts.size() && !p.shape.ground.empty();
    if (ownGround) {
        for (const LevelEarthCommand& c : blueprintGroundCommands(sim, p.shape, p.corner)) {
            sim.submit(c);
        }
    }
    for (const PlaceBlueprintCommand& c : blueprintCommands(missing, p.corner)) {
        const DefId def = sim.defs().idOf("Things", c.def);
        if (def.valid() && c.cell.level == p.corner.level) {  // upstairs the sim decides
            const DefId stuff = c.stuff.empty() ? DefId() : sim.defs().idOf("Things", c.stuff);
            const std::string why = sim.construction().whyNotInBlueprint(def, stuff, c.cell, c.rot, ownGround);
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

// Builds it and says what is wrong, if anything.
void presetCheckWhole(Preset& p, const std::string& what) {
    presetBuild(p);
    const int missing = presetMissing(p);
    CHECK_MESSAGE(missing == 0, what, ": ", missing, " of ", p.shape.parts.size(), " pieces missing, ", presetSites(*p.sim), " unfinished, ",
                  p.sim->construction().deferredPlans().size(), " waiting", presetWhat(p));
    CHECK_MESSAGE(p.refusals == 0, what, ": ", p.refusals, " refused", presetWhat(p));
    // A storey stands 3 m over the ground under each cell: one height under one roof, or floors upstairs and the roof step.
    float low = 1.0e9f;
    float high = -1.0e9f;
    for (const CellPos& c : p.sim->map().upperFloorCells()) {
        const float ground = p.sim->map().groundHeight(c) - static_cast<float>(c.level) * Map::kLevelHeightM;
        low = std::min(low, ground);
        high = std::max(high, ground);
    }
    CHECK_MESSAGE(high - low < 0.02f, what, ": the ground under the storeys goes from ", low, " to ", high);
}

// Full batteries beside the building's walls, as a colony's grid would feed it (few of them make their own power).
void presetFeed(Preset& p) {
    Sim& sim = *p.sim;
    const DefId battery = sim.defs().idOf("Things", "Battery");
    const DefId cable = sim.defs().idOf("Things", "PowerConduit");
    CHECK(battery.valid());
    CHECK(cable.valid());
    int placed = 0;
    for (const BlueprintPart& part : p.shape.parts) {
        if (placed == 6) {
            break;
        }
        const DefId def = sim.defs().idOf("Things", part.def);
        if (part.level != 0 || !def.valid() || !sim.defs().get(def).flag("power.wiring")) {
            continue;
        }
        // The ground falls away beside the raised building: the battery stands two cells out, a cable runs up to the wall.
        for (const auto& [dx, dy] : {std::pair{0, -1}, std::pair{-1, 0}, std::pair{1, 0}, std::pair{0, 1}}) {
            const CellPos wall{p.corner.x + part.x, p.corner.y + part.y, 0};
            const CellPos near{wall.x + dx, wall.y + dy, 0};
            const CellPos far{wall.x + 3 * dx, wall.y + 3 * dy, 0};
            const CellPos mid{wall.x + 2 * dx, wall.y + 2 * dy, 0};
            const Construction& can = sim.construction();
            if (can.whyNotBlueprint(battery, DefId(), far, Rot4::North).empty() && can.whyNotBlueprint(cable, DefId(), near, Rot4::North).empty() &&
                can.whyNotBlueprint(cable, DefId(), mid, Rot4::North).empty() && sim.map().roof(far) == Roof::None) {
                sim.submit(PlaceBlueprintCommand{"PowerConduit", "", near, Rot4::North});
                sim.submit(PlaceBlueprintCommand{"PowerConduit", "", mid, Rot4::North});
                sim.submit(PlaceBlueprintCommand{"Battery", "", far, Rot4::North});
                presetRun(p, 80);
                ++placed;
                break;
            }
        }
    }
    CHECK(placed > 0);
    entt::registry& reg = sim.things().registry();
    for (const auto [e, thing, power] : reg.view<const Thing, PowerPart>().each()) {
        (void)e;
        if (thing.def == battery) {
            power.stored = 600.0;
        }
    }
    presetRun(p, 3);
}

}  // namespace

TEST_CASE("Preset buildings: all of them build up to the last piece on flat land") {
    const std::vector<std::string> files = presetFiles();
    CHECK(files.size() >= 18);
    for (const std::string& file : files) {
        Preset p = presetStart(file, 0, false);
        PRESET_REQUIRE(p.sim != nullptr);
        presetCheckWhole(p, file);
    }
}

TEST_CASE("Preset buildings: a quarter turn") {
    for (const std::string& file : presetFiles()) {
        Preset p = presetStart(file, 1, false);
        PRESET_REQUIRE(p.sim != nullptr);
        presetCheckWhole(p, file + " turned once");
    }
}

TEST_CASE("Preset buildings: half and three quarter turns") {
    int n = 0;
    for (const std::string& file : presetFiles()) {
        const int turns = 2 + n++ % 2;
        Preset p = presetStart(file, turns, false);
        PRESET_REQUIRE(p.sim != nullptr);
        presetCheckWhole(p, file + " turned " + std::to_string(turns));
    }
}

TEST_CASE("Preset buildings: on a slope") {
    for (const std::string& file : presetFiles()) {
        Preset p = presetStart(file, 0, true);
        PRESET_REQUIRE(p.sim != nullptr);
        presetCheckWhole(p, file + " on a slope");
    }
}

TEST_CASE("Preset buildings: one wired net feeds everything, the lamps shine and people can walk everywhere") {
    for (const std::string& file : presetFiles()) {
        Preset p = presetStart(file, 0, false);
        PRESET_REQUIRE(p.sim != nullptr);
        presetBuild(p);
        presetFeed(p);
        Sim& sim = *p.sim;
        entt::registry& reg = sim.things().registry();
        std::set<uint32_t> nets;
        std::map<std::string, int> dark;
        for (const auto [e, thing, power, pos] : reg.view<const Thing, const PowerPart, const Position>().each()) {
            (void)power;
            const Def& d = sim.defs().get(thing.def);
            if (d.number("power.consumption", 0.0) <= 0.0) {
                continue;
            }
            nets.insert(sim.power().netOf(e));
            if (sim.power().stateOf(e) != PowerState::Powered) {
                ++dark["no power: " + d.defName()];
            } else if (d.has("glower") && pos.level == 0 && sim.lights().lampLightAt(cellOf(pos)) < 0.3f) {
                ++dark["no light: " + d.defName()];
            }
        }
        std::string said;
        for (const auto& [what, n] : dark) {
            said += "\n    " + std::to_string(n) + " x " + what;
        }
        CHECK_MESSAGE(dark.empty(), file, said);
        CHECK_MESSAGE((nets.size() <= 1 && nets.count(0) == 0), file, ": ", nets.size(), " nets");
        int shut = 0;
        int decks = 0;
        std::string first;
        const CellPos outside{2, 2, 0};
        for (const BlueprintPart& part : p.shape.parts) {
            const DefId def = sim.defs().idOf("Things", part.def);
            const CellPos c{p.corner.x + part.x, p.corner.y + part.y, part.level};
            const bool floor = part.floor || (def.valid() && sim.construction().isUpperFloor(def));
            if (floor && sim.map().walkable(c) && sim.map().buildingAt(c) == kNoEntity && !sim.regions().canWalk(outside, c)) {
                if (part.level > 0 && part.def.rfind("FT_U_Gallery", 0) == 0) {
                    ++decks;  // a strip of deck behind a stair or a ladder
                    continue;
                }
                if (part.level > 0 && (sim.map().roof(c) == Roof::None && sim.pitchedRoofs().roofAt(c) == nullptr && part.def.rfind("FT_U_Ceiling", 0) == 0)) {
                    continue;  // the top of a ceiling: nobody needs to stand there
                }
                if (part.level > 0 && part.def.rfind("FT_A_Roof", 0) == 0) {
                    continue;  // the hangar's wide roof: no stair goes up there, unlike the hospital's
                }
                first = first.empty() ? part.def + " at " + std::to_string(part.x) + ", " + std::to_string(part.y) + " level " + std::to_string(part.level) : first;
                ++shut;
            }
        }
        CHECK_MESSAGE(decks <= 4, file, ": ", decks, " cells of deck nobody can walk to");
        CHECK_MESSAGE(shut == 0, file, ": ", shut, " cells nobody can walk to, first ", first);
    }
}

TEST_CASE("Preset buildings: placed again over the damage, only what is gone is planned") {
    for (const std::string& file : {std::string("FT_Cottage.json"), std::string("FT_Apartments.json"), std::string("FT_ColdStore.json")}) {
        Preset p = presetStart(file, 0, false);
        PRESET_REQUIRE(p.sim != nullptr);
        presetBuild(p);
        PRESET_REQUIRE(presetMissing(p) == 0);
        Sim& sim = *p.sim;
        int gone = 0;
        for (const BlueprintPart& part : p.shape.parts) {  // a lamp, a wall, a door, a bed... one of every kind that nothing stands on
            const DefId def = sim.defs().idOf("Things", part.def);
            const CellPos c{p.corner.x + part.x, p.corner.y + part.y, part.level};
            if (!def.valid() || sim.construction().isUpperFloor(def) || part.level > 0 || p.sent.count(1000000 + def.value) != 0) {
                continue;
            }
            const Entity there = sim.map().buildingAt(c);
            if (there != kNoEntity && sim.things().registry().get<Thing>(there).def == def && !sim.defs().get(def).flag("building.holdsRoof")) {
                p.sent[1000000 + def.value] = part.def;
                sim.things().destroy(there);
                ++gone;
            }
        }
        CHECK(gone > 3);
        presetRun(p, 5);
        CHECK(presetMissing(p) >= gone);
        presetPlace(p);
        presetCheckWhole(p, file + " mended");
    }
}

TEST_CASE("Preset buildings: a save halfway keeps every plan that waits for its floor") {
    Preset p = presetStart("FT_Apartments.json", 0, false);
    PRESET_REQUIRE(p.sim != nullptr);
    presetRun(p, 8);
    const size_t waiting = p.sim->construction().deferredPlans().size();
    CHECK(waiting > 0);
    const std::vector<uint8_t> bytes = saveSim(*p.sim);
    SaveLoadResult back = loadSim(bytes, presetDefs());
    PRESET_REQUIRE(back.sim != nullptr);
    CHECK(back.sim->construction().deferredPlans().size() == waiting);
    p.sim = std::move(back.sim);
    presetCheckWhole(p, "FT_Apartments.json loaded halfway");
}

TEST_CASE("Preset buildings: the cold rooms get cold") {
    for (const std::string& file : {std::string("FT_ColdStore.json"), std::string("FT_MessHall.json")}) {
        Preset p = presetStart(file, 0, false);
        PRESET_REQUIRE(p.sim != nullptr);
        presetBuild(p);
        presetFeed(p);
        Sim& sim = *p.sim;
        sim.setOutdoorOverride(32.0f);
        presetRun(p, 3 * 3600);
        const DefId cooler = sim.defs().idOf("Things", "FT_W_Cooler");
        const DefId rack = sim.defs().idOf("Things", "FT_P_ColdRack");
        float coldest = 99.0f;
        for (const auto [e, thing, foot] : sim.things().registry().view<const Thing, const Footprint>().each()) {
            (void)e;
            if (thing.def == cooler || thing.def == rack) {
                for (const auto& [dx, dy] : {std::pair{0, -1}, std::pair{-1, 0}, std::pair{1, 0}, std::pair{0, 1}}) {
                    coldest = std::min(coldest, sim.temperature().temperatureAt(CellPos{foot.origin.x + dx, foot.origin.y + dy, foot.origin.level}));
                }
            }
        }
        CHECK_MESSAGE(coldest < 12.0f, file, ": ", coldest, " inside, ", sim.outdoorTemperature(), " outside");
    }
}

TEST_CASE("Preset buildings: tired people find the beds inside, and goods left outside are carried onto the shelves") {
    for (const std::string& file : {std::string("FT_Barracks.json"), std::string("FT_Apartments.json"), std::string("FT_Cottage.json"),
                                    std::string("FT_Warehouse.json"), std::string("FT_ColdStore.json")}) {
        Preset p = presetStart(file, 0, false);
        PRESET_REQUIRE(p.sim != nullptr);
        presetBuild(p);
        presetFeed(p);
        Sim& sim = *p.sim;
        entt::registry& reg = sim.things().registry();
        const bool beds = file == "FT_Barracks.json" || file == "FT_Apartments.json" || file == "FT_Cottage.json";
        const Entity person = sim.things().spawn("Human", CellPos{8, 8, 0});
        PRESET_REQUIRE(person != kNoEntity);
        sim.jobs().addWorker(person);
        const Entity goods = beds ? kNoEntity : sim.things().spawn(file == "FT_ColdStore.json" ? "RawRice" : "Steel", CellPos{9, 8, 0});
        presetRun(p, 2);
        bool done = false;
        std::string how;
        for (int i = 0; i < 3000 && !done; ++i) {
            reg.get<Needs>(person).rest = beds ? 0.05f : 0.9f;
            reg.get<Needs>(person).food = 0.9f;
            presetRun(p, 1);
            const Job& job = reg.get<Worker>(person).job;
            if (beds) {
                done = jobIsLyingDown(job) && job.thing != kNoEntity && reg.valid(job.thing) &&
                       sim.defs().get(reg.get<Thing>(job.thing).def).defName().rfind("FT_P_", 0) == 0;
            } else {
                const Position* at = reg.valid(goods) ? reg.try_get<Position>(goods) : nullptr;
                const Entity on = at != nullptr ? sim.map().buildingAt(cellOf(*at)) : kNoEntity;
                done = on != kNoEntity && sim.defs().get(reg.get<Thing>(on).def).has("building.storeShows");
                how = at != nullptr ? "lies at " + std::to_string(at->x) + ", " + std::to_string(at->y) : "is carried";
            }
        }
        CHECK_MESSAGE(done, file, ": nobody ", beds ? "slept in its beds" : "put the goods on its shelves; it ", how);
    }
}

TEST_CASE("Preset buildings: a piece in another finish is the same piece in everything but its looks") {
    const std::shared_ptr<const DefDatabase> db = presetDefs();
    int finishes = 0;
    for (const DefId id : db->idsOfKind("Things")) {
        const Def& def = db->get(id);
        const std::string original = def.text("building.sameShapeAs");
        if (original.empty()) {
            continue;
        }
        ++finishes;
        INFO(def.defName());
        const Def* of = db->find("Things", original);
        PRESET_REQUIRE(of != nullptr);
        CHECK(def.has("visual.finish"));
        CHECK(def.text("thingClass") == of->text("thingClass"));
        CHECK(def.number("statBases.MaxHitPoints") == of->number("statBases.MaxHitPoints"));
        CHECK(solidShapeOf(*db, def).hulls.size() == solidShapeOf(*db, *of).hulls.size());
    }
    CHECK(finishes > 100);
}
