#pragma once

#include "ColonySim/Entity.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace colony {

// The pull of a singularity (docs/design/abilities.md "Singularity"): one formula, asked by the sim for what comes loose, by Unreal
// for what bends, leans, flies and is drawn, and by the films. Plain arithmetic and square roots only.

// One of them. Every field is saved.
struct GravityWell {
    uint32_t id = 0;
    Entity caster = kNoEntity;        // it lets them be
    float x = 0.0f, y = 0.0f, z = 0.0f;  // its middle, metres, z above sea level
    float floor = 0.0f;               // of the ground under it
    int level = 0;
    float reach = 14.0f;              // metres to where nothing is felt any more
    float peak = 46.0f;               // metres a second each second, right by it
    float core = 0.55f;               // half as wide as the black of it
    float spin = 1.0f;                // which way what falls in goes round
    int age = 0;                      // steps
    int life = 240;
    uint32_t seed = 1;
};

struct GravityPull {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float size() const { return std::sqrt(x * x + y * y + z * z); }
};

namespace gravity {

inline constexpr float kStepsASecond = 30.0f;
inline constexpr float kHalf = 4.5f;       // metres at which half the pull is left (the edge taken off too)
inline constexpr float kInside = 0.8f;     // nearer than this it eases off, so what is in it stays
inline constexpr float kOpens = 0.45f;     // seconds to its full pull
inline constexpr float kShuts = 0.5f;      // the last seconds: it draws together and pulls hardest
inline constexpr float kSqueeze = 1.45f;

// 0 to about 1.45: how hard it pulls at that age (seconds) of its life.
inline float strength(float seconds, float life) {
    if (seconds <= 0.0f || seconds >= life) {
        return 0.0f;
    }
    const float in = std::min(1.0f, seconds / kOpens);
    const float end = std::clamp((seconds - (life - kShuts)) / kShuts, 0.0f, 1.0f);
    return in * in * (3.0f - 2.0f * in) * (1.0f + (kSqueeze - 1.0f) * end * end);
}

inline float strength(const GravityWell& w) { return strength(static_cast<float>(w.age) / kStepsASecond, static_cast<float>(w.life) / kStepsASecond); }

// The pull `r` metres from its middle at full strength.
inline float fall(const GravityWell& w, float r) {
    if (r >= w.reach) {
        return 0.0f;
    }
    const float s = r / kHalf;
    const float t = r / w.reach;
    return w.peak / (1.0f + s * s) * (1.0f - t * t) * std::min(1.0f, r / kInside);
}

// The pull at a point, at `strong` of its strength.
inline GravityPull pullAt(const GravityWell& w, float strong, float x, float y, float z) {
    GravityPull p;
    const float dx = w.x - x, dy = w.y - y, dz = w.z - z;
    const float r = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (r < 1.0e-3f || r >= w.reach || strong <= 0.0f) {
        return p;
    }
    const float a = strong * fall(w, r) / r;
    p.x = dx * a;
    p.y = dy * a;
    p.z = dz * a;
    return p;
}

inline GravityPull pullAt(const GravityWell& w, float x, float y, float z) { return pullAt(w, strength(w), x, y, z); }

// How far out it still pulls that hard at full strength, metres. 0: nowhere.
inline float reachOf(const GravityWell& w, float pull) {
    float lo = kInside, hi = w.reach;
    if (fall(w, lo) < pull) {
        return 0.0f;
    }
    for (int i = 0; i < 14; ++i) {
        const float mid = 0.5f * (lo + hi);
        (fall(w, mid) >= pull ? lo : hi) = mid;
    }
    return lo;
}

// Heavy things are drawn in more slowly: they feel all of it up to `fullKg`, a quarter of it at sixteen times that.
inline float shareOf(float kg, float fullKg) { return kg <= fullKg ? 1.0f : std::sqrt(fullKg / kg); }

// What it does to the way of something that falls in: the pull, and close by it is swept round and slowed, so it circles the black
// instead of shooting through. `v` metres a second, changed for `dt` seconds.
inline void draw(const GravityWell& w, float strong, float share, float x, float y, float z, float dt, float& vx, float& vy, float& vz) {
    const GravityPull p = pullAt(w, strong * share, x, y, z);
    vx += p.x * dt;
    vy += p.y * dt;
    vz += p.z * dt;
    const float dx = x - w.x, dy = y - w.y, dz = z - w.z;
    const float r = std::sqrt(dx * dx + dy * dy + dz * dz);
    constexpr float kSwirl = 4.0f;
    if (r > kSwirl || strong <= 0.0f) {
        return;
    }
    const float near = (1.0f - r / kSwirl) * std::min(1.0f, strong) * share;
    const float flat = std::max(0.25f, std::sqrt(dx * dx + dy * dy));
    const float round = 8.0f * w.spin * std::min(1.0f, flat / 0.6f);
    const float hold = std::min(1.0f, 5.0f * near * dt);
    vx += (-dy / flat * round - vx) * hold;
    vy += (dx / flat * round - vy) * hold;
    vz += (0.0f - vz) * hold;
}

// ---- What stands and only bends (drawn, never decided) ----------------------------------------------------------------

struct Bend {
    float x = 0.0f, y = 0.0f, z = 0.0f;  // metres it is off its place
};

// How far a point of something that is fixed to the ground at `foot` leans to it. `soft`: how near its end each metre a second each second
// brings it (GravitySystem::softOf: 1 over the pull that breaks it). `limber`: metres its head goes just before it does. The foot stays; the
// higher the farther; it groans and trembles as it nears its end. The same for a whole wall, a stone of it, a roof or a pole, and for two
// that touch, so nothing gapes. `strong` below 0: it springs back past where it stood.
inline Bend bendAt(const GravityWell& w, float strong, float soft, float limber, float x, float y, float z, float foot, float seconds) {
    Bend b;
    const float up = std::max(0.0f, z - foot);
    if (up <= 0.0f || soft <= 0.0f || strong == 0.0f) {
        return b;
    }
    const float dx = w.x - x, dy = w.y - y, dz = w.z - (foot + 1.5f);
    const float r = std::max(0.3f, std::sqrt(dx * dx + dy * dy + dz * dz));
    const float s = std::clamp(soft * strong * fall(w, r), -1.15f, 1.15f);
    const float h = std::min(up / 3.0f, 2.0f);
    const float lever = h * h * (1.6f - 0.6f * std::min(h, 1.0f));  // stiff at the foot, as a post in the ground bends
    // It gives a little and springs back, slowly; and close to breaking it shakes.
    const float phase = x * 0.7f + y * 0.9f;
    const float sway = 1.0f + 0.10f * std::sin(seconds * 2.9f + phase * 0.35f) + 0.05f * std::sin(seconds * 5.3f + phase);
    const float shake = s * s * (0.012f * std::sin(seconds * 47.0f + phase * 2.3f) + 0.007f * std::sin(seconds * 61.0f + phase * 3.1f + 1.7f));
    const float by = limber * lever * s * sway + shake * std::min(h, 1.0f);
    b.x = dx / r * by;
    b.y = dy / r * by;
    b.z = std::clamp((w.z - z) / r, -0.35f, 0.35f) * by * 0.5f;
    return b;
}

// The same for a stiff piece that goes from `low` to `high`: how far its middle moves and how it tilts (metres a metre).
struct Lean {
    Bend by;
    float tiltX = 0.0f, tiltY = 0.0f;
};
inline Lean leanOf(const GravityWell& w, float strong, float soft, float limber, float x, float y, float low, float high, float foot, float seconds) {
    const float long1 = std::max(0.1f, high - low), middle = 0.5f * (low + high);
    const Bend a = bendAt(w, strong, soft, limber, x, y, middle - 0.5f * long1, foot, seconds);
    const Bend b = bendAt(w, strong, soft, limber, x, y, middle + 0.5f * long1, foot, seconds);
    Lean l;
    l.by = Bend{0.5f * (a.x + b.x), 0.5f * (a.y + b.y), 0.5f * (a.z + b.z)};
    l.tiltX = (b.x - a.x) / long1;
    l.tiltY = (b.y - a.y) / long1;
    return l;
}

// How strongly what was bent is still pulled `seconds` after it let go: it springs back, past where it stood, and comes to rest.
inline float recoil(float seconds) { return seconds < 0.0f || seconds > 1.6f ? 0.0f : kSqueeze * std::exp(-3.6f * seconds) * std::cos(17.0f * seconds); }

// How it goes, only to be looked at, `seconds` after it shut (it pulls no more): it falls in on itself and flares, and the dust it
// held thins out more slowly.
struct Going {
    float strong = 0.0f;  // as strength()
    float dust = 0.0f;    // 1: all of it still there
    float heat = 1.0f;
};
inline constexpr float kFades = 1.3f;
inline Going going(float seconds) {
    if (seconds < 0.0f || seconds >= kFades) {
        return {};
    }
    const float in = std::min(1.0f, seconds / 0.24f);
    const float out = 1.0f - seconds / kFades;
    return {kSqueeze * (1.0f - in * in), out * out, in < 1.0f ? 1.0f + 1.6f * in : 0.0f};
}

}  // namespace gravity
}  // namespace colony
