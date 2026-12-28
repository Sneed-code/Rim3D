#include "ColonySim/BuildPlanner.h"

#include "ColonySim/Construction.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Oil.h"
#include "ColonySim/Research.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/UpperFloors.h"
#include "ColonySim/Windows.h"
#include "ColonySim/Wires.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <map>
#include <set>

namespace colony {

namespace {

// A floor that can be laid from a plan: on the Floors menu and with something to pay (smoothed stone is
// made by smoothing rock, not laid). A road's own surface (`roadOnly`, asphalt, gravel) is laid by the road tool only.
bool buildPlanIsLaidFloor(const Sim& sim, const Def& def) {
    return sim.floors().isFloorDef(def.id()) && def.has("designationCategory") && !def.flag("roadOnly") && !def.flag("kitFloor") &&
           (def.count("costs") > 0 || def.has("costStuffCount"));
}

std::string buildPlanCapital(std::string text) {
    if (!text.empty() && text[0] >= 'a' && text[0] <= 'z') {
        text[0] = static_cast<char>(text[0] - 'a' + 'A');
    }
    return text;
}

}  // namespace

const char* dragShapeName(DragShape shape) {
    switch (shape) {
        case DragShape::Single: return "Single";
        case DragShape::Line: return "Line";
        case DragShape::Outline: return "Outline";
        case DragShape::Filled: return "Filled";
        case DragShape::Diagonal: return "Diagonal";
    }
    return "Single";
}

bool dragShapeFromName(const std::string& name, DragShape& out) {
    for (const DragShape shape : {DragShape::Single, DragShape::Line, DragShape::Outline, DragShape::Filled, DragShape::Diagonal}) {
        if (name == dragShapeName(shape)) {
            out = shape;
            return true;
        }
    }
    return false;
}

bool BuildPreview::affordable() const {
    for (const BuildCostLine& line : cost) {
        if (line.onMap < line.needed) {
            return false;
        }
    }
    return true;
}

// ---- The menu ---------------------------------------------------------------------------------

bool BuildPlanner::entry(const std::string& defName, BuildMenuEntry& out) const {
    const DefDatabase& defs = sim_.defs();
    const Construction& construction = sim_.construction();
    const Def* def = defs.find("Things", defName);
    bool floor = false;
    bool tool = false;
    if (def != nullptr && buildToolOf(defs, defName) != BuildTool::None) {
        if (!def->has("designationCategory")) {
            return false;
        }
        tool = true;
    } else if (def != nullptr) {
        if (def->text("category") != "Building" || !def->has("designationCategory") || !construction.buildable(def->id())) {
            return false;
        }
    } else {
        def = defs.find("Terrain", defName);
        if (def == nullptr || !buildPlanIsLaidFloor(sim_, *def)) {
            return false;
        }
        floor = true;
    }
    out = BuildMenuEntry{};
    out.defName = defName;
    out.label = buildPlanCapital(def->label());
    out.floor = floor;
    out.tool = tool;
    if (!floor && !tool) {
        out.sizeX = std::max(1, static_cast<int>(def->numberAt("size", 0, 1.0)));
        out.sizeY = std::max(1, static_cast<int>(def->numberAt("size", 1, 1.0)));
    }
    out.needsStuff = def->count("stuffCategories") > 0;
    std::string why;
    if (!sim_.research().unlocked(*def, why)) {
        out.locked = why.empty() ? std::string("needs research") : why;
    }
    // A floor fills the dragged area, a one-cell building runs in a line, anything bigger is placed one at
    // a time, unless the def says otherwise (`building.dragShape`: the wall outlines a room).
    out.drag = floor ? DragShape::Filled : (out.sizeX == 1 && out.sizeY == 1 ? DragShape::Line : DragShape::Single);
    if (!floor && def->has("building.dragShape")) {
        dragShapeFromName(def->text("building.dragShape"), out.drag);
    }
    return true;
}

std::vector<BuildMenuEntry> BuildPlanner::spawnable() const {
    const DefDatabase& defs = sim_.defs();
    std::vector<BuildMenuEntry> out;
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        if (def.text("category") != "Building" || buildToolOf(defs, def.defName()) != BuildTool::None) {
            continue;
        }
        BuildMenuEntry item;
        item.defName = def.defName();
        item.label = buildPlanCapital(def.label().empty() ? def.defName() : def.label());
        item.sizeX = std::max(1, static_cast<int>(def.numberAt("size", 0, 1.0)));
        item.sizeY = std::max(1, static_cast<int>(def.numberAt("size", 1, 1.0)));
        item.needsStuff = def.count("stuffCategories") > 0;
        item.drag = DragShape::Single;
        out.push_back(std::move(item));
    }
    const auto lower = [](std::string text) {
        for (char& c : text) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return text;
    };
    std::sort(out.begin(), out.end(), [&](const BuildMenuEntry& a, const BuildMenuEntry& b) {
        const std::string la = lower(a.label);
        const std::string lb = lower(b.label);
        return la != lb ? la < lb : a.defName < b.defName;
    });
    return out;
}

