#include "ColonySim/Blueprints.h"

#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <set>
#include <utility>

// The sim builds without exceptions, so the JSON library must not throw (see Replay.cpp).
#ifndef JSON_NOEXCEPTION
#define JSON_NOEXCEPTION
#endif
#include "nlohmann/json.hpp"

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
using BlueprintJson = nlohmann::ordered_json;

constexpr const char* kBlueprintFormat = "rim3d-blueprint";
constexpr int64_t kBlueprintFormatVersion = 2;  // 2: parts on upper levels ("level")
constexpr size_t kBlueprintMaxParts = 20000;

bool blueprintBuildable(const Def& def) { return !def.text("designationCategory").empty(); }

int blueprintRotIndex(Rot4 rot) { return static_cast<int>(rot); }

const char* blueprintRotName(Rot4 rot) {
    switch (rot) {
        case Rot4::North: return "N";
        case Rot4::East: return "E";
        case Rot4::South: return "S";
        case Rot4::West: return "W";
    }
    return "N";
}

bool blueprintRotFromName(const std::string& name, Rot4& out) {
    if (name == "N") {
        out = Rot4::North;
    } else if (name == "E") {
        out = Rot4::East;
    } else if (name == "S") {
        out = Rot4::South;
    } else if (name == "W") {
        out = Rot4::West;
    } else {
        return false;
    }
    return true;
}

bool blueprintReadInt(const BlueprintJson& object, const char* key, int low, int high, int& out) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_number_integer()) {
        return false;
    }
    const int64_t value = it->get<int64_t>();
    if (value < low || value > high) {
        return false;
    }
    out = static_cast<int>(value);
    return true;
}

bool blueprintReadText(const BlueprintJson& object, const char* key, std::string& out) {
    const auto it = object.find(key);
    if (it == object.end()) {
        out.clear();
        return true;  // optional
    }
    if (!it->is_string()) {
        return false;
    }
    out = it->get<std::string>();
    return true;
}

}  // namespace

SavedBlueprint captureBlueprint(const Snapshot& snapshot, const DefDatabase& defs, const CellRect& area) {
    SavedBlueprint out;
    std::vector<BlueprintPart> buildings;
    std::vector<BlueprintPart> floors;
    std::vector<BlueprintPart> windows;
    std::set<std::pair<int, int>> floorCells;
    const DefId windowTool = defs.idOf("Things", "WindowTool");
    for (const ThingView& view : snapshot.things) {
        if (view.category != ThingCategory::Building || view.level != area.level || !view.def.valid()) {
            continue;
        }
        const bool built = view.stage == ConstructionStage::Built;
        if (built && view.faction != 1) {
            continue;
        }
        const int minX = static_cast<int>(std::lround(view.x - view.sizeX * 0.5f));
        const int minY = static_cast<int>(std::lround(view.y - view.sizeY * 0.5f));
        const CellPos middle{minX + (view.sizeX - 1) / 2, minY + (view.sizeY - 1) / 2, view.level};
        if (!area.contains(middle)) {
            continue;
        }
        BlueprintPart part;
        part.x = minX;
        part.y = minY;
        part.sizeX = view.sizeX;
        part.sizeY = view.sizeY;
        if (view.floor.valid()) {
            // A floor plan: its Terrain floor, made of what the plan is made of.
            const Def& floor = defs.get(view.floor);
            if (!blueprintBuildable(floor) || !floorCells.insert({minX, minY}).second) {
                continue;
            }
            part.def = floor.defName();
            part.stuff = view.stuff.valid() ? defs.get(view.stuff).defName() : std::string();
            part.floor = true;
            part.sizeX = part.sizeY = 1;
            floors.push_back(std::move(part));
            continue;
        }
        const Def& def = defs.get(view.def);
        if (!blueprintBuildable(def)) {
            continue;  // a ruin's wall, a mound, rock: nothing the colony plans
        }
        part.def = def.defName();
        part.stuff = view.stuff.valid() ? defs.get(view.stuff).defName() : std::string();
        part.rot = view.rotation;
        if (built && view.window != WindowState::None && windowTool.valid() && view.sizeX == 1 && view.sizeY == 1) {
            BlueprintPart window;
            window.def = defs.get(windowTool).defName();
            window.x = minX;
            window.y = minY;
            windows.push_back(std::move(window));
        }
        buildings.push_back(std::move(part));
    }
    for (const FloorView& laid : snapshot.floors) {
        if (!area.contains(laid.cell) || !laid.def.valid()) {
            continue;
        }
        const Def& floor = defs.get(laid.def);
        if (!blueprintBuildable(floor) || !floorCells.insert({laid.cell.x, laid.cell.y}).second) {
            continue;
        }
        BlueprintPart part;
        part.def = floor.defName();
        part.x = laid.cell.x;
        part.y = laid.cell.y;
        part.floor = true;
        floors.push_back(std::move(part));
    }
    out.parts = std::move(buildings);
    out.parts.insert(out.parts.end(), floors.begin(), floors.end());
    out.parts.insert(out.parts.end(), windows.begin(), windows.end());
    if (out.parts.empty()) {
        return out;
    }
    int lowX = INT_MAX;
    int lowY = INT_MAX;
    int highX = INT_MIN;
    int highY = INT_MIN;
    for (const BlueprintPart& part : out.parts) {
        lowX = std::min(lowX, part.x);
        lowY = std::min(lowY, part.y);
        highX = std::max(highX, part.x + part.sizeX - 1);
        highY = std::max(highY, part.y + part.sizeY - 1);
    }
    for (BlueprintPart& part : out.parts) {
        part.x -= lowX;
        part.y -= lowY;
    }
    out.sizeX = highX - lowX + 1;
    out.sizeY = highY - lowY + 1;
    out.capturedX = lowX;
    out.capturedY = lowY;
    return out;
}

