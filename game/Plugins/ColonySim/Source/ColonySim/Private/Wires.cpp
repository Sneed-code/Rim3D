// Hanging power wires (docs/design/power-wires.md, sneed 2026-12-23): where they can go, how they hang, what brings them
// down, and what a torn live end does. Only + - * / and sqrt: the same on every platform.
#include "ColonySim/Wires.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Power.h"
#include "ColonySim/Random.h"
#include "ColonySim/Roads.h"
#include "ColonySim/Solids.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace colony {

namespace {

constexpr float kWireWallTopM = Map::kLevelHeightM;
constexpr float kWireBracketDropM = 0.32f;   // a wall's bracket sits this far under its top
constexpr float kWireBracketOutM = 0.24f;    // and this far off its face
constexpr float kWireSampleM = 0.4f;
constexpr int64_t kWireSlowSteps = 30;
constexpr float kWireSlideM = 0.1f;          // a step: 3 m a second down the pole

float wireDist2D(float x0, float y0, float x1, float y1) {
    return std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
}

float wireDist(const WirePoint& a, const WirePoint& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

bool wireIn(const CellRect& r, int x, int y) {
    return x >= r.minX && y >= r.minY && x < r.minX + r.sizeX && y < r.minY + r.sizeY;
}

// The least distance between two segments, and how far along each (0 to 1).
float wireSegments(const WirePoint& p1, const WirePoint& q1, const WirePoint& p2, const WirePoint& q2, float& s, float& t) {
    const float d1x = q1.x - p1.x, d1y = q1.y - p1.y, d1z = q1.z - p1.z;
    const float d2x = q2.x - p2.x, d2y = q2.y - p2.y, d2z = q2.z - p2.z;
    const float rx = p1.x - p2.x, ry = p1.y - p2.y, rz = p1.z - p2.z;
    const float a = d1x * d1x + d1y * d1y + d1z * d1z;
    const float e = d2x * d2x + d2y * d2y + d2z * d2z;
    const float f = d2x * rx + d2y * ry + d2z * rz;
    const float c = d1x * rx + d1y * ry + d1z * rz;
    const float b = d1x * d2x + d1y * d2y + d1z * d2z;
    const float den = a * e - b * b;
    s = den > 1.0e-9f ? std::clamp((b * f - c * e) / den, 0.0f, 1.0f) : 0.0f;
    t = e > 1.0e-9f ? (b * s + f) / e : 0.0f;
    if (t < 0.0f || t > 1.0f) {
        t = std::clamp(t, 0.0f, 1.0f);
        s = a > 1.0e-9f ? std::clamp((b * t - c) / a, 0.0f, 1.0f) : 0.0f;
    }
    const WirePoint u{p1.x + d1x * s, p1.y + d1y * s, p1.z + d1z * s};
    const WirePoint v{p2.x + d2x * t, p2.y + d2y * t, p2.z + d2z * t};
    return wireDist(u, v);
}

std::string wireTooFar(float ground, float most) {
    return "too far: " + std::to_string(static_cast<int>(std::ceil(ground))) + " m, and the longest here is " +
           std::to_string(static_cast<int>(most)) + " m; put a pole between";
}

}  // namespace

WirePoint WireSpan::at(float t) const {
    return WirePoint{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t - 4.0f * sag * t * (1.0f - t)};
}

WireRules WireRules::read(const DefDatabase& defs) {
    WireRules r;
    const Def* d = defs.find("Rules", "WireRules");
    if (d == nullptr) {
        return r;
    }
    const auto num = [&](const char* key, float& v) { v = static_cast<float>(d->number(key, v)); };
    const auto whole = [&](const char* key, int& v) { v = static_cast<int>(d->integer(key, v)); };
    num("minClearM", r.minClearM);
    num("roadClearM", r.roadClearM);
    num("touchM", r.touchM);
    num("copperPerM", r.copperPerM);
    num("hitPoints", r.hitPoints);
    num("hitRadiusM", r.hitRadiusM);
    num("insulatorRadiusM", r.insulatorRadiusM);
    num("machineSpanM", r.machineSpanM);
    num("machinePull", r.machinePull);
    whole("machineWires", r.machineWires);
    whole("wallWires", r.wallWires);
    num("mastTopM", r.mastTopM);
    num("wallMastM", r.wallMastM);
    num("climbPerStep", r.climbPerStep);
    num("reachM", r.reachM);
    num("workSteps", r.workSteps);
    num("shockDamage", r.shockDamage);
    num("shockDamageWet", r.shockDamageWet);
    num("shockReachM", r.shockReachM);
    whole("waterReach", r.waterReach);
    whole("stunSteps", r.stunSteps);
    whole("shockEverySteps", r.shockEverySteps);
    num("sparkFireChance", r.sparkFireChance);
    num("throwSpeed", r.throwSpeed);
    num("throwUp", r.throwUp);
    num("burnPerSecond", r.burnPerSecond);
    num("fireReachM", r.fireReachM);
    num("refund", r.refund);
    whole("coilSteps", r.coilSteps);
    r.machinePull = std::max(1.0f, r.machinePull);
    r.climbPerStep = std::max(0.001f, r.climbPerStep);
    r.workSteps = std::max(1.0f, r.workSteps);
    r.shockEverySteps = std::max(1, r.shockEverySteps);
    return r;
}

Wires::Wires(Map& map, Things& things, const DefDatabase& defs, std::vector<Event>& events)
    : map_(map), things_(things), defs_(defs), events_(events), rules_(WireRules::read(defs)), poleOf_(defs.size(), -1) {
    const Def* r = defs.find("Rules", "WireRules");
    material_ = defs.idOf("Things", r != nullptr ? r->text("material", "Copper") : "Copper");
    burn_ = defs.idOf("DamageTypes", "Burn");
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& d = defs.get(id);
        if (!d.has("wires")) {
            continue;
        }
        WirePoleSpec p;
        p.span = static_cast<float>(d.number("wires.span", p.span));
        p.pull = std::max(1.0f, static_cast<float>(d.number("wires.pull", p.pull)));
        p.bodyFoot = static_cast<float>(d.number("wires.bodyFoot", p.bodyFoot));
        p.bodyTop = static_cast<float>(d.number("wires.bodyTop", p.bodyTop));
        p.core = static_cast<float>(d.number("wires.core", p.core));
        for (size_t i = 0; i + 2 < d.count("wires.insulators"); i += 3) {
            p.insulators.push_back(WirePoint{static_cast<float>(d.numberAt("wires.insulators", i)),
                                             static_cast<float>(d.numberAt("wires.insulators", i + 1)),
                                             static_cast<float>(d.numberAt("wires.insulators", i + 2))});
        }
        if (!p.insulators.empty()) {
            poleOf_[id.value] = static_cast<int>(poles_.size());
            poles_.push_back(std::move(p));
        }
    }
}

const WirePoleSpec* Wires::pole(DefId def) const {
    const int i = def.valid() && def.value < poleOf_.size() ? poleOf_[def.value] : -1;
    return i < 0 ? nullptr : &poles_[static_cast<size_t>(i)];
}

float Wires::buildingTop(Entity building, CellPos c) const {
    const Passage passage = map_.passage(c);
    if (passage == Passage::Door || (passage == Passage::Blocked && map_.obstacleDm(c) >= kObstacleTallDm)) {
        return kWireWallTopM;
    }
    float top = static_cast<float>(map_.obstacleDm(c)) * 0.1f;
    const Position* at = things_.registry().try_get<Position>(building);
    for (const SolidPlate& p : map_.solids().platesOf(building)) {
        if (at != nullptr) {
            top = std::max(top, p.zMax);
        }
    }
    return top;
}

// ---- Ends ---------------------------------------------------------------------------------------

struct WireHolder {
    Entity building = kNoEntity;
    bool built = false;
    DefId def;
    CellRect rect;
    Rot4 rot = Rot4::North;
    int sizeX = 1;
    int sizeY = 1;
    bool fresh = false;  // only a plan, nobody has begun on it
};

