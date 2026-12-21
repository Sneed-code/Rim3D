#include "ColonySim/GlassHouses.h"

#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Map.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Things.h"
#include "ColonySim/Windows.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace colony {

namespace {

constexpr int kGlassNeighbours[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};

uint8_t glassDm(const Def& def, const char* path, double fallback) {
    return static_cast<uint8_t>(std::clamp(def.number(path, fallback), 0.0, 250.0));
}

}  // namespace

const char* glassRoofStyleName(GlassRoofStyle style) {
    switch (style) {
        case GlassRoofStyle::Arch:
            return "arch";
        case GlassRoofStyle::Dome:
            return "dome";
        case GlassRoofStyle::Gable:
            break;
    }
    return "gable";
}

GlassHouseNumbers GlassHouseNumbers::read(const DefDatabase& defs) {
    GlassHouseNumbers n;
    const Def* d = defs.find("Rules", "GlassHouseRules");
    if (d == nullptr) {
        return n;
    }
    n.glazedShare = std::clamp(d->number("glazedShare", n.glazedShare), 0.0, 1.0);
    n.growthFactor = std::max(0.0, d->number("growthFactor", n.growthFactor));
    n.irrigatedFactor = std::max(0.0, d->number("irrigatedFactor", n.irrigatedFactor));
    n.breachedGrowthFactor = std::max(0.0, d->number("breachedGrowthFactor", n.breachedGrowthFactor));
    n.skyShare = static_cast<float>(std::clamp(d->number("skyShare", n.skyShare), 0.0, 1.0));
    n.gablePitchDeg = static_cast<float>(std::clamp(d->number("gablePitchDeg", n.gablePitchDeg), 5.0, 60.0));
    n.archRiseShare = static_cast<float>(std::clamp(d->number("archRiseShare", n.archRiseShare), 0.05, 0.5));
    n.domeRiseShare = static_cast<float>(std::clamp(d->number("domeRiseShare", n.domeRiseShare), 0.05, 0.5));
    n.maxRiseM = static_cast<float>(std::clamp(d->number("maxRiseM", n.maxRiseM), 0.5, 30.0));
    n.checkEverySteps = static_cast<int>(std::clamp(d->number("checkEverySteps", n.checkEverySteps), 1.0, 600.0));
    n.brokenPaneDamage = std::clamp(d->number("brokenPaneDamage", n.brokenPaneDamage), 0.01, 0.9);
    return n;
}

GlassHouses::GlassHouses(Map& map, Things& things, Rooms& rooms, Windows& windows, const DefDatabase& defs)
    : map_(map), things_(things), rooms_(rooms), windows_(windows), defs_(defs), numbers_(GlassHouseNumbers::read(defs)) {
    info_.resize(defs.size());
    for (size_t i = 0; i < defs.size(); ++i) {
        const Def& d = defs.get(DefId{static_cast<uint32_t>(i)});
        if (d.kind() != "Things") {
            continue;
        }
        DefInfo& info = info_[i];
        if (d.has("building.glazed")) {
            info.glazed = 1;
            info.sillDm = glassDm(d, "building.glazed.sillDm", 6.0);
            info.upperSillDm = glassDm(d, "building.glazed.upperSillDm", 1.0);
            info.lintelDm = std::max<uint8_t>(static_cast<uint8_t>(info.sillDm + 1), glassDm(d, "building.glazed.lintelDm", 30.0));
        }
        if (d.has("building.irrigator")) {
            info.irrigatorReach = static_cast<int>(std::clamp(d.number("building.irrigator.reachCells", 8.0), 1.0, 64.0));
            info.irrigatorCells = static_cast<int>(std::clamp(d.number("building.irrigator.cells", 160.0), 1.0, 100000.0));
        }
        if (d.has("building.phases")) {
            info.phases.phased = true;
            info.phases.frameShare = static_cast<float>(std::clamp(d.number("building.phases.frameShare", 0.5), 0.05, 0.95));
            for (size_t k = 0; k < d.count("building.phases.glazing"); ++k) {
                const DefId item = defs.idOf("Things", d.textAt("building.phases.glazing", k));
                if (item.valid()) {
                    info.phases.glazing.push_back(item);
                }
            }
            info.glassDoor = d.text("thingClass") == "Building_Door" && !info.phases.glazing.empty() ? 1 : 0;
        }
    }
    const size_t cells = static_cast<size_t>(map_.width()) * static_cast<size_t>(map_.height());
    houseOfCell_.assign(cells, -1);
    style_.assign(cells, 0);
}

