// A pawn's bag (docs/design/inventory.md): InventoryCommand takes items into Gear::inventory and drops them.
#include "ColonySim/Apparel.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace colony {

namespace {

constexpr float kInventoryReachSq = 2.0f * 2.0f + 0.01f;  // within 2 cells (metres) of the pawn

}  // namespace

// Puts `count` (0 for all) of `item`, lying on the map, into the pawn's bag, as much as fits under its carry capacity;
// the same def already in the bag takes it on. The caller has checked reach. False, with the reason, if none fits.
bool Sim::takeIntoBag(Entity pawn, Entity item, int count, std::string& error) {
    entt::registry& reg = things_->registry();
    const DefId def = reg.get<Thing>(item).def;
    const StackCount* stack = reg.try_get<StackCount>(item);
    const int have = stack != nullptr ? stack->count : 1;
    const int wanted = count == 0 ? have : std::min(count, have);
    // As many as fit under the carry capacity next to everything else it carries.
    const double room = jobs_->carryCapacity(pawn) - jobs_->loadMass(pawn);
    const double each = std::max(jobs_->massFor(pawn, def), 1e-9);
    const int fits = room <= 0.0 ? 0 : static_cast<int>(std::floor(room / each + 1e-9));
    const int take = std::min(wanted, fits);
    if (take <= 0) {
        error = "that is too heavy: the pawn can't carry any more";
        return false;
    }
    Entity taken = item;
    if (take < have) {
        taken = things_->splitOff(item, take);
        if (taken == kNoEntity) {
            error = "that stack can't be split";
            return false;
        }
    } else {
        jobs_->forget(item);
        things_->despawn(item);
    }
    Gear& gear = reg.get_or_emplace<Gear>(pawn);
    // The same def already in the bag takes it on, as far as a stack goes.
    for (const Entity mine : gear.inventory) {
        if (!reg.valid(mine) || reg.get<Thing>(mine).def != def || !reg.all_of<StackCount>(mine) ||
            !reg.all_of<StackCount>(taken)) {
            continue;
        }
        const int limit = jobs_->stackLimit(def);
        const int join = std::min(reg.get<StackCount>(taken).count, limit - reg.get<StackCount>(mine).count);
        if (join <= 0) {
            continue;
        }
        things_->addToStack(mine, taken, join);
        reg.get<StackCount>(taken).count -= join;
        if (reg.get<StackCount>(taken).count <= 0) {
            things_->destroy(taken);
            taken = kNoEntity;
            break;
        }
    }
    if (taken != kNoEntity) {
        gear.inventory.push_back(taken);
        reg.emplace_or_replace<EquippedBy>(taken, EquippedBy{pawn});
    }
    return true;
}

bool Sim::lootCore(Entity pawn, Entity wreck, std::string& error) {
    entt::registry& reg = things_->registry();
    if (!things_->spawned(pawn) || !reg.all_of<PlayerControl>(pawn)) {
        error = "that pawn isn't under direct control";
        return false;
    }
    if (health_->incapacitated(pawn)) {
        error = "that colonist is downed or dead";
        return false;
    }
    DefId core;
    if (!pawnCarrier_->canLootCore(pawn, wreck, core, error)) {
        return false;
    }
    const Entity item = things_->spawn(core, cellOf(reg.get<Position>(pawn)));
    if (item == kNoEntity) {
        error = "there is no room for its core";
        return false;
    }
    reg.emplace_or_replace<CoreTaken>(wreck);
    std::string full;
    if (!takeIntoBag(pawn, item, 0, full)) {
        // Too heavy for the bag next to the rest: it lies at the pawn's feet to haul.
    }
    return true;
}

// The player's colonist picks resources up by walking past them (sneed 2026-11-17, docs/design/inventory.md "Picking up
// resources"): every few game seconds, each resource stack lying within reach that isn't in storage, owned or about to
// be taken by another colonist goes into its bag, as much as fits. Silent when it doesn't fit.
void Sim::autoPickUp() {
    const float radius = jobs_->autoPickUpRadius();
    if (radius <= 0.0f || time_.steps % jobs_->autoPickUpEvery() != 0) {
        return;
    }
    entt::registry& reg = things_->registry();
    std::vector<Entity> players;
    for (const Entity pawn : reg.view<PlayerControl, Position>()) {
        players.push_back(pawn);
    }
    std::sort(players.begin(), players.end());
    for (const Entity pawn : players) {
        if (!health_->tracks(pawn) || health_->incapacitated(pawn) || reg.get<Health>(pawn).dead) {
            continue;
        }
        const Position at = reg.get<Position>(pawn);
        const CellPos here = cellOf(at);
        std::vector<Entity> near;
        const int reach = static_cast<int>(std::ceil(radius));
        for (int dy = -reach; dy <= reach; ++dy) {
            for (int dx = -reach; dx <= reach; ++dx) {
                const CellPos cell{here.x + dx, here.y + dy, here.level};
                if (!map_.inBounds(cell)) {
                    continue;
                }
                for (const Entity item : things_->itemsAt(cell)) {
                    near.push_back(item);
                }
            }
        }
        std::sort(near.begin(), near.end());
        for (const Entity item : near) {
            if (!reg.valid(item) || !things_->spawned(item) || reg.all_of<EquippedBy>(item) ||
                !jobs_->autoPicksUp(reg.get<Thing>(item).def) || jobs_->storedPriority(item) != StoragePriority::Unstored ||
                jobs_->reservedByOther(JobTarget{item, CellPos{}}, pawn)) {
                continue;
            }
            const Position& there = reg.get<Position>(item);
            const float dx = there.x - at.x;
            const float dy = there.y - at.y;
            if (dx * dx + dy * dy > radius * radius) {
                continue;
            }
            std::string error;
            takeIntoBag(pawn, item, 0, error);
        }
    }
}