namespace {

WirePoint wireMiddle(const CellRect& r) {
    return WirePoint{static_cast<float>(r.minX) + static_cast<float>(r.sizeX) * 0.5f, static_cast<float>(r.minY) + static_cast<float>(r.sizeY) * 0.5f, 0.0f};
}

// Whether a level line from p towards `to` passes nearer than `near` to q on its way.
bool wirePasses(float px, float py, WirePoint to, float qx, float qy, float near) {
    const float dx = to.x - px;
    const float dy = to.y - py;
    const float length = std::max(0.001f, std::sqrt(dx * dx + dy * dy));
    const float along = ((qx - px) * dx + (qy - py) * dy) / length;
    return along > 0.0f && std::abs((qx - px) * dy - (qy - py) * dx) / length < near;
}

WireHolder wireHolderAt(const Map& map, const Things& things, const Construction* construction, CellPos c) {
    WireHolder h;
    if (!map.inBounds(c)) {
        return h;
    }
    const entt::registry& reg = things.registry();
    if (const Entity b = map.buildingAt(c); b != kNoEntity && reg.valid(b) && reg.all_of<Thing, Footprint>(b)) {
        const Footprint& f = reg.get<Footprint>(b);
        return WireHolder{b, true, reg.get<Thing>(b).def, f.rect(), f.rotation, f.sizeX, f.sizeY, false};
    }
    if (construction != nullptr) {
        if (const Entity s = construction->buildingSiteAt(c); s != kNoEntity && reg.valid(s) && reg.all_of<Thing, ConstructionSite>(s)) {
            const ConstructionSite& site = reg.get<ConstructionSite>(s);
            return WireHolder{s, false, reg.get<Thing>(s).def, site.rect(), site.rotation, site.sizeX, site.sizeY,
                              site.stage == ConstructionStage::Blueprint};
        }
    }
    return h;
}

}  // namespace

std::string Wires::whyNoEnd(CellPos cell) const {
    const WireHolder h = wireHolderAt(map_, things_, links_.construction, cell);
    if (h.building == kNoEntity) {
        return "a wire needs something to hang from: a pole, a machine that uses power, or a wall";
    }
    if (pole(h.def) != nullptr) {
        return std::string();
    }
    const Def& d = defs_.get(h.def);
    if (d.has("power")) {
        return d.flag("power.transmitter") ? "a conduit lies on the ground; put a pole beside it" : std::string();
    }
    if (links_.construction != nullptr && links_.construction->isWallDef(h.def)) {
        return std::string();
    }
    return "a wire can't be fastened to a " + d.label();
}

WireEnd Wires::endAt(const WireAnchor& anchor, WirePoint towards) const {
    return endOf(wireHolderAt(map_, things_, links_.construction, anchor.cell), anchor, towards);
}

WireEnd Wires::endOf(const WireHolder& h, const WireAnchor& anchor, WirePoint towards) const {
    WireEnd e;
    if (!h.def.valid()) {
        return e;
    }
    const float midX = static_cast<float>(h.rect.minX) + static_cast<float>(h.rect.sizeX) * 0.5f;
    const float midY = static_cast<float>(h.rect.minY) + static_cast<float>(h.rect.sizeY) * 0.5f;
    const float floor = map_.heightAt(midX, midY, h.rect.level);
    e.building = h.building;
    e.built = h.built;
    e.rect = h.rect;
    e.foot = floor;
    if (const WirePoleSpec* p = pole(h.def)) {
        const WirePoint& i = p->insulators[std::min<size_t>(anchor.slot, p->insulators.size() - 1)];
        e.kind = WireEndKind::Pole;
        footprintPoint(h.rect, h.sizeX, h.sizeY, h.rot, static_cast<float>(h.sizeX) * 0.5f + i.x,
                       static_cast<float>(h.sizeY) * 0.5f + i.y, e.at.x, e.at.y);
        e.at.z = floor + i.z;
        e.mastFrom = e.at.z;
        e.span = p->span;
        e.pull = p->pull;
        e.bodyFoot = p->bodyFoot;
        e.bodyTop = p->bodyTop;
        e.ownRungs = true;
        float bx = 0.0f, by = 0.0f;
        footprintPoint(h.rect, h.sizeX, h.sizeY, h.rot, static_cast<float>(h.sizeX) * 0.5f, static_cast<float>(h.sizeY) * 0.5f - 1.0f, bx, by);
        e.rungX = bx - midX;
        e.rungY = by - midY;
        return e;
    }
    e.span = rules_.machineSpanM;
    e.pull = rules_.machinePull;
    const Def& d = defs_.get(h.def);
    if (d.has("power") && !d.flag("power.transmitter")) {
        const float top = h.built ? buildingTop(h.building, anchor.cell) : 1.0f;
        e.kind = WireEndKind::Machine;
        e.mastFrom = floor + std::max(0.2f, top - 0.1f);
        e.at = WirePoint{midX, midY, floor + std::max(rules_.mastTopM, top + 0.45f)};
        e.bodyFoot = 0.5f * static_cast<float>(std::min(h.rect.sizeX, h.rect.sizeY)) + 0.35f;
        e.bodyTop = std::min(e.bodyFoot, 0.55f);
        return e;
    }
    if (links_.construction == nullptr || !links_.construction->isWallDef(h.def)) {
        e.building = kNoEntity;
        return e;
    }
    e.kind = WireEndKind::Wall;
    if (anchor.high) {
        e.mastFrom = floor + kWireWallTopM;
        e.at = WirePoint{midX, midY, e.mastFrom + rules_.wallMastM};
        e.bodyFoot = 0.85f;
        e.bodyTop = 0.6f;
        return e;
    }
    // The face that looks most towards the other end, and has open air in front of it.
    static constexpr int kSides[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    const float dx = towards.x - midX;
    const float dy = towards.y - midY;
    int best = -1;
    float bestDot = -std::numeric_limits<float>::max();
    for (int i = 0; i < 4; ++i) {
        const CellPos n{anchor.cell.x + kSides[i][0], anchor.cell.y + kSides[i][1], anchor.cell.level};
        const bool open = map_.inBounds(n) && !(map_.passage(n) == Passage::Blocked && map_.obstacleDm(n) >= kObstacleTallDm) &&
                          map_.passage(n) != Passage::Door && map_.terrain(n) != Terrain::Rock;
        const float dot = dx * static_cast<float>(kSides[i][0]) + dy * static_cast<float>(kSides[i][1]) - (open ? 0.0f : 1.0e6f);
        if (dot > bestDot) {
            bestDot = dot;
            best = i;
        }
    }
    const float out = 0.5f + kWireBracketOutM;
    e.at = WirePoint{midX + static_cast<float>(kSides[best][0]) * out, midY + static_cast<float>(kSides[best][1]) * out,
                     floor + kWireWallTopM - kWireBracketDropM};
    e.mastFrom = e.at.z;
    e.foot = map_.heightAt(e.at.x, e.at.y, h.rect.level);
    e.bodyFoot = 0.75f;
    e.bodyTop = 0.45f;
    return e;
}

WireSpan Wires::spanOf(const WireEnd& a, const WireEnd& b) const {
    WireSpan s;
    s.a = a.at;
    s.b = b.at;
    s.ground = wireDist2D(a.at.x, a.at.y, b.at.x, b.at.y);
    s.sag = s.ground * s.ground / (8.0f * std::min(a.pull, b.pull));
    const float chord = wireDist(a.at, b.at);
    s.length = s.ground > 0.01f ? chord * (1.0f + (8.0f / 3.0f) * (s.sag / s.ground) * (s.sag / s.ground)) : chord;
    return s;
}

// ---- Clearance ----------------------------------------------------------------------------------

// What the wire would run through at this point, or empty.
std::string Wires::solidAt(float x, float y, float z, const WireEnd& a, const WireEnd& b) const {
    const int cx = static_cast<int>(std::floor(x));
    const int cy = static_cast<int>(std::floor(y));
    if (wireIn(a.rect, cx, cy) || wireIn(b.rect, cx, cy) || !map_.inBounds(CellPos{cx, cy, 0})) {
        return std::string();
    }
    for (int level = 0; level < Map::kLevels; ++level) {
        const CellPos c{cx, cy, level};
        const float floor = map_.groundHeight(c);
        if (z < floor - rules_.touchM) {
            break;
        }
        if (level == 0 && (map_.terrain(c) == Terrain::Rock || map_.roof(c) == Roof::Thick)) {
            if (z < floor + map_.rockHeight(c) + rules_.touchM) {
                return "rock is in the way";
            }
            continue;
        }
        if (level > 0 && map_.terrain(c) == Terrain::UpperFloor && z < floor + rules_.touchM) {
            return "a floor is in the way";
        }
        if (const Entity e = map_.buildingAt(c); e != kNoEntity && things_.registry().valid(e)) {
            const Thing* thing = things_.registry().try_get<Thing>(e);
            if (z < floor + buildingTop(e, c) + rules_.touchM) {
                return "a " + (thing != nullptr ? defs_.get(thing->def).label() : std::string("building")) + " is in the way";
            }
        }
        if (map_.roof(c) == Roof::Thin && z > floor + kWireWallTopM - rules_.touchM && z < floor + kWireWallTopM + rules_.touchM) {
            return "a roof is in the way";
        }
    }
    if (links_.pitchedRoofs != nullptr) {
        int level = 0;
        float top = 0.0f;
        if (links_.pitchedRoofs->coverAt(x, y, 0, level, top) &&
            z > map_.groundHeight(CellPos{cx, cy, level}) + kWireWallTopM * 0.0f && z < top + rules_.touchM) {
            return "a roof is in the way";
        }
    }
    return std::string();
}

std::string Wires::whyBlocked(const WireEnd& a, const WireEnd& b, const WireSpan& s, float& clearance, std::string* warning) const {
    clearance = std::numeric_limits<float>::max();
    const int n = std::max(2, static_cast<int>(s.ground / kWireSampleM) + 1);
    CellPos last{-1, -1, -1};
    for (int i = 0; i <= n; ++i) {
        const WirePoint p = s.at(static_cast<float>(i) / static_cast<float>(n));
        if (std::string why = solidAt(p.x, p.y, p.z, a, b); !why.empty()) {
            return why;
        }
        const int cx = static_cast<int>(std::floor(p.x));
        const int cy = static_cast<int>(std::floor(p.y));
        const CellPos ground{cx, cy, 0};
        if (!map_.inBounds(ground)) {
            return "it would leave the map";
        }
        // The highest floor under it.
        int underLevel = 0;
        const float under = wireGround(map_, p.x, p.y, p.z, &underLevel);
        const float room = p.z - under;
        clearance = std::min(clearance, room);
        const bool endCell = wireIn(a.rect, cx, cy) || wireIn(b.rect, cx, cy);
        if (!endCell && room < rules_.minClearM) {
            return "it would hang too low to walk under; use a taller pole or a shorter wire";
        }
        if (underLevel == 0 && room < rules_.roadClearM && links_.roads != nullptr) {
            const RoadZone zone = links_.roads->zoneAt(ground);
            if (zone == RoadZone::Carriageway || zone == RoadZone::Crossing) {
                return "it would hang too low over the road for a truck; use taller poles";
            }
        }
        if (warning != nullptr && warning->empty() && links_.plants != nullptr && !(ground == last)) {
            last = ground;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    float tx = 0.0f, ty = 0.0f, radius = 0.0f, height = 0.0f;
                    const CellPos t{cx + dx, cy + dy, 0};
                    if (map_.inBounds(t) && links_.plants->trunkOf(t, tx, ty, radius, height) && height > room) {
                        *warning = "a tree is close: it can tear the wire when it falls or burns";
                    }
                }
            }
        }
    }
    return std::string();
}

