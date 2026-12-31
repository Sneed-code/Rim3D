// Abilities, the Sim's side (docs/design/abilities.md): the command, the developer's ticks, and the snapshot.
#include "ColonySim/Abilities.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Martial.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Surge.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Topple.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace colony {

namespace {

constexpr float kMindSimSteps = static_cast<float>(kStepsPerRealSecondAt1x);

}  // namespace

void Sim::setUpAbilities() {
    flung_ = std::make_unique<FlungSystem>(*things_, map_, *combat_, *health_, *topple_, *thrown_, *defs_, time_);
    flung_->setEventLog(&events_);
    abilities_ = std::make_unique<AbilitySystem>(*things_, map_, *combat_, *health_, *thrown_, *flung_, *defs_, time_);
    abilities_->setEventLog(&events_);
    // One rule for every blow, whatever threw the body (abilities.md "One rule for what flies").
    const auto blowOf = [this](Entity body, const Thrown& t, float kg) {
        FlungSystem::Blow blow;
        blow.from = body;
        blow.by = t.by;
        blow.kg = kg;
        blow.vx = t.vx * kMindSimSteps;
        blow.vy = t.vy * kMindSimSteps;
        blow.vz = t.vz * kMindSimSteps;
        blow.hardness = flung_->rules().bodyHardness;
        return blow;
    };
    thrown_->setBlow([this, blowOf](Entity body, Entity met, int part, const Thrown& t, float kg, Rng& rng) {
        return flung_->strikePawn(met, part, blowOf(body, t, kg), rng);
    });
    thrown_->setShove([this, blowOf](Entity body, const Position& at, const Thrown& t, float kg) {
        return flung_->shoveLoose(at.x, at.y, t.z - 0.25f, at.level, 0.3f, blowOf(body, t, kg));
    });
}

bool Sim::devGrant(Entity pawn, const std::string& key, bool on, std::string& why) {
    const size_t colon = key.find(':');
    const std::string kind = colon == std::string::npos ? "ability" : key.substr(0, colon);
    const std::string name = colon == std::string::npos ? key : key.substr(colon + 1);
    entt::registry& reg = things_->registry();
    if (!reg.valid(pawn) || !reg.all_of<Colonist, Health>(pawn) || reg.get<Health>(pawn).dead) {
        why = "abilities: pick a living colonist first";
        return false;
    }
    const auto note = [&](const std::string& what, int was) {
        AbilityState& s = abilities_->states()[pawn];
        if (s.known.empty() && s.granted.empty()) {
            s.mana = abilities_->rules().manaMost;
        }
        s.granted.try_emplace(what, was);
    };
    const auto undo = [&](const std::string& what, int& was) {
        const auto found = abilities_->states().find(pawn);
        if (found == abilities_->states().end() || found->second.granted.count(what) == 0) {
            return false;
        }
        was = found->second.granted.at(what);
        found->second.granted.erase(what);
        if (found->second.known.empty() && found->second.granted.empty()) {
            abilities_->states().erase(found);
        }
        return true;
    };
    int was = 0;
    if (kind == "ability") {
        if (on) {
            const bool knew = abilities_->knows(pawn, name);
            if (!abilities_->grant(pawn, name, why)) {
                return false;
            }
            note(key, knew ? 1 : 0);
        } else if (undo(key, was)) {
            if (was == 0) {
                abilities_->take(pawn, name);
            }
        } else {
            abilities_->take(pawn, name);
        }
        return true;
    }
    if (kind == "talent") {
        const TalentDef* talent = talents_->find(name);
        if (talent == nullptr) {
            why = "there is no talent called " + name;
            return false;
        }
        if (!talents_->eligible(pawn)) {
            why = "talents: only your main character has them";
            return false;
        }
        TalentState& s = talents_->states()[pawn];
        if (on) {
            note(key, talents_->rank(pawn, name));
            s.ranks[name] = talent->maxRank;
        } else {
            if (!undo(key, was)) {
                was = 0;
            }
            if (was > 0) {
                s.ranks[name] = was;
            } else {
                s.ranks.erase(name);
                s.moves.erase(name);
            }
        }
        health_->refresh(pawn);
        return true;
    }
    if (kind == "power") {
        const PowerDef* power = resonance_->power(name);
        if (power == nullptr || power->granted) {
            why = "there is no power called " + name;
            return false;
        }
        const Attunement* now = resonance_->attunement(pawn);
        const int level = now != nullptr ? now->level : 0;
        if (on) {
            if (resonance_->knows(pawn, power->def)) {
                note(key, 100 + level);  // theirs already: it stays when the tick goes
                return true;
            }
            if (level < power->level) {
                // A real rise in level brings a random power each; a tick brings only the one ticked.
                const std::vector<DefId> before = now != nullptr ? now->powers : std::vector<DefId>{};
                if (!resonance_->attune(pawn, power->level, why)) {
                    return false;
                }
                reg.get<Attunement>(pawn).powers = before;
            }
            if (!resonance_->knows(pawn, power->def) && !resonance_->learn(pawn, power->def, why)) {
                return false;
            }
            Attunement& at = reg.get<Attunement>(pawn);
            at.focus = 1.0f;
            at.strain = 0.0f;
            note(key, level);
        } else {
            const bool ticked = undo(key, was);
            if (ticked && was >= 100) {
                return true;
            }
            Attunement* at = reg.try_get<Attunement>(pawn);
            if (at == nullptr) {
                return true;
            }
            at->powers.erase(std::remove(at->powers.begin(), at->powers.end(), power->def), at->powers.end());
            // The level goes back once the last ticked power is gone, in whatever order they go.
            bool more = false;
            const auto left = abilities_->states().find(pawn);
            if (ticked && left != abilities_->states().end()) {
                for (auto& [what, from] : left->second.granted) {
                    if (what.rfind("power:", 0) == 0 && from < 100) {
                        from = std::min(from, was);
                        more = true;
                    }
                }
            }
            if (!more && was == 0 && at->powers.empty()) {
                std::string ignored;
                resonance_->attune(pawn, 0, ignored);
            } else if (!more && was > 0) {
                at->level = was;
            }
        }
        return true;
    }
    why = "there is no such kind of ability: " + kind;
    return false;
}

