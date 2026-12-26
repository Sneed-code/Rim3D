#include "ColonySim/ClimbOut.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>

namespace colony::climb {

namespace {

struct ClimbKey {
    float u, ahead, rise, pitch, roll;
};

// It comes to rest at every key: that is what makes pulls of it. Between them it moves as fast as it can.
constexpr ClimbKey kClimbKeys[] = {
    {0.00f, -1.00f, -1.00f, 60.0f, 0.0f},  {0.15f, -1.00f, -0.78f, 58.0f, 9.0f},  {0.24f, -0.98f, -0.68f, 58.0f, -8.0f},
    {0.38f, -0.84f, -0.36f, 46.0f, 5.0f},  {0.45f, -0.86f, -0.41f, 50.0f, 7.0f},  {0.59f, -0.46f, -0.08f, 22.0f, -6.0f},
    {0.65f, -0.45f, -0.12f, 24.0f, -3.0f}, {0.82f, 0.02f, 0.05f, -8.0f, 3.0f},    {0.92f, 0.01f, -0.01f, 2.5f, -1.0f},
    {1.00f, 0.00f, 0.00f, 0.0f, 0.0f},
};

float climbEase(float t) { return t * t * (3.0f - 2.0f * t); }

}  // namespace

Body bodyAt(float u, bool floats) {
    u = std::clamp(u, 0.0f, 1.0f);
    if (floats) {
        // Slowly at first, as if the dark held on to it, then free of it, a little too high, and down to where it hovers.
        const float t = climbEase(std::clamp((u - 0.05f) / 0.80f, 0.0f, 1.0f));
        Body out;
        out.rise = t * t - 1.0f + 0.10f * std::sin(3.14159265f * std::clamp((u - 0.60f) / 0.40f, 0.0f, 1.0f)) * t;
        out.ahead = climbEase(std::clamp((u - 0.50f) / 0.50f, 0.0f, 1.0f)) - 1.0f;
        out.pitchDeg = 38.0f * (1.0f - climbEase(std::clamp((u - 0.35f) / 0.55f, 0.0f, 1.0f)));
        return out;
    }
    size_t i = 0;
    while (i + 2 < std::size(kClimbKeys) && u > kClimbKeys[i + 1].u) {
        ++i;
    }
    const ClimbKey& a = kClimbKeys[i];
    const ClimbKey& b = kClimbKeys[i + 1];
    const float t = climbEase((u - a.u) / (b.u - a.u));
    return {a.ahead + (b.ahead - a.ahead) * t, a.rise + (b.rise - a.rise) * t, a.pitch + (b.pitch - a.pitch) * t, a.roll + (b.roll - a.roll) * t};
}

float turnAt(float u) { return -140.0f * (1.0f - climbEase(std::clamp((u - 0.10f) / 0.80f, 0.0f, 1.0f))); }

Leg legAt(float u, float row, bool right) {
    row = std::clamp(row, 0.0f, 1.0f);
    const float late = right ? 0.07f : 0.0f;
    // The front pair catches the edge at once; the rest come over it as the body does, front to back.
    const float catches = row < 0.01f ? 0.13f + late : 0.38f + 0.26f * row + late;
    const float reach = 0.12f;
    const float stands = 0.72f + 0.11f * row + late;
    const float stride = 0.11f;
    if (u < catches - reach) {
        return {};
    }
    if (u < catches) {
        return {Leg::At::Reaches, (u - catches + reach) / reach};
    }
    if (u < stands - stride) {
        return {Leg::At::Holds, 0.0f};
    }
    if (u < stands) {
        return {Leg::At::Steps, (u - stands + stride) / stride};
    }
    return {Leg::At::Stands, 1.0f};
}

}  // namespace colony::climb
