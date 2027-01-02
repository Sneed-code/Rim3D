#include "ColonySim/Construction.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Map.h"
#include "ColonySim/Fishing.h"
#include "ColonySim/Oil.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Things.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Towns.h"
#include "ColonySim/UpperFloors.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <utility>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

// How far from a building (in cells, rings around its middle) things pushed out of the way or
// given back are looked for room.
constexpr int kConstructionDropRadius = 12;
// How far the rock of a floating top may rise under one thing built, and between things built side by side for them to stand
// on one level (ours: a wall's lower courses).
constexpr float kConstructionTopStepM = 2.0f;

constexpr const char* kConstructionSkill = "Construction";

uint64_t constructionCellKey(CellPos c) {
    return (static_cast<uint64_t>(static_cast<uint32_t>(c.level)) << 48) |
           (static_cast<uint64_t>(static_cast<uint32_t>(c.y) & 0xFFFFFFu) << 24) |
           static_cast<uint64_t>(static_cast<uint32_t>(c.x) & 0xFFFFFFu);
}

// A building that can't be stood in (a wall, a bench, a shelf) blocks a work spot; a chair or a floor doesn't.
bool constructionBlocksSpot(const Def& d) {
    if (d.text("thingClass") == "Building_Door") {
        return false;  // walked through
    }
    const std::string pass = d.text("passability");
    return pass == "Impassable" || pass == "PassThroughOnly";
}

float constructionDistSq(CellPos a, CellPos b) {
    return levelDistSq(static_cast<float>(b.x - a.x), static_cast<float>(b.y - a.y), b.level - a.level);
}

std::string constructionCellText(CellPos c) {
    return "(" + std::to_string(c.x) + ", " + std::to_string(c.y) + ")";
}

Position constructionRectCentre(const CellRect& rect) {
    return Position{static_cast<float>(rect.minX) + 0.5f * static_cast<float>(rect.sizeX),
                    static_cast<float>(rect.minY) + 0.5f * static_cast<float>(rect.sizeY), rect.level};
}

// The cells of the square ring at Chebyshev distance `r` around (cx, cy), in row order; r = 0 is
// the cell itself.
void constructionRing(int cx, int cy, int r, int level, std::vector<CellPos>& out) {
    out.clear();
    for (int y = cy - r; y <= cy + r; ++y) {
        for (int x = cx - r; x <= cx + r; ++x) {
            if (std::abs(x - cx) == r || std::abs(y - cy) == r) {
                out.push_back(CellPos{x, y, level});
            }
        }
    }
}

}  // namespace

bool ConstructionSite::hasAllMaterials() const {
    return std::all_of(materials.begin(), materials.end(), [](const MaterialCount& m) { return m.have >= m.needed; });
}

int ConstructionSite::materialsNeeded() const {
    int total = 0;
    for (const MaterialCount& m : materials) {
        total += m.needed;
    }
    return total;
}

int ConstructionSite::materialsHave() const {
    int total = 0;
    for (const MaterialCount& m : materials) {
        total += std::min(m.have, m.needed);
    }
    return total;
}

Construction::Construction(Map& map, Things& things, Plants& plants, const DefDatabase& defs, Rng& rng,
                           std::vector<Event>& events)
    : map_(map), things_(things), plants_(plants), defs_(defs), rng_(rng), events_(events) {
    if (const Def* rules = defs_.find("Rules", "ConstructionRules")) {
        numbers_.buildWorkPerSecond = rules->number("buildWorkPerSecond", numbers_.buildWorkPerSecond);
        numbers_.deconstructWorkPerSecond = rules->number("deconstructWorkPerSecond", numbers_.deconstructWorkPerSecond);
        numbers_.deconstructWorkMin = rules->number("deconstructWorkMin", numbers_.deconstructWorkMin);
        numbers_.deconstructWorkMax = rules->number("deconstructWorkMax", numbers_.deconstructWorkMax);
        numbers_.deconstructRefundFactor = rules->number("deconstructRefundFactor", numbers_.deconstructRefundFactor);
        numbers_.killLeaveFactor = rules->number("killLeaveFactor", numbers_.killLeaveFactor);
        numbers_.skillSpeedBase = rules->number("skillSpeedBase", numbers_.skillSpeedBase);
        numbers_.skillSpeedPerLevel = rules->number("skillSpeedPerLevel", numbers_.skillSpeedPerLevel);
        numbers_.defaultSkillLevel = static_cast<int>(rules->integer("defaultSkillLevel", numbers_.defaultSkillLevel));
        numbers_.removeFloorWork = rules->number("removeFloorWork", numbers_.removeFloorWork);
        numbers_.earthWorkPerUnit = rules->number("earthWorkPerUnit", numbers_.earthWorkPerUnit);
        numbers_.betweenWallsCells = static_cast<int>(rules->integer("betweenWallsCells", numbers_.betweenWallsCells));
        numbers_.earthMaxM = rules->number("earthMaxM", numbers_.earthMaxM);
        numbers_.maxBuilders = static_cast<int>(rules->integer("maxBuilders", numbers_.maxBuilders));
        numbers_.moveOnTimes = static_cast<int>(rules->integer("moveOnTimes", numbers_.moveOnTimes));
        numbers_.pocketCells = static_cast<int>(rules->integer("pocketCells", numbers_.pocketCells));
    }
    frameShare_.assign(defs_.size(), 1.0f);
    glazing_.resize(defs_.size());
    for (size_t i = 0; i < defs_.size(); ++i) {
        const Def& d = defs_.get(DefId{static_cast<uint32_t>(i)});
        if (d.kind() != "Things" || !d.has("building.phases")) {
            continue;
        }
        frameShare_[i] = static_cast<float>(std::clamp(d.number("building.phases.frameShare", 0.5), 0.05, 0.95));
        for (size_t k = 0; k < d.count("building.phases.glazing"); ++k) {
            const DefId item = defs_.idOf("Things", d.textAt("building.phases.glazing", k));
            if (item.valid()) {
                glazing_[i].push_back(item);
            }
        }
    }
}

float Construction::frameShare(DefId def) const {
    return def.valid() && def.value < frameShare_.size() ? frameShare_[def.value] : 1.0f;
}

bool Construction::isGlazingMaterial(DefId def, DefId item) const {
    if (!def.valid() || def.value >= glazing_.size()) {
        return false;
    }
    const std::vector<DefId>& g = glazing_[def.value];
    return std::find(g.begin(), g.end(), item) != g.end();
}

float Construction::workCap(const ConstructionSite& site, DefId def) const {
    if (site.hasAllMaterials()) {
        return site.workTotal;
    }
    const float share = frameShare(def);
    if (share >= 1.0f) {
        return 0.0f;
    }
    for (const MaterialCount& m : site.materials) {
        if (m.have < m.needed && !isGlazingMaterial(def, m.item)) {
            return 0.0f;
        }
    }
    return site.workTotal * share;
}

bool Construction::canWork(const ConstructionSite& site, DefId def) const {
    if (site.stage != ConstructionStage::Frame) {
        return false;
    }
    return site.hasAllMaterials() || site.workDone < workCap(site, def);
}

bool Construction::framing(const ConstructionSite& site, DefId def) const {
    const float share = frameShare(def);
    return share < 1.0f && site.workDone < site.workTotal * share;
}

// ---- Costs ----------------------------------------------------------------------------------

bool Construction::buildable(DefId def) const {
    if (!def.valid() || def.value >= defs_.size()) {
        return false;
    }
    const Def& d = defs_.get(def);
    return d.kind() == "Things" && d.text("category") == "Building" && (theirs_ || d.has("stats.workToBuild"));
}

bool Construction::stuffFits(DefId def, DefId stuff) const {
    const Def& d = defs_.get(def);
    if (d.count("stuffCategories") == 0) {
        return !stuff.valid();
    }
    if (!stuff.valid() || stuff.value >= defs_.size()) {
        return false;
    }
    const Def& s = defs_.get(stuff);
    if (s.kind() != "Things") {
        return false;
    }
    // Only these stuffs (sneed 2026-12-07: "ladders are steel or wood only").
    if (const size_t only = d.count("building.stuffOnly"); only > 0) {
        bool listed = false;
        for (size_t i = 0; i < only; ++i) {
            listed = listed || d.textAt("building.stuffOnly", i) == s.defName();
        }
        if (!listed) {
            return false;
        }
    }
    for (size_t i = 0; i < d.count("stuffCategories"); ++i) {
        const std::string wanted = d.textAt("stuffCategories", i);
        for (size_t j = 0; j < s.count("stuffProps.categories"); ++j) {
            if (s.textAt("stuffProps.categories", j) == wanted) {
                return true;
            }
        }
    }
    return false;
}

std::vector<Construction::Cost> Construction::costOf(DefId def, DefId stuff) const {
    std::vector<Cost> costs;
    const auto add = [&costs](DefId item, int count) {
        if (!item.valid() || count <= 0) {
            return;
        }
        for (Cost& c : costs) {
            if (c.item == item) {
                c.count += count;
                return;
            }
        }
        costs.push_back(Cost{item, count});
    };
    const Def& d = defs_.get(def);
    for (const std::string& key : d.keys("costs")) {
        add(defs_.idOf("Things", key), static_cast<int>(d.integer(("costs." + key).c_str())));
    }
    if (stuff.valid()) {
        add(stuff, static_cast<int>(d.integer("costStuffCount")));
    }
    return costs;
}

bool Construction::isArt(DefId def) const {
    return def.valid() && def.value < defs_.size() && defs_.get(def).flag("building.art");
}

float Construction::workToBuild(DefId def, DefId stuff) const {
    const Def& d = defs_.get(def);
    double work = d.number("stats.workToBuild");
    if (stuff.valid()) {
        work *= defs_.get(stuff).number(isArt(def) ? "stuffProps.statFactors.workToMake" : "stuffProps.statFactors.workToBuild", 1.0);
    }
    return static_cast<float>(work);
}

int Construction::maxHitPoints(DefId def, DefId stuff) const {
    const Def& d = defs_.get(def);
    if (!d.has("stats.maxHitPoints")) {
        return 0;
    }
    double hp = d.number("stats.maxHitPoints");
    if (stuff.valid()) {
        hp *= defs_.get(stuff).number("stuffProps.statFactors.maxHitPoints", 1.0);
    }
    return std::max(1, static_cast<int>(std::lround(hp)));
}

int Construction::stackLimit(DefId def) const {
    return std::max(1, static_cast<int>(defs_.get(def).integer("stackLimit", 1)));
}

// ---- Sites ----------------------------------------------------------------------------------

Entity Construction::buildingSiteAt(CellPos cell) const {
    const auto it = siteAt_.find(constructionCellKey(cell));
    if (it == siteAt_.end()) {
        return kNoEntity;
    }
    // A site destroyed some other way (the dev command) leaves its cells behind in the index.
    const entt::registry& reg = things_.registry();
    return reg.valid(it->second) && reg.all_of<ConstructionSite>(it->second) ? it->second : kNoEntity;
}

Entity Construction::floorSiteAt(CellPos cell) const {
    const auto it = floorSiteAt_.find(constructionCellKey(cell));
    if (it == floorSiteAt_.end()) {
        return kNoEntity;
    }
    const entt::registry& reg = things_.registry();
    return reg.valid(it->second) && reg.all_of<ConstructionSite>(it->second) ? it->second : kNoEntity;
}

Entity Construction::siteAt(CellPos cell) const {
    const Entity building = buildingSiteAt(cell);
    return building != kNoEntity ? building : floorSiteAt(cell);
}

bool Construction::waitingForFloorRemoval(Entity site) const {
    const entt::registry& reg = things_.registry();
    const ConstructionSite* s = reg.valid(site) ? reg.try_get<ConstructionSite>(site) : nullptr;
    if (s == nullptr || !s->floor.valid() || floors_ == nullptr) {
        return false;
    }
    const DefId laid = floors_->at(s->origin);
    return laid.valid() && (laid != s->floor || floors_->stuffAt(s->origin) != s->stuff);
}

bool Construction::replacesStuff(DefId def, DefId stuff, Entity old) const {
    const entt::registry& reg = things_.registry();
    if (!def.valid() || !stuff.valid() || !reg.valid(old) || !reg.all_of<Thing>(old) || reg.get<Thing>(old).def != def) {
        return false;
    }
    const Def& d = defs_.get(def);
    const bool structure = d.flag("building.isPlaceOverableWall") || d.text("thingClass") == "Building_Door" || d.flag("building.fence");
    if (!structure) {
        return false;
    }
    DefId oldStuff;
    if (const BuiltOf* built = reg.try_get<BuiltOf>(old)) {
        oldStuff = built->stuff;
    } else if (const ConstructionSite* site = reg.try_get<ConstructionSite>(old)) {
        oldStuff = site->stuff;
    }
    return oldStuff.valid() && oldStuff != stuff;
}

