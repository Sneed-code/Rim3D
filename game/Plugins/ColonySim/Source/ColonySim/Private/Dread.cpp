// Psychic scream (docs/design/abilities.md "Psychic scream"): the front of it, and whoever it has taken.
#include "ColonySim/Dread.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Glide.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Magnet.h"
#include "ColonySim/Map.h"
#include "ColonySim/Outland.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Pools.h"
#include "ColonySim/Random.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/WallRun.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace colony {

namespace {

constexpr float kDreadSteps = 30.0f;    // steps in a real second at 1x
constexpr float kDreadPi = 3.14159265f;
constexpr int kDreadShown = 45;         // steps a wave stays in the list once its front is through, for the eye
constexpr float kDreadArm = 1.6f;       // metres: this close anybody in front of them is in it, however wide the cone is there
constexpr float kDreadShortest = 2.0f;  // metres: with no more left to run they stay where they are
constexpr float kDreadTurn = 0.45f;     // how far from straight away one runs, radians: a crowd scatters
constexpr int kDreadLag = 5;            // and not all in the same moment

float dreadLen(float x, float y, float z) { return std::sqrt(x * x + y * y + z * z); }

}  // namespace

DreadSystem::DreadSystem(Things& things, CombatSystem& combat, HealthSystem& health, AbilitySystem& abilities, const DefDatabase& defs)
    : things_(things), combat_(combat), health_(health), abilities_(abilities), defs_(defs) {
    readNumbers(defs);
}

void DreadSystem::readNumbers(const TunedDefs& defs) {
    numbers_.clear();
    for (const AbilityDef& a : abilities_.abilities()) {
        if (a.kind != AbilityKind::PsychicScream) {
            continue;
        }
        const Def& def = defs.get(a.def);
        DreadNumbers n;
        n.ability = a.defName;
        n.reach = a.range;
        const auto num = [&](const char* key, float& value) { value = std::max(0.0f, static_cast<float>(def.number((std::string("spell.") + key).c_str(), static_cast<double>(value)))); };
        const auto steps = [&](const char* key, int& value) {
            value = std::max(1, static_cast<int>(std::lround(def.number((std::string("spell.") + key).c_str(), static_cast<double>(value) / static_cast<double>(kDreadSteps)) *
                                                             static_cast<double>(kDreadSteps))));
        };
        num("angle", n.angle);
        num("speed", n.speed);
        num("cowerNear", n.cowerNear);
        num("cowerFar", n.cowerFar);
        num("run", n.run);
        steps("life", n.life);
        steps("flinch", n.flinch);
        n.speed = std::max(1.0f, n.speed);
        n.angle = std::min(180.0f, n.angle);
        n.flinch = std::min(n.flinch, n.life);
        numbers_.push_back(std::move(n));
    }
}

const DreadNumbers* DreadSystem::numbers(const std::string& ability) const {
    for (const DreadNumbers& n : numbers_) {
        if (n.ability == ability) {
            return &n;
        }
    }
    return nullptr;
}

const Terrified* DreadSystem::of(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(pawn) ? reg.try_get<Terrified>(pawn) : nullptr;
}

void DreadSystem::tell(const char* what, const DreadWave& wave, float x, float y, float z, int level, float amount, Entity target) const {
    const AbilityDef* a = abilities_.find(wave.ability);
    if (events_ == nullptr || a == nullptr) {
        return;
    }
    Event e;
    e.type = EventType::Spell;
    e.thing = wave.caster;
    e.target = target;
    e.def = a->def;
    e.x = x;
    e.y = y;
    e.z = z;
    e.cell = CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
    e.amount = amount;
    e.message = what;
    events_->push_back(std::move(e));
}

void DreadSystem::scream(Entity caster, const std::string& ability, float x, float y, float z, float dx, float dy, float dz, int level) {
    const DreadNumbers* n = numbers(ability);
    const float l = dreadLen(dx, dy, dz);
    if (n == nullptr || !(l > 1.0e-4f)) {
        return;
    }
    DreadWave w;
    w.id = next_++;
    w.caster = caster;
    w.ability = ability;
    w.x = x;
    w.y = y;
    w.z = z;
    w.dx = dx / l;
    w.dy = dy / l;
    w.dz = dz / l;
    w.level = level;
    tell("scream", w, x, y, z, level, n->reach, kNoEntity);
    waves_.push_back(std::move(w));
}

