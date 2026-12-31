// Who had better put a guard up, and which way (docs/design/martial-arts.md "Guard"). What is about to hurt somebody is gathered
// here; the choice is the one rule in GuardSense.h, the same for a colonist, a raider or whoever else learns such an ability.
#include "ColonySim/Abilities.h"
#include "ColonySim/Blizzard.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Cyclone.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Frost.h"
#include "ColonySim/Gravity.h"
#include "ColonySim/GuardSense.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Martial.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Roots.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace colony {

namespace {

constexpr float kGuardSteps = static_cast<float>(kStepsPerRealSecondAt1x);
constexpr float kGuardNear = 1.1f;       // metres: something that flies past nearer than this is coming at them
constexpr float kGuardBodyKg = 45.0f;    // a flying thing with no weight known: hard enough
constexpr float kGuardBlast = 45.0f;     // damage of a blast about to go off, when nothing says how much
constexpr int kGuardGrantSteps = 30;

struct GuardWatch {
    Entity pawn = kNoEntity;
    const AbilityDef* ability = nullptr;
    const MartialNumbers* numbers = nullptr;
    float x = 0.0f, y = 0.0f, z = 0.0f;  // the middle of them
    int level = 0;
    bool up = false;
    std::vector<GuardThreat> threats;
};

void guardAdd(GuardWatch& w, float x, float y, float damage, float soon, Entity who, bool flies) {
    const float dx = x - w.x, dy = y - w.y, d = std::hypot(dx, dy);
    if (d < 0.05f || damage <= 0.0f) {
        return;
    }
    GuardThreat t;
    t.dx = dx / d;
    t.dy = dy / d;
    t.damage = damage;
    t.soon = std::max(0.0f, soon);
    t.who = static_cast<int>(entt::to_integral(who));
    t.flies = flies;
    w.threats.push_back(t);
}

// Something flying: whether and when it comes past them.
bool guardMeets(const GuardWatch& w, float x, float y, float z, float vx, float vy, float vz, float near, float& steps) {
    const float ox = w.x - x, oy = w.y - y, oz = w.z - z, vv = vx * vx + vy * vy + vz * vz;
    if (vv < 1.0e-6f) {
        return false;
    }
    steps = (ox * vx + oy * vy + oz * vz) / vv;
    const float mx = ox - vx * steps, my = oy - vy * steps, mz = oz - vz * steps;
    return steps > 0.0f && steps < 60.0f && mx * mx + my * my + mz * mz < near * near;
}

}  // namespace

void Sim::guardAll(bool on) {
    if (abilities_->allGuard == on) {
        return;
    }
    abilities_->allGuard = on;
    if (on) {
        return;
    }
    std::vector<Entity> who;
    for (const auto& [pawn, state] : abilities_->states()) {
        if (const auto got = state.granted.find("everyone:Guard"); got != state.granted.end()) {
            who.push_back(pawn);
        }
    }
    for (const Entity pawn : who) {
        abilities_->take(pawn, "Guard");
        const auto state = abilities_->states().find(pawn);
        if (state != abilities_->states().end()) {
            state->second.granted.erase("everyone:Guard");
            if (state->second.known.empty() && state->second.granted.empty()) {
                abilities_->states().erase(state);
            }
        }
    }
}