void Construction::indexSite(Entity site, bool add) {
    ++siteChanges_;
    const ConstructionSite& s = things_.registry().get<ConstructionSite>(site);
    const CellRect rect = s.rect();
    auto& index = s.floor.valid() ? floorSiteAt_ : siteAt_;
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            const uint64_t key = constructionCellKey(CellPos{x, y, rect.level});
            if (add) {
                index[key] = site;
            } else {
                const auto it = index.find(key);
                if (it != index.end() && it->second == site) {
                    index.erase(it);
                }
            }
        }
    }
}

DefId Construction::ceilingStuffFor(DefId stuff) const {
    const DefId ceiling = defs_.idOf("Things", "UpperFloor");
    return stuff.valid() && stuffFits(ceiling, stuff) ? stuff : defs_.idOf("Things", "WoodLog");
}

bool Construction::roofCeilingPlannable(CellPos c, DefId roofStuff) const {
    const DefId ceiling = defs_.idOf("Things", "UpperFloor");
    if (!ceiling.valid() || !map_.inBounds(c) || c.level < 1) {
        return false;
    }
    if (const Entity planned = buildingSiteAt(c); planned != kNoEntity) {
        return isUpperFloor(things_.registry().get<Thing>(planned).def);  // its ceiling is planned already
    }
    return whyNotBlueprint(ceiling, ceilingStuffFor(roofStuff), c, Rot4::North).empty();
}

namespace {
constexpr size_t kCeilingRoomCells = 4096;  // a "room" bigger than this is open ground (64 x 64)
}

bool Construction::ceilingHolderAt(CellPos c) const {
    if (!map_.inBounds(c)) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    if (const Entity built = map_.buildingAt(c); built != kNoEntity && reg.valid(built) && reg.all_of<Thing>(built) &&
                                                 defs_.get(reg.get<Thing>(built).def).flag("building.holdsRoof")) {
        return true;
    }
    const Entity site = buildingSiteAt(c);
    if (site != kNoEntity && defs_.get(reg.get<Thing>(site).def).flag("building.holdsRoof")) {
        return true;
    }
    // A wall upstairs still waiting for its floor (a pre-made blueprint's) holds the ceiling planned over it too.
    for (const DeferredPlan& plan : deferred_) {
        if (plan.cell == c && defs_.get(plan.def).flag("building.holdsRoof")) {
            return true;
        }
    }
    return false;
}

bool Construction::ceilingRingAt(CellPos c) const {
    return ceilingHolderAt(c) || map_.passage(c) == Passage::Blocked;
}

std::vector<CellPos> Construction::ceilingRoomFrom(CellPos start) const {
    std::vector<CellPos> room;
    if (!map_.inBounds(start) || ceilingRingAt(start)) {
        return room;
    }
    std::unordered_map<uint64_t, bool> seen;
    room.push_back(start);
    seen[constructionCellKey(start)] = true;
    for (size_t i = 0; i < room.size(); ++i) {
        const CellPos c = room[i];
        constexpr int kDx[4] = {1, -1, 0, 0};
        constexpr int kDy[4] = {0, 0, 1, -1};
        for (int k = 0; k < 4; ++k) {
            const CellPos n{c.x + kDx[k], c.y + kDy[k], c.level};
            if (!map_.inBounds(n)) {
                return {};  // out to the edge of the map: not closed in
            }
            if (seen.count(constructionCellKey(n)) != 0 || ceilingRingAt(n)) {
                continue;
            }
            if (room.size() >= kCeilingRoomCells) {
                return {};
            }
            seen[constructionCellKey(n)] = true;
            room.push_back(n);
        }
    }
    return room;
}

bool Construction::ceilingOverWalls(CellPos below) const {
    if (!map_.inBounds(below)) {
        return false;
    }
    if (ceilingHolderAt(below)) {
        return true;
    }
    const uint64_t stamp = map_.buildingChanges() * 0x9E3779B97F4A7C15ull ^ siteChanges_ * 0xC2B2AE3D27D4EB4Full ^
                           map_.rockChanges() * 0x165667B19E3779F9ull ^ map_.earthChanges() * 0x27D4EB2F165667C5ull ^
                           map_.upperFloorChanges();
    if (stamp != enclosedStamp_) {
        enclosedCache_.clear();
        enclosedStamp_ = stamp;
    }
    if (const auto it = enclosedCache_.find(constructionCellKey(below)); it != enclosedCache_.end()) {
        return it->second;
    }
    if (map_.passage(below) == Passage::Blocked) {
        return false;  // inside rock or a machine: not a wall's top
    }
    const std::vector<CellPos> room = ceilingRoomFrom(below);
    if (room.empty()) {
        enclosedCache_[constructionCellKey(below)] = false;
        return false;
    }
    for (const CellPos& c : room) {
        enclosedCache_[constructionCellKey(c)] = true;
    }
    return true;
}

int Construction::planCeilingsAround(CellPos wall, DefId stuff) {
    const DefId ceiling = defs_.idOf("Things", "UpperFloor");
    if (!ceiling.valid() || upperFloors_ == nullptr || !map_.inBounds(wall) || wall.level + 1 >= Map::kLevels) {
        return 0;
    }
    // Every closed room beside the wall (a dividing wall can close two), then the ring of walls round each.
    std::vector<CellPos> cells;
    std::unordered_map<uint64_t, bool> taken;
    const auto add = [&](CellPos c) {
        if (taken.emplace(constructionCellKey(c), true).second) {
            cells.push_back(c);
        }
    };
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const CellPos start{wall.x + dx, wall.y + dy, wall.level};
            if (taken.count(constructionCellKey(start)) != 0) {
                continue;
            }
            const std::vector<CellPos> room = ceilingRoomFrom(start);
            for (const CellPos& c : room) {
                add(c);
            }
            for (const CellPos& c : room) {
                for (int ny = -1; ny <= 1; ++ny) {
                    for (int nx = -1; nx <= 1; ++nx) {
                        const CellPos n{c.x + nx, c.y + ny, c.level};
                        if (ceilingHolderAt(n)) {
                            add(n);
                        }
                    }
                }
            }
        }
    }
    std::sort(cells.begin(), cells.end(), [](const CellPos& a, const CellPos& b) { return a.y != b.y ? a.y < b.y : a.x < b.x; });
    const DefId use = ceilingStuffFor(stuff);
    int planned = 0;
    for (const CellPos& c : cells) {
        const CellPos up{c.x, c.y, c.level + 1};
        if (map_.upperFloor(up) || buildingSiteAt(up) != kNoEntity) {
            continue;
        }
        std::string ignored;
        if (whyNotBlueprint(ceiling, use, up, Rot4::North).empty() && placeBlueprint(ceiling, use, up, Rot4::North, ignored) != kNoEntity) {
            ++planned;
        }
    }
    return planned;
}

bool Construction::isUpperFloor(DefId def) const {
    return def.valid() && def.value < defs_.size() && defs_.get(def).flag("building.upperFloor");
}

bool Construction::waitingForSupport(Entity site) const {
    const entt::registry& reg = things_.registry();
    const ConstructionSite* s = reg.valid(site) ? reg.try_get<ConstructionSite>(site) : nullptr;
    if (s == nullptr) {
        return false;
    }
    const DefId def = reg.get<Thing>(site).def;
    if (stackedWall(def, s->origin)) {
        // Bottom up, a storey at a time; over a door too.
        return !finishedWallAt(CellPos{s->origin.x, s->origin.y, s->origin.level - 1}) && !buildingFitsCell(map_, defs_.get(def), s->origin);
    }
    if (upperFloors_ == nullptr) {
        return false;
    }
    if (isUpperFloor(def)) {
        return !upperFloors_->supported(s->origin);
    }
    // A wall, column or door upstairs waits until it would be held (structure-support.md).
    if (s->origin.level > 0 && s->origin.level < Map::kLevels && def.valid() && defs_.get(def).flag("building.holdsRoof")) {
        const Rooms& rooms = upperFloors_->rooms();
        return rooms.plannedSpan(s->origin) > rooms.numbers().structureSpanCells;
    }
    return false;
}

bool Construction::isWallDef(DefId def) const {
    if (!def.valid() || def.value >= defs_.size()) {
        return false;
    }
    const Def& d = defs_.get(def);
    return d.flag("building.holdsRoof") && d.has("visual.link") && d.text("passability") == "Impassable";
}

bool Construction::stackedWall(DefId def, CellPos c) const {
    return c.level >= 1 && c.level < Map::kLevels && map_.inBounds(c) && map_.terrain(c) == Terrain::Air && isWallDef(def);
}

bool Construction::finishedWallAt(CellPos c) const {
    if (!map_.inBounds(c)) {
        return false;
    }
    const Entity b = map_.buildingAt(c);
    const entt::registry& reg = things_.registry();
    return b != kNoEntity && !reg.all_of<ConstructionSite>(b) && isWallDef(reg.get<Thing>(b).def);
}

namespace {
// The supports a stacked wall at `target` can be built from, nearest first: the four finished storeys beside it whose top
// is free, then the one under it.
int constructionWallSupports(const Construction& c, const Map& map, CellPos target, CellPos out[5]) {
    int n = 0;
    static constexpr int kDx[4] = {1, -1, 0, 0};
    static constexpr int kDy[4] = {0, 0, 1, -1};
    for (int i = 0; i < 4; ++i) {
        const CellPos s{target.x + kDx[i], target.y + kDy[i], target.level - 1};
        const CellPos top{s.x, s.y, target.level};
        if (c.finishedWallAt(s) && map.inBounds(top) && map.buildingAt(top) == kNoEntity) {
            out[n++] = s;
        }
    }
    const CellPos under{target.x, target.y, target.level - 1};
    if (c.finishedWallAt(under)) {
        out[n++] = under;
    }
    return n;
}

// The level a wall column stands on: down through finished walls from `s`.
int constructionColumnFoot(const Construction& c, CellPos s) {
    while (s.level > 0 && c.finishedWallAt(CellPos{s.x, s.y, s.level - 1})) {
        --s.level;
    }
    return s.level;
}
}  // namespace

bool Construction::wallTopWorkCell(CellPos target, CellPos from, CellPos& out) const {
    CellPos supports[5];
    const int count = constructionWallSupports(*this, map_, target, supports);
    bool found = false;
    float best = 0.0f;
    for (int i = 0; i < count; ++i) {
        const int foot = constructionColumnFoot(*this, supports[i]);
        static constexpr int kDx[4] = {1, -1, 0, 0};
        static constexpr int kDy[4] = {0, 0, 1, -1};
        for (int k = 0; k < 4; ++k) {
            const CellPos c{supports[i].x + kDx[k], supports[i].y + kDy[k], foot};
            if (!map_.inBounds(c) || !map_.walkable(c) || buildingSiteAt(c) != kNoEntity || !map_.regions().canReach(from, c)) {
                continue;
            }
            const float dx = static_cast<float>(c.x - from.x);
            const float dy = static_cast<float>(c.y - from.y);
            // The wall's own top under it only when no storey beside it will do (sneed: "climb on the top of the wall
            // adjacent and finish it").
            const float dist = levelDistSq(dx, dy, c.level - from.level) + (supports[i].x == target.x && supports[i].y == target.y ? 1.0e6f : 0.0f);
            if (!found || dist < best) {
                found = true;
                best = dist;
                out = c;
            }
        }
    }
    return found;
}

bool Construction::wallTopPerch(CellPos target, CellPos stand, CellPos& perch) const {
    CellPos supports[5];
    const int count = constructionWallSupports(*this, map_, target, supports);
    for (int i = 0; i < count; ++i) {
        const int foot = constructionColumnFoot(*this, supports[i]);
        if (stand.level == foot && std::abs(stand.x - supports[i].x) + std::abs(stand.y - supports[i].y) == 1) {
            perch = CellPos{supports[i].x, supports[i].y, target.level};
            return true;
        }
    }
    return false;
}

bool Construction::ceilingComing(CellPos c) const {
    if (c.level < 1 || !map_.inBounds(c)) {
        return false;
    }
    if (map_.upperFloor(c)) {
        return true;
    }
    const Entity plan = buildingSiteAt(c);
    return plan != kNoEntity && isUpperFloor(things_.registry().get<Thing>(plan).def);
}

CellRect Construction::deferredRect(const DeferredPlan& plan) const {
    const Def& d = defs_.get(plan.def);
    return footprintRect(plan.cell, std::max(1, static_cast<int>(d.numberAt("size", 0, 1.0))),
                         std::max(1, static_cast<int>(d.numberAt("size", 1, 1.0))), plan.rot);
}

