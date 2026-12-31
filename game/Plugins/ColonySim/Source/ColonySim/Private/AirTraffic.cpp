#include "ColonySim/AirTraffic.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Landing.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Riding.h"
#include "ColonySim/StarPorts.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <set>

namespace colony {

namespace {

constexpr float kTrafficPi = 3.14159265358979f;
constexpr float kTrafficGapM = 1.0f;       // between two craft on the ground
constexpr float kTrafficPadM = 16.0f;      // a pad this big takes one craft, twice as long two
constexpr float kTrafficLineM = 0.75f;     // how far a stand may lie off the line through its pad
constexpr float kTrafficRollM = 45.0f;     // the furthest it is rolled
constexpr float kTrafficStepM = 0.6f;      // the most the ground may rise or fall under a craft that is rolled
constexpr float kTrafficGroundReachM = 160.0f;
constexpr float kTrafficSideM = 0.3f;      // kept free of walls beside it

int trafficFloor(float v) { return static_cast<int>(std::floor(v)); }

// The nearest quarter turn: craft stand square to the map.
float trafficSquare(float yaw) {
    const float q = std::round(yaw / (0.5f * kTrafficPi));
    return std::fmod(q + 8.0f, 4.0f) * 0.5f * kTrafficPi;
}

// Calls fn for each cell whose middle is in the box (or `side` metres beside it) until it says no.
template <typename Fn>
bool trafficCells(const CraftBox& box, float side, int level, Fn&& fn) {
    const float c = std::fabs(std::cos(box.yaw));
    const float s = std::fabs(std::sin(box.yaw));
    const float rx = c * (box.length * 0.5f + side) + s * (box.width * 0.5f + side);
    const float ry = s * (box.length * 0.5f + side) + c * (box.width * 0.5f + side);
    for (int y = trafficFloor(box.y - ry); y <= trafficFloor(box.y + ry); ++y) {
        for (int x = trafficFloor(box.x - rx); x <= trafficFloor(box.x + rx); ++x) {
            if (craftBoxHolds(box, static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, side) && !fn(CellPos{x, y, level})) {
                return false;
            }
        }
    }
    return true;
}

}  // namespace

bool craftBoxHolds(const CraftBox& box, float x, float y, float margin) {
    const float c = std::cos(box.yaw);
    const float s = std::sin(box.yaw);
    const float dx = x - box.x;
    const float dy = y - box.y;
    return std::fabs(dx * c + dy * s) <= box.length * 0.5f + margin && std::fabs(dy * c - dx * s) <= box.width * 0.5f + margin;
}

bool craftBoxesMeet(const CraftBox& a, const CraftBox& b, float gap) {
    // Two rectangles are apart when they are along one of their four sides' ways.
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const auto apart = [&](float px, float py) {
        const auto half = [&](const CraftBox& q) {
            const float c = std::cos(q.yaw);
            const float s = std::sin(q.yaw);
            return std::fabs(c * px + s * py) * q.length * 0.5f + std::fabs(c * py - s * px) * q.width * 0.5f;
        };
        return std::fabs(dx * px + dy * py) > half(a) + half(b) + gap;
    };
    for (const CraftBox* box : {&a, &b}) {
        const float c = std::cos(box->yaw);
        const float s = std::sin(box->yaw);
        if (apart(c, s) || apart(-s, c)) {
            return false;
        }
    }
    return true;
}

AirTraffic::AirTraffic(Things& things, Map& map, Plants& plants, const DefDatabase& defs, AircraftSystem& aircraft, LandingSystem& landing,
                       StarPortSystem& ports)
    : things_(things), map_(map), plants_(plants), defs_(defs), aircraft_(aircraft), landing_(landing), ports_(ports) {}

CraftBox AirTraffic::boxOf(const AircraftSpec& s, float x, float y, float yaw) { return CraftBox{x, y, yaw, s.size[0], s.size[1]}; }

int AirTraffic::levelAt(float x, float y, float z) const {
    const CellPos c{trafficFloor(x), trafficFloor(y), 0};
    if (!map_.inBounds(c)) {
        return 0;
    }
    int level = std::clamp(static_cast<int>(std::lround((z - map_.heightAt(x, y)) / Map::kLevelHeightM)), 0, Map::kLevels - 1);
    if (map_.hasSkyLevel() && map_.groundWalkable(CellPos{c.x, c.y, Map::kSkyLevel}) &&
        std::fabs(map_.heightAt(x, y, Map::kSkyLevel) - z) < 0.5f * Map::kLevelHeightM) {
        level = Map::kSkyLevel;
    }
    return level;
}

bool AirTraffic::open(const CraftBox& box, int level, bool stood) const {
    float low = std::numeric_limits<float>::max();
    float high = std::numeric_limits<float>::lowest();
    const bool clear = trafficCells(box, stood ? -0.25f : 0.0f, level, [&](CellPos c) {
        if (!stood) {
            if (!landingCellOpen(map_, things_, plants_, defs_, c, true)) {
                return false;
            }
        } else {
            if (!map_.inBounds(c) || map_.roof(c) != Roof::None || map_.floorAbove(c)) {
                return false;
            }
            const Entity building = map_.buildingAt(c);
            const Thing* thing = building != kNoEntity ? things_.registry().try_get<Thing>(building) : nullptr;
            if (building != kNoEntity && (thing == nullptr || !defs_.get(thing->def).flag("building.landingPad"))) {
                return false;
            }
            return map_.groundWalkable(c) || (c.level > 0 && c.level < Map::kLevels && map_.roof(CellPos{c.x, c.y, c.level - 1}) != Roof::None);
        }
        const float h = map_.heightAt(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, c.level);
        low = std::min(low, h);
        high = std::max(high, h);
        return high - low <= landing_.rules().maxSlopeM;
    });
    return clear;
}

void AirTraffic::taken(uint32_t self, bool shuttles, std::vector<TakenBox>& out) const {
    out.clear();
    for (const Aircraft& a : aircraft_.all()) {
        const AircraftSpec* s = aircraft_.spec(a.def);
        if (a.id == self || s == nullptr) {
            continue;
        }
        const bool stands = s->ground || aircraft_.standing(a);
        if (stands || a.phase == AircraftPhase::Lifting) {
            out.push_back(TakenBox{boxOf(*s, a.x, a.y, a.yaw), levelAt(a.x, a.y, a.z)});
        }
        if (a.phase == AircraftPhase::Taxiing) {
            out.push_back(TakenBox{boxOf(*s, a.rollX, a.rollY, a.rollYaw), levelAt(a.x, a.y, a.z)});
        }
        if (!stands && (a.cleared || a.phase == AircraftPhase::Landing)) {
            out.push_back(TakenBox{boxOf(*s, a.padX, a.padY, a.padYaw), a.padLevel});
        }
    }
    // The way out of a hangar with a craft in it stays free, as far as the end of its pad.
    for (const Stand& t : stands()) {
        const bool full = std::any_of(aircraft_.all().begin(), aircraft_.all().end(), [&](const Aircraft& a) {
            return a.id != self && aircraft_.standing(a) && std::hypot(a.x - t.x, a.y - t.y) < 1.5f && levelAt(a.x, a.y, a.z) == t.level;
        });
        if (!full) {
            continue;
        }
        float end = 0.0f;
        for (const StarPad& pad : ports_.pads()) {
            const float cx = std::cos(t.yaw);
            const float cy = std::sin(t.yaw);
            const float half = 0.5f * (std::fabs(cx) * static_cast<float>(pad.maxX + 1 - pad.minX) + std::fabs(cy) * static_cast<float>(pad.maxY + 1 - pad.minY));
            const float along = (static_cast<float>(pad.minX + pad.maxX + 1) * 0.5f - t.x) * cx + (static_cast<float>(pad.minY + pad.maxY + 1) * 0.5f - t.y) * cy;
            const float across = (static_cast<float>(pad.minY + pad.maxY + 1) * 0.5f - t.y) * cx - (static_cast<float>(pad.minX + pad.maxX + 1) * 0.5f - t.x) * cy;
            const float side = 0.5f * (std::fabs(cy) * static_cast<float>(pad.maxX + 1 - pad.minX) + std::fabs(cx) * static_cast<float>(pad.maxY + 1 - pad.minY));
            if (pad.level == t.level && along > 0.0f && along - half < kTrafficRollM && std::fabs(across) < side) {
                end = std::max(end, std::min(along + half, along - half + kTrafficPadM));
            }
        }
        if (end > 0.0f) {
            out.push_back(TakenBox{CraftBox{t.x + std::cos(t.yaw) * end * 0.5f, t.y + std::sin(t.yaw) * end * 0.5f, t.yaw, end, t.width}, t.level});
        }
    }
    if (shuttles) {
        for (const Shuttle& s : landing_.shuttles()) {
            const CellRect r = landing_.footprint(s);
            const CraftBox box{static_cast<float>(r.minX) + static_cast<float>(r.sizeX) * 0.5f, static_cast<float>(r.minY) + static_cast<float>(r.sizeY) * 0.5f, 0.0f,
                               static_cast<float>(r.sizeX), static_cast<float>(r.sizeY)};
            out.push_back(TakenBox{box, 0});
        }
    }
}

bool AirTraffic::meetsTaken(const CraftBox& box, int level) const {
    for (const TakenBox& t : now_) {
        if (t.level == level && craftBoxesMeet(box, t.box, kTrafficGapM)) {
            return true;
        }
    }
    if (taken_ && level == 0) {
        for (const float f : {-0.5f, 0.0f, 0.5f}) {
            if (taken_(box.x + std::cos(box.yaw) * box.length * f, box.y + std::sin(box.yaw) * box.length * f)) {
                return true;
            }
        }
    }
    return false;
}

bool AirTraffic::occupied(const CraftBox& box, int level, uint32_t self) const {
    taken(self, true, now_);
    return meetsTaken(box, level);
}

bool AirTraffic::freeForShuttle(const CellRect& rect) const {
    taken(0, false, now_);
    const CraftBox box{static_cast<float>(rect.minX) + static_cast<float>(rect.sizeX) * 0.5f, static_cast<float>(rect.minY) + static_cast<float>(rect.sizeY) * 0.5f, 0.0f,
                       static_cast<float>(rect.sizeX), static_cast<float>(rect.sizeY)};
    return !meetsTaken(box, rect.level);
}

void AirTraffic::shuttlesInAir(std::vector<AirBody>& out) const {
    for (const Shuttle& s : landing_.shuttles()) {
        if (s.phase != ShuttlePhase::Descending && s.phase != ShuttlePhase::Ascending) {
            continue;
        }
        const CellRect r = landing_.footprint(s);
        AirBody body;
        body.rank = 4;
        body.x = landing_.centreX(s);
        body.y = landing_.centreY(s);
        // Straight up and down, 60 m of it; the picture's own easing doesn't matter to who keeps out of the way.
        const float part = landing_.progress(s);
        body.z = map_.heightAt(body.x, body.y) + 60.0f * (s.phase == ShuttlePhase::Descending ? 1.0f - part : part);
        body.length = static_cast<float>(r.sizeX);
        body.width = static_cast<float>(r.sizeY);
        body.height = 5.0f;
        body.column = s.phase == ShuttlePhase::Descending ? -1 : 1;
        out.push_back(body);
    }
}

// ---- Places -------------------------------------------------------------------------------------

bool AirTraffic::places() const { return !ports_.pads().empty() || !landing_.zoneNow().empty(); }

bool AirTraffic::home(const Aircraft& a, const AircraftSpec& s, AirSpot& out) const {
    if (a.rollThen == 3 && !a.cleared) {
        return false;  // new here
    }
    out = AirSpot{a.padX, a.padY, a.padYaw, a.padLevel, AirSpotKind::Home};
    const CraftBox box = boxOf(s, out.x, out.y, out.yaw);
    return open(box, out.level, true) && !occupied(box, out.level, a.id);
}

bool AirTraffic::holds(const Aircraft& a, const AircraftSpec& s) const {
    AirSpot spot;
    return home(a, s, spot);
}

bool AirTraffic::freeHere(const Aircraft& a, const AircraftSpec& s) const {
    const CraftBox box = boxOf(s, a.x, a.y, a.yaw);
    const float ground = map_.inBounds(CellPos{trafficFloor(a.x), trafficFloor(a.y), 0}) ? map_.heightAt(a.x, a.y) : a.z;
    for (int level = map_.hasSkyLevel() ? Map::kSkyLevel : Map::kLevels - 1; level >= 0; --level) {
        if (level == Map::kSkyLevel ? map_.heightAt(a.x, a.y, level) < a.z + 1.0f && open(box, level)
                                    : ground + static_cast<float>(level) * Map::kLevelHeightM < a.z + 1.0f && open(box, level)) {
            return !occupied(box, level, a.id);
        }
    }
    return false;
}

bool AirTraffic::find(const Aircraft& a, const AircraftSpec& s, bool ground, AirSpot& out) const {
    if (home(a, s, out)) {
        return true;
    }
    const bool ours = a.faction == kPlayerFaction && !s.robot;
    if (ours && (padSpot(a, s, false, out) || zoneSpot(a, s, out) || padSpot(a, s, true, out))) {
        return true;
    }
    return (ground || !ours) && findGround(a, s, a.padX, a.padY, kTrafficGroundReachM, out);
}

bool AirTraffic::padSpot(const Aircraft& a, const AircraftSpec& s, bool anyone, AirSpot& out) const {
    taken(a.id, true, now_);
    float best = std::numeric_limits<float>::max();
    for (const StarPad& pad : ports_.pads()) {
        const float w = static_cast<float>(pad.maxX + 1 - pad.minX);
        const float d = static_cast<float>(pad.maxY + 1 - pad.minY);
        const int nx = std::max(1, static_cast<int>(w / kTrafficPadM));
        const int ny = std::max(1, static_cast<int>(d / kTrafficPadM));
        for (int k = 0; k < nx * ny; ++k) {
            const float x = static_cast<float>(pad.minX) + w * (static_cast<float>(k % nx) + 0.5f) / static_cast<float>(nx);
            const float y = static_cast<float>(pad.minY) + d * (static_cast<float>(k / nx) + 0.5f) / static_cast<float>(ny);
            // The hangar behind it: one whose stand is full keeps its pad clear, or nothing could get out.
            const Stand* stand = nullptr;
            bool mine = true;
            for (const Stand& t : stands()) {
                float far = 0.0f;
                if (behind(t, x, y, pad.level, far)) {
                    stand = &t;
                    mine = fits(t, s) && !meetsTaken(boxOf(s, t.x, t.y, t.yaw), t.level);
                    break;
                }
            }
            if (!mine) {
                continue;
            }
            const float square = stand != nullptr ? stand->yaw : trafficSquare(std::atan2(pad.y - a.y, pad.x - a.x));
            for (const float yaw : {square, square + 0.5f * kTrafficPi}) {
                const CraftBox box = boxOf(s, x, y, yaw);
                const bool slabs = trafficCells(box, 0.0f, pad.level, [&](CellPos c) {
                    const Entity e = map_.inBounds(c) ? map_.buildingAt(c) : kNoEntity;
                    const Thing* thing = e != kNoEntity ? things_.registry().try_get<Thing>(e) : nullptr;
                    return thing != nullptr && defs_.get(thing->def).flag("building.landingPad");
                });
                if (!slabs || !open(box, pad.level) || meetsTaken(box, pad.level)) {
                    if (stand != nullptr) {
                        break;  // only nose out before a hangar
                    }
                    continue;
                }
                bool claimed = false;  // somebody's who is away
                for (const Aircraft& o : aircraft_.all()) {
                    const AircraftSpec* os = o.id != a.id ? aircraft_.spec(o.def) : nullptr;
                    claimed = claimed || (os != nullptr && !os->ground && o.phase != AircraftPhase::Wreck && o.padLevel == pad.level && !o.cleared &&
                                          !aircraft_.standing(o) && craftBoxesMeet(box, boxOf(*os, o.padX, o.padY, o.padYaw), kTrafficGapM));
                }
                const float far = std::hypot(x - a.padX, y - a.padY) + (stand != nullptr ? 0.0f : 10000.0f);  // a hangar before a bare pad
                if ((!claimed || anyone) && far < best) {
                    best = far;
                    out = AirSpot{x, y, yaw, pad.level, AirSpotKind::Pad};
                }
                break;
            }
        }
    }
    return best < std::numeric_limits<float>::max();
}

// Row by row from the zone's lowest corner, so that craft stand side by side and as many as can have room.
bool AirTraffic::zoneSpot(const Aircraft& a, const AircraftSpec& s, AirSpot& out) const {
    const std::set<int> zone = landing_.zoneNow();
    if (zone.empty()) {
        return false;
    }
    int minX = map_.width();
    int minY = map_.height();
    int maxX = 0;
    int maxY = 0;
    for (const int index : zone) {
        const CellPos c = map_.cellAt(index);
        minX = std::min(minX, c.x);
        minY = std::min(minY, c.y);
        maxX = std::max(maxX, c.x);
        maxY = std::max(maxY, c.y);
    }
    const int w = maxX - minX + 1;
    const int h = maxY - minY + 1;
    std::vector<uint8_t> good(static_cast<size_t>(w * h), 0);
    for (const int index : zone) {
        const CellPos c = map_.cellAt(index);
        good[static_cast<size_t>((c.y - minY) * w + c.x - minX)] = landingCellOpen(map_, things_, plants_, defs_, c, true) ? 1 : 0;
    }
    taken(a.id, true, now_);
    for (const TakenBox& t : now_) {
        if (t.level == 0) {
            trafficCells(t.box, 0.5f + kTrafficGapM, 0, [&](CellPos c) {
                if (c.x >= minX && c.y >= minY && c.x <= maxX && c.y <= maxY) {
                    good[static_cast<size_t>((c.y - minY) * w + c.x - minX)] = 0;
                }
                return true;
            });
        }
    }
    std::vector<int> sum(static_cast<size_t>((w + 1) * (h + 1)), 0);
    const auto at = [&](int x, int y) -> int& { return sum[static_cast<size_t>(y * (w + 1) + x)]; };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            at(x + 1, y + 1) = at(x, y + 1) + at(x + 1, y) - at(x, y) + good[static_cast<size_t>(y * w + x)];
        }
    }
    const int length = static_cast<int>(std::ceil(s.size[0]));
    const int width = static_cast<int>(std::ceil(s.size[1]));
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            for (int turn = 0; turn < 2; ++turn) {
                const int nx = turn == 0 ? length : width;
                const int ny = turn == 0 ? width : length;
                if (x + nx > w || y + ny > h || at(x + nx, y + ny) - at(x, y + ny) - at(x + nx, y) + at(x, y) != nx * ny) {
                    continue;
                }
                const float yaw = turn == 0 ? 0.0f : 0.5f * kTrafficPi;
                const CraftBox box = boxOf(s, static_cast<float>(minX + x) + static_cast<float>(nx) * 0.5f, static_cast<float>(minY + y) + static_cast<float>(ny) * 0.5f, yaw);
                if (open(box, 0) && !meetsTaken(box, 0)) {
                    out = AirSpot{box.x, box.y, yaw, 0, AirSpotKind::Zone};
                    return true;
                }
            }
        }
    }
    return false;
}

