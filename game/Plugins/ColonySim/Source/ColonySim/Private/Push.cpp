#include "ColonySim/Push.h"

#include "ColonySim/BodyMass.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Health.h"
#include "ColonySim/Holes.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>

// The one rule for running into something: docs/design/pushing.md.

namespace colony {

PushRules PushRules::read(const TunedDefs& defs) {
    PushRules r;
    const Def* def = defs.find("Rules", "PushRules");
    if (def == nullptr) {
        return r;
    }
    const auto num = [&](const char* name, float& value) {
        value = std::max(0.0f, static_cast<float>(def->number((std::string(name) + ".value").c_str(), static_cast<double>(value))));
    };
    num("give", r.give);
    num("stopShare", r.stopShare);
    num("throughShare", r.throughShare);
    num("downSpeed", r.downSpeed);
    num("shoveSpeed", r.shoveSpeed);
    num("steadyPoise", r.steadyPoise);
    num("steadyLeast", r.steadyLeast);
    num("steadyMost", r.steadyMost);
    num("shovePerSpeed", r.shovePerSpeed);
    num("shoveMost", r.shoveMost);
    num("throwMost", r.throwMost);
    num("lift", r.lift);
    num("joulesPerHitPoint", r.joulesPerHitPoint);
    num("hurtShare", r.hurtShare);
    num("wideFactor", r.wideFactor);
    num("back", r.back);
    r.steadyPoise = std::max(0.1f, r.steadyPoise);
    r.steadyMost = std::max(r.steadyLeast, r.steadyMost);
    r.joulesPerHitPoint = std::max(1.0f, r.joulesPerHitPoint);
    r.throwMost = std::max(0.5f, r.throwMost);
    return r;
}

namespace push {

PushResult meet(const PushRules& rules, const PushMover& mover, const PushTarget& target) {
    PushResult out;
    if (mover.speed <= 0.0f || mover.kg <= 0.0f || mover.force <= 0.0f) {
        return out;
    }
    const float weight = mover.kg * mover.force;
    const float share = weight / (weight + std::max(1.0f, target.kg));
    out.speed = (1.0f + rules.give) * mover.speed * share;
    if (share < rules.stopShare && !target.lies) {
        out.speed *= 0.25f;  // it hardly notices
        return out;
    }
    out.keeps = share;
    if (out.speed >= rules.downSpeed * target.steady || target.lies) {
        out.outcome = share >= rules.throughShare || target.lies ? PushOutcome::Through : PushOutcome::Down;
    } else if (out.speed >= rules.shoveSpeed) {
        out.outcome = PushOutcome::Shove;
    } else {
        out.keeps = 0.0f;
    }
    return out;
}

PushResult meetFixed(const PushRules& rules, const PushMover& mover, float hitPoints, float& harm) {
    PushResult out;
    const float joules = 0.5f * mover.kg * mover.force * mover.speed * mover.speed;
    const float needs = std::max(1.0f, hitPoints) * rules.joulesPerHitPoint;
    if (joules > needs) {
        out.outcome = PushOutcome::Through;
        out.keeps = std::sqrt(1.0f - needs / joules);
        harm = hitPoints + 1.0f;
        return out;
    }
    harm = joules / rules.joulesPerHitPoint * rules.hurtShare;
    return out;
}

}  // namespace push

PushSystem::PushSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, MeleeSystem& melee, ThrowSystem& thrown, FlungSystem& flung,
                       const DefDatabase& defs)
    : things_(things), map_(map), combat_(combat), health_(health), melee_(melee), thrown_(thrown), flung_(flung), defs_(defs) {
    readNumbers(defs);
}

void PushSystem::readNumbers(const TunedDefs& defs) { rules_ = PushRules::read(defs); }

float PushSystem::massOf(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Thing* thing = reg.valid(pawn) ? reg.try_get<Thing>(pawn) : nullptr;
    if (thing == nullptr) {
        return 75.0f;
    }
    float kg = bodyMassKg(defs_.get(thing->def));
    if (const Gear* gear = reg.try_get<Gear>(pawn)) {
        const auto weigh = [&](Entity item) {
            if (item != kNoEntity && reg.valid(item) && reg.all_of<Thing>(item)) {
                kg += static_cast<float>(defs_.get(reg.get<Thing>(item).def).number("stats.mass", 0.0));
            }
        };
        weigh(gear->weapon);
        for (const Entity item : gear->apparel) {
            weigh(item);
        }
    }
    return std::max(1.0f, kg);
}

PushTarget PushSystem::targetOf(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    PushTarget t;
    t.kg = massOf(pawn);
    if (const Entity mount = reg.all_of<Rider>(pawn) ? reg.get<Rider>(pawn).mount : kNoEntity; mount != kNoEntity && reg.valid(mount)) {
        t.kg += massOf(mount);
    }
    const Health* h = reg.try_get<Health>(pawn);
    t.lies = (h != nullptr && (h->dead || h->downed)) || reg.any_of<KnockedDown, Thrown>(pawn);
    // Shaken already, it stands less firmly.
    const float poise = melee_.poiseMax(pawn) * (0.5f + 0.5f * melee_.poiseShare(pawn));
    t.steady = std::clamp(poise / rules_.steadyPoise, rules_.steadyLeast, rules_.steadyMost);
    return t;
}