bool Construction::deferredAt(CellPos c) const {
    for (const DeferredPlan& plan : deferred_) {
        if (plan.cell.level == c.level && deferredRect(plan).contains(c)) {
            return true;
        }
    }
    return false;
}

std::string Construction::whyNotInBlueprint(DefId def, DefId stuff, CellPos cell, Rot4 rot, bool ownGround) const {
    assumeAll_ = true;
    assumeLevel_ = ownGround;
    const std::string why = whyNotBlueprint(def, stuff, cell, rot);
    assumeAll_ = false;
    assumeLevel_ = false;
    return why;
}

void Construction::stepDeferred() {
    if (deferred_.empty()) {
        return;
    }
    const uint64_t stamp = map_.upperFloorChanges() * 0x9E3779B97F4A7C15ull ^ siteChanges_;
    if (stamp == deferredStamp_) {
        return;
    }
    deferredStamp_ = stamp;
    std::vector<DeferredPlan> keep;
    std::vector<DeferredPlan> ready;
    for (const DeferredPlan& plan : deferred_) {
        const bool hung = defs_.get(plan.def).flag("building.hangsFromCeiling", false);
        const CellRect rect = deferredRect(plan);
        bool floored = true;
        bool coming = true;
        for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                const CellPos c{x, y, rect.level};
                const CellPos over{x, y, rect.level + 1};
                floored = floored && (rect.level == 0 || map_.upperFloor(c)) && (!hung || map_.upperFloor(over) || map_.roof(c) != Roof::None);
                coming = coming && (rect.level == 0 || ceilingComing(c)) && (!hung || ceilingComing(over) || map_.roof(c) != Roof::None);
            }
        }
        if (const CellPos spot = workSpotOf(rect, plan.rot); rect.level > 0 && hasWorkSpot(plan.def)) {
            floored = floored && (map_.upperFloor(spot) || !ceilingComing(spot));  // where somebody works at it too
        }
        if (floored) {
            ready.push_back(plan);
        } else if (coming) {
            keep.push_back(plan);
        }  // else its ceiling plan was cancelled: so is it
    }
    if (keep.size() != deferred_.size()) {
        ++siteChanges_;
    }
    deferred_ = std::move(keep);
    for (const DeferredPlan& plan : ready) {
        std::string error;
        placeBlueprint(plan.def, plan.stuff, plan.cell, plan.rot, error);  // refused now: dropped
    }
}

bool Construction::isFloorPlan(Entity site) const {
    const entt::registry& reg = things_.registry();
    const ConstructionSite* s = reg.valid(site) ? reg.try_get<ConstructionSite>(site) : nullptr;
    return s != nullptr && s->floor.valid();
}

std::string Construction::whyNotFloorPlan(DefId floor, DefId stuff, CellPos cell) const {
    const DefId planDef = defs_.idOf("Things", "FloorPlan");
    if (floors_ == nullptr || !planDef.valid() || !floors_->isFloorDef(floor)) {
        return "that isn't a floor that can be laid";
    }
    const Def& d = defs_.get(floor);
    if (d.count("costs") == 0 && !d.has("costStuffCount") && !d.flag("smoothedFromRoughStone")) {
        return "that floor is only found on roads";  // packed dirt, broken asphalt (docs/design/roads-bridges.md)
    }
    if (!stuffFits(floor, stuff)) {
        return d.count("stuffCategories") == 0 ? "that floor is not made of anything" : "that floor can't be made of that";
    }
    if (!map_.surface(cell) || !plants_.topTreeCells(cell).empty() || !map_.groundBuildable(cell, false) || map_.hasDeck(cell)) {
        return "can't lay a floor on " + constructionCellText(cell);
    }
    if (floors_->at(cell) == floor && floors_->stuffAt(cell) == stuff) {
        return "that floor is laid at " + constructionCellText(cell) + " already";
    }
    // Under a wall, a door or furniture too (sneed 2026-12-07): a builder lays it from beside the cell. Another floor's
    // plan there is replaced (placeFloorPlan), the same one is there already.
    if (const Entity planned = floorSiteAt(cell); planned != kNoEntity) {
        const ConstructionSite& old = things_.registry().get<ConstructionSite>(planned);
        if (old.floor == floor && old.stuff == stuff) {
            return "that floor is already planned at " + constructionCellText(cell);
        }
    }
    return {};
}

Entity Construction::placeFloorPlan(DefId floor, DefId stuff, CellPos cell, std::string& error) {
    error = whyNotFloorPlan(floor, stuff, cell);
    if (!error.empty()) {
        return kNoEntity;
    }
    const DefId planDef = defs_.idOf("Things", "FloorPlan");
    const Def& d = defs_.get(floor);
    if (const Entity old = floorSiteAt(cell); old != kNoEntity) {
        // Another floor planned here: the new plan takes its place (what was brought to it is put down beside it).
        std::string ignored;
        cancel(old, ignored);
    }
    if (map_.buildingAt(cell) == kNoEntity && buildingSiteAt(cell) == kNoEntity) {
        map_.planGround(CellRect{cell.x, cell.y, 1, 1, cell.level});  // a floor lies flat, dug when work starts (docs/design/earthworks.md)
    }  // a floor lies flat, dug when work starts (docs/design/earthworks.md)

    ConstructionSite site;
    site.stuff = stuff;
    site.origin = cell;
    site.floor = floor;
    for (const Cost& cost : costOf(floor, stuff)) {
        site.materials.push_back(MaterialCount{cost.item, cost.count, 0});
    }
    double work = d.number("workToBuild", 1.0);
    if (stuff.valid()) {
        work *= defs_.get(stuff).number("stuffProps.statFactors.workToBuild", 1.0);
    }
    site.workTotal = static_cast<float>(work);

    entt::registry& reg = things_.registry();
    const Entity e = reg.create();
    reg.emplace<Thing>(e, Thing{planDef, ThingCategory::Building});
    reg.emplace<Position>(e, constructionRectCentre(site.rect()));
    reg.emplace<ConstructionSite>(e, std::move(site));
    indexSite(e, true);

    Event event;
    event.type = EventType::ThingSpawned;
    event.thing = e;
    event.def = planDef;
    event.cell = cell;
    events_.push_back(std::move(event));
    return e;
}

std::string Construction::whyNotWorkSpot(DefId def, const CellRect& rect, Rot4 rot) const {
    const entt::registry& reg = things_.registry();
    const Def& d = defs_.get(def);
    // Its own work spot must be a cell a pawn can stand on, with nothing in the way planned there either.
    if (hasWorkSpot(def)) {
        const CellPos spot = workSpotOf(rect, rot);
        const bool floorComing = assumeFloors_ && ceilingComing(spot) && !map_.upperFloor(spot);
        bool blocked = !map_.inBounds(spot) || (!map_.walkable(spot) && !floorComing);
        if (!blocked && !floorComing) {
            const Entity planned = siteAt(spot);
            blocked = planned != kNoEntity && !isFloorPlan(planned) && constructionBlocksSpot(defs_.get(reg.get<Thing>(planned).def));
        }
        if (blocked) {
            return "its work spot (" + constructionCellText(spot) + ") must be free to stand on";
        }
    }
    // Nothing that blocks standing goes on another bench's work spot (built or planned).
    if (!constructionBlocksSpot(d)) {
        return {};
    }
    std::string why;
    const auto test = [&](Entity other, DefId otherDef, const CellRect& otherRect, Rot4 otherRot) {
        if (!why.empty() || !hasWorkSpot(otherDef) || otherRect.level != rect.level) {
            return;
        }
        // Only benches near enough for their spot to fall in the rect.
        if (otherRect.minX > rect.minX + rect.sizeX + 1 || otherRect.minX + otherRect.sizeX < rect.minX - 1 ||
            otherRect.minY > rect.minY + rect.sizeY + 1 || otherRect.minY + otherRect.sizeY < rect.minY - 1) {
            return;
        }
        if (rect.contains(workSpotOf(otherRect, otherRot)) && other != kNoEntity) {
            why = "that would block the work spot of the " + defs_.get(otherDef).label();
        }
    };
    reg.view<const Thing, const Footprint>().each([&](Entity e, const Thing& thing, const Footprint& fp) {
        test(e, thing.def, fp.rect(), fp.rotation);
    });
    reg.view<const Thing, const ConstructionSite>().each([&](Entity e, const Thing& thing, const ConstructionSite& site) {
        if (!site.floor.valid()) {
            test(e, thing.def, site.rect(), site.rotation);
        }
    });
    return why;
}

std::vector<CellPos> Construction::mountWallCells(const CellRect& rect, Rot4 rot) {
    // Buildings face their front out of the footprint's high side when turned North (workSpotOf), so the wall is on the
    // low side: south of it facing North, north facing South, west facing East, east facing West.
    std::vector<CellPos> out;
    const int maxX = rect.minX + rect.sizeX - 1;
    const int maxY = rect.minY + rect.sizeY - 1;
    switch (rot) {
        case Rot4::North:
            for (int x = rect.minX; x <= maxX; ++x) out.push_back(CellPos{x, rect.minY - 1, rect.level});
            break;
        case Rot4::South:
            for (int x = rect.minX; x <= maxX; ++x) out.push_back(CellPos{x, maxY + 1, rect.level});
            break;
        case Rot4::East:
            for (int y = rect.minY; y <= maxY; ++y) out.push_back(CellPos{rect.minX - 1, y, rect.level});
            break;
        case Rot4::West:
            for (int y = rect.minY; y <= maxY; ++y) out.push_back(CellPos{maxX + 1, y, rect.level});
            break;
    }
    return out;
}

std::string Construction::whyNotMounted(const Def& d, const CellRect& rect, Rot4 rot) const {
    if (d.flag("building.wallMounted", false) && !assumeAll_) {
        for (const CellPos& wall : mountWallCells(rect, rot)) {
            bool solid = map_.inBounds(wall) && map_.passage(wall) == Passage::Blocked;  // a wall, rock or blocking building
            if (const Entity planned = map_.inBounds(wall) && !solid ? buildingSiteAt(wall) : kNoEntity; planned != kNoEntity) {
                solid = defs_.get(things_.registry().get<Thing>(planned).def).text("passability") == "Impassable";
            }
            if (!solid) {
                return "it hangs on a wall (" + constructionCellText(wall) + " has none behind it)";
            }
        }
    }
    if (d.flag("building.hangsFromCeiling", false)) {
        for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                const CellPos c{x, y, rect.level};
                if (assumeAll_ || (assumeFloors_ && ceilingComing(CellPos{x, y, rect.level + 1}))) {
                    continue;  // its ceiling is planned: it waits for it
                }
                if (!map_.inBounds(c) || (map_.roof(c) == Roof::None && !map_.floorAbove(c))) {
                    return "it hangs from a ceiling or roof (" + constructionCellText(c) + " is open to the sky)";
                }
            }
        }
    }
    return {};
}