void Sim::applyInventoryCommand(const InventoryCommand& command, uint64_t id) {
    entt::registry& reg = things_->registry();
    const Entity pawn = command.pawn;
    if (!reg.valid(pawn) || !reg.all_of<Thing>(pawn) || reg.get<Thing>(pawn).category != ThingCategory::Pawn ||
        !health_->tracks(pawn)) {
        commandFailed(id, "that is not a pawn with a body");
        return;
    }
    if (reg.get<Health>(pawn).dead) {
        commandFailed(id, "that pawn is dead");
        return;
    }
    if (command.count < 0) {
        commandFailed(id, "the count can't be below 0");
        return;
    }
    const Position* at = reg.try_get<Position>(pawn);
    if (at == nullptr) {
        commandFailed(id, "that pawn isn't on the map");
        return;
    }

    if (command.action == "Take") {
        if (health_->incapacitated(pawn)) {
            commandFailed(id, "that pawn is down");
            return;
        }
        const Entity item = command.item;
        if (!reg.valid(item) || !reg.all_of<Thing>(item) || reg.get<Thing>(item).category != ThingCategory::Item ||
            !things_->spawned(item)) {
            commandFailed(id, "that is not an item lying on the map");
            return;
        }
        if (reg.all_of<EquippedBy>(item)) {
            commandFailed(id, "someone has that");
            return;
        }
        const Position& there = reg.get<Position>(item);
        const float dx = there.x - at->x;
        const float dy = there.y - at->y;
        if (cellOf(there).level != cellOf(*at).level || dx * dx + dy * dy > kInventoryReachSq) {
            commandFailed(id, "that is too far away to pick up");
            return;
        }
        std::string error;
        if (!takeIntoBag(pawn, item, command.count, error)) {
            commandFailed(id, error);
        }
        return;
    }

    if (command.action == "Drop" || command.action == "DropAll") {
        Gear* gear = reg.try_get<Gear>(pawn);
        std::vector<Entity> items;
        if (command.action == "DropAll") {
            if (gear != nullptr) {
                items = gear->inventory;
            }
        } else {
            if (gear == nullptr || std::find(gear->inventory.begin(), gear->inventory.end(), command.item) == gear->inventory.end()) {
                commandFailed(id, "that item is not in the pawn's bag");
                return;
            }
            Entity item = command.item;
            const StackCount* stack = reg.try_get<StackCount>(item);
            const int have = stack != nullptr ? stack->count : 1;
            if (command.count > 0 && command.count < have) {
                // Part of the stack: the part dropped is split off; the rest stays in the bag.
                const Entity part = things_->splitOff(item, command.count);
                if (part == kNoEntity) {
                    commandFailed(id, "that stack can't be split");
                    return;
                }
                if (!things_->spawnAt(part, cellOf(*at))) {
                    things_->addToStack(item, part, command.count);
                    things_->destroy(part);
                    commandFailed(id, "there is no room to drop it here");
                }
                return;
            }
            items.push_back(item);
        }
        for (const Entity item : items) {
            combat_->unequip(pawn, item);
        }
        return;
    }

    // The inventory window (sneed 2026-11-30: manage the bag and the outfit with the mouse): put on what is in the bag
    // (apparel, or a weapon into the hands; what it replaces drops where the pawn stands), or take a worn piece off into
    // the bag ("Stow") or onto the ground ("TakeOff").
    if (command.action == "Wear" || command.action == "Stow" || command.action == "TakeOff") {
        if (health_->incapacitated(pawn)) {
            commandFailed(id, "that pawn is down");
            return;
        }
        std::string error;
        const bool done = command.action == "Wear"   ? apparel_->wearFromBag(pawn, command.item, error)
                          : command.action == "Stow" ? apparel_->stow(pawn, command.item, error)
                                                     : apparel_->takeOff(pawn, command.item, error);
        if (!done) {
            commandFailed(id, error.empty() ? std::string("that can't be done") : error);
        }
        return;
    }

    // The Workshop page (docs/design/workshop-screen.md): whatever the pawn has on it, a worn piece, a weapon in hand or on
    // the body or a thing in the bag, straight onto the ground where it stands, so the bench can have it.
    if (command.action == "PutDown") {
        const Gear* gear = reg.try_get<Gear>(pawn);
        const bool worn = gear != nullptr && std::find(gear->apparel.begin(), gear->apparel.end(), command.item) != gear->apparel.end();
        std::string error;
        if (worn ? !apparel_->takeOff(pawn, command.item, error) : !combat_->unequip(pawn, command.item)) {
            commandFailed(id, error.empty() ? std::string("that pawn doesn't have that on it") : error);
        }
        return;
    }

    // Dual wielding (sneed 2026-12-08): a one-handed melee weapon in the bag or on the belt into the left hand, or out of it.
    if (command.action == "OffHand" || command.action == "OffHandClear") {
        if (command.action == "OffHand" && health_->incapacitated(pawn)) {
            commandFailed(id, "that pawn is down");
            return;
        }
        std::string error;
        if (!combat_->setOffhand(pawn, command.action == "OffHand" ? command.item : kNoEntity, error)) {
            commandFailed(id, error);
        }
        return;
    }

    commandFailed(id, "no inventory action '" + command.action + "' (Take, Drop, DropAll, Wear, Stow, TakeOff, PutDown, OffHand, OffHandClear)");
}

}  // namespace colony
