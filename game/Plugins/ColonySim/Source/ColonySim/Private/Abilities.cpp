#include "ColonySim/Abilities.h"

#include "ColonySim/BodyMass.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>

// Abilities and telekinesis: docs/design/abilities.md.

namespace colony {

namespace {

constexpr float kMindSteps = 30.0f;     // steps in a real second at 1x
constexpr float kMindDt = 1.0f / kMindSteps;
constexpr float kMindChest = 1.25f;     // metres: where a person's reach is measured from
constexpr float kMindEyes = 1.6f;
constexpr float kMindRate = 7.0f;       // how briskly it follows the aim (radians a second of a spring)...
constexpr float kMindDamp = 0.8f;       // ...that just doesn't swing past
constexpr float kMindLed = 7.0f;        // dragged: how briskly it takes up the hand's speed
constexpr float kMindClose = 1.1f;      // ...and how near its rim may come to whoever holds it, metres
constexpr float kMindCeiling = 2.9f;
constexpr int kMindPathSteps = 400;
constexpr float kMindLower = 1.5f;      // metres a second it is set down at
constexpr int kMindLowerMost = 300;

float mindLen(float x, float y, float z) { return std::sqrt(x * x + y * y + z * z); }

}  // namespace

AbilitySystem::AbilitySystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, ThrowSystem& thrown, FlungSystem& flung,
                             const DefDatabase& defs, const GameTime& time)
    : things_(things), map_(map), combat_(combat), health_(health), thrown_(thrown), flung_(flung), defs_(defs), time_(time) {
    readNumbers(defs);
}

void AbilitySystem::readNumbers(const TunedDefs& defs) {
    rules_ = AbilityRules{};
    abilities_.clear();
    if (const Def* r = defs.find("Rules", "AbilityRules")) {
        rules_.manaMost = std::max(1.0f, static_cast<float>(r->number("manaMost", 100.0)));
        rules_.manaPerSecond = std::max(0.0f, static_cast<float>(r->number("manaPerSecond", 1.0)));
        const auto rule = [&](const char* key, float& value) { value = std::max(0.0f, static_cast<float>(r->number(key, static_cast<double>(value)))); };
        rule("dearFrom", rules_.dearFrom);
        rule("waitCheap", rules_.waitCheap);
        rule("waitDear", rules_.waitDear);
    }
    if (const Def* r = defs.find("Rules", "MartialRules")) {
        const auto rule = [&](const char* key, float& value) {
            value = std::max(0.0f, static_cast<float>(r->number((std::string(key) + ".value").c_str(), static_cast<double>(value))));
        };
        rule("focusMost", rules_.focusMost);
        rule("focusPerSecond", rules_.focusPerSecond);
        rule("focusPerBlow", rules_.focusPerBlow);
        rules_.focusMost = std::max(1.0f, rules_.focusMost);
    }
    for (const DefId id : defs.idsOfKind("Abilities")) {
        const Def& def = defs.get(id);
        AbilityDef a;
        a.def = id;
        a.defName = def.defName();
        a.label = def.text("label", a.defName);
        a.description = def.text("description");
        a.slot = static_cast<int>(def.number("slot", 0.0));
        const std::string kind = def.text("kind");
        a.kind = kind == "Fireball"    ? AbilityKind::Fireball
                 : kind == "Thunderbolt" ? AbilityKind::Thunderbolt
                 : kind == "ColdCone"  ? AbilityKind::ColdCone
                 : kind == "Knell"     ? AbilityKind::Knell
                 : kind == "Frostbolt" ? AbilityKind::Frostbolt
                 : kind == "DarkZone"  ? AbilityKind::DarkZone
                 : kind == "Blink"     ? AbilityKind::Blink
                 : kind == "Twister"   ? AbilityKind::Twister
                 : kind == "Singularity" ? AbilityKind::Singularity
                 : kind == "TimeStop"  ? AbilityKind::TimeStop
                 : kind == "Shockwave" ? AbilityKind::Shockwave
                 : kind == "BlastWave" ? AbilityKind::BlastWave
                 : kind == "DragonBreath" ? AbilityKind::DragonBreath
                 : kind == "Meteor"     ? AbilityKind::Meteor
                 : kind == "Blizzard"  ? AbilityKind::Blizzard
                 : kind == "Shadowbolt" ? AbilityKind::Shadowbolt
                 : kind == "FrostNova" ? AbilityKind::FrostNova
                 : kind == "Wave"      ? AbilityKind::Wave
                 : kind == "Dash"      ? AbilityKind::Dash
                 : kind == "Leap"      ? AbilityKind::Leap
                 : kind == "Whirlwind" ? AbilityKind::Whirlwind
                 : kind == "SteelWind" ? AbilityKind::SteelWind
                 : kind == "Flurry"    ? AbilityKind::Flurry
                 : kind == "Guard"     ? AbilityKind::Guard
                 : kind == "ChainLightning" ? AbilityKind::ChainLightning
                 : kind == "Roots"     ? AbilityKind::Roots
                 : kind == "Levitation" ? AbilityKind::Levitation
                 : kind == "PsychicScream" ? AbilityKind::PsychicScream
                 : kind == "DimensionalDoor" ? AbilityKind::DimensionalDoor
                                       : AbilityKind::Telekinesis;
        const auto num = [&](const char* key, float& value) { value = std::max(0.0f, static_cast<float>(def.number(key, static_cast<double>(value)))); };
        if (abilityMartial(a.kind)) {
            a.mana = 0.0f;
        }
        num("mana", a.mana);
        num("focus", a.focus);
        a.charges = std::clamp(static_cast<int>(std::lround(def.number("charges", 1.0))), 1, 9);
        a.cooldown = std::max(a.mana, a.focus) >= rules_.dearFrom ? rules_.waitDear : rules_.waitCheap;  // the one rule for all...
        num("cooldown", a.cooldown);                                                  // ...but where sneed gave a number
        num("range", a.range);
        num("maxKg", a.maxKg);
        num("lightKg", a.lightKg);
        num("holdLight", a.holdLight);
        num("holdHeavy", a.holdHeavy);
        num("throwSpeed", a.throwSpeed);
        num("topSpeed", a.topSpeed);
        num("nearest", a.nearest);
        num("farthest", a.farthest);
        num("force", a.force);
        num("carrySpeed", a.carrySpeed);
        num("dragKgSpeed", a.dragKgSpeed);
        num("dragTop", a.dragTop);
        num("breakBlow", a.breakBlow);
        a.strainLight = std::max(1, static_cast<int>(def.number("strainLight", a.strainLight)));
        a.strainHeavy = std::max(1, static_cast<int>(def.number("strainHeavy", a.strainHeavy)));
        a.windUp = std::max(0, static_cast<int>(def.number("windUp", a.windUp)));
        a.lightKg = std::max(1.0f, a.lightKg);
        a.maxKg = std::max(a.lightKg + 1.0f, a.maxKg);
        a.farthest = std::max(a.nearest + 0.5f, a.farthest);
        abilities_.push_back(std::move(a));
    }
}

