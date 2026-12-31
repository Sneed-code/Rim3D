// Hitstop (docs/design/hitstop.md): its numbers, and which blow stops whom for how long.
#include "ColonySim/HitStop.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Health.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

// Every number once: its name in the def and its place.
template <typename Rules, typename Flag, typename Whole, typename Number>
void hitStopEach(Rules& r, Flag flag, Whole whole, Number number) {
    flag("enabled", r.enabled);
    number("fists", r.fists);
    number("light", r.light);
    number("blade", r.blade);
    number("club", r.club);
    number("spear", r.spear);
    number("twoHand", r.twoHand);
    number("hammer", r.hammer);
    number("bigBody", r.bigBody);
    number("lightMass", r.lightMass);
    number("bigFrom", r.bigFrom);
    number("lightAttack", r.lightAttack);
    number("heavyAttack", r.heavyAttack);
    number("chargedAttack", r.chargedAttack);
    number("runningAttack", r.runningAttack);
    number("jumpAttack", r.jumpAttack);
    number("rollAttack", r.rollAttack);
    number("counterAttack", r.counterAttack);
    number("criticalAttack", r.criticalAttack);
    number("stringLast", r.stringLast);
    number("blocked", r.blocked);
    number("armour", r.armour);
    number("longest", r.most);
    whole("restSteps", r.restSteps);
    number("range", r.range);
    flag("others", r.others);
}

float hitStopByAttack(const HitStopRules& r, SoulsAttack kind) {
    switch (kind) {
        case SoulsAttack::Light: return r.lightAttack;
        case SoulsAttack::Charged: return r.chargedAttack;
        case SoulsAttack::Running:
        case SoulsAttack::RunningHeavy: return r.runningAttack;
        case SoulsAttack::Jump:
        case SoulsAttack::JumpHeavy: return r.jumpAttack;
        case SoulsAttack::Roll: return r.rollAttack;
        case SoulsAttack::GuardCounter: return r.counterAttack;
        case SoulsAttack::Riposte:
        case SoulsAttack::Backstab:
        case SoulsAttack::GroundStab: return r.criticalAttack;
        case SoulsAttack::Execution: return 0.0f;  // two people in one recorded move: its picture has a stop of its own
        default: return r.heavyAttack;
    }
}

}  // namespace

void readHitStopRules(const DefDatabase& defs, HitStopRules& rules) {
    const Def* def = defs.find("Rules", "HitStopRules");
    if (def == nullptr) {
        return;
    }
    const auto path = [](const char* name) { return std::string(name) + ".value"; };
    hitStopEach(
        rules, [&](const char* name, bool& v) { v = def->flag(path(name).c_str(), v); },
        [&](const char* name, int& v) { v = static_cast<int>(def->integer(path(name).c_str(), v)); },
        [&](const char* name, float& v) { v = static_cast<float>(def->number(path(name).c_str(), static_cast<double>(v))); });
}

bool setHitStopRule(HitStopRules& rules, const std::string& name, double value) {
    bool found = false;
    hitStopEach(
        rules,
        [&](const char* n, bool& v) {
            if (name == n) {
                v = value != 0.0;
                found = true;
            }
        },
        [&](const char* n, int& v) {
            if (name == n) {
                v = static_cast<int>(std::lround(value));
                found = true;
            }
        },
        [&](const char* n, float& v) {
            if (name == n) {
                v = static_cast<float>(value);
                found = true;
            }
        });
    return found;
}

bool getHitStopRule(const HitStopRules& rules, const std::string& name, double& value) {
    bool found = false;
    const auto take = [&](const char* n, const auto& v) {
        if (name == n) {
            value = static_cast<double>(v);
            found = true;
        }
    };
    hitStopEach(rules, take, take, take);
    return found;
}

int hitStopSteps(const HitStopRules& rules, float seconds, float strength) {
    if (!rules.enabled || seconds <= 0.0f || strength <= 0.0f) {
        return 0;
    }
    return static_cast<int>(std::lround(std::min(seconds * strength, std::max(0.0f, rules.most)) * 30.0f));
}