void Sim::applyAbilityCommand(const AbilityCommand& c, uint64_t id) {
    std::string why;
    bool ok = true;
    switch (c.action) {
        case AbilityAction::Grant:
        case AbilityAction::Take:
            ok = devGrant(c.pawn, c.key, c.action == AbilityAction::Grant, why);
            break;
        case AbilityAction::Options:
            abilities_->freeMana = c.x > 0.5f;
            abilities_->noWait = c.y > 0.5f;
            abilities_->foesCast = c.z > 0.5f;
            guardAll(c.aimX > 0.5f);
            break;
        case AbilityAction::Grab:
            ok = abilities_->grab(c.pawn, c.key, c.target, why);
            if (!ok) {
                why = "can't lift that: " + why;
            }
            break;
        case AbilityAction::Aim:
            spells_->aim(c.pawn, c.aimX, c.aimY, c.aimZ, c.open, c.target);
            abilities_->aim(c.pawn, c.x, c.y, c.z, c.aimX, c.aimY, c.aimZ, c.open, c.target);
            martial_->aim(c.pawn, c.aimX, c.aimY, c.open);
            break;
        case AbilityAction::Throw:
            abilities_->aim(c.pawn, c.x, c.y, c.z, c.aimX, c.aimY, c.aimZ, c.open, c.target);
            ok = abilities_->hurl(c.pawn, why);
            break;
        case AbilityAction::SetDown:
            abilities_->setDown(c.pawn);
            break;
        case AbilityAction::Drop:
            abilities_->letGo(c.pawn, "drop");
            break;
        case AbilityAction::Cast:
            if (const AbilityDef* a = abilities_->find(c.key); a != nullptr && abilityMartial(a->kind)) {
                ok = martial_->start(c.pawn, c.key, c.aimX, c.aimY, c.aimZ, c.open, c.target, why);
            } else {
                ok = spells_->cast(c.pawn, c.key, c.aimX, c.aimY, c.aimZ, c.open, c.target, why);
            }
            break;
        case AbilityAction::Release:
            spells_->aim(c.pawn, c.aimX, c.aimY, c.aimZ, c.open, c.target);
            ok = spells_->release(c.pawn, why);
            break;
        case AbilityAction::PutOut:
            spells_->putOut(c.pawn);
            martial_->stop(c.pawn);
            break;
        case AbilityAction::EndMove:
            talents_->endMove(c.pawn, c.key);
            break;
        case AbilityAction::Fly:
            levitate_->steer(c.pawn, c.x, c.y, c.z, c.open);  // sent all the time: nothing to say when it has just come down
            break;
        case AbilityAction::Land:
            levitate_->land(c.pawn);
            break;
        case AbilityAction::Mark:
            ok = spells_->mark(c.pawn, c.target, why);
            break;
        case AbilityAction::Spare:
            if (c.key != "buildings") {
                spares_->friends = c.open;
            }
            if (c.key != "friends") {
                spares_->built = c.open;
            }
            break;
        case AbilityAction::Drag:
            abilities_->drag(c.pawn, c.open, c.x, c.y, c.z);
            break;
    }
    if (!ok) {
        commandFailed(id, why);
    }
}

