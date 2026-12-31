#include "ColonySim/FrostNova.h"

#include "ColonySim/BodyMass.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Rifts.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>
#include <utility>

// Frost nova, what it does: docs/design/abilities.md "Frost nova". What it looks like is Unreal's (NovaSubsystem).

namespace colony {

namespace {

constexpr float kNovaSteps = 30.0f;
constexpr float kNovaTorn = 0.7f;      // metres off the spot in one step: something stronger than ice moved them
constexpr int kNovaKeeps = 45;         // steps a ring stays after its run, for the eye
constexpr float kNovaDouse = 0.6f;     // of a fire's size the ring takes
constexpr size_t kNovaMost = 160;      // bodies held at once

}  // namespace

FrostNovaSystem::FrostNovaSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, Fire& fire, const DefDatabase& defs)
    : things_(things), map_(map), combat_(combat), health_(health), fire_(fire), defs_(defs) {
    readNumbers(defs);
}

void FrostNovaSystem::readNumbers(const TunedDefs& defs) {
    numbers_.clear();
    for (const DefId id : defs.idsOfKind("Abilities")) {
        const Def& def = defs.get(id);
        if (!def.has("spell.nova")) {
            continue;
        }
        NovaNumbers n;
        const auto num = [&](const char* key, float value) { return std::max(0.0f, static_cast<float>(def.number(key, static_cast<double>(value)))); };
        n.radius = std::clamp(num("spell.radius.1", n.radius), 1.0f, 30.0f);
        n.speed = std::clamp(num("spell.nova.speed", n.speed), 1.0f, 200.0f);
        n.damage = num("spell.damage.1", n.damage);
        n.penetration = num("spell.penetration", n.penetration);
        n.hold.most = num("spell.nova.hold", n.hold.most);
        n.hold.read(def, "spell.nova.");
        n.breaks = std::max(0.1f, num("spell.nova.breaks", n.breaks));
        n.high = num("spell.nova.high", n.high);
        n.melt = std::max(1.0f, num("spell.nova.melt", n.melt));
        n.damageType = defs.idOf("DamageTypes", def.text("spell.damageDef", "Frostbite"));
        numbers_.emplace_back(def.defName(), n);
    }
}

const NovaNumbers* FrostNovaSystem::numbers(const std::string& ability) const {
    for (const auto& [name, n] : numbers_) {
        if (name == ability) {
            return &n;
        }
    }
    return nullptr;
}

const FrozenFeet* FrostNovaSystem::find(Entity thing) const {
    const auto at = std::lower_bound(feet_.begin(), feet_.end(), thing, [](const FrozenFeet& f, Entity e) { return f.thing < e; });
    return at != feet_.end() && at->thing == thing ? &*at : nullptr;
}

float FrostNovaSystem::hitPoints(Entity pawn) const {
    float sum = 0.0f;
    const size_t parts = health_.bodyParts(things_.registry().get<Thing>(pawn).def).size();
    for (size_t i = 0; i < parts; ++i) {
        sum += health_.partHitPoints(pawn, static_cast<int>(i));
    }
    return sum;
}

float FrostNovaSystem::holdFor(Entity thing, const NovaNumbers& n) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(thing) || !things_.spawned(thing) || !reg.all_of<Thing, Position, Health>(thing) || reg.get<Thing>(thing).category != ThingCategory::Pawn || reg.get<Health>(thing).dead) {
        return 0.0f;
    }
    // Whoever rides is held by what they sit on; what flies, hangs or lies thrown has no feet on the ground.
    if (reg.any_of<Rider, Thrown, Held>(thing) || reg.get<Position>(thing).level == Map::kSkyLevel || combat_.liftOf(thing) > n.high) {
        return 0.0f;
    }
    const float kg = bodyMassKg(defs_.get(reg.get<Thing>(thing).def));
    return n.hold.holds(kg) ? n.hold.seconds(kg) : 0.0f;
}