// ---- Planning -----------------------------------------------------------------------------------

int Wires::wiresAt(const CellRect& rect) const {
    int n = 0;
    for (const Wire& w : wires_) {
        n += rect.contains(w.a.cell) ? 1 : 0;
        n += rect.contains(w.b.cell) ? 1 : 0;
    }
    return n;
}

// The way a pole faces once a wire leaves it for `towards`: its arms square to its first wire, as long as it is only a plan.
Rot4 Wires::facing(const WireHolder& h, WirePoint towards) const {
    if (!h.fresh || h.sizeX != h.sizeY || pole(h.def) == nullptr || wiresAt(h.rect) > 0) {
        return h.rot;
    }
    const WirePoint m = wireMiddle(h.rect);
    return std::abs(towards.x - m.x) > std::abs(towards.y - m.y) ? Rot4::East : Rot4::North;
}

// The insulator a wire towards `towards` is tied to. Never one from which it would run through the pole itself; then one with
// no wire, or whose one wire leaves the other way (a line running through shares it); then one that keeps it off the others.
uint8_t Wires::freeSlot(const WireHolder& h, const WirePoleSpec& spec, WirePoint towards) const {
    const WirePoint m = wireMiddle(h.rect);
    std::vector<WirePoint> held;
    for (const WirePoint& i : spec.insulators) {
        WirePoint at;
        footprintPoint(h.rect, h.sizeX, h.sizeY, h.rot, static_cast<float>(h.sizeX) * 0.5f + i.x, static_cast<float>(h.sizeY) * 0.5f + i.y, at.x, at.y);
        at.z = i.z;
        held.push_back(at);
    }
    uint8_t best = 0;
    int least = std::numeric_limits<int>::max();
    for (size_t slot = 0; slot < held.size(); ++slot) {
        const WirePoint& at = held[slot];
        int cost = wirePasses(at.x, at.y, towards, m.x, m.y, spec.core) ? 10000 : 0;
        for (size_t other = 0; other < held.size(); ++other) {
            if (other != slot && std::abs(held[other].z - at.z) < 0.15f && wirePasses(at.x, at.y, towards, held[other].x, held[other].y, 0.09f)) {
                cost += 10;
            }
        }
        int count = 0;
        bool sameWay = false;
        for (const Wire& w : wires_) {
            for (int k = 0; k < 2; ++k) {
                const WireAnchor& here = k == 0 ? w.a : w.b;
                const WireAnchor& there = k == 0 ? w.b : w.a;
                if (here.slot != slot || !h.rect.contains(here.cell)) {
                    continue;
                }
                ++count;
                const float dx = static_cast<float>(there.cell.x) + 0.5f - m.x;
                const float dy = static_cast<float>(there.cell.y) + 0.5f - m.y;
                sameWay = sameWay || dx * (towards.x - m.x) + dy * (towards.y - m.y) > 0.0f;
            }
        }
        if (count >= 2 || sameWay) {
            cost += 100 * (1 + count);
        }
        if (cost < least) {
            least = cost;
            best = static_cast<uint8_t>(slot);
        }
    }
    return best;
}

WirePlan Wires::plan(CellPos a, CellPos b) const {
    WirePlan best;
    best.a.cell = a;
    best.b.cell = b;
    for (const CellPos c : {a, b}) {
        if (best.whyNot = whyNoEnd(c); !best.whyNot.empty()) {
            return best;
        }
    }
    WireHolder ha = wireHolderAt(map_, things_, links_.construction, a);
    WireHolder hb = wireHolderAt(map_, things_, links_.construction, b);
    if (ha.building == hb.building) {
        best.whyNot = "a wire runs between two different things";
        return best;
    }
    // Always the building's own first cell, so the same two are found again.
    const CellPos ca{ha.rect.minX, ha.rect.minY, ha.rect.level};
    const CellPos cb{hb.rect.minX, hb.rect.minY, hb.rect.level};
    ha.rot = facing(ha, wireMiddle(hb.rect));
    hb.rot = facing(hb, wireMiddle(ha.rect));
    for (const Wire& w : wires_) {
        if ((ha.rect.contains(w.a.cell) && hb.rect.contains(w.b.cell)) || (ha.rect.contains(w.b.cell) && hb.rect.contains(w.a.cell))) {
            best.whyNot = "there is a wire between those already";
            return best;
        }
    }
    WireAnchor aa{ca, false, 0};
    WireAnchor bb{cb, false, 0};
    for (int k = 0; k < 2; ++k) {
        const WireHolder& h = k == 0 ? ha : hb;
        const WirePoleSpec* p = pole(h.def);
        const bool machine = p == nullptr && defs_.get(h.def).has("power");
        const int most = p != nullptr ? static_cast<int>(p->insulators.size()) * 2 : machine ? rules_.machineWires : rules_.wallWires;
        if (wiresAt(h.rect) >= most) {
            best.whyNot = "that " + defs_.get(h.def).label() + " holds as many wires as it can (" + std::to_string(most) + ")";
            return best;
        }
        if (p != nullptr) {
            (k == 0 ? aa : bb).slot = freeSlot(h, *p, wireMiddle(k == 0 ? hb.rect : ha.rect));
        }
    }
    for (int tries = 0; tries < 4; ++tries) {
        aa.high = (tries & 1) != 0;
        bb.high = (tries & 2) != 0;
        const WireEnd ea = endOf(ha, aa, wireMiddle(hb.rect));
        const WireEnd eb = endOf(hb, bb, wireMiddle(ha.rect));
        if ((aa.high && ea.kind != WireEndKind::Wall) || (bb.high && eb.kind != WireEndKind::Wall)) {
            continue;
        }
        WirePlan p;
        p.a = aa;
        p.b = bb;
        p.span = spanOf(ea, eb);
        p.maxSpan = std::min(ea.span, eb.span);
        p.copper = std::max(1, static_cast<int>(std::ceil(p.span.length * rules_.copperPerM)));
        p.whyNot = whyBlocked(ea, eb, p.span, p.clearance, &p.warning);
        if (p.span.ground > p.maxSpan) {
            p.whyNot = wireTooFar(p.span.ground, p.maxSpan);
        }
        if (tries == 0 || p.whyNot.empty()) {
            best = p;
        }
        if (p.whyNot.empty() || p.span.ground > p.maxSpan) {
            break;
        }
    }
    return best;
}