bool BuildPlanner::blueprintOnly(const DefDatabase& defs, const Def& def) {
    const std::string category = def.text("designationCategory");
    const Def* rules = defs.find("Rules", "ConstructionRules");
    if (category.empty() || rules == nullptr || rules->count("architectCategories") == 0) {
        return false;
    }
    for (size_t i = 0; i < rules->count("architectCategories"); ++i) {
        if (rules->textAt("architectCategories", i) == category) {
            return false;
        }
    }
    return true;
}

std::vector<BuildMenuEntry> BuildPlanner::blueprintPieces() const {
    const DefDatabase& defs = sim_.defs();
    std::vector<BuildMenuEntry> out;
    for (const char* kind : {"Things", "Terrain"}) {
        for (const DefId id : defs.idsOfKind(kind)) {
            const Def& def = defs.get(id);
            BuildMenuEntry item;
            if (blueprintOnly(defs, def) && entry(def.defName(), item) && item.floor == (std::string(kind) == "Terrain")) {
                out.push_back(std::move(item));
            }
        }
    }
    return out;
}

std::vector<BuildMenuCategory> BuildPlanner::menu() const {
    const DefDatabase& defs = sim_.defs();
    const Def* rules = defs.find("Rules", "ConstructionRules");
    std::vector<BuildMenuCategory> out;
    const auto categoryFor = [&](const std::string& name) -> BuildMenuCategory& {
        for (BuildMenuCategory& category : out) {
            if (category.name == name) {
                return category;
            }
        }
        BuildMenuCategory category;
        category.name = name;
        const std::string path = "architectLabels." + name;
        category.label = rules != nullptr && rules->has(path.c_str()) ? rules->text(path.c_str()) : name;
        out.push_back(std::move(category));
        return out.back();
    };
    // The usual order first, so the bar always reads the same.
    if (rules != nullptr) {
        for (size_t i = 0; i < rules->count("architectCategories"); ++i) {
            categoryFor(rules->textAt("architectCategories", i));
        }
    }
    const size_t usual = out.size();
    for (const char* kind : {"Things", "Terrain"}) {
        for (const DefId id : defs.idsOfKind(kind)) {
            const Def& def = defs.get(id);
            BuildMenuEntry item;
            if (blueprintOnly(defs, def) || !entry(def.defName(), item) || item.floor != (std::string(kind) == "Terrain")) {
                continue;
            }
            categoryFor(def.text("designationCategory")).entries.push_back(std::move(item));
        }
    }
    // Floors are on the Structure tab too (sneed 2026-11-30, "add build floor to structure"): ConstructionRules
    // `floorsAlsoIn` names the category that lists every laid floor after its own entries.
    if (rules != nullptr && rules->has("floorsAlsoIn")) {
        const std::string also = rules->text("floorsAlsoIn");
        std::vector<BuildMenuEntry> floors;
        for (const BuildMenuCategory& category : out) {
            for (const BuildMenuEntry& e : category.entries) {
                if (e.floor && category.name != also) {
                    floors.push_back(e);
                }
            }
        }
        if (!floors.empty()) {
            BuildMenuCategory& target = categoryFor(also);
            target.entries.insert(target.entries.end(), floors.begin(), floors.end());
        }
        // Ceilings and roofs sit next to the floors (sneed 2026-12-07: "a new thing in structure next to floor").
        BuildMenuCategory& target = categoryFor(also);
        std::vector<BuildMenuEntry> above;
        std::vector<BuildMenuEntry> rest;
        for (BuildMenuEntry& e : target.entries) {
            const Def* d = e.floor || e.tool ? nullptr : defs.find("Things", e.defName);
            const bool upper = d != nullptr && (d->flag("building.upperFloor") || d->has("building.pitchedRoof"));
            (upper ? above : rest).push_back(std::move(e));
        }
        const auto firstFloor = std::find_if(rest.begin(), rest.end(), [](const BuildMenuEntry& e) { return e.floor; });
        rest.insert(firstFloor, above.begin(), above.end());
        target.entries = std::move(rest);
    }
    std::sort(out.begin() + static_cast<std::ptrdiff_t>(usual), out.end(),
              [](const BuildMenuCategory& a, const BuildMenuCategory& b) { return a.name < b.name; });
    out.erase(std::remove_if(out.begin(), out.end(), [](const BuildMenuCategory& c) { return c.entries.empty(); }), out.end());
    return out;
}

