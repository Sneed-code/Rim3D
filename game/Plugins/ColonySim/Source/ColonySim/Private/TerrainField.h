#pragma once

#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace colony {

inline float terrainRamp(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

inline uint64_t terrainSeed(uint64_t seed, int x, int y) {
    return splitMix64(seed ^ (static_cast<uint64_t>(static_cast<uint32_t>(y)) << 32) ^ static_cast<uint32_t>(x));
}

inline float terrainNoise(uint64_t seed, int x, int y, float span) {
    const float u = static_cast<float>(x) / span;
    const float v = static_cast<float>(y) / span;
    const int a = static_cast<int>(u);
    const int b = static_cast<int>(v);
    const auto sample = [&](int i, int j) { return static_cast<float>(terrainSeed(seed, i, j) >> 40) / 16777216.0f; };
    const float t = terrainRamp(u - static_cast<float>(a));
    return std::lerp(std::lerp(sample(a, b), sample(a + 1, b), t), std::lerp(sample(a, b + 1), sample(a + 1, b + 1), t),
                     terrainRamp(v - static_cast<float>(b)));
}

} // namespace colony
