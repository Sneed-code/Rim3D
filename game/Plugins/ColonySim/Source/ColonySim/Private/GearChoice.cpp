// Weapon kinds for the per-pawn weapon rules (docs/design/gear-choice.md).
#include "ColonySim/GearChoice.h"

#include "ColonySim/Defs.h"

#include <algorithm>
#include <cctype>

namespace colony {

namespace {
const char* const kGearChoiceKindNames[kWeaponKindCount] = {"Pistol", "Smg",   "Rifle",  "Shotgun", "Sniper", "Heavy",
                                                            "Launcher", "Bow", "Thrown", "Blade",   "Blunt",  "Spear"};

bool gearChoiceHas(const std::string& text, const char* word) {
    return text.find(word) != std::string::npos;
}
}  // namespace

const char* weaponKindName(WeaponKind kind) {
    const int i = static_cast<int>(kind);
    return i >= 0 && i < kWeaponKindCount ? kGearChoiceKindNames[i] : "Rifle";
}

bool weaponKindFromName(const std::string& name, WeaponKind& out) {
    for (int i = 0; i < kWeaponKindCount; ++i) {
        if (name == kGearChoiceKindNames[i]) {
            out = static_cast<WeaponKind>(i);
            return true;
        }
    }
    return false;
}

// The def's own `weaponKind`, else its name: guns are "Gun_...", melee weapons have `tools` and no gun.
WeaponKind weaponKindOf(const Def& def) {
    WeaponKind kind = WeaponKind::Rifle;
    if (weaponKindFromName(def.text("weaponKind"), kind)) {
        return kind;
    }
    std::string name = def.defName();
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const bool gun = name.rfind("gun_", 0) == 0;
    if (!gun) {
        if (gearChoiceHas(name, "spear") || gearChoiceHas(name, "pike")) {
            return WeaponKind::Spear;
        }
        if (gearChoiceHas(name, "club") || gearChoiceHas(name, "mace") || gearChoiceHas(name, "hammer")) {
            return WeaponKind::Blunt;
        }
        return WeaponKind::Blade;
    }
    if (gearChoiceHas(name, "bow")) {
        return WeaponKind::Bow;
    }
    if (gearChoiceHas(name, "pila") || gearChoiceHas(name, "javelin")) {
        return WeaponKind::Thrown;
    }
    if (gearChoiceHas(name, "shotgun")) {
        return WeaponKind::Shotgun;
    }
    if (gearChoiceHas(name, "sniper") || gearChoiceHas(name, "chargelance")) {
        return WeaponKind::Sniper;
    }
    if (gearChoiceHas(name, "smg")) {
        return WeaponKind::Smg;
    }
    if (gearChoiceHas(name, "pistol") || gearChoiceHas(name, "revolver")) {
        return WeaponKind::Pistol;
    }
    if (gearChoiceHas(name, "launcher") || gearChoiceHas(name, "rocket") || gearChoiceHas(name, "cannon") ||
        gearChoiceHas(name, "mortar") || gearChoiceHas(name, "missile")) {
        return WeaponKind::Launcher;
    }
    if (gearChoiceHas(name, "lmg") || gearChoiceHas(name, "minigun") || gearChoiceHas(name, "blaster") ||
        gearChoiceHas(name, "flame") || gearChoiceHas(name, "incinerator")) {
        return WeaponKind::Heavy;
    }
    return WeaponKind::Rifle;
}

}  // namespace colony