int BuildPlanner::onMap(DefId item) const {
    int total = 0;
    const Things& things = sim_.things();
    things.registry().view<const Thing, const StackCount>().each([&](const Entity e, const Thing& thing, const StackCount& stack) {
        if (thing.def == item && things.spawned(e)) {
            total += stack.count;
        }
    });
    return total;
}

std::vector<StuffChoice> BuildPlanner::stuffChoices(const std::string& defName) const {
    const DefDatabase& defs = sim_.defs();
    BuildMenuEntry item;
    std::vector<StuffChoice> out;
    if (!entry(defName, item) || !item.needsStuff) {
        return out;
    }
    const DefId def = defs.idOf(item.floor ? "Terrain" : "Things", defName);
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& stuff = defs.get(id);
        if (stuff.text("category") != "Item" || stuff.count("stuffProps.categories") == 0 || !sim_.construction().stuffFits(def, id)) {
            continue;
        }
        out.push_back(StuffChoice{stuff.defName(), buildPlanCapital(stuff.label()), onMap(id)});
    }
    std::stable_sort(out.begin(), out.end(), [](const StuffChoice& a, const StuffChoice& b) { return a.onMap > b.onMap; });
    return out;
}

std::string BuildPlanner::bestStuff(const std::string& defName) const {
    const std::vector<StuffChoice> choices = stuffChoices(defName);
    return choices.empty() ? std::string() : choices.front().defName;
}

// ---- Dragging ---------------------------------------------------------------------------------

std::vector<CellPos> BuildPlanner::dragCells(CellPos from, CellPos to, DragShape shape, int stepX, int stepY) {
    stepX = std::max(1, stepX);
    stepY = std::max(1, stepY);
    std::vector<CellPos> out;
    // How many footprints fit from `from` towards `to` along each side (at least one), and which way.
    const int dx = to.x - from.x;
    const int dy = to.y - from.y;
    const int dirX = dx < 0 ? -1 : 1;
    const int dirY = dy < 0 ? -1 : 1;
    // A footprint going the negative way starts its own size before the last one.
    const int countX = std::abs(dx) / stepX + 1;
    const int countY = std::abs(dy) / stepY + 1;
    const auto at = [&](int i, int j) { return CellPos{from.x + dirX * i * stepX, from.y + dirY * j * stepY, from.level}; };
    switch (shape) {
        case DragShape::Single:
            out.push_back(to.level == from.level ? to : from);
            break;
        case DragShape::Line:
            if (std::abs(dx) >= std::abs(dy)) {
                for (int i = 0; i < countX; ++i) {
                    out.push_back(at(i, 0));
                }
            } else {
                for (int j = 0; j < countY; ++j) {
                    out.push_back(at(0, j));
                }
            }
            break;
        case DragShape::Outline:
            for (int j = 0; j < countY; ++j) {
                for (int i = 0; i < countX; ++i) {
                    if (i == 0 || j == 0 || i == countX - 1 || j == countY - 1) {
                        out.push_back(at(i, j));
                    }
                }
            }
            break;
        case DragShape::Filled:
            for (int j = 0; j < countY; ++j) {
                for (int i = 0; i < countX; ++i) {
                    out.push_back(at(i, j));
                }
            }
            break;
        case DragShape::Diagonal: {
            // Footprints step by their own size on both axes at once, as far as the longer side of the drag reaches.
            const int count = std::max(countX, countY);
            for (int k = 0; k < count; ++k) {
                out.push_back(at(k, k));
            }
            break;
        }
    }
    return out;
}