std::string Construction::whyNotBlueprint(DefId def, DefId stuff, CellPos cell, Rot4 rot) const {
    if (!buildable(def)) {
        return "that can't be built";
    }
    const Def& d = defs_.get(def);
    if (!stuffFits(def, stuff)) {
        return d.count("stuffCategories") == 0 ? "that is not made of anything" : "it can't be made of that";
    }
    const bool upperFloor = isUpperFloor(def);
    const int sizeX = upperFloor ? 1 : std::max(1, static_cast<int>(d.numberAt("size", 0, 1.0)));
    const int sizeY = upperFloor ? 1 : std::max(1, static_cast<int>(d.numberAt("size", 1, 1.0)));
    const CellRect rect = footprintRect(cell, sizeX, sizeY, rot);
    if (rect.level == Map::kSkyLevel) {
        if (const std::string why = whyNotOnTop(d, rect); !why.empty()) {
            return why;
        }
    }
    const bool onWater = standsOnWater(d);  // a watermill or a bridge: no levelling
    if (d.has("building.climb") && rect.level + 1 >= Map::kLevels) {
        return "there is no level above " + constructionCellText(cell) + " to climb to";
    }
    if (d.has("building.climb")) {
        // Stairs and ladders need a free cell at their foot to step on from (sneed 2026-12-06: no stairs ending in a wall).
        for (const LevelLink& link : levelLinksOf(rect, rot, kNoEntity, 1.0f)) {
            const CellPos foot = link.low;
            bool blocked = !map_.walkable(foot) && !(assumeFloors_ && !map_.upperFloor(foot) && ceilingComing(foot));
            if (const Entity planned = map_.inBounds(foot) ? buildingSiteAt(foot) : kNoEntity; planned != kNoEntity) {
                const DefId what = things_.registry().get<Thing>(planned).def;
                blocked = blocked || (!things_.registry().get<ConstructionSite>(planned).floor.valid() &&
                                      defs_.get(what).text("passability") == "Impassable");
            }
            if (blocked) {
                return "the foot of the stairs needs a free cell to step on from (" + constructionCellText(foot) + ")";
            }
            // A wall ladder (sneed 2026-12-07) stands straight against a wall: built or planned, right behind it.
            if (d.flag("building.climb.againstWall", false)) {
                const CellPos wall{link.high.x, link.high.y, rect.level};
                bool isWall = map_.inBounds(wall) && map_.passage(wall) == Passage::Blocked && map_.buildingAt(wall) != kNoEntity;
                if (const Entity planned = map_.inBounds(wall) && !isWall ? siteAt(wall) : kNoEntity; planned != kNoEntity) {
                    const Def& what = defs_.get(things_.registry().get<Thing>(planned).def);
                    isWall = what.text("passability") == "Impassable" && what.has("visual.link");
                }
                if (!isWall && !assumeAll_) {
                    return "a wall ladder goes against a wall (" + constructionCellText(wall) + " has none)";
                }
            }
        }
    }
    const bool needsGeyser = d.flag("power.needsGeyser");
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            const CellPos c{x, y, rect.level};
            if (needsGeyser && !map_.geyser(c)) {
                return "it goes right over a steam geyser";  // RimWorld's PlaceWorker_OnSteamGeyser
            }
            if (upperFloor) {
                // An upper floor goes on open air, where it would be held up (docs/design/levels.md).
                if (upperFloors_ == nullptr || !map_.inBounds(c) || c.level < 1) {
                    return "an upper floor goes on a level above the ground";
                }
                if (map_.upperFloor(c)) {
                    return "there is a floor at " + constructionCellText(c) + " already";
                }
                if (const std::string why = upperFloors_->whyNotPlan(c); !why.empty()) {
                    return why;
                }
                // A ceiling goes on walls (sneed 2026-12-07): a wall, column or door, built or planned, within reach below.
                const std::function<DefId(CellPos)> planned = [this](CellPos n) -> DefId {
                    const Entity site = siteAt(n);
                    if (site != kNoEntity && !things_.registry().get<ConstructionSite>(site).floor.valid() &&
                        defs_.get(things_.registry().get<Thing>(site).def).flag("building.holdsRoof")) {
                        return things_.registry().get<Thing>(site).def;
                    }
                    for (const DeferredPlan& plan : deferred_) {
                        if (plan.cell == n && defs_.get(plan.def).flag("building.holdsRoof")) {
                            return plan.def;  // waiting for its floor (a pre-made blueprint's upstairs wall)
                        }
                    }
                    return DefId{};
                };
                if (!upperFloors_->supportedOrPlanned(c, planned)) {
                    return upperFloors_->supportText();
                }
                if (!ceilingAnywhere_ && !d.flag("building.spansOpen") && !ceilingOverWalls(CellPos{c.x, c.y, c.level - 1})) {
                    return "a ceiling goes on top of walls: over a wall, or inside a room closed in by walls";
                }
            } else if (pitchedRoofs_ != nullptr && pitchedRoofs_->isRoofTile(def) && !pitchedRoofs_->whyNotPlace(c).empty()) {
                // A roof dragged straight onto walls (sneed 2026-12-09: "I can't build ceilings or roofs"): the ceiling
                // under it is planned first, and the tile once that is built (PitchedRoofs::step's gap repair).
                // What stands on a slope (a roof solar panel) waits with it, like anything upstairs.
                if (pitchedRoofs_->isRoofFitting(def) ? !(assumeFloors_ && ceilingComing(c)) : !roofCeilingPlannable(c, stuff)) {
                    return pitchedRoofs_->whyNotPlace(c);
                }
                continue;  // the ceiling's own plan checked the cell
            } else if (assumeFloors_ && ceilingComing(c)) {
                // Upstairs on a ceiling that is still to be built: only what stands or is planned there matters.
            } else if (stackedWall(def, c)) {
                // A wall's next storey (sneed 2026-12-13): on a wall, built or planned, up to three storeys.
                const CellPos under{c.x, c.y, c.level - 1};
                if (c.level >= kWallStoreys) {
                    return "walls go up to " + std::to_string(kWallStoreys) + " storeys";
                }
                const Entity plannedUnder = siteAt(under);
                const bool wallPlannedUnder = plannedUnder != kNoEntity && !things_.registry().get<ConstructionSite>(plannedUnder).floor.valid() &&
                                              isWallDef(things_.registry().get<Thing>(plannedUnder).def);
                const bool wallWaitsUnder = std::any_of(deferred_.begin(), deferred_.end(), [&](const DeferredPlan& plan) {
                    return plan.cell == under && isWallDef(plan.def);  // on a floor that is still to come
                });
                if (!finishedWallAt(under) && !wallPlannedUnder && !wallWaitsUnder && !buildingFitsCell(map_, d, c)) {
                    return "a wall's upper storey goes on a wall (" + constructionCellText(under) + " has none)";
                }
            } else if (!buildingFitsCell(map_, d, c)) {
                return bridgeKindOf(d) == BridgeKind::Light   ? "a bridge goes on shallow water, marsh or mud, not " + constructionCellText(c)
                       : bridgeKindOf(d) == BridgeKind::Jetty ? "a jetty goes over water up to 5 metres deep, not " + constructionCellText(c)
                       : bridgeKindOf(d) != BridgeKind::None ? "a heavy bridge goes on shallow water, marsh, mud or a river, not " + constructionCellText(c)
                                                             : "can't build on " + constructionCellText(c);
            }
            if (const Entity there = map_.buildingAt(c); there != kNoEntity) {
                // A door goes over a finished wall that lies wholly inside its footprint, and replaces it.
                const Footprint* fp = things_.registry().try_get<Footprint>(there);
                const CellRect old = fp != nullptr ? fp->rect() : CellRect{};
                const bool inside = fp != nullptr && old.minX >= rect.minX && old.minY >= rect.minY &&
                                    old.minX + old.sizeX <= rect.minX + rect.sizeX && old.minY + old.sizeY <= rect.minY + rect.sizeY;
                const bool geyser = needsGeyser && defs_.get(things_.registry().get<Thing>(there).def).flag("building.geyser");
                const bool restuff = inside && replacesStuff(def, stuff, there);  // sandstone walls over wooden ones
                if (!geyser && !restuff && (!inside || !canReplace(def, things_.registry().get<Thing>(there).def))) {
                    return "there is a building at " + constructionCellText(c);
                }
            }
            if (const Entity planned = buildingSiteAt(c);
                planned != kNoEntity && !(assumeFloors_ && isUpperFloor(things_.registry().get<Thing>(planned).def))) {
                // (Deferring upstairs, the ceiling's own plan under it is no obstacle.) A wall's blueprint or frame gives way to a door's plan, or to the same wall in another material.
                const entt::registry& reg = things_.registry();
                const CellRect old = reg.get<ConstructionSite>(planned).rect();
                const bool inside = old.minX >= rect.minX && old.minY >= rect.minY && old.minX + old.sizeX <= rect.minX + rect.sizeX &&
                                    old.minY + old.sizeY <= rect.minY + rect.sizeY;
                if (!canReplace(def, reg.get<Thing>(planned).def) && !(inside && replacesStuff(def, stuff, planned))) {
                    return "something is already planned at " + constructionCellText(c);
                }
            }
        }
    }
    if (const std::string why = whyNotMounted(d, rect, rot); !why.empty()) {
        return why;
    }
    if (fishing_ != nullptr) {
        if (const std::string why = fishing_->whyNotTrap(def, rect); !why.empty()) {
            return why;
        }
    }
    if (oil_ != nullptr && !upperFloor) {
        if (const std::string why = oil_->whyNotBuild(def, rect, rot); !why.empty()) {
            return why;
        }
    }
    if (!upperFloor) {
        if (const std::string why = whyNotWorkSpot(def, rect, rot); !why.empty()) {
            return why;
        }
    }
    if (!onWater && !upperFloor && !assumeLevel_ && rect.level == 0 && groundFitOf(d) == GroundFit::Flat) {
        // Furniture and the like can't stand on a slope (docs/design/earthworks.md). The ground counts as it will be once
        // the earthworks planned on it are done (Level earth, a wall's footprint, ground between walls).
        float lowest = 1.0e9f;
        float highest = -1.0e9f;
        for (int cy = rect.minY; cy <= std::min(rect.minY + rect.sizeY, map_.height() - 1); ++cy) {
            for (int cx = rect.minX; cx <= std::min(rect.minX + rect.sizeX, map_.width() - 1); ++cx) {
                const int corner = cy * map_.width() + cx;
                const float target = map_.earthTarget(corner);
                const float h = std::isnan(target) ? map_.groundHeight(cx, cy) : target;
                lowest = std::min(lowest, h);
                highest = std::max(highest, h);
            }
        }
        bool planned = true;  // or planned flat to one base (its edge corners may ramp to a neighbour)
        const float base = map_.levelBase(CellPos{rect.minX, rect.minY, 0});
        for (int y = rect.minY; y < rect.minY + rect.sizeY && planned; ++y) {
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                if (std::isnan(base) || map_.levelBase(CellPos{x, y, 0}) != base) {
                    planned = false;
                    break;
                }
            }
        }
        if (!planned && highest - lowest > kFlatMaxRiseM + 1.0e-3f) {
            return "too steep: level the earth first";
        }
    }
    if (const std::string companion = d.text("building.companion"); !companion.empty()) {
        // A split cooler's outdoor compressor (sneed 2026-12-15) takes the tile behind the wall, on the hot side.
        const DefId other = defs_.idOf("Things", companion);
        if (!other.valid()) {
            return "no Things def '" + companion + "'";
        }
        const std::string why = whyNotBlueprint(other, DefId{}, companionCellOf(cell, rot), rot);
        if (!why.empty()) {
            return "no room for its outdoor unit behind the wall: " + why;
        }
    }
    return {};
}

DefId Construction::doorWallStuff(DefId def, CellPos cell, DefId stuff) const {
    if (!def.valid() || defs_.get(def).text("thingClass") != "Building_Door") {
        return stuff;
    }
    // The wall it goes in (the one it replaces, else one beside it, built or planned), when the door can be made of that.
    const entt::registry& reg = things_.registry();
    const auto wallStuffAt = [&](int x, int y) {
        const CellPos c{x, y, cell.level};
        if (!map_.inBounds(c)) {
            return DefId{};
        }
        for (const Entity e : {map_.buildingAt(c), siteAt(c)}) {
            if (e == kNoEntity || !reg.valid(e) || !reg.all_of<Thing>(e) || !defs_.get(reg.get<Thing>(e).def).flag("building.isPlaceOverableWall")) {
                continue;
            }
            if (const BuiltOf* built = reg.try_get<BuiltOf>(e); built != nullptr && built->stuff.valid()) {
                return built->stuff;
            }
            if (const ConstructionSite* site = reg.try_get<ConstructionSite>(e); site != nullptr && site->stuff.valid()) {
                return site->stuff;
            }
        }
        return DefId{};
    };
    static constexpr int kDoorWallDx[5] = {0, 1, -1, 0, 0};
    static constexpr int kDoorWallDy[5] = {0, 0, 0, 1, -1};
    for (int i = 0; i < 5; ++i) {
        const int dx = kDoorWallDx[i];
        const int dy = kDoorWallDy[i];
        const DefId wall = wallStuffAt(cell.x + dx, cell.y + dy);
        if (wall.valid() && stuffFits(def, wall)) {
            return wall;
        }
    }
    return stuff;
}