void FrostNovaSystem::tell(const char* what, Entity by, const std::string& ability, Entity target, float x, float y, float z, int level, float amount) {
    const DefId def = defs_.idOf("Abilities", ability);
    if (events_ == nullptr || !def.valid()) {
        return;
    }
    Event e;
    e.type = EventType::Spell;
    e.thing = things_.registry().valid(by) ? by : kNoEntity;
    e.target = target;
    e.def = def;
    e.x = x;
    e.y = y;
    e.z = z;
    e.cell = CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
    e.amount = amount;
    e.message = what;
    events_->push_back(std::move(e));
}

uint32_t FrostNovaSystem::burst(Entity caster, const std::string& ability, float x, float y, int level, uint32_t seed) {
    const NovaNumbers* n = numbers(ability);
    if (n == nullptr) {
        return 0;
    }
    NovaRing r;
    r.id = next_++;
    r.caster = caster;
    r.ability = ability;
    r.x = x;
    r.y = y;
    r.level = Map::footLevel(level);
    r.z = map_.heightAt(x, y, r.level);
    r.radius = n->radius;
    r.speed = n->speed;
    r.seed = seed;
    spreadOpen(map_, r.x, r.y, r.level, r.radius, r.half(), r.cells);
    tell("nova", caster, ability, kNoEntity, r.x, r.y, r.z, r.level, r.radius);
    rings_.push_back(std::move(r));
    return rings_.back().id;
}

void FrostNovaSystem::hold(const NovaRing& ring, const NovaNumbers& n, Entity pawn) {
    entt::registry& reg = things_.registry();
    const int steps = static_cast<int>(std::lround(holdFor(pawn, n) * kNovaSteps));
    if (steps <= 0) {
        return;
    }
    auto at = std::lower_bound(feet_.begin(), feet_.end(), pawn, [](const FrozenFeet& f, Entity e) { return f.thing < e; });
    if (at == feet_.end() || at->thing != pawn) {
        if (feet_.size() >= kNovaMost) {
            return;
        }
        FrozenFeet fresh;
        fresh.id = next_++;
        fresh.thing = pawn;
        fresh.seed = ring.seed ^ (static_cast<uint32_t>(entt::to_integral(pawn)) * 2654435761u);
        const Position& pos = reg.get<Position>(pawn);
        fresh.x = pos.x;
        fresh.y = pos.y;
        fresh.level = Map::footLevel(pos.level);
        fresh.z = map_.heightAt(pos.x, pos.y, fresh.level);
        const float dx = pos.x - ring.x, dy = pos.y - ring.y;
        const float d = std::hypot(dx, dy);
        if (d > 0.01f) {
            fresh.wayX = dx / d;
            fresh.wayY = dy / d;
        }
        at = feet_.insert(at, std::move(fresh));
    }
    at->caster = ring.caster;
    at->ability = ring.ability;
    at->stepsLeft = std::max(at->stepsLeft, steps);
    at->stepsMost = std::max(at->stepsMost, at->stepsLeft);
    at->health = hitPoints(pawn);
    at->harm = 0.0f;
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
    reg.emplace_or_replace<FeetHeld>(pawn, FeetHeld{at->stepsLeft});
    tell("feet", ring.caster, ring.ability, pawn, at->x, at->y, at->z, at->level, static_cast<float>(at->stepsLeft) / kNovaSteps);
}

