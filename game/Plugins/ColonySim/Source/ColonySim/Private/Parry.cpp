// The timed parry (docs/design/parry.md): its numbers, the press, the blow it meets, and the computer fighters' own.
#include "ColonySim/Parry.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Patch.h"
#include "ColonySim/Random.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

// Every number once: its name in the def and its place.
template <typename Rules, typename Flag, typename Whole, typename Number>
void parryEach(Rules& r, Flag flag, Whole whole, Number number) {
    flag("enabled", r.enabled);
    whole("windowSteps", r.windowSteps);
    number("staminaCost", r.staminaCost);
    whole("missSteps", r.missSteps);
    number("facingDegrees", r.facingDegrees);
    whole("staggerSteps", r.staggerSteps);
    number("staggerMaxSize", r.staggerMaxSize);
    flag("opensRiposte", r.opensRiposte);
    whole("counterSteps", r.counterSteps);
    flag("noAnswerMoves", r.noAnswerMoves);
    flag("whileStaggered", r.whileStaggered);
    flag("duringRecovery", r.duringRecovery);
    flag("duringWindup", r.duringWindup);
    number("gapFrom", r.gapFrom);
    flag("gapCountsAttack", r.gapCountsAttack);
    number("gapTaken", r.gapTaken);
    number("gapPoise", r.gapPoise);
    flag("gapStaggers", r.gapStaggers);
    number("fullPoise", r.fullPoise);
    flag("ai", r.ai);
    number("aiChanceLow", r.aiChanceLow);
    number("aiChanceHigh", r.aiChanceHigh);
    whole("aiMissLow", r.aiMissLow);
    whole("aiMissHigh", r.aiMissHigh);
    whole("raiseSteps", r.raiseSteps);
    whole("returnSteps", r.returnSteps);
}

constexpr uint64_t kParrySalt = 0x9A44EULL;

}  // namespace

void readParryRules(const DefDatabase& defs, ParryRules& rules) {
    const Def* def = defs.find("Rules", "ParryRules");
    if (def == nullptr) {
        return;
    }
    const auto path = [](const char* name) { return std::string(name) + ".value"; };
    parryEach(
        rules, [&](const char* name, bool& v) { v = def->flag(path(name).c_str(), v); },
        [&](const char* name, int& v) { v = static_cast<int>(def->integer(path(name).c_str(), v)); },
        [&](const char* name, float& v) { v = static_cast<float>(def->number(path(name).c_str(), v)); });
}

