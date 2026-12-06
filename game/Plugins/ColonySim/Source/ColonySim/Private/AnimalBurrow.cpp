// Burrowers: creatures that dig into the ground, tunnel under everything to their enemy and burst up beside it (the
// tunnel wyrm, sneed 2026-12-06). See docs/design/monsters.md "Burrowers".
//
// Under the ground the creature is off the map (Things::despawn): nothing can see, shoot or hit it, and walls don't stop
// it. Its place under the ground is kept on its Animal (`burrowX`, `burrowY`), and the snapshot's `burrows` lists it
// so Unreal can draw the ridge of churned earth moving over it. The dive and the emergence happen on the map, with the
// creature's Burrow and Emerge clips.

#include "ColonySim/Animals.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

void burrowHalt(Mover& mover) {
    mover.path.clear();
    mover.next = 0;
    mover.vx = 0.0f;
    mover.vy = 0.0f;
}

Rng burrowRngFor(uint64_t seed, Entity e, int64_t now) {
    return Rng(seed ^ (static_cast<uint64_t>(entt::to_integral(e)) * 0x9E3779B97F4A7C15ull) ^ static_cast<uint64_t>(now) ^
                   0xB0B0CAFEull,
               19);
}

}  // namespace

bool AnimalSystem::burrowing(Entity animal) const {
    const Animal* a = things_.registry().try_get<Animal>(animal);
    return a != nullptr && a->burrow != BurrowPhase::None;
}

std::vector<BurrowView> AnimalSystem::burrows() const {
    std::vector<BurrowView> out;
    const entt::registry& reg = things_.registry();
    for (const auto [e, a, thing] : reg.view<const Animal, const Thing>().each()) {
        if (a.burrow != BurrowPhase::Under) {
            continue;
        }
        BurrowView v;
        v.id = e;
        v.def = thing.def;
        v.x = a.burrowX;
        v.y = a.burrowY;
        if (a.enemy != kNoEntity && reg.valid(a.enemy) && reg.all_of<Position>(a.enemy)) {
            const Position& q = reg.get<Position>(a.enemy);
            const float dx = q.x - a.burrowX;
            const float dy = q.y - a.burrowY;
            const float d = std::sqrt(dx * dx + dy * dy);
            const Kind* kind = kindOf(e);
            if (d > 1e-3f && kind != nullptr) {
                v.vx = dx / d * kind->underSpeed;
                v.vy = dy / d * kind->underSpeed;
            }
        }
        out.push_back(v);
    }
    std::sort(out.begin(), out.end(), [](const BurrowView& l, const BurrowView& r) { return l.id < r.id; });
    return out;
}

bool AnimalSystem::startDive(Entity e, Animal& a, const Kind& kind, float enemyDistance, int64_t now) {
    entt::registry& reg = things_.registry();
    if (!kind.burrower || a.burrow != BurrowPhase::None || now < a.burrowAfter || enemyDistance < kind.burrowMinDistance) {
        return false;
    }
    const Position* pos = reg.try_get<Position>(e);
    const Health* h = reg.try_get<Health>(e);
    // Only from open ground on the ground floor: not off a roof or a bridge, and not while hurt to the ground.
    if (pos == nullptr || pos->level != 0 || (h != nullptr && (h->downed || h->dead))) {
        return false;
    }
    if (!map_.walkable(cellOf(*pos))) {
        return false;
    }
    burrowHalt(reg.get<Mover>(e));
    a.burrow = BurrowPhase::Dive;
    a.burrowSteps = kind.diveSteps;
    a.burrowX = pos->x;
    a.burrowY = pos->y;
    a.nextThink = now + 1;
    ++dives_;
    if (events_ != nullptr) {
        Event ev;
        ev.type = EventType::BurrowDived;
        ev.thing = e;
        ev.def = kind.def;
        ev.x = pos->x;
        ev.y = pos->y;
        ev.z = map_.heightAt(pos->x, pos->y);
        ev.cell = cellOf(*pos);
        events_->push_back(std::move(ev));
    }
    return true;
}

