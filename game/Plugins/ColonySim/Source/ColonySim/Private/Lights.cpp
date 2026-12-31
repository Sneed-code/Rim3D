#include "ColonySim/Lights.h"

#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Things.h"
#include "ColonySim/Weather.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr int kLightsLampSpan = 4;  // lamp tiles side by side up to this many cells are one light

// A curve from two arrays of a def, `<field>.at` and `<field>.value`.
LightNumbers::Curve lightsReadCurve(const Def& def, const char* field, LightNumbers::Curve fallback) {
    const std::string at = std::string(field) + ".at";
    const std::string value = std::string(field) + ".value";
    const size_t n = std::min(def.count(at.c_str()), def.count(value.c_str()));
    if (n == 0) {
        return fallback;
    }
    LightNumbers::Curve curve;
    for (size_t i = 0; i < n; ++i) {
        curve.emplace_back(static_cast<float>(def.numberAt(at.c_str(), i)), static_cast<float>(def.numberAt(value.c_str(), i)));
    }
    return curve;
}

}  // namespace

float LightNumbers::eval(const Curve& curve, float x) {
    if (curve.empty()) {
        return 1.0f;
    }
    if (x <= curve.front().first) {
        return curve.front().second;
    }
    for (size_t i = 1; i < curve.size(); ++i) {
        if (x <= curve[i].first) {
            const float span = curve[i].first - curve[i - 1].first;
            const float t = span > 0.0f ? (x - curve[i - 1].first) / span : 1.0f;
            return curve[i - 1].second + t * (curve[i].second - curve[i - 1].second);
        }
    }
    return curve.back().second;
}

LightNumbers LightNumbers::read(const DefDatabase& defs) {
    LightNumbers n;
    // Without a LightRules def there is no night and no slowing: the sim behaves as before E3.
    n.skyGlowByHour = {{0.0f, 1.0f}};
    n.workSpeedByGlow = {{0.0f, 1.0f}};
    n.moveSpeedByGlow = {{0.0f, 1.0f}};
    const Def* def = defs.find("Rules", "LightRules");
    if (def == nullptr) {
        return n;
    }
    n.skyGlowByHour = lightsReadCurve(*def, "skyGlowByHour", n.skyGlowByHour);
    n.workSpeedByGlow = lightsReadCurve(*def, "workSpeedByGlow", n.workSpeedByGlow);
    n.moveSpeedByGlow = lightsReadCurve(*def, "moveSpeedByGlow", n.moveSpeedByGlow);
    n.blockingHeightDm = static_cast<float>(def->number("blockingHeightDm", n.blockingHeightDm));
    return n;
}

Lights::Lights(Map& map, Things& things, const Rooms& rooms, const DefDatabase& defs, const GameTime& time)
    : map_(map),
      things_(things),
      rooms_(rooms),
      time_(time),
      numbers_(LightNumbers::read(defs)),
      lamp_(static_cast<size_t>(map.surfaceCells()), 0.0f),
      windowNumbers_(WindowNumbers::read(defs)),
      window_(lamp_.size(), 0.0f) {
    lightDef_.assign(defs.size(), 0);
    glassDef_.assign(defs.size(), 0.0f);
    for (uint32_t i = 0; i < defs.size(); ++i) {
        const Def& d = defs.get(DefId{i});
        if (d.kind() == "Things" && d.text("category") == "Building" && d.number("glower.radius") > 0.0) {
            lightDef_[i] = 1;
        }
        if (d.kind() == "Things" && d.text("category") == "Building") {
            glassDef_[i] = std::clamp(static_cast<float>(d.number("building.daylight")), 0.0f, 1.0f);
        }
    }
}

void Lights::update() {
    const uint64_t buildings = map_.buildingChanges();
    const uint64_t roofs = rooms_.roofChanges();
    const uint64_t regions = map_.regions().changeCount();
    if (built_ && !dirty_ && buildings == buildingChanges_ && roofs == roofChanges_ && regions == regionChanges_) {
        return;
    }
    built_ = true;
    dirty_ = false;
    buildingChanges_ = buildings;
    roofChanges_ = roofs;
    regionChanges_ = regions;
    rebuild();
}

