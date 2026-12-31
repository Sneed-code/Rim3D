#pragma once

#include "ColonySim/Entity.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// The meteor spell's rock on its way down (docs/design/abilities.md "Meteor"): plain numbers that the sim, the screen
// (UMeteorSubsystem) and the films (tools/meteor) all ask, so what is seen is where it is. Metres and real seconds at 1x.
//
// It comes straight, at the speed at which the air holds a stone of its size: heavy, rough and as good as unstoppable.

namespace colony {

// A lump off it: thrown clear when it breaks through something, or when it bursts.
struct MeteorChunk {
    float x = 0.0f, y = 0.0f, z = 0.0f;     // where it came off
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;  // metres a second
    float size = 0.2f;                      // half its width
    int level = 0;                          // the floor it comes down on
    int born = 0;                           // the meteor's age then, steps
    int land = 0;                           // and when it comes down
    bool down = false;
};

struct MeteorFall {
    uint32_t id = 0;
    Entity caster = kNoEntity;
    float x = 0.0f, y = 0.0f, z = 0.0f;               // where it is headed; once it has struck, where it did
    float dirX = 0.0f, dirY = 0.0f, dirZ = -1.0f;     // the way it goes
    float speed = 300.0f;
    float size = 1.2f;                                // half its width when it is whole
    float whole = 1.0f;                               // the share of it that is left
    int level = 0;                                    // the floor it is meant for
    int fall = 210;                                   // steps from where it is first seen to (x, y, z)
    int age = 0;
    int struck = -1;                                  // its age when it burst; -1 while it falls
    uint32_t seed = 0;
    std::vector<MeteorChunk> chunks;
};

namespace meteor {

inline constexpr float kStepsASecond = 30.0f;
inline constexpr float kGravity = 9.81f;
inline constexpr float kStone = 3400.0f;  // kilograms a cubic metre, an ordinary chondrite
inline constexpr float kAir = 1.2f;
inline constexpr float kDrag = 0.9f;      // a rough lump, tumbling

inline float massKg(float half) { return 4.18879f * half * half * half * kStone; }

// Where its weight and the air's hold on it are even.
inline float terminal(float half) { return std::sqrt(8.0f * std::max(0.05f, half) * kStone * kGravity / (3.0f * kAir * kDrag)); }

// Half its width now: what is lost comes off all round.
inline float sizeNow(const MeteorFall& m) { return m.size * std::cbrt(std::clamp(m.whole, 0.05f, 1.0f)); }

// Seconds until it is where it is headed; under 0 behind it.
inline float left(const MeteorFall& m, float ageSteps) { return (static_cast<float>(m.fall) - ageSteps) / kStepsASecond; }

inline void at(const MeteorFall& m, float ageSteps, float& x, float& y, float& z) {
    const float back = left(m, ageSteps) * m.speed;
    x = m.x - m.dirX * back;
    y = m.y - m.dirY * back;
    z = m.z - m.dirZ * back;
}

// A lump, `ageSteps` into the meteor's life; it lies still once it is down.
inline void chunkAt(const MeteorChunk& c, float ageSteps, float& x, float& y, float& z) {
    const float t = std::clamp(ageSteps - static_cast<float>(c.born), 0.0f, static_cast<float>(c.land - c.born)) / kStepsASecond;
    x = c.x + c.vx * t;
    y = c.y + c.vy * t;
    z = c.z + c.vz * t - 0.5f * kGravity * t * t;
}

// The hollow it leaves, as the change of the ground's height `d` metres from its middle: a bowl with a thrown up rim.
inline float hollow(float d, float radius, float depth) {
    const float u = d / std::max(0.1f, radius);
    const float bowl = u < 1.0f ? -depth * (1.0f - u * u) * (1.0f - 0.25f * u * u) : 0.0f;
    const float off = (u - 1.12f) / 0.24f;
    return bowl + 0.24f * depth * std::exp(-off * off);
}

}  // namespace meteor
}  // namespace colony
