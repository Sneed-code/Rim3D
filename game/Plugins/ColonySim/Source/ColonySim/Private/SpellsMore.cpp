// Knell, Frostbolt, Starless maw and Blink (sneed 2026-12-26): what each does where it lands. Docs: docs/design/abilities.md.
#include "ColonySim/Spells.h"

#include "ColonySim/BodyMotion.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Frost.h"
#include "ColonySim/Health.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Random.h"
#include "ColonySim/Rifts.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <utility>

namespace colony {

namespace {

constexpr float kMoreSteps = 30.0f;
constexpr float kKnellBend = 0.20f;  // radians a pulse may turn in a step
constexpr int kDarkOpens = 10;      // steps until the dark is full grown
constexpr int kDarkSpreads = 15;    // steps between looks at which doors stand open
constexpr float kDarkDouse = 0.12f;  // of a fire's size each look takes
constexpr float kBlinkLeast = 1.5f;
constexpr float kBlinkSlack = 2.5f;  // metres a blink's way may be longer than its detour allows
constexpr float kBlinkAside = 2.5f;  // metres it may end beside the way they look
constexpr float kBlinkApart = 0.8f;  // from anybody else
constexpr float kBlinkStep = 1.2f;   // metres the floor may rise or fall from one cell to the next

}  // namespace

bool SpellSystem::machine(Entity pawn) const { return defs_.get(things_.registry().get<Thing>(pawn).def).flag("race.mechanical"); }

// The floor of that column nearest under a point.
int SpellSystem::floorNear(float x, float y, float z, int level) const {
    if (map_.hasSkyLevel() || level >= Map::kSkyLevel) {
        level = map_.levelNear(x, y, z, level);
        if (level >= Map::kSkyLevel) {
            return level;
        }
    }
    const int cx = static_cast<int>(std::floor(x));
    const int cy = static_cast<int>(std::floor(y));
    int best = 0;
    for (int up = 1; up < Map::kSkyLevel; ++up) {
        const CellPos over{cx, cy, up};
        if (map_.inBounds(over) && map_.terrain(over) == Terrain::UpperFloor && map_.heightAt(x, y, up) <= z + 0.4f) {
            best = up;
        }
    }
    return best;
}

void SpellSystem::loose(const SpellCast& c, const SpellNumbers&, float power, const ThrowPath& p, int level, Entity lock) {
    if (p.points.empty()) {
        return;
    }
    SpellBall b;
    b.id = nextBall_++;
    b.caster = c.caster;
    b.ability = c.ability;
    b.power = power;
    b.x = p.points.front().x;
    b.y = p.points.front().y;
    b.z = p.points.front().z;
    b.vx = p.vx;
    b.vy = p.vy;
    b.vz = p.vz;
    b.level = level;
    b.turn = p.turn;
    b.turns = p.turns;
    b.lock = lock;
    balls_.push_back(b);
}

bool SpellSystem::driftOf(Entity whom, float& vx, float& vy, float& vz) const {
    const entt::registry& reg = things_.registry();
    if (const Thrown* t = reg.valid(whom) ? reg.try_get<Thrown>(whom) : nullptr) {
        vx = t->vx * kMoreSteps;
        vy = t->vy * kMoreSteps;
        vz = t->vz * kMoreSteps;
        return true;
    }
    if (const Mover* mover = reg.valid(whom) ? reg.try_get<Mover>(whom) : nullptr) {
        vx = mover->vx * kMoreSteps;
        vy = mover->vy * kMoreSteps;
        vz = 0.0f;
        return true;
    }
    return false;
}

// ---- Knell ----------------------------------------------------------------------------------------------------------

// Each pulse goes on after whoever it is for, a little every step, so the second and the third find somebody the first has already
// thrown, and shove them on (sneed 2026-12-26). One that got by them flies straight on.
void SpellSystem::bend(SpellBall& b) const {
    float tx = 0.0f, ty = 0.0f, tz = 0.0f;
    if (b.lock == kNoEntity || !things_.registry().valid(b.lock) || !things_.spawned(b.lock) || !lockAt(b.lock, tx, ty, tz)) {
        return;
    }
    const float speed = std::max(0.1f, std::sqrt(b.vx * b.vx + b.vy * b.vy + b.vz * b.vz));
    float mx = 0.0f, my = 0.0f, mz = 0.0f;
    driftOf(b.lock, mx, my, mz);
    float dx = tx - b.x, dy = ty - b.y, dz = tz - b.z;
    const float time = std::sqrt(dx * dx + dy * dy + dz * dz) / speed;
    dx += mx * time;
    dy += my * time;
    dz += mz * time;
    const float far = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (far < 0.05f) {
        return;
    }
    const float ux = b.vx / speed, uy = b.vy / speed, uz = b.vz / speed;
    const float cosine = std::clamp((dx * ux + dy * uy + dz * uz) / far, -1.0f, 1.0f);
    const float angle = std::acos(cosine);
    if (cosine <= 0.2f || angle < 1.0e-4f) {
        return;
    }
    const float t = std::min(1.0f, kKnellBend / angle);
    float nx = ux + (dx / far - ux) * t, ny = uy + (dy / far - uy) * t, nz = uz + (dz / far - uz) * t;
    const float n = std::max(1.0e-3f, std::sqrt(nx * nx + ny * ny + nz * nz));
    b.vx = nx / n * speed;
    b.vy = ny / n * speed;
    b.vz = nz / n * speed;
}

bool SpellSystem::mark(Entity caster, Entity target, std::string& why) {
    const entt::registry& reg = things_.registry();
    for (SpellCast& c : casts_) {
        const AbilityDef* a = c.caster == caster ? abilities_.find(c.ability) : nullptr;
        const SpellNumbers* n = a != nullptr ? numbers(c.ability) : nullptr;
        if (n == nullptr || a->kind != AbilityKind::Knell) {
            continue;
        }
        if (static_cast<int>(c.marks.size()) >= n->shots) {
            why = "there is no pulse left for them";
            return false;
        }
        if (target == caster || !reg.valid(target) || !things_.spawned(target) || !reg.all_of<Position>(target)) {
            why = "nobody there";
            return false;
        }
        c.marks.push_back(target);
        return true;
    }
    why = "they aren't casting that";
    return false;
}

// A pulse is so much weight at so much speed: whoever it meets takes their share of it by their own weight (FlungSystem), so it
// throws a person, rocks a mule and only rings on a war machine.
void SpellSystem::knock(const SpellBall& b, const SpellNumbers& n, const TraceHit& met, Rng& rng) {
    const float speed = std::max(0.1f, std::sqrt(b.vx * b.vx + b.vy * b.vy + b.vz * b.vz));
    tell("knock", b.caster, b.ability, b.x, b.y, b.z, b.level, met.kind == ProjectileHitKind::Pawn ? 1.0f : 0.0f);
    if (flung_ == nullptr) {
        return;
    }
    const entt::registry& reg = things_.registry();
    FlungSystem::Blow blow;
    blow.by = reg.valid(b.caster) ? b.caster : kNoEntity;
    blow.kg = n.kg;
    blow.vx = b.vx;
    blow.vy = b.vy;
    blow.vz = b.vz;
    blow.damage = n.damageType;
    blow.sharp = n.penetration;
    blow.hardness = damageOf(n, b.power) / std::max(0.01f, flung_->damageOn(n.kg, speed, 1.0f, 75.0f));
    if (met.kind == ProjectileHitKind::Pawn && met.thing != kNoEntity && reg.valid(met.thing)) {
        flung_->strikePawn(met.thing, met.part, blow, rng);
    } else if (met.kind == ProjectileHitKind::Building) {
        flung_->strikeBuilding(met, blow);
    }
    // What lies about there gets what is left of it.
    blow.kg *= 0.5f;
    flung_->shoveLoose(b.x - b.vx / speed * 0.4f, b.y - b.vy / speed * 0.4f, b.z, b.level, 0.8f, blow);
}

// ---- Frostbolt ------------------------------------------------------------------------------------------------------

// The splinter does its harm first, then the cold in it bursts on over what it hit: ice breaks at the first harm that comes after.
void SpellSystem::shatter(const SpellBall& b, const AbilityDef&, const SpellNumbers& n, const TraceHit& met, Rng& rng) {
    const entt::registry& reg = things_.registry();
    const float speed = std::max(0.1f, std::sqrt(b.vx * b.vx + b.vy * b.vy + b.vz * b.vz));
    const Entity by = reg.valid(b.caster) ? b.caster : kNoEntity;
    tell("shatter", b.caster, b.ability, b.x, b.y, b.z, b.level, met.kind == ProjectileHitKind::Pawn ? 1.0f : 0.0f);
    if (met.kind == ProjectileHitKind::Pawn && met.thing != kNoEntity && reg.valid(met.thing) && reg.all_of<Health, Position>(met.thing) && !reg.get<Health>(met.thing).dead) {
        const Position& at = reg.get<Position>(met.thing);
        if (by != kNoEntity && by != met.thing) {
            combat_.noteHurt(met.thing, by);
        }
        combat_.strikePawn(met.thing, n.damageType, damageOf(n, b.power) * (machine(met.thing) ? n.machineShare : 1.0f), n.penetration, rng, HitFrom{true, at.x - b.vx, at.y - b.vy, true});
    }
    if (frost_ != nullptr) {
        const cold::Vec way{b.vx / speed, b.vy / speed, b.vz / speed};
        const uint64_t seed = (static_cast<uint64_t>(rng.next()) << 32) | rng.next();
        frost_->blast(by, b.ability, cold::Vec{b.x - way.x * 0.35f, b.y - way.y * 0.35f, b.z - way.z * 0.35f}, way, b.level, seed);
    }
}

// ---- Shadowbolt -----------------------------------------------------------------------------------------------------

// All of it into what it struck; what is left hangs there as a small black mist, and bites whoever stands in that.
void SpellSystem::gloom(const SpellBall& b, const SpellNumbers& n, const TraceHit& met, Rng& rng) {
    const entt::registry& reg = things_.registry();
    const Entity by = reg.valid(b.caster) ? b.caster : kNoEntity;
    const float damage = damageOf(n, b.power);
    const float radius = radiusOf(n, b.power);
    const Entity struck = met.kind != ProjectileHitKind::None && met.thing != kNoEntity && reg.valid(met.thing) ? met.thing : kNoEntity;
    const bool pawn = struck != kNoEntity && met.kind == ProjectileHitKind::Pawn && reg.all_of<Health, Position>(struck);
    tell("gloom", b.caster, b.ability, b.x, b.y, b.z, b.level, pawn ? 1.0f : 0.0f);
    if (events_ != nullptr && !events_->empty()) {
        events_->back().target = struck;
    }
    // Who stands in the mist, before anybody is thrown about.
    std::vector<Entity> in;
    if (n.mist > 0.0f && radius > 0.0f) {
        for (const auto [other, thing, pos, health] : reg.view<const Thing, const Position, const Health>().each()) {
            float px = 0.0f, py = 0.0f, pz = 0.0f;
            if (other == struck || thing.category != ThingCategory::Pawn || health.dead || !things_.spawned(other) || Map::footLevel(pos.level) != Map::footLevel(b.level) ||
                (spares_ != nullptr && (*spares_)(b.caster, other)) || !lockAt(other, px, py, pz)) {
                continue;
            }
            const float dx = px - b.x, dy = py - b.y, dz = std::max(0.0f, std::fabs(pz - b.z) - 0.6f);
            if (std::max(0.0f, std::hypot(dx, dy) - combat_.motion().bodyRadius(other)) > radius || dz > radius) {
                continue;
            }
            const TraceHit wall = combat_.trace(b.x, b.y, b.z, px, py, pz, b.level, kNoEntity, CellPos{-1, -1, 0}, false);
            if (wall.kind == ProjectileHitKind::None || wall.t > 0.97f) {
                in.push_back(other);
            }
        }
        std::sort(in.begin(), in.end());
    }
    if (pawn && !reg.get<Health>(struck).dead) {
        const Position& at = reg.get<Position>(struck);
        if (by != kNoEntity && by != struck) {
            combat_.noteHurt(struck, by);
        }
        combat_.strikePawn(struck, n.damageType, damage * (machine(struck) ? n.machineShare : 1.0f), n.penetration, rng, HitFrom{true, at.x - b.vx, at.y - b.vy, false});
        // Back on their heels, by what they weigh: a man gives a good metre, an elephant nothing.
        const float flat = std::hypot(b.vx, b.vy);
        if (shove_ && n.shoveKg > 0.0f && flat > 0.1f && reg.valid(struck) && things_.spawned(struck) && !reg.get<Health>(struck).dead) {
            shove_(by, struck, n.shoveKg, n.shoveSpeed * damageOf(n, b.power) / std::max(1.0f, n.damage[1]), b.vx / flat, b.vy / flat);
        }
    } else if (struck != kNoEntity && !pawn && reg.all_of<HitPoints, Thing>(struck) && (spares_ == nullptr || !(*spares_)(b.caster, struck))) {
        combat_.damageBuilding(struck, static_cast<int>(std::lround(damage)));
    }
    for (const Entity other : in) {
        if (!reg.valid(other) || !things_.spawned(other) || reg.get<Health>(other).dead) {
            continue;
        }
        if (by != kNoEntity && by != other) {
            combat_.noteHurt(other, by);
        }
        combat_.strikePawn(other, n.damageType, damage * n.mist * (machine(other) ? n.machineShare : 1.0f), n.penetration, rng, HitFrom{true, b.x, b.y, true});
    }
}

// ---- Starless maw ---------------------------------------------------------------------------------------------------

int DarkZone::half() const { return static_cast<int>(std::ceil(radius)) + 1; }

float DarkZone::radiusNow() const { return radius * std::min(1.0f, static_cast<float>(age + 2) / static_cast<float>(kDarkOpens)); }

bool DarkZone::holds(int cx, int cy) const {
    const int h = half();
    const int ix = cx - static_cast<int>(std::floor(x)) + h;
    const int iy = cy - static_cast<int>(std::floor(y)) + h;
    const int wide = 2 * h + 1;
    return ix >= 0 && iy >= 0 && ix < wide && iy < wide && cells.size() == static_cast<size_t>(wide * wide) && cells[static_cast<size_t>(iy * wide + ix)] != 0;
}

bool SpellSystem::inDark(const DarkZone& zone, float px, float py, float pz, int level) const {
    if (level != zone.level || !zone.holds(static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py)))) {
        return false;
    }
    const float r = zone.radiusNow();
    const float dx = px - zone.x, dy = py - zone.y, dz = std::max(0.0f, pz - zone.z);
    return dx * dx + dy * dy + dz * dz <= r * r;
}