void Sim::writeAbilities(Snapshot& out) const {
    const entt::registry& reg = things_->registry();
    out.abilities.clear();
    out.flung.clear();
    out.grips.clear();
    out.freeMana = abilities_->freeMana;
    out.noAbilityWait = abilities_->noWait;
    out.foesCast = abilities_->foesCast;
    out.everyoneGuards = abilities_->allGuard;
    out.spareFriends = spares_->friends;
    out.spareBuilt = spares_->built;
    for (const auto& [pawn, s] : abilities_->states()) {
        AbilityView view;
        view.pawn = pawn;
        view.mana = s.mana;
        view.manaMost = abilities_->rules().manaMost;
        view.focus = s.focus;
        view.focusMost = abilities_->rules().focusMost;
        for (const AbilityDef& a : abilities_->abilities()) {
            const auto known = s.known.find(a.defName);
            if (known == s.known.end()) {
                continue;
            }
            AbilityView::One one;
            one.def = a.def;
            one.name = a.defName;
            one.label = a.label;
            one.description = a.description;
            one.slot = a.slot;
            one.mana = abilities_->freeMana ? 0.0f : a.mana;
            one.range = a.range;
            one.cooldownLeft = static_cast<float>(known->second) / kMindSimSteps;
            const auto from = s.cooldownFrom.find(a.defName);
            one.cooldownFrom = from != s.cooldownFrom.end() ? static_cast<float>(from->second) / kMindSimSteps : 0.0f;
            one.focus = abilities_->freeMana ? 0.0f : a.focus;
            one.martial = abilityMartial(a.kind);
            one.charges = abilities_->chargesLeft(pawn, a);
            one.chargesMost = a.charges;
            one.ready = one.charges > 0 && s.mana >= one.mana && s.focus >= one.focus;
            view.known.push_back(std::move(one));
        }
        for (const auto& granted : s.granted) {
            view.granted.push_back(granted.first);
        }
        out.abilities.push_back(std::move(view));
    }
    martial_->write(out.martial);
    for (const FlungBody& b : flung_->bodies()) {
        if (!reg.valid(b.thing)) {
            continue;
        }
        FlungView view;
        view.thing = b.thing;
        view.def = reg.get<Thing>(b.thing).def;
        const MadeOf* made = reg.try_get<MadeOf>(b.thing);
        view.stuff = made != nullptr ? made->stuff : DefId{};
        const StackCount* stack = reg.try_get<StackCount>(b.thing);
        view.count = stack != nullptr ? stack->count : 1;
        view.x = b.x;
        view.y = b.y;
        view.z = b.z;
        view.vx = b.vx;
        view.vy = b.vy;
        view.vz = b.vz;
        view.qw = b.qw;
        view.qx = b.qx;
        view.qy = b.qy;
        view.qz = b.qz;
        view.wx = b.wx;
        view.wy = b.wy;
        view.wz = b.wz;
        view.hx = b.hx;
        view.hy = b.hy;
        view.hz = b.hz;
        view.kg = b.kg;
        view.held = b.held;
        out.flung.push_back(view);
    }
    for (const MindGrip& g : abilities_->grips()) {
        const AbilityDef* a = abilities_->find(g.ability);
        if (a == nullptr) {
            continue;
        }
        MindGripView view;
        view.caster = g.caster;
        view.what = g.what;
        view.ability = a->def;
        view.person = g.person;
        view.phase = static_cast<uint8_t>(g.phase);
        const float strain = static_cast<float>(a->strainLight) + static_cast<float>(a->strainHeavy - a->strainLight) * std::clamp(g.kg / a->maxKg, 0.0f, 1.0f);
        const float whole = g.phase == GripPhase::Strain ? strain : static_cast<float>(std::max(1, a->windUp));
        view.phaseT = g.phase == GripPhase::Strain || g.phase == GripPhase::Wind ? std::clamp(static_cast<float>(g.step) / whole, 0.0f, 1.0f) : 0.0f;
        view.holdLeft = static_cast<float>(g.holdLeft) / kMindSimSteps;
        view.holdMost = static_cast<float>(g.holdMost) / kMindSimSteps;
        view.kg = g.kg;
        if (const FlungBody* b = flung_->find(g.what)) {
            view.half = std::max(b->hx, std::max(b->hy, b->hz));
            view.x = b->x;
            view.y = b->y;
            view.z = b->z;
        } else {
            view.half = g.person ? 0.75f * std::cbrt(g.kg / 70.0f) : 0.35f;
            view.x = g.x;
            view.y = g.y;
            view.z = g.z;
        }
        view.vx = g.vx;
        view.vy = g.vy;
        view.vz = g.vz;
        view.drag = g.drag;
        view.placed = g.placed;
        view.dragSpeed = abilities_->dragSpeedOf(*a, g.kg);
        view.throwSpeed = abilities_->throwSpeedOf(*a, g.kg);
        out.grips.push_back(view);
    }
}

}  // namespace colony
