#include "ColonySim/Roots.h"

#include "ColonySim/BodyMass.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <utility>

// Entangling roots, what they do: docs/design/abilities.md "Entangling roots". What they look like: RootShape.h.

namespace colony {

namespace {

constexpr float kRootsSteps = 30.0f;
constexpr float kRootsKg = 75.0f;
constexpr float kRootsTear = 0.9f;     // metres somebody is thrown or dragged off the spot before the last of them gives
constexpr size_t kRootsMost = 64;      // bodies bound at once

// Where a stretch goes into a round pillar standing at (x, y) from z0 to z1; false when it doesn't, or began in it.
bool rootsEnters(const Rooted& r, float x0, float y0, float z0, float x1, float y1, float z1) {
    const float dx = x1 - x0, dy = y1 - y0;
    const float ox = x0 - r.x, oy = y0 - r.y;
    const float a = dx * dx + dy * dy;
    const float b = ox * dx + oy * dy;
    const float c = ox * ox + oy * oy - r.wide * r.wide;
    if (c <= 0.0f && z0 >= r.z && z0 <= r.z + r.tall) {
        return false;  // it was in them already: counted a step ago, or fired from in there
    }
    if (a < 1.0e-8f || (c > 0.0f && b >= 0.0f)) {
        return false;  // it stands still, or flies away from them
    }
    const float d = b * b - a * c;
    if (d <= 0.0f) {
        return false;
    }
    const float t = std::max(0.0f, (-b - std::sqrt(d)) / a);
    const float z = z0 + (z1 - z0) * t;
    return t <= 1.0f && (c > 0.0f || t <= 0.0f) && z >= r.z && z <= r.z + r.tall;
}

}  // namespace

RootNumbers RootSystem::read(const Def& def) {
    RootNumbers n;
    const auto num = [&](const char* key, float& value) {
        value = std::max(0.0f, static_cast<float>(def.number((std::string("spell.roots.") + key).c_str(), static_cast<double>(value))));
    };
    n.by.most = std::max(0.1f, static_cast<float>(def.number("spell.life", 5.0)));
    n.by.read(def, "spell.roots.");
    num("hold", n.hold);
    num("shot", n.shot);
    num("blast", n.blast);
    num("burn", n.burn);
    num("high", n.high);
    n.hold = std::max(1.0f, n.hold);
    return n;
}

RootSystem::RootSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, Fire& fire, const DefDatabase& defs)
    : things_(things), map_(map), combat_(combat), health_(health), fire_(fire), defs_(defs) {
    readNumbers(defs);
}

void RootSystem::readNumbers(const TunedDefs& defs) {
    numbers_.clear();
    for (const DefId id : defs.idsOfKind("Abilities")) {
        const Def& def = defs.get(id);
        if (def.has("spell.roots")) {
            numbers_.emplace_back(def.defName(), read(def));
        }
    }
}

const RootNumbers* RootSystem::numbers(const std::string& ability) const {
    for (const auto& [name, n] : numbers_) {
        if (name == ability) {
            return &n;
        }
    }
    return nullptr;
}

const Rooted* RootSystem::find(Entity thing) const {
    const auto at = std::lower_bound(rooted_.begin(), rooted_.end(), thing, [](const Rooted& r, Entity e) { return r.thing < e; });
    return at != rooted_.end() && at->thing == thing ? &*at : nullptr;
}

namespace {

float rootsHealthOf(const HealthSystem& health, const Things& things, Entity thing) {
    float sum = 0.0f;
    const size_t parts = health.bodyParts(things.registry().get<Thing>(thing).def).size();
    for (size_t i = 0; i < parts; ++i) {
        sum += health.partHitPoints(thing, static_cast<int>(i));
    }
    return sum;
}

}  // namespace

bool RootSystem::canBind(Entity thing, const std::string& ability, std::string& why) const {
    const entt::registry& reg = things_.registry();
    const RootNumbers* n = numbers(ability);
    if (n == nullptr || !reg.valid(thing) || !things_.spawned(thing) || !reg.all_of<Thing, Position, Health>(thing) || reg.get<Thing>(thing).category != ThingCategory::Pawn ||
        reg.get<Health>(thing).dead) {
        why = "nobody there to bind";
        return false;
    }
    if (const Rider* rider = reg.try_get<Rider>(thing); rider != nullptr && rider->mount == kNoEntity) {
        why = "roots can't get into a machine";
        return false;
    }
    const Position& at = reg.get<Position>(thing);
    if (at.level == Map::kSkyLevel || combat_.liftOf(thing) > n->high) {
        why = "too high over the ground for roots";
        return false;
    }
    if (!n->by.holds(bodyMassKg(defs_.get(reg.get<Thing>(thing).def)))) {
        why = "too heavy for roots to hold";
        return false;
    }
    return true;
}

