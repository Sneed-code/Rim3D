// Ammo for launchers and the grenade belt, the Sim's side (docs/design/launcher-ammo.md): one rule for a crate of shells,
// a crate of rockets and a box of grenades, whoever picks them up.
#include "ColonySim/Combat.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <string>
#include <vector>

namespace colony {

bool Sim::isAmmo(DefId item) const {
    return explosives_->isThrown(item) || (item.valid() && defs_->get(item).has("ammoItem"));
}

int Sim::ammoRoom(Entity pawn, DefId item) const {
    return explosives_->isThrown(item) ? explosives_->room(pawn) : combat_->ammoMissing(pawn, item);
}

std::vector<DefId> Sim::ammoWanted(Entity pawn) const {
    std::vector<DefId> out = combat_->ammoWanted(pawn);
    if (explosives_->room(pawn) > 0) {
        // Grenades of the kinds still on its belt, and of the kind it threw last.
        for (const BeltStack& stack : explosives_->stacks(pawn)) {
            out.push_back(stack.item);
        }
        const Thrower* thrower = things_->registry().try_get<Thrower>(pawn);
        if (thrower != nullptr && explosives_->isThrown(thrower->item) && std::find(out.begin(), out.end(), thrower->item) == out.end()) {
            out.push_back(thrower->item);
        }
    }
    return out;
}

bool Sim::takeAmmo(Entity pawn, Entity item, std::string& why) {
    entt::registry& reg = things_->registry();
    if (!reg.valid(item) || !reg.all_of<Thing>(item)) {
        why = "that is gone";
        return false;
    }
    if (explosives_->isThrown(reg.get<Thing>(item).def)) {
        return explosives_->take(pawn, item, &why);
    }
    if (!combat_->loadAmmo(pawn, item, &why)) {
        return false;
    }
    if (combat_->magazineSize(pawn) > 0 && combat_->roundsLeft(pawn) <= 0) {
        combat_->reload(pawn);  // the tube was empty: the first ones go in at once
    }
    return true;
}

}  // namespace colony
