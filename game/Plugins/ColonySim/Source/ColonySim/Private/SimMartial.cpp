// Martial arts, the one pushing rule and the master menu, the Sim's side (docs/design/martial-arts.md, pushing.md, ability-tuning.md).
#include "ColonySim/Blizzard.h"
#include "ColonySim/Executions.h"
#include "ColonySim/FrostNova.h"
#include "ColonySim/Waves.h"
#include "ColonySim/Abilities.h"
#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Roots.h"
#include "ColonySim/Rifts.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Dread.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Cyclone.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Frost.h"
#include "ColonySim/Gravity.h"
#include "ColonySim/Health.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Map.h"
#include "ColonySim/Martial.h"
#include "ColonySim/Meteors.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Push.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Roots.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Surge.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <memory>
#include <vector>

namespace colony {

void Sim::setUpMartial() {
    spares_ = std::make_unique<Spares>(*things_, map_);
    spares_->setSide([this](Entity pawn) { return things_->exists(pawn) && fighters_->sideOf(pawn) == kPlayerFaction; });
    spares_->setFriend([this](Entity by, Entity one) {
        if (fighters_->foes(by, one) || melee_->focusOf(by) == one) {
            return false;
        }
        // People who are no enemies, and the player's own animals and machines. Game is game.
        return fighters_->sideOf(one) == kPlayerFaction || things_->registry().all_of<PawnLooks>(one);
    });
    combat_->setSpares(spares_.get());
    fire_->setSpares(spares_.get());
    spells_->setSpares(spares_.get());
    frost_->setSpares(spares_.get());
    blizzards_->setSpares(spares_.get());
    nova_->setSpares(spares_.get());
    cyclones_->setSpares(spares_.get());
    gravity_->setSpares(spares_.get());
    surge_->setSpares(spares_.get());
    waves_->setSpares(spares_.get());
    meteors_->setSpares(spares_.get());
    abilityTuning_ = std::make_unique<AbilityTuning>(*defs_);
    push_ = std::make_unique<PushSystem>(*things_, map_, *combat_, *health_, *melee_, *thrown_, *flung_, *defs_);
    push_->setUnseat([this](Entity pawn) { riding_->throwOff(pawn); });
    spells_->setShove([this](Entity by, Entity met, float kg, float speed, float dx, float dy) {
        const Position* at = things_->registry().try_get<Position>(met);
        if (at != nullptr && combat_->guards(met, at->x - dx, at->y - dy)) {
            return;  // it breaks on the guard they hold up
        }
        push_->pawn(by, PushMover{kg, speed, 1.0f}, met, dx, dy);
    });
    waves_->setPush(push_.get());
    martial_ = std::make_unique<MartialSystem>(*things_, map_, *combat_, *health_, *melee_, *parkour_, *flung_, *abilities_, *push_, *defs_, time_);
    martial_->setEventLog(&events_);
    martial_->setFoes([this](Entity pawn, Entity other) { return fighters_->foes(pawn, other); });
    martial_->setSpares(spares_.get());
    martial_->setSurge(surge_.get());
    martial_->setHeld([this](Entity pawn) {
        return parkour_->busy(pawn) || pawnCarrier_->busy(pawn) || pawnCarrier_->carrying(pawn) != kNoEntity || melee_->finisherOf(pawn) != nullptr ||
               things_->registry().any_of<Executioner, ExecutionVictim>(pawn);
    });
    melee_->setMoveArmour([this](Entity pawn) {
        const MartialMove* m = martial_->moveOf(pawn);
        return m != nullptr && m->phase != MartialPhase::End;
    });
    // Flurry and guard (sneed 2026-12-31).
    martial_->setLegsHeld([this](Entity pawn) {
        const Frozen* ice = things_->registry().try_get<Frozen>(pawn);
        return roots_->find(pawn) != nullptr && ice == nullptr;
    });
    combat_->setSteady([this](Entity pawn) { return martial_->steady(pawn); });
    combat_->setGuardTest([this](Entity pawn, float amount, const HitFrom& from) { return martial_->pastGuard(pawn, amount, from.x, from.y); });
    melee_->setOwnFacing([this](Entity pawn) { return martial_->turnsItself(pawn); });
    fighters_->setBusy([this](Entity pawn) { return martial_->turnsItself(pawn); });
}

void Sim::tuneAbilities(const std::vector<AbilityTune>& set) {
    if (!abilityTuning_->set(set)) {
        return;
    }
    const TunedDefs defs(*defs_, *abilityTuning_);
    abilities_->readNumbers(defs);
    spells_->readNumbers(defs);
    frost_->readNumbers(defs);
    blizzards_->readNumbers(defs);
    nova_->readNumbers(defs);
    roots_->readNumbers(defs);
    surge_->readNumbers(defs);
    dread_->readNumbers(defs);
    roots_->readNumbers(defs);
    meteors_->readNumbers(defs);
    rifts_->readNumbers(defs);
    resonance_->readNumbers(defs);
    waves_->readNumbers(defs);
    levitate_->readNumbers(defs);
    gravity_->readNumbers(defs);
    cyclones_->readNumbers(defs);
    talents_->readNumbers(defs);
    push_->readNumbers(defs);
    martial_->readNumbers(defs);
    melee_->reloadParryRules(*defs_);
    if (const Def* parry = defs.find("Rules", "ParryRules"); parry != nullptr) {
        for (const auto& [path, value] : parry->numbers()) {
            if (const size_t end = path.rfind(".value"); end != std::string::npos) {
                melee_->setParryRule(path.substr(0, end), value);
            }
        }
    }
    melee_->reloadHitStopRules(*defs_);
    if (const Def* stop = defs.find("Rules", "HitStopRules"); stop != nullptr) {
        for (const auto& [path, value] : stop->numbers()) {
            if (const size_t end = path.rfind(".value"); end != std::string::npos) {
                melee_->setHitStopRule(path.substr(0, end), value);
            }
        }
    }
    for (const auto& known : talents_->states()) {
        if (things_->exists(known.first)) {
            health_->refresh(known.first);
        }
    }
}

}  // namespace colony