void FrostNovaSystem::run(NovaRing& r, const NovaNumbers& n, Rng& rng) {
    const entt::registry& reg = things_.registry();
    const float r0 = r.age <= 1 ? 0.0f : std::min(r.radius, r.speed * static_cast<float>(r.age - 1) / kNovaSteps);
    const float r1 = r.at();
    if (r1 <= r0) {
        return;
    }
    const int h = r.half();
    const int wide = 2 * h + 1;
    const int mx = static_cast<int>(std::floor(r.x)), my = static_cast<int>(std::floor(r.y));
    const auto open = [&](int cx, int cy) {
        const int ix = cx - mx + h, iy = cy - my + h;
        return ix >= 0 && iy >= 0 && ix < wide && iy < wide && r.cells[static_cast<size_t>(iy * wide + ix)] != 0;
    };
    for (int dy = -h; dy <= h; ++dy) {
        for (int dx = -h; dx <= h; ++dx) {
            const CellPos c{mx + dx, my + dy, r.level};
            const float d = std::hypot(static_cast<float>(c.x) + 0.5f - r.x, static_cast<float>(c.y) + 0.5f - r.y);
            if (d >= r0 && d < r1 && open(c.x, c.y) && fire_.burning(c)) {
                fire_.extinguish(c, kNovaDouse, "frozen");
            }
        }
    }
    std::vector<Entity> met;
    for (const auto [pawn, thing, pos, health] : reg.view<const Thing, const Position, const Health>().each()) {
        if (pawn == r.caster || thing.category != ThingCategory::Pawn || health.dead || !things_.spawned(pawn) || Map::footLevel(pos.level) != r.level) {
            continue;
        }
        const float d = std::max(0.0f, std::hypot(pos.x - r.x, pos.y - r.y) - combat_.motion().bodyRadius(pawn));
        if (d < r1 && open(static_cast<int>(std::floor(pos.x)), static_cast<int>(std::floor(pos.y))) && !std::binary_search(r.done.begin(), r.done.end(), pawn)) {
            met.push_back(pawn);
        }
    }
    std::sort(met.begin(), met.end());
    for (const Entity pawn : met) {
        r.done.insert(std::lower_bound(r.done.begin(), r.done.end(), pawn), pawn);
        if (!reg.valid(pawn) || !things_.spawned(pawn) || (spares_ != nullptr && (*spares_)(r.caster, pawn)) || combat_.liftOf(pawn) > n.high) {
            continue;
        }
        const Position pos = reg.get<Position>(pawn);
        float t = 1.0f;
        if (domes_ && domes_(r.x, r.y, r.z + 0.3f, pos.x, pos.y, map_.heightAt(pos.x, pos.y, r.level) + 0.3f, r.caster, t)) {
            continue;
        }
        fire_.putOutPawn(pawn);
        const bool guarded = combat_.guards(pawn, r.x, r.y);  // the cold stops at a guard held up against it (Martial.h)
        if (n.damage > 0.0f && n.damageType.valid()) {
            if (r.caster != kNoEntity && reg.valid(r.caster)) {
                combat_.noteHurt(pawn, r.caster);
            }
            combat_.strikePawn(pawn, n.damageType, n.damage, n.penetration, rng, HitFrom{true, r.x, r.y, true});
        }
        if (!guarded) {
            hold(r, n, pawn);
        }
    }
}

void FrostNovaSystem::letGo(const FrozenFeet& f, const char* what) {
    entt::registry& reg = things_.registry();
    if (reg.valid(f.thing)) {
        reg.remove<FeetHeld>(f.thing);
    }
    tell(what, f.caster, f.ability, f.thing, f.x, f.y, f.z, f.level, f.harm);
}