bool GlassHouses::isGlazed(DefId def) const { return def.valid() && def.value < info_.size() && info_[def.value].glazed != 0; }
bool GlassHouses::isGlassDoor(DefId def) const { return def.valid() && def.value < info_.size() && info_[def.value].glassDoor != 0; }
bool GlassHouses::isIrrigator(DefId def) const { return def.valid() && def.value < info_.size() && info_[def.value].irrigatorCells > 0; }

int GlassHouses::sillDm(DefId def, int level) const {
    if (!isGlazed(def)) {
        return 0;
    }
    return level > 0 ? info_[def.value].upperSillDm : info_[def.value].sillDm;
}

int GlassHouses::lintelDm(DefId def) const { return isGlazed(def) ? info_[def.value].lintelDm : 0; }

const BuildPhases& GlassHouses::phases(DefId def) const {
    return def.valid() && def.value < info_.size() ? info_[def.value].phases : none_;
}

bool GlassHouses::step(int64_t steps) {
    const uint64_t buildings = map_.buildingChanges();
    const uint64_t roofs = rooms_.roofChanges();
    const bool changed = buildings != seenBuildings_ || roofs != seenRoofs_;
    if (!changed && lastCheck_ >= 0 && steps - lastCheck_ < numbers_.checkEverySteps) {
        return false;
    }
    const uint64_t before = changes_;
    refresh();
    lastCheck_ = steps;
    return changes_ != before;
}

void GlassHouses::refresh() {
    glazeNewWalls();
    reglazeMended();
    rooms_.update();
    seenBuildings_ = map_.buildingChanges();
    seenRoofs_ = rooms_.roofChanges();
    findHouses();
    irrigate();
    // Anything the player sees: which houses there are, their seals, shapes, panes and water.
    StateHasher h;
    for (const GlassHouse& g : houses_) {
        h.add(g.id);
        h.add(g.anchor.x);
        h.add(g.anchor.y);
        h.add(g.cells);
        h.add(g.brokenPanes);
        h.add(g.openRoof);
        h.add(g.storeys);
        h.add(g.sealed);
        h.add(static_cast<int>(g.style));
        h.add(static_cast<uint64_t>(entt::to_integral(g.irrigator)));
        h.add(g.irrigatedCells);
    }
    if (h.value() != lastHash_) {
        lastHash_ = h.value();
        ++changes_;
    }
}

void GlassHouses::glazeNewWalls() {
    entt::registry& reg = things_.registry();
    std::vector<Entity> fresh;
    for (const auto [e, thing, footprint] : reg.view<Thing, Footprint>().each()) {
        if (!isGlazed(thing.def) || reg.all_of<ConstructionSite>(e) || reg.all_of<Window>(e) || !reg.all_of<Position>(e)) {
            continue;
        }
        fresh.push_back(e);
    }
    std::sort(fresh.begin(), fresh.end());
    for (const Entity e : fresh) {
        reg.emplace<Window>(e, Window{false});
        windows_.apply(e);
    }
}

void GlassHouses::reglazeMended() {
    entt::registry& reg = things_.registry();
    std::vector<Entity> mended;
    for (const auto [e, thing, window, hp] : reg.view<Thing, Window, HitPoints>().each()) {
        if (window.broken && isGlazed(thing.def) && hp.max > 0 && hp.current >= hp.max) {
            mended.push_back(e);
        }
    }
    std::sort(mended.begin(), mended.end());
    for (const Entity e : mended) {
        reg.get<Window>(e).broken = false;
        if (events_ != nullptr) {
            Event done;
            done.type = EventType::WindowChanged;
            done.thing = e;
            if (const Footprint* f = reg.try_get<Footprint>(e)) {
                done.cell = f->origin;
            }
            done.message = "glazed";
            events_->push_back(std::move(done));
        }
    }
}