bool AirTraffic::findGround(const Aircraft& a, const AircraftSpec& s, float x, float y, float reach, AirSpot& out) const {
    taken(a.id, true, now_);
    const int level = a.padLevel == Map::kSkyLevel && map_.hasSkyLevel() ? Map::kSkyLevel : 0;  // a town in the air
    const float square = trafficSquare(a.yaw);
    constexpr float kStep = 3.0f;
    for (float r = 0.0f; r <= reach; r += kStep) {
        const int around = r <= 0.0f ? 1 : std::max(8, static_cast<int>(2.0f * kTrafficPi * r / (2.0f * kStep)));
        for (int k = 0; k < around; ++k) {
            const float turn = 2.0f * kTrafficPi * static_cast<float>(k) / static_cast<float>(around);
            for (const float yaw : {square, square + 0.5f * kTrafficPi}) {
                const CraftBox box = boxOf(s, x + r * std::cos(turn), y + r * std::sin(turn), yaw);
                if (open(box, level) && !meetsTaken(box, level)) {
                    out = AirSpot{box.x, box.y, yaw, level, AirSpotKind::Ground};
                    return true;
                }
            }
        }
    }
    return false;
}

// ---- On wheels ----------------------------------------------------------------------------------

const std::vector<AirTraffic::Stand>& AirTraffic::stands() const {
    if (standsAt_ == map_.buildingChanges()) {
        return stands_;
    }
    standsAt_ = map_.buildingChanges();
    stands_.clear();
    const entt::registry& reg = things_.registry();
    std::vector<Entity> found;
    reg.view<const Thing, const Footprint, const Position>().each([&](Entity e, const Thing& thing, const Footprint&, const Position&) {
        if (!reg.all_of<ConstructionSite>(e) && thing.def.valid() && defs_.get(thing.def).has("aircraftStand")) {
            found.push_back(e);
        }
    });
    std::sort(found.begin(), found.end());
    for (const Entity e : found) {
        const Def& def = defs_.get(reg.get<Thing>(e).def);
        const Footprint& foot = reg.get<Footprint>(e);
        const CellRect r = foot.rect();
        Stand s;
        s.x = static_cast<float>(r.minX) + static_cast<float>(r.sizeX) * 0.5f;
        s.y = static_cast<float>(r.minY) + static_cast<float>(r.sizeY) * 0.5f;
        s.yaw = 0.5f * kTrafficPi * static_cast<float>((5 - static_cast<int>(foot.rotation)) % 4);  // north as built, turned clockwise
        s.level = r.level;
        s.length = static_cast<float>(def.number("aircraftStand.length", 0.0));
        s.width = static_cast<float>(def.number("aircraftStand.width", 0.0));
        s.height = static_cast<float>(def.number("aircraftStand.height", 0.0));
        stands_.push_back(s);
    }
    return stands_;
}

