#include "ColonySim/GunFlash.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace colony {
namespace draw {

namespace {

constexpr float kRifleFlashCm = 30.0f;
// Metres of the wall the light is set for, and how much light a grey (30%) wall throws back.
constexpr float kFlashWallMetres = 2.5f;
constexpr float kFlashWallAlbedo = 0.3f;
constexpr float kFlashPi = 3.14159265f;

bool flashNamed(const std::string& name, const char* part) { return name.find(part) != std::string::npos; }

void flashTint(GunFlashLook& look, float r, float g, float b) {
    look.kind = FlashKind::Energy;
    look.r = r;
    look.g = g;
    look.b = b;
}

void flashSize(GunFlashLook& look, float cm) {
    look.sizeCm = std::clamp(cm, 8.0f, 450.0f);
    look.light = std::clamp(look.sizeCm / kRifleFlashCm, 0.3f, 6.0f);
}

}  // namespace

GunFlashLook powderFlash(float sizeCm) {
    GunFlashLook look;
    flashSize(look, sizeCm);
    return look;
}

GunFlashLook gunFlashOf(const DefDatabase& defs, DefId gun, bool friendly) {
    if (!gun.valid() || gun.value >= defs.size()) {
        return powderFlash(kRifleFlashCm);
    }
    const Def& def = defs.get(gun);
    if (def.has("throw") || def.text("hold.style") == "Hold_Bow") {
        GunFlashLook none;
        none.kind = FlashKind::None;
        none.sizeCm = 0.0f;
        none.light = 0.0f;
        return none;
    }
    const std::string shot = def.text("verbs.0.defaultProjectile");
    const Def* round = shot.empty() ? nullptr : defs.find("Projectiles", shot);
    float cm = kRifleFlashCm;
    if (round != nullptr) {
        const float damage = static_cast<float>(round->number("projectile.damageAmountBase"));
        // Metres a step (damage and speed as tuned, x0.5 and x3); a beam's near instant speed counts as a fast bullet's.
        const float speed = std::min(static_cast<float>(round->number("projectile.speed")), 12.0f);
        const float punch = static_cast<float>(round->number("projectile.stoppingPower"));
        if (round->has("explosion")) {
            cm = std::clamp(34.0f + 12.0f * static_cast<float>(round->number("explosion.radius", 1.0)), 40.0f, 120.0f);
        } else if (damage > 0.0f && speed > 0.0f) {
            cm = std::clamp(std::sqrt(damage * speed * 20.0f) * (1.0f + 0.17f * punch), 16.0f, 110.0f);
        }
    }
    GunFlashLook look = powderFlash(static_cast<float>(def.number("visual.muzzleFlashCm", cm)));
    const std::string& name = def.defName();
    if (flashNamed(shot, "Laser") || flashNamed(name, "Laser")) {
        friendly ? flashTint(look, 0.25f, 1.0f, 0.35f) : flashTint(look, 1.0f, 0.15f, 0.1f);
    } else if (def.flag("visual.beam.hot")) {
        flashTint(look, 1.0f, 0.38f, 0.12f);
    } else if (def.flag("visual.plasma") || flashNamed(shot, "Charge") || flashNamed(name, "Charge") || flashNamed(name, "Pulse") ||
               flashNamed(name, "Plasma") || flashNamed(shot, "Magnet")) {
        flashTint(look, 0.45f, 0.78f, 1.0f);
    }
    if (def.flag("visual.suppressed")) {
        look.sizeCm *= 0.35f;
        look.light *= 0.06f;
    }
    return look;
}

float flashCandelas(const GunFlashLook& look, float ev100) {
    const float ev = std::clamp(ev100, -4.0f, 17.0f);
    const float grey = 0.18f * 1.2f * std::pow(2.0f, ev);  // what the camera shows as mid grey, cd/m2
    const float share = std::clamp(1.2f * std::pow(2.0f, -0.4f * (ev - 10.0f)), 0.3f, 4.0f);
    return look.light * share * grey * kFlashPi / kFlashWallAlbedo * kFlashWallMetres * kFlashWallMetres;
}

float flashReach(const GunFlashLook& look) { return std::clamp(6.0f + 6.0f * look.light, 4.0f, 24.0f); }

float flashStrength(float age, int drawn) {
    const float left = 1.0f - std::max(age, 0.0f) / kFlashSeconds;
    const float fade = left > 0.0f ? left * left : 0.0f;
    if (drawn <= 0) {
        return 1.0f;
    }
    return drawn < kFlashFrames ? std::max(fade, 0.45f) : fade;
}

int pickFlashLight(const std::vector<FlashSlot>& slots, uint32_t shooter, float distance) {
    int dark = -1;
    int farthest = -1;
    for (size_t i = 0; i < slots.size(); ++i) {
        const FlashSlot& slot = slots[i];
        if (shooter != 0 && slot.shooter == shooter) {
            return static_cast<int>(i);
        }
        if (!slot.lit) {
            dark = dark < 0 ? static_cast<int>(i) : dark;
        } else if (farthest < 0 || slot.distance > slots[static_cast<size_t>(farthest)].distance) {
            farthest = static_cast<int>(i);
        }
    }
    if (dark >= 0) {
        return dark;
    }
    return farthest >= 0 && slots[static_cast<size_t>(farthest)].distance > distance ? farthest : -1;
}

}  // namespace draw
}  // namespace colony