bool SpellSystem::canOpen(Entity caster, const AbilityDef& a, float x, float y, float& z, int& level, std::string& why) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(caster) || !reg.all_of<Position>(caster) || !std::isfinite(x + y + z)) {
        why = "not here";
        return false;
    }
    const Position& at = reg.get<Position>(caster);
    const CellPos ground{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
    if (!map_.inBounds(ground)) {
        why = "nothing there";
        return false;
    }
    if (a.kind == AbilityKind::Meteor) {
        level = at.level;
        if (std::hypot(x - at.x, y - at.y) > a.range) {
            why = "out of range";
            return false;
        }
        return canMeteor_ && canMeteor_(x, y, level, z, why);
    }
    level = at.level == Map::kDeepLevel ? at.level : floorNear(x, y, z, at.level);
    if (!map_.walkable(CellPos{ground.x, ground.y, level})) {
        why = "there is no room for it there";
        return false;
    }
    z = map_.heightAt(x, y, level);
    const float dx = x - at.x, dy = y - at.y, dz = z - map_.heightAt(at.x, at.y, Map::footLevel(at.level));
    if (std::sqrt(dx * dx + dy * dy + dz * dz) > a.range) {
        why = "out of range";
        return false;
    }
    if (a.kind == AbilityKind::Twister) {
        const SpellNumbers* n = numbers(a.defName);
        if (level != 0 || map_.roof(CellPos{ground.x, ground.y, 0}) != Roof::None) {
            why = "it needs the open sky";
            return false;
        }
        if (n != nullptr && dx * dx + dy * dy < n->stormCore * n->stormCore * 2.0f) {
            why = "too close to you";
            return false;
        }
        return true;  // it comes down from above: nothing in between can stop it
    }
    float cx = 0.0f, cy = 0.0f, cz = 0.0f;
    if (combat_.aimPoint(caster, cx, cy, cz)) {
        const TraceHit wall = combat_.trace(at.x, at.y, cz + 0.3f, x, y, z + 0.4f, at.level, caster, CellPos{-1, -1, 0}, false);
        if (wall.kind != ProjectileHitKind::None && wall.t < 0.95f) {
            why = "something is in the way";
            return false;
        }
    }
    return true;
}