void GlassHouses::noteEvents(const std::vector<Event>& events, size_t first) {
    entt::registry& reg = things_.registry();
    for (size_t i = first; i < events.size(); ++i) {
        const Event& e = events[i];
        if (e.type != EventType::WindowBroken || !reg.valid(e.thing)) {
            continue;
        }
        const Thing* thing = reg.try_get<Thing>(e.thing);
        HitPoints* hp = reg.try_get<HitPoints>(e.thing);
        if (thing == nullptr || hp == nullptr || !isGlazed(thing->def) || hp->max <= 0) {
            continue;
        }
        const int knock = std::max(1, static_cast<int>(std::lround(numbers_.brokenPaneDamage * static_cast<double>(hp->max))));
        hp->current = std::max(1, std::min(hp->current, hp->max - knock));
        seenBuildings_ = ~0ull;  // find the seals again at the next step
    }
}

bool GlassHouses::glassAt(CellPos c) const {
    if (!map_.inBounds(c)) {
        return false;
    }
    const Entity b = map_.buildingAt(c);
    const entt::registry& reg = things_.registry();
    if (b == kNoEntity || !reg.valid(b) || reg.all_of<ConstructionSite>(b)) {
        return false;
    }
    const Thing* t = reg.try_get<Thing>(b);
    return t != nullptr && (isGlazed(t->def) || isGlassDoor(t->def));
}

int GlassHouses::storeysAt(CellPos c) const {
    int storeys = 1;
    for (int level = 1; level < Construction::kWallStoreys; ++level) {
        if (!glassAt(CellPos{c.x, c.y, level})) {
            break;
        }
        storeys = level + 1;
    }
    return storeys;
}

GlassRoofStyle GlassHouses::styleOfCell(size_t index) const {
    return index < style_.size() ? static_cast<GlassRoofStyle>(std::min<uint8_t>(style_[index], 2)) : GlassRoofStyle::Gable;
}