std::vector<PlannedSpot> BuildPlanner::pipeRun(const std::string& defName, const std::vector<CellPos>& cells) const {
    std::vector<PlannedSpot> out;
    const DefId def = sim_.defs().idOf("Things", defName);
    const OilSpec none;
    const OilSpec& pipe = def.valid() ? sim_.oil().spec(def) : none;
    const size_t count = cells.size();
    const auto add = [&](size_t i, int turn) { out.push_back(PlannedSpot{cells[i], {}, {}, turn}); };
    if (count < 2 || !OilSystem::pipeRole(pipe.role) || pipe.role == OilRole::Valve) {
        for (size_t i = 0; i < count; ++i) {
            add(i, -1);
        }
        return out;
    }
    const int dx = cells.back().x - cells.front().x;
    const int dy = cells.back().y - cells.front().y;
    const bool alongX = std::abs(dx) >= std::abs(dy);
    const Rot4 ahead = alongX ? (dx > 0 ? Rot4::East : Rot4::West) : (dy > 0 ? Rot4::North : Rot4::South);
    const Rot4 back = alongX ? (dx > 0 ? Rot4::West : Rot4::East) : (dy > 0 ? Rot4::South : Rot4::North);
    const size_t reach = static_cast<size_t>(std::max(1, pipe.reach));
    if (pipe.role == OilRole::Buried) {
        for (size_t from = 0; from < count; from += reach + 1) {
            const size_t to = std::min(count - 1, from + reach);
            if (to > from) {
                add(from, static_cast<int>(ahead));
                add(to, static_cast<int>(back));
            }
        }
        return out;
    }
    if (pipe.role == OilRole::Post) {
        const size_t gaps = (count - 1 + reach - 1) / reach;
        for (size_t k = 0; k <= gaps; ++k) {
            add((count - 1) * k / gaps, static_cast<int>(alongX ? Rot4::East : Rot4::North));
        }
        return out;
    }
    const auto joined = [&](CellPos end) {  // a pipe, or the plan of one, beside this end or on it
        const std::array<CellPos, 5> look{end, CellPos{end.x + 1, end.y, end.level}, CellPos{end.x - 1, end.y, end.level},
                                          CellPos{end.x, end.y + 1, end.level}, CellPos{end.x, end.y - 1, end.level}};
        for (const CellPos c : look) {
            if (!sim_.map().inBounds(c)) {
                continue;
            }
            for (const Entity e : {sim_.map().buildingAt(c), sim_.construction().buildingSiteAt(c)}) {
                if (e != kNoEntity && sim_.oil().isPipe(sim_.things().registry().get<Thing>(e).def)) {
                    return true;
                }
            }
        }
        return false;
    };
    const std::string valve = sim_.defs().get(def).text("oil.valve");
    for (size_t i = 0; i < count; ++i) {
        add(i, -1);
        if (!valve.empty() && (i == 0 || i + 1 == count) && !joined(cells[i])) {
            out.back().defName = valve;
        }
    }
    return out;
}