bool RootSystem::bind(Entity thing, Entity caster, const std::string& ability, uint32_t seed) {
    entt::registry& reg = things_.registry();
    std::string why;
    // Whoever rides is held by what they sit on.
    if (const Rider* rider = reg.valid(thing) ? reg.try_get<Rider>(thing) : nullptr; rider != nullptr && rider->mount != kNoEntity) {
        thing = rider->mount;
    }
    if (!canBind(thing, ability, why)) {
        return false;
    }
    const RootNumbers& n = *numbers(ability);
    const Position& at = reg.get<Position>(thing);
    auto place = std::lower_bound(rooted_.begin(), rooted_.end(), thing, [](const Rooted& r, Entity e) { return r.thing < e; });
    const bool again = place != rooted_.end() && place->thing == thing;
    if (!again) {
        if (rooted_.size() >= kRootsMost) {
            return false;
        }
        Rooted fresh;
        fresh.id = next_++;
        fresh.thing = thing;
        fresh.seed = seed;
        fresh.x = at.x;
        fresh.y = at.y;
        fresh.level = Map::footLevel(at.level);
        fresh.z = map_.heightAt(at.x, at.y, fresh.level);
        const float scale = combat_.hitboxScale(thing);
        fresh.wide = std::max(0.42f * scale, combat_.motion().bodyRadius(thing)) + 0.15f;
        fresh.tall = 1.85f * scale + combat_.liftOf(thing);
        place = rooted_.insert(place, fresh);
    }
    Rooted& r = *place;
    r.caster = caster;
    r.ability = ability;
    r.holdMost = r.hold = n.hold * std::clamp(std::sqrt(bodyMassKg(defs_.get(reg.get<Thing>(thing).def)) / kRootsKg), 0.4f, 5.0f);
    r.stepsLeft = std::max(1, static_cast<int>(std::lround(n.by.seconds(bodyMassKg(defs_.get(reg.get<Thing>(thing).def))) * kRootsSteps)));
    r.health = rootsHealthOf(health_, things_, thing);
    if (stun_) {
        stun_(thing, r.stepsLeft);
    }
    // Neither strength nor talent shortens this one: only what tears the roots does.
    Stunned& s = reg.get_or_emplace<Stunned>(thing);
    s.stepsLeft = std::max(s.stepsLeft, r.stepsLeft);
    tell(r, again ? "tighten" : "roots", r.wide);
    return true;
}

void RootSystem::graze(float x0, float y0, float z0, float x1, float y1, float z1, float damage) {
    for (Rooted& r : rooted_) {
        const RootNumbers* n = numbers(r.ability);
        if (n != nullptr && damage > 0.0f && rootsEnters(r, x0, y0, z0, x1, y1, z1)) {
            r.hold -= damage * n->shot;
        }
    }
}

void RootSystem::blast(const Explosion& ex) {
    for (Rooted& r : rooted_) {
        const RootNumbers* n = numbers(r.ability);
        if (n == nullptr || ex.radius <= 0.0f || ex.damage <= 0.0f) {
            continue;
        }
        const float dz = std::max(0.0f, std::max(r.z - ex.z, ex.z - r.z - r.tall));
        const float d = std::max(0.0f, std::hypot(std::hypot(r.x - ex.x, r.y - ex.y), dz) - r.wide);
        if (d < ex.radius) {
            r.hold -= ex.damage * n->blast * (1.0f - 0.6f * d / ex.radius);
        }
    }
}