WirePlan Wires::planToNew(CellPos a, DefId poleDef, CellPos origin) const {
    WirePlan p;
    p.a.cell = a;
    p.b.cell = origin;
    const WirePoleSpec* spec = pole(poleDef);
    if (spec == nullptr) {
        p.whyNot = "that is no pole";
        return p;
    }
    if (p.whyNot = whyNoEnd(a); !p.whyNot.empty()) {
        return p;
    }
    const Def& def = defs_.get(poleDef);
    WireHolder h = wireHolderAt(map_, things_, links_.construction, a);
    const int sizeX = std::max(1, static_cast<int>(def.numberAt("size", 0, 1.0)));
    const int sizeY = std::max(1, static_cast<int>(def.numberAt("size", 1, 1.0)));
    WireHolder next;
    next.def = poleDef;
    next.rect = footprintRect(origin, sizeX, sizeY, Rot4::North);
    next.sizeX = sizeX;
    next.sizeY = sizeY;
    next.fresh = true;
    next.rot = facing(next, wireMiddle(h.rect));
    const WirePoint middle = wireMiddle(next.rect);
    h.rot = facing(h, middle);
    p.b.slot = freeSlot(next, *spec, wireMiddle(h.rect));
    const int most = pole(h.def) != nullptr          ? static_cast<int>(pole(h.def)->insulators.size()) * 2
                     : defs_.get(h.def).has("power") ? rules_.machineWires
                                                     : rules_.wallWires;
    if (wiresAt(h.rect) >= most) {
        p.whyNot = "that " + defs_.get(h.def).label() + " holds as many wires as it can (" + std::to_string(most) + ")";
        return p;
    }
    const WireEnd eb = endOf(next, p.b, wireMiddle(h.rect));
    p.a = WireAnchor{CellPos{h.rect.minX, h.rect.minY, h.rect.level}, false, 0};
    if (const WirePoleSpec* from = pole(h.def)) {
        p.a.slot = freeSlot(h, *from, middle);
    }
    WirePlan best = p;
    for (int tries = 0; tries < 2; ++tries) {
        p.a.high = tries == 1;
        const WireEnd ea = endOf(h, p.a, middle);
        if (p.a.high && ea.kind != WireEndKind::Wall) {
            break;
        }
        p.span = spanOf(ea, eb);
        p.maxSpan = std::min(ea.span, eb.span);
        p.copper = std::max(1, static_cast<int>(std::ceil(p.span.length * rules_.copperPerM)));
        p.warning.clear();
        p.whyNot = whyBlocked(ea, eb, p.span, p.clearance, &p.warning);
        if (p.span.ground > p.maxSpan) {
            p.whyNot = wireTooFar(p.span.ground, p.maxSpan);
        }
        if (tries == 0 || p.whyNot.empty()) {
            best = p;
        }
        if (p.whyNot.empty() || p.span.ground > p.maxSpan) {
            break;
        }
    }
    return best;
}

uint32_t Wires::place(CellPos a, CellPos b, std::string& error) {
    const WirePlan p = plan(a, b);
    if (!p.whyNot.empty()) {
        error = p.whyNot;
        return 0;
    }
    for (int k = 0; k < 2 && links_.construction != nullptr; ++k) {  // a planned pole turns square to its first wire
        const WireHolder h = wireHolderAt(map_, things_, links_.construction, k == 0 ? p.a.cell : p.b.cell);
        const WireHolder other = wireHolderAt(map_, things_, links_.construction, k == 0 ? p.b.cell : p.a.cell);
        if (const Rot4 rot = facing(h, wireMiddle(other.rect)); rot != h.rot) {
            things_.registry().get<ConstructionSite>(h.building).rotation = rot;
        }
    }
    Wire w;
    w.id = nextId_++;
    w.a = p.a;
    w.b = p.b;
    wires_.push_back(w);
    cached_.emplace_back();
    cache(wires_.size() - 1);
    changed();
    return w.id;
}

bool Wires::remove(uint32_t id, bool on, std::string& error) {
    for (size_t i = 0; i < wires_.size(); ++i) {
        Wire& w = wires_[i];
        if (w.id != id) {
            continue;
        }
        if (on && w.state == WireState::Planned) {
            giveBack(cached_[i].ends[0], w.copper);
            tearDown(i);
        } else {
            w.remove = on;
            changed();
        }
        return true;
    }
    error = "that wire is gone";
    return false;
}

bool Wires::finish(uint32_t id) {
    for (size_t i = 0; i < wires_.size(); ++i) {
        if (wires_[i].id == id) {
            wires_[i].copper += copperMissing(wires_[i]);
            fastened(id, 0);
            fastened(id, 1);
            return true;
        }
    }
    return false;
}

// ---- Asking -------------------------------------------------------------------------------------

const Wire* Wires::find(uint32_t id) const {
    const auto it = std::lower_bound(wires_.begin(), wires_.end(), id, [](const Wire& w, uint32_t v) { return w.id < v; });
    return it != wires_.end() && it->id == id ? &*it : nullptr;
}

WireEnd Wires::end(const Wire& wire, int which) const {
    const WireAnchor& here = which == 0 ? wire.a : wire.b;
    const WireAnchor& there = which == 0 ? wire.b : wire.a;
    const WireHolder other = wireHolderAt(map_, things_, links_.construction, there.cell);
    WirePoint towards{static_cast<float>(there.cell.x) + 0.5f, static_cast<float>(there.cell.y) + 0.5f, 0.0f};
    if (other.building != kNoEntity) {
        towards.x = static_cast<float>(other.rect.minX) + static_cast<float>(other.rect.sizeX) * 0.5f;
        towards.y = static_cast<float>(other.rect.minY) + static_cast<float>(other.rect.sizeY) * 0.5f;
    }
    return endAt(here, towards);
}

float wireGround(const Map& map, float x, float y, float below, int* level) {
    int on = 0;
    float ground = map.heightAt(x, y, 0);
    for (int up = 1; up < Map::kLevels; ++up) {
        const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), up};
        if (map.inBounds(c) && map.terrain(c) == Terrain::UpperFloor && map.groundHeight(c) < below) {
            ground = map.groundHeight(c);
            on = up;
        }
    }
    if (level != nullptr) {
        *level = on;
    }
    return ground;
}

WireSpan Wires::span(const Wire& wire) const {
    const auto i = static_cast<size_t>(&wire - wires_.data());
    return i < cached_.size() ? cached_[i].span : spanOf(end(wire, 0), end(wire, 1));
}

bool Wires::live(const Wire& wire, int which) const {
    if (links_.power == nullptr) {
        return false;
    }
    const PowerNetView* net = links_.power->net(links_.power->wireNetAt((which == 0 ? wire.a : wire.b).cell));
    return net != nullptr && net->satisfied && (net->generation > 0.0 || net->stored > 0.0) && !links_.power->blackout();
}

