// Time stop (sneed 2026-12-28, docs/design/abilities.md "Time stop"): for five seconds the world stands still for everybody but the
// caster. They walk, shoot, throw and cast on; whatever leaves their hands flies until it strikes something, and what it starts there
// (a blast, a fire, somebody thrown down) waits like all the rest until time runs again.
//
// The world's own clock (GameTime::steps) waits too, so nothing measured by it has to know: no fuse burns down, no wound bleeds, no
// raid comes nearer. GameTime::held counts the steps it waited. The caster's own times are kept by the same clock, so they are put
// back by a step for each step it waits (shiftOwnClock).
#include "ColonySim/Abilities.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Events.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Frost.h"
#include "ColonySim/Gait.h"
#include "ColonySim/Health.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Souls.h"
#include "ColonySim/Spells.h"
#include "ColonySim/TakeCover.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include "MovementSystem.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace colony {

namespace {

Event timeStopEvent(const TimeStopState& t, DefId ability, const char* what, float amount) {
    Event e;
    e.type = EventType::Spell;
    e.thing = t.caster;
    e.def = ability;
    e.x = t.x;
    e.y = t.y;
    e.z = t.z;
    e.cell = CellPos{static_cast<int>(std::floor(t.x)), static_cast<int>(std::floor(t.y)), t.level};
    e.amount = amount;
    e.message = what;
    return e;
}

}  // namespace

void Sim::setUpTimeStop() {
    spells_->setTimeStop([this](const SpellCast& cast, const SpellNumbers& n) {
        timeStop_ = TimeStopState{};
        timeStop_.asked = true;  // once this step is over: everybody has had it whole
        timeStop_.caster = cast.caster;
        timeStop_.life = std::max(1, n.life);
        timeStop_.ability = cast.ability;
        timeStop_.level = cast.level;
        combat_->aimPoint(cast.caster, timeStop_.x, timeStop_.y, timeStop_.z);
    });
}

void Sim::openTimeStop() {
    timeStop_.asked = false;
    if (things_->stopped()) {
        timeStop_.life = 0;
        return;  // it stands still already, on another map of ours
    }
    things_->stopFor(timeStop_.caster);
    // What they hold up with their mind comes along.
    for (const MindGrip& g : abilities_->grips()) {
        if (g.caster == timeStop_.caster) {
            things_->loosen(g.what);
        }
    }
    events_.push_back(timeStopEvent(timeStop_, defs_->idOf("Abilities", timeStop_.ability), "stop", static_cast<float>(timeStop_.life) / static_cast<float>(kStepsPerRealSecondAt1x)));
}

void Sim::timeRunsOn(const char* why) {
    things_->runOn();
    timeStop_.age = 0;
    timeStop_.life = 0;
    if (const Position* at = things_->registry().valid(timeStop_.caster) ? things_->registry().try_get<Position>(timeStop_.caster) : nullptr) {
        timeStop_.x = at->x;
        timeStop_.y = at->y;
        timeStop_.level = at->level;
        timeStop_.z = map_.heightAt(at->x, at->y, Map::footLevel(at->level)) + 1.0f;
    }
    events_.push_back(timeStopEvent(timeStop_, defs_->idOf("Abilities", timeStop_.ability), "runs", 0.0f));
    events_.back().count = std::string_view(why) == "over" ? 0 : 1;
}

bool Sim::stoppedElsewhere() const {
    return std::any_of(otherMaps_.begin(), otherMaps_.end(), [](const OtherMap& m) { return m.sim->things_->stopped() && m.sim->things_->freed() != kNoEntity; });
}

// Orders that move a body at once: not one for whom time stands still.
bool Sim::standsStill(const Command& command) const {
    Entity moved = kNoEntity;
    if (const auto* move = std::get_if<DirectMoveCommand>(&command)) {
        moved = move->pawn;
    } else if (const auto* jump = std::get_if<JumpCommand>(&command)) {
        moved = jump->pawn;
    } else if (const auto* roll = std::get_if<DodgeRollCommand>(&command)) {
        moved = roll->pawn;
    } else if (const auto* climb = std::get_if<ClimbCommand>(&command)) {
        moved = climb->pawn;
    } else {
        return false;
    }
    return things_->still(moved);
}

