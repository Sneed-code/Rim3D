#pragma once

#include "ColonySim/BodyLife.h"

#include <algorithm>
#include <cmath>
#include <vector>

// What BodyLife.cpp and BodyLifePeople.cpp share.

namespace colony {

inline constexpr float kLifePi = 3.14159265f;
inline constexpr float kLifeDeg = 180.0f / kLifePi;

inline float lifeClamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
inline float lifeEase(float v) {
    const float t = lifeClamp01(v);
    return t * t * (3.0f - 2.0f * t);
}
// The share of the way to go in `seconds` with this time constant, the same at any frame rate.
inline float lifeFollow(float seconds, float constant) { return 1.0f - std::exp(-seconds / std::max(constant, 0.01f)); }
inline float lifeWrapDeg(float d) {
    d = std::fmod(d + 180.0f, 360.0f);
    return d < 0.0f ? d + 180.0f : d - 180.0f;
}

inline const BodyLifeBody* lifeBody(const std::vector<BodyLifeBody>& bodies, Entity id) {
    for (const BodyLifeBody& b : bodies) {
        if (b.id == id) return &b;
    }
    return nullptr;
}

// Open to others at all (not fighting, sneaking, fleeing or out of its mind), and busy with something, so that it hardly looks up.
bool lifeSociable(const ThingView& view);
bool lifeBusy(const ThingView& view);
// Nothing stands between them.
bool lifeSees(const Sim& sim, const BodyLifeBody& me, const ThingView& view, const BodyLifeBody& them, const ThingView& other);

}  // namespace colony
