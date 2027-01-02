// Chain lightning (sneed 2026-12-27): whom it strikes, and in what order. Docs: docs/design/abilities.md "Chain lightning".
#include "ColonySim/Spells.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

constexpr float kChainAside = 1.1f;     // metres beside the way they aim somebody may stand and still be meant...
constexpr float kChainAsideFar = 0.07f;  // ...and this much more for each metre away
constexpr float kChainThere = 0.96f;    // of the way to somebody's middle that has to be clear: the rest is they themselves

float chainLen(float x, float y, float z) { return std::sqrt(x * x + y * y + z * z); }

}  // namespace

// Where lightning runs in: a body's middle, a turret's.
bool SpellSystem::chainPoint(Entity whom, float& x, float& y, float& z) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(whom) || !things_.spawned(whom) || !reg.all_of<Thing, Position>(whom)) {
        return false;
    }
    if (const Health* health = reg.try_get<Health>(whom); health != nullptr && health->dead) {
        return false;
    }
    return lockAt(whom, x, y, z);
}

// Nothing solid between: people don't stop it, walls, rock and the ground do. Each end's own storey has its say.
bool SpellSystem::chainClear(float x0, float y0, float z0, int level0, Entity from, Entity to, float x1, float y1, float z1) const {
    const entt::registry& reg = things_.registry();
    const int level1 = Map::footLevel(reg.get<Position>(to).level);
    const auto open = [&](float ax, float ay, float az, float bx, float by, float bz, int level) {
        const TraceHit hit = combat_.trace(ax, ay, az, bx, by, bz, level, from, CellPos{-1, -1, 0}, false);
        return hit.kind == ProjectileHitKind::None || hit.thing == to || hit.t > kChainThere;
    };
    if (!open(x0, y0, z0, x1, y1, z1, Map::footLevel(level0))) {
        return false;
    }
    return level1 == Map::footLevel(level0) || open(x0, y0, z0, x1, y1, z1, level1);
}

// The first one: whom they are locked on to; else whoever the aim meets; else the enemy nearest to the way they aim.
Entity SpellSystem::chainFirst(const SpellCast& c, const AbilityDef& a, float x, float y, float z) const {
    const entt::registry& reg = things_.registry();
    const int level = reg.get<Position>(c.caster).level;
    float tx = 0.0f, ty = 0.0f, tz = 0.0f;
    const auto reaches = [&](Entity whom) {
        return chainPoint(whom, tx, ty, tz) && chainLen(tx - x, ty - y, tz - z) <= a.range && chainClear(x, y, z, level, c.caster, whom, tx, ty, tz);
    };
    const auto own = [&](Entity whom) { return whom == c.caster || (sides_ && reg.get<Thing>(whom).category == ThingCategory::Pawn && sides_(whom) == sides_(c.caster) && !(foes_ && foes_(c.caster, whom))); };
    if (c.lock != kNoEntity && reg.valid(c.lock) && reg.all_of<Thing>(c.lock) && !own(c.lock) && reaches(c.lock) && (a.kind != AbilityKind::Roots || reg.get<Thing>(c.lock).category == ThingCategory::Pawn)) {
        return c.lock;
    }
    float dx = c.aimX - (c.open ? 0.0f : x), dy = c.aimY - (c.open ? 0.0f : y), dz = c.aimZ - (c.open ? 0.0f : z);
    const float l = chainLen(dx, dy, dz);
    if (l < 1.0e-3f) {
        return kNoEntity;
    }
    dx /= l;
    dy /= l;
    dz /= l;
    const TraceHit hit = combat_.trace(x, y, z, x + dx * a.range, y + dy * a.range, z + dz * a.range, level, c.caster, CellPos{-1, -1, 0}, true);
    if (hit.kind == ProjectileHitKind::Pawn && hit.thing != kNoEntity && !own(hit.thing) && reaches(hit.thing)) {
        return hit.thing;
    }
    if (!foes_) {
        return kNoEntity;
    }
    Entity best = kNoEntity;
    float least = 1.0e30f;
    chainNear(x, y, a.range, [&](Entity whom) {
        if (whom == c.caster || !foes_(c.caster, whom) || (a.kind == AbilityKind::Roots && reg.get<Thing>(whom).category != ThingCategory::Pawn) || !chainPoint(whom, tx, ty, tz)) {
            return;
        }
        const float ox = tx - x, oy = ty - y, oz = tz - z;
        const float along = ox * dx + oy * dy + oz * dz;
        const float aside = chainLen(ox - dx * along, oy - dy * along, oz - dz * along);
        const float score = aside / (kChainAside + kChainAsideFar * along) + 0.02f * along;
        if (along <= 0.2f || aside > kChainAside + kChainAsideFar * along || score > least || (score == least && !(whom < best)) || !reaches(whom)) {
            return;
        }
        least = score;
        best = whom;
    });
    return best;
}