Entity Construction::placeBlueprint(DefId def, DefId stuff, CellPos cell, Rot4 rot, std::string& error) {
    rot = doorFacing(def, cell, rot);
    // A door is made of its wall's material, so it matches the wall (sneed 2026-12-03).
    stuff = doorWallStuff(def, cell, stuff);
    if (isUpperFloor(def) && map_.inBounds(cell)) {
        // A ceiling over one already planned (the landing stairs planned, a roof's ceiling): that plan stands.
        if (const Entity planned = buildingSiteAt(cell); planned != kNoEntity && isUpperFloor(things_.registry().get<Thing>(planned).def)) {
            error.clear();
            return planned;
        }
    }
    error = whyNotBlueprint(def, stuff, cell, rot);
    bool waitsForFloor = false;  // some of its floor is still to come, and the rest is there
    if (!error.empty() && cell.level > 0 && map_.inBounds(cell)) {
        const CellRect on = deferredRect(DeferredPlan{def, stuff, cell, rot});
        int laid = 0;
        int coming = 0;
        for (int y = on.minY; y < on.minY + on.sizeY; ++y) {
            for (int x = on.minX; x < on.minX + on.sizeX; ++x) {
                const CellPos c{x, y, on.level};
                laid += map_.inBounds(c) && map_.upperFloor(c) ? 1 : 0;
                coming += ceilingComing(c) ? 1 : 0;  // (one that is laid counts too)
            }
        }
        const CellPos spot = workSpotOf(on, rot);
        const bool spotComing = hasWorkSpot(def) && ceilingComing(spot) && !map_.upperFloor(spot);
        waitsForFloor = coming == on.sizeX * on.sizeY && (laid < coming || spotComing);
    }
    const CellPos overhead{cell.x, cell.y, cell.level + 1};
    const bool waitsForCeiling = !error.empty() && map_.inBounds(cell) && map_.roof(cell) == Roof::None &&
                                 defs_.get(def).flag("building.hangsFromCeiling", false) && ceilingComing(overhead);
    if (!error.empty() && !isUpperFloor(def) && upperFloors_ != nullptr && (waitsForFloor || waitsForCeiling)) {
        // Upstairs where only the ceiling is planned yet: kept until the floor is laid (a pre-made blueprint's walls). So is a
        // lamp for a ceiling that is still to come.
        assumeFloors_ = true;
        const std::string later = whyNotBlueprint(def, stuff, cell, rot);
        assumeFloors_ = false;
        if (later.empty()) {
            for (const DeferredPlan& plan : deferred_) {
                if (plan.cell == cell) {
                    error = "something is already planned at " + constructionCellText(cell);
                    return kNoEntity;
                }
            }
            deferred_.push_back(DeferredPlan{def, stuff, cell, rot});
            if (pitchedRoofs_ != nullptr && pitchedRoofs_->isRoofFitting(def)) {
                const CellRect on = deferredRect(deferred_.back());  // the roof takes its shape with it in it
                for (int y = on.minY; y < on.minY + on.sizeY; ++y) {
                    for (int x = on.minX; x < on.minX + on.sizeX; ++x) {
                        pitchedRoofs_->noteTile(CellPos{x, y, on.level}, def, stuff, rot);
                    }
                }
            }
            deferredStamp_ = ~uint64_t{0};
            ++siteChanges_;  // what holds a ceiling up changed (ceilingHolderAt counts waiting walls)
            error.clear();
            return buildingSiteAt(cell);  // the ceiling's plan stands for it meanwhile
        }
        error = later;  // what is really in the way, not the floor that is still to come
    }
    if (!error.empty()) {
        return kNoEntity;
    }
    if (pitchedRoofs_ != nullptr && pitchedRoofs_->isRoofTile(def) && !map_.upperFloor(cell)) {
        // No ceiling under the roof yet: the ceiling is planned now and the roof remembers the tile, which is planned
        // once the ceiling is built (PitchedRoofs::step). The ceiling's plan is what this returns.
        Entity ceiling = buildingSiteAt(cell);
        if (ceiling == kNoEntity) {
            ceiling = placeBlueprint(defs_.idOf("Things", "UpperFloor"), ceilingStuffFor(stuff), cell, Rot4::North, error);
            if (ceiling == kNoEntity) {
                return kNoEntity;
            }
        }
        pitchedRoofs_->noteTile(cell, def, stuff, rot);
        return ceiling;
    }
    const Def& d = defs_.get(def);
    const bool upperFloor = isUpperFloor(def);
    const int sizeX = upperFloor ? 1 : std::max(1, static_cast<int>(d.numberAt("size", 0, 1.0)));
    const int sizeY = upperFloor ? 1 : std::max(1, static_cast<int>(d.numberAt("size", 1, 1.0)));
    const CellRect rect = footprintRect(cell, sizeX, sizeY, rot);
    const bool onWater = standsOnWater(d);  // a watermill or a bridge: no levelling

    // A door planned over walls (docs/design/construction.md "Doors over walls"): the walls' own plans are cancelled
    // (what was delivered to them is put back on the ground); finished walls stay until a builder takes them down.
    bool overBuilt = false;
    std::vector<Entity> replacedPlans;
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            const CellPos c{x, y, rect.level};
            overBuilt = overBuilt || map_.buildingAt(c) != kNoEntity;
            const Entity planned = buildingSiteAt(c);  // a floor plan under it stays
            if (planned != kNoEntity && std::find(replacedPlans.begin(), replacedPlans.end(), planned) == replacedPlans.end()) {
                replacedPlans.push_back(planned);
            }
        }
    }
    for (const Entity planned : replacedPlans) {
        std::string ignored;
        cancel(planned, ignored);
    }
    if (d.flag("power.needsGeyser")) {
        // The plan takes the steam geyser's place; its vent stays (Map::geyser), and respawnGeysers puts the geyser back
        // if the plan is cancelled or the generator comes down.
        for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                const Entity there = map_.buildingAt(CellPos{x, y, rect.level});
                if (there != kNoEntity && defs_.get(things_.registry().get<Thing>(there).def).flag("building.geyser")) {
                    things_.destroy(there);
                }
            }
        }
        overBuilt = true;  // the vent's ground stays as it is
    }

    // The plan marks its ground to be dug or filled flat; a builder does that earthwork first, when it starts on
    // the frame (docs/design/earthworks.md). Sandbags and the like lean with the slope instead.
    const GroundFit fit = groundFitOf(d);
    if (!onWater && !upperFloor && fit != GroundFit::Conform && !overBuilt) {  // a wall's ground is level already
        map_.planGround(rect);
        if (fit == GroundFit::Level && rect.level == 0) {
            planBetweenWalls(rect);
        }
    }

    ConstructionSite site;
    site.stuff = stuff;
    site.origin = cell;
    site.rotation = rot;
    site.sizeX = sizeX;
    site.sizeY = sizeY;
    for (const Cost& cost : costOf(def, stuff)) {
        site.materials.push_back(MaterialCount{cost.item, cost.count, 0});
    }
    site.workTotal = workToBuild(def, stuff);

    entt::registry& reg = things_.registry();
    const Entity e = reg.create();
    reg.emplace<Thing>(e, Thing{def, ThingCategory::Building});
    reg.emplace<Position>(e, constructionRectCentre(rect));
    reg.emplace<ConstructionSite>(e, std::move(site));
    indexSite(e, true);
    if (pitchedRoofs_ != nullptr && pitchedRoofs_->isRoofTile(def)) {
        for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                pitchedRoofs_->noteTile(CellPos{x, y, rect.level}, def, stuff, rot);
            }
        }
    }
    if (d.has("building.climb") && !d.flag("building.climb.againstWall", false)) {
        // Stairs bring their landing (sneed 2026-12-09: "I still can't walk up a staircase"): a ceiling is planned on
        // each cell the climb ends on that has no floor, where one can go, so the stairs lead somewhere.
        const DefId ceilingDef = defs_.idOf("Things", "UpperFloor");
        for (const LevelLink& link : levelLinksOf(rect, rot, kNoEntity, 1.0f)) {
            if (ceilingDef.valid() && map_.inBounds(link.high) && !map_.upperFloor(link.high) && buildingSiteAt(link.high) == kNoEntity &&
                map_.buildingAt(link.high) == kNoEntity) {
                std::string ignored;
                ceilingAnywhere_ = true;
                placeBlueprint(ceilingDef, ceilingStuffFor(stuff), link.high, Rot4::North, ignored);
                ceilingAnywhere_ = false;
            }
        }
    }

    Event event;
    event.type = EventType::ThingSpawned;
    event.thing = e;
    event.def = def;
    event.cell = cell;
    events_.push_back(std::move(event));
    if (const std::string companion = d.text("building.companion"); !companion.empty()) {
        std::string ignored;  // whyNotBlueprint checked its cell above
        placeBlueprint(defs_.idOf("Things", companion), DefId{}, companionCellOf(cell, rot), rot, ignored);
    }
    return e;
}

Entity Construction::placeTheirs(DefId def, DefId stuff, CellPos cell, Rot4 rot, const std::vector<Cost>& costs, float work, std::string& error) {
    const bool own = !buildable(def);
    theirs_ = true;
    const Entity site = placeBlueprint(def, stuff, cell, rot, error);
    theirs_ = false;
    ConstructionSite* s = things_.registry().valid(site) ? things_.registry().try_get<ConstructionSite>(site) : nullptr;
    if (s != nullptr && own) {
        s->materials.clear();
        for (const Cost& cost : costs) {
            s->materials.push_back(MaterialCount{cost.item, cost.count, 0});
        }
        s->workTotal = work;
    }
    return s != nullptr ? site : kNoEntity;
}

Entity Construction::companionOf(Entity thing) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(thing) || !reg.all_of<Thing>(thing)) {
        return kNoEntity;
    }
    const DefId other = defs_.idOf("Things", defs_.get(reg.get<Thing>(thing).def).text("building.companion"));
    if (!other.valid()) {
        return kNoEntity;
    }
    CellPos origin;
    Rot4 rot = Rot4::North;
    if (const ConstructionSite* site = reg.try_get<ConstructionSite>(thing)) {
        origin = site->origin;
        rot = site->rotation;
    } else if (const Footprint* footprint = reg.try_get<Footprint>(thing)) {
        const CellRect rect = footprint->rect();
        origin = CellPos{rect.minX, rect.minY, rect.level};
        rot = footprint->rotation;
    } else {
        return kNoEntity;
    }
    const CellPos behind = companionCellOf(origin, rot);
    if (!map_.inBounds(behind)) {
        return kNoEntity;
    }
    for (const Entity there : {buildingSiteAt(behind), map_.buildingAt(behind)}) {
        if (there != kNoEntity && reg.valid(there) && reg.get<Thing>(there).def == other) {
            return there;
        }
    }
    return kNoEntity;
}

bool Construction::cancel(Entity thing, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(thing) || !reg.all_of<Thing>(thing)) {
        error = "that doesn't exist";
        return false;
    }
    if (const ConstructionSite* site = reg.try_get<ConstructionSite>(thing)) {
        const ConstructionSite copy = *site;
        const Def& d = defs_.get(reg.get<Thing>(thing).def);
        const CellRect rect = copy.rect();
        if (rect.level == 0 && (copy.floor.valid() || groundFitOf(d) != GroundFit::Conform)) {
            // Earthworks not started yet are dropped with the plan (docs/design/earthworks.md).
            std::vector<CellPos> cells;
            for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
                for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                    cells.push_back(CellPos{x, y, 0});
                }
            }
            map_.cancelEarth(cells);
        }
        const Entity companion = companionOf(thing);
        indexSite(thing, false);
        if (companion != kNoEntity && reg.all_of<ConstructionSite>(companion)) {
            std::string ignored;
            cancel(companion, ignored);  // a cancelled split cooler takes its outdoor unit's plan with it
        }
        if (pitchedRoofs_ != nullptr && pitchedRoofs_->isRoofTile(reg.get<Thing>(thing).def)) {
            for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
                for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                    pitchedRoofs_->forget(CellPos{x, y, rect.level});  // a cancelled roof tile leaves its roof
                }
            }
        }
        things_.destroy(thing);
        for (const MaterialCount& m : copy.materials) {
            dropNear(m.item, m.have, copy.rect());
        }
        return true;
    }
    if (reg.all_of<MarkedForDeconstruct>(thing)) {
        reg.remove<MarkedForDeconstruct>(thing);
        return true;
    }
    error = "there is nothing planned there to cancel";
    return false;
}

bool Construction::markDeconstruct(Entity building, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!things_.spawned(building) || !reg.all_of<Thing, Footprint>(building) || reg.all_of<ConstructionSite>(building)) {
        error = "that isn't a building";
        return false;
    }
    if (defs_.get(reg.get<Thing>(building).def).has("use")) {
        error = "that can't be taken apart";
        return false;
    }
    if (reg.all_of<MarkedForDeconstruct>(building)) {
        error = "it is already marked";
        return false;
    }
    reg.emplace<MarkedForDeconstruct>(building);
    if (const Entity companion = companionOf(building); companion != kNoEntity && !reg.all_of<ConstructionSite>(companion) &&
                                                        !reg.all_of<MarkedForDeconstruct>(companion)) {
        reg.emplace<MarkedForDeconstruct>(companion);  // the outdoor unit comes down with its cooler
    }
    return true;
}

int Construction::deliver(Entity site, DefId item, int count) {
    entt::registry& reg = things_.registry();
    ConstructionSite* s = reg.valid(site) ? reg.try_get<ConstructionSite>(site) : nullptr;
    if (s == nullptr || count <= 0) {
        return 0;
    }
    for (MaterialCount& m : s->materials) {
        if (m.item == item && m.have < m.needed) {
            const int taken = std::min(count, m.needed - m.have);
            m.have += taken;
            if (s->stage == ConstructionStage::Blueprint) {
                s->stage = ConstructionStage::Frame;
                Event event;
                event.type = EventType::FrameStarted;
                event.thing = site;
                event.def = reg.get<Thing>(site).def;
                event.cell = s->origin;
                events_.push_back(std::move(event));
            }
            return taken;
        }
    }
    return 0;
}

