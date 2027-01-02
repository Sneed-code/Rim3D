#include "ColonySim/Flung.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/BodyMass.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Random.h"
#include "ColonySim/Riding.h"
#include "ColonySim/ShieldBelt.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Topple.h"

#include <algorithm>
#include <cmath>
#include <limits>

// Flung things and the one rule for blows: docs/design/abilities.md.

namespace colony {

namespace {

constexpr float kFlungStepsASecond = 30.0f;
constexpr float kFlungDt = 1.0f / kFlungStepsASecond;
constexpr int kFlungParts = 4;             // a step is cut into this many for the tumbling
constexpr float kFlungCeiling = 2.9f;      // metres from the floor to the roof
constexpr float kFlungTell = 1.2f;         // metres a second: softer touches aren't worth telling

struct FlungVec {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

float flungLen(float x, float y, float z) { return std::sqrt(x * x + y * y + z * z); }

FlungVec flungCross(const FlungVec& a, const FlungVec& b) {
    return FlungVec{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

float flungDot(const FlungVec& a, const FlungVec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// The body's own axes on the map.
void flungAxes(const FlungBody& b, FlungVec axis[3]) {
    axis[0] = FlungVec{1.0f, 0.0f, 0.0f};
    axis[1] = FlungVec{0.0f, 1.0f, 0.0f};
    axis[2] = FlungVec{0.0f, 0.0f, 1.0f};
    for (int i = 0; i < 3; ++i) {
        flungTurn(b, axis[i].x, axis[i].y, axis[i].z);
    }
}

// How the box answers a turning push: the inverse of its inertia times `t`.
FlungVec flungAnswer(const FlungBody& b, const FlungVec axis[3], const FlungVec& t) {
    const float h[3] = {b.hx, b.hy, b.hz};
    FlungVec out;
    for (int i = 0; i < 3; ++i) {
        const float p = h[(i + 1) % 3];
        const float q = h[(i + 2) % 3];
        const float inertia = std::max(1.0e-4f, b.kg / 3.0f * (p * p + q * q));
        const float a = flungDot(axis[i], t) / inertia;
        out.x += axis[i].x * a;
        out.y += axis[i].y * a;
        out.z += axis[i].z * a;
    }
    return out;
}

void flungSpin(FlungBody& b, float dt) {
    const float hx = 0.5f * dt * b.wx;
    const float hy = 0.5f * dt * b.wy;
    const float hz = 0.5f * dt * b.wz;
    const float w = b.qw - hx * b.qx - hy * b.qy - hz * b.qz;
    const float x = b.qx + hx * b.qw + hy * b.qz - hz * b.qy;
    const float y = b.qy + hy * b.qw + hz * b.qx - hx * b.qz;
    const float z = b.qz + hz * b.qw + hx * b.qy - hy * b.qx;
    const float n = std::sqrt(w * w + x * x + y * y + z * z);
    b.qw = w / n;
    b.qx = x / n;
    b.qy = y / n;
    b.qz = z / n;
}

// The reach of its box towards a direction (any length 1).
float flungReach(const FlungBody& b, float dx, float dy, float dz) {
    FlungVec axis[3];
    flungAxes(b, axis);
    const FlungVec d{dx, dy, dz};
    return std::fabs(flungDot(axis[0], d)) * b.hx + std::fabs(flungDot(axis[1], d)) * b.hy + std::fabs(flungDot(axis[2], d)) * b.hz;
}

FlungStuff flungStuffOfDef(const Def& def, const DefDatabase& defs, DefId stuff) {
    const std::string name = def.defName();
    const auto has = [&](const char* part) { return name.find(part) != std::string::npos; };
    const Def& of = stuff.valid() ? defs.get(stuff) : def;
    const std::string kind = of.text("stuffProps.categories.0");
    if (kind == "Metallic" || has("Steel") || has("Plasteel") || has("Uranium") || has("Gold") || has("Silver") || has("Component") || has("Gun_") ||
        has("Slag") || has("Copper") || has("Melee")) {
        return kind == "Woody" ? FlungStuff::Wood : FlungStuff::Metal;
    }
    if (kind == "Stony" || has("Chunk") || has("Blocks")) {
        return FlungStuff::Stone;
    }
    if (kind == "Woody" || has("Wood")) {
        return FlungStuff::Wood;
    }
    if (kind == "Fabric" || kind == "Leathery" || has("Meat") || has("Leather") || has("Cloth") || has("Meal") || has("Raw") || has("Corpse") ||
        has("Wool") || has("Hay") || has("Apparel") || has("Bed")) {
        return FlungStuff::Soft;
    }
    return FlungStuff::Crate;
}

}  // namespace

void flungTurn(const FlungBody& b, float& x, float& y, float& z) {
    const float tx = 2.0f * (b.qy * z - b.qz * y);
    const float ty = 2.0f * (b.qz * x - b.qx * z);
    const float tz = 2.0f * (b.qx * y - b.qy * x);
    const float nx = x + b.qw * tx + (b.qy * tz - b.qz * ty);
    const float ny = y + b.qw * ty + (b.qz * tx - b.qx * tz);
    const float nz = z + b.qw * tz + (b.qx * ty - b.qy * tx);
    x = nx;
    y = ny;
    z = nz;
}

// Which side of it was struck: its top when something came down on it, else the side of the cell it went in by.
void flungFace(const Map& map, const TraceHit& hit, float ux, float uy, float uz, float& nx, float& ny, float& nz) {
    nx = ny = nz = 0.0f;
    const float flat = std::sqrt(ux * ux + uy * uy);
    const CellPos c{static_cast<int>(std::floor(hit.x + ux * 1.0e-3f)), static_cast<int>(std::floor(hit.y + uy * 1.0e-3f)), hit.cell.level};
    const uint8_t tall = map.inBounds(c) ? map.obstacleDm(c) : 0;
    if (hit.kind == ProjectileHitKind::Building && uz < 0.0f && tall != kObstacleTallDm && tall > 0 &&
        hit.z > map.groundHeight(c) + 0.1f * static_cast<float>(tall) - 0.03f) {
        nz = 1.0f;
    } else if (hit.kind == ProjectileHitKind::Plant || flat < 0.05f) {
        nx = flat > 0.05f ? -ux / flat : 0.0f;
        ny = flat > 0.05f ? -uy / flat : 0.0f;
        nz = flat > 0.05f ? 0.0f : 1.0f;
    } else {
        const float offX = std::min(hit.x - std::floor(hit.x), std::ceil(hit.x) - hit.x);
        const float offY = std::min(hit.y - std::floor(hit.y), std::ceil(hit.y) - hit.y);
        const bool sideX = std::fabs(ux) > 1.0e-3f && (offX <= offY || std::fabs(uy) < 1.0e-3f);
        nx = sideX ? (ux > 0.0f ? -1.0f : 1.0f) : 0.0f;
        ny = sideX ? 0.0f : (uy > 0.0f ? -1.0f : 1.0f);
    }
}

FlungSystem::FlungSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, ToppleSystem& topple, ThrowSystem& thrown,
                         const DefDatabase& defs, const GameTime& time)
    : things_(things), map_(map), combat_(combat), health_(health), topple_(topple), thrown_(thrown), defs_(defs), time_(time) {
    if (const Def* r = defs.find("Rules", "FlingRules")) {
        FlingRules& n = rules_;
        const auto num = [&](const char* key, float& value, float least, float most) {
            value = std::clamp(static_cast<float>(r->number(key, static_cast<double>(value))), least, most);
        };
        num("hurtPerRootJoule", n.hurtPerRootJoule, 0.0f, 10.0f);
        num("structurePerRootJoule", n.structurePerRootJoule, 0.0f, 10.0f);
        num("selfShare", n.selfShare, 0.0f, 1.0f);
        num("hurtMost", n.hurtMost, 0.0f, 1000.0f);
        num("penetrationPerRootJoule", n.penetrationPerRootJoule, 0.0f, 1.0f);
        num("bruise", n.bruise, 0.0f, 100.0f);
        num("give", n.give, 0.0f, 1.0f);
        num("bounce", n.bounce, 0.0f, 0.9f);
        num("friction", n.friction, 0.01f, 2.0f);
        num("loose", n.loose, 0.1f, 100.0f);
        num("looseBig", n.looseBig, 0.1f, 100.0f);
        num("hardness.body", n.bodyHardness, 0.0f, 2.0f);
        n.most = std::max(1, static_cast<int>(r->number("most", n.most)));
        n.longest = std::max(30, static_cast<int>(r->number("longest", n.longest)));
        const char* const names[5] = {"metal", "stone", "wood", "crate", "soft"};
        for (int i = 0; i < 5; ++i) {
            num((std::string("hardness.") + names[i]).c_str(), n.hardness[i], 0.0f, 2.0f);
            num((std::string("density.") + names[i]).c_str(), n.density[i], 10.0f, 30000.0f);
        }
    }
}

const FlungBody* FlungSystem::find(Entity thing) const {
    for (const FlungBody& b : bodies_) {
        if (b.thing == thing) {
            return &b;
        }
    }
    return nullptr;
}

FlungBody* FlungSystem::find(Entity thing) {
    return const_cast<FlungBody*>(static_cast<const FlungSystem*>(this)->find(thing));
}

bool FlungSystem::loose(Entity thing, std::string* why) const {
    const auto no = [why](const char* reason) {
        if (why != nullptr) {
            *why = reason;
        }
        return false;
    };
    const entt::registry& reg = things_.registry();
    if (!reg.valid(thing) || !reg.all_of<Thing>(thing) || !things_.spawned(thing)) {
        return no("not here");
    }
    const Position& at = reg.get<Position>(thing);
    if (Map::footLevel(at.level) != at.level) {
        return no("not from an upper floor");
    }
    if (reg.get<Thing>(thing).category == ThingCategory::Item) {
        return true;
    }
    if (reg.get<Thing>(thing).category != ThingCategory::Building) {
        return no("not a thing");
    }
    std::string fixed;
    if (!topple_.toppleable(thing, &fixed)) {
        return no(fixed.find("heavy") != std::string::npos ? "too heavy" : (fixed.find("big") != std::string::npos ? "too big" : "bolted down"));
    }
    const Def& def = defs_.get(reg.get<Thing>(thing).def);
    if (def.has("power") || def.has("comps.power") || def.has("building.power")) {
        return no("wired in");
    }
    const CellRect rect = reg.get<Footprint>(thing).rect();
    for (const auto [pawn, pos, posture] : reg.view<const Position, const Posture>().each()) {
        (void)pawn;
        (void)posture;
        if (pos.level == rect.level && pos.x > static_cast<float>(rect.minX) && pos.x < static_cast<float>(rect.minX + rect.sizeX) &&
            pos.y > static_cast<float>(rect.minY) && pos.y < static_cast<float>(rect.minY + rect.sizeY)) {
            return no("someone is on it");
        }
    }
    return true;
}

float FlungSystem::massKg(Entity thing) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(thing) || !reg.all_of<Thing>(thing)) {
        return 0.0f;
    }
    if (reg.all_of<Footprint>(thing)) {
        return topple_.massKg(thing);
    }
    const StackCount* stack = reg.try_get<StackCount>(thing);
    return std::max(0.05f, static_cast<float>(defs_.get(reg.get<Thing>(thing).def).number("stats.mass", 0.5)) *
                               static_cast<float>(stack != nullptr ? std::max(1, stack->count) : 1));
}

FlungStuff FlungSystem::stuffOf(Entity thing) const {
    const entt::registry& reg = things_.registry();
    const MadeOf* made = reg.try_get<MadeOf>(thing);
    return flungStuffOfDef(defs_.get(reg.get<Thing>(thing).def), defs_, made != nullptr ? made->stuff : DefId{});
}

void FlungSystem::halfSize(Entity thing, float& hx, float& hy, float& hz) const {
    const entt::registry& reg = things_.registry();
    const Thing& of = reg.get<Thing>(thing);
    const SolidShape& shape = things_.solidShape(of.def);
    if (!shape.hulls.empty()) {
        float low[3] = {1.0e9f, 1.0e9f, 1.0e9f};
        float high[3] = {-1.0e9f, -1.0e9f, -1.0e9f};
        for (const SolidHull& hull : shape.hulls) {
            for (size_t i = 0; i + 2 < hull.xyz.size(); i += 3) {
                for (size_t k = 0; k < 3; ++k) {
                    low[k] = std::min(low[k], hull.xyz[i + k]);
                    high[k] = std::max(high[k], hull.xyz[i + k]);
                }
            }
        }
        hx = std::clamp(0.5f * (high[0] - low[0]), 0.05f, 3.0f);
        hy = std::clamp(0.5f * (high[1] - low[1]), 0.05f, 3.0f);
        hz = std::clamp(0.5f * (high[2] - low[2]), 0.05f, 3.0f);
        return;
    }
    // As big as a heap of its weight is, half as high as it is wide.
    const float volume = massKg(thing) / rules_.density[static_cast<int>(stuffOf(thing))];
    const float wide = std::clamp(std::cbrt(volume / 0.6f), 0.06f, 1.1f);
    hx = 0.5f * wide;
    hy = 0.5f * wide;
    hz = 0.3f * wide;
}

float FlungSystem::pawnKg(Entity pawn) const { return bodyMassKg(defs_.get(things_.registry().get<Thing>(pawn).def)); }

void FlungSystem::tell(const FlungBody& b, Entity target, const char* what, float speed) {
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = EventType::ThingImpact;
    e.thing = b.thing;
    e.target = target;
    e.def = things_.registry().get<Thing>(b.thing).def;
    e.amount = speed;
    e.count = static_cast<int>(std::lround(b.kg));
    e.part = static_cast<int>(b.stuff);
    e.x = b.x;
    e.y = b.y;
    e.z = b.z;
    e.cell = CellPos{static_cast<int>(std::floor(b.x)), static_cast<int>(std::floor(b.y)), b.level};
    e.message = what;
    events_->push_back(std::move(e));
}

// ---- Into the air and back ------------------------------------------------------------------------------------------

FlungBody* FlungSystem::lift(Entity thing, Entity by) {
    if (static_cast<int>(bodies_.size()) >= rules_.most || !loose(thing)) {
        return nullptr;
    }
    entt::registry& reg = things_.registry();
    FlungBody b;
    b.thing = thing;
    b.by = by;
    b.last = by;
    b.kg = massKg(thing);
    b.stuff = stuffOf(thing);
    halfSize(thing, b.hx, b.hy, b.hz);
    const Position at = reg.get<Position>(thing);
    b.x = at.x;
    b.y = at.y;
    b.level = at.level;
    b.z = map_.heightAt(at.x, at.y, at.level) + b.hz + 0.01f;
    if (const Footprint* foot = reg.try_get<Footprint>(thing)) {
        b.rotation = static_cast<uint8_t>(foot->rotation);
        // Quarter turns, the way buildings are drawn (Grid.h footprintPoint).
        const float turn[4][2] = {{1.0f, 0.0f}, {0.70710678f, 0.70710678f}, {0.0f, 1.0f}, {0.70710678f, -0.70710678f}};
        b.qw = turn[b.rotation & 3][0];
        b.qz = turn[b.rotation & 3][1];
        if (const Toppled* down = reg.try_get<Toppled>(thing)) {
            // Lying: over the edge it fell about, a quarter turn towards the way it fell.
            const float s = 0.70710678f;
            FlungBody tip;
            tip.qw = s;
            tip.qx = -down->ny * s;
            tip.qy = down->nx * s;
            const float w = tip.qw * b.qw - tip.qz * b.qz;
            const float x = tip.qx * b.qw + tip.qy * b.qz;
            const float y = tip.qy * b.qw - tip.qx * b.qz;
            const float z = tip.qw * b.qz;
            b.qw = w;
            b.qx = x;
            b.qy = y;
            b.qz = z;
            b.z = map_.heightAt(at.x, at.y, at.level) + flungReach(b, 0.0f, 0.0f, 1.0f) + 0.01f;
            topple_.upright(thing);
        }
    }
    things_.despawn(thing);
    const auto place = std::lower_bound(bodies_.begin(), bodies_.end(), thing, [](const FlungBody& a, Entity e) { return a.thing < e; });
    return &*bodies_.insert(place, b);
}

bool FlungSystem::fling(Entity thing, float vx, float vy, float vz, Entity by) {
    FlungBody* b = find(thing);
    if (b == nullptr) {
        b = lift(thing, by);
    }
    if (b == nullptr || !std::isfinite(vx + vy + vz)) {
        return false;
    }
    b->vx = vx;
    b->vy = vy;
    b->vz = vz;
    b->by = by;
    b->held = false;
    b->steps = 0;
    // It turns over the way it goes, small things faster.
    const float size = std::max(0.1f, b->hx + b->hy + b->hz);
    const float speed = flungLen(vx, vy, vz);
    const uint64_t roll = splitMix64(static_cast<uint64_t>(time_.steps) ^ (static_cast<uint64_t>(entt::to_integral(thing)) << 20));
    const auto unit = [&](int shift) { return static_cast<float>((roll >> shift) & 0xFFFFu) / 65535.0f - 0.5f; };
    const float turn = std::min(14.0f, 0.22f * speed / size);
    b->wx += speed > 0.1f ? -vy / speed * turn + unit(0) * turn : 0.0f;
    b->wy += speed > 0.1f ? vx / speed * turn + unit(16) * turn : 0.0f;
    b->wz += speed > 0.1f ? unit(32) * turn : 0.0f;
    return true;
}

void FlungSystem::forget(Entity thing) {
    bodies_.erase(std::remove_if(bodies_.begin(), bodies_.end(), [&](const FlungBody& b) { return b.thing == thing; }), bodies_.end());
}

// Back on the map at the nearest place it fits. False when there is none (deep water, the edge of the world): it is lost.
bool FlungSystem::putDown(FlungBody& b) {
    entt::registry& reg = things_.registry();
    const Footprint* foot = reg.try_get<Footprint>(b.thing);
    const CellPos c0{static_cast<int>(std::floor(b.x)), static_cast<int>(std::floor(b.y)), b.level};
    // The way it faces now: its own forward on the ground, and which way its top points.
    float upX = 0.0f, upY = 0.0f, upZ = 1.0f;
    flungTurn(b, upX, upY, upZ);
    float fx = 0.0f, fy = 1.0f, fz = 0.0f;
    flungTurn(b, fx, fy, fz);
    if (std::fabs(fz) > 0.7f) {  // lying on its front or back: its top or bottom tells the way
        fx = fz > 0.0f ? -upX : upX;
        fy = fz > 0.0f ? -upY : upY;
    }
    const Rot4 rot = foot == nullptr ? Rot4::North
                                     : (std::fabs(fx) > std::fabs(fy) ? (fx > 0.0f ? Rot4::West : Rot4::East) : (fy > 0.0f ? Rot4::North : Rot4::South));
    CellPos corner = c0;
    if (foot != nullptr) {
        const CellRect rect = footprintRect(CellPos{0, 0, b.level}, foot->sizeX, foot->sizeY, rot);
        corner.x = static_cast<int>(std::lround(b.x - 0.5f * static_cast<float>(rect.sizeX)));
        corner.y = static_cast<int>(std::lround(b.y - 0.5f * static_cast<float>(rect.sizeY)));
    }
    for (int ring = 0; ring <= 14; ++ring) {
        for (int dy = -ring; dy <= ring; ++dy) {
            for (int dx = -ring; dx <= ring; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != ring) {
                    continue;
                }
                const CellPos cell{corner.x + dx, corner.y + dy, b.level};
                if ((foot == nullptr && !map_.walkable(cell)) || !things_.spawnAt(b.thing, cell, rot)) {
                    continue;
                }
                if (foot == nullptr) {
                    // Where it came to rest, not the middle of the cell.
                    Position& at = reg.get<Position>(b.thing);
                    at.x = std::clamp(b.x, static_cast<float>(cell.x) + 0.12f, static_cast<float>(cell.x) + 0.88f);
                    at.y = std::clamp(b.y, static_cast<float>(cell.y) + 0.12f, static_cast<float>(cell.y) + 0.88f);
                } else if (upZ < 0.6f) {
                    const float flat = std::sqrt(upX * upX + upY * upY);
                    topple_.push(b.thing, flat > 0.05f ? upX : 1.0f, flat > 0.05f ? upY : 0.0f, 1.0e6f, static_cast<uint64_t>(time_.steps), 10.0f);
                }
                return true;
            }
        }
    }
    return false;
}

void FlungSystem::settle(Entity thing) {
    const FlungBody* found = find(thing);
    if (found == nullptr) {
        return;
    }
    FlungBody b = *found;
    forget(thing);
    if (!things_.registry().valid(thing)) {
        return;
    }
    if (!putDown(b)) {
        things_.destroy(thing);
        return;
    }
    ++landed_;
    tell(b, kNoEntity, "rest", 0.0f);
    // Beaten to pieces by the landing: only now that it stands somewhere, so what it leaves lies there.
    const HitPoints* hp = things_.registry().try_get<HitPoints>(thing);
    if (hp != nullptr && hp->current <= 0) {
        if (things_.registry().all_of<Footprint>(thing)) {
            combat_.damageBuilding(thing, 1);
        } else {
            things_.destroy(thing);
        }
    }
}

// ---- Blows ----------------------------------------------------------------------------------------------------------

float FlungSystem::damageOn(float blowKg, float speed, float hardness, float kg) const {
    // The energy a blow takes up is that of the two weights closing on each other: 1/2 (M m / (M + m)) v^2.
    const float joules = 0.5f * blowKg * kg / std::max(0.01f, blowKg + kg) * speed * speed;
    return std::min(rules_.hurtMost, rules_.hurtPerRootJoule * hardness * std::sqrt(joules));
}

float FlungSystem::strikePawn(Entity pawn, int part, const Blow& blow, Rng& rng) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Position, Thing>(pawn)) {
        return 1.0f;
    }
    ++blows_;
    const float body = pawnKg(pawn);
    const float speed = flungLen(blow.vx, blow.vy, blow.vz);
    // Something hurled at it stops dead on a shield belt's field (ShieldBelt.h); what is only pushed or carried goes in.
    if (speed >= kBeltStopsSpeed) {
        const Position& spot = reg.get<Position>(pawn);
        if (combat_.beltStops(BeltHit{pawn, damageOn(blow.kg, speed, blow.hardness, body), spot.x - blow.vx * 0.02f, spot.y - blow.vy * 0.02f,
                                      map_.heightAt(spot.x, spot.y, spot.level) + 1.1f, false}) != BeltResult::None) {
            return 0.0f;
        }
        const float hard = damageOn(blow.kg, speed, blow.hardness, body);
        if (hard > 0.0f && combat_.pastGuard(pawn, hard, HitFrom{true, spot.x - blow.vx, spot.y - blow.vy, true}) <= 0.0f) {
            return 0.0f;  // it drops at the guard they hold up; what is too much for it comes on
        }
    }
    const float push = (1.0f + rules_.give) * speed;
    const float given = push * blow.kg / (blow.kg + body);
    const float lost = push * body / (blow.kg + body);
    const Position at = reg.get<Position>(pawn);
    const HitFrom from{true, at.x - blow.vx, at.y - blow.vy, true};
    const bool alive = reg.all_of<Health>(pawn) && !reg.get<Health>(pawn).dead;
    const float amount = damageOn(blow.kg, speed, blow.hardness, body);
    // Off its feet first: what kills it leaves it flying.
    const bool rides = reg.any_of<Rider, Mount>(pawn);
    if (!rides && !combat_.rollLocked(pawn)) {
        if (given > thrown_.rules().throwSpeed && speed > 0.1f) {
            const float up = std::min(thrown_.rules().liftMost, thrown_.rules().lift * given) + std::max(0.0f, blow.vz) * given / speed;
            if (Thrown* t = reg.try_get<Thrown>(pawn)) {
                t->vx += blow.vx / speed * given / kFlungStepsASecond;
                t->vy += blow.vy / speed * given / kFlungStepsASecond;
                t->vz += up / kFlungStepsASecond;
                t->last = blow.from;
            } else if (thrown_.fling(pawn, blow.vx / speed * given, blow.vy / speed * given, up, 0.9f, ThrowCause::Blow, blow.by)) {
                reg.get<Thrown>(pawn).last = blow.from;
            }
        } else if (alive && given > 0.45f * thrown_.rules().throwSpeed) {
            combat_.knockDown(pawn, from, amount);
        } else if (alive && given > 0.15f * thrown_.rules().throwSpeed) {
            combat_.stagger(pawn, HitFrom{true, from.x, from.y, from.blow, true});
        }
    }
    if (alive && amount > rules_.bruise) {
        if (blow.by != kNoEntity && reg.valid(blow.by) && blow.by != pawn) {
            combat_.noteHurt(pawn, blow.by);
        }
        const DefId type = blow.damage.valid() ? blow.damage : health_.damageTypeId("Blunt");
        const float through = blow.sharp + rules_.penetrationPerRootJoule * amount / std::max(0.05f, rules_.hurtPerRootJoule);
        if (type.valid()) {
            if (part >= 0) {
                const uint64_t seed = splitMix64(static_cast<uint64_t>(time_.steps) * 0x9E3779B97F4A7C15ULL ^ (static_cast<uint64_t>(entt::to_integral(pawn)) << 8));
                const PawnHitResult result = combat_.hitPawn(pawn, part, type, amount, through, seed, from);
                if (!result.deflected) {
                    health_.applyHit(pawn, result.damageType, result.amount, result.part);
                }
                combat_.wearApparel(pawn, result);
            } else {
                combat_.strikePawn(pawn, type, amount, through, rng, from);
            }
        }
    }
    return std::max(0.0f, speed > 0.01f ? 1.0f - lost / speed : 1.0f);
}