// Where it gets to from its middle: through open doors, round corners, never through a wall.
void SpellSystem::spreadDark(DarkZone& zone) const { spreadOpen(map_, zone.x, zone.y, zone.level, zone.radius, zone.half(), zone.cells); }

void SpellSystem::showDark() const {
    std::vector<DarkBall> darks;
    darks.reserve(zones_.size());
    for (const DarkZone& zone : zones_) {
        darks.push_back(DarkBall{zone.x, zone.y, zone.z, zone.radiusNow(), zone.level, zone.side, zone.half(), zone.cells});
    }
    if (moreDarks_) {
        moreDarks_(darks);
    }
    map_.cover().setDarks(std::move(darks));
}

void SpellSystem::openDark(const SpellCast& c, const AbilityDef&, const SpellNumbers& n) {
    DarkZone zone;
    zone.id = nextBall_++;
    zone.caster = c.caster;
    zone.side = sides_ ? sides_(c.caster) : 0;
    zone.ability = c.ability;
    zone.x = c.aimX;
    zone.y = c.aimY;
    zone.z = c.aimZ;
    zone.radius = radiusOf(n, 1.0f);
    zone.level = c.level;
    spreadDark(zone);
    zones_.push_back(std::move(zone));
    tell("open", c.caster, c.ability, c.aimX, c.aimY, c.aimZ, c.level, radiusOf(n, 1.0f));
    showDark();
}