PushResult PushSystem::tryPawn(const PushMover& mover, Entity met) const { return push::meet(rules_, mover, targetOf(met)); }

PushResult PushSystem::pawn(Entity by, const PushMover& mover, Entity met, float dx, float dy) {
    entt::registry& reg = things_.registry();
    PushResult out;
    if (!reg.valid(met) || !things_.spawned(met) || !reg.all_of<Position, Posture>(met) || reg.any_of<Held>(met)) {
        out.outcome = PushOutcome::Through;
        out.keeps = 1.0f;
        return out;
    }
    const PushTarget target = targetOf(met);
    out = push::meet(rules_, mover, target);
    if (out.outcome == PushOutcome::Stop) {
        ++stops_;
        return out;
    }
    const float v = std::min(rules_.throwMost, out.speed);
    if (out.outcome == PushOutcome::Through || out.outcome == PushOutcome::Down) {
        if (target.lies) {
            return out;  // stepped over
        }
        if (reg.all_of<Rider>(met) && unseat_) {
            unseat_(met);
        }
        ++throughs_;
        if (reg.valid(met) && thrown_.fling(met, dx * v, dy * v, 1.0f + rules_.lift * v, 0.9f, ThrowCause::Blow, by)) {
            return out;
        }
        out.outcome = PushOutcome::Shove;  // held up by what it rides, say
    }
    if (reg.valid(met) && !reg.any_of<Rider, Mount, Thrown>(met)) {
        const float metres = std::min(rules_.shoveMost, rules_.shovePerSpeed * v);
        combat_.motion().push(met, dx, dy, metres, 12);
        const Position& at = reg.get<Position>(met);
        HitFrom from;
        from.known = true;
        from.x = at.x - dx;
        from.y = at.y - dy;
        // A person steps back under it (the stagger clips), as far as the knock is worth; what has no such clips keeps the plain push.
        from.blow = combat_.motion().hasClips(met);
        from.moves = true;
        combat_.stagger(met, from);
        if (from.blow) {
            combat_.motion().carryClip(met, metres);
        }
    }
    return out;
}

PushResult PushSystem::built(Entity by, const PushMover& mover, Entity building, float dx, float dy, float z) {
    entt::registry& reg = things_.registry();
    PushResult out;
    const HitPoints* hp = reg.valid(building) ? reg.try_get<HitPoints>(building) : nullptr;
    if (hp == nullptr || !reg.all_of<Position>(building)) {
        ++stops_;
        return out;  // rock
    }
    if (flung_.loose(building)) {
        // Not bolted down: it goes the way it was struck, by weight.
        const float weight = mover.kg * mover.force;
        const float kg = std::max(0.5f, flung_.massKg(building));
        const float share = weight / (weight + kg);
        const float goes = std::min(rules_.throwMost * 1.5f, (1.0f + rules_.give) * mover.speed * share);
        if (share >= rules_.stopShare && flung_.fling(building, dx * goes, dy * goes, 0.8f + rules_.lift * goes, by)) {
            out.outcome = PushOutcome::Through;
            out.speed = goes;
            out.keeps = share;
            ++throughs_;
            return out;
        }
    }
    const Position at = reg.get<Position>(building);
    const Footprint* foot = reg.try_get<Footprint>(building);
    const int squares = foot != nullptr ? std::max(1, static_cast<int>(foot->sizeX) * static_cast<int>(foot->sizeY)) : 1;
    float harm = 0.0f;
    out = push::meetFixed(rules_, mover, static_cast<float>(hp->current) * (1.0f + rules_.wideFactor * static_cast<float>(squares - 1)), harm);
    const int taken = std::max(0, out.outcome == PushOutcome::Through ? hp->current + 1 : static_cast<int>(harm / (1.0f + rules_.wideFactor * static_cast<float>(squares - 1))));
    if (out.outcome == PushOutcome::Through) {
        ++throughs_;
    } else {
        ++stops_;
    }
    if (taken > 0) {
        Holes::note(reg, building, at.x - 0.5f * dx, at.y - 0.5f * dy, z, hp->current, taken, HoleKind::Blow);
        combat_.damageBuilding(building, taken);
    }
    return out;
}

PushResult PushSystem::tree(const PushMover& mover, float x, float y, int level, float dx, float dy) {
    PushResult out;
    const Plants* plants = combat_.plants();
    if (plants == nullptr || level != 0) {
        return out;
    }
    const CellPos middle{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
    for (int oy = -1; oy <= 1; ++oy) {
        for (int ox = -1; ox <= 1; ++ox) {
            const CellPos c{middle.x + ox, middle.y + oy, 0};
            float tx = 0.0f, ty = 0.0f, radius = 0.0f, height = 0.0f;
            if (!map_.inBounds(c) || !plants->has(c) || !plants->trunkOf(c, tx, ty, radius, height) || std::hypot(tx - x, ty - y) > radius + 0.45f) {
                continue;
            }
            float harm = 0.0f;
            const float most = static_cast<float>(plants->maxHitPoints(c));
            out = push::meetFixed(rules_, mover, most, harm);
            (void)combat_.hurtPlant(c, static_cast<int>(std::max(1.0f, std::min(harm, most + 1.0f))), x - dx, y - dy);
            ++(out.outcome == PushOutcome::Through ? throughs_ : stops_);
            return out;
        }
    }
    return out;
}

}  // namespace colony