// Everything about them that is told in the world's clock goes on by a step while that clock waits.
void Sim::shiftOwnClock(Entity pawn, int by) {
    entt::registry& reg = things_->registry();
    const auto back = [by](int64_t& at) {
        if (at > 1 || (at == 1 && by > 0)) {  // 0: never
            at += by;
        }
    };
    if (Melee* m = reg.try_get<Melee>(pawn)) {
        for (int64_t* at : {&m->reactAt, &m->blockFrom, &m->blockUntil, &m->guardFrom, &m->guardBrokenUntil, &m->noDefendUntil, &m->guardWaitFrom, &m->nextRollAt,
                            &m->nextFootworkAt, &m->footworkUntil, &m->engagedAt, &m->focusSeenAt, &m->focusTriedAt, &m->finisherFrom, &m->endedAt,
                            &m->stunUntil, &m->counterUntil, &m->rollEndsAt, &m->openUntil, &m->attackAfter, &m->critImmuneUntil, &m->impaleStaggerAt,
                            &m->impaleResumeAt, &m->thrustReadyAt, &m->lightAt, &m->dodgeWindowFrom, &m->parry.from, &m->parry.until, &m->parry.again,
                            &m->parry.planAt, &m->parry.metAt}) {
            back(*at);
        }
    }
    if (Stamina* s = reg.try_get<Stamina>(pawn)) {
        back(s->lastUse);
    }
    if (PoiseMeter* p = reg.try_get<PoiseMeter>(pawn)) {
        back(p->lastHit);
        back(p->lastBreak);
        back(p->knockdownImmuneUntil);
        back(p->immuneUntil);
    }
    // When a climb or a jump began is its name too (the drawn body tells a new one by it), and the snapshot sets only a time stop's right.
    if (Traverse* t = by < 0 ? reg.try_get<Traverse>(pawn) : nullptr) {
        back(t->started);
    }
    if (Hang* h = by < 0 ? reg.try_get<Hang>(pawn) : nullptr) {
        back(h->started);
    }
    if (GaitState* g = reg.try_get<GaitState>(pawn)) {
        back(g->breathUntil);
    }
}

// The hitstop of melee blows (docs/design/hitstop.md): whoever stood still in this step loses none of their own time, then those
// this step's blows met begin to. Last in the step: both have had it whole.
void Sim::stepHitStop() {
    if (!things_->struck().empty()) {
        things_->stepStruck([this](Entity pawn) { shiftOwnClock(pawn, 1); });
    }
    melee_->takeHolds(hitHolds_);
    for (const HitHold& h : hitHolds_) {
        if (things_->spawned(h.who)) {
            things_->holdStill(h.who, h.steps, melee_->hitStopRules().restSteps);
        }
    }
}

// stepOnce while time stands still, after the commands. The same systems in the same order, each for the caster and what is theirs
// alone (Things::still); all else is left out.
void Sim::stepStill() {
    entt::registry& reg = things_->registry();
    const Entity who = things_->freed();
    if (who != kNoEntity) {
        if (reg.valid(who) && reg.all_of<PlayerControl>(who) && health_->incapacitated(who)) {
            reg.remove<PlayerControl>(who);
        }
        const size_t eventsBefore = events_.size();
        movement_->setOnly(who);
        movement_->step(reg, map_);  // up a ladder, and the doors they walk up to
        movement_->setOnly(kNoEntity);
        parkour_->step(time_.steps);
        levitate_->step();
        abilities_->step(rng_);
        spells_->step(rng_);
        thrown_->step(rng_);
        flung_->step(rng_);
        gaitStep();
        coverTaker_->step();
        pawnCarrier_->step();
        autoPickUp();
        melee_->step();
        combat_->step(rng_);
        melee_->faceFocus();
        explosives_->step(rng_);
        resonance_->step();
        frost_->step(eventsBefore);
        talents_->step();
        if (reg.valid(who)) {
            shiftOwnClock(who, -1);
        }
    }
    bool elsewhere = false;
    for (OtherMap& m : otherMaps_) {
        if (who == kNoEntity && m.sim->things_->stopped() && m.sim->things_->freed() != kNoEntity) {
            m.sim->stepOnce(false, 0);
            elsewhere = elsewhere || m.sim->things_->stopped();
        } else {
            ++m.sim->time_.held;
        }
    }
    health_->settlePending();
    refreshAllies();
    refreshTerrainDress();
    // Whoever goes by the step's events (loot, fire, crews that hear a shot, letters) gets them when the world goes on.
    heldEvents_.insert(heldEvents_.end(), events_.begin(), events_.end());
    ++time_.held;
    if (who == kNoEntity) {
        if (!elsewhere) {
            things_->runOn();
        }
        return;
    }
    ++timeStop_.age;
    // Without somebody to act in it the world would stand still for nothing.
    const bool there = things_->spawned(who) && reg.all_of<PlayerControl>(who) && !health_->incapacitated(who);
    if (timeStop_.age >= timeStop_.life || !there) {
        timeRunsOn(there ? "over" : "broken");
    }
}

void Sim::writeTimeStop(Snapshot& out) const {
    out.held = time_.held;
    out.timeStop.on = things_->stopped();
    out.timeStop.caster = things_->freed();
    out.timeStop.age = timeStop_.age;
    out.timeStop.life = timeStop_.life;
    out.timeStop.x = timeStop_.x;
    out.timeStop.y = timeStop_.y;
    out.timeStop.z = timeStop_.z;
    out.timeStop.level = timeStop_.level;
    out.timeStop.loosed = things_->loosed();
}

}  // namespace colony