void GlassHouses::findHouses() {
    const entt::registry& reg = things_.registry();
    // Rooms beside a glass wall or door on the ground are the candidates, in room order.
    std::set<RoomId> candidates;
    std::vector<CellPos> glassCells;
    for (const auto [e, thing, footprint] : reg.view<Thing, Footprint>().each()) {
        if ((!isGlazed(thing.def) && !isGlassDoor(thing.def)) || reg.all_of<ConstructionSite>(e) || footprint.origin.level != 0) {
            continue;
        }
        const CellRect r = footprint.rect();
        for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
            for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                glassCells.push_back(CellPos{x, y, 0});
            }
        }
    }
    for (const CellPos c : glassCells) {
        for (int k = 0; k < 4; ++k) {
            const CellPos n{c.x + kGlassNeighbours[k][0], c.y + kGlassNeighbours[k][1], 0};
            if (!map_.inBounds(n)) {
                continue;
            }
            const RoomId id = rooms_.roomAt(n);
            if (id != kNoRoom && rooms_.room(id).enclosed()) {
                candidates.insert(id);
            }
        }
    }
    std::vector<GlassHouse> old = std::move(houses_);
    houses_.clear();
    for (const GlassHouse& g : old) {
        for (int y = g.bounds.minY; y < g.bounds.minY + g.bounds.sizeY; ++y) {
            for (int x = g.bounds.minX; x < g.bounds.minX + g.bounds.sizeX; ++x) {
                houseOfCell_[static_cast<size_t>(map_.index(CellPos{x, y, 0}))] = -1;
            }
        }
    }
    for (const RoomId id : candidates) {
        const Room& room = rooms_.room(id);
        const auto cells = rooms_.cellsOf(room);
        if (cells.empty()) {
            continue;
        }
        GlassHouse g;
        g.bounds = room.bounds;
        g.anchor = room.anchor;
        g.cells = static_cast<int>(cells.size());
        g.openRoof = room.openRoofCount;
        std::set<int> border;
        int styleVotes[3] = {0, 0, 0};
        for (const CellPos c : cells) {
            ++styleVotes[static_cast<int>(styleOfCell(static_cast<size_t>(map_.index(c))))];
            for (const auto& off : kGlassNeighbours) {
                const CellPos n{c.x + off[0], c.y + off[1], 0};
                if (!map_.inBounds(n) || rooms_.roomAtLast(n) == id) {
                    continue;
                }
                if (rooms_.roofHolderAt(n) || map_.buildingAt(n) != kNoEntity) {
                    border.insert(map_.index(n));
                }
            }
        }
        for (const int index : border) {
            const CellPos n{index % map_.width(), index / map_.width(), 0};
            ++g.walls;
            if (!glassAt(n)) {
                continue;
            }
            ++g.glazedWalls;
            g.storeys = std::max(g.storeys, storeysAt(n));
            for (int level = 0; level < Construction::kWallStoreys; ++level) {
                const CellPos at{n.x, n.y, level};
                if (!glassAt(at)) {
                    break;
                }
                const Entity wall = map_.buildingAt(at);
                const Window* window = reg.try_get<Window>(wall);
                if (window != nullptr && window->broken) {
                    ++g.brokenPanes;
                }
            }
        }
        if (g.walls == 0 || static_cast<double>(g.glazedWalls) < numbers_.glazedShare * static_cast<double>(g.walls)) {
            continue;
        }
        g.sealed = g.brokenPanes == 0 && g.openRoof == 0;
        g.style = styleVotes[2] > styleVotes[1] && styleVotes[2] > styleVotes[0]   ? GlassRoofStyle::Dome
                  : styleVotes[1] > styleVotes[0] && styleVotes[1] >= styleVotes[2] ? GlassRoofStyle::Arch
                                                                                    : GlassRoofStyle::Gable;
        // The roof spans from wall centre to wall centre: one cell more than the floor each way.
        const float spanX = static_cast<float>(g.bounds.sizeX + 1);
        const float spanY = static_cast<float>(g.bounds.sizeY + 1);
        g.ridgeAlongX = spanX >= spanY;
        const float across = std::min(spanX, spanY);
        constexpr float kDegToRad = 3.14159265f / 180.0f;
        switch (g.style) {
            case GlassRoofStyle::Gable:
                g.riseM = 0.5f * across * std::tan(numbers_.gablePitchDeg * kDegToRad);
                break;
            case GlassRoofStyle::Arch:
                g.riseM = across * numbers_.archRiseShare;
                break;
            case GlassRoofStyle::Dome:
                g.riseM = across * numbers_.domeRiseShare;
                break;
        }
        g.riseM = std::min(g.riseM, numbers_.maxRiseM);
        // Keep a house's id while its anchor stays (so Unreal keeps what it drew).
        g.id = 0;
        for (const GlassHouse& o : old) {
            if (o.anchor == g.anchor) {
                g.id = o.id;
                break;
            }
        }
        if (g.id == 0) {
            g.id = nextId_++;
        }
        const int index = static_cast<int>(houses_.size());
        for (const CellPos c : cells) {
            houseOfCell_[static_cast<size_t>(map_.index(c))] = index;
        }
        houses_.push_back(g);
    }
}