bool AirTraffic::behind(const Stand& stand, float x, float y, int level, float& far) const {
    const float dx = x - stand.x;
    const float dy = y - stand.y;
    far = dx * std::cos(stand.yaw) + dy * std::sin(stand.yaw);
    return level == stand.level && far > 1.0f && far < kTrafficRollM && std::fabs(dy * std::cos(stand.yaw) - dx * std::sin(stand.yaw)) < kTrafficLineM;
}

bool AirTraffic::fits(const Stand& stand, const AircraftSpec& s) const {
    return s.size[0] <= stand.length && s.size[1] <= stand.width && s.size[2] <= stand.height;
}

bool AirTraffic::rolls(const CraftBox& from, float toX, float toY, int level) const {
    // All it passes over: one long box from the one place to the other.
    const float far = std::hypot(toX - from.x, toY - from.y);
    CraftBox way = from;
    way.x = 0.5f * (from.x + toX);
    way.y = 0.5f * (from.y + toY);
    way.length += far;
    const CellPos start{trafficFloor(from.x), trafficFloor(from.y), level};
    if (!map_.inBounds(start)) {
        return false;
    }
    const float floor = map_.heightAt(from.x, from.y, level);
    return trafficCells(way, kTrafficSideM - 0.5f, level, [&](CellPos c) {
        if (!map_.inBounds(c) || !map_.walkable(c) || (map_.obstacleDm(c) != 0 && !map_.isDoor(c)) ||
            std::fabs(map_.heightAt(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, level) - floor) > kTrafficStepM) {
            return false;
        }
        return !plants_.has(c) || !defs_.get(plants_.defAt(c)).flag("plant.isTree");
    });
}

