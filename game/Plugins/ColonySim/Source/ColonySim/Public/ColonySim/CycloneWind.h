#pragma once

#include "ColonySim/Entity.h"

#include <cmath>
#include <cstdint>

namespace colony {

// The wind of a twister or a cyclone (docs/design/cyclone.md): one formula, asked by the sim for what breaks, by Unreal for what
// bends, flies and is drawn, and by the cloud previews. Plain arithmetic and square roots only, so it is the same on every machine.

enum class CycloneKind : uint8_t {
    Twister,  // a thin funnel: the wind falls off as one over the distance
    Cyclone,  // a wide storm with a calm eye: it falls off as one over the root of it
};

// One storm. Every field is saved.
struct CycloneStorm {
    uint32_t id = 0;
    CycloneKind kind = CycloneKind::Twister;
    float x = 0.0f, y = 0.0f;        // the middle of the eye, metres
    float dirX = 1.0f, dirY = 0.0f;  // the way it travels, unit
    float travel = 4.0f;             // metres a real second
    float core = 6.0f;               // metres from the middle to the hardest wind
    float outer = 30.0f;             // metres to where there is none left
    float peak = 55.0f;              // metres a second, the hardest wind, gusts apart
    float spin = 1.0f;               // 1 against the clock seen from above, -1 with it
    float strength = 0.0f;           // 0 to 1, how far it has grown
    int wait = 0;                    // steps until it sets off: people have been warned and it stands off the map
    int age = 0;                     // steps since
    int life = 600;                  // steps it lasts; a storm that crosses the map ends when it is past it
    int fade = 0;                    // steps it has been dying down, 0: it isn't
    bool crosses = false;            // it goes on until it has left the map
    bool weather = false;            // an event, not a spell: people take shelter from it, and the event list knows it
    Entity caster = kNoEntity;       // whose spell; its wind lets them be
    uint32_t seed = 1;
};

// The wind at a point, metres a second; `up` from the ground.
struct CycloneWind {
    float x = 0.0f, y = 0.0f, up = 0.0f;
    float speed() const { return std::sqrt(x * x + y * y); }
};

namespace cyclone {

inline constexpr float kStepsASecond = 30.0f;
inline constexpr float kAir = 0.6f;  // half the density of air: 0.6 v v is the pressure of a wind in pascals

// The share of the peak at `s` cores from the middle, for a storm that ends at `end` cores.
inline float profile(CycloneKind kind, float s, float end) {
    if (s <= 1.0f) {
        return s <= 0.0f ? 0.0f : s * s * (3.0f - 2.0f * s);  // calm in the eye, hardest on its wall
    }
    if (s >= end) {
        return 0.0f;
    }
    const float t = (s - 1.0f) / (end - 1.0f);
    const float fall = kind == CycloneKind::Twister ? 1.0f / s : 1.0f / std::sqrt(s);
    return fall * (1.0f - t * t);
}

inline float lattice(int x, int y, int z, uint32_t seed) {
    uint32_t h = seed ^ (static_cast<uint32_t>(x) * 0x9E3779B1u) ^ (static_cast<uint32_t>(y) * 0x85EBCA77u) ^ (static_cast<uint32_t>(z) * 0xC2B2AE3Du);
    h = (h ^ (h >> 15)) * 0x2C1B3C6Du;
    h = (h ^ (h >> 12)) * 0x297A2D39u;
    h ^= h >> 15;
    return static_cast<float>(h & 0xFFFFu) / 65535.0f;
}

// Smooth noise, 0 to 1.
inline float noise(float x, float y, float z, uint32_t seed) {
    const float fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
    const int ix = static_cast<int>(fx), iy = static_cast<int>(fy), iz = static_cast<int>(fz);
    const auto ease = [](float t) { return t * t * (3.0f - 2.0f * t); };
    const float tx = ease(x - fx), ty = ease(y - fy), tz = ease(z - fz);
    float layer[2] = {0.0f, 0.0f};
    for (int k = 0; k < 2; ++k) {
        const float a = lattice(ix, iy, iz + k, seed), b = lattice(ix + 1, iy, iz + k, seed);
        const float c = lattice(ix, iy + 1, iz + k, seed), d = lattice(ix + 1, iy + 1, iz + k, seed);
        const float low = a + (b - a) * tx;
        layer[k] = low + (c + (d - c) * tx - low) * ty;
    }
    return layer[0] + (layer[1] - layer[0]) * tz;
}

// Gusts: the wind there is 0.85 to 1.25 times what the storm's shape says, in patches some 16 m wide that come and go.
inline float gust(const CycloneStorm& c, float x, float y, float seconds) {
    return 0.85f + 0.4f * noise((x - c.x) / 16.0f, (y - c.y) / 16.0f, seconds * 0.7f, c.seed);
}

// The wind of one storm at (x, y), `up` metres over the ground. `gusts` false: without them, as steady as it is drawn.
inline CycloneWind windAt(const CycloneStorm& c, float x, float y, float up, bool gusts = true) {
    CycloneWind w;
    const float dx = x - c.x, dy = y - c.y;
    const float r = std::sqrt(dx * dx + dy * dy);
    if (c.strength <= 0.0f || r >= c.outer || c.core <= 0.0f) {
        return w;
    }
    const float s = r / c.core;
    const float share = profile(c.kind, s, c.outer / c.core);
    if (share <= 0.0f || r < 1.0e-4f) {
        return w;
    }
    const float seconds = static_cast<float>(c.age) / kStepsASecond;
    // Near the ground it is held back a little by what stands there.
    const float height = up >= 10.0f ? 1.0f : 0.85f + 0.015f * (up > 0.0f ? up : 0.0f);
    const float v = c.peak * c.strength * share * height * (gusts ? gust(c, x, y, seconds) : 1.0f);
    // Round the eye, and in towards it: 25 degrees outside, none at the wall and within.
    float in = (s - 0.8f) / 0.6f;
    in = in < 0.0f ? 0.0f : in > 1.0f ? 1.0f : in;
    const float inward = 0.42f * in;
    const float round = std::sqrt(1.0f - inward * inward);
    const float ux = dx / r, uy = dy / r;
    w.x = v * (-uy * c.spin * round - ux * inward) + c.dirX * c.travel * share;
    w.y = v * (ux * c.spin * round - uy * inward) + c.dirY * c.travel * share;
    // It rises all round the wall. A wide storm lifts little for its wind.
    const float off = (s - 1.0f) / 0.7f;
    if (off > -1.0f && off < 1.0f) {
        w.up = c.peak * c.strength * (c.kind == CycloneKind::Twister ? 0.42f : 0.12f) * (1.0f - off * off);
    }
    return w;
}

// How far from the middle the wind can still reach `speed` metres a second, gusts and all. 0: nowhere.
inline float reachOf(const CycloneStorm& c, float speed) {
    const float top = 1.25f * c.peak * c.strength + c.travel;
    if (top < speed) {
        return 0.0f;
    }
    float lo = c.core, hi = c.outer;
    for (int i = 0; i < 12; ++i) {
        const float mid = 0.5f * (lo + hi);
        (top * profile(c.kind, mid / c.core, c.outer / c.core) >= speed ? lo : hi) = mid;
    }
    return hi;
}

}  // namespace cyclone
}  // namespace colony