float FlungSystem::shoveLoose(float x, float y, float z, int level, float reach, const Blow& blow) {
    entt::registry& reg = things_.registry();
    // Over the whole stretch it covers this step: a hard throw goes more than a metre in one.
    const float dx = blow.vx * kFlungDt;
    const float dy = blow.vy * kFlungDt;
    const float dz = blow.vz * kFlungDt;
    const float way = dx * dx + dy * dy;
    const int r = 1 + static_cast<int>(reach);
    const auto cellOf = [](float v) { return static_cast<int>(std::floor(v)); };
    const int x0 = cellOf(std::min(x, x + dx)) - r;
    const int x1 = cellOf(std::max(x, x + dx)) + r;
    const int y0 = cellOf(std::min(y, y + dy)) - r;
    const int y1 = cellOf(std::max(y, y + dy)) + r;
    Entity best = kNoEntity;
    float bestT = 2.0f;
    float bestD = 1.0e9f;
    for (int cy = y0; cy <= y1; ++cy) {
        for (int cx = x0; cx <= x1; ++cx) {
            const CellPos cell{cx, cy, level};
            if (!map_.inBounds(cell)) {
                continue;
            }
            for (const Entity item : things_.itemsAt(cell)) {
                if (item == blow.from || !reg.all_of<Position>(item)) {
                    continue;
                }
                const Position& at = reg.get<Position>(item);
                const float ax = at.x - x;
                const float ay = at.y - y;
                if (ax * dx + ay * dy <= 0.0f) {
                    continue;
                }
                float hx = 0.0f, hy = 0.0f, hz = 0.0f;
                halfSize(item, hx, hy, hz);
                const float t = std::min(1.0f, (ax * dx + ay * dy) / way);
                const float d = std::sqrt((ax - t * dx) * (ax - t * dx) + (ay - t * dy) * (ay - t * dy));
                const float top = map_.heightAt(at.x, at.y, level) + 2.0f * hz;
                if (d < reach + std::max(hx, hy) && z + t * dz < top + reach && (t < bestT || (t == bestT && d < bestD))) {
                    best = item;
                    bestT = t;
                    bestD = d;
                }
            }
        }
    }
    if (best == kNoEntity) {
        return 1.0f;
    }
    const float kg = massKg(best);
    const float speed = flungLen(blow.vx, blow.vy, blow.vz);
    const float given = (1.0f + rules_.give) * speed * blow.kg / (blow.kg + kg);
    if (given < rules_.loose || speed < 0.1f) {
        return 1.0f;
    }
    const Position at = reg.get<Position>(best);
    // Pushed off along the line between the two as much as along the blow, and a little up.
    const float d = std::max(0.05f, bestD);
    const float ux = 0.6f * blow.vx / speed + 0.4f * (at.x - x - bestT * dx) / d;
    const float uy = 0.6f * blow.vy / speed + 0.4f * (at.y - y - bestT * dy) / d;
    if (!fling(best, ux * given, uy * given, std::min(4.0f, 0.3f * given), blow.by)) {
        return 1.0f;
    }
    ++blows_;
    FlungBody* gone = find(best);
    gone->last = blow.from;
    tell(*gone, blow.from, "loose", speed);
    return std::max(0.0f, 1.0f - (1.0f + rules_.give) * kg / (blow.kg + kg));
}

