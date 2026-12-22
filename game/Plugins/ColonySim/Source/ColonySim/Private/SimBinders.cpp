// The Sim's side of binders and resonance items (docs/design/binders.md, resonance.md): wiring, orders, and what Unreal sees.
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
#include "ColonySim/Resonance.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/SpecialWork.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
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
