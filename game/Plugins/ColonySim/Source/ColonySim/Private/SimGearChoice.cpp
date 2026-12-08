// What a colonist picks up and keeps, the Sim's side (docs/design/gear-choice.md, sneed 2026-12-07): the
// GearChoiceCommand's locks, put-backs, weapon kinds, self-tending and outfit upgrades.
#include "ColonySim/Apparel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/GearChoice.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <string>

namespace colony {

bool Sim::applyGearChoice(const GearChoiceCommand& choice, std::string& why) {
    if (choice.action == GearChoiceAction::OutfitUpgrades) {
        return apparel_->setUpgrades(choice.value, (choice.flags & 1u) != 0, (choice.flags & 2u) != 0, why);
    }
    entt::registry& reg = things_->registry();
    if (!reg.valid(choice.pawn) || !reg.all_of<Colonist, Position>(choice.pawn)) {
        why = "that is not a colonist on the map";
        return false;
    }
    GearChoice next = reg.all_of<GearChoice>(choice.pawn) ? reg.get<GearChoice>(choice.pawn) : GearChoice{};
    const uint8_t bit = static_cast<uint8_t>(1u << static_cast<unsigned>(choice.slot));
    switch (choice.action) {
        case GearChoiceAction::LockWeapon:
            next.lockedSlots = static_cast<uint8_t>(next.lockedSlots | bit);
            break;
        case GearChoiceAction::UnlockWeapon:
            next.lockedSlots = static_cast<uint8_t>(next.lockedSlots & ~bit);
            break;
        case GearChoiceAction::ReturnWeapon: {
            const Entity held = combat_->weaponIn(choice.pawn, choice.slot);
            if (held == kNoEntity) {
                why = "it carries nothing in that slot";
                return false;
            }
            if (!combat_->unequip(choice.pawn, held)) {
                why = "it couldn't put the weapon down";
                return false;
            }
            next.lockedSlots = static_cast<uint8_t>(next.lockedSlots | bit);  // it stays empty until unlocked
            break;
        }
        case GearChoiceAction::WeaponKinds:
            next.weaponKinds = choice.value & kAllWeaponKinds;
            break;
        case GearChoiceAction::SelfTend:
            next.selfTend = choice.value != 0;
            break;
        case GearChoiceAction::OutfitUpgrades:
            break;
    }
    if (next.isDefault()) {
        reg.remove<GearChoice>(choice.pawn);
    } else {
        reg.emplace_or_replace<GearChoice>(choice.pawn, next);
    }
    return true;
}

}  // namespace colony
