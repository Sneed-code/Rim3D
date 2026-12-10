#pragma once
// The magnet gauntlets and the crash-landing pods (sneed 2026-12-09; docs/design/magnet-gauntlets.md,
// docs/design/crash-landing.md). Components and the plain physics numbers; Sim's SimMagnet.cpp runs them.

#include "ColonySim/Entity.h"
#include "ColonySim/Map.h"

#include <algorithm>
#include <cmath>

namespace colony {

// The gauntlets' physics (ours; sneed: "min weight 5 kg max 100 kg, 10 kg should be flung at 10 m/s, heavy objects
// slower, lighter faster"). Every fling gets the same energy, 500 J (a 10 kg thing at 10 m/s): v = sqrt(2E / m), so
// 5 kg leaves at 14 m/s and 100 kg at 3.2 m/s. Its blow goes with its momentum m v = sqrt(2 E m), 100 kg m/s for the
// 10 kg reference, and the projectile's damage is times momentum / 100.
inline constexpr float kMagnetMinKg = 5.0f;
inline constexpr float kMagnetMaxKg = 100.0f;
inline constexpr float kMagnetEnergyJ = 500.0f;
inline constexpr float kMagnetRefMomentum = 100.0f;
inline constexpr float kMagnetGrabReach = 10.0f;     // metres from the wearer to the thing it pulls in
inline constexpr float kMagnetAimSlack = 2.5f;       // the player's grab: the thing nearest the crosshair, at most this far off it
inline constexpr float kMagnetShockReach = 2.2f;     // metres: the shock at arm's reach
inline constexpr float kMagnetShockDamage = 12.0f;   // blunt, at arm's reach (a gun butt is 9)
inline constexpr int kMagnetStunSteps = 150;         // a machine's first shock stuns it 5 s; then it has adapted

// Metres per second a thing of `kg` leaves the gauntlets at.
inline float magnetLaunchSpeed(float kg) {
    return std::sqrt(2.0f * kMagnetEnergyJ / std::clamp(kg, kMagnetMinKg, kMagnetMaxKg));
}
// Its momentum (kg m/s) and the share of the projectile's damage that goes with it.
inline float magnetMomentum(float kg) {
    const float m = std::clamp(kg, kMagnetMinKg, kMagnetMaxKg);
    return m * magnetLaunchSpeed(m);
}
inline float magnetDamageFactor(float kg) { return magnetMomentum(kg) / kMagnetRefMomentum; }

// On a pawn holding a thing in its gauntlets' field: the item (off the map, like a bagged one) and its weight.
struct MagnetHold {
    Entity item = kNoEntity;
    float kg = 0.0f;
};

// On an item flying after a fling: its projectile, and where it last was (it comes down there when the projectile ends).
struct MagnetFlung {
    Entity projectile = kNoEntity;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    int level = 0;
    float kg = 0.0f;
    bool struckPawn = false;
};

// On a machine the gauntlets shocked once: it has adapted, and won't be stunned by them again (sneed: "only once then
// that mech adapts").
struct MagnetAdapted {};

// On a colonist still in its landing pod (crash-landing.md): no jobs, no orders, not in the colonist bar. It stands
// inside, in its seat, for `waitSteps` (its hatch blows kPodHatchSteps before the end), then walks `stepSteps` down the
// ramp to (exitX, exitY), the middle of the cell in front of the hatch, and is the player's.
struct InPod {
    Entity pod = kNoEntity;
    int waitSteps = 0;
    int stepSteps = 0;
    float exitX = 0.0f;
    float exitY = 0.0f;
};
inline constexpr int kPodStepOutSteps = 75;   // 2.5 s from the seat down the ramp and off its foot (a calm walk)
inline constexpr int kPodHatchSteps = 48;     // the hatch's own opening clip, 1.6 s
// The pod's footprint (sneed 2026-12-10: pods and ramps are solid, people walk down the ramp): 2 cells wide, 4 deep, the
// pod in the back half (its body's middle 1 m in) and the open ramp in the front half; the hatch faces +y. Pods stand in
// a row with 2 empty cells between them. Distances along the footprint from its back edge (metres).
inline constexpr int kPodWidthCells = 2;
inline constexpr int kPodDepthCells = 4;
inline constexpr int kPodGapCells = 2;
inline constexpr float kPodBodyCentre = 1.0f;
inline constexpr float kPodSeatAt = 1.3f;     // the seat inside, just in front of the middle
inline constexpr float kPodExitAt = 4.35f;    // off the ramp's foot, on the ground in front of the footprint
// The pod's floor stands this far over the ground (its 0.25 m floor, the pod sunk 0.12 m in its crater) and the ramp runs
// down from the hull (2.45 m before the exit) to the ground (0.75 m before it): how high a colonist walking out is drawn.
inline constexpr float kPodFloorLift = 0.13f;
inline float podLiftAt(float metresBeforeExit) {
    const float t = (metresBeforeExit - 0.75f) / 1.7f;
    return kPodFloorLift * (t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t));
}

// On a landing pod whose hatch has been blown (the building's `opened` look).
struct PodOpen {};

}  // namespace colony