void GlassHouses::irrigate() {
    const entt::registry& reg = things_.registry();
    std::vector<std::pair<Entity, CellRect>> units;
    for (const auto [e, thing, footprint] : reg.view<Thing, Footprint>().each()) {
        if (!isIrrigator(thing.def) || reg.all_of<ConstructionSite>(e) || footprint.origin.level != 0) {
            continue;
        }
        units.emplace_back(e, footprint.rect());
    }
    std::sort(units.begin(), units.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [unit, rect] : units) {
        if (running_ && !running_(unit)) {
            continue;
        }
        const DefInfo& info = info_[reg.get<Thing>(unit).def.value];
        // The nearest glass wall cell of any house within reach (Chebyshev, from the unit's footprint), then the straightest
        // line from its middle, then the lower house id.
        int bestDistance = info.irrigatorReach + 1;
        int bestSquare = 0;  // then the straight-line distance between centres (in half cells, squared)
        int bestHouse = -1;
        CellPos bestWall;
        for (int y = rect.minY - info.irrigatorReach; y < rect.minY + rect.sizeY + info.irrigatorReach; ++y) {
            for (int x = rect.minX - info.irrigatorReach; x < rect.minX + rect.sizeX + info.irrigatorReach; ++x) {
                const CellPos c{x, y, 0};
                if (!glassAt(c)) {
                    continue;
                }
                const int dx = std::max({rect.minX - x, 0, x - (rect.minX + rect.sizeX - 1)});
                const int dy = std::max({rect.minY - y, 0, y - (rect.minY + rect.sizeY - 1)});
                const int distance = std::max(dx, dy);
                const int hx = 2 * x + 1 - (2 * rect.minX + rect.sizeX);
                const int hy = 2 * y + 1 - (2 * rect.minY + rect.sizeY);
                const int square = hx * hx + hy * hy;
                for (int k = 0; k < 4; ++k) {
                    const CellPos n{x + kGlassNeighbours[k][0], y + kGlassNeighbours[k][1], 0};
                    if (!map_.inBounds(n)) {
                        continue;
                    }
                    const int house = houseOfCell_[static_cast<size_t>(map_.index(n))];
                    if (house < 0) {
                        continue;
                    }
                    const bool closer = distance < bestDistance || (distance == bestDistance && square < bestSquare);
                    const bool tie = distance == bestDistance && square == bestSquare && bestHouse >= 0 &&
                                     houses_[static_cast<size_t>(house)].id < houses_[static_cast<size_t>(bestHouse)].id;
                    if (closer || tie) {
                        bestDistance = distance;
                        bestSquare = square;
                        bestHouse = house;
                        bestWall = c;
                    }
                }
            }
        }
        if (bestHouse < 0) {
            continue;
        }
        GlassHouse& g = houses_[static_cast<size_t>(bestHouse)];
        if (g.irrigator == kNoEntity) {
            g.irrigator = unit;
            g.hoseWall = bestWall;
        }
        g.irrigatedCells += info.irrigatorCells;
    }
}

const GlassHouse* GlassHouses::houseAt(CellPos c) const {
    if (!map_.onGround(c)) {
        return nullptr;
    }
    const int index = houseOfCell_[static_cast<size_t>(map_.index(c))];
    return index >= 0 ? &houses_[static_cast<size_t>(index)] : nullptr;
}

const GlassHouse* GlassHouses::houseOfWallOrFloor(CellPos c) const {
    const CellPos ground{c.x, c.y, 0};
    if (const GlassHouse* g = houseAt(ground)) {
        return g;
    }
    for (int k = 0; k < 4; ++k) {
        if (const GlassHouse* g = houseAt(CellPos{c.x + kGlassNeighbours[k][0], c.y + kGlassNeighbours[k][1], 0})) {
            return g;
        }
    }
    return nullptr;
}

bool GlassHouses::sheltered(CellPos c) const {
    const GlassHouse* g = houseAt(c);
    return g != nullptr && g->sealed;
}

bool GlassHouses::shelteredAtIndex(size_t cellIndex) const {
    const int index = cellIndex < houseOfCell_.size() ? houseOfCell_[cellIndex] : -1;
    return index >= 0 && houses_[static_cast<size_t>(index)].sealed;
}

double GlassHouses::growthFactorAtIndex(size_t cellIndex) const {
    const int index = cellIndex < houseOfCell_.size() ? houseOfCell_[cellIndex] : -1;
    if (index < 0) {
        return 1.0;
    }
    const GlassHouse& g = houses_[static_cast<size_t>(index)];
    const double base = g.sealed ? numbers_.growthFactor : numbers_.breachedGrowthFactor;
    return base * (g.irrigated() ? numbers_.irrigatedFactor : 1.0);
}