bool FlungSystem::strikeBuilding(const TraceHit& hit, const Blow& blow) {
    entt::registry& reg = things_.registry();
    const float speed = flungLen(blow.vx, blow.vy, blow.vz);
    const float joules = 0.5f * blow.kg * speed * speed;
    const float amount = rules_.structurePerRootJoule * blow.hardness * std::sqrt(joules);
    ++blows_;
    const Entity building = hit.thing;
    if (amount > rules_.bruise) {
        combat_.damageStruck(hit, amount, true);
    }
    if (hit.kind != ProjectileHitKind::Building) {
        return false;
    }
    if (!reg.valid(building) || !things_.spawned(building)) {
        return true;
    }
    if (loose(building)) {
        const float kg = massKg(building);
        const float given = (1.0f + rules_.give) * speed * blow.kg / (blow.kg + kg);
        if (given > rules_.looseBig && fling(building, blow.vx / speed * given, blow.vy / speed * given, std::min(3.5f, 0.3f * given), blow.by)) {
            FlungBody* gone = find(building);
            gone->last = blow.from;
            tell(*gone, blow.from, "loose", speed);
            return true;
        }
    }
    topple_.bump(building, blow.vx, blow.vy, blow.kg, speed, static_cast<uint64_t>(time_.steps));
    return false;
}