SavedBlueprint turnBlueprint(const SavedBlueprint& blueprint, int quarterTurns) {
    SavedBlueprint out = blueprint;
    const int turns = ((quarterTurns % 4) + 4) % 4;
    for (int t = 0; t < turns; ++t) {
        // One quarter turn clockwise: the +y way becomes the +x way. A cell (x, y) of a box W wide goes to (y, W - 1 - x),
        // so a footprint starting at (x, y), sx by sy, starts at (y, W - x - sx) and is sy by sx.
        const int width = out.sizeX;
        for (BlueprintPart& part : out.parts) {
            const int newX = part.y;
            const int newY = width - part.x - part.sizeX;
            part.x = newX;
            part.y = newY;
            std::swap(part.sizeX, part.sizeY);
            part.rot = static_cast<Rot4>((blueprintRotIndex(part.rot) + 1) % 4);
            if (part.floor) {
                part.rot = Rot4::North;
            }
        }
        std::swap(out.sizeX, out.sizeY);
    }
    return out;
}

std::vector<PlaceBlueprintCommand> blueprintCommands(const SavedBlueprint& blueprint, CellPos corner) {
    std::vector<PlaceBlueprintCommand> out;
    out.reserve(blueprint.parts.size());
    for (const BlueprintPart& part : blueprint.parts) {
        out.push_back(PlaceBlueprintCommand{part.def, part.stuff, CellPos{corner.x + part.x, corner.y + part.y, corner.level + part.level},
                                            part.floor ? Rot4::North : part.rot});
    }
    return out;
}

bool blueprintPartStands(const Sim& sim, const BlueprintPart& part, CellPos corner) {
    const CellPos cell{corner.x + part.x, corner.y + part.y, corner.level + part.level};
    const Map& map = sim.map();
    if (!map.inBounds(cell)) {
        return false;
    }
    const DefDatabase& defs = sim.defs();
    const Construction& construction = sim.construction();
    const entt::registry& reg = sim.things().registry();
    if (part.floor) {
        const DefId floor = defs.idOf("Terrain", part.def);
        if (!floor.valid()) {
            return false;
        }
        const Entity plan = construction.floorSiteAt(cell);
        return sim.floors().at(cell) == floor || (plan != kNoEntity && reg.get<ConstructionSite>(plan).floor == floor);
    }
    const DefId def = defs.idOf("Things", part.def);
    if (!def.valid()) {
        return false;
    }
    // Any floor upstairs will do for another: a stair plans its own landing where the blueprint has a deck.
    const bool upper = construction.isUpperFloor(def);
    if (upper && map.upperFloor(cell)) {
        return true;
    }
    for (const Entity there : {map.buildingAt(cell), construction.buildingSiteAt(cell)}) {
        if (there == kNoEntity || !reg.valid(there) || !reg.all_of<Thing>(there)) {
            continue;
        }
        const DefId standing = reg.get<Thing>(there).def;
        if (standing == def || (upper && construction.isUpperFloor(standing))) {
            return true;
        }
    }
    for (const Construction::DeferredPlan& plan : construction.deferredPlans()) {
        if (plan.cell == cell && plan.def == def) {
            return true;  // waiting for the floor under it
        }
    }
    return false;
}

CellPos blueprintSnap(const Sim& sim, const SavedBlueprint& blueprint, CellPos corner, int reach) {
    std::vector<const BlueprintPart*> ground;
    for (const BlueprintPart& part : blueprint.parts) {
        if (part.level == 0 && !part.floor) {
            ground.push_back(&part);
        }
    }
    const int needed = std::max(4, static_cast<int>(ground.size() * 2 + 4) / 5);
    CellPos best = corner;
    int bestCount = 0;
    int bestAway = 0;
    for (int dy = -reach; dy <= reach; ++dy) {
        for (int dx = -reach; dx <= reach; ++dx) {
            const CellPos at{corner.x + dx, corner.y + dy, corner.level};
            int count = 0;
            for (const BlueprintPart* part : ground) {
                count += blueprintPartStands(sim, *part, at) ? 1 : 0;
            }
            const int away = std::abs(dx) + std::abs(dy);
            if (count >= needed && (count > bestCount || (count == bestCount && away < bestAway))) {
                best = at;
                bestCount = count;
                bestAway = away;
            }
        }
    }
    return best;
}