bool AirTraffic::underRoof(const Aircraft& a, const AircraftSpec& s) const {
    const int level = levelAt(a.x, a.y, a.z);
    return !trafficCells(boxOf(s, a.x, a.y, a.yaw), -0.25f, level, [&](CellPos c) {
        return !map_.inBounds(c) || (map_.roof(c) == Roof::None && !map_.floorAbove(c));
    });
}

RollWay AirTraffic::wayOut(const Aircraft& a, const AircraftSpec& s, AirSpot& out) const {
    const int level = levelAt(a.x, a.y, a.z);
    const CraftBox from = boxOf(s, a.x, a.y, a.yaw);
    taken(a.id, true, now_);
    RollWay way = RollWay::None;
    for (const float side : {1.0f, -1.0f}) {
        const float dx = std::cos(a.yaw) * side;
        const float dy = std::sin(a.yaw) * side;
        for (const StarPad& pad : ports_.pads()) {
            const float along = (pad.x - a.x) * dx + (pad.y - a.y) * dy;
            const float across = (pad.y - a.y) * dx - (pad.x - a.x) * dy;
            // As far as the pad's middle, straight on.
            const float x = a.x + dx * along;
            const float y = a.y + dy * along;
            if (pad.level != level || along < 1.0f || along > kTrafficRollM || std::fabs(across) > kTrafficPadM || !pad.contains(x, y) ||
                !rolls(from, x, y, level) || !open(boxOf(s, x, y, a.yaw), level)) {
                continue;
            }
            if (meetsTaken(boxOf(s, x, y, a.yaw), level)) {
                way = RollWay::Taken;
                continue;
            }
            out = AirSpot{x, y, a.yaw, level, AirSpotKind::Pad};
            return RollWay::Open;
        }
        for (float d = 1.0f; way == RollWay::None && d <= kTrafficRollM; d += 1.0f) {
            const float x = a.x + dx * d;
            const float y = a.y + dy * d;
            if (!rolls(from, x, y, level)) {
                break;
            }
            const CraftBox box = boxOf(s, x, y, a.yaw);
            if (!open(box, level)) {
                continue;
            }
            if (meetsTaken(box, level)) {
                way = RollWay::Taken;
                break;
            }
            out = AirSpot{x, y, a.yaw, level, AirSpotKind::Ground};
            return RollWay::Open;
        }
    }
    return way;
}