float SpellSystem::moveFactor(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    float slow = 1.0f;
    if (const SpellCast* c = casts_.empty() ? nullptr : castOf(pawn); c != nullptr && c->phase == SpellPhase::Charge) {
        if (const SpellNumbers* n = numbers(c->ability)) {
            slow = n->windUp;
        }
    }
    if (zones_.empty() || !reg.valid(pawn) || !reg.all_of<Position>(pawn)) {
        return slow;
    }
    const Position& at = reg.get<Position>(pawn);
    const uint32_t side = sides_ ? sides_(pawn) : 0;
    for (const DarkZone& zone : zones_) {
        if (zone.side != 0 && zone.side == side) {
            continue;  // it knows its own
        }
        const SpellNumbers* n = numbers(zone.ability);
        if (n != nullptr && inDark(zone, at.x, at.y, map_.heightAt(at.x, at.y, Map::footLevel(at.level)), at.level)) {
            slow = std::min(slow, n->slow);
        }
    }
    return slow;
}

void SpellSystem::stepDark(Rng& rng) {
    if (zones_.empty()) {
        return;
    }
    const entt::registry& reg = things_.registry();
    for (DarkZone& zone : zones_) {
        const SpellNumbers* n = numbers(zone.ability);
        ++zone.age;
        if (n == nullptr || zone.age % kDarkSpreads == 0) {
            spreadDark(zone);
            const int h = zone.half();
            for (int dy = -h; dy <= h; ++dy) {
                for (int dx = -h; dx <= h; ++dx) {
                    const CellPos c{static_cast<int>(std::floor(zone.x)) + dx, static_cast<int>(std::floor(zone.y)) + dy, zone.level};
                    if (zone.holds(c.x, c.y)) {
                        fire_.extinguish(c, kDarkDouse, "frozen");
                    }
                }
            }
        }
        if (n == nullptr || zone.age % n->every != 0) {
            continue;
        }
        std::vector<Entity> inside;
        for (const auto [pawn, thing, pos, health] : reg.view<const Thing, const Position, const Health>().each()) {
            if (thing.category == ThingCategory::Pawn && !health.dead && things_.spawned(pawn) &&
                inDark(zone, pos.x, pos.y, map_.heightAt(pos.x, pos.y, Map::footLevel(pos.level)), pos.level)) {
                inside.push_back(pawn);
            }
        }
        std::sort(inside.begin(), inside.end());
        for (const Entity pawn : inside) {
            if (!reg.valid(pawn) || reg.get<Health>(pawn).dead) {
                continue;
            }
            const float amount = damageOf(*n, 1.0f) * (machine(pawn) ? n->machineShare : 1.0f);
            const Position at = reg.get<Position>(pawn);
            if (zone.caster != kNoEntity && reg.valid(zone.caster) && zone.caster != pawn) {
                combat_.noteHurt(pawn, zone.caster);
            }
            combat_.strikePawn(pawn, n->damageType, amount, n->penetration, rng);
            tell("bite", zone.caster, zone.ability, at.x, at.y, map_.heightAt(at.x, at.y, Map::footLevel(at.level)) + 1.0f, at.level, amount);
        }
    }
    for (size_t i = 0; i < zones_.size();) {
        const SpellNumbers* n = numbers(zones_[i].ability);
        if (n != nullptr && zones_[i].age < n->life) {
            ++i;
            continue;
        }
        const DarkZone gone = zones_[i];
        zones_.erase(zones_.begin() + static_cast<std::ptrdiff_t>(i));
        tell("close", gone.caster, gone.ability, gone.x, gone.y, gone.z, gone.level, gone.radius);
    }
    showDark();
}