const AbilityDef* AbilitySystem::find(DefId def) const {
    for (const AbilityDef& a : abilities_) {
        if (a.def == def) {
            return &a;
        }
    }
    return nullptr;
}

const AbilityDef* AbilitySystem::find(const std::string& defName) const {
    for (const AbilityDef& a : abilities_) {
        if (a.defName == defName) {
            return &a;
        }
    }
    return nullptr;
}

const AbilityState* AbilitySystem::state(Entity pawn) const {
    const auto found = states_.find(pawn);
    return found != states_.end() ? &found->second : nullptr;
}

bool AbilitySystem::knows(Entity pawn, const std::string& ability) const {
    const AbilityState* s = state(pawn);
    return s != nullptr && s->known.count(ability) > 0;
}

bool AbilitySystem::grant(Entity pawn, const std::string& ability, std::string& why) {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Colonist, Health>(pawn) || reg.get<Health>(pawn).dead) {
        why = "only a living colonist can learn an ability";
        return false;
    }
    if (find(ability) == nullptr) {
        why = "there is no ability called " + ability;
        return false;
    }
    teach(pawn, ability);
    return true;
}

void AbilitySystem::teach(Entity pawn, const std::string& ability) {
    const auto fresh = states_.try_emplace(pawn);
    if (fresh.second) {
        fresh.first->second.mana = rules_.manaMost;
        fresh.first->second.focus = rules_.focusMost;
    }
    fresh.first->second.known.try_emplace(ability, 0);
}

void AbilitySystem::take(Entity pawn, const std::string& ability) {
    const MindGrip* g = gripOf(pawn);
    if (g != nullptr && g->ability == ability) {
        letGo(pawn, "drop");
    }
    const auto found = states_.find(pawn);
    if (found != states_.end()) {
        found->second.known.erase(ability);
        found->second.cooldownFrom.erase(ability);
        found->second.used.erase(ability);
        if (found->second.known.empty() && found->second.granted.empty()) {
            states_.erase(found);
        }
    }
}

const MindGrip* AbilitySystem::gripOf(Entity caster) const {
    for (const MindGrip& g : grips_) {
        if (g.caster == caster) {
            return &g;
        }
    }
    return nullptr;
}

const MindGrip* AbilitySystem::holding(Entity what) const {
    for (const MindGrip& g : grips_) {
        if (g.what == what) {
            return &g;
        }
    }
    return nullptr;
}

float AbilitySystem::massOf(Entity what) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(what) || !reg.all_of<Thing>(what)) {
        return 0.0f;
    }
    const Thing& thing = reg.get<Thing>(what);
    return thing.category == ThingCategory::Pawn ? bodyMassKg(defs_.get(thing.def)) : flung_.massKg(what);
}

bool AbilitySystem::middleOf(Entity what, float& x, float& y, float& z) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(what) || !reg.all_of<Thing>(what)) {
        return false;
    }
    if (const FlungBody* b = flung_.find(what)) {
        x = b->x;
        y = b->y;
        z = b->z;
        return true;
    }
    const Position* at = reg.try_get<Position>(what);
    if (at == nullptr) {
        return false;
    }
    x = at->x;
    y = at->y;
    z = map_.heightAt(at->x, at->y, Map::footLevel(at->level));
    if (reg.get<Thing>(what).category == ThingCategory::Pawn) {
        const Posture* posture = reg.try_get<Posture>(what);
        const bool lies = (posture != nullptr && posture->stance == Stance::Prone) || health_.incapacitated(what) || reg.all_of<KnockedDown>(what);
        const float size = std::cbrt(massOf(what) / 70.0f);
        if (const Held* held = reg.try_get<Held>(what)) {
            z += held->z;
        } else if (const Thrown* t = reg.try_get<Thrown>(what)) {
            z = t->z;
        } else {
            z += (lies ? 0.25f : 0.95f) * size;
        }
    } else {
        float hx = 0.0f, hy = 0.0f, hz = 0.0f;
        flung_.halfSize(what, hx, hy, hz);
        z += hz;
    }
    return true;
}

float AbilitySystem::holdSeconds(const AbilityDef& a, float kg) const {
    const float t = std::clamp((kg - a.lightKg) / (a.maxKg - a.lightKg), 0.0f, 1.0f);
    return a.holdLight + (a.holdHeavy - a.holdLight) * t;
}

float AbilitySystem::throwSpeedOf(const AbilityDef& a, float kg) const {
    // The same push for everything: 1/2 m v^2 is the same, so light flies fast and heavy is heaved.
    return std::min(a.topSpeed, a.throwSpeed * std::sqrt(a.lightKg / std::max(0.05f, kg)));
}

float AbilitySystem::dragSpeedOf(const AbilityDef& a, float kg) const { return std::min(a.dragTop, a.dragKgSpeed / std::max(1.0f, kg)); }

float AbilitySystem::hitPoints(Entity pawn) const {
    const size_t parts = health_.bodyParts(things_.registry().get<Thing>(pawn).def).size();
    float sum = 0.0f;
    for (size_t i = 0; i < parts; ++i) {
        sum += health_.partHitPoints(pawn, static_cast<int>(i));
    }
    return sum;
}

void AbilitySystem::tell(const MindGrip& g, const char* what, float amount) {
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = EventType::Mind;
    e.thing = g.caster;
    e.target = g.what;
    e.def = things_.registry().valid(g.what) && things_.registry().all_of<Thing>(g.what) ? things_.registry().get<Thing>(g.what).def : DefId{};
    e.x = g.x;
    e.y = g.y;
    e.z = g.z;
    e.cell = CellPos{static_cast<int>(std::floor(g.x)), static_cast<int>(std::floor(g.y)), 0};
    e.count = static_cast<int>(std::lround(g.kg));
    e.amount = amount;
    e.message = what;
    events_->push_back(std::move(e));
}

// ---- Telekinesis ----------------------------------------------------------------------------------------------------

