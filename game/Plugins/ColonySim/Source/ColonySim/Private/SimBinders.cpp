// The Sim's side of binders and resonance items (docs/design/binders.md, resonance.md): wiring, orders, and what Unreal sees.
#include "ColonySim/Animals.h"
#include "ColonySim/Binders.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Research.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/SpecialWork.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace colony {

void Sim::wireBinders() {
    binders_ = std::make_unique<BinderSystem>(*things_, *health_, *fighters_, *facilities_, *defs_, time_,
                                              splitMix64(settings_.seed ^ 0x62696E646572ULL));
    binders_->setFeralFaction([this]() { return raids_->factionId("Remnant"); });
    facilities_->setBinders([this]() { return binders_->bandwidth(); },
                            [this](Entity machine, MechOrder colony, Entity leader) { return binders_->orderFor(machine, colony, leader); },
                            [this]() { binders_->clearOrders(); });
    special_ = std::make_unique<SpecialWork>(*things_, map_, *health_, *jobs_, *defs_, time_, *resonance_, *binders_, *facilities_);
    jobs_->setSpecial(special_.get());
    facilities_->setSensitivity([this](Entity pawn) { return resonance_->sensitivity(pawn); });
    SpecialWork::Links links;
    links.foeInSight = [this](Entity user, float metres) {
        const entt::registry& reg = things_->registry();
        const Position& at = reg.get<Position>(user);
        Entity best = kNoEntity;
        float bestM = metres;
        for (const auto [foe, health, pos] : reg.view<const Health, const Position>().each()) {
            const float d = std::hypot(pos.x - at.x, pos.y - at.y);
            if (health.dead || pos.level != at.level || d > bestM || (d == bestM && best != kNoEntity && foe > best) || killSideOf(foe) != KillSide::Enemy ||
                health_->incapacitated(foe) || defs_->get(reg.get<Thing>(foe).def).flag("race.mechanical") || defs_->get(reg.get<Thing>(foe).def).flag("race.monster") || ResonanceSystem::frenzied(reg, foe) ||
                resonance_->sensitivity(foe) <= 0.0f || !resonance_->sees(user, foe)) {
                continue;
            }
            best = foe;
            bestM = d;
        }
        return best;
    };
    links.rageAnimals = [this](bool apply) {
        std::vector<Entity> wild;
        for (const auto [animal, state, health] : things_->registry().view<const Animal, const Health>().each()) {
            if (state.wild && state.temper == AnimalTemper::Calm && !health.dead) {
                wild.push_back(animal);
            }
        }
        std::sort(wild.begin(), wild.end());
        return !apply ? static_cast<int>(wild.size())
                      : static_cast<int>(std::count_if(wild.begin(), wild.end(), [this](Entity animal) { return animals_->enrage(animal, AnimalTemper::Manhunter, kNoEntity); }));
    };
    links.researching = [this]() {
        const ResearchProject* project = research_->find(research_->current());
        return project != nullptr ? defs_->get(project->def).label() : std::string();
    };
    links.finishResearch = [this](Entity user) {
        if (const ResearchProject* project = research_->find(research_->current())) {
            research_->addProgress(research_->cost(*project), user, events_);
        }
    };
    special_->setLinks(std::move(links));
    // The douse power: every fire in the square round the cell, and whoever burns there.
    resonance_->setDouse([this](CellPos cell, float radius) {
        const int r = static_cast<int>(radius);
        for (int y = cell.y - r; y <= cell.y + r; ++y) {
            for (int x = cell.x - r; x <= cell.x + r; ++x) {
                const CellPos c{x, y, cell.level};
                if (map_.inBounds(c) && fire_->burning(c)) {
                    fire_->extinguish(c, 1000.0f, "doused");
                }
            }
        }
        std::vector<Entity> wet;
        for (const auto [pawn, posture, pos] : things_->registry().view<const Posture, const Position>().each()) {
            const CellPos at = cellOf(pos);
            if (at.level == cell.level && std::abs(at.x - cell.x) <= r && std::abs(at.y - cell.y) <= r && fire_->pawnBurning(pawn)) {
                wet.push_back(pawn);
            }
        }
        std::sort(wet.begin(), wet.end());
        for (const Entity pawn : wet) {
            fire_->putOutPawn(pawn);
        }
    });
}

bool Sim::orderSpecial(const Command& command, uint64_t id) {
    std::string error;
    if (const auto* special = std::get_if<SpecialOrderCommand>(&command)) {
        if (special->pawn != kNoEntity && mentalBreaks_->active(special->pawn)) {
            commandFailed(id, "that colonist is in a mental break");
        } else if (!special_->order(special->pawn, special->action, special->target, error)) {
            commandFailed(id, error);
        }
        return true;
    }
    // Drafting a worker machine takes it off its work to stand guard, undrafting sends it back; a war machine is always on duty.
    if (const auto* draft = std::get_if<DraftCommand>(&command); draft != nullptr && binders_->isMachine(draft->pawn)) {
        if (!facilities_->worksAt(draft->pawn)) {
            commandFailed(id, "that machine is always on duty");
        } else if (!binders_->setOrder(draft->pawn, draft->drafted ? "guard" : "all", error)) {
            commandFailed(id, error);
        }
        return true;
    }
    // A move or attack order to a machine of ours: refused while it is out of control, else its own order from now on.
    if (const auto* move = std::get_if<MoveOrderCommand>(&command)) {
        if (!binders_->commanded(move->pawn, true, move->cell, error)) {
            commandFailed(id, error);
            return true;
        }
    } else if (const auto* attack = std::get_if<AttackOrderCommand>(&command)) {
        if (!binders_->commanded(attack->pawn, false, CellPos{}, error)) {
            commandFailed(id, error);
            return true;
        }
    }
    return false;
}

void Sim::viewBinders(Snapshot& out) const {
    const entt::registry& reg = things_->registry();
    out.binders = BinderView{};
    for (const Entity pawn : reg.view<const Binder>()) {
        if (binders_->isBinder(pawn)) {
            out.binders.binders.push_back(pawn);
        }
    }
    std::sort(out.binders.binders.begin(), out.binders.binders.end());
    out.binders.bandwidth = facilities_->bandwidth();
    out.binders.used = facilities_->bandwidthUsed();
    for (const Entity m : facilities_->machines()) {
        const ColonyMech& c = reg.get<ColonyMech>(m);
        const MachineMind* mind = reg.try_get<MachineMind>(m);
        MachineView view;
        view.machine = m;
        view.energy = c.energy;
        view.own = mind != nullptr && mind->own > 0;
        view.order = view.own ? static_cast<uint8_t>(mind->own - 1) : static_cast<uint8_t>(binders_->orderFor(m, facilities_->mechOrder(), kNoEntity));
        view.charging = c.charging;
        view.dormant = c.dormant;
        view.controlled = binders_->controlled(m);
        view.damaged = binders_->damageOf(m) > 0.0f;
        view.bandwidth = std::max(1, static_cast<int>(defs_->get(reg.get<Thing>(m).def).integer("race.bandwidth", 1)));
        out.binders.machines.push_back(view);
    }
}

}  // namespace colony