void RootSystem::tell(const Rooted& r, const char* what, float amount) {
    if (events_ == nullptr) {
        return;
    }
    const entt::registry& reg = things_.registry();
    Event e;
    e.type = EventType::Spell;
    e.thing = reg.valid(r.caster) ? r.caster : kNoEntity;
    e.target = r.thing;
    if (reg.valid(r.thing) && reg.all_of<Thing>(r.thing)) {
        e.def = reg.get<Thing>(r.thing).def;
    }
    e.x = r.x;
    e.y = r.y;
    e.z = r.z;
    e.cell = CellPos{static_cast<int>(std::floor(r.x)), static_cast<int>(std::floor(r.y)), r.level};
    e.amount = amount;
    e.message = what;
    events_->push_back(std::move(e));
}

void RootSystem::letGo(const Rooted& r, const char* what) {
    entt::registry& reg = things_.registry();
    if (reg.valid(r.thing)) {
        // Their own stun goes with them; a longer one from elsewhere stays.
        if (Stunned* s = reg.try_get<Stunned>(r.thing); s != nullptr && s->stepsLeft <= r.stepsLeft + 2) {
            s->stepsLeft = 1;
        }
    }
    tell(r, what, r.holdMost);
}

void RootSystem::step() {
    entt::registry& reg = things_.registry();
    for (size_t i = 0; i < rooted_.size();) {
        Rooted& r = rooted_[i];
        const RootNumbers* n = numbers(r.ability);
        const bool here = n != nullptr && reg.valid(r.thing) && things_.spawned(r.thing) && reg.all_of<Position, Health>(r.thing);
        bool torn = !here;
        if (here) {
            const float now = rootsHealthOf(health_, things_, r.thing);
            // The blow that hurts them went through the roots.
            r.hold -= std::max(0.0f, r.health - now);
            r.health = now;
            const CellPos cell{static_cast<int>(std::floor(r.x)), static_cast<int>(std::floor(r.y)), r.level};
            if (fire_.burning(cell)) {
                r.hold -= n->burn / kRootsSteps * std::clamp(fire_.sizeAt(cell), 0.3f, 1.5f);
            }
            const Position& at = reg.get<Position>(r.thing);
            torn = r.hold <= 0.0f || at.level == Map::kSkyLevel || std::hypot(at.x - r.x, at.y - r.y) > std::max(kRootsTear, r.wide) ||
                   std::fabs(map_.heightAt(at.x, at.y, Map::footLevel(at.level)) - r.z) > 1.5f;
        }
        const bool dead = here && reg.get<Health>(r.thing).dead;
        ++r.age;
        if (torn || dead || --r.stepsLeft <= 0) {
            const Rooted was = r;
            rooted_.erase(rooted_.begin() + static_cast<std::ptrdiff_t>(i));
            letGo(was, torn ? "snap" : "wither");
            continue;
        }
        if (Stunned* s = reg.try_get<Stunned>(r.thing)) {
            s->stepsLeft = std::max(s->stepsLeft, r.stepsLeft);
        } else {
            reg.emplace<Stunned>(r.thing, Stunned{r.stepsLeft});
        }
        ++i;
    }
}

void RootSystem::forget(Entity thing) {
    rooted_.erase(std::remove_if(rooted_.begin(), rooted_.end(), [&](const Rooted& r) { return r.thing == thing; }), rooted_.end());
    for (Rooted& r : rooted_) {
        if (r.caster == thing) {
            r.caster = kNoEntity;
        }
    }
}

void RootSystem::restore(const Saved& saved) {
    rooted_.clear();
    const entt::registry& reg = things_.registry();
    for (const Rooted& r : saved.rooted) {
        if (reg.valid(r.thing) && reg.all_of<Thing>(r.thing) && numbers(r.ability) != nullptr) {
            rooted_.push_back(r);
        }
    }
    std::sort(rooted_.begin(), rooted_.end(), [](const Rooted& a, const Rooted& b) { return a.thing < b.thing; });
    next_ = std::max(1u, saved.next);
}

void RootSystem::hashState(StateHasher& h) const {
    if (rooted_.empty()) {
        return;
    }
    h.add(next_);
    for (const Rooted& r : rooted_) {
        h.add(r.id);
        h.add(static_cast<uint64_t>(entt::to_integral(r.thing)));
        h.add(static_cast<uint64_t>(entt::to_integral(r.caster)));
        h.add(r.stepsLeft);
        h.add(r.age);
        h.add(r.level);
        h.add(r.seed);
        for (const float v : {r.hold, r.holdMost, r.x, r.y, r.z, r.health, r.wide, r.tall}) {
            h.add(v);
        }
    }
}

}  // namespace colony