bool AbilitySystem::canGrab(Entity caster, const AbilityDef& a, Entity what, float& kg, std::string& why) const {
    const entt::registry& reg = things_.registry();
    kg = massOf(what);
    if (!reg.valid(caster) || !reg.all_of<Position, Thing>(caster) || !things_.spawned(caster)) {
        why = "not here";
        return false;
    }
    if (what == caster) {
        why = "not yourself";
        return false;
    }
    if (!reg.valid(what) || !reg.all_of<Thing, Position>(what)) {
        why = "nothing there";
        return false;
    }
    if (holding(what) != nullptr) {
        why = "already held";
        return false;
    }
    const Position& a0 = reg.get<Position>(caster);
    const Position& b0 = reg.get<Position>(what);
    const bool person = reg.get<Thing>(what).category == ThingCategory::Pawn;
    if (person) {
        if (reg.any_of<Rider, Mount>(what)) {
            why = "mounted";
            return false;
        }
        if (reg.any_of<Held, Thrown>(what) || !reg.all_of<Posture>(what) || Map::footLevel(b0.level) != b0.level) {
            why = "out of your grasp";
            return false;
        }
    } else if (!flung_.loose(what, &why)) {
        return false;
    }
    if (kg > a.maxKg) {
        const StackCount* stack = reg.try_get<StackCount>(what);
        if (stack == nullptr || stack->count < 2 || kg / static_cast<float>(stack->count) > a.maxKg) {
            why = "too heavy";
            return false;
        }
        kg = std::floor(a.maxKg / (kg / static_cast<float>(stack->count))) * (kg / static_cast<float>(stack->count));  // as much of the heap as goes
    }
    float x = 0.0f, y = 0.0f, z = 0.0f;
    middleOf(what, x, y, z);
    const float footZ = map_.heightAt(a0.x, a0.y, Map::footLevel(a0.level)) + combat_.liftOf(caster);
    if (mindLen(x - a0.x, y - a0.y, z - footZ - kMindChest) > a.range) {
        why = "out of range";
        return false;
    }
    const TraceHit seen = combat_.trace(a0.x, a0.y, footZ + kMindEyes, x, y, z + 0.15f, a0.level, caster, CellPos{-1, -1, 0}, false);
    if (seen.kind != ProjectileHitKind::None && seen.thing != what && seen.t < 0.93f) {
        why = "not in sight";
        return false;
    }
    return true;
}

bool AbilitySystem::grab(Entity caster, const std::string& ability, Entity what, std::string& why) {
    entt::registry& reg = things_.registry();
    const AbilityDef* a = find(ability);
    if (a == nullptr || a->kind != AbilityKind::Telekinesis || !ready(caster, *a, why)) {
        why = why.empty() ? "they don't know that ability" : why;
        return false;
    }
    MindGrip g;
    g.caster = caster;
    g.what = what;
    g.ability = ability;
    if (!canGrab(caster, *a, what, g.kg, why)) {
        return false;
    }
    const char* off = nullptr;
    if (!concentrates(g, off)) {
        why = "they can't concentrate";
        return false;
    }
    if (const StackCount* stack = reg.try_get<StackCount>(what)) {
        const float one = flung_.massKg(what) / static_cast<float>(std::max(1, stack->count));
        const int take = static_cast<int>(std::floor(a->maxKg / one));
        if (take < stack->count) {
            const Position at = reg.get<Position>(what);
            const Entity part = things_.splitOff(what, take);
            if (part == kNoEntity || !things_.spawnAt(part, cellOf(at))) {
                why = "too heavy";
                return false;
            }
            g.what = part;
        }
    }
    g.person = reg.get<Thing>(what).category == ThingCategory::Pawn;
    middleOf(g.what, g.x, g.y, g.z);
    g.wantX = g.x;
    g.wantY = g.y;
    g.wantZ = g.z + 1.2f;
    const Position& from = reg.get<Position>(caster);
    const float d = std::max(0.1f, mindLen(g.x - from.x, g.y - from.y, 0.0f));
    g.aimX = (g.x - from.x) / d;
    g.aimY = (g.y - from.y) / d;
    g.aimZ = 0.2f;
    g.open = true;
    g.holdMost = std::max(1, static_cast<int>(std::lround(holdSeconds(*a, g.kg) * kMindSteps)));
    g.holdLeft = g.holdMost;
    g.health = hitPoints(caster);
    pay(caster, *a);
    combat_.needHands(caster);  // the weapon goes away for it
    grips_.insert(std::lower_bound(grips_.begin(), grips_.end(), caster, [](const MindGrip& x, Entity e) { return x.caster < e; }), g);
    tell(g, "strain", 0.0f);
    return true;
}

void AbilitySystem::aim(Entity caster, float wx, float wy, float wz, float ax, float ay, float az, bool open, Entity lock) {
    const entt::registry& reg = things_.registry();
    for (MindGrip& g : grips_) {
        if (g.caster != caster || g.phase == GripPhase::Lower || g.phase == GripPhase::Wind || !std::isfinite(wx + wy + wz + ax + ay + az) ||
            !reg.all_of<Position>(caster)) {
            continue;
        }
        const AbilityDef* a = find(g.ability);
        const Position& at = reg.get<Position>(caster);
        const float cz = map_.heightAt(at.x, at.y, Map::footLevel(at.level)) + combat_.liftOf(caster) + kMindChest;
        float dx = wx - at.x;
        float dy = wy - at.y;
        float dz = wz - cz;
        const float d = mindLen(dx, dy, dz);
        if (a != nullptr && d > 1.0e-3f && !g.drag && !g.placed) {
            const float to = std::clamp(d, a->nearest, a->farthest);
            g.wantX = at.x + dx / d * to;
            g.wantY = at.y + dy / d * to;
            g.wantZ = cz + dz / d * to;
        }
        g.aimX = ax;
        g.aimY = ay;
        g.aimZ = az;
        g.open = open;
        g.lock = lock != g.what && lock != caster ? lock : kNoEntity;
    }
}

void AbilitySystem::drag(Entity caster, bool on, float dx, float dy, float dz) {
    for (MindGrip& g : grips_) {
        if (g.caster != caster || g.phase == GripPhase::Lower || g.phase == GripPhase::Wind || !std::isfinite(dx + dy + dz)) {
            continue;
        }
        const float over = std::max(1.0f, mindLen(dx, dy, dz));
        if (g.drag != on) {
            tell(g, on ? "drag" : "place", 0.0f);
        }
        if (!on && g.drag) {
            g.placed = true;
        }
        g.drag = on;
        g.dragX = on ? dx / over : 0.0f;
        g.dragY = on ? dy / over : 0.0f;
        g.dragZ = on ? dz / over : 0.0f;
    }
}