// ---- Blink ----------------------------------------------------------------------------------------------------------

bool SpellSystem::blinkWay(Entity caster, const AbilityDef& a, float ax, float ay, float az, bool open, BlinkWay& out, std::string& why) const {
    const entt::registry& reg = things_.registry();
    out = BlinkWay{};
    if (!reg.valid(caster) || !reg.all_of<Position>(caster) || !std::isfinite(ax + ay + az)) {
        why = "not here";
        return false;
    }
    if (levitate_ != nullptr && levitate_->of(caster) != nullptr) {
        return levitate_->blinkWay(caster, ax, ay, az, open, a.range, out, why);  // in the air: straight there
    }
    const SpellNumbers* n = numbers(a.defName);
    const Position& at = reg.get<Position>(caster);
    const float foot = map_.heightAt(at.x, at.y, Map::footLevel(at.level));
    // Every place feet could get to within its reach, nearest first: a small search of its own, since the shared pathfinder has work
    // in hand that an aim display must not touch.
    struct Place {
        CellPos cell;
        float z = 0.0f;
        float metres = 0.0f;
        int from = -1;
        bool done = false;
    };
    const int reach = static_cast<int>(std::ceil(a.range)) + 1;
    const int wide = 2 * reach + 1;
    const CellPos start = cellOf(at);
    std::vector<Place> places;
    std::vector<int> known(static_cast<size_t>(wide * wide * Map::kAllLevels), -1);
    using Next = std::pair<float, int>;
    std::priority_queue<Next, std::vector<Next>, std::greater<Next>> queue;
    const auto reachTo = [&](CellPos c, float metres, int from) {
        const int ix = c.x - start.x + reach;
        const int iy = c.y - start.y + reach;
        if (metres > a.range || ix < 0 || iy < 0 || ix >= wide || iy >= wide) {
            return;
        }
        int& slot = known[static_cast<size_t>((c.level * wide + iy) * wide + ix)];
        if (slot < 0) {
            slot = static_cast<int>(places.size());
            Place p;
            p.cell = c;
            p.z = map_.heightAt(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, c.level);
            p.metres = metres;
            p.from = from;
            places.push_back(p);
        } else if (places[static_cast<size_t>(slot)].done || places[static_cast<size_t>(slot)].metres <= metres) {
            return;
        } else {
            places[static_cast<size_t>(slot)].metres = metres;
            places[static_cast<size_t>(slot)].from = from;
        }
        queue.push(Next{metres, slot});
    };
    // A door that is shut is in the way like a wall.
    const auto free = [&](CellPos c) { return map_.walkable(c) && !(map_.isDoor(c) && map_.obstacleDm(c) > 0); };
    reachTo(start, 0.0f, -1);
    while (!queue.empty()) {
        const int here = queue.top().second;
        queue.pop();
        if (places[static_cast<size_t>(here)].done) {
            continue;
        }
        places[static_cast<size_t>(here)].done = true;
        const Place p = places[static_cast<size_t>(here)];
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const CellPos c{p.cell.x + dx, p.cell.y + dy, p.cell.level};
                if ((dx == 0 && dy == 0) || !free(c) || (dx != 0 && dy != 0 && (!free(CellPos{c.x, p.cell.y, c.level}) || !free(CellPos{p.cell.x, c.y, c.level})))) {
                    continue;
                }
                if (std::fabs(map_.heightAt(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, c.level) - p.z) > kBlinkStep) {
                    continue;
                }
                reachTo(c, p.metres + (dx != 0 && dy != 0 ? 1.41421356f : 1.0f), here);
            }
        }
        if (map_.linkAt(p.cell)) {
            for (const LevelLink& link : map_.levelLinks()) {
                if (!link.wall && (link.low == p.cell || link.high == p.cell)) {
                    reachTo(link.low == p.cell ? link.high : link.low, p.metres + link.length, here);
                }
            }
        }
    }
    // The way they look, or the point itself.
    float wx = open ? ax : ax - at.x;
    float wy = open ? ay : ay - at.y;
    const float flat = std::hypot(wx, wy);
    if (flat < 0.01f) {
        why = "aim somewhere first";
        return false;
    }
    wx /= flat;
    wy /= flat;
    const float rise = open ? std::clamp(az / flat, -1.0f, 1.0f) : 0.0f;
    std::vector<std::pair<float, float>> others;
    for (const auto [pawn, thing, pos] : reg.view<const Thing, const Position>().each()) {
        if (pawn != caster && thing.category == ThingCategory::Pawn && std::fabs(pos.x - at.x) < a.range + 2.0f && std::fabs(pos.y - at.y) < a.range + 2.0f) {
            others.emplace_back(pos.x, pos.y);
        }
    }
    int best = -1;
    float bestCost = 1.0e30f;
    for (size_t i = 0; i < places.size(); ++i) {
        const Place& p = places[i];
        const float px = static_cast<float>(p.cell.x) + 0.5f;
        const float py = static_cast<float>(p.cell.y) + 0.5f;
        const float dx = px - at.x, dy = py - at.y, dz = p.z - foot;
        const float straight = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (!p.done || straight < kBlinkLeast || p.metres > (n != nullptr ? n->detour : 1.35f) * straight + kBlinkSlack || map_.hasTrunk(p.cell)) {
            continue;
        }
        const float along = dx * wx + dy * wy;
        const float aside = std::fabs(dx * wy - dy * wx);
        float cost = 0.0f;
        if (open) {
            if (along < kBlinkLeast || aside > kBlinkAside) {
                continue;
            }
            cost = (a.range - along) + 4.0f * aside + 1.5f * std::fabs(dz - rise * along);
        } else {
            const float ox = px - ax, oy = py - ay, oz = p.z - az;
            cost = std::sqrt(ox * ox + oy * oy + 4.0f * oz * oz) + 0.01f * p.metres;
        }
        if (cost >= bestCost - 1.0e-4f || std::any_of(others.begin(), others.end(), [&](const std::pair<float, float>& o) { return std::hypot(o.first - px, o.second - py) < kBlinkApart + 0.3f; })) {
            continue;
        }
        bestCost = cost;
        best = static_cast<int>(i);
    }
    if (best < 0) {
        why = "there is no way there";
        return false;
    }
    const Place& end = places[static_cast<size_t>(best)];
    // Within the cell where they aimed, clear of what stands next to it.
    const float px = static_cast<float>(end.cell.x) + 0.5f;
    const float py = static_cast<float>(end.cell.y) + 0.5f;
    const float t = open ? (px - at.x) * wx + (py - at.y) * wy : 0.0f;
    const float gx = open ? at.x + wx * t : ax;
    const float gy = open ? at.y + wy * t : ay;
    const auto room = [&](int dx, int dy) { return free(CellPos{end.cell.x + dx, end.cell.y + dy, end.cell.level}) ? 0.4f : 0.0f; };
    out.x = std::clamp(gx, px - room(-1, 0), px + room(1, 0));
    out.y = std::clamp(gy, py - room(0, -1), py + room(0, 1));
    out.level = end.cell.level;
    out.z = map_.heightAt(out.x, out.y, out.level);
    out.metres = end.metres;
    for (int i = best; i >= 0; i = places[static_cast<size_t>(i)].from) {
        const Place& p = places[static_cast<size_t>(i)];
        out.points.push_back(BlinkWay::Point{static_cast<float>(p.cell.x) + 0.5f, static_cast<float>(p.cell.y) + 0.5f, p.z});
    }
    std::reverse(out.points.begin(), out.points.end());
    out.points.front() = BlinkWay::Point{at.x, at.y, foot};
    out.points.back() = BlinkWay::Point{out.x, out.y, out.z};
    return true;
}

void SpellSystem::blink(Entity caster, const AbilityDef& a, const BlinkWay& way) {
    entt::registry& reg = things_.registry();
    Position& at = reg.get<Position>(caster);
    tell("leave", caster, a.defName, at.x, at.y, map_.heightAt(at.x, at.y, Map::footLevel(at.level)) + combat_.liftOf(caster), at.level, way.metres);
    at.x = way.x;
    at.y = way.y;
    at.level = way.level;
    if (levitate_ != nullptr) {
        levitate_->put(caster, way.x, way.y, way.z);
    }
    if (Mover* mover = reg.try_get<Mover>(caster)) {
        mover->path.clear();  // it goes on at the pace it had, from here
        mover->next = 0;
        mover->fromX = at.x;
        mover->fromY = at.y;
        mover->gaveUp = false;
    }
    if (moved_) {
        moved_(caster);
    }
    BlinkSeen seen;
    seen.id = nextBall_++;
    seen.caster = caster;
    seen.way = way;
    blinks_.push_back(std::move(seen));
    tell("arrive", caster, a.defName, way.x, way.y, way.z, way.level, way.metres);
}

}  // namespace colony
