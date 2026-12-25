#pragma once

// The one rule for every gun's muzzle flash (docs/design/gun-flash.md): what a gun shows when it fires, how bright its light
// is for the camera's exposure, how long it lasts, and which of the few real lights a shot gets. Cosmetic only, never sim
// state: it lives in the sim plugin so it builds and is tested without Unreal. Drawn by UGunFlashSubsystem.

#include <cstddef>
#include <cstdint>
#include <vector>

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"

namespace colony {
namespace draw {

enum class FlashKind : uint8_t {
    None,    // nothing burns or glows: bows, thrown spears
    Powder,  // burning gas: a tongue of fire
    Energy,  // charge, pulse, laser and magnet weapons: a burst of their own colour
};

struct GunFlashLook {
    FlashKind kind = FlashKind::Powder;
    float sizeCm = 30.0f;  // the flash's length; a rifle's is about 30
    float light = 1.0f;    // its light against a rifle's
    float r = 1.0f;        // the light's colour (and an energy flash's own)
    float g = 0.64f;
    float b = 0.3f;
};

// A powder flash of this size. For guns without a def of their own (a ship's battery).
COLONY_API GunFlashLook powderFlash(float sizeCm);

// The flash of a gun def (kind Things). The size follows the round: its damage, speed and punch; an explosive shell's follows
// its blast. `visual.muzzleFlashCm` overrides it, `visual.suppressed` leaves a spark of it. `friendly` turns lasers green.
// An invalid `gun` gives a rifle's.
COLONY_API GunFlashLook gunFlashOf(const DefDatabase& defs, DefId gun, bool friendly);

// The light's peak in candelas for a camera exposed at `ev100`. A camera set for daylight hides a real flash's 2,500 cd
// even in a dim room, and one set for the night burns out in it, so the light follows the camera: on a grey wall 2.5 m away
// it is a little over mid grey in a dim room, up to four times that at night, and a third of it in full sun.
COLONY_API float flashCandelas(const GunFlashLook& look, float ev100);

// How far the light reaches, metres.
COLONY_API float flashReach(const GunFlashLook& look);

// Every flash is drawn in at least this many frames, however slow they come.
constexpr int kFlashFrames = 2;
constexpr float kFlashSeconds = 0.06f;

// The light's share of its peak `age` real seconds after the shot, when `drawn` frames have shown it so far; 0 = over.
COLONY_API float flashStrength(float age, int drawn);

// One of the few real lights, as it stands.
struct FlashSlot {
    uint32_t shooter = 0;
    bool lit = false;
    float distance = 0.0f;  // from the camera, metres
};

// Which light a new shot gets: the shooter's own (a machine gun needs one, not one a bullet), else a dark one, else the
// farthest from the camera if this shot is nearer. -1: none, only the flash itself is drawn. `shooter` 0 is nobody known.
COLONY_API int pickFlashLight(const std::vector<FlashSlot>& slots, uint32_t shooter, float distance);

}  // namespace draw
}  // namespace colony