WireTail Wires::tailOf(const Wire& w, const Cached& c, int which) const {
    WireTail t;
    const WireEnd& e = c.ends[which];
    const bool loose = w.state == WireState::Broken;
    if (!loose || !e.built) {
        return t;
    }
    t.there = true;
    t.top = e.at;
    t.length = std::max(0.3f, c.span.length * (which == 0 ? w.breakAt : 1.0f - w.breakAt));
    const WirePoint& far = which == 0 ? c.span.b : c.span.a;
    const float d = std::max(0.01f, c.span.ground);
    const float ux = (far.x - t.top.x) / d;
    const float uy = (far.y - t.top.y) / d;
    // It falls the way it was pulled, off the pole's foot, and is never quite straight on the ground.
    float footX = t.top.x + ux * 0.5f;
    float footY = t.top.y + uy * 0.5f;
    const float ground = wireGround(map_, footX, footY, t.top.z, &t.level);
    const int level = t.level;
    const float drop = t.top.z - ground;
    if (t.length <= drop) {
        t.foot = WirePoint{t.top.x + ux * 0.15f, t.top.y + uy * 0.15f, t.top.z - t.length};
        t.tip = t.foot;
        return t;
    }
    t.onGround = true;
    t.foot = WirePoint{footX, footY, ground};
    const float lie = std::min((t.length - drop) * 0.85f, std::max(0.0f, d - 0.6f));
    float x = footX;
    float y = footY;
    // Along the ground until something stands in its way.
    for (float run = 0.0f; run < lie; run += 0.25f) {
        const float nx = footX + ux * run;
        const float ny = footY + uy * run;
        const CellPos cell{static_cast<int>(std::floor(nx)), static_cast<int>(std::floor(ny)), level};
        if (!map_.inBounds(cell) || (map_.passage(cell) == Passage::Blocked && !e.rect.contains(cell)) ||
            (level > 0 && map_.terrain(cell) != Terrain::UpperFloor)) {
            break;
        }
        x = nx;
        y = ny;
    }
    t.tip = WirePoint{x, y, wireGround(map_, x, y, t.top.z)};
    return t;
}

WireTail Wires::tail(const Wire& wire, int which) const {
    const auto i = static_cast<size_t>(&wire - wires_.data());
    if (i >= cached_.size()) {
        return WireTail{};
    }
    WireTail t = cached_[i].tails[which];
    t.live = t.there && !takingDown(wire) && live(wire, which);
    return t;
}

int Wires::copperMissing(const Wire& wire) const {
    return std::max(0, std::max(1, static_cast<int>(std::ceil(span(wire).length * rules_.copperPerM))) - wire.copper);
}

bool Wires::takingDown(const Wire& wire) const {
    if (wire.remove) {
        return true;
    }
    const auto i = static_cast<size_t>(&wire - wires_.data());
    for (int k = 0; k < 2 && i < cached_.size(); ++k) {
        const WireEnd& e = cached_[i].ends[k];
        if (e.built && things_.registry().valid(e.building) && things_.registry().all_of<MarkedForDeconstruct>(e.building)) {
            return true;
        }
    }
    return false;
}

bool Wires::wantsWork(const Wire& wire, std::string* why) const {
    const auto i = static_cast<size_t>(&wire - wires_.data());
    if (i >= cached_.size()) {
        return false;
    }
    const Cached& c = cached_[i];
    if (takingDown(wire)) {
        return wire.state != WireState::Planned && (c.ends[0].built || c.ends[1].built);
    }
    if (wire.state == WireState::Strung) {
        return false;
    }
    if (!c.ends[0].built || !c.ends[1].built) {
        if (why != nullptr) {
            *why = "waiting for both ends to be built";
        }
        return false;
    }
    if (!c.blocked.empty()) {
        if (why != nullptr) {
            *why = c.blocked;
        }
        return false;
    }
    return true;
}

bool Wires::holdsUp(Entity building) const {
    for (size_t i = 0; i < wires_.size(); ++i) {
        if (wires_[i].state != WireState::Planned && (cached_[i].ends[0].building == building || cached_[i].ends[1].building == building)) {
            return true;
        }
    }
    return false;
}

uint32_t Wires::nearest(WirePoint p, WirePoint q, float reach, float* along) const {
    uint32_t best = 0;
    float bestDist = reach;
    for (size_t i = 0; i < wires_.size(); ++i) {
        const Cached& c = cached_[i];
        if (std::max(p.x, q.x) < c.minX - reach || std::min(p.x, q.x) > c.maxX + reach || std::max(p.y, q.y) < c.minY - reach ||
            std::min(p.y, q.y) > c.maxY + reach) {
            continue;
        }
        const int n = std::max(4, static_cast<int>(c.span.ground));
        for (int k = 0; k < n; ++k) {
            float s = 0.0f, t = 0.0f;
            const float d = wireSegments(p, q, c.span.at(static_cast<float>(k) / static_cast<float>(n)),
                                         c.span.at(static_cast<float>(k + 1) / static_cast<float>(n)), s, t);
            if (d < bestDist) {
                bestDist = d;
                best = wires_[i].id;
                if (along != nullptr) {
                    *along = s;
                }
            }
        }
    }
    return best;
}

void Wires::views(std::vector<WireView>& out) const {
    out.clear();
    out.reserve(wires_.size());
    for (size_t i = 0; i < wires_.size(); ++i) {
        const Wire& w = wires_[i];
        const Cached& c = cached_[i];
        WireView v;
        v.id = w.id;
        v.state = w.state;
        v.span = c.span;
        v.breakAt = w.breakAt;
        v.remove = takingDown(w);
        for (int k = 0; k < 2; ++k) {
            const auto n = static_cast<size_t>(k);
            v.mastFrom[n] = c.ends[k].mastFrom;
            v.kinds[n] = c.ends[k].kind;
            v.tails[n] = tail(w, k);
        }
        v.live = live(w, 0);
        wantsWork(w, &v.blocked);
        out.push_back(std::move(v));
    }
}

void Wires::links(std::vector<WireLink>& out) const {
    out.clear();
    for (size_t i = 0; i < wires_.size(); ++i) {
        const Wire& w = wires_[i];
        if (w.state == WireState::Planned) {
            continue;
        }
        const Cached& c = cached_[i];
        out.push_back(WireLink{w.a.cell, w.b.cell, w.state == WireState::Strung && c.ends[0].built && c.ends[1].built});
    }
}

bool Wires::dangerAt(float x, float y, int level) const {
    if (!anyBroken_) {
        return false;  // asked for every bed, meal and seat somebody looks at
    }
    for (size_t i = 0; i < wires_.size(); ++i) {
        if (wires_[i].state != WireState::Broken) {
            continue;
        }
        for (int k = 0; k < 2; ++k) {
            const WireTail& t = cached_[i].tails[k];
            if (!t.there || !t.onGround || t.level != level || takingDown(wires_[i]) || !live(wires_[i], k)) {
                continue;
            }
            float s = 0.0f, u = 0.0f;
            const WirePoint p{x, y, 0.0f};
            if (wireSegments(p, p, WirePoint{t.foot.x, t.foot.y, 0.0f}, WirePoint{t.tip.x, t.tip.y, 0.0f}, s, u) < rules_.shockReachM + 0.4f) {
                return true;
            }
        }
    }
    return false;
}

// ---- Work ---------------------------------------------------------------------------------------

float Wires::climbHeight(const Wire& wire, int which) const {
    const auto i = static_cast<size_t>(&wire - wires_.data());
    if (i >= cached_.size() || !cached_[i].ends[which].built) {
        return 0.0f;
    }
    const WireEnd& e = cached_[i].ends[which];
    // A wire that hangs from its insulator is only picked up at the foot when it lies there.
    return std::max(0.0f, e.at.z - e.foot - rules_.reachM);
}

WireClimb Wires::climb(const Wire& wire, int which, float progress) const {
    WireClimb c;
    const float height = climbHeight(wire, which);
    const float steps = height / rules_.climbPerStep;
    if (progress < steps) {
        c.climbing = true;
        c.share = steps > 0.0f ? progress / steps : 1.0f;
    } else if (progress < steps + rules_.workSteps) {
        c.working = true;
        c.share = 1.0f;
    } else if (progress < 2.0f * steps + rules_.workSteps) {
        c.climbing = true;
        c.up = false;
        c.share = 1.0f - (progress - steps - rules_.workSteps) / steps;
    } else {
        c.done = true;
    }
    return c;
}

int Wires::addCopper(uint32_t id, int count) {
    for (Wire& w : wires_) {
        if (w.id == id) {
            const int took = std::min(count, copperMissing(w));
            w.copper += took;
            return took;
        }
    }
    return 0;
}