// ---- In the air -----------------------------------------------------------------------------------------------------

// The box over the ground for `dt`: gravity's push is already in its speed. Each corner under the ground pushes back.
void FlungSystem::tumble(FlungBody& b, float dt, float& struck) {
    b.x += b.vx * dt;
    b.y += b.vy * dt;
    b.z += b.vz * dt;
    flungSpin(b, dt);
    FlungVec axis[3];
    flungAxes(b, axis);
    const float low = flungReach(b, 0.0f, 0.0f, 1.0f);
    const float under = map_.heightAt(b.x, b.y, b.level);
    if (b.z - low > under + 0.6f) {
        return;
    }
    // The ground's lean, for sliding and rolling down a slope.
    const float e = 0.3f;
    FlungVec n{map_.heightAt(b.x - e, b.y, b.level) - map_.heightAt(b.x + e, b.y, b.level),
               map_.heightAt(b.x, b.y - e, b.level) - map_.heightAt(b.x, b.y + e, b.level), 2.0f * e};
    const float nl = flungLen(n.x, n.y, n.z);
    n = nl > 0.05f && n.z / nl > 0.35f ? FlungVec{n.x / nl, n.y / nl, n.z / nl} : FlungVec{0.0f, 0.0f, 1.0f};
    float deepest = 0.0f;
    FlungVec r[8];
    float depth[8];
    int touching = 0;
    for (int i = 0; i < 8; ++i) {
        const float sx = (i & 1) != 0 ? b.hx : -b.hx;
        const float sy = (i & 2) != 0 ? b.hy : -b.hy;
        const float sz = (i & 4) != 0 ? b.hz : -b.hz;
        r[i] = FlungVec{axis[0].x * sx + axis[1].x * sy + axis[2].x * sz, axis[0].y * sx + axis[1].y * sy + axis[2].y * sz,
                        axis[0].z * sx + axis[1].z * sy + axis[2].z * sz};
        depth[i] = map_.heightAt(b.x + r[i].x, b.y + r[i].y, b.level) - (b.z + r[i].z);
        deepest = std::max(deepest, depth[i]);
        touching += depth[i] > 0.0f ? 1 : 0;
    }
    if (touching == 0) {
        return;
    }
    const auto speedAt = [&](const FlungVec& at) {
        const FlungVec turn = flungCross(FlungVec{b.wx, b.wy, b.wz}, at);
        return FlungVec{b.vx + turn.x, b.vy + turn.y, b.vz + turn.z};
    };
    const auto apply = [&](const FlungVec& at, const FlungVec& push) {
        b.vx += push.x / b.kg;
        b.vy += push.y / b.kg;
        b.vz += push.z / b.kg;
        const FlungVec w = flungAnswer(b, axis, flungCross(at, push));
        b.wx += w.x;
        b.wy += w.y;
        b.wz += w.z;
    };
    const auto weightAt = [&](const FlungVec& at, const FlungVec& dir) {
        const FlungVec turned = flungCross(flungAnswer(b, axis, flungCross(at, dir)), at);
        return 1.0f / (1.0f / b.kg + std::max(0.0f, flungDot(turned, dir)));
    };
    for (int pass = 0; pass < 3; ++pass) {
        for (int i = 0; i < 8; ++i) {
            if (depth[i] <= 0.0f) {
                continue;
            }
            const FlungVec v = speedAt(r[i]);
            const float into = -flungDot(v, n);
            if (into <= 0.0f) {
                continue;
            }
            struck = std::max(struck, into);
            const float back = pass == 0 && into > 1.0f ? rules_.bounce : 0.0f;
            const float j = (1.0f + back) * into * weightAt(r[i], n);
            apply(r[i], FlungVec{n.x * j, n.y * j, n.z * j});
            const FlungVec now = speedAt(r[i]);
            const float along = flungDot(now, n);
            FlungVec t{now.x - n.x * along, now.y - n.y * along, now.z - n.z * along};
            const float slide = flungLen(t.x, t.y, t.z);
            if (slide > 1.0e-3f) {
                t = FlungVec{t.x / slide, t.y / slide, t.z / slide};
                const float f = std::min(rules_.friction * j, slide * weightAt(r[i], t));
                apply(r[i], FlungVec{-t.x * f, -t.y * f, -t.z * f});
            }
        }
    }
    b.z += deepest;
    // Grass and earth take the last of a roll.
    const float keep = 1.0f - 1.6f * dt;
    b.wx *= keep;
    b.wy *= keep;
    b.wz *= keep;
}