// ---- Finishing and taking down ----------------------------------------------------------------

void Construction::clearFootprint(Entity, const CellRect& rect, bool blocksMovement, bool standable) {
    entt::registry& reg = things_.registry();
    const int cx = rect.minX + rect.sizeX / 2;
    const int cy = rect.minY + rect.sizeY / 2;
    std::vector<CellPos> ring;
    const auto inside = [&rect](CellPos c) { return rect.contains(c); };

    if (blocksMovement) {
        std::vector<Entity> pawns;
        reg.view<const Position, const Mover>().each([&](Entity pawn, const Position& pos, const Mover&) {
            if (inside(cellOf(pos))) {
                pawns.push_back(pawn);
            }
        });
        std::sort(pawns.begin(), pawns.end());
        for (const Entity pawn : pawns) {
            for (int r = 0; r <= kConstructionDropRadius + std::max(rect.sizeX, rect.sizeY); ++r) {
                constructionRing(cx, cy, r, rect.level, ring);
                const auto free = std::find_if(ring.begin(), ring.end(), [&](const CellPos& c) {
                    return !inside(c) && map_.walkable(c);
                });
                if (free != ring.end()) {
                    Position& pos = reg.get<Position>(pawn);
                    pos.x = static_cast<float>(free->x) + 0.5f;
                    pos.y = static_cast<float>(free->y) + 0.5f;
                    Mover& mover = reg.get<Mover>(pawn);
                    // A walk cut short is given up, so the job asks for a new path from here instead
                    // of taking the empty route for arriving.
                    mover.gaveUp = mover.gaveUp || !mover.arrived();
                    mover.path.clear();
                    mover.next = 0;
                    mover.vx = 0.0f;
                    mover.vy = 0.0f;
                    break;
                }
            }
        }
    }

    if (!standable) {
        std::vector<Entity> items;
        for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                const std::vector<Entity>& there = things_.itemsAt(CellPos{x, y, rect.level});
                items.insert(items.end(), there.begin(), there.end());
            }
        }
        std::sort(items.begin(), items.end());
        for (const Entity item : items) {
            // The same stack moves to the nearest empty ground outside, so a pawn on its way to it (or
            // carrying it to a site) still has it; with no empty cell near, it is made again by dropNear.
            bool moved = false;
            for (int r = 0; r <= kConstructionDropRadius + std::max(rect.sizeX, rect.sizeY) && !moved; ++r) {
                constructionRing(cx, cy, r, rect.level, ring);
                for (const CellPos& c : ring) {
                    const Entity building = map_.inBounds(c) ? map_.buildingAt(c) : kNoEntity;
                    if (inside(c) || !map_.walkable(c) || things_.itemsAt(c).size() != 0 ||
                        (building != kNoEntity && defs_.get(reg.get<Thing>(building).def).text("passability") != "Standable")) {
                        continue;
                    }
                    things_.despawn(item);
                    moved = things_.spawnAt(item, c);
                    if (moved) {
                        break;
                    }
                }
            }
            if (!moved) {
                const DefId def = reg.get<Thing>(item).def;
                const int count = reg.get<StackCount>(item).count;
                things_.destroy(item);
                dropNear(def, count, rect, true);
            }
        }
    }
}

// ---- On the floating rocks (docs/design/sky-rocks.md "Building on the tops") ---------------------

std::string Construction::whyNotOnTop(const Def& d, const CellRect& rect) const {
    if (d.has("building.climb")) {
        return "nothing goes up another storey on a floating rock";
    }
    float lowest = std::nanf("");
    float highest = std::nanf("");
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            const CellPos c{x, y, rect.level};
            if (!map_.surface(c) || map_.terrain(c) == Terrain::Air) {
                return "there is no rock under " + constructionCellText(c);
            }
            if (!plants_.topTreeCells(c).empty()) {
                return "a tree stands at " + constructionCellText(c) + ": fell it first";
            }
            const float top = map_.skyCellTop(c);
            lowest = std::fmin(lowest, top);
            highest = std::fmax(highest, top);
        }
    }
    return highest - lowest > kConstructionTopStepM ? "too steep: the rock rises " + std::to_string(static_cast<int>(std::lround(highest - lowest))) + " m under it" : std::string();
}

// What is built or planned side by side stands on one level: stone and earth are laid up to the highest corner of the rock
// under it. A long wall over a slope is one level too, unless the rock goes up or down more than kConstructionTopStepM.
void Construction::evenTop(const CellRect& rect) {
    if (rect.level != Map::kSkyLevel || !map_.hasSkyLevel()) {
        return;
    }
    const auto taken = [this](CellPos c) { return map_.buildingAt(c) != kNoEntity || siteAt(c) != kNoEntity || (floors_ != nullptr && floors_->at(c).valid()); };
    std::vector<CellPos> cells;
    std::unordered_set<int> seen;
    float own = std::nanf("");
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            const CellPos c{x, y, rect.level};
            if (map_.surface(c) && seen.insert(map_.index(c)).second) {
                cells.push_back(c);
                own = std::fmax(own, map_.skyCellTop(c));
            }
        }
    }
    float base = own;
    for (size_t i = 0; i < cells.size(); ++i) {
        const CellPos from = cells[i];
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const CellPos n{from.x + dx, from.y + dy, from.level};
                if (!map_.surface(n) || seen.count(map_.index(n)) != 0 || !taken(n)) {
                    continue;
                }
                const float top = map_.skyCellTop(n);
                if (std::fabs(top - own) > kConstructionTopStepM) {
                    continue;
                }
                seen.insert(map_.index(n));
                cells.push_back(n);
                base = std::fmax(base, top);
                const float made = map_.skyBase(n);
                if (made > base && made - own <= kConstructionTopStepM) {
                    base = made;
                }
            }
        }
    }
    base = std::ceil(base * 100.0f - 0.01f) * 0.01f;
    if (std::any_of(cells.begin(), cells.end(), [&](const CellPos& c) { return !(std::fabs(map_.skyBase(c) - base) < 0.005f); })) {
        map_.fillSky(cells, base);
    }
}

Entity Construction::complete(Entity frame) {
    entt::registry& reg = things_.registry();
    const ConstructionSite* found = reg.valid(frame) ? reg.try_get<ConstructionSite>(frame) : nullptr;
    if (found == nullptr) {
        return kNoEntity;
    }
    const ConstructionSite site = *found;
    const DefId def = reg.get<Thing>(frame).def;
    const Def& d = defs_.get(def);
    const CellRect rect = site.rect();
    const TownOwned* owner = reg.try_get<TownOwned>(frame);
    const uint32_t town = owner != nullptr ? owner->town : 0;
    if (site.floor.valid()) {
        // A floor plan becomes the floor on its cell (the plan itself is no building).
        indexSite(frame, false);
        things_.destroy(frame);
        if (floors_ == nullptr || !floors_->set(site.origin, site.floor, site.stuff)) {
            for (const MaterialCount& m : site.materials) {
                dropNear(m.item, m.have, rect);
            }
        } else {
            map_.levelGround(rect);
            evenTop(rect);
            plants_.remove(site.origin);  // nothing grows up through a floor (sneed 2026-12-25)
        }
        return kNoEntity;
    }
    if (isUpperFloor(def)) {
        // The frame becomes the floor itself, not a building on it.
        indexSite(frame, false);
        things_.destroy(frame);
        if (upperFloors_ == nullptr || !upperFloors_->lay(site.origin)) {
            const CellRect below{rect.minX, rect.minY, rect.sizeX, rect.sizeY, rect.level - 1};
            for (const MaterialCount& m : site.materials) {
                dropNear(m.item, m.have, below);
            }
        } else if (d.flag("building.floorStyle")) {
            map_.setUpperFloorStyle(site.origin, def);  // its look: grating, roof sheet (the vehicle workshop)
        }
        return kNoEntity;
    }
    const bool isDoor = d.text("thingClass") == "Building_Door";
    const bool blocks = !isDoor && d.text("passability") == "Impassable";
    const bool standable = d.text("passability") == "Standable";

    if (rect.level == Map::kSkyLevel && groundFitOf(d) != GroundFit::Conform) {
        evenTop(rect);
    }
    indexSite(frame, false);
    things_.destroy(frame);
    clearFootprint(frame, rect, blocks, standable);
    // A door looks again at the walls round it: they may have been planned after it.
    if (pitchedRoofs_ != nullptr && pitchedRoofs_->isRoofFitting(def)) {
        for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {  // the tiles it took the place of left the roof
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                pitchedRoofs_->noteTile(CellPos{x, y, rect.level}, def, site.stuff, site.rotation);
            }
        }
    }
    const Entity building = things_.spawn(def, site.origin, 1, isDoor ? doorFacing(def, site.origin, site.rotation) : site.rotation);
    if (building != kNoEntity) {
        // Plants don't grow under a building (docs/design/plants.md).
        for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                plants_.remove(CellPos{x, y, rect.level});
            }
        }
    }
    if (building == kNoEntity) {
        for (const MaterialCount& m : site.materials) {
            dropNear(m.item, m.have, rect);
        }
        return kNoEntity;
    }
    const int hp = maxHitPoints(def, site.stuff);
    if (hp > 0) {
        reg.emplace_or_replace<HitPoints>(building, HitPoints{hp, hp});
    }
    if (site.stuff.valid()) {
        reg.emplace<BuiltOf>(building, BuiltOf{site.stuff});
    }
    if (town != 0) {
        reg.emplace_or_replace<TownOwned>(building, TownOwned{town});
        if (townBuilt_) {
            townBuilt_(building);
        }
    }
    if (d.has("building.climb") && rect.level + 1 < Map::kLevels) {
        // Stairs poke a hole in the ceiling over them (sneed 2026-12-07): plans for it are dropped, a laid one taken up.
        for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                const CellPos above{x, y, rect.level + 1};
                if (const Entity plan = siteAt(above); plan != kNoEntity && isUpperFloor(reg.get<Thing>(plan).def)) {
                    std::string ignored;
                    cancel(plan, ignored);
                }
                if (upperFloors_ != nullptr && map_.upperFloor(above)) {
                    upperFloors_->remove(above);
                }
            }
        }
    }
    return building;
}

float Construction::deconstructWork(Entity building) const {
    const entt::registry& reg = things_.registry();
    const DefId def = reg.get<Thing>(building).def;
    const BuiltOf* made = reg.try_get<BuiltOf>(building);
    const double work = workToBuild(def, made ? made->stuff : DefId{});
    return static_cast<float>(std::clamp(work, numbers_.deconstructWorkMin, numbers_.deconstructWorkMax));
}

bool Construction::removeFloor(CellPos cell) {
    const DefId floor = floors_ != nullptr ? floors_->at(cell) : DefId{};
    if (!floor.valid()) {
        return false;
    }
    std::vector<Cost> refund;
    for (const Cost& cost : costOf(floor, DefId{})) {
        const double exact = static_cast<double>(cost.count) * numbers_.deconstructRefundFactor;
        int count = static_cast<int>(std::floor(exact));
        const double fraction = exact - static_cast<double>(count);
        if (fraction > 0.0 && static_cast<double>(rng_.unit()) < fraction) {
            ++count;
        }
        refund.push_back(Cost{cost.item, count});
    }
    floors_->set(cell, DefId{});
    for (const Cost& cost : refund) {
        dropNear(cost.item, cost.count, CellRect{cell.x, cell.y, 1, 1, cell.level});
    }
    return true;
}

bool Construction::deconstruct(Entity building) {
    entt::registry& reg = things_.registry();
    if (!things_.spawned(building) || !reg.all_of<Thing, Footprint>(building) || reg.all_of<ConstructionSite>(building)) {
        return false;
    }
    const DefId def = reg.get<Thing>(building).def;
    const BuiltOf* made = reg.try_get<BuiltOf>(building);
    const std::vector<Cost> costs = costOf(def, made ? made->stuff : DefId{});
    const CellRect rect = reg.get<Footprint>(building).rect();
    std::vector<Cost> refund;
    for (const Cost& cost : costs) {
        // RimWorld rounds a half at random: 5 give back 2 or 3.
        const double exact = static_cast<double>(cost.count) * numbers_.deconstructRefundFactor;
        int count = static_cast<int>(std::floor(exact));
        const double fraction = exact - static_cast<double>(count);
        if (fraction > 0.0 && static_cast<double>(rng_.unit()) < fraction) {
            ++count;
        }
        refund.push_back(Cost{cost.item, count});
    }
    if (pitchedRoofs_ != nullptr && pitchedRoofs_->isRoofTile(def)) {
        for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                pitchedRoofs_->forget(CellPos{x, y, rect.level});  // taken down: no longer part of its roof
            }
        }
    }
    things_.destroy(building);
    for (const Cost& cost : refund) {
        dropNear(cost.item, cost.count, rect);
    }
    return true;
}