bool DreadSystem::reaches(const DreadWave& w, const DreadNumbers& n, Entity whom, float& metres) const {
    const entt::registry& reg = things_.registry();
    if (whom == w.caster || !reg.valid(whom) || !things_.spawned(whom) || !reg.all_of<Thing, Position, Posture>(whom) || reg.any_of<PlayerControl, Mount>(whom)) {
        return false;
    }
    const Thing& thing = reg.get<Thing>(whom);
    if (thing.category != ThingCategory::Pawn || health_.incapacitated(whom)) {
        return false;
    }
    float x = 0.0f, y = 0.0f, z = 0.0f;
    if (!abilities_.middleOf(whom, x, y, z)) {
        return false;
    }
    const float ox = x - w.x, oy = y - w.y, oz = z - w.z;
    metres = dreadLen(ox, oy, oz);
    if (metres > n.reach) {
        return false;
    }
    const float along = ox * w.dx + oy * w.dy + oz * w.dz;
    if (metres > kDreadArm ? along < metres * std::cos(n.angle * kDreadPi / 180.0f) : along < 0.0f) {
        return false;
    }
    if (defs_.get(thing.def).flag("race.mechanical") || (sensitivity_ && sensitivity_(whom) <= 0.0f) || !foes_ || !foes_(w.caster, whom)) {
        return false;
    }
    return !clear_ || clear_(w.x, w.y, w.z, w.level, w.caster, whom, x, y, z);
}

// Whether their legs are theirs to run with.
bool DreadSystem::canRun(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return reg.all_of<Mover>(pawn) && !reg.any_of<Rider, Gliding, Levitating, Outing, InPod, Held, Thrown, KnockedDown, Traverse, Swim, WallRunner>(pawn) && !aloftNow(reg, pawn);
}

void DreadSystem::cower(Entity pawn, Terrified& t) {
    t.cowers = true;
    t.flinch = 0;
    if (stun_) {
        stun_(pawn, t.stepsLeft + 1);
    }
    // Who shrugs such things off sooner (talents) is over it sooner too.
    if (const Stunned* s = things_.registry().try_get<Stunned>(pawn)) {
        t.stepsLeft = std::min(t.stepsLeft, std::max(1, s->stepsLeft - 1));
    }
}

void DreadSystem::terrify(Entity pawn, Entity by, const DreadNumbers& n, float fromX, float fromY, bool cowers) {
    entt::registry& reg = things_.registry();
    Terrified t;
    t.stepsLeft = t.stepsMost = n.life;
    t.fromX = fromX;
    t.fromY = fromY;
    t.runLeft = n.run;
    if (shaken_) {
        shaken_(pawn, by);
    }
    combat_.cancelAim(pawn);
    if (cowers || !run_ || !canRun(pawn)) {
        cower(pawn, t);
    } else {
        t.flinch = n.flinch;
        if (stun_) {
            stun_(pawn, t.flinch);
        }
    }
    reg.emplace_or_replace<Terrified>(pawn, t);
}

void DreadSystem::end(Entity pawn) {
    entt::registry& reg = things_.registry();
    reg.remove<Terrified>(pawn);
    if (const Stunned* s = reg.try_get<Stunned>(pawn); s != nullptr && s->stepsLeft <= 2) {
        reg.remove<Stunned>(pawn);
    }
    if (over_) {
        over_(pawn);
    }
}