void AnimalSystem::burrowStep(Entity e, Animal& a, const Kind& kind, int64_t now) {
    entt::registry& reg = things_.registry();
    const Health* h = reg.try_get<Health>(e);
    const bool spawned = reg.all_of<Position>(e);
    if (h != nullptr && (h->dead || h->downed)) {
        // Hurt to the ground or killed in a dive or an emergence: it lies where it is. Under the ground it can't be hurt.
        if (spawned) {
            a.burrow = BurrowPhase::None;
            a.burrowSteps = 0;
            return;
        }
    }
    switch (a.burrow) {
        case BurrowPhase::Dive: {
            if (spawned) {
                burrowHalt(reg.get<Mover>(e));
            }
            if (--a.burrowSteps > 0) {
                return;
            }
            if (spawned) {
                const Position& p = reg.get<Position>(e);
                a.burrowX = p.x;
                a.burrowY = p.y;
                things_.despawn(e);
            }
            a.burrow = BurrowPhase::Under;
            a.burrowSteps = kind.maxUnderSteps;
            return;
        }
        case BurrowPhase::Under: {
            // At its enemy while that is on the ground floor of the map; else it comes up where it is.
            bool goal = false;
            float gx = a.burrowX;
            float gy = a.burrowY;
            if (a.enemy != kNoEntity && reg.valid(a.enemy) && reg.all_of<Position>(a.enemy)) {
                const Health* eh = reg.try_get<Health>(a.enemy);
                const Position& q = reg.get<Position>(a.enemy);
                if (q.level == 0 && (eh == nullptr || !eh->dead)) {
                    goal = true;
                    gx = q.x;
                    gy = q.y;
                }
            }
            const float dx = gx - a.burrowX;
            const float dy = gy - a.burrowY;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d > kind.emergeDistance) {
                const float stepM = std::min(kind.underSpeed, d - kind.emergeDistance * 0.5f);
                a.burrowX += dx / d * stepM;
                a.burrowY += dy / d * stepM;
            }
            a.burrowX = std::clamp(a.burrowX, 0.5f, static_cast<float>(map_.width()) - 0.5f);
            a.burrowY = std::clamp(a.burrowY, 0.5f, static_cast<float>(map_.height()) - 0.5f);
            if (--a.burrowSteps <= 0 || !goal || d <= kind.emergeDistance) {
                emerge(e, a, kind, now);
            }
            return;
        }
        case BurrowPhase::Emerge: {
            if (spawned) {
                burrowHalt(reg.get<Mover>(e));
            }
            if (--a.burrowSteps > 0) {
                return;
            }
            a.burrow = BurrowPhase::None;
            a.burrowAfter = now + kind.burrowCooldown;
            a.nextThink = now;
            return;
        }
        case BurrowPhase::None: return;
    }
}

void AnimalSystem::emerge(Entity e, Animal& a, const Kind& kind, int64_t now) {
    entt::registry& reg = things_.registry();
    // Up through the nearest open ground: a wall, a rock or deep water over it pushes it to the side.
    const CellPos at{static_cast<int>(std::floor(a.burrowX)), static_cast<int>(std::floor(a.burrowY)), 0};
    CellPos cell = at;
    bool found = map_.walkable(cell);
    for (int r = 1; r <= 6 && !found; ++r) {
        for (int dy = -r; dy <= r && !found; ++dy) {
            for (int dx = -r; dx <= r && !found; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != r) {
                    continue;
                }
                const CellPos c{at.x + dx, at.y + dy, 0};
                if (map_.walkable(c)) {
                    cell = c;
                    found = true;
                }
            }
        }
    }
    if (!found || !things_.spawnAt(e, cell)) {
        // Nowhere to come up (it should not happen on a map with any ground): it waits a moment and tries again.
        a.burrowSteps = 30;
        return;
    }
    Position& p = reg.get<Position>(e);
    if (cell.x == at.x && cell.y == at.y) {
        p.x = a.burrowX;
        p.y = a.burrowY;
    }
    if (Posture* posture = reg.try_get<Posture>(e); posture != nullptr && a.enemy != kNoEntity && reg.valid(a.enemy) &&
                                                    reg.all_of<Position>(a.enemy)) {
        const Position& q = reg.get<Position>(a.enemy);
        const float fx = q.x - p.x;
        const float fy = q.y - p.y;
        const float fl = std::sqrt(fx * fx + fy * fy);
        if (fl > 1e-3f) {
            posture->facingX = fx / fl;
            posture->facingY = fy / fl;
        }
    }
    if (Mover* mover = reg.try_get<Mover>(e)) {
        burrowHalt(*mover);
    }
    a.burrow = BurrowPhase::Emerge;
    a.burrowSteps = kind.emergeSteps;
    a.nextThink = now + 1;
    ++emergences_;
    // The burst: everyone (but its own kind) standing over it is thrown off their feet and struck.
    int knocked = 0;
    if (combat_ != nullptr && kind.burstRadius > 0.0f) {
        const Faction* own = reg.try_get<Faction>(e);
        std::vector<Entity> over;
        for (const auto [v, q, vh] : reg.view<const Position, const Health>().each()) {
            if (v == e || vh.dead || q.level != 0 || !reg.all_of<Posture>(v)) {
                continue;
            }
            const Faction* f = reg.try_get<Faction>(v);
            if (own != nullptr && f != nullptr && f->id == own->id) {
                continue;
            }
            const float dx = q.x - p.x;
            const float dy = q.y - p.y;
            if (dx * dx + dy * dy <= kind.burstRadius * kind.burstRadius) {
                over.push_back(v);
            }
        }
        std::sort(over.begin(), over.end());
        Rng rng = burrowRngFor(seed_, e, now);
        for (const Entity v : over) {
            HitFrom from;
            from.known = true;
            from.x = p.x;
            from.y = p.y;
            from.blow = true;
            if (kind.burstDamage > 0.0f && kind.burstType.valid()) {
                combat_->strikePawn(v, kind.burstType, kind.burstDamage, 0.0f, rng, from);
            }
            if (reg.valid(v) && combat_->knockDown(v, from, std::max(kind.burstDamage, 10.0f))) {
                ++knocked;
            }
        }
    }
    if (events_ != nullptr) {
        Event ev;
        ev.type = EventType::BurrowEmerged;
        ev.thing = e;
        ev.def = kind.def;
        ev.x = p.x;
        ev.y = p.y;
        ev.z = map_.heightAt(p.x, p.y);
        ev.cell = cellOf(p);
        ev.count = knocked;
        events_->push_back(std::move(ev));
    }
}

}  // namespace colony