BuildPreview BuildPlanner::preview(const std::string& defName, const std::string& stuff, CellPos from, CellPos to, Rot4 rot,
                                   DragShape shape) const {
    BuildPreview out;
    const DefDatabase& defs = sim_.defs();
    const Construction& construction = sim_.construction();
    BuildMenuEntry item;
    if (!entry(defName, item)) {
        out.whyNot = "that can't be built";
        return out;
    }
    if (!item.locked.empty()) {
        out.whyNot = item.locked;
        return out;
    }
    if (item.tool) {
        // A tool marks cells for a builder: each spot is fine if the sim would take the mark, and it costs nothing.
        const BuildTool tool = buildToolOf(defs, defName);
        const Windows& windows = sim_.windows();
        if (tool == BuildTool::StringWire) {
            // Two ends, not a run of cells (docs/design/power-wires.md): from the first click to the cell pointed at.
            const std::string first = sim_.wires().whyNoEnd(from);
            PlannedSpot spot;
            spot.cell = to;
            spot.whyNot = from == to || !first.empty() ? first : sim_.wires().plan(from, to).whyNot;
            out.plannable = spot.whyNot.empty() ? 1 : 0;
            out.spots.push_back(std::move(spot));
            return out;
        }
        for (const CellPos cell : dragCells(from, to, shape)) {
            PlannedSpot spot{cell, {}, {}, -1};
            if (tool == BuildTool::RemoveCeiling) {
                const Entity site = construction.buildingSiteAt(cell);
                const bool planned = site != kNoEntity && construction.isUpperFloor(sim_.things().registry().get<Thing>(site).def);
                spot.whyNot = sim_.upperFloors().whyNotMarkRemove(cell, planned);
            } else {
                spot.whyNot = tool == BuildTool::AddWindow ? windows.whyNotMark(cell, construction) : windows.whyNotRemove(cell);
            }
            out.plannable += spot.whyNot.empty() ? 1 : 0;
            out.spots.push_back(std::move(spot));
        }
        return out;
    }
    const DefId def = defs.idOf(item.floor ? "Terrain" : "Things", defName);
    const DefId stuffId = stuff.empty() ? DefId{} : defs.idOf("Things", stuff);
    if (!stuff.empty() && !stuffId.valid()) {
        out.whyNot = "no such material";
        return out;
    }
    if (!construction.stuffFits(def, stuffId)) {
        out.whyNot = item.needsStuff ? "it can't be made of that" : "it is not made of anything";
        return out;
    }
    const CellRect footprint = footprintRect(CellPos{0, 0, 0}, item.sizeX, item.sizeY, rot);
    std::set<std::pair<int, int>> taken;  // cells of the spots planned so far in this drag
    std::vector<PlannedSpot> run = item.floor ? std::vector<PlannedSpot>{}
                                              : pipeRun(defName, dragCells(from, to, shape, footprint.sizeX, footprint.sizeY));
    if (item.floor) {
        for (const CellPos cell : dragCells(from, to, shape, footprint.sizeX, footprint.sizeY)) {
            run.push_back(PlannedSpot{cell, {}, {}, -1});
        }
    }
    std::map<std::string, int> planned;  // by defName
    for (PlannedSpot& spot : run) {
        const CellPos cell = spot.cell;
        const DefId laid = spot.defName.empty() ? def : defs.idOf("Things", spot.defName);
        const Rot4 way = spot.turn < 0 ? rot : static_cast<Rot4>(spot.turn);
        // A footprint dragged the negative way grows back towards the drag's start, so it covers the cursor.
        CellPos origin = cell;
        if (to.x < from.x && footprint.sizeX > 1) {
            origin.x -= footprint.sizeX - 1;
        }
        if (to.y < from.y && footprint.sizeY > 1) {
            origin.y -= footprint.sizeY - 1;
        }
        spot.cell = origin;
        spot.whyNot = item.floor ? construction.whyNotFloorPlan(def, stuffId, origin) : construction.whyNotBlueprint(laid, stuffId, origin, way);
        const CellRect rect = footprintRect(origin, item.sizeX, item.sizeY, rot);
        for (int y = rect.minY; spot.whyNot.empty() && y < rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                if (taken.count({x, y}) != 0) {
                    spot.whyNot = "it overlaps another plan of this order";
                    break;
                }
            }
        }
        if (spot.whyNot.empty()) {
            for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
                for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                    taken.insert({x, y});
                }
            }
            ++out.plannable;
            ++planned[item.floor ? defName : defs.get(laid).defName()];
        }
        out.spots.push_back(std::move(spot));
    }
    planned.try_emplace(defName, 0);
    for (const auto& [laidName, number] : planned) {
        const DefId laid = laidName == defName ? def : defs.idOf("Things", laidName);
        for (const Construction::Cost& cost : construction.costOf(laid, stuffId)) {
            const std::string& name = defs.get(cost.item).defName();
            const auto line = std::find_if(out.cost.begin(), out.cost.end(), [&](const BuildCostLine& l) { return l.defName == name; });
            if (line != out.cost.end()) {
                line->needed += cost.count * number;
            } else {
                out.cost.push_back(BuildCostLine{name, buildPlanCapital(defs.get(cost.item).label()), cost.count * number, onMap(cost.item)});
            }
        }
    }
    return out;
}

std::vector<Command> BuildPlanner::commands(const BuildPreview& preview, const std::string& defName, const std::string& stuff,
                                            Rot4 rot) {
    std::vector<Command> out;
    if (!preview.whyNot.empty()) {
        return out;
    }
    for (const PlannedSpot& spot : preview.spots) {
        if (spot.whyNot.empty()) {
            out.push_back(PlaceBlueprintCommand{spot.defName.empty() ? defName : spot.defName, stuff, spot.cell,
                                                spot.turn < 0 ? rot : static_cast<Rot4>(spot.turn)});
        }
    }
    return out;
}

}  // namespace colony