void Sim::guardStep() {
    entt::registry& reg = things_->registry();
    if (abilities_->allGuard && time_.steps % kGuardGrantSteps == 0) {
        for (const auto [pawn, fighter] : reg.view<Fighter>().each()) {
            (void)fighter;
            std::string why;
            if (reg.all_of<PawnLooks>(pawn) && !reg.any_of<PlayerControl>(pawn) && !abilities_->knows(pawn, "Guard") && abilities_->grant(pawn, "Guard", why)) {
                abilities_->states()[pawn].granted.try_emplace("everyone:Guard", 0);
            }
        }
    }
    if (abilities_->states().empty()) {
        return;
    }
    // Whose turn it is to look.
    std::vector<GuardWatch> watch;
    for (const auto& [pawn, state] : abilities_->states()) {
        if (state.known.empty() || !reg.valid(pawn) || !reg.all_of<Position, Posture, Health>(pawn) || reg.all_of<PlayerControl>(pawn) || !things_->spawned(pawn) ||
            things_->still(pawn)) {
            continue;
        }
        for (const AbilityDef& a : abilities_->abilities()) {
            const auto known = a.kind == AbilityKind::Guard ? state.known.find(a.defName) : state.known.end();
            const MartialNumbers* n = known != state.known.end() ? martial_->numbers(a.defName) : nullptr;
            if (n == nullptr) {
                continue;
            }
            const int every = std::max(1, static_cast<int>(std::lround(n->mind.think * kGuardSteps)));
            if ((time_.steps + static_cast<int64_t>(entt::to_integral(pawn))) % every != 0) {
                break;
            }
            std::string why;
            GuardWatch w;
            w.up = martial_->standsGuard(pawn);
            const Health& h = reg.get<Health>(pawn);
            if (h.dead || h.downed || (!w.up && !abilities_->ready(pawn, a, why))) {
                break;
            }
            const Position& at = reg.get<Position>(pawn);
            w.pawn = pawn;
            w.ability = &a;
            w.numbers = n;
            w.x = at.x;
            w.y = at.y;
            w.z = map_.heightAt(at.x, at.y, at.level) + combat_->carriedHigh(pawn) + 0.5f * combat_->standsTall(pawn);
            w.level = at.level;
            watch.push_back(std::move(w));
            break;
        }
    }
    if (watch.empty()) {
        return;
    }
    std::unordered_map<Entity, size_t> of;
    for (size_t i = 0; i < watch.size(); ++i) {
        of.emplace(watch[i].pawn, i);
    }
    const auto watcher = [&](Entity pawn) -> GuardWatch* {
        const auto found = pawn != kNoEntity ? of.find(pawn) : of.end();
        return found != of.end() ? &watch[found->second] : nullptr;
    };
    const float whole = watch.front().numbers->seconds;
    // In the air already.
    for (const auto [e, p] : reg.view<const Projectile>().each()) {
        (void)e;
        float blast = 0.0f;
        const float damage = combat_->shotDamage(p, blast);
        for (GuardWatch& w : watch) {
            float steps = 0.0f;
            if (p.launcher != w.pawn && p.level == w.level && guardMeets(w, p.x, p.y, p.z, p.vx, p.vy, p.vz, std::max(kGuardNear, 0.6f * blast), steps)) {
                guardAdd(w, p.x, p.y, damage, steps / kGuardSteps, p.launcher, true);
            }
        }
    }
    for (const FighterSystem::FlyingThing& p : fighters_->comingBodies()) {
        for (GuardWatch& w : watch) {
            float steps = 0.0f;
            if (p.by != w.pawn && p.level == w.level && guardMeets(w, p.x, p.y, p.z, p.vx, p.vy, p.vz, kGuardNear + p.half, steps)) {
                const float speed = std::hypot(p.vx, p.vy) * kGuardSteps;
                guardAdd(w, p.x, p.y, flung_->damageOn(p.half > 0.15f ? kGuardBodyKg : 5.0f, speed, 1.0f, 75.0f), steps / kGuardSteps, p.by, true);
            }
        }
    }
    for (const SpellBall& b : spells_->balls()) {
        const SpellNumbers* n = spells_->numbers(b.ability);
        for (GuardWatch& w : watch) {
            float steps = 0.0f;
            if (n != nullptr && b.caster != w.pawn && b.level == w.level && guardMeets(w, b.x, b.y, b.z, b.vx, b.vy, b.vz, std::max(kGuardNear, 0.6f * n->radius[1]), steps)) {
                guardAdd(w, b.x, b.y, n->damage[0] + (n->damage[1] - n->damage[0]) * b.power, steps, b.caster, true);
            }
        }
    }
    // Lying there and about to go off.
    for (const GrenadeDanger& d : fighters_->comingBlasts()) {
        if (reg.valid(d.grenade) && reg.all_of<Projectile>(d.grenade)) {
            continue;  // counted
        }
        for (GuardWatch& w : watch) {
            const float far = std::hypot(d.x - w.x, d.y - w.y);
            if (d.thrower != w.pawn && d.level == w.level && far < d.radius) {
                guardAdd(w, d.rushes ? d.seeX : d.x, d.rushes ? d.seeY : d.y, kGuardBlast * (1.0f - 0.6f * far / std::max(0.1f, d.radius)), static_cast<float>(d.stepsToBlast) / kGuardSteps, d.thrower, true);
            }
        }
    }
    // Guns on them.
    for (const auto [gunman, s, at] : reg.view<const Shooter, const Position>().each()) {
        GuardWatch* w = s.phase != ShotPhase::Ready && s.phase != ShotPhase::Reloading ? watcher(s.target) : nullptr;
        const Entity gun = w != nullptr ? combat_->weaponIn(gunman, WeaponSlot::Primary) : kNoEntity;
        if (gun == kNoEntity || !fighters_->foes(gunman, w->pawn)) {
            continue;
        }
        const float speed = combat_->shotSpeed(reg.get<Thing>(gun).def);
        const float flight = speed > 1.0f ? std::hypot(at.x - w->x, at.y - w->y) / speed : 0.0f;
        const float soon = static_cast<float>(s.phase == ShotPhase::Firing ? 0 : s.stepsLeft) / kGuardSteps + flight;
        guardAdd(*w, at.x, at.y, combat_->weaponDps(gun) * whole, soon, gunman, false);
    }
    for (const auto [turret, t, at] : reg.view<const Turret, const Position>().each()) {
        if (GuardWatch* w = t.phase == TurretPhase::Warming || t.phase == TurretPhase::Firing ? watcher(t.target) : nullptr; w != nullptr) {
            guardAdd(*w, at.x, at.y, 6.0f * whole, static_cast<float>(t.phase == TurretPhase::Firing ? 0 : t.stepsLeft) / kGuardSteps, turret, false);
        }
    }
    // Blows on their way: whoever is swinging at them hits a time or two before the guard is down.
    for (const auto [foe, m, at] : reg.view<const Melee, const Position>().each()) {
        GuardWatch* w = m.phase == MeleePhase::Windup ? watcher(m.target) : nullptr;
        if (w == nullptr || at.level != w->level || std::hypot(at.x - w->x, at.y - w->y) > melee_->reach(foe) + 1.2f) {
            continue;
        }
        DefId type;
        float power = 0.0f, through = 0.0f;
        if (melee_->passingBlow(foe, type, power, through) || melee_->fistBlow(foe, type, power, through)) {
            guardAdd(*w, at.x, at.y, power, static_cast<float>(m.stepsLeft) / kGuardSteps, foe, false);
        }
    }
    for (const MartialMove& m : martial_->moves()) {
        for (size_t i = static_cast<size_t>(std::max(0, m.at)); i < m.targets.size() || (i == static_cast<size_t>(std::max(0, m.at)) && !m.targets.empty() && martial_->flurries(m.pawn)); ++i) {
            GuardWatch* w = watcher(m.targets[std::min(i, m.targets.size() - 1)]);
            DefId type;
            float power = 0.0f, through = 0.0f;
            if (w != nullptr && m.pawn != w->pawn && m.phase != MartialPhase::End && (melee_->passingBlow(m.pawn, type, power, through) || melee_->fistBlow(m.pawn, type, power, through))) {
                const Position& at = reg.get<Position>(m.pawn);
                guardAdd(*w, at.x, at.y, (martial_->flurries(m.pawn) ? 4.0f : 1.5f) * power, 0.2f, m.pawn, false);
            }
            if (martial_->flurries(m.pawn)) {
                break;
            }
        }
    }
    for (GuardWatch& w : watch) {
        const Posture& face = reg.get<Posture>(w.pawn);
        const Health& h = reg.get<Health>(w.pawn);
        const float len = std::max(1.0e-3f, std::hypot(face.facingX, face.facingY));
        GuardSelf self;
        self.fx = face.facingX / len;
        self.fy = face.facingY / len;
        self.health = wholeHealth(w.pawn);
        const bool bound = roots_->find(w.pawn) != nullptr;
        self.legs = bound || reg.all_of<Stunned>(w.pawn)
                        ? 0.0f
                        : h.movingFactor * spells_->moveFactor(w.pawn) * blizzards_->moveFactor(w.pawn) * cyclones_->moveFactor(w.pawn) * gravity_->moveFactor(w.pawn);
        const DodgeRoll* roll = reg.try_get<DodgeRoll>(w.pawn);
        self.canDodge = self.legs >= w.numbers->mind.stuck && face.stance != Stance::Prone && (roll == nullptr || (roll->phase == RollPhase::Idle && roll->cooldown <= 0)) &&
                        melee_->stamina(w.pawn) > 0.0f;
        const GuardChoice choice = guardSense(self, w.threats, w.numbers->mind, w.numbers->arc, w.numbers->holds);
        if (w.up) {
            // Round to where the most comes from; down again when nothing does.
            const MartialMove* m = martial_->moveOf(w.pawn);
            if (choice.stops > 0.0f) {
                martial_->aim(w.pawn, choice.dx, choice.dy, true);
            } else if (w.threats.empty() && m != nullptr && m->phase == MartialPhase::Go && m->step > m->steps / 2) {
                martial_->stop(w.pawn);
            }
            continue;
        }
        if (choice.guard) {
            std::string why;
            (void)martial_->start(w.pawn, w.ability->defName, choice.dx, choice.dy, 0.0f, true, kNoEntity, why);
        }
    }
}

}  // namespace colony