void FrostNovaSystem::step(Rng& rng) {
    if ((rings_.empty() && feet_.empty()) || things_.stopped()) {
        return;
    }
    entt::registry& reg = things_.registry();
    for (size_t i = 0; i < feet_.size();) {
        FrozenFeet& f = feet_[i];
        const NovaNumbers* n = numbers(f.ability);
        const bool here = n != nullptr && reg.valid(f.thing) && things_.spawned(f.thing) && reg.all_of<Position, Health>(f.thing);
        bool broke = !here;
        if (here) {
            const float now = hitPoints(f.thing);
            f.harm += std::max(0.0f, f.health - now);
            f.health = now;
            Position& at = reg.get<Position>(f.thing);
            const float off = std::hypot(at.x - f.x, at.y - f.y);
            broke = f.harm >= n->breaks || reg.get<Health>(f.thing).dead || reg.any_of<KnockedDown, Thrown, Held, Rider>(f.thing) || off > kNovaTorn ||
                    Map::footLevel(at.level) != f.level || combat_.liftOf(f.thing) > n->high;
            if (!broke && off > 0.0f) {
                // A shove or a step in a swing doesn't take the feet along.
                at.x = f.x;
                at.y = f.y;
            }
            const CellPos cell{static_cast<int>(std::floor(f.x)), static_cast<int>(std::floor(f.y)), f.level};
            if (fire_.burning(cell)) {
                f.melted += n->melt - 1.0f;
                const int whole = static_cast<int>(f.melted);
                f.stepsLeft -= whole;
                f.melted -= static_cast<float>(whole);
            }
        }
        ++f.age;
        if (broke || --f.stepsLeft <= 0) {
            const FrozenFeet was = f;
            feet_.erase(feet_.begin() + static_cast<std::ptrdiff_t>(i));
            letGo(was, broke ? "feetbreak" : "feetthaw");
            continue;
        }
        if (Mover* mover = reg.try_get<Mover>(f.thing)) {
            mover->vx = 0.0f;
            mover->vy = 0.0f;
        }
        reg.emplace_or_replace<FeetHeld>(f.thing, FeetHeld{f.stepsLeft});
        ++i;
    }
    for (size_t i = 0; i < rings_.size();) {
        NovaRing& r = rings_[i];
        const NovaNumbers* n = numbers(r.ability);
        ++r.age;
        if (n != nullptr) {
            run(r, *n, rng);
        }
        if (n == nullptr || static_cast<float>(r.age - kNovaKeeps) * r.speed / kNovaSteps > r.radius) {
            rings_.erase(rings_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        ++i;
    }
}

void FrostNovaSystem::forget(Entity thing) {
    feet_.erase(std::remove_if(feet_.begin(), feet_.end(), [&](const FrozenFeet& f) { return f.thing == thing; }), feet_.end());
    for (FrozenFeet& f : feet_) {
        if (f.caster == thing) {
            f.caster = kNoEntity;
        }
    }
    for (NovaRing& r : rings_) {
        if (r.caster == thing) {
            r.caster = kNoEntity;
        }
        r.done.erase(std::remove(r.done.begin(), r.done.end(), thing), r.done.end());
    }
}

void FrostNovaSystem::restore(const Saved& saved) {
    rings_.clear();
    feet_.clear();
    entt::registry& reg = things_.registry();
    reg.clear<FeetHeld>();
    for (const NovaRing& r : saved.rings) {
        if (numbers(r.ability) != nullptr) {
            rings_.push_back(r);
            std::sort(rings_.back().done.begin(), rings_.back().done.end());
        }
    }
    for (const FrozenFeet& f : saved.feet) {
        if (reg.valid(f.thing) && reg.all_of<Thing>(f.thing) && numbers(f.ability) != nullptr) {
            feet_.push_back(f);
            reg.emplace_or_replace<FeetHeld>(f.thing, FeetHeld{f.stepsLeft});
        }
    }
    std::sort(rings_.begin(), rings_.end(), [](const NovaRing& a, const NovaRing& b) { return a.id < b.id; });
    std::sort(feet_.begin(), feet_.end(), [](const FrozenFeet& a, const FrozenFeet& b) { return a.thing < b.thing; });
    next_ = std::max(1u, saved.next);
}

void FrostNovaSystem::hashState(StateHasher& h) const {
    if (rings_.empty() && feet_.empty()) {
        return;
    }
    h.add(next_);
    for (const NovaRing& r : rings_) {
        h.add(r.id);
        h.add(static_cast<uint64_t>(entt::to_integral(r.caster)));
        h.add(r.level);
        h.add(r.age);
        h.add(r.seed);
        for (const Entity e : r.done) {
            h.add(static_cast<uint64_t>(entt::to_integral(e)));
        }
        for (const float v : {r.x, r.y, r.z, r.radius, r.speed}) {
            h.add(v);
        }
    }
    for (const FrozenFeet& f : feet_) {
        h.add(f.id);
        h.add(static_cast<uint64_t>(entt::to_integral(f.thing)));
        h.add(static_cast<uint64_t>(entt::to_integral(f.caster)));
        h.add(f.level);
        h.add(f.stepsLeft);
        h.add(f.stepsMost);
        h.add(f.age);
        h.add(f.seed);
        for (const float v : {f.x, f.y, f.z, f.health, f.harm, f.melted}) {
            h.add(v);
        }
    }
}

}  // namespace colony
