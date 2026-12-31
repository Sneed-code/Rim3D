#pragma once

#include "ColonySim/Entity.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace colony {

// A dimensional door (sneed 2026-12-30, docs/design/abilities.md "Dimensional door"): two balls of air that are the same place. Whatever
// comes in at the side of one goes on from the same side of the other, the way it was going, and walks out of the far side. Looked at from
// anywhere a ball shows what is round the other one, seen the same way: so it is a round window from every side. This is the
// geometry alone, the same for the sim, the screen and the films.

struct PortalEnd {
    float x = 0.0f, y = 0.0f, z = 0.0f;  // the middle of the ball, z metres above sea level
    int level = 0;                       // of the floor under it
};

struct PortalPair {
    uint32_t id = 0;
    Entity caster = kNoEntity;
    PortalEnd end[2];   // the one in front of the caster, and the one far off
    float radius = 1.5f;
    int age = 0;        // steps
    int life = 240;
    std::vector<Entity> within;  // who is inside one of them and stays on this side until they are out again, sorted
};

// Something went through: whoever draws it must not glide it over the way between.
struct PortalPass {
    Entity what = kNoEntity;
    int64_t step = 0;
    int from = 0;       // which end it went in at
    float dx = 0.0f, dy = 0.0f, dz = 0.0f;  // how far that took it
};

namespace portal {

inline constexpr float kStepsASecond = 30.0f;
inline constexpr float kOpens = 0.4f;     // seconds from a pinhole to its full width; then it can be gone through (sneed)...
inline constexpr int kOpenSteps = 12;     // ...the same in steps
inline constexpr float kShuts = 0.35f;    // ...and draws shut at the end
inline constexpr float kPassable = 0.6f;  // closing, things still go through while it is this wide
inline constexpr float kSits = 0.9f;      // of its radius the middle of one that stands on the floor is over it

inline float smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// How wide it is of its full size, 0 to 1.
inline float openness(float seconds, float life) {
    if (seconds <= 0.0f || seconds >= life) {
        return 0.0f;
    }
    // Out of a pinhole, fastest at first.
    const float t = 1.0f - std::min(1.0f, seconds / kOpens);
    return std::min(1.0f - t * t * t, smooth((life - seconds) / kShuts));
}
inline float openness(const PortalPair& p) { return openness(static_cast<float>(p.age) / kStepsASecond, static_cast<float>(p.life) / kStepsASecond); }
inline bool passable(const PortalPair& p) { return p.age >= kOpenSteps && openness(p) >= kPassable; }
inline float radiusNow(const PortalPair& p) { return p.radius * openness(p); }
// Steps it can still be gone through.
inline int stepsLeft(const PortalPair& p) { return std::max(0, p.life - p.age - static_cast<int>(kShuts * kStepsASecond * 0.6f)); }

inline float away(const PortalEnd& e, float x, float y, float z) {
    const float dx = x - e.x, dy = y - e.y, dz = z - e.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// Where a straight stretch goes into the ball from outside, 0 to 1 along it; -1: it doesn't.
inline float enters(const PortalEnd& e, float radius, float x0, float y0, float z0, float x1, float y1, float z1) {
    const float ox = x0 - e.x, oy = y0 - e.y, oz = z0 - e.z;
    const float dx = x1 - x0, dy = y1 - y0, dz = z1 - z0;
    const float c = ox * ox + oy * oy + oz * oz - radius * radius;
    const float a = dx * dx + dy * dy + dz * dz;
    const float b = ox * dx + oy * dy + oz * dz;
    if (c <= 0.0f || a < 1.0e-12f || b >= 0.0f) {
        return -1.0f;
    }
    const float root = b * b - a * c;
    if (root <= 0.0f) {
        return -1.0f;
    }
    const float t = (-b - std::sqrt(root)) / a;
    return t <= 1.0f ? t : -1.0f;
}

}  // namespace portal

}  // namespace colony