bool AbilitySystem::hurl(Entity caster, std::string& why) {
    for (MindGrip& g : grips_) {
        if (g.caster != caster) {
            continue;
        }
        if (g.phase == GripPhase::Strain) {
            why = "it isn't off the ground yet";
            return false;
        }
        if (g.phase == GripPhase::Hold) {
            g.phase = GripPhase::Wind;
            g.step = 0;
        }
        return true;
    }
    why = "they hold nothing";
    return false;
}

void AbilitySystem::setDown(Entity caster) {
    for (MindGrip& g : grips_) {
        if (g.caster != caster || g.phase == GripPhase::Wind || g.phase == GripPhase::Lower) {
            continue;
        }
        if (g.phase == GripPhase::Strain) {
            letGo(caster, "drop");
            return;
        }
        g.phase = GripPhase::Lower;
        g.drag = false;
        g.step = 0;
        g.wantX = g.x;
        g.wantY = g.y;
        tell(g, "lower", 0.0f);
        return;
    }
}

void AbilitySystem::letGo(Entity caster, const char* why) {
    const MindGrip* found = gripOf(caster);
    if (found == nullptr) {
        return;
    }
    const MindGrip g = *found;
    end(g, g.vx, g.vy, g.vz, why);
}

// The grip is over: what it held goes on at this speed, or falls.
void AbilitySystem::end(MindGrip g, float vx, float vy, float vz, const char* what) {
    entt::registry& reg = things_.registry();
    grips_.erase(std::remove_if(grips_.begin(), grips_.end(), [&](const MindGrip& o) { return o.caster == g.caster; }), grips_.end());
    tell(g, what, mindLen(vx, vy, vz));
    if (const AbilityDef* a = find(g.ability)) {
        rest(g.caster, *a);
    }
    if (g.phase == GripPhase::Strain || !reg.valid(g.what)) {
        return;  // it never left the ground
    }
    if (g.person) {
        thrown_.release(g.what, vx, vy, vz, g.caster, ThrowCause::Mind);
    } else if (FlungBody* b = flung_.find(g.what)) {
        if (mindLen(vx, vy, vz) > 3.0f) {
            b->wx *= 0.3f;
            b->wy *= 0.3f;
            b->wz *= 0.3f;
            flung_.fling(g.what, vx, vy, vz, g.caster);
        } else {
            b->held = false;
            b->steps = 0;
            b->vx = vx;
            b->vy = vy;
            b->vz = vz;
        }
        if (FlungBody* now = flung_.find(g.what)) {
            now->last = kNoEntity;
        }
    }
}

bool AbilitySystem::concentrates(MindGrip& g, const char*& why) const {
    const AbilityDef* a = find(g.ability);
    if (a == nullptr || !composed(g.caster, a->breakBlow, g.health)) {
        why = "broken";
        return false;
    }
    return true;
}

bool AbilitySystem::composed(Entity c, float breakBlow, float& health, bool evenStunned) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(c) || !reg.all_of<Position, Health>(c) || !things_.spawned(c) || reg.get<Health>(c).dead || health_.incapacitated(c) ||
        reg.any_of<KnockedDown, Thrown, Held>(c) || (!evenStunned && reg.all_of<Stunned>(c)) || combat_.staggeredFor(c) > 0) {
        return false;
    }
    const float was = health;
    health = hitPoints(c);
    return breakBlow <= 0.0f || was - health < breakBlow;
}

bool AbilitySystem::ready(Entity pawn, const AbilityDef& a, std::string& why) const {
    const AbilityState* s = state(pawn);
    const auto known = s != nullptr ? s->known.find(a.defName) : std::map<std::string, int>::const_iterator{};
    if (s == nullptr || known == s->known.end()) {
        why = "they don't know that ability";
    } else if (gripOf(pawn) != nullptr) {
        why = "they are holding something already";
    } else if (busy_ && busy_(pawn)) {
        why = "they are casting already";
    } else if (!noWait && known->second > 0 && chargesLeft(pawn, a) <= 0) {
        why = "not yet";
    } else if (!freeMana && s->mana < a.mana) {
        why = "not enough mana";
    } else if (!freeMana && s->focus < a.focus) {
        why = "not enough focus";
    } else {
        return true;
    }
    return false;
}

void AbilitySystem::pay(Entity pawn, const AbilityDef& a) {
    const auto s = states_.find(pawn);
    if (s != states_.end() && !freeMana) {
        s->second.mana = std::max(0.0f, s->second.mana - a.mana);
        s->second.focus = std::max(0.0f, s->second.focus - a.focus);
    }
}

void AbilitySystem::giveBack(Entity pawn, const AbilityDef& a) {
    const auto s = states_.find(pawn);
    if (s != states_.end() && !freeMana) {
        s->second.mana = std::min(rules_.manaMost, s->second.mana + a.mana);
        s->second.focus = std::min(rules_.focusMost, s->second.focus + a.focus);
    }
}

void AbilitySystem::addFocus(Entity pawn, float amount) {
    const auto s = states_.find(pawn);
    if (s != states_.end()) {
        s->second.focus = std::clamp(s->second.focus + amount, 0.0f, rules_.focusMost);
    }
}

int AbilitySystem::chargesLeft(Entity pawn, const AbilityDef& a) const {
    const AbilityState* s = state(pawn);
    if (s == nullptr) {
        return 0;
    }
    const auto known = s->known.find(a.defName);
    if (known == s->known.end()) {
        return 0;
    }
    if (a.charges <= 1) {
        return known->second <= 0 ? 1 : 0;
    }
    const auto used = s->used.find(a.defName);
    return std::max(0, a.charges - (used != s->used.end() ? used->second : 0));
}

void AbilitySystem::rest(Entity pawn, const AbilityDef& a) {
    const auto s = states_.find(pawn);
    const auto known = s != states_.end() ? s->second.known.find(a.defName) : std::map<std::string, int>::iterator{};
    if (s != states_.end() && known != s->second.known.end() && !noWait) {
        if (a.charges > 1) {
            // One after the other: the wait for the first that went runs on.
            if (++s->second.used[a.defName] > 1 && known->second > 0) {
                return;
            }
        }
        known->second = static_cast<int>(std::lround(a.cooldown * kMindSteps));
        s->second.cooldownFrom[a.defName] = known->second;
    }
}