void Wires::fastened(uint32_t id, int which) {
    for (size_t i = 0; i < wires_.size(); ++i) {
        Wire& w = wires_[i];
        if (w.id != id) {
            continue;
        }
        if (takingDown(w)) {
            // Loosened at the first end it hangs slack; at the other it is coiled up.
            if (which == 0 && cached_[i].ends[1].built) {
                w.state = WireState::Broken;
        anyBroken_ = true;
                w.breakAt = 0.02f;
                w.since = 0;
                changed();
                cache(i);
                return;
            }
            giveBack(cached_[i].ends[which], static_cast<int>(std::floor(static_cast<float>(w.copper) * rules_.refund + 0.5f)));
            tearDown(i);
            return;
        }
        w.state = which == 0 ? WireState::Hoisted : WireState::Strung;
        if (which != 0) {
            w.hp = rules_.hitPoints;
            tell(EventType::WireStrung, w, cached_[i].span.at(0.5f), cached_[i].span.length, "");
        }
        cache(i);
        changed();
        return;
    }
}

// ---- The world ----------------------------------------------------------------------------------

void Wires::changed() {
    ++changes_;
    if (links_.power != nullptr) {
        links_.power->markDirty();
    }
}

void Wires::tell(EventType type, const Wire& w, WirePoint at, float amount, const char* message) {
    Event e;
    e.type = type;
    e.cell = CellPos{static_cast<int>(std::floor(at.x)), static_cast<int>(std::floor(at.y)), w.a.cell.level};
    e.x = at.x;
    e.y = at.y;
    e.z = at.z;
    e.count = static_cast<int>(w.id);
    e.amount = amount;
    e.message = message;
    events_.push_back(std::move(e));
}

void Wires::giveBack(const WireEnd& near, int count) {
    if (count > 0 && links_.construction != nullptr && near.rect.sizeX > 0) {
        links_.construction->dropNear(material_, count, near.rect, true);
    }
}

void Wires::tearDown(size_t i) {
    wires_.erase(wires_.begin() + static_cast<std::ptrdiff_t>(i));
    cached_.erase(cached_.begin() + static_cast<std::ptrdiff_t>(i));
    changed();
}

void Wires::cache(size_t i) {
    const Wire& w = wires_[i];
    Cached& c = cached_[i];
    const WireEnd a = end(w, 0);
    const WireEnd b = end(w, 1);
    c.ends[0] = a;
    c.ends[1] = b;
    // An end that is gone stays about where it was, for the wire that still hangs from the other: its cell, and no more of what
    // stood there, as a loaded game knows no more either (the copper of a wire came down a metre further on in one: soak).
    for (int k = 0; k < 2; ++k) {
        if (c.ends[k].kind == WireEndKind::None) {
            const CellPos cell = (k == 0 ? w.a : w.b).cell;
            c.ends[k] = WireEnd{};
            c.ends[k].rect = CellRect{cell.x, cell.y, 1, 1, cell.level};
            c.ends[k].at = WirePoint{static_cast<float>(cell.x) + 0.5f, static_cast<float>(cell.y) + 0.5f, 0.0f};
            c.ends[k].foot = map_.heightAt(c.ends[k].at.x, c.ends[k].at.y, cell.level);
            c.ends[k].at.z = c.ends[k].foot + 4.0f;
        }
    }
    c.span = spanOf(c.ends[0], c.ends[1]);
    c.minX = std::min(c.span.a.x, c.span.b.x);
    c.maxX = std::max(c.span.a.x, c.span.b.x);
    c.minY = std::min(c.span.a.y, c.span.b.y);
    c.maxY = std::max(c.span.a.y, c.span.b.y);
    c.maxZ = std::max(c.span.a.z, c.span.b.z);
    c.minZ = std::min(c.span.a.z, c.span.b.z) - c.span.sag;
    float room = 0.0f;
    c.blocked = c.ends[0].kind != WireEndKind::None && c.ends[1].kind != WireEndKind::None
                    ? whyBlocked(c.ends[0], c.ends[1], c.span, room, nullptr)
                    : std::string();
    for (int k = 0; k < 2; ++k) {
        c.tails[k] = tailOf(w, c, k);
    }
}

void Wires::refresh() {
    for (size_t i = 0; i < wires_.size(); ++i) {
        cache(i);
    }
}

void Wires::hurt(uint32_t id, float damage, float at, const char* why) {
    for (size_t i = 0; i < wires_.size(); ++i) {
        Wire& w = wires_[i];
        if (w.id != id || w.state != WireState::Strung) {
            continue;
        }
        w.hp -= damage;
        if (w.hp > 0.0f) {
            return;
        }
        const bool wasLive = live(w, 0) || live(w, 1);
        w.hp = 0.0f;
        w.state = WireState::Broken;
        anyBroken_ = true;
        w.breakAt = std::clamp(at, 0.02f, 0.98f);
        w.since = 0;  // step() stamps it
        tell(EventType::WireBroke, w, cached_[i].span.at(w.breakAt), wasLive ? 1.0f : 0.0f, why);
        cache(i);
        changed();
        return;
    }
}

void Wires::shot(float x0, float y0, float z0, float x1, float y1, float z1, float maxT, float damage) {
    if (wires_.empty()) {
        return;
    }
    const WirePoint p{x0, y0, z0};
    const WirePoint q{x0 + (x1 - x0) * maxT, y0 + (y1 - y0) * maxT, z0 + (z1 - z0) * maxT};
    const float r = rules_.insulatorRadiusM;
    for (size_t i = 0; i < wires_.size(); ++i) {
        const Cached& c = cached_[i];
        if (wires_[i].state != WireState::Strung || std::max(p.x, q.x) < c.minX - r || std::min(p.x, q.x) > c.maxX + r ||
            std::max(p.y, q.y) < c.minY - r || std::min(p.y, q.y) > c.maxY + r || std::max(p.z, q.z) < c.minZ - r ||
            std::min(p.z, q.z) > c.maxZ + r) {
            continue;
        }
        float s = 0.0f, t = 0.0f;
        float hitAt = -1.0f;
        if (wireSegments(p, q, c.span.a, c.span.a, s, t) < r) {
            hitAt = 0.02f;
        } else if (wireSegments(p, q, c.span.b, c.span.b, s, t) < r) {
            hitAt = 0.98f;
        }
        const int n = std::clamp(static_cast<int>(c.span.ground / 3.0f) + 2, 4, 24);
        for (int k = 0; k < n && hitAt < 0.0f; ++k) {
            const float t0 = static_cast<float>(k) / static_cast<float>(n);
            const float t1 = static_cast<float>(k + 1) / static_cast<float>(n);
            if (wireSegments(p, q, c.span.at(t0), c.span.at(t1), s, t) < rules_.hitRadiusM) {
                hitAt = t0 + (t1 - t0) * t;
            }
        }
        if (hitAt >= 0.0f) {
            hurt(wires_[i].id, damage, hitAt, "shot");
            return;
        }
    }
}