void FlungSystem::fly(FlungBody b, Rng& rng) {
    entt::registry& reg = things_.registry();
    ++b.steps;
    if (map_.hasSkyLevel()) {
        b.level = map_.levelNear(b.x, b.y, b.z, b.level);
    }
    const float ground = map_.heightAt(b.x, b.y, b.level);
    if (!b.held) {
        const float g = combat_.gravity();  // metres a step, each step
        b.vz -= g * kFlungStepsASecond;
        if (b.z - flungReach(b, 0.0f, 0.0f, 1.0f) > ground + 0.3f) {
            b.z += 0.5f * g;  // the true curve, as the aim display draws it
        }
    }
    const float speed = flungLen(b.vx, b.vy, b.vz);
    float selfHurt = 0.0f;
    const auto blow = [&] {
        Blow w;
        w.from = b.thing;
        w.by = b.by;
        w.kg = b.kg;
        w.vx = b.vx;
        w.vy = b.vy;
        w.vz = b.vz;
        w.hardness = hardnessOf(b.stuff);
        const Def& def = defs_.get(reg.get<Thing>(b.thing).def);
        if (def.count("tools") > 0) {
            // A blade hits with its strongest edge as often as it is turned that way: two times in three.
            const std::string type = def.text("tools.0.capacities.0");
            const DefId id = type.empty() ? DefId{} : defs_.idOf("DamageTypes", type);
            if (id.valid() && splitMix64(static_cast<uint64_t>(time_.steps) ^ entt::to_integral(b.thing)) % 3u != 0u) {
                w.damage = id;
                w.sharp = 0.15f;
            }
        }
        return w;
    };
    bool stopped = false;
    if (speed > 0.3f) {
        const float ux = b.vx / speed;
        const float uy = b.vy / speed;
        const float uz = b.vz / speed;
        const float go = speed * kFlungDt;
        const float reach = flungReach(b, ux, uy, uz);
        const float flat = std::sqrt(ux * ux + uy * uy);
        // A line through its middle for walls and what stands there, two more at its sides for people.
        const CellPos none{-1, -1, 0};
        const float az = std::max(b.z, ground + 0.12f);
        const float ez = std::max(b.z + uz * (go + reach), ground + 0.1f);
        TraceHit hit = combat_.trace(b.x, b.y, az, b.x + ux * (go + reach), b.y + uy * (go + reach), ez, b.level, b.by, none, true, nullptr, true);
        if (hit.kind == ProjectileHitKind::Pawn && hit.thing == b.last) {
            hit = combat_.trace(b.x, b.y, az, b.x + ux * (go + reach), b.y + uy * (go + reach), ez, b.level, b.by, none, false, nullptr, true);
        }
        if (hit.kind != ProjectileHitKind::Pawn && flat > 0.2f && speed > 2.0f) {
            const float half = flungReach(b, -uy / flat, ux / flat, 0.0f);
            for (const float side : {-half, half}) {
                const float sx = b.x - uy / flat * side;
                const float sy = b.y + ux / flat * side;
                const TraceHit beside = combat_.trace(sx, sy, az, sx + ux * (go + reach), sy + uy * (go + reach), ez, b.level, b.by, none, true, nullptr, false,
                                                      nullptr, false);
                if (beside.kind == ProjectileHitKind::Pawn && beside.thing != b.last && (hit.kind == ProjectileHitKind::None || beside.t < hit.t)) {
                    hit = beside;
                    break;
                }
            }
        }
        // Hurled at a shield belt's bubble (ShieldBelt.h) it stops dead there and drops.
        if (speed >= kBeltStopsSpeed && !b.held) {
            float at = 1.0f;
            const Entity wearer = combat_.bubbleAhead(b.x, b.y, az, b.x + ux * (go + reach), b.y + uy * (go + reach), ez, b.by, hit.kind == ProjectileHitKind::None ? 1.0f : hit.t, at);
            const float d = at * (go + reach);
            if (wearer != kNoEntity && combat_.beltStops(BeltHit{wearer, damageOn(b.kg, speed, hardnessOf(b.stuff), pawnKg(wearer)), b.x + ux * d, b.y + uy * d, b.z + uz * d,
                                                                 false}) != BeltResult::None) {
                const float back = std::max(0.0f, d - reach);
                b.x += ux * back;
                b.y += uy * back;
                b.z += uz * back;
                b.vx *= -0.06f;
                b.vy *= -0.06f;
                b.vz = std::min(0.0f, b.vz * 0.2f);
                b.last = wearer;
                hit = TraceHit{};
                stopped = true;
            }
        }
        if (hit.glass != kNoEntity && hit.glassT <= hit.t) {
            combat_.breakWindow(hit.glass, hit.glassX, hit.glassY, hit.glassZ, b.by);
        }
        const auto moveTo = [&] {
            const float d = std::max(0.0f, hit.t * (go + reach) - reach);
            b.x += ux * d;
            b.y += uy * d;
            b.z += uz * d;
            stopped = true;
        };
        if (hit.kind == ProjectileHitKind::Pawn && reg.valid(hit.thing) && (!b.held || speed > 2.5f)) {
            moveTo();
            const Entity met = hit.thing;
            b.last = met;
            tell(b, met, "pawn", speed);
            const float kg = pawnKg(met);
            selfHurt = std::max(selfHurt, damageOn(b.kg, speed, rules_.bodyHardness, kg));
            const float keep = strikePawn(met, hit.part, blow(), rng);
            b.vx *= keep;
            b.vy *= keep;
            b.vz *= b.vz < 0.0f ? 1.0f : keep;
            b.wx += 2.0f * uy;
            b.wy -= 2.0f * ux;
            ++b.bounces;
        } else if (hit.kind == ProjectileHitKind::Building || hit.kind == ProjectileHitKind::Rock || hit.kind == ProjectileHitKind::Plant) {
            // Which side of it: its top when it came down on it, else the side of the cell it entered by.
            float nx = 0.0f, ny = 0.0f, nz = 0.0f;
            hit.cell.level = b.level;
            flungFace(map_, hit, ux, uy, uz, nx, ny, nz);
            const float into = -(b.vx * nx + b.vy * ny + b.vz * nz);
            if (into > 0.0f) {
                moveTo();
                if (into > kFlungTell) {
                    tell(b, hit.thing, "wall", into);
                }
                Blow w = blow();
                w.damage = DefId{};
                bool gone = false;
                if (into > 1.0f && (!b.held || into > 3.0f)) {
                    // Only the part of its speed that goes into it.
                    w.vx = -nx * into;
                    w.vy = -ny * into;
                    w.vz = -nz * into;
                    selfHurt = std::max(selfHurt, rules_.structurePerRootJoule * std::sqrt(0.5f * b.kg) * into);
                    gone = strikeBuilding(hit, w);
                }
                if (gone) {
                    b.vx *= 0.55f;
                    b.vy *= 0.55f;
                } else {
                    const float back = nz > 0.0f ? rules_.bounce : 0.3f;
                    b.vx += (1.0f + back) * into * nx;
                    b.vy += (1.0f + back) * into * ny;
                    b.vz += (1.0f + back) * into * nz;
                    if (nz > 0.0f) {
                        // On top of something: it slides off, nobody can reach it there.
                        const float away = std::max(0.3f, std::sqrt(b.vx * b.vx + b.vy * b.vy));
                        b.vx = (flat > 0.05f ? ux / flat : 1.0f) * std::max(1.4f, 0.8f * away);
                        b.vy = (flat > 0.05f ? uy / flat : 0.0f) * std::max(1.4f, 0.8f * away);
                        b.vz = std::max(b.vz, 0.4f);
                    } else {
                        b.vx *= ny != 0.0f ? 0.75f : 1.0f;
                        b.vy *= nx != 0.0f ? 0.75f : 1.0f;
                        b.vz *= 0.85f;
                    }
                    const float size = std::max(0.15f, b.hx + b.hy + b.hz);
                    b.wx = 0.4f * b.wx + ny * std::min(8.0f, 0.3f * into / size);
                    b.wy = 0.4f * b.wy - nx * std::min(8.0f, 0.3f * into / size);
                }
                ++b.bounces;
            }
        }
        // A low piece of furniture has a shape of its own that a line at this height may miss (solids.md).
        if (!stopped && flat > 0.1f && b.z - reach < ground + 1.0f) {
            const float half = std::min(0.45f, flungReach(b, -uy / flat, ux / flat, 0.0f));
            const Entity solid = map_.solids().firstHitFrom(b.x, b.y, b.x + b.vx * kFlungDt, b.y + b.vy * kFlungDt, half, b.level);
            if (solid != kNoEntity && solid != b.last && reg.valid(solid)) {
                TraceHit low;
                low.kind = ProjectileHitKind::Building;
                low.thing = solid;
                low.x = b.x;
                low.y = b.y;
                low.z = b.z;
                const float into = speed * flat;
                b.last = solid;
                stopped = true;
                if (into > kFlungTell) {
                    tell(b, solid, "wall", into);
                    Blow w = blow();
                    w.damage = DefId{};
                    selfHurt = std::max(selfHurt, 0.7f * rules_.structurePerRootJoule * std::sqrt(0.5f * b.kg) * into);
                    const bool gone = strikeBuilding(low, w);
                    b.vx *= gone ? 0.5f : -0.25f;
                    b.vy *= gone ? 0.5f : -0.25f;
                } else {
                    b.vx = 0.0f;
                    b.vy = 0.0f;
                }
            }
        }
        // Loose things in its way go flying too.
        if (!b.held && !stopped && b.z - flungReach(b, 0.0f, 0.0f, 1.0f) < ground + 0.8f && speed > rules_.loose) {
            const float keep = shoveLoose(b.x, b.y, b.z - flungReach(b, 0.0f, 0.0f, 1.0f), b.level, std::max(b.hx, b.hy), blow());
            b.vx *= keep;
            b.vy *= keep;
        }
    }
    // The roof, from under it and from above.
    const CellPos cell{static_cast<int>(std::floor(b.x)), static_cast<int>(std::floor(b.y)), b.level};
    if (map_.inBounds(cell) && b.level != Map::kSkyLevel && map_.roof(cell) != Roof::None) {
        const float roof = ground + kFlungCeiling;
        const float top = flungReach(b, 0.0f, 0.0f, 1.0f);
        const float next = b.z + b.vz * kFlungDt;
        if (b.vz > 0.0f && b.z < roof && next + top > roof) {
            tell(b, kNoEntity, "roof", b.vz);
            selfHurt = std::max(selfHurt, rules_.structurePerRootJoule * std::sqrt(0.5f * b.kg) * b.vz);
            b.vz = -0.25f * b.vz;
            b.z = std::min(b.z, roof - top);
        } else if (b.vz < 0.0f && b.z - top > roof && next - top <= roof) {
            tell(b, kNoEntity, "roof", -b.vz);  // through the thatch and the boards, slower for it
            b.vz *= 0.5f;
            b.vx *= 0.4f;
            b.vy *= 0.4f;
        }
    }
    if (!stopped) {
        float struck = 0.0f;
        for (int i = 0; i < kFlungParts; ++i) {
            tumble(b, kFlungDt / static_cast<float>(kFlungParts), struck);
        }
        if (struck > kFlungTell && !b.held) {
            tell(b, kNoEntity, "ground", struck);
            ++b.bounces;
            // Earth gives: a third of the blow a wall would be.
            selfHurt = std::max(selfHurt, struck > 4.0f ? 0.35f * rules_.structurePerRootJoule * std::sqrt(0.5f * b.kg) * struck : 0.0f);
        }
    }
    // Deep water takes the way out of it; it sinks.
    const float water = map_.inBounds(cell) ? map_.waterDepthAt(b.x, b.y, b.level) : 0.0f;
    if (!b.held && water > 0.3f && b.z < map_.heightAt(b.x, b.y, b.level) + water) {
        const float into = flungLen(b.vx, b.vy, b.vz);
        if (into > 2.5f) {
            tell(b, kNoEntity, "water", into);
        }
        b.vx *= 0.8f;
        b.vy *= 0.8f;
        b.vz = std::max(b.vz, -1.2f);
        b.wx *= 0.85f;
        b.wy *= 0.85f;
        b.wz *= 0.85f;
    }
    // The edge of the map stops it.
    const float edgeX = static_cast<float>(map_.width()) - 0.6f;
    const float edgeY = static_cast<float>(map_.height()) - 0.6f;
    if (b.x < 0.6f || b.x > edgeX || b.y < 0.6f || b.y > edgeY) {
        b.x = std::clamp(b.x, 0.6f, edgeX);
        b.y = std::clamp(b.y, 0.6f, edgeY);
        b.vx = 0.0f;
        b.vy = 0.0f;
    }
    if (selfHurt > 0.0f && reg.valid(b.thing)) {
        if (HitPoints* hp = reg.try_get<HitPoints>(b.thing)) {
            const int off = static_cast<int>(rules_.selfShare * selfHurt * (b.stuff == FlungStuff::Soft ? 0.2f : 1.0f));
            hp->current = std::max(0, hp->current - off);
        }
    }
    if (!b.held) {
        const float now = flungLen(b.vx, b.vy, b.vz);
        const float turn = flungLen(b.wx, b.wy, b.wz) * std::max(b.hx, std::max(b.hy, b.hz));
        const bool low = b.z - flungReach(b, 0.0f, 0.0f, 1.0f) < map_.heightAt(b.x, b.y, b.level) + 0.12f;
        b.still = low && now < 0.45f && turn < 0.45f ? b.still + 1 : 0;
    }
    if (FlungBody* back = find(b.thing)) {
        *back = b;
    }
    const HitPoints* hp = reg.try_get<HitPoints>(b.thing);
    if (!b.held && (b.still >= 5 || b.steps > rules_.longest || (hp != nullptr && hp->current <= 0))) {
        settle(b.thing);
    }
}