// True if something tall stands in a cell strictly between the two (a straight line of cells).
bool Lights::blocked(int x0, int y0, int x1, int y1, int level) const {
    int dx = std::abs(x1 - x0);
    int dy = std::abs(y1 - y0);
    const int sx = x0 < x1 ? 1 : -1;
    const int sy = y0 < y1 ? 1 : -1;
    int err = dx - dy;
    int x = x0;
    int y = y0;
    while (true) {
        const int e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            x += sx;
        }
        if (e2 < dx) {
            err += dx;
            y += sy;
        }
        if (x == x1 && y == y1) {
            return false;
        }
        const CellPos c{x, y, level};
        if (map_.passage(c) != Passage::Door &&
            static_cast<float>(map_.obstacleDm(c)) >= numbers_.blockingHeightDm) {
            return true;
        }
    }
}

void Lights::rebuild() {
    ++rebuilds_;
    for (const int i : touched_) {
        lamp_[static_cast<size_t>(i)] = 0.0f;
    }
    touched_.clear();
    sources_.clear();

    const entt::registry& reg = things_.registry();
    for (const auto [building, thing, position] : reg.view<const Thing, const Position>().each()) {
        if (thing.category != ThingCategory::Building || lightDef_[thing.def.value] == 0 ||
            reg.all_of<ConstructionSite>(building) || (active_ && !active_(building))) {
            continue;
        }
        const Def& def = things_.defs().get(thing.def);
        LightSource source;
        source.building = building;
        source.def = thing.def;
        source.cell = cellOf(position);
        source.radius = static_cast<float>(def.number("glower.radius"));
        source.glow = static_cast<float>(def.number("glower.glow", 1.0));
        sources_.push_back(source);
    }
    std::sort(sources_.begin(), sources_.end(),
              [](const LightSource& a, const LightSource& b) { return a.building < b.building; });

    for (const LightSource& s : sources_) {
        addLamp(s);
    }
    findCeilingLamps();
    lightThroughWindows();
    findDaylight();
    lightThroughGlass();
}

void Lights::addLamp(const LightSource& s) {
    const int reach = static_cast<int>(std::ceil(s.radius));
    for (int dy = -reach; dy <= reach; ++dy) {
        for (int dx = -reach; dx <= reach; ++dx) {
            const CellPos c{s.cell.x + dx, s.cell.y + dy, s.cell.level};
            if (!map_.surface(c)) {
                continue;
            }
            const float dist = std::sqrt(static_cast<float>(dx * dx + dy * dy));
            if (dist >= s.radius) {
                continue;
            }
            const float glow = s.glow * (1.0f - dist / s.radius);
            float& slot = lamp_[static_cast<size_t>(map_.surfaceIndex(c))];
            if (glow <= slot || blocked(s.cell.x, s.cell.y, c.x, c.y, c.level)) {
                continue;
            }
            if (slot == 0.0f) {
                touched_.push_back(map_.surfaceIndex(c));
            }
            slot = glow;
        }
    }
}