// A torn live end burns and stuns whoever touches it, and everyone standing in the water it lies in.
void Wires::shockStep(int64_t now, Rng& rng) {
    shocked_.erase(std::remove_if(shocked_.begin(), shocked_.end(), [&](const Shocked& s) { return s.until <= now; }), shocked_.end());
    entt::registry& reg = things_.registry();
    const auto wet = [&](CellPos c) {
        return map_.inBounds(c) && map_.waterDepthAt(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, c.level) > 0.05f;
    };
    for (size_t i = 0; i < wires_.size(); ++i) {
        if (wires_[i].state != WireState::Broken) {
            continue;
        }
        for (int k = 0; k < 2; ++k) {
            const WireTail& t = cached_[i].tails[k];
            if (!t.there || takingDown(wires_[i]) || !live(wires_[i], k)) {
                continue;
            }
            const int level = t.level;
            // The water it lies in: spread from every wet cell along it.
            std::vector<CellPos> water;
            const float run = wireDist2D(t.foot.x, t.foot.y, t.tip.x, t.tip.y);
            const int n = static_cast<int>(run) + 1;
            for (int j = 0; j <= n && t.onGround; ++j) {
                const float u = static_cast<float>(j) / static_cast<float>(n);
                const CellPos c{static_cast<int>(std::floor(t.foot.x + (t.tip.x - t.foot.x) * u)),
                                static_cast<int>(std::floor(t.foot.y + (t.tip.y - t.foot.y) * u)), level};
                if (wet(c) && std::find(water.begin(), water.end(), c) == water.end()) {
                    water.push_back(c);
                }
            }
            size_t from = 0;
            for (int ring = 0; ring < rules_.waterReach; ++ring) {
                const size_t to = water.size();
                for (; from < to; ++from) {
                    for (const CellPos step : {CellPos{1, 0, 0}, CellPos{-1, 0, 0}, CellPos{0, 1, 0}, CellPos{0, -1, 0}}) {
                        const CellPos c{water[from].x + step.x, water[from].y + step.y, level};
                        if (wet(c) && std::find(water.begin(), water.end(), c) == water.end()) {
                            water.push_back(c);
                        }
                    }
                }
            }
            const auto lying = [&](Entity pawn) { return links_.health != nullptr && links_.health->incapacitated(pawn); };
            std::vector<std::pair<Entity, bool>> hit;
            for (const auto [pawn, pos, posture] : reg.view<const Position, const Posture>().each()) {
                (void)posture;
                if (pos.level != level || std::abs(pos.x - t.foot.x) > run + 8.0f || std::abs(pos.y - t.foot.y) > run + 8.0f) {
                    continue;
                }
                const bool inWater = std::find(water.begin(), water.end(), cellOf(pos)) != water.end();
                float s = 0.0f, u = 0.0f;
                const WirePoint p{pos.x, pos.y, 0.0f};
                const bool touches = (t.onGround || t.foot.z - map_.heightAt(pos.x, pos.y, level) < 1.9f) &&
                                     wireSegments(p, p, WirePoint{t.foot.x, t.foot.y, 0.0f}, WirePoint{t.tip.x, t.tip.y, 0.0f}, s, u) < rules_.shockReachM;
                if ((inWater || touches) && !lying(pawn)) {  // who is down already is not shocked to death
                    hit.emplace_back(pawn, inWater);
                }
            }
            std::sort(hit.begin(), hit.end(), [](const auto& x, const auto& y) { return entt::to_integral(x.first) < entt::to_integral(y.first); });
            for (const auto& [pawn, inWater] : hit) {
                if (std::any_of(shocked_.begin(), shocked_.end(), [p = pawn](const Shocked& s) { return s.pawn == p; }) ||
                    (excused_ && excused_(pawn, wires_[i].id)) || links_.health == nullptr) {
                    continue;
                }
                if (!links_.health->applyDamage(pawn, burn_, inWater ? rules_.shockDamageWet : rules_.shockDamage, -1, rng)) {
                    continue;
                }
                shocked_.push_back(Shocked{pawn, now + rules_.shockEverySteps});
                ++shocks_;
                const Position at = reg.get<Position>(pawn);
                if (links_.stun) {
                    links_.stun(pawn, rules_.stunSteps);
                }
                if (links_.shocked) {
                    links_.shocked(pawn);
                }
                // It throws them clear: whoever comes to help a downed one doesn't have to stand on it, and one still up isn't shocked
                // again the moment the stun is over (a crowd round a wire couldn't step off in time, soak jungle 384 seed 604 day 0).
                if (!inWater && links_.fling) {
                    float s = 0.0f, u = 0.0f;
                    const WirePoint p{at.x, at.y, 0.0f};
                    wireSegments(p, p, WirePoint{t.foot.x, t.foot.y, 0.0f}, WirePoint{t.tip.x, t.tip.y, 0.0f}, s, u);
                    float dx = at.x - (t.foot.x + (t.tip.x - t.foot.x) * u);
                    float dy = at.y - (t.foot.y + (t.tip.y - t.foot.y) * u);
                    if (dx * dx + dy * dy < 0.0004f) {  // right on it: to its side
                        dx = -(t.tip.y - t.foot.y);
                        dy = t.tip.x - t.foot.x;
                    }
                    const float len = std::sqrt(dx * dx + dy * dy);
                    if (len > 0.001f) {
                        links_.fling(pawn, dx / len * rules_.throwSpeed, dy / len * rules_.throwSpeed, rules_.throwUp);
                    }
                }
                Event e;
                e.type = EventType::WireShock;
                e.thing = pawn;
                e.cell = cellOf(at);
                e.x = at.x;
                e.y = at.y;
                e.z = map_.heightAt(at.x, at.y, at.level);
                e.count = static_cast<int>(wires_[i].id);
                e.message = inWater ? "water" : "touch";
                events_.push_back(std::move(e));
            }
            // It arcs: something dry under it may catch.
            if (t.onGround && links_.fire != nullptr && now % kWireSlowSteps == 0 && rng.unit() < rules_.sparkFireChance) {
                const CellPos c{static_cast<int>(std::floor(t.tip.x)), static_cast<int>(std::floor(t.tip.y)), level};
                if (!wet(c)) {
                    links_.fire->ignite(c);
                }
            }
        }
    }
}

// Walkers go round a live torn end when there is a way (Pathfinder::setHazards).
void Wires::dangerStep() {
    for (const int c : dangerCells_) {
        danger_[static_cast<size_t>(c)] = 0;
    }
    dangerCells_.clear();
    anyBroken_ = std::any_of(wires_.begin(), wires_.end(), [](const Wire& w) { return w.state == WireState::Broken; });
    bool any = false;
    for (size_t i = 0; i < wires_.size(); ++i) {
        if (wires_[i].state != WireState::Broken || takingDown(wires_[i])) {
            continue;
        }
        for (int k = 0; k < 2; ++k) {
            const WireTail& t = cached_[i].tails[k];
            if (!t.there || !t.onGround || t.level != 0 || !live(wires_[i], k)) {
                continue;
            }
            any = true;
            if (danger_.empty()) {
                danger_.assign(static_cast<size_t>(map_.width()) * static_cast<size_t>(map_.height()), 0);
            }
            const int n = static_cast<int>(wireDist2D(t.foot.x, t.foot.y, t.tip.x, t.tip.y) * 2.0f) + 1;
            for (int j = 0; j <= n; ++j) {
                const float u = static_cast<float>(j) / static_cast<float>(n);
                const int cx = static_cast<int>(std::floor(t.foot.x + (t.tip.x - t.foot.x) * u));
                const int cy = static_cast<int>(std::floor(t.foot.y + (t.tip.y - t.foot.y) * u));
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const CellPos c{cx + dx, cy + dy, 0};
                        if (map_.inBounds(c) && danger_[static_cast<size_t>(map_.index(c))] == 0) {
                            danger_[static_cast<size_t>(map_.index(c))] = 200;
                            dangerCells_.push_back(map_.index(c));
                        }
                    }
                }
            }
        }
    }
    if (!any) {
        danger_.clear();
    }
}