bool setParryRule(ParryRules& rules, const std::string& name, double value) {
    bool found = false;
    parryEach(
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

bool getParryRule(const ParryRules& rules, const std::string& name, double& value) {
    bool found = false;
    const auto take = [&](const char* n, const auto& v) {
        if (name == n) {
            value = static_cast<double>(v);
            found = true;
        }
    };
    parryEach(rules, take, take, take);
    return found;
}

float parryGap(float attackerBase, float defenderBase) { return attackerBase / std::max(0.1f, defenderBase); }

bool MeleeSystem::parryOn() const { return parry_.enabled && combat_.parryAllowed(); }

float MeleeSystem::parryBase(Entity pawn) const {
    bool weapon = false;
    const ToolSet* set = toolsOf(pawn, weapon);
    if (set == nullptr || !weapon) {
        return 0.0f;
    }
    float most = 0.0f;
    for (const Tool& tool : set->tools) {
        most = std::max(most, tool.power);
    }
    return most;
}

bool MeleeSystem::parry(Entity pawn, std::string* why) {
    entt::registry& reg = things_.registry();
    const auto fail = [why](const char* message) {
        if (why != nullptr) {
            *why = message;
        }
        return false;
    };
    if (!parryOn()) {
        return fail("parrying is switched off");
    }
    if (!reg.valid(pawn) || !things_.spawned(pawn) || !reg.all_of<Posture, Position>(pawn)) {
        return fail("that is not a pawn on the map");
    }
    if (health_.incapacitated(pawn) || reg.any_of<Stunned, Patching, KnockedDown>(pawn)) {
        return fail("that pawn can't fight");
    }
    if (combat_.rollLocked(pawn)) {
        return fail("rolling");
    }
    if (parryBase(pawn) <= 0.0f) {
        return fail("only a melee weapon can parry");
    }
    Melee& m = reg.get_or_emplace<Melee>(pawn);
    if (now() < m.parry.again) {
        return fail("too soon after the last one");
    }
    if (!parry_.whileStaggered && now() < m.stunUntil) {
        return fail("staggered");
    }
    if (m.phase != MeleePhase::Ready && (m.finisher != 0 || soulsCriticalKind(m.kind) || m.kind == SoulsAttack::Execution)) {
        return fail("mid-attack");
    }
    if (m.phase == MeleePhase::Windup && !parry_.duringWindup) {
        return fail("mid-attack");
    }
    // A stagger is a recovery too, of no attack: that is `whileStaggered`'s to say.
    if (m.phase == MeleePhase::Recovery && now() >= m.stunUntil && !parry_.duringRecovery) {
        return fail("mid-attack");
    }
    if (parry_.staminaCost > 0.0f && !spendStamina(pawn, parry_.staminaCost, StaminaUse::Arms)) {
        return fail("out of stamina");
    }
    m.parry.from = now();
    m.parry.until = now() + std::max(0, parry_.windowSteps);
    m.parry.again = m.parry.from + std::max(parry_.windowSteps + 1, parry_.missSteps);
    ++parryTries_;
    return true;
}

// Whether a blow of `attacker` landing at step `at` would be met: pressed in time, from in front, a blow that can be met.
bool MeleeSystem::parryMeets(Entity attacker, const Melee& m, Entity victim, int64_t at) const {
    const entt::registry& reg = things_.registry();
    if (!parryOn() || victim == attacker || victim == kNoEntity || !reg.valid(victim) || !things_.spawned(victim)) {
        return false;
    }
    const Melee* d = reg.try_get<Melee>(victim);
    if (d == nullptr || d->parry.from < 0 || at < d->parry.from || at > d->parry.until) {
        return false;
    }
    if (soulsCriticalKind(m.kind) || m.kind == SoulsAttack::Execution || m.finisher != 0 || m.low) {
        return false;  // caught already, or on the ground
    }
    if (health_.incapacitated(victim) || reg.any_of<Stunned, Patching, KnockedDown>(victim) || combat_.rollLocked(victim) ||
        parryBase(victim) <= 0.0f || !reg.all_of<Position, Posture>(victim) || !reg.all_of<Position>(attacker)) {
        return false;
    }
    const Position& vp = reg.get<Position>(victim);
    const Position& ap = reg.get<Position>(attacker);
    const Posture& way = reg.get<Posture>(victim);
    const float tx = ap.x - vp.x;
    const float ty = ap.y - vp.y;
    const float tl = std::hypot(tx, ty);
    const float fl = std::hypot(way.facingX, way.facingY);
    if (tl < 1e-4f || fl < 1e-4f) {
        return true;
    }
    return (tx * way.facingX + ty * way.facingY) / (tl * fl) >= std::cos(parry_.facingDegrees * 3.14159265f / 180.0f) - 1e-5f;
}

// A blow is landing on `victim`. None: not parried. Clean: the blow is over (`e` says "parried"), the attacker reels and the
// defender is free to strike. Part: too strong for the weapon, `gapTaken` of it goes on.
MeleeSystem::ParryOutcome MeleeSystem::parryBlow(Entity attacker, Melee& m, Entity victim, float toolPower, float power, Event& e) {
    if (!parryMeets(attacker, m, victim, now())) {
        return ParryOutcome::None;
    }
    entt::registry& reg = things_.registry();
    Melee& d = reg.get<Melee>(victim);
    float base = toolPower;
    if (parry_.gapCountsAttack && m.kind != SoulsAttack::None) {
        base *= souls_.kinds[static_cast<size_t>(m.kind)].damage;
    }
    const bool part = parryGap(base, parryBase(victim)) >= parry_.gapFrom;
    const Position& vp = reg.get<Position>(victim);
    const Position& ap = reg.get<Position>(attacker);
    const HitFrom from{true, vp.x, vp.y, true};

    // The weapon has met this one: the next press may come at once.
    d.parry.metAt = now();
    d.parry.metWho = attacker;
    d.parry.metPart = part;
    d.parry.until = now() - 1;
    d.parry.again = now();
    ++(part ? parriesPart_ : parries_);

    // Where the weapons meet: between the two, before the defender's chest.
    Event met;
    met.type = EventType::MeleeParried;
    met.thing = victim;
    met.target = attacker;
    const float gap = std::max(0.01f, std::hypot(ap.x - vp.x, ap.y - vp.y));
    const float ahead = std::min(0.55f, 0.5f * gap);
    met.x = vp.x + (ap.x - vp.x) / gap * ahead;
    met.y = vp.y + (ap.y - vp.y) / gap * ahead;
    met.z = map_.heightAt(vp.x, vp.y, Map::footLevel(vp.level)) + 1.25f * combat_.motion().sizeScale(victim);
    met.cell = CellPos{static_cast<int>(std::floor(met.x)), static_cast<int>(std::floor(met.y)), vp.level};
    met.count = part ? 1 : 0;
    met.amount = part ? power * (1.0f - std::clamp(parry_.gapTaken, 0.0f, 1.0f)) : power;
    met.stopped = met.amount;
    if (const Gear* gear = reg.try_get<Gear>(victim); gear != nullptr && reg.valid(gear->weapon)) {
        met.def = reg.get<Thing>(gear->weapon).def;
        if (const MadeOf* made = reg.try_get<MadeOf>(gear->weapon)) {
            met.stuff = made->stuff;
        }
    }
    met.struckDef = e.def;
    met.struckStuff = e.stuff;
    if (events_ != nullptr) {
        events_->push_back(met);
    }

    // Some moves are gone again at once: stopped with a clash, but nobody reels and there is no opening.
    const bool answer = !(m.noAnswer && parry_.noAnswerMoves);
    if (!part && answer) {
        // Free to strike: whatever held it (a stagger, its own swing coming back, the opening after a chain) is over. An attack
        // pressed after the parry is already on its way and goes on.
        if (d.phase == MeleePhase::Recovery) {
            d.phase = MeleePhase::Ready;
            d.stepsLeft = 0;
            d.endedAt = now();
            combat_.motion().stop(victim);
        }
        d.stunUntil = std::min(d.stunUntil, now());
        d.guardStun = false;
        d.openUntil = std::min(d.openUntil, now());
        d.attackAfter = std::min(d.attackAfter, now());
        d.noDefendUntil = std::min(d.noDefendUntil, now());
        d.shoveSteps = 0;
        d.shoveLeft = 0.0f;
        d.counterUntil = now() + parry_.counterSteps;
        if (d.phase == MeleePhase::Ready) {
            face(victim, ap.x, ap.y);
        }
    }
    if (!part) {
        e.message = "parried";
        e.stopped = power;
        e.x = met.x;
        e.y = met.y;
        e.z = met.z;
    }
    if (answer && (!part || parry_.gapStaggers) && parry_.staggerSteps > 0 && bodySizeOf(attacker) <= parry_.staggerMaxSize) {
        soulsInterrupt(attacker, parry_.staggerSteps, true);
        if (!parry_.opensRiposte) {
            m.critImmuneUntil = std::max(m.critImmuneUntil, now() + parry_.staggerSteps + 1);
        }
        combat_.stagger(attacker, from);
        if (combat_.motion().hasClips(attacker)) {
            combat_.motion().setLayers(attacker, false, false);
        }
    }
    return part ? ParryOutcome::Part : ParryOutcome::Clean;
}

// ---- Computer fighters ------------------------------------------------------------------------

// A swing at `defender` has begun: does it mean to parry it? As often as its melee skill says; it presses in the middle of
// the window, some steps off either way, so it also fails. True if it does (it then does nothing else about this blow).
bool MeleeSystem::parryPlan(Entity defender, Entity attacker, int stepsToHit, uint64_t seed) {
    entt::registry& reg = things_.registry();
    if (!parryOn() || !parry_.ai || parryBase(defender) <= 0.0f || !reg.all_of<Colonist>(defender) ||
        combat_.apparelStats().activeShield(reg, defender) != kNoEntity) {
        return false;  // (a shield-bearer has its shield)
    }
    Melee& d = reg.get_or_emplace<Melee>(defender);
    d.parry.planAt = 0;
    d.parry.planFor = kNoEntity;
    if (d.phase == MeleePhase::Windup || stamina(defender) < parry_.staminaCost) {
        return false;
    }
    Rng rng(splitMix64(seed ^ kParrySalt ^ (uint64_t{entt::to_integral(defender)} << 32)));
    const float skill = static_cast<float>(std::clamp(meleeSkill(defender), 0, 20)) / 20.0f;
    if (rng.unit() >= parry_.aiChanceLow + (parry_.aiChanceHigh - parry_.aiChanceLow) * skill) {
        return false;
    }
    const float miss = static_cast<float>(parry_.aiMissLow) + static_cast<float>(parry_.aiMissHigh - parry_.aiMissLow) * skill;
    const float off = (2.0f * rng.unit() - 1.0f) * miss;
    const int64_t hitAt = now() + stepsToHit;
    const int64_t press = hitAt - static_cast<int64_t>(std::lround(0.5f * static_cast<float>(parry_.windowSteps) + off));
    // Never sooner than it can have read the swing.
    d.parry.planAt = std::max<int64_t>(press, now() + std::max(1, static_cast<int>(std::lround(reactionSteps(defender)))));
    d.parry.planFor = attacker;
    d.defense = MeleeDefense::None;
    return true;
}

void MeleeSystem::parryPress(Entity defender, Melee& d) {
    entt::registry& reg = things_.registry();
    const Entity foe = d.parry.planFor;
    d.parry.planAt = 0;
    d.parry.planFor = kNoEntity;
    const Melee* swing = reg.valid(foe) ? reg.try_get<Melee>(foe) : nullptr;
    // A move's blow (Martial.h) has no wind-up of its own: whoever makes one was seen coming (moveWarn).
    const bool move = swing != nullptr && moveArmour_ && moveArmour_(foe);
    if (swing == nullptr || (!move && (swing->phase != MeleePhase::Windup || swing->target != defender)) || reg.all_of<PlayerControl>(defender) ||
        !reg.all_of<Position>(foe)) {
        return;  // the swing is off, or landed before it pressed
    }
    if (parry(defender) && d.phase == MeleePhase::Ready) {
        const Position& at = reg.get<Position>(foe);
        face(defender, at.x, at.y);
    }
}

// ---- The picture ------------------------------------------------------------------------------

ParryView MeleeSystem::parryView(Entity pawn) const {
    ParryView view;
    const entt::registry& reg = things_.registry();
    const Melee* d = reg.valid(pawn) ? reg.try_get<Melee>(pawn) : nullptr;
    if (d == nullptr) {
        return view;
    }
    if (d->parry.metAt >= 0 && now() - d->parry.metAt <= parry_.returnSteps) {
        view.since = static_cast<int>(now() - d->parry.metAt);
        view.foe = d->parry.metWho;
        view.part = d->parry.metPart;
    }
    if (d->parry.from < 0 || now() > d->parry.until) {
        return view;
    }
    // A press that will work: whose blow lands first inside the window. Told only then, so a press gives nothing away.
    for (const auto [foe, m] : reg.view<const Melee>().each()) {
        if (m.phase != MeleePhase::Windup || m.target != pawn || m.holding || m.stepsLeft > parry_.raiseSteps ||
            (view.in >= 0 && (m.stepsLeft > view.in || (m.stepsLeft == view.in && view.foe < foe))) ||
            !parryMeets(foe, m, pawn, now() + m.stepsLeft)) {
            continue;
        }
        view.in = std::max(0, m.stepsLeft);
        view.foe = foe;
    }
    return view;
}

}  // namespace colony