float GlassHouses::skyShareAtIndex(size_t cellIndex) const {
    const int index = cellIndex < houseOfCell_.size() ? houseOfCell_[cellIndex] : -1;
    return index >= 0 ? numbers_.skyShare : 0.0f;
}

float GlassHouses::roofRiseAt(const GlassHouse& g, float x, float y) const {
    // Wall centre to wall centre: the floor's bounds and half a cell each side.
    const float minX = static_cast<float>(g.bounds.minX) - 0.5f;
    const float minY = static_cast<float>(g.bounds.minY) - 0.5f;
    const float halfX = 0.5f * static_cast<float>(g.bounds.sizeX + 1);
    const float halfY = 0.5f * static_cast<float>(g.bounds.sizeY + 1);
    const float dx = x - (minX + halfX);
    const float dy = y - (minY + halfY);
    if (std::fabs(dx) > halfX || std::fabs(dy) > halfY || g.riseM <= 0.0f) {
        return 0.0f;
    }
    const float half = g.ridgeAlongX ? halfY : halfX;  // across the ridge
    const float off = std::fabs(g.ridgeAlongX ? dy : dx);
    switch (g.style) {
        case GlassRoofStyle::Gable:
            return g.riseM * (1.0f - off / half);
        case GlassRoofStyle::Arch: {
            // A segmental arch: the circle through both eaves and the crown.
            const float r = (g.riseM * g.riseM + half * half) / (2.0f * g.riseM);
            return std::max(0.0f, std::sqrt(std::max(0.0f, r * r - off * off)) - (r - g.riseM));
        }
        case GlassRoofStyle::Dome: {
            // A dome over the rectangle: a superellipse plan (power 4), so it fills the corners while meeting every eave.
            const float u = std::pow(std::pow(std::fabs(dx) / halfX, 4.0f) + std::pow(std::fabs(dy) / halfY, 4.0f), 0.25f);
            return u >= 1.0f ? 0.0f : g.riseM * std::sqrt(1.0f - u * u);
        }
    }
    return 0.0f;
}

bool GlassHouses::setStyle(CellPos c, GlassRoofStyle style) {
    const GlassHouse* g = houseOfWallOrFloor(c);
    if (g == nullptr) {
        return false;
    }
    const int index = static_cast<int>(g - houses_.data());
    for (int y = g->bounds.minY; y < g->bounds.minY + g->bounds.sizeY; ++y) {
        for (int x = g->bounds.minX; x < g->bounds.minX + g->bounds.sizeX; ++x) {
            const size_t i = static_cast<size_t>(map_.index(CellPos{x, y, 0}));
            if (houseOfCell_[i] == index) {
                style_[i] = static_cast<uint8_t>(style);
            }
        }
    }
    refresh();
    return true;
}

std::vector<std::pair<int, uint8_t>> GlassHouses::styles() const {
    std::vector<std::pair<int, uint8_t>> out;
    for (size_t i = 0; i < style_.size(); ++i) {
        if (style_[i] != 0) {
            out.emplace_back(static_cast<int>(i), style_[i]);
        }
    }
    return out;
}

bool GlassHouses::restoreStyles(const std::vector<std::pair<int, uint8_t>>& styles) {
    std::fill(style_.begin(), style_.end(), static_cast<uint8_t>(0));
    for (const auto& [cell, style] : styles) {
        if (cell < 0 || static_cast<size_t>(cell) >= style_.size() || style > 2) {
            return false;
        }
        style_[static_cast<size_t>(cell)] = style;
    }
    seenBuildings_ = ~0ull;
    return true;
}

void GlassHouses::hashState(StateHasher& h) const {
    for (const auto& [cell, style] : styles()) {
        h.add(cell);
        h.add(static_cast<int>(style));
    }
}

}  // namespace colony