std::string blueprintToJson(const SavedBlueprint& blueprint) {
    BlueprintJson root = BlueprintJson::object();
    root["format"] = kBlueprintFormat;
    root["version"] = kBlueprintFormatVersion;
    root["name"] = blueprint.name;
    root["sizeX"] = blueprint.sizeX;
    root["sizeY"] = blueprint.sizeY;
    BlueprintJson parts = BlueprintJson::array();
    for (const BlueprintPart& part : blueprint.parts) {
        BlueprintJson entry = BlueprintJson::object();
        entry["def"] = part.def;
        if (!part.stuff.empty()) {
            entry["stuff"] = part.stuff;
        }
        entry["x"] = part.x;
        entry["y"] = part.y;
        if (part.level > 0) {
            entry["level"] = part.level;
        }
        if (part.floor) {
            entry["floor"] = true;
        } else {
            entry["rot"] = blueprintRotName(part.rot);
            entry["sizeX"] = part.sizeX;
            entry["sizeY"] = part.sizeY;
        }
        parts.push_back(std::move(entry));
    }
    root["parts"] = std::move(parts);
    if (!blueprint.research.empty()) {
        root["research"] = blueprint.research;
    }
    return root.dump(1) + "\n";
}

bool blueprintFromJson(const std::string& text, SavedBlueprint& out, std::string& error) {
    const BlueprintJson root = BlueprintJson::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        error = "not a blueprint file (bad JSON)";
        return false;
    }
    std::string format;
    if (!blueprintReadText(root, "format", format) || format != kBlueprintFormat) {
        error = "not a blueprint file";
        return false;
    }
    int version = 0;
    if (!blueprintReadInt(root, "version", 1, 1000, version) || version > kBlueprintFormatVersion) {
        error = "made by a newer game";
        return false;
    }
    SavedBlueprint read;
    if (!blueprintReadText(root, "name", read.name) || !blueprintReadInt(root, "sizeX", 1, 10000, read.sizeX) ||
        !blueprintReadInt(root, "sizeY", 1, 10000, read.sizeY)) {
        error = "its name or size is missing";
        return false;
    }
    if (!blueprintReadText(root, "research", read.research)) {
        error = "its research is broken";
        return false;
    }
    const auto parts = root.find("parts");
    if (parts == root.end() || !parts->is_array() || parts->empty() || parts->size() > kBlueprintMaxParts) {
        error = "it has no parts";
        return false;
    }
    for (const BlueprintJson& entry : *parts) {
        BlueprintPart part;
        if (!entry.is_object() || !blueprintReadText(entry, "def", part.def) || part.def.empty() ||
            !blueprintReadText(entry, "stuff", part.stuff) || !blueprintReadInt(entry, "x", 0, read.sizeX - 1, part.x) ||
            !blueprintReadInt(entry, "y", 0, read.sizeY - 1, part.y)) {
            error = "a part is broken";
            return false;
        }
        if (entry.contains("level") && !blueprintReadInt(entry, "level", 0, 3, part.level)) {
            error = "a part's level is broken";
            return false;
        }
        const auto floor = entry.find("floor");
        part.floor = floor != entry.end() && floor->is_boolean() && floor->get<bool>();
        if (!part.floor) {
            std::string rot;
            if (!blueprintReadText(entry, "rot", rot) || !blueprintRotFromName(rot.empty() ? std::string("N") : rot, part.rot)) {
                error = "a part faces no known way";
                return false;
            }
            if (entry.contains("sizeX") || entry.contains("sizeY")) {
                if (!blueprintReadInt(entry, "sizeX", 1, 100, part.sizeX) || !blueprintReadInt(entry, "sizeY", 1, 100, part.sizeY)) {
                    error = "a part's size is broken";
                    return false;
                }
            }
        }
        if (part.x + part.sizeX > read.sizeX || part.y + part.sizeY > read.sizeY) {
            error = "a part sticks out of the blueprint";
            return false;
        }
        read.parts.push_back(std::move(part));
    }
    out = std::move(read);
    return true;
}

std::string blueprintFileStem(const std::string& name) {
    std::string out;
    for (const char c : name) {
        const bool keep = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_';
        if (keep && out.size() < 40) {
            out.push_back(c);
        }
    }
    while (!out.empty() && out.back() == ' ') {
        out.pop_back();
    }
    while (!out.empty() && out.front() == ' ') {
        out.erase(out.begin());
    }
    return out.empty() ? std::string("Blueprint") : out;
}

}  // namespace colony