void Wires::step(int64_t now, size_t eventsFrom, Rng& rng) {
    // Whoever left a pole in a hurry slides down it.
    entt::registry& reg = things_.registry();
    std::vector<Entity> down;
    for (const auto [pawn, off] : reg.view<OffPole>().each()) {
        off.lift -= kWireSlideM;
        if (off.lift <= 0.0f) {
            down.push_back(pawn);
        }
    }
    for (const Entity pawn : down) {
        reg.remove<OffPole>(pawn);
    }
    if (wires_.empty()) {
        seenBuildings_ = ~uint64_t{0};
        dangerStep();
        return;
    }
    const uint64_t built = buildingsNow();
    const bool again = built != seenBuildings_;
    // Roofs, floors and rock change without a building: one wire a step is looked at again, and the torn ones every step. Whose
    // turn it is goes by the clock, and only its turn counts, so that a loaded game, which has just looked at all, does the same.
    const size_t turn = static_cast<size_t>(now % static_cast<int64_t>(wires_.size()));
    if (again) {
        seenBuildings_ = built;
        refresh();
    } else {
        for (size_t i = 0; i < wires_.size(); ++i) {
            if (i == turn || wires_[i].state == WireState::Broken) {
                cache(i);
            }
        }
    }
    const uint32_t lookedId = again ? 0 : wires_[turn].id;
    // Ends lost, and wires something was built into.
    for (size_t i = 0; i < wires_.size();) {
        Wire& w = wires_[i];
        const Cached& c = cached_[i];
        const bool goneA = c.ends[0].building == kNoEntity;
        const bool goneB = c.ends[1].building == kNoEntity;
        if (w.state == WireState::Planned && (goneA || goneB)) {
            giveBack(c.ends[goneA ? 1 : 0], w.copper);
            tearDown(i);
            continue;
        }
        if (w.state == WireState::Strung && (!c.ends[0].built || !c.ends[1].built)) {
            hurt(w.id, w.hp + 1.0f, !c.ends[0].built ? 0.02f : 0.98f, "its pole is gone");
        } else if (w.state == WireState::Strung && (again || w.id == lookedId) && !c.blocked.empty()) {
            hurt(w.id, w.hp + 1.0f, 0.5f, "something was built into it");
        } else if (w.state == WireState::Hoisted && !c.ends[0].built) {
            w.state = goneA || goneB ? WireState::Broken : WireState::Planned;
            w.breakAt = 0.98f;
            changed();
            cache(i);
        }
        if (w.state == WireState::Broken) {
            if (goneA || goneB) {
                if (w.since == 0) {
                    w.since = now + 1;
                }
                if ((goneA && goneB) || now - w.since > rules_.coilSteps) {
                    giveBack(c.ends[goneA ? 1 : 0], static_cast<int>(std::floor(static_cast<float>(w.copper) * rules_.refund + 0.5f)));
                    tearDown(i);
                    continue;
                }
            } else {
                w.since = 0;
            }
        }
        ++i;
    }
    // This step's blasts and falling trees.
    const size_t eventsTo = events_.size();
    for (size_t e = eventsFrom; e < eventsTo; ++e) {
        const EventType type = events_[e].type;
        const bool tree = type == EventType::PlantRemoved && (events_[e].x != 0.0f || events_[e].y != 0.0f);
        if (type != EventType::Explosion && !tree) {
            continue;
        }
        WirePoint p{events_[e].x, events_[e].y, events_[e].z};
        WirePoint q = p;
        float reach = events_[e].amount;
        if (tree) {
            // The trunk swings from upright to flat: its tip passes the wire if it stands within its own height of it.
            const float height = treeHeight_ ? treeHeight_(events_[e].def, events_[e].count) : 6.0f;
            p = WirePoint{static_cast<float>(events_[e].cell.x) + 0.5f, static_cast<float>(events_[e].cell.y) + 0.5f, 0.0f};
            q = WirePoint{p.x + events_[e].x * height, p.y + events_[e].y * height, 0.0f};
            reach = 0.8f;
        }
        for (size_t i = 0; i < wires_.size(); ++i) {
            if (wires_[i].state != WireState::Strung) {
                continue;
            }
            const WireSpan s = cached_[i].span;
            float nearest = reach;  // a blast hurts by the nearest point of the wire, not the first one in reach
            float nearestAt = -1.0f;
            for (int k = 0; k < 16; ++k) {
                WirePoint a = s.at(static_cast<float>(k) / 16.0f);
                WirePoint b = s.at(static_cast<float>(k + 1) / 16.0f);
                const float up = a.z - map_.heightAt(a.x, a.y, 0);
                if (tree) {
                    a.z = b.z = 0.0f;
                }
                float u = 0.0f, v = 0.0f;
                const float d = wireSegments(p, q, a, b, u, v);
                const float len = wireDist2D(p.x, p.y, q.x, q.y);
                // Where the trunk crosses under the wire it must have been tall enough there to sweep it down.
                if (d < nearest && (!tree || (u * len) * (u * len) + up * up < len * len)) {
                    nearest = d;
                    nearestAt = (static_cast<float>(k) + v) / 16.0f;
                }
            }
            if (nearestAt >= 0.0f) {
                hurt(wires_[i].id, tree ? 1000.0f : rules_.hitPoints * (1.9f - nearest / std::max(0.1f, reach)), nearestAt,
                     tree ? "a tree fell on it" : "blown apart");
            }
        }
    }
    // Machines that fly or drive into one.
    if (links_.aircraft != nullptr) {
        for (const Aircraft& craft : links_.aircraft->all()) {
            const AircraftSpec* spec = links_.aircraft->spec(craft.def);
            if (spec == nullptr || (craft.vx == 0.0f && craft.vy == 0.0f && craft.vz == 0.0f)) {
                continue;
            }
            const float r = spec->hitBound + 0.5f;
            for (size_t i = 0; i < wires_.size(); ++i) {
                const Cached& c = cached_[i];
                if (wires_[i].state != WireState::Strung || craft.x + r < c.minX || craft.x - r > c.maxX || craft.y + r < c.minY ||
                    craft.y - r > c.maxY || craft.z - r > c.maxZ) {
                    continue;
                }
                for (int k = 0; k < 24; ++k) {
                    const WirePoint a = c.span.at(static_cast<float>(k) / 24.0f);
                    const WirePoint b = c.span.at(static_cast<float>(k + 1) / 24.0f);
                    float t = 0.0f;
                    uint32_t id = 0;
                    if (links_.aircraft->hitTest(a.x, a.y, a.z, b.x, b.y, b.z, kNoEntity, t, id) && id == craft.id) {
                        hurt(wires_[i].id, 1000.0f, (static_cast<float>(k) + t) / 24.0f, "something ran into it");
                        break;
                    }
                }
            }
        }
    }
    // Fire under it.
    if (now % kWireSlowSteps == 0 && links_.fire != nullptr && links_.fire->count() > 0) {
        for (size_t i = 0; i < wires_.size(); ++i) {
            if (wires_[i].state != WireState::Strung) {
                continue;
            }
            const WireSpan s = cached_[i].span;
            const int n = static_cast<int>(s.ground) + 1;
            float worst = 0.0f;
            float at = 0.5f;
            for (int k = 0; k <= n; ++k) {
                const float t = static_cast<float>(k) / static_cast<float>(n);
                const WirePoint p = s.at(t);
                const CellPos c{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), 0};
                if (links_.fire->burning(c) && p.z - map_.heightAt(p.x, p.y, 0) < rules_.fireReachM && links_.fire->sizeAt(c) > worst) {
                    worst = links_.fire->sizeAt(c);
                    at = t;
                }
            }
            if (worst > 0.0f) {
                hurt(wires_[i].id, worst * rules_.burnPerSecond, at, "burnt through");
            }
        }
    }
    dangerStep();
    if (now % 5 == 0) {
        shockStep(now, rng);
    }
}

// ---- Hash and saves -----------------------------------------------------------------------------

void Wires::hashState(StateHasher& h) const {
    if (wires_.empty() && nextId_ == 1) {
        return;  // a game without wires hashes as before
    }
    h.add(nextId_);
    for (const Wire& w : wires_) {
        h.add(w.id);
        for (const WireAnchor* a : {&w.a, &w.b}) {
            h.add(a->cell.x);
            h.add(a->cell.y);
            h.add(a->cell.level);
            h.add(a->high);
            h.add(static_cast<uint32_t>(a->slot));
        }
        h.add(static_cast<uint32_t>(w.state));
        h.add(w.copper);
        h.add(w.hp);
        h.add(w.breakAt);
        h.add(w.remove);
        h.add(w.since);
    }
    for (const Shocked& s : shocked_) {
        h.add(entt::to_integral(s.pawn));
        h.add(s.until);
    }
}

Wires::Saved Wires::save() const {
    Saved s{nextId_, wires_, shocked_, {}, buildingsNow() != seenBuildings_};
    for (const auto [pawn, off] : things_.registry().view<const OffPole>().each()) {
        s.sliding.emplace_back(pawn, off);
    }
    std::sort(s.sliding.begin(), s.sliding.end(), [](const auto& a, const auto& b) { return entt::to_integral(a.first) < entt::to_integral(b.first); });
    return s;
}

uint64_t Wires::buildingsNow() const {
    return map_.buildingChanges() + (links_.construction != nullptr ? links_.construction->siteChanges() * 0x100000001ULL : 0);
}

void Wires::afterLoad() {
    if (!wires_.empty()) {
        refresh();
        seenBuildings_ = lookAgain_ ? ~uint64_t{0} : buildingsNow();
        dangerStep();
    }
}

bool Wires::restore(Saved saved, std::string& error) {
    uint32_t last = 0;
    for (const Wire& w : saved.wires) {
        if (w.id <= last || w.id >= saved.nextId || !map_.inBounds(w.a.cell) || !map_.inBounds(w.b.cell)) {
            error = "the save file has a bad wire";
            return false;
        }
        last = w.id;
    }
    for (const auto& [pawn, off] : saved.sliding) {
        if (!things_.registry().valid(pawn) || !(off.lift > 0.0f && off.lift < 1000.0f)) {
            error = "the save file has a bad slide down a pole";
            return false;
        }
        things_.registry().emplace_or_replace<OffPole>(pawn, off);
    }
    nextId_ = saved.nextId;
    wires_ = std::move(saved.wires);
    shocked_ = std::move(saved.shocked);
    anyBroken_ = true;  // looked at in the first step
    cached_.assign(wires_.size(), Cached{});
    refresh();
    seenBuildings_ = ~uint64_t{0};
    lookAgain_ = saved.lookAgain;
    changed();
    return true;
}

}  // namespace colony