// Seconds for a heavy blow with what the pawn strikes with now.
float MeleeSystem::hitStopWeapon(Entity pawn, const Melee& m) const {
    if (!m.weaponTool) {
        return bodySizeOf(pawn) >= hitStop_.bigFrom ? hitStop_.bigBody : hitStop_.fists;
    }
    const entt::registry& reg = things_.registry();
    const Entity item = strikingWeapon(pawn, m);
    if (item == kNoEntity) {
        return hitStop_.fists;
    }
    const DefId def = reg.get<Thing>(item).def;
    const bool two = combat_.apparelStats().twoHanded(def);
    if (!two && defs_.get(def).number("stats.mass", 1.0) <= static_cast<double>(hitStop_.lightMass)) {
        return hitStop_.light;
    }
    const SoulsMoveset* set = movesetOf(pawn);
    if (set != nullptr && set->key == "Spear") {
        return hitStop_.spear;
    }
    // Blunt or sharp as its hardest-hitting end is (the butt of an axe doesn't make it a hammer).
    bool weapon = false;
    const ToolSet* tools = toolsOf(pawn, weapon);
    const Tool* top = nullptr;
    if (tools != nullptr) {
        for (const Tool& t : tools->tools) {
            top = top == nullptr || t.weight > top->weight ? &t : top;
        }
    }
    const bool sharp = top == nullptr || !top->damageType.valid() || defs_.get(top->damageType).defName() != "Blunt";
    if (two) {
        return sharp ? hitStop_.twoHand : hitStop_.hammer;
    }
    return sharp ? hitStop_.blade : hitStop_.club;
}

bool MeleeSystem::hitStopNear(Entity a, Entity b) const {
    const entt::registry& reg = things_.registry();
    if (reg.all_of<PlayerControl>(a) || (reg.valid(b) && reg.all_of<PlayerControl>(b))) {
        return true;
    }
    const Position* at = hitStop_.others ? reg.try_get<Position>(a) : nullptr;
    if (at == nullptr) {
        return false;
    }
    for (const auto [pawn, p] : reg.view<const PlayerControl, const Position>().each()) {
        if (std::hypot(p.x - at->x, p.y - at->y) <= hitStop_.range) {
            return true;
        }
    }
    return false;
}

// After a blow of `pawn` was struck: what the events since `from` say became of it decides whether the two stand still.
void MeleeSystem::hitStopAfter(Entity pawn, const Melee& m, size_t from) {
    if (!hitStop_.enabled || combat_.hitStop() <= 0.0f || events_ == nullptr || things_.stopped() || (moveBlow_ != nullptr && moveBlow_->stop <= 0.0f)) {
        return;
    }
    const entt::registry& reg = things_.registry();
    for (size_t i = from; i < events_->size(); ++i) {
        const Event& e = (*events_)[i];
        if (e.type != EventType::MeleeHit || e.thing != pawn || (e.hit != ProjectileHitKind::Pawn && e.hit != ProjectileHitKind::Armor) || !reg.valid(e.target) ||
            !reg.valid(pawn)) {
            continue;
        }
        const Entity victim = e.target;
        float share = 0.0f;
        if (e.message == "hit") {
            share = 1.0f;
        } else if (e.message == "blocked") {
            share = hitStop_.blocked;
        } else if (e.message == "deflected") {
            share = hitStop_.armour;
        }
        const bool dead = health_.tracks(victim) && reg.get<Health>(victim).dead;
        if (share <= 0.0f || (dead && e.count != 4) || !hitStopNear(pawn, victim)) {
            continue;  // missed, dodged or parried; an old corpse; nobody there to see it
        }
        float seconds = 0.0f;
        if (moveBlow_ != nullptr) {
            seconds = moveBlow_->stop;
        } else {
            seconds = hitStopWeapon(pawn, m) * std::max(hitStopByAttack(hitStop_, m.kind), m.kind == SoulsAttack::Light && soulsStringEnds(pawn, m) ? hitStop_.stringLast : 0.0f);
        }
        const int steps = hitStopSteps(hitStop_, seconds * share, combat_.hitStop());
        if (steps <= 0) {
            continue;
        }
        const auto ask = [&](Entity who) {
            for (HitHold& h : holds_) {
                if (h.who == who) {
                    h.steps = std::max(h.steps, steps);  // one blow through five bodies is one stop
                    return;
                }
            }
            holds_.push_back(HitHold{who, steps});
        };
        ask(pawn);
        // A body the blow can't shift doesn't wait for it either.
        if (pushWeight(pawn, victim) > 0.0f || soulsCriticalKind(m.kind)) {
            ask(victim);
        }
    }
}

}  // namespace colony