// Lamps built into ceilings: tiles of one kind side by side are one lamp in the middle of them. They run off the building
// they are part of (its roof's own solar sheets and cells), so they need no wire. The light layer is the ground's: a lamp
// lights it where nothing is built between; one over a storey further up is only drawn.
void Lights::findCeilingLamps() {
    if (std::find(lightDef_.begin(), lightDef_.end(), uint8_t{1}) == lightDef_.end()) {
        return;
    }
    std::vector<CellPos> tiles;
    for (const CellPos c : map_.upperFloorCells()) {
        const DefId style = map_.upperFloorStyle(c);
        if (style.valid() && lightDef_[style.value] != 0) {
            tiles.push_back(c);
        }
    }
    if (tiles.empty()) {
        return;
    }
    const auto before = [](CellPos a, CellPos b) { return a.level != b.level ? a.level < b.level : a.y != b.y ? a.y < b.y : a.x < b.x; };
    std::sort(tiles.begin(), tiles.end(), before);
    std::vector<uint8_t> done(tiles.size(), 0);
    const auto indexOf = [&](CellPos c) {
        const auto at = std::lower_bound(tiles.begin(), tiles.end(), c, before);
        return at != tiles.end() && *at == c ? static_cast<int>(at - tiles.begin()) : -1;
    };
    std::vector<int> open;
    for (size_t i = 0; i < tiles.size(); ++i) {
        if (done[i] != 0) {
            continue;
        }
        const DefId style = map_.upperFloorStyle(tiles[i]);
        CellPos low = tiles[i];
        CellPos high = tiles[i];
        done[i] = 1;
        open.assign(1, static_cast<int>(i));
        while (!open.empty()) {
            const CellPos c = tiles[static_cast<size_t>(open.back())];
            open.pop_back();
            constexpr int kBeside[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (const auto& d : kBeside) {
                const CellPos n{c.x + d[0], c.y + d[1], c.level};
                // No longer than a few tiles, or a whole lit ceiling would be one lamp in its middle.
                if (std::max(high.x, n.x) - std::min(low.x, n.x) >= kLightsLampSpan || std::max(high.y, n.y) - std::min(low.y, n.y) >= kLightsLampSpan) {
                    continue;
                }
                const int at = indexOf(n);
                if (at < 0 || done[static_cast<size_t>(at)] != 0 || !(map_.upperFloorStyle(n) == style)) {
                    continue;
                }
                done[static_cast<size_t>(at)] = 1;
                low = CellPos{std::min(low.x, n.x), std::min(low.y, n.y), low.level};
                high = CellPos{std::max(high.x, n.x), std::max(high.y, n.y), high.level};
                open.push_back(at);
            }
        }
        const Def& def = things_.defs().get(style);
        LightSource source;
        source.def = style;
        source.cell = CellPos{(low.x + high.x) / 2, (low.y + high.y) / 2, tiles[i].level - 1};
        source.spanX = high.x - low.x + 1;
        source.spanY = high.y - low.y + 1;
        source.radius = static_cast<float>(def.number("glower.radius"));
        source.glow = static_cast<float>(def.number("glower.glow", 1.0));
        sources_.push_back(source);
        if (openDownTo(source.cell) == 0) {
            addLamp(source);
        }
    }
}

// The storey whose floor a thing falling from cell `c` would land on.
int Lights::openDownTo(CellPos c) const {
    int level = c.level;
    while (level > 0 && !map_.upperFloor(CellPos{c.x, c.y, level})) {
        --level;
    }
    return level;
}

// Glazed walls and roof tiles with the sky outside them (Daylight).
void Lights::findDaylight() {
    daylight_.clear();
    const auto skyOver = [this](int x, int y, int level) {  // nothing over this cell at this storey
        if (!map_.onGround(CellPos{x, y, 0}) || map_.roof(CellPos{x, y, 0}) == Roof::Thick) {
            return false;
        }
        if (level == 0) {
            return underOpenSky(CellPos{x, y, 0});
        }
        for (int k = level + 1; k < Map::kLevels; ++k) {
            if (map_.upperFloor(CellPos{x, y, k})) {
                return false;
            }
        }
        return true;
    };
    const entt::registry& reg = things_.registry();
    constexpr int kSides[4][2] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}};
    for (const auto [wall, thing, footprint, position] : reg.view<const Thing, const Footprint, const Position>().each()) {
        const float share = thing.category == ThingCategory::Building ? glassDef_[thing.def.value] : 0.0f;
        if (share <= 0.0f || reg.all_of<ConstructionSite>(wall)) {
            continue;
        }
        const CellPos w = footprint.origin;
        for (const auto& side : kSides) {
            const CellPos inside{w.x + side[0], w.y + side[1], w.level};
            if (!skyOver(w.x - side[0], w.y - side[1], w.level) || !map_.onGround(CellPos{inside.x, inside.y, 0}) ||
                skyOver(inside.x, inside.y, w.level) || (skyThrough_ && skyThrough_(static_cast<size_t>(map_.index(CellPos{inside.x, inside.y, 0}))) > 0.0f)) {
                continue;
            }
            daylight_.push_back(Daylight{w, static_cast<int8_t>(side[0]), static_cast<int8_t>(side[1]), share, openDownTo(inside)});
        }
    }
    for (const CellPos c : map_.upperFloorCells()) {
        const DefId style = map_.upperFloorStyle(c);
        const float share = style.valid() ? glassDef_[style.value] : 0.0f;
        if (share > 0.0f && skyOver(c.x, c.y, c.level) && !map_.isDoor(c) && map_.passage(c) != Passage::Blocked) {
            daylight_.push_back(Daylight{c, 0, 0, share, openDownTo(CellPos{c.x, c.y, c.level - 1})});
        }
    }
    std::sort(daylight_.begin(), daylight_.end(), [](const Daylight& a, const Daylight& b) {
        return a.cell.level != b.cell.level ? a.cell.level < b.cell.level
               : a.cell.y != b.cell.y       ? a.cell.y < b.cell.y
               : a.cell.x != b.cell.x       ? a.cell.x < b.cell.x
               : a.dx != b.dx               ? a.dx < b.dx
                                            : a.dy < b.dy;
    });
}