void AbilitySystem::carry(MindGrip& g, const AbilityDef& a, Rng& rng) {
    entt::registry& reg = things_.registry();
    // A spring towards where it is wanted, no stronger than the force there is: a heavy one lags and swings wide.
    float wx = g.wantX;
    float wy = g.wantY;
    float wz = g.wantZ;
    const Position& c = reg.get<Position>(g.caster);
    int level = Map::footLevel(c.level);
    if (g.person) {
        level = reg.get<Position>(g.what).level;
    } else if (const FlungBody* b = flung_.find(g.what)) {
        level = b->level;
    }
    float half = 0.35f;
    if (const FlungBody* b = flung_.find(g.what)) {
        half = std::max(b->hz, 0.5f * std::max(b->hx, b->hy));
    }
    const float most = std::clamp(a.force / std::max(1.0f, g.kg), 12.0f, 70.0f);
    const bool dragged = g.drag && g.phase == GripPhase::Hold;
    const bool led = dragged && mindLen(g.dragX, g.dragY, g.dragZ) > 0.01f;
    const float top = dragSpeedOf(a, g.kg);
    // It breathes: a slow small sway, so nothing hangs there like a picture.
    const float t = static_cast<float>(time_.steps % 100000) * kMindDt + 0.7f * static_cast<float>(entt::to_integral(g.what) % 9u);
    if (g.phase == GripPhase::Hold && !led) {
        wz += 0.05f * std::sin(1.9f * t);
        wx += 0.03f * std::sin(1.3f * t);
        wy += 0.03f * std::cos(1.1f * t);
    }
    if (g.phase == GripPhase::Wind) {
        // Drawn back a little, away from where it is about to go.
        const ThrowPath p = path(g, g.aimX, g.aimY, g.aimZ, g.open, g.lock, false);
        const float back = 0.45f;
        wx = g.x - p.vx / std::max(0.1f, p.speed) * back;
        wy = g.y - p.vy / std::max(0.1f, p.speed) * back;
        wz = g.z - p.vz / std::max(0.1f, p.speed) * back;
    }
    wz = std::max(wz, map_.heightAt(wx, wy, level) + half + (g.phase == GripPhase::Lower ? 0.0f : 0.15f));
    float ax = kMindRate * kMindRate * (wx - g.x) - 2.0f * kMindDamp * kMindRate * g.vx;
    float ay = kMindRate * kMindRate * (wy - g.y) - 2.0f * kMindDamp * kMindRate * g.vy;
    float az = kMindRate * kMindRate * (wz - g.z) - 2.0f * kMindDamp * kMindRate * g.vz;
    if (led) {
        // Led by the hand: that way at that speed, but not out of reach, nor into whoever holds it, nor through the floor.
        float gx = g.dragX * top;
        float gy = g.dragY * top;
        float gz = g.dragZ * top;
        // All three go by where it would come to rest, so that a fast one slows down in time.
        const float ox = g.x + g.vx / kMindLed - c.x;
        const float oy = g.y + g.vy / kMindLed - c.y;
        const float oz = g.z + g.vz / kMindLed - map_.heightAt(c.x, c.y, Map::footLevel(c.level)) - combat_.liftOf(g.caster) - kMindChest;
        const float off = std::max(0.01f, mindLen(ox, oy, oz));
        const float out = (gx * ox + gy * oy + gz * oz) / off;
        const float near = kMindClose + half;
        float turned = out;
        if (off > a.farthest) {
            turned = std::min(out, kMindLed * (a.farthest - off));
        } else if (off < near) {
            turned = std::max(out, kMindLed * (near - off));
        }
        gx += (turned - out) * ox / off;
        gy += (turned - out) * oy / off;
        gz += (turned - out) * oz / off;
        const float over = g.z + g.vz / kMindLed - map_.heightAt(g.x, g.y, level) - half - 0.15f;
        if (over < 0.0f) {
            gz = std::max(gz, -4.0f * over);
        }
        ax = kMindLed * (gx - g.vx);
        ay = kMindLed * (gy - g.vy);
        az = kMindLed * (gz - g.vz);
        // Where it comes to rest when the hand stops.
        g.wantX = g.x + g.vx / kMindLed;
        g.wantY = g.y + g.vy / kMindLed;
        g.wantZ = g.z + g.vz / kMindLed;
    }
    const float pull = mindLen(ax, ay, az);
    if (pull > most) {
        ax *= most / pull;
        ay *= most / pull;
        az *= most / pull;
    }
    g.vx += ax * kMindDt;
    g.vy += ay * kMindDt;
    g.vz += az * kMindDt;
    const float carried = a.carrySpeed * std::clamp(std::sqrt(a.lightKg / std::max(1.0f, g.kg)), 0.45f, 1.0f);
    const float cap = dragged ? std::min(carried, std::max(top, 1.0f)) : carried;
    const float speed = mindLen(g.vx, g.vy, g.vz);
    if (speed > cap) {
        g.vx *= cap / speed;
        g.vy *= cap / speed;
        g.vz *= cap / speed;
    }
    if (FlungBody* b = flung_.find(g.what)) {
        // FlungSystem moves it, with everything it can bump into; this only says how fast.
        b->vx = g.vx;
        b->vy = g.vy;
        b->vz = g.vz;
        // It turns over slowly as it hangs.
        const float slow = 0.25f + 0.35f * std::sqrt(a.lightKg / std::max(a.lightKg * 0.25f, g.kg)) * 0.5f;
        const uint64_t roll = splitMix64(entt::to_integral(g.what));
        const float goX = (static_cast<float>(roll & 255u) / 255.0f - 0.5f) * 2.0f * slow;
        const float goY = (static_cast<float>((roll >> 8) & 255u) / 255.0f - 0.5f) * 2.0f * slow;
        const float goZ = (((roll >> 16) & 1u) != 0u ? 1.0f : -1.0f) * slow;
        const float ease = 0.06f;
        b->wx += (goX - b->wx) * ease;
        b->wy += (goY - b->wy) * ease;
        b->wz += (goZ - b->wz) * ease;
        return;
    }
    // A person: moved here, stopped by walls, hurt by a hard swing into one, and bowling others over.
    Position at = reg.get<Position>(g.what);
    const float now = mindLen(g.vx, g.vy, g.vz);
    if (now > 0.05f) {
        const float reach = 0.35f;
        const float ux = g.vx / now;
        const float uy = g.vy / now;
        const float uz = g.vz / now;
        const float go = now * kMindDt + reach;
        const float ground = map_.heightAt(g.x, g.y, level);
        const TraceHit hit = combat_.trace(g.x, g.y, std::max(g.z, ground + 0.15f), g.x + ux * go, g.y + uy * go, std::max(g.z + uz * go, ground + 0.12f), level, g.what,
                                           CellPos{-1, -1, 0}, now > 3.0f, nullptr, true);
        if (hit.kind == ProjectileHitKind::Pawn && hit.thing != g.caster && hit.thing != g.last) {
            g.last = hit.thing;
            FlungSystem::Blow blow;
            blow.from = g.what;
            blow.by = g.caster;
            blow.kg = g.kg;
            blow.vx = g.vx;
            blow.vy = g.vy;
            blow.vz = g.vz;
            blow.hardness = flung_.rules().bodyHardness;
            const float keep = flung_.strikePawn(hit.thing, hit.part, blow, rng);
            g.vx *= keep;
            g.vy *= keep;
        } else if (hit.kind == ProjectileHitKind::Building || hit.kind == ProjectileHitKind::Rock || hit.kind == ProjectileHitKind::Plant) {
            TraceHit face = hit;
            face.cell.level = level;
            float nx = 0.0f, ny = 0.0f, nz = 0.0f;
            flungFace(map_, face, ux, uy, uz, nx, ny, nz);
            const float into = -(g.vx * nx + g.vy * ny + g.vz * nz);
            if (into > 0.0f) {
                g.vx += into * nx;
                g.vy += into * ny;
                g.vz += into * nz;
                const float hurt = thrown_.impactDamage(into);
                if (hurt > 0.0f && health_.damageTypeId("Blunt").valid()) {
                    combat_.strikePawn(g.what, health_.damageTypeId("Blunt"), hurt, 0.0f, rng);
                }
                if (!reg.valid(g.what) || !reg.all_of<Position, Held>(g.what)) {
                    return;
                }
            }
        }
    }
    at.x = std::clamp(at.x + g.vx * kMindDt, 0.6f, static_cast<float>(map_.width()) - 0.6f);
    at.y = std::clamp(at.y + g.vy * kMindDt, 0.6f, static_cast<float>(map_.height()) - 0.6f);
    float z = g.z + g.vz * kMindDt;
    if (map_.hasSkyLevel()) {
        at.level = map_.levelNear(at.x, at.y, z, at.level);
    }
    const float ground = map_.heightAt(at.x, at.y, at.level);
    const CellPos cell = cellOf(at);
    if (map_.inBounds(cell) && at.level != Map::kSkyLevel && map_.roof(cell) != Roof::None && g.z < ground + kMindCeiling) {
        z = std::min(z, ground + kMindCeiling - 0.35f);
    }
    if (z < ground + 0.25f) {
        z = ground + 0.25f;
        g.vz = std::max(0.0f, g.vz);
    }
    g.x = at.x;
    g.y = at.y;
    g.z = z;
    reg.get<Position>(g.what) = at;
    reg.get<Held>(g.what).z = z - ground;
    if (Mover* mover = reg.try_get<Mover>(g.what)) {
        mover->path.clear();
        mover->next = 0;
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
}

ThrowPath AbilitySystem::path(const MindGrip& g, float ax, float ay, float az, bool open, Entity lock, bool traced) const {
    const entt::registry& reg = things_.registry();
    ThrowPath out;
    const AbilityDef* a = find(g.ability);
    if (a == nullptr) {
        return out;
    }
    const float v = throwSpeedOf(*a, g.kg);
    const float gravity = combat_.gravity() * kMindSteps * kMindSteps;
    out.speed = v;
    float dirX = ax;
    float dirY = ay;
    float dirZ = az;
    if (!open || lock != kNoEntity) {
        float tx = ax;
        float ty = ay;
        float tz = az;
        float mx = 0.0f;
        float my = 0.0f;
        if (lock != kNoEntity && middleOf(lock, tx, ty, tz)) {
            if (const Mover* mover = reg.try_get<Mover>(lock)) {
                mx = mover->vx * kMindSteps;
                my = mover->vy * kMindSteps;
            }
        }
        float time = 0.0f;
        for (int pass = 0; pass < (mx != 0.0f || my != 0.0f ? 4 : 1); ++pass) {
            const float dx = tx + mx * time - g.x;
            const float dy = ty + my * time - g.y;
            const float dz = tz - g.z;
            const float d = std::sqrt(dx * dx + dy * dy);
            const float whole = std::max(0.01f, mindLen(dx, dy, dz));
            if (d < 0.05f) {
                dirX = dx / whole;
                dirY = dy / whole;
                dirZ = dz / whole;
                out.reaches = dz <= 0.0f || v * v > 2.0f * gravity * dz;
                break;
            }
            // The flatter of the two curves that go through it; when it is out of reach, the one that goes farthest that way.
            const float v2 = v * v;
            const float root = v2 * v2 - gravity * (gravity * d * d + 2.0f * dz * v2);
            float slope = 0.0f;
            if (root >= 0.0f) {
                slope = (v2 - std::sqrt(root)) / (gravity * d);
                out.reaches = true;
            } else {
                const float left = v2 - 2.0f * gravity * dz;
                slope = left > 0.05f * v2 ? v / std::sqrt(left) : 4.0f;
                out.reaches = false;
            }
            const float flat = 1.0f / std::sqrt(1.0f + slope * slope);
            dirX = dx / d * flat;
            dirY = dy / d * flat;
            dirZ = slope * flat;
            time = d / std::max(0.5f, v * flat);
        }
    }
    const float len = mindLen(dirX, dirY, dirZ);
    if (len < 1.0e-4f) {
        dirX = 0.0f;
        dirY = 0.0f;
        dirZ = -1.0f;
    } else {
        dirX /= len;
        dirY /= len;
        dirZ /= len;
    }
    out.vx = dirX * v;
    out.vy = dirY * v;
    out.vz = dirZ * v;
    if (!traced) {
        return out;
    }
    // The same flight the thing will make, a step at a time, up to the first thing it strikes.
    float x = g.x;
    float y = g.y;
    float z = g.z;
    float vz = out.vz;
    int level = 0;
    if (g.person && reg.valid(g.what) && reg.all_of<Position>(g.what)) {
        level = reg.get<Position>(g.what).level;
    } else if (const FlungBody* b = flung_.find(g.what)) {
        level = b->level;
    }
    out.points.push_back(ThrowPath::Point{x, y, z});
    const CellPos none{-1, -1, 0};
    for (int i = 0; i < kMindPathSteps; ++i) {
        if (map_.hasSkyLevel()) {
            level = map_.levelNear(x, y, z, level);
        }
        const float nx = x + out.vx * kMindDt;
        const float ny = y + out.vy * kMindDt;
        const float nz = z + vz * kMindDt - 0.5f * gravity * kMindDt * kMindDt;
        const CellPos cell{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
        if (!map_.inBounds(cell)) {
            break;
        }
        TraceHit hit = combat_.trace(x, y, z, nx, ny, nz, level, g.person ? g.what : g.caster, none, true, nullptr, true);
        if (hit.kind == ProjectileHitKind::Pawn && hit.thing == g.caster) {
            hit = combat_.trace(x, y, z, nx, ny, nz, level, g.what, none, false, nullptr, true);
        }
        const float roof = map_.heightAt(x, y, level) + kMindCeiling;
        if (hit.kind == ProjectileHitKind::None && level != Map::kSkyLevel && map_.roof(cell) != Roof::None && z < roof && nz > roof) {
            const float t = (roof - z) / (nz - z);
            hit.kind = ProjectileHitKind::Rock;
            hit.x = x + (nx - x) * t;
            hit.y = y + (ny - y) * t;
            hit.z = roof;
            out.nx = 0.0f;
            out.ny = 0.0f;
            out.nz = -1.0f;
            out.lands = true;
        }
        vz -= gravity * kMindDt;
        if (hit.kind == ProjectileHitKind::None) {
            const float ground = map_.heightAt(nx, ny, level);
            if (nz < ground) {
                hit.kind = ProjectileHitKind::Ground;
                hit.x = nx;
                hit.y = ny;
                hit.z = ground;
            }
        }
        if (hit.kind == ProjectileHitKind::None) {
            x = nx;
            y = ny;
            z = nz;
            out.points.push_back(ThrowPath::Point{x, y, z});
            continue;
        }
        out.points.push_back(ThrowPath::Point{hit.x, hit.y, hit.z});
        out.x = hit.x;
        out.y = hit.y;
        out.z = hit.z;
        const float speed = std::max(0.01f, mindLen(out.vx, out.vy, vz));
        out.hitSpeed = speed;
        const float ux = out.vx / speed;
        const float uy = out.vy / speed;
        const float uz = vz / speed;
        if (hit.kind == ProjectileHitKind::Ground) {
            const float e = 0.4f;
            const float sx = map_.heightAt(hit.x - e, hit.y, level) - map_.heightAt(hit.x + e, hit.y, level);
            const float sy = map_.heightAt(hit.x, hit.y - e, level) - map_.heightAt(hit.x, hit.y + e, level);
            const float l = mindLen(sx, sy, 2.0f * e);
            out.nx = sx / l;
            out.ny = sy / l;
            out.nz = 2.0f * e / l;
        } else if (hit.kind == ProjectileHitKind::Pawn) {
            out.nx = -ux;
            out.ny = -uy;
            out.nz = -uz;
            out.hit = hit.thing;
            out.pawn = true;
        } else if (!out.lands) {
            hit.cell.level = level;
            flungFace(map_, hit, ux, uy, uz, out.nx, out.ny, out.nz);
            out.hit = hit.thing;
        }
        out.lands = true;
        const float into = std::max(0.0f, -(out.vx * out.nx + out.vy * out.ny + vz * out.nz));
        const float hard = g.person || !reg.valid(g.what) ? flung_.rules().bodyHardness : flung_.hardnessOf(flung_.stuffOf(g.what));
        if (out.pawn) {
            const float theirs = massOf(hit.thing);
            out.damage = flung_.damageOn(g.kg, speed, hard, theirs);
            out.selfDamage = g.person ? thrown_.impactDamage(speed * theirs / (theirs + g.kg)) : 0.0f;
        } else {
            out.damage = out.hit != kNoEntity ? flung_.rules().structurePerRootJoule * hard * std::sqrt(0.5f * g.kg) * into : 0.0f;
            out.selfDamage = g.person ? thrown_.impactDamage(into) : 0.0f;
        }
        break;
    }
    out.seconds = static_cast<float>(out.points.size() - 1) * kMindDt;
    const ThrowPath::Point& last = out.points.back();
    out.metres = std::sqrt((last.x - g.x) * (last.x - g.x) + (last.y - g.y) * (last.y - g.y));
    return out;
}

void AbilitySystem::step(Rng& rng) {
    entt::registry& reg = things_.registry();
    for (auto s = states_.begin(); s != states_.end();) {
        if (!reg.valid(s->first)) {
            s = states_.erase(s);
            continue;
        }
        if (things_.still(s->first)) {
            ++s;
            continue;
        }
        s->second.mana = freeMana ? rules_.manaMost : std::min(rules_.manaMost, s->second.mana + rules_.manaPerSecond * kMindDt);
        s->second.focus = freeMana ? rules_.focusMost : std::min(rules_.focusMost, s->second.focus + rules_.focusPerSecond * kMindDt);
        for (auto& [name, left] : s->second.known) {
            left = noWait ? 0 : std::max(0, left - 1);
            const auto used = left == 0 ? s->second.used.find(name) : s->second.used.end();
            if (used == s->second.used.end()) {
                continue;
            }
            // One use is back; the next one's wait begins.
            const AbilityDef* a = find(name);
            if (noWait || a == nullptr || --used->second <= 0) {
                s->second.used.erase(used);
            } else {
                left = static_cast<int>(std::lround(a->cooldown * kMindSteps));
                s->second.cooldownFrom[name] = left;
            }
        }
        ++s;
    }
    std::vector<Entity> casters;
    casters.reserve(grips_.size());
    for (const MindGrip& g : grips_) {
        casters.push_back(g.caster);
    }
    things_.dropStill(casters);
    for (const Entity caster : casters) {
        const MindGrip* found = gripOf(caster);
        if (found == nullptr) {
            continue;
        }
        MindGrip g = *found;
        const auto keep = [&] {
            for (MindGrip& o : grips_) {
                if (o.caster == caster) {
                    o = g;
                }
            }
        };
        const AbilityDef* a = find(g.ability);
        const char* why = "broken";
        // Gone from under it: eaten, torn apart, picked up by somebody while it strained.
        const bool there = reg.valid(g.what) && (g.phase == GripPhase::Strain ? things_.spawned(g.what)
                                                                              : (g.person ? things_.spawned(g.what) && reg.all_of<Held>(g.what) && !health_.gibbed(g.what)
                                                                                          : flung_.find(g.what) != nullptr));
        if (a == nullptr || !there || !concentrates(g, why)) {
            end(g, g.vx, g.vy, g.vz, "broken");
            continue;
        }
        if (g.phase != GripPhase::Strain) {
            // FlungSystem moved a thing in its own step: where it is now, and what stopped it.
            if (const FlungBody* b = flung_.find(g.what)) {
                g.x = b->x;
                g.y = b->y;
                g.z = b->z;
                g.vx = b->vx;
                g.vy = b->vy;
                g.vz = b->vz;
            }
            const Position& at = reg.get<Position>(caster);
            if (mindLen(g.x - at.x, g.y - at.y, g.z - map_.heightAt(at.x, at.y, Map::footLevel(at.level)) - combat_.liftOf(g.caster) - kMindChest) > a->farthest + 6.0f) {
                end(g, g.vx, g.vy, g.vz, "broken");
                continue;
            }
        }
        things_.loosen(g.what);
        combat_.needHands(caster);
        ++g.step;
        switch (g.phase) {
            case GripPhase::Strain: {
                const float t = std::clamp(g.kg / a->maxKg, 0.0f, 1.0f);
                middleOf(g.what, g.x, g.y, g.z);
                if (g.step < a->strainLight + static_cast<int>(static_cast<float>(a->strainHeavy - a->strainLight) * t) || !combat_.handsFree(caster)) {
                    break;
                }
                bool up = false;
                if (g.person) {
                    up = thrown_.seize(g.what, caster, std::max(0.25f, g.z - map_.heightAt(g.x, g.y, reg.get<Position>(g.what).level)));
                    if (up) {
                        reg.get<Held>(g.what).mind = true;
                    }
                } else if (FlungBody* b = flung_.lift(g.what, caster)) {
                    b->held = true;
                    b->last = kNoEntity;
                    g.x = b->x;
                    g.y = b->y;
                    g.z = b->z;
                    up = true;
                }
                if (!up) {
                    end(g, 0.0f, 0.0f, 0.0f, "broken");
                    continue;
                }
                g.phase = GripPhase::Hold;
                g.step = 0;
                tell(g, "lift", 0.0f);
                break;
            }
            case GripPhase::Hold:
                if (--g.holdLeft <= 0) {
                    end(g, g.vx, g.vy, g.vz, "spent");
                    continue;
                }
                carry(g, *a, rng);
                break;
            case GripPhase::Wind:
                if (g.step > a->windUp) {
                    const ThrowPath p = path(g, g.aimX, g.aimY, g.aimZ, g.open, g.lock, false);
                    end(g, p.vx, p.vy, p.vz, "throw");
                    continue;
                }
                carry(g, *a, rng);
                break;
            case GripPhase::Lower: {
                float low = 0.3f;
                int level = g.person ? reg.get<Position>(g.what).level : 0;
                if (const FlungBody* b = flung_.find(g.what)) {
                    low = b->hz;
                    level = b->level;
                }
                const float left = g.z - map_.heightAt(g.x, g.y, level) - low;
                if (left < 0.08f || g.step > kMindLowerMost) {
                    end(g, 0.0f, 0.0f, 0.0f, "down");
                    continue;
                }
                // Down at an easy pace, slower at the last, coming upright as it goes.
                const float pace = std::min(kMindLower, 0.25f + 1.4f * left);
                g.wantZ = g.z - pace * 2.0f * kMindDamp / kMindRate;
                carry(g, *a, rng);
                if (FlungBody* b = flung_.find(g.what)) {
                    float ux = 0.0f, uy = 0.0f, uz = 1.0f;
                    flungTurn(*b, ux, uy, uz);
                    b->wx = 3.0f * uy;
                    b->wy = -3.0f * ux;
                    b->wz *= 0.8f;
                }
                break;
            }
        }
        if (!reg.valid(g.what)) {
            end(g, 0.0f, 0.0f, 0.0f, "broken");
            continue;
        }
        keep();
    }
    // Nobody is left hanging by a grip that is gone (a caster off the map or no more).
    std::vector<Entity> orphans;
    for (const auto [e, held] : reg.view<const Held>().each()) {
        if (held.mind && holding(e) == nullptr) {
            orphans.push_back(e);
        }
    }
    std::sort(orphans.begin(), orphans.end());
    for (const Entity e : orphans) {
        thrown_.release(e, 0.0f, 0.0f, 0.0f, kNoEntity, ThrowCause::Mind);
    }
    for (const FlungBody& b : flung_.bodies()) {
        if (b.held && holding(b.thing) == nullptr) {
            flung_.find(b.thing)->held = false;
        }
    }
}

void AbilitySystem::forget(Entity pawn) {
    letGo(pawn, "broken");
    states_.erase(pawn);
}

void AbilitySystem::hashState(StateHasher& h) const {
    if (states_.empty() && grips_.empty() && !freeMana && !noWait && !foesCast && !allGuard) {
        return;
    }
    h.add(freeMana);
    h.add(noWait);
    if (foesCast) {
        h.add(foesCast);
    }
    h.add(allGuard);
    for (const auto& [pawn, s] : states_) {
        h.add(static_cast<uint64_t>(entt::to_integral(pawn)));
        h.add(s.mana);
        if (s.focus != rules_.focusMost || !s.used.empty()) {
            h.add(s.focus);
            for (const auto& [name, gone] : s.used) {
                h.add(name.data(), name.size());
                h.add(gone);
            }
        }
        for (const auto& [name, left] : s.known) {
            h.add(name.data(), name.size());
            h.add(left);
        }
        for (const auto& [name, was] : s.granted) {
            h.add(name.data(), name.size());
            h.add(was);
        }
    }
    for (const MindGrip& g : grips_) {
        h.add(static_cast<uint64_t>(entt::to_integral(g.caster)));
        h.add(static_cast<uint64_t>(entt::to_integral(g.what)));
        h.add(static_cast<uint64_t>(entt::to_integral(g.lock)));
        h.add(static_cast<uint64_t>(entt::to_integral(g.last)));
        h.add(static_cast<int>(g.phase));
        h.add(g.step);
        h.add(g.holdLeft);
        h.add(g.open);
        h.add(g.drag);
        h.add(g.placed);
        for (const float v : {g.kg, g.x, g.y, g.z, g.vx, g.vy, g.vz, g.wantX, g.wantY, g.wantZ, g.aimX, g.aimY, g.aimZ, g.health, g.dragX, g.dragY, g.dragZ}) {
            h.add(v);
        }
    }
}

AbilitySystem::Saved AbilitySystem::save() const {
    Saved out;
    out.states.assign(states_.begin(), states_.end());
    out.grips = grips_;
    out.freeMana = freeMana;
    out.noWait = noWait;
    out.foesCast = foesCast;
    out.allGuard = allGuard;
    return out;
}

void AbilitySystem::restore(const Saved& saved) {
    states_.clear();
    const entt::registry& reg = things_.registry();
    for (const auto& [pawn, s] : saved.states) {
        if (!reg.valid(pawn)) {
            continue;
        }
        AbilityState& to = states_[pawn];
        to = s;
        for (auto k = to.known.begin(); k != to.known.end();) {
            k = find(k->first) == nullptr ? to.known.erase(k) : std::next(k);  // the data files dropped it
        }
    }
    grips_ = saved.grips;
    freeMana = saved.freeMana;
    noWait = saved.noWait;
    foesCast = saved.foesCast;
    allGuard = saved.allGuard;
}

}  // namespace colony
