#pragma once

// What a colonist picks up and keeps for itself (docs/design/gear-choice.md, sneed 2026-12-07): weapons by the
// pawn's skill and the weapon's damage per second, locks on weapons the player chose, which kinds of weapon a pawn
// may use, and whether it tends its own wounds. Plain data; the job system acts on it.

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/WeaponSlot.h"

#include <cstdint>
#include <string>

namespace colony {

class Def;

// The kinds of weapon a pawn may be allowed (a bit each). A def may name its own in `weaponKind`; otherwise its
// name says (weaponKindOf).
enum class WeaponKind : uint8_t {
    Pistol,
    Smg,
    Rifle,
    Shotgun,
    Sniper,
    Heavy,     // machine guns, flamers
    Launcher,  // grenades, rockets
    Bow,
    Thrown,    // pila
    Blade,
    Blunt,
    Spear,
};
constexpr int kWeaponKindCount = 12;
constexpr uint32_t kAllWeaponKinds = (1u << kWeaponKindCount) - 1u;

COLONY_API WeaponKind weaponKindOf(const Def& def);
COLONY_API const char* weaponKindName(WeaponKind kind);
// "Pistol" -> Pistol; false if no kind has that name.
COLONY_API bool weaponKindFromName(const std::string& name, WeaponKind& out);

// On a colonist the player has given choices (absent: all weapons allowed, nothing locked, tends itself).
struct GearChoice {
    uint8_t lockedSlots = 0;           // a bit per WeaponSlot: the AI never changes what is in that slot (empty stays empty)
    uint32_t weaponKinds = kAllWeaponKinds;  // a bit per WeaponKind the pawn may pick up
    bool selfTend = true;              // tends its own wounds (sneed 2026-12-07: on by default)

    bool locked(WeaponSlot slot) const { return (lockedSlots & (1u << static_cast<unsigned>(slot))) != 0; }
    bool allows(WeaponKind kind) const { return (weaponKinds & (1u << static_cast<unsigned>(kind))) != 0; }
    bool isDefault() const { return lockedSlots == 0 && weaponKinds == kAllWeaponKinds && selfTend; }
};

// Hidden ownership of a piece of apparel (sneed 2026-12-07): stripped from a living pawn of another side, only that
// pawn may wear it until it joins the colony (or dies); then anyone may. Whoever puts it on owns it next.
struct ApparelOwner {
    Entity pawn = kNoEntity;
};

// What a GearChoiceCommand does.
enum class GearChoiceAction : uint8_t {
    LockWeapon,      // keep what is in `slot` (or keep it empty)
    UnlockWeapon,    // let the AI choose for `slot` again
    ReturnWeapon,    // put down what is in `slot` (it gets hauled to a stockpile) and keep the slot empty
    WeaponKinds,     // `value`: the WeaponKind bits the pawn may pick up
    SelfTend,        // `value` 1: tends its own wounds, 0: waits for a doctor
    OutfitUpgrades,  // `value`: outfit id; `flags` bit 0: change for better quality, bit 1: for better material
};
constexpr int kGearChoiceActionCount = 6;

}  // namespace colony