// The same light as a window's (lightThroughWindows) for the glass above: the higher it stands over the floor, the further
// it reaches. Rooms upstairs have no light layer; theirs is only drawn.
void Lights::lightThroughGlass() {
    for (const Daylight& d : daylight_) {
        if (d.floorLevel != 0) {
            continue;
        }
        const bool down = d.dx == 0 && d.dy == 0;
        const float radius = windowNumbers_.lightRadius + (down ? static_cast<float>(d.cell.level - 1) : static_cast<float>(d.cell.level)) * 2.0f;
        const float best = windowNumbers_.lightGlow * d.share;
        const int reach = static_cast<int>(std::ceil(radius));
        for (int dy = -reach; dy <= reach; ++dy) {
            for (int dx = -reach; dx <= reach; ++dx) {
                if (!down && dx * d.dx + dy * d.dy < 1) {
                    continue;
                }
                const CellPos c{d.cell.x + dx, d.cell.y + dy, 0};
                const float dist = std::sqrt(static_cast<float>(dx * dx + dy * dy));
                if (dist >= radius || !map_.onGround(c) || underOpenSky(c)) {
                    continue;
                }
                const float share = std::min(best, best * (1.0f - (dist - 1.0f) / radius));
                float& slot = window_[static_cast<size_t>(map_.index(c))];
                if (share <= slot || (dist > 0.5f && blocked(d.cell.x, d.cell.y, c.x, c.y, 0))) {
                    continue;
                }
                if (slot == 0.0f) {
                    windowTouched_.push_back(map_.index(c));
                }
                slot = share;
            }
        }
    }
}