void FlungSystem::step(Rng& rng) {
    if (bodies_.empty()) {
        return;
    }
    std::vector<Entity> todo;
    todo.reserve(bodies_.size());
    for (const FlungBody& b : bodies_) {
        todo.push_back(b.thing);
    }
    for (const Entity e : todo) {
        const FlungBody* b = find(e);
        if (b == nullptr) {
            continue;
        }
        if (!things_.registry().valid(e) || things_.spawned(e) || !std::isfinite(b->x + b->y + b->z + b->vx + b->vy + b->vz)) {
            forget(e);
            continue;
        }
        if (!things_.stopped()) {
            fly(*b, rng);
            continue;
        }
        if (things_.hangs(e)) {
            continue;
        }
        fly(*b, rng);
        // What the one time runs for has thrown hangs again where it struck something (abilities.md "Time stop").
        if (const FlungBody* now = find(e); now == nullptr || (!now->held && (now->bounces > 0 || now->last != kNoEntity))) {
            things_.hang(e);
        }
    }
}

void FlungSystem::hashState(StateHasher& h) const {
    if (bodies_.empty()) {
        return;
    }
    h.add(static_cast<uint64_t>(bodies_.size()));
    for (const FlungBody& b : bodies_) {
        h.add(static_cast<uint64_t>(entt::to_integral(b.thing)));
        for (const float v : {b.x, b.y, b.z, b.vx, b.vy, b.vz, b.qw, b.qx, b.qy, b.qz, b.wx, b.wy, b.wz, b.hx, b.hy, b.hz, b.kg}) {
            h.add(v);
        }
        h.add(b.level);
        h.add(static_cast<int>(b.stuff));
        h.add(static_cast<uint64_t>(entt::to_integral(b.by)));
        h.add(static_cast<uint64_t>(entt::to_integral(b.last)));
        h.add(b.held);
        h.add(b.steps);
        h.add(b.still);
        h.add(b.bounces);
        h.add(static_cast<int>(b.rotation));
    }
}

}  // namespace colony
