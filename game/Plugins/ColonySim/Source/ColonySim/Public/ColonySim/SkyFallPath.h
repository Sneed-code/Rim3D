#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace colony {

// How something that falls out of the sky looks on its way down (docs/design/mech-clusters.md "The fall"). Cosmetic only: the
// sim knows the step it strikes, this says where to draw it before that. One rule for a fortress's pieces, a machine, a raid's
// drop and a cargo pod; the heat on it comes from EntryHeat.h, fed with `speedMps` and `altitudeM`.
//
// The drawn path is a stretched one: a real entry takes minutes and starts a hundred kilometres off. It comes in on a slant,
// slowing as the thick air bites, and steepens; everything of one `group` comes from the same quarter of the sky, a few
// degrees apart, so a cluster reads as one volley of parallel streaks.
struct SkyFallPoint {
    float backM = 0.0f;      // metres still to go over the ground, towards (dirX, dirY) from where it strikes
    float upM = 0.0f;        // metres above the ground there
    float dirX = 1.0f;       // unit way over the ground it comes from
    float dirY = 0.0f;
    float speedMps = 0.0f;   // what the air feels: true entry speed and height, not the drawn ones
    float altitudeM = 0.0f;
};

inline constexpr float kSkyFallImpactMps = 85.0f;  // the drawn speed it strikes at

inline float skyFallHash(uint32_t v) {  // 0 to 1, the same everywhere
    v ^= v >> 16;
    v *= 0x7feb352dU;
    v ^= v >> 15;
    v *= 0x846ca68bU;
    v ^= v >> 16;
    return static_cast<float>(v & 0xFFFFFFU) / 16777215.0f;
}

inline SkyFallPoint skyFallAt(float secondsLeft, uint32_t group, uint32_t id) {
    SkyFallPoint p;
    const float t = std::max(0.0f, secondsLeft);
    // The way drawn still to go: steady near the ground, ever faster up high (drag).
    const float path = kSkyFallImpactMps * t + 2.6f * t * t * t;
    const float bearing = 6.2831853f * skyFallHash(group * 2654435761U + 17U) + 0.10f * (skyFallHash(id * 40503U + 3U) - 0.5f);
    p.dirX = std::cos(bearing);
    p.dirY = std::sin(bearing);
    // The slant: about 50 degrees up near the ground, flatter further out.
    const float slant = 0.95f - 0.035f * std::min(t, 8.0f) + 0.06f * (skyFallHash(id * 9973U + 5U) - 0.5f);
    p.upM = path * std::sin(slant);
    p.backM = path * std::cos(slant);
    // What the air feels: near orbital speed at 70 km eight seconds out; the fire goes out over the last three hundred metres drawn.
    const float f = std::clamp(t / 6.5f, 0.0f, 1.25f);
    p.speedMps = 180.0f + 6200.0f * f * f * (1.6f - 0.6f * f);
    p.altitudeM = 300.0f + 52000.0f * std::pow(f, 1.4f);
    return p;
}

}  // namespace colony