int Construction::leaveWreck(DefId def, DefId stuff, const CellRect& rect, bool finished, uint64_t seed) {
    if (!finished || !def.valid() || !defs_.get(def).has("designationCategory")) {
        return 0;
    }
    Rng roll(seed, 0x57524543ULL);
    int dropped = 0;
    for (const Cost& cost : costOf(def, stuff)) {
        // Rounded at random as a refund is: 5 wood give back 1 or 2.
        const double exact = static_cast<double>(cost.count) * numbers_.killLeaveFactor;
        int count = static_cast<int>(std::floor(exact));
        const double fraction = exact - static_cast<double>(count);
        if (fraction > 0.0 && static_cast<double>(roll.unit()) < fraction) {
            ++count;
        }
        dropNear(cost.item, count, rect);
        dropped += count;
    }
    return dropped;
}

void Construction::dropNear(DefId item, int count, const CellRect& rect, bool skipRect) {
    if (count <= 0) {
        return;
    }
    entt::registry& reg = things_.registry();
    const int limit = stackLimit(item);
    const int cx = rect.minX + rect.sizeX / 2;
    const int cy = rect.minY + rect.sizeY / 2;
    const int reach = kConstructionDropRadius + std::max(rect.sizeX, rect.sizeY);
    std::vector<CellPos> ring;
    int left = count;
    for (int r = 0; r <= reach && left > 0; ++r) {
        constructionRing(cx, cy, r, rect.level, ring);
        for (const CellPos& c : ring) {
            if (left <= 0) {
                break;
            }
            if (skipRect && rect.contains(c)) {
                continue;
            }
            // Cells of a building that blocks (a wall still standing) or that can't hold items
            // (a table, a stove) are no place for them.
            const Entity building = map_.inBounds(c) ? map_.buildingAt(c) : kNoEntity;
            if (!map_.walkable(c) || (building != kNoEntity && defs_.get(reg.get<Thing>(building).def).text("passability") != "Standable")) {
                continue;
            }
            const std::vector<Entity>& there = things_.itemsAt(c);
            if (there.empty()) {
                const int put = std::min(left, limit);
                if (things_.spawn(item, c, put) != kNoEntity) {
                    left -= put;
                }
            } else if (there.size() == 1 && reg.get<Thing>(there.front()).def == item) {
                StackCount& stack = reg.get<StackCount>(there.front());
                const int put = std::min(left, limit - stack.count);
                if (put > 0) {
                    stack.count += put;
                    left -= put;
                }
            }
        }
    }
}

// ---- Where pawns stand and how fast they work -------------------------------------------------

bool Construction::hasWorkSpot(DefId def) const {
    return def.valid() && defs_.get(def).flag("interactionCell");
}

CellPos Construction::workSpotOf(const CellRect& rect, Rot4 rot) {
    // The middle of the front side (for an even side the cell left of the middle as you face the bench, so a turn
    // turns the spot with it).
    switch (rot) {
        case Rot4::North: return CellPos{rect.minX + rect.sizeX / 2, rect.minY + rect.sizeY, rect.level};
        case Rot4::East: return CellPos{rect.minX + rect.sizeX, rect.minY + (rect.sizeY - 1) / 2, rect.level};
        case Rot4::South: return CellPos{rect.minX + (rect.sizeX - 1) / 2, rect.minY - 1, rect.level};
        case Rot4::West: return CellPos{rect.minX - 1, rect.minY + rect.sizeY / 2, rect.level};
    }
    return CellPos{rect.minX, rect.minY - 1, rect.level};
}

bool Construction::workSpotOf(Entity building, CellPos& out) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(building) || !reg.all_of<Thing>(building) || !hasWorkSpot(reg.get<Thing>(building).def)) {
        return false;
    }
    if (const Footprint* fp = reg.try_get<Footprint>(building)) {
        out = workSpotOf(fp->rect(), fp->rotation);
        return true;
    }
    if (const ConstructionSite* site = reg.try_get<ConstructionSite>(building); site != nullptr && !site->floor.valid()) {
        out = workSpotOf(site->rect(), site->rotation);
        return true;
    }
    return false;
}

bool Construction::useCell(Entity building, CellPos from, CellPos& out) const {
    const entt::registry& reg = things_.registry();
    CellPos spot;
    if (workSpotOf(building, spot) && map_.inBounds(spot) && map_.walkable(spot) && map_.regions().canReach(from, spot)) {
        const Entity there = siteAt(spot);
        if (there == kNoEntity || isFloorPlan(there) || !constructionBlocksSpot(defs_.get(reg.get<Thing>(there).def))) {
            out = spot;
            return true;
        }
    }
    const Footprint* fp = reg.valid(building) ? reg.try_get<Footprint>(building) : nullptr;
    return fp != nullptr && workCell(fp->rect(), from, out);
}

template <typename F>
void Construction::eachWorkCell(const CellRect& rect, CellPos from, F&& take) const {
    bool found = false;
    const auto considerOn = [&](int x, int y, int level) {
        const CellPos c{x, y, level};
        // Not on a planned building's cells: it may be finished while the pawn stands there. A
        // floor plan's cells are fine: a finished floor is walked on.
        const Entity there = buildingSiteAt(c);
        if (!map_.walkable(c) || there != kNoEntity || !map_.regions().canReach(from, c)) {
            return;
        }
        found = true;
        take(c);
    };
    const auto consider = [&](int x, int y) { considerOn(x, y, rect.level); };
    // A floor plan is laid standing on it, as in RimWorld (a big floor's middle has no free side).
    if (rect.sizeX == 1 && rect.sizeY == 1) {
        const CellPos self{rect.minX, rect.minY, rect.level};
        if (map_.inBounds(self) && floorSiteAt(self) != kNoEntity && buildingSiteAt(self) == kNoEntity) {
            consider(self.x, self.y);
        }
    }
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        consider(rect.minX - 1, y);
        consider(rect.minX + rect.sizeX, y);
    }
    for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
        consider(x, rect.minY - 1);
        consider(x, rect.minY + rect.sizeY);
    }
    // Something planned over open air (an upper floor) is also built from the level below: from
    // under it or beside that, as a roof is.
    const CellPos corner{rect.minX, rect.minY, rect.level};
    if (rect.level > 0 && map_.inBounds(corner) && map_.terrain(corner) == Terrain::Air) {
        for (int y = rect.minY - 1; y <= rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX - 1; x <= rect.minX + rect.sizeX; ++x) {
                const bool corner2 = (x < rect.minX || x >= rect.minX + rect.sizeX) && (y < rect.minY || y >= rect.minY + rect.sizeY);
                if (!corner2) {
                    considerOn(x, y, rect.level - 1);
                }
            }
        }
    }
    // An upper wall whose neighbours on its own level cannot be stood on (a corner whose two
    // sides already stand, with open air beyond the ring) is built from the level below, from
    // any of the eight cells round it, like the edge of an upper floor.
    if (!found && rect.level > 0) {
        for (int y = rect.minY - 1; y <= rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX - 1; x <= rect.minX + rect.sizeX; ++x) {
                considerOn(x, y, rect.level - 1);
            }
        }
    }
}

bool Construction::workCell(const CellRect& rect, CellPos from, CellPos& out) const {
    if (rect.level > 0 && rect.sizeX == 1 && rect.sizeY == 1) {
        // A wall's upper storey over open air (planned or standing): worked from on top of a wall beside it.
        const CellPos self{rect.minX, rect.minY, rect.level};
        const Entity site = map_.inBounds(self) ? buildingSiteAt(self) : kNoEntity;
        const Entity built = map_.inBounds(self) ? map_.buildingAt(self) : kNoEntity;
        const Entity what = site != kNoEntity ? site : built;
        if (what != kNoEntity && stackedWall(things_.registry().get<Thing>(what).def, self) && wallTopWorkCell(self, from, out)) {
            return true;
        }
    }
    bool found = false;
    float best = 0.0f;
    eachWorkCell(rect, from, [&](CellPos c) {
        const float dist = constructionDistSq(from, c);
        if (!found || dist < best) {
            found = true;
            best = dist;
            out = c;
        }
    });
    return found;
}

int Construction::builderSlots(const CellRect& rect) const {
    const int most = std::max(1, numbers_.maxBuilders);
    int slots = 1;
    while (slots < most && (slots + 1) * (slots + 1) <= rect.sizeX * rect.sizeY) {
        ++slots;
    }
    return slots;
}

bool Construction::pocket(const CellRect& rect, CellPos start) const {
    // Every cell walked to without crossing the footprint, until there are enough of them to call it open ground.
    const size_t enough = static_cast<size_t>(std::max(1, numbers_.pocketCells));
    std::vector<CellPos> seen{start};
    std::unordered_set<uint64_t> known{constructionCellKey(start)};
    for (size_t i = 0; i < seen.size() && seen.size() < enough; ++i) {
        const CellPos c = seen[i];
        const CellPos beside[4] = {{c.x, c.y + 1, c.level}, {c.x + 1, c.y, c.level}, {c.x, c.y - 1, c.level}, {c.x - 1, c.y, c.level}};
        for (const CellPos n : beside) {
            const bool under = n.level == rect.level && n.x >= rect.minX && n.x < rect.minX + rect.sizeX && n.y >= rect.minY && n.y < rect.minY + rect.sizeY;
            if (!under && map_.inBounds(n) && map_.walkable(n) && known.insert(constructionCellKey(n)).second) {
                seen.push_back(n);
            }
        }
    }
    return seen.size() < enough;
}

bool Construction::buildCell(Entity site, CellPos from, const std::vector<CellPos>& others, bool moveOn, CellPos& out) const {
    const entt::registry& reg = things_.registry();
    const ConstructionSite* s = reg.valid(site) ? reg.try_get<ConstructionSite>(site) : nullptr;
    if (s == nullptr) {
        return false;
    }
    const CellRect rect = s->rect();
    if (rect.level > 0 && rect.level < Map::kLevels && rect.sizeX == 1 && rect.sizeY == 1) {
        return !moveOn && workCell(rect, from, out);  // from the wall top beside it, or from below
    }
    std::vector<CellPos> cells;
    eachWorkCell(rect, from, [&](CellPos c) {
        if (std::find(others.begin(), others.end(), c) == others.end() && std::find(cells.begin(), cells.end(), c) == cells.end()) {
            cells.push_back(c);
        }
    });
    if (cells.empty()) {
        return false;
    }
    // How near the closest other builder is; with nobody else, far.
    const auto room = [&](CellPos c) {
        float nearest = 1.0e6f;
        for (const CellPos o : others) {
            nearest = std::min(nearest, constructionDistSq(o, c));
        }
        return nearest;
    };
    if (moveOn) {
        // Round to the part nobody has been at: the farthest from here and from the others.
        float best = 0.0f;
        for (const CellPos c : cells) {
            const float away = std::min(constructionDistSq(from, c), room(c));
            if (away >= 4.0f && away > best) {
                best = away;
                out = c;
            }
        }
        return best > 0.0f;
    }
    // The nearest side, but not elbow to elbow with another builder while there is room elsewhere.
    std::stable_sort(cells.begin(), cells.end(), [&](CellPos a, CellPos b) {
        const bool closeA = room(a) < 4.0f;
        const bool closeB = room(b) < 4.0f;
        return closeA != closeB ? closeB : constructionDistSq(from, a) < constructionDistSq(from, b);
    });
    out = cells.front();
    // The last stretch of a wall: not from inside a space it closes, if it can be done from outside.
    if (defs_.get(reg.get<Thing>(site).def).text("passability") == "Impassable" && cells.size() > 1 && pocket(rect, out)) {
        for (const CellPos c : cells) {
            if (!pocket(rect, c)) {
                out = c;
                break;
            }
        }
    }
    return true;
}

DefId Construction::mainMaterial(DefId def, DefId stuff) const {
    if (stuff.valid()) {
        return stuff;
    }
    DefId most;
    int count = 0;
    for (const Cost& cost : costOf(def, stuff)) {
        if (cost.count > count) {
            count = cost.count;
            most = cost.item;
        }
    }
    return most;
}