// Everything that could be struck round there: bodies and turrets, whoever's.
template <typename Fn>
void SpellSystem::chainNear(float x, float y, float reach, Fn&& each) const {
    const entt::registry& reg = things_.registry();
    for (const auto [e, thing, pos] : reg.view<const Thing, const Position>().each()) {
        if (std::fabs(pos.x - x) <= reach && std::fabs(pos.y - y) <= reach && (thing.category == ThingCategory::Pawn || reg.all_of<Turret>(e))) {
            each(e);
        }
    }
}

// All of it in one step: on to the nearest enemy that can be seen from the last one, no one twice, weaker each time.
void SpellSystem::chain(const SpellCast& c, const AbilityDef& a, const SpellNumbers& n, Rng& rng) {
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(c.caster);
    ChainSeen seen;
    seen.id = nextBall_++;
    seen.caster = c.caster;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    const float faceX = c.open ? c.aimX : c.aimX - at.x;
    const float faceY = c.open ? c.aimY : c.aimY - at.y;
    if (!hand(c.caster, faceX, faceY, true, x, y, z, 1)) {
        return;
    }
    seen.points.push_back(ChainSeen::Point{c.caster, x, y, z, 0.0f});
    int level = at.level;
    // Looked for from the chest: a hand thrust out past somebody at arm's length would have them behind it.
    float fromX = at.x, fromY = at.y, fromZ = z;
    Entity last = c.caster;
    Entity whom = chainFirst(c, a, fromX, fromY, fromZ);
    float damage = damageOf(n, 1.0f);
    bool field = false;
    for (int link = 0; link <= n.jumps && whom != kNoEntity; ++link) {
        float tx = 0.0f, ty = 0.0f, tz = 0.0f;
        chainPoint(whom, tx, ty, tz);
        float t = 1.0f;
        if (domes_ && domes_(fromX, fromY, fromZ, tx, ty, tz, c.caster, damage * n.domeFactor, true, t)) {
            seen.points.push_back(ChainSeen::Point{kNoEntity, fromX + (tx - fromX) * t, fromY + (ty - fromY) * t, fromZ + (tz - fromZ) * t, 0.0f});
            field = true;
            break;  // it runs down over the field and away
        }
        seen.points.push_back(ChainSeen::Point{whom, tx, ty, tz, damage});
        level = reg.get<Position>(whom).level;
        fromX = tx;
        fromY = ty;
        fromZ = tz;
        last = whom;
        damage *= n.fade;
        whom = kNoEntity;
        float near = 1.0e30f;
        chainNear(fromX, fromY, n.jumpRange, [&](Entity next) {
            const bool struck = std::any_of(seen.points.begin(), seen.points.end(), [&](const ChainSeen::Point& p) { return p.thing == next; });
            if (struck || !foes_ || !foes_(c.caster, next) || health_.incapacitated(next) || !chainPoint(next, tx, ty, tz)) {
                return;
            }
            const float d = chainLen(tx - fromX, ty - fromY, tz - fromZ);
            if (d > n.jumpRange || d > near || (d == near && !(next < whom)) || !chainClear(fromX, fromY, fromZ, level, last, next, tx, ty, tz)) {
                return;
            }
            near = d;
            whom = next;
        });
    }
    if (seen.points.size() == 1) {
        // Nobody left to strike: into whatever the hand points at, or out into the air.
        const float dx = c.aimX - (c.open ? 0.0f : fromX), dy = c.aimY - (c.open ? 0.0f : fromY), dz = c.aimZ - (c.open ? 0.0f : fromZ);
        const float l = std::max(1.0e-3f, chainLen(dx, dy, dz));
        const float far = 0.4f * a.range;
        const TraceHit hit = combat_.trace(fromX, fromY, fromZ, fromX + dx / l * far, fromY + dy / l * far, fromZ + dz / l * far, level, c.caster, CellPos{-1, -1, 0}, false);
        const float t = hit.kind != ProjectileHitKind::None ? hit.t : 1.0f;
        seen.points.push_back(ChainSeen::Point{kNoEntity, fromX + dx / l * far * t, fromY + dy / l * far * t, fromZ + dz / l * far * t, 0.0f});
    }
    const int struck = static_cast<int>(std::count_if(seen.points.begin() + 1, seen.points.end(), [](const ChainSeen::Point& p) { return p.thing != kNoEntity; }));
    tell("chain", c.caster, c.ability, x, y, z, at.level, static_cast<float>(struck));
    const ChainSeen done = seen;
    chains_.push_back(std::move(seen));
    for (size_t i = 1; i < done.points.size(); ++i) {
        const ChainSeen::Point& p = done.points[i];
        if (p.thing == kNoEntity) {
            tell(field ? "field" : "ground", c.caster, c.ability, p.x, p.y, p.z, level, 0.0f);
            continue;
        }
        if (!reg.valid(p.thing) || !things_.spawned(p.thing)) {
            continue;  // what the one before it did took them off the map
        }
        const bool pawn = reg.get<Thing>(p.thing).category == ThingCategory::Pawn;
        tell("shock", c.caster, c.ability, p.x, p.y, p.z, reg.get<Position>(p.thing).level, p.damage);
        if (events_ != nullptr) {
            events_->back().target = p.thing;
        }
        if (!pawn) {
            combat_.damageBuilding(p.thing, static_cast<int>(std::lround(p.damage * n.machineShare)));
            continue;
        }
        const bool mech = machine(p.thing);
        const ChainSeen::Point& before = done.points[i - 1];
        combat_.noteHurt(p.thing, c.caster);
        combat_.strikePawn(p.thing, n.damageType, p.damage * (mech ? n.machineShare : 1.0f), n.penetration, rng, HitFrom{true, before.x, before.y, true});
        const int stun = mech ? n.machineStun : n.stun;
        if (stun_ && stun > 0 && reg.valid(p.thing) && things_.spawned(p.thing) && !reg.get<Health>(p.thing).dead) {
            stun_(p.thing, std::max(1, static_cast<int>(std::lround(static_cast<float>(stun) * p.damage / std::max(1.0f, damageOf(n, 1.0f))))));
        }
    }
}

Entity SpellSystem::chainTarget(Entity caster, const AbilityDef& a, float ax, float ay, float az, bool open, Entity lock) const {
    const entt::registry& reg = things_.registry();
    float x = 0.0f, y = 0.0f, z = 0.0f;
    if (!reg.valid(caster) || !reg.all_of<Position, Posture>(caster) || !hand(caster, open ? ax : ax - reg.get<Position>(caster).x, open ? ay : ay - reg.get<Position>(caster).y, true, x, y, z, 1)) {
        return kNoEntity;
    }
    SpellCast c;
    c.caster = caster;
    c.aimX = ax;
    c.aimY = ay;
    c.aimZ = az;
    c.open = open;
    c.lock = lock;
    return chainFirst(c, a, reg.get<Position>(caster).x, reg.get<Position>(caster).y, z);
}

}  // namespace colony