void DreadSystem::step(Rng& rng) {
    entt::registry& reg = things_.registry();
    const auto view = reg.view<Terrified>();
    std::vector<Entity> pawns(view.begin(), view.end());
    std::sort(pawns.begin(), pawns.end());
    for (const Entity pawn : pawns) {
        Terrified& t = reg.get<Terrified>(pawn);
        if (!things_.spawned(pawn) || health_.incapacitated(pawn) || --t.stepsLeft <= 0) {
            end(pawn);
            continue;
        }
        if (t.cowers) {
            if (!reg.all_of<Stunned>(pawn)) {
                end(pawn);  // broken out of ice, or whatever else let go of them
            } else {
                combat_.needHands(pawn);  // both arms over the head: the gun goes on the back
            }
            continue;
        }
        if (!canRun(pawn)) {
            cower(pawn, t);
            continue;
        }
        if (t.flinch > 0) {
            --t.flinch;
            continue;
        }
        const Mover& mover = reg.get<Mover>(pawn);
        if (reg.all_of<Stunned>(pawn) || (!mover.arrived() && !mover.gaveUp)) {
            continue;
        }
        const float ran = t.runLeft >= kDreadShortest ? run_(pawn, t.fromX, t.fromY, t.runLeft, rng.range(-kDreadTurn, kDreadTurn)) : 0.0f;
        if (ran <= 0.0f) {
            cower(pawn, t);  // no way to go, or as far as their legs would take them
        } else {
            t.runLeft -= ran;
        }
    }
    for (DreadWave& w : waves_) {
        const DreadNumbers* n = numbers(w.ability);
        ++w.age;
        const float front = n != nullptr ? n->speed * static_cast<float>(w.age) / kDreadSteps : 0.0f;
        if (n == nullptr || front - n->speed / kDreadSteps > n->reach) {
            continue;
        }
        std::vector<std::pair<float, Entity>> now;
        for (const auto [e, thing, pos] : reg.view<const Thing, const Position>().each()) {
            float metres = 0.0f;
            if (thing.category != ThingCategory::Pawn || std::fabs(pos.x - w.x) > n->reach || std::fabs(pos.y - w.y) > n->reach ||
                std::find(w.met.begin(), w.met.end(), e) != w.met.end() || !reaches(w, *n, e, metres) || metres > front) {
                continue;
            }
            now.emplace_back(metres, e);
        }
        std::sort(now.begin(), now.end());
        for (const auto& [metres, whom] : now) {
            w.met.push_back(whom);
            const float far1 = std::clamp(metres / std::max(0.1f, n->reach), 0.0f, 1.0f);
            const bool cowers = rng.range(0.0f, 1.0f) < n->cowerNear + (n->cowerFar - n->cowerNear) * far1;
            DreadNumbers own = *n;
            own.flinch = std::min(own.life, own.flinch + static_cast<int>(rng.below(kDreadLag)));
            terrify(whom, w.caster, own, w.x, w.y, cowers);
            float x = 0.0f, y = 0.0f, z = 0.0f;
            abilities_.middleOf(whom, x, y, z);
            tell("terror", w, x, y, z, reg.get<Position>(whom).level, static_cast<float>(n->life) / kDreadSteps, whom);
        }
    }
    waves_.erase(std::remove_if(waves_.begin(), waves_.end(),
                                [&](const DreadWave& w) {
                                    const DreadNumbers* n = numbers(w.ability);
                                    return n == nullptr || static_cast<float>(w.age - kDreadShown) * n->speed / kDreadSteps > n->reach;
                                }),
                 waves_.end());
}

void DreadSystem::forget(Entity pawn) {
    things_.registry().remove<Terrified>(pawn);
    for (DreadWave& w : waves_) {
        w.met.erase(std::remove(w.met.begin(), w.met.end(), pawn), w.met.end());
        if (w.caster == pawn) {
            w.caster = kNoEntity;
        }
    }
}

void DreadSystem::hashState(StateHasher& h) const {
    if (waves_.empty()) {
        return;
    }
    h.add(next_);
    for (const DreadWave& w : waves_) {
        h.add(w.id);
        h.add(static_cast<uint64_t>(entt::to_integral(w.caster)));
        h.add(w.ability.data(), w.ability.size());
        h.add(w.level);
        h.add(w.age);
        for (const float v : {w.x, w.y, w.z, w.dx, w.dy, w.dz}) {
            h.add(v);
        }
        for (const Entity whom : w.met) {
            h.add(static_cast<uint64_t>(entt::to_integral(whom)));
        }
    }
}

void DreadSystem::hashThing(Entity pawn, StateHasher& h) const {
    if (const Terrified* t = things_.registry().try_get<Terrified>(pawn)) {
        h.add(t->stepsLeft);
        h.add(t->stepsMost);
        h.add(t->flinch);
        h.add(t->cowers);
        h.add(t->fromX);
        h.add(t->fromY);
        h.add(t->runLeft);
    }
}

void DreadSystem::restore(const Saved& saved) {
    waves_ = saved.waves;
    next_ = saved.next;
}

}  // namespace colony