int Construction::skillLevelOf(Entity pawn, const char* skillName) const {
    int level = numbers_.defaultSkillLevel;
    if (const Colonist* colonist = things_.registry().try_get<Colonist>(pawn)) {
        if (const SkillRecord* skill = colonist->skill(skillName)) {
            level = skill->level;
        }
    } else if (things_.registry().all_of<ColonyMech, Thing>(pawn)) {
        level = static_cast<int>(defs_.get(things_.registry().get<Thing>(pawn).def).integer("race.worker.skill", level));
    }
    if (const PawnGenes* genes = things_.registry().try_get<PawnGenes>(pawn)) {
        level = std::max(0, level + geneAptitude(*genes, skillName));
    }
    return level;
}

float Construction::skillSpeed(Entity pawn, const char* skillName) const {
    return static_cast<float>(std::max(0.0, numbers_.skillSpeedBase + numbers_.skillSpeedPerLevel * skillLevelOf(pawn, skillName)));
}

int Construction::skillNeeded(DefId def) const {
    return def.valid() ? static_cast<int>(defs_.get(def).integer("constructionSkillPrerequisite", 0)) : 0;
}

bool Construction::wallLike(CellPos c) const {
    const entt::registry& reg = things_.registry();
    Entity e = map_.buildingAt(c);
    if (e == kNoEntity) {
        e = siteAt(c);
        if (e == kNoEntity || reg.get<ConstructionSite>(e).floor.valid()) {
            return false;
        }
    }
    const Def& d = defs_.get(reg.get<Thing>(e).def);
    return groundFitOf(d) == GroundFit::Level && (d.text("passability") == "Impassable" || d.text("thingClass") == "Building_Door");
}

void Construction::planBetweenWalls(const CellRect& rect) {
    // A cell is between walls if, looking along the rows and columns no further than betweenWallsCells, it meets
    // a wall both ways along one line (a corridor, two parallel walls) or one way along each (inside an L).
    const int reach = std::max(numbers_.betweenWallsCells, 0);
    if (reach == 0) {
        return;
    }
    const int dirX[4] = {1, -1, 0, 0};
    const int dirY[4] = {0, 0, 1, -1};
    std::vector<std::pair<float, CellPos>> found;
    for (int y = rect.minY - reach; y < rect.minY + rect.sizeY + reach; ++y) {
        for (int x = rect.minX - reach; x < rect.minX + rect.sizeX + reach; ++x) {
            const CellPos c{x, y, 0};
            if (!map_.inBounds(c) || !map_.groundBuildable(c, false) || map_.buildingAt(c) != kNoEntity ||
                siteAt(c) != kNoEntity || map_.levelled(c)) {
                continue;
            }
            bool hit[4] = {false, false, false, false};
            float base = 1.0e9f;
            for (int k = 0; k < 4; ++k) {
                for (int step = 1; step <= reach; ++step) {
                    const CellPos n{x + dirX[k] * step, y + dirY[k] * step, 0};
                    if (!map_.inBounds(n)) {
                        break;
                    }
                    if (wallLike(n)) {
                        const float b = map_.levelBase(n);
                        if (!std::isnan(b)) {
                            hit[k] = true;
                            base = std::min(base, b);
                        }
                        break;
                    }
                    if (!map_.groundBuildable(n, false) || map_.buildingAt(n) != kNoEntity) {
                        break;  // rock, water or furniture closes the line
                    }
                }
            }
            const bool across = (hit[0] && hit[1]) || (hit[2] && hit[3]);
            const bool corner = (hit[0] || hit[1]) && (hit[2] || hit[3]);
            if (!across && !corner) {
                continue;
            }
            float lowest = 0.0f;
            float highest = 0.0f;
            map_.cornerRange(CellRect{x, y, 1, 1, 0}, lowest, highest);
            if (highest - base > static_cast<float>(numbers_.earthMaxM) || base - lowest > static_cast<float>(numbers_.earthMaxM)) {
                continue;
            }
            found.emplace_back(base, c);
        }
    }
    // One plan per base, in the order found (row order), so the result never depends on hashing.
    while (!found.empty()) {
        const float base = found.front().first;
        std::vector<CellPos> cells;
        std::vector<std::pair<float, CellPos>> rest;
        for (const auto& [b, c] : found) {
            if (b == base) {
                cells.push_back(c);
            } else {
                rest.emplace_back(b, c);
            }
        }
        map_.planCells(cells, base);
        found = std::move(rest);
    }
}

int Construction::planLevelEarth(const CellRect& area, float base) {
    if (area.level != 0) {
        return 0;
    }
    std::vector<CellPos> cells;
    for (int y = area.minY; y < area.minY + area.sizeY; ++y) {
        for (int x = area.minX; x < area.minX + area.sizeX; ++x) {
            const CellPos c{x, y, 0};
            if (!map_.inBounds(c) || !map_.groundBuildable(c, false) || map_.buildingAt(c) != kNoEntity || siteAt(c) != kNoEntity) {
                continue;
            }
            float lowest = 0.0f;
            float highest = 0.0f;
            map_.cornerRange(CellRect{x, y, 1, 1, 0}, lowest, highest);
            if (highest - base > static_cast<float>(numbers_.earthMaxM) + 1.0e-3f || base - lowest > static_cast<float>(numbers_.earthMaxM) + 1.0e-3f) {
                continue;
            }
            cells.push_back(c);
        }
    }
    if (!cells.empty()) {
        map_.planCells(cells, base);
    }
    return static_cast<int>(cells.size());
}

int Construction::cancelEarthworks(const CellRect& area) {
    if (area.level != 0) {
        return 0;
    }
    std::vector<CellPos> cells;
    for (int y = area.minY; y < area.minY + area.sizeY; ++y) {
        for (int x = area.minX; x < area.minX + area.sizeX; ++x) {
            const CellPos c{x, y, 0};
            if (map_.inBounds(c) && map_.earthPending(c) && siteAt(c) == kNoEntity && map_.buildingAt(c) == kNoEntity) {
                cells.push_back(c);
            }
        }
    }
    map_.cancelEarth(cells);
    return static_cast<int>(cells.size());
}

bool Construction::canReplace(DefId def, DefId old) const {
    if (!def.valid() || !old.valid() || def == old) {
        return false;
    }
    const Def& d = defs_.get(def);
    const Def& o = defs_.get(old);
    // A door, cooler or vent over a wall (RimWorld's canPlaceOverWall / isPlaceOverableWall), and ours: a gate over a
    // stretch of fence (sneed 2026-12-04, the wall-click build bar; docs/design/construction.md "Building into a wall").
    return (d.flag("building.canPlaceOverWall") && o.flag("building.isPlaceOverableWall")) ||
           (d.flag("building.gate") && o.flag("building.fence") && !o.flag("building.gate")) ||
           (!d.text("building.replaces").empty() && d.text("building.replaces") == o.defName());  // a valve in a pipe (Oil.h)
}

Rot4 Construction::doorFacing(DefId def, CellPos cell, Rot4 rot) const {
    const bool gate = def.valid() && defs_.get(def).flag("building.gate");
    if (!def.valid() || (defs_.get(def).text("thingClass") != "Building_Door" && !gate)) {
        return rot;
    }
    const entt::registry& reg = things_.registry();
    // A wall beside it: anything that blocks walking there now (a built wall, rock), or the plan or frame of a building
    // that will (a wall still to be built). Another door counts too, so a double door lines up.
    const auto wallAt = [&](int x, int y) {
        const CellPos c{x, y, cell.level};
        if (!map_.inBounds(c)) {
            return false;
        }
        if (map_.passage(c) == Passage::Blocked) {
            return true;
        }
        const Entity b = map_.buildingAt(c);
        const Entity s = siteAt(c);
        for (const Entity e : {b, s}) {
            if (e != kNoEntity && reg.valid(e) && reg.all_of<Thing>(e)) {
                const Def& d = defs_.get(reg.get<Thing>(e).def);
                // A gate lines up with the fence it stands in (sneed 2026-12-04).
                if (gate ? d.flag("building.fence") : (d.text("passability") == "Impassable" || d.text("thingClass") == "Building_Door")) {
                    return true;
                }
            }
        }
        return false;
    };
    const bool northSouth = wallAt(cell.x, cell.y + 1) || wallAt(cell.x, cell.y - 1);
    const bool eastWest = wallAt(cell.x + 1, cell.y) || wallAt(cell.x - 1, cell.y);
    // A door with an outside and an inside (the workshop's, `building.keepFacing`) keeps which way along that it faces.
    const bool keep = defs_.get(def).flag("building.keepFacing");
    if (northSouth && !eastWest) {
        return keep && rot == Rot4::West ? Rot4::West : Rot4::East;
    }
    if (eastWest && !northSouth) {
        return keep && rot == Rot4::South ? Rot4::South : Rot4::North;
    }
    return rot;
}

Entity Construction::replacing(Entity site) const {
    const entt::registry& reg = things_.registry();
    const ConstructionSite* s = reg.valid(site) ? reg.try_get<ConstructionSite>(site) : nullptr;
    if (s == nullptr || s->floor.valid() || isUpperFloor(reg.get<Thing>(site).def)) {
        return kNoEntity;
    }
    const CellRect rect = s->rect();
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            const CellPos c{x, y, rect.level};
            if (map_.inBounds(c) && map_.buildingAt(c) != kNoEntity) {
                return map_.buildingAt(c);
            }
        }
    }
    return kNoEntity;
}

Entity Construction::replacedBy(Entity building) const {
    const entt::registry& reg = things_.registry();
    const Footprint* fp = reg.valid(building) ? reg.try_get<Footprint>(building) : nullptr;
    if (fp == nullptr || reg.all_of<ConstructionSite>(building)) {
        return kNoEntity;
    }
    const CellRect rect = fp->rect();
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            const Entity site = buildingSiteAt(CellPos{x, y, rect.level});
            if (site != kNoEntity) {
                return site;
            }
        }
    }
    return kNoEntity;
}

void Construction::respawnGeysers() {
    if (!geyserVentsFound_) {
        geyserVentsFound_ = true;
        geyserVents_.clear();
        for (int y = 0; y < map_.height(); ++y) {
            for (int x = 0; x < map_.width(); ++x) {
                if (map_.geyser(CellPos{x, y, 0}) && !map_.geyser(CellPos{x - 1, y, 0}) && !map_.geyser(CellPos{x, y - 1, 0})) {
                    geyserVents_.push_back(CellPos{x, y, 0});
                }
            }
        }
    }
    if (geyserVents_.empty()) {
        return;
    }
    DefId geyserDef;
    for (const CellPos& vent : geyserVents_) {
        bool free = true;
        for (int y = vent.y; y < vent.y + 2 && free; ++y) {
            for (int x = vent.x; x < vent.x + 2; ++x) {
                const CellPos c{x, y, 0};
                if (!map_.inBounds(c) || map_.buildingAt(c) != kNoEntity || siteAt(c) != kNoEntity) {
                    free = false;
                    break;
                }
            }
        }
        if (!free) {
            continue;
        }
        if (!geyserDef.valid()) {
            geyserDef = defs_.idOf("Things", "SteamGeyser");
            if (!geyserDef.valid()) {
                return;
            }
        }
        things_.spawn(geyserDef, vent);
    }
}

bool Construction::afterLoad(std::string& error) {
    ++siteChanges_;
    siteAt_.clear();
    floorSiteAt_.clear();
    entt::registry& reg = things_.registry();
    // Saves from before the "vents" section: the vents (Map::geyser) are under every steam geyser and every geothermal
    // generator, built or planned.
    for (const auto [e, thing, footprint] : reg.view<const Thing, const Footprint>().each()) {
        const Def& d = defs_.get(thing.def);
        if (d.flag("building.geyser") || d.flag("power.needsGeyser")) {
            const CellRect r = footprint.rect();
            for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
                for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                    map_.setGeyser(CellPos{x, y, 0}, true);
                }
            }
        }
    }
    for (const auto [e, thing, site] : reg.view<const Thing, const ConstructionSite>().each()) {
        if (defs_.get(thing.def).flag("power.needsGeyser")) {
            const CellRect r = site.rect();
            for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
                for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                    map_.setGeyser(CellPos{x, y, 0}, true);
                }
            }
        }
    }
    geyserVentsFound_ = false;
    std::vector<Entity> sites;
    for (const Entity e : reg.view<ConstructionSite>()) {
        sites.push_back(e);
    }
    std::sort(sites.begin(), sites.end());
    for (const Entity e : sites) {
        const ConstructionSite& s = reg.get<ConstructionSite>(e);
        const CellRect rect = s.rect();
        auto& index = s.floor.valid() ? floorSiteAt_ : siteAt_;
        for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                const CellPos c{x, y, rect.level};
                if (!map_.inBounds(c)) {
                    error = "the save has a building plan off the map";
                    return false;
                }
                if (!index.emplace(constructionCellKey(c), e).second) {
                    error = "the save has two building plans on the same cell";
                    return false;
                }
            }
        }
    }
    return true;
}

}  // namespace colony