// Each window with open sky on one side lights the roofed cells on the other side, `lightGlow` of the sky
// right behind it falling in a straight line to 0 at `lightRadius`, stopped by tall things like a lamp's
// light. The share is kept; lightAt multiplies it by the sky's glow of the moment, so the room follows the
// day and the weather with no rebuild.
void Lights::lightThroughWindows() {
    for (const int i : windowTouched_) {
        window_[static_cast<size_t>(i)] = 0.0f;
    }
    windowTouched_.clear();
    const float radius = windowNumbers_.lightRadius;
    if (!(radius > 0.0f) || !(windowNumbers_.lightGlow > 0.0f)) {
        return;
    }
    const entt::registry& reg = things_.registry();
    std::vector<CellPos> cells;
    for (const auto [wall, window, footprint, position] : reg.view<const Window, const Footprint, const Position>().each()) {
        (void)window;
        (void)position;
        if (!map_.surface(footprint.origin)) {
            continue;  // the light layer is the ground's and the floating tops'
        }
        cells.push_back(footprint.origin);
    }
    std::sort(cells.begin(), cells.end(), [](CellPos a, CellPos b) { return a.level != b.level ? a.level < b.level : a.y != b.y ? a.y < b.y : a.x < b.x; });
    constexpr int kSides[4][2] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}};
    const int reach = static_cast<int>(std::ceil(radius));
    for (const CellPos w : cells) {
        for (const auto& side : kSides) {
            const CellPos outside{w.x - side[0], w.y - side[1], w.level};
            const CellPos inside{w.x + side[0], w.y + side[1], w.level};
            if (!underOpenSky(outside) || !map_.surface(inside) || underOpenSky(inside)) {
                continue;
            }
            // The half-plane behind the window on the inside: cells at least one step in along `side`.
            for (int dy = -reach; dy <= reach; ++dy) {
                for (int dx = -reach; dx <= reach; ++dx) {
                    if (dx * side[0] + dy * side[1] < 1) {
                        continue;
                    }
                    const CellPos c{w.x + dx, w.y + dy, w.level};
                    if (!map_.surface(c) || underOpenSky(c)) {
                        continue;
                    }
                    const float dist = std::sqrt(static_cast<float>(dx * dx + dy * dy));
                    if (dist >= radius) {
                        continue;
                    }
                    const float share = windowNumbers_.lightGlow * (1.0f - (dist - 1.0f) / radius);
                    float& slot = window_[static_cast<size_t>(map_.surfaceIndex(c))];
                    const float clamped = std::min(windowNumbers_.lightGlow, share);
                    if (clamped <= slot || blocked(w.x, w.y, c.x, c.y, c.level)) {
                        continue;
                    }
                    if (slot == 0.0f) {
                        windowTouched_.push_back(map_.surfaceIndex(c));
                    }
                    slot = clamped;
                }
            }
        }
    }
}

float Lights::skyGlow() const {
    const float hour = static_cast<float>(time_.seconds % kSecondsPerDay) / static_cast<float>(kSecondsPerHour);
    return LightNumbers::eval(numbers_.skyGlowByHour, hour) * (weather_ != nullptr ? weather_->skyGlow() : 1.0f);
}

float Lights::clearSkyGlowAtHour(float hour) const { return LightNumbers::eval(numbers_.skyGlowByHour, hour); }

bool Lights::underOpenSky(CellPos c) const {
    return map_.surface(c) && map_.roof(c) == Roof::None;
}

float Lights::lampLightAt(CellPos c) const {
    return map_.surface(c) ? std::max(lamp_[static_cast<size_t>(map_.surfaceIndex(c))], map_.roof(c) == Roof::None ? 0.0f : houseGlow_) : 0.0f;
}

float Lights::windowShareAt(CellPos c) const {
    return map_.surface(c) ? window_[static_cast<size_t>(map_.surfaceIndex(c))] : 0.0f;
}

float Lights::lightAt(CellPos c) const {
    if (!map_.surface(c)) {
        return 0.0f;
    }
    const size_t i = static_cast<size_t>(map_.surfaceIndex(c));
    float lamp = lamp_[i];
    if (map_.roof(c) == Roof::None) {
        return std::max(lamp, std::max(skyGlow(), skyFloor_ ? skyFloor_() : 0.0f));
    }
    lamp = std::max(lamp, houseGlow_);
    const float share = std::max(window_[i], skyThrough_ && c.level == 0 ? skyThrough_(i) : 0.0f);
    return share > 0.0f ? std::max(lamp, share * std::max(skyGlow(), skyFloor_ ? skyFloor_() : 0.0f)) : lamp;
}

float Lights::workSpeedAt(CellPos c) const {
    return LightNumbers::eval(numbers_.workSpeedByGlow, lightAt(c));
}

float Lights::moveSpeedAt(CellPos c) const {
    return LightNumbers::eval(numbers_.moveSpeedByGlow, lightAt(c));
}

}  // namespace colony
