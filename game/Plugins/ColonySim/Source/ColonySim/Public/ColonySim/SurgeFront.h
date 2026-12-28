#pragma once

#include "ColonySim/Entity.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace colony {

// A front that runs out from somebody along the ground (docs/design/abilities.md "Shockwave", "Blast wave"): where it is at any moment and
// how much of it is left there. One formula, asked by the sim for whom it throws and by the screen and the films for what is seen.
// Plain C++. Metres, seconds.

enum class SurgeKind : uint8_t { Shock, Ring, Breath };  // bent air in a cone, fire all round, fire out of a mouth

struct SurgeShape {
    float reach = 26.0f;   // metres it goes
    float half = 34.0f;    // degrees to each side; 180: all round
    float speed = 62.0f;   // metres a second as it sets off...
    float slows = 0.45f;   // ...and the share of that at its reach
    float far = 0.22f;     // of its force is left there
    float full = 2.5f;     // metres in which it has all of it
};

namespace surge {

constexpr float kDegrees = 57.29578f;

// Metres out after so many seconds.
inline float frontAt(const SurgeShape& s, float seconds) {
    if (seconds <= 0.0f) {
        return 0.0f;
    }
    const float loses = std::max(0.001f, 1.0f - s.slows);
    return std::min(s.reach, s.reach / loses * (1.0f - std::exp(-s.speed * loses * seconds / s.reach)));
}

// When it is that far out.
inline float timeAt(const SurgeShape& s, float metres) {
    const float loses = std::max(0.001f, 1.0f - s.slows);
    const float left = std::max(1.0e-4f, 1.0f - std::clamp(metres, 0.0f, s.reach) * loses / s.reach);
    return -std::log(left) * s.reach / (s.speed * loses);
}

inline float speedAt(const SurgeShape& s, float metres) { return s.speed * (1.0f - (1.0f - s.slows) * std::clamp(metres / s.reach, 0.0f, 1.0f)); }

// How much of its force it has that far out, 1 to `far`: it spreads, so it goes quickly at first and slowly later.
inline float forceAt(const SurgeShape& s, float metres) {
    if (metres > s.reach) {
        return 0.0f;
    }
    const float u = std::clamp((metres - s.full) / std::max(0.1f, s.reach - s.full), 0.0f, 1.0f);
    const float k = 1.0f / std::max(0.01f, s.far) - 1.0f;
    return 1.0f / (1.0f + k * u);
}

// And off its middle line: all of it over most of the cone, nothing past its edge. (ax, ay): the way it goes, 1 long.
inline float sideAt(const SurgeShape& s, float ax, float ay, float dx, float dy) {
    if (s.half >= 179.0f) {
        return 1.0f;
    }
    const float d = std::sqrt(dx * dx + dy * dy);
    if (d < 0.35f) {
        return 1.0f;
    }
    const float off = std::acos(std::clamp((ax * dx + ay * dy) / d, -1.0f, 1.0f)) * kDegrees;
    const float u = std::clamp((s.half - off) / std::max(1.0f, 0.28f * s.half), 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}

}  // namespace surge

// One on its way, as it is drawn.
struct SurgeView {
    uint32_t id = 0;
    SurgeKind kind = SurgeKind::Shock;
    Entity caster = kNoEntity;
    float x = 0.0f, y = 0.0f, z = 0.0f;      // where it set off: at the foot, round the body, at the mouth
    float dx = 1.0f, dy = 0.0f, dz = 0.0f;   // the way it goes
    int level = 0;
    float age = 0.0f;       // seconds
    float seconds = 0.0f;   // how long it blows (the breath)
    bool blowing = false;
    float mouth = 0.0f, wide = 0.0f;  // the breath: half as wide as it comes out, and at its reach
    uint32_t seed = 0;
    SurgeShape shape;
};

}  // namespace colony