bool AirTraffic::standFor(const Aircraft& a, const AircraftSpec& s, AirSpot& out) const {
    if (stands().empty()) {
        return false;
    }
    const int level = levelAt(a.x, a.y, a.z);
    taken(a.id, true, now_);
    float best = std::numeric_limits<float>::max();
    for (const Stand& t : stands()) {
        float far = 0.0f;
        if (!behind(t, a.x, a.y, level, far) || far >= best || !fits(t, s) || std::cos(a.yaw - t.yaw) < 0.99f ||
            meetsTaken(boxOf(s, t.x, t.y, t.yaw), level) || !rolls(boxOf(s, a.x, a.y, t.yaw), t.x, t.y, level)) {
            continue;
        }
        best = far;
        out = AirSpot{t.x, t.y, t.yaw, level, AirSpotKind::Pad};
    }
    return best < std::numeric_limits<float>::max();
}

// ---- Those underneath ---------------------------------------------------------------------------

int AirTraffic::clearPeople(const CraftBox& box, int level, float step) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> under;
    for (const auto [e, pos, mover] : reg.view<const Position, const Mover>().each()) {
        (void)mover;
        if (pos.level == level && craftBoxHolds(box, pos.x, pos.y, 0.4f) && !reg.all_of<Rider>(e) && aircraft_.ridden(e) == nullptr) {
            under.push_back(e);
        }
    }
    std::sort(under.begin(), under.end());
    int left = 0;
    const float c = std::cos(box.yaw);
    const float s = std::sin(box.yaw);
    for (const Entity e : under) {
        Position& pos = reg.get<Position>(e);
        const float dx = pos.x - box.x;
        const float dy = pos.y - box.y;
        const float along = dx * c + dy * s;
        const float across = dy * c - dx * s;
        // The four ways out, the shortest first; the first with floor to stand on.
        struct Way {
            float far;
            float x;
            float y;
        };
        std::array<Way, 4> ways{Way{box.length * 0.5f - along, c, s}, Way{box.length * 0.5f + along, -c, -s}, Way{box.width * 0.5f - across, -s, c},
                                Way{box.width * 0.5f + across, s, -c}};
        std::stable_sort(ways.begin(), ways.end(), [](const Way& l, const Way& r) { return l.far < r.far; });
        for (const Way& w : ways) {
            const CellPos to{trafficFloor(pos.x + w.x * (step + 0.3f)), trafficFloor(pos.y + w.y * (step + 0.3f)), level};
            if (step > 0.0f && map_.inBounds(to) && map_.walkable(to) && map_.obstacleDm(to) == 0) {
                pos.x += w.x * step;
                pos.y += w.y * step;
                Mover& mover = reg.get<Mover>(e);
                mover.vx = w.x * step;  // so that they are seen to go
                mover.vy = w.y * step;
                break;
            }
        }
        left += craftBoxHolds(box, pos.x, pos.y, 0.3f) ? 1 : 0;
    }
    return left;
}

}  // namespace colony
