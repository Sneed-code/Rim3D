#pragma once

#include "ColonySim/VolcanoShape.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace colony::fountain {

// The fire that stands over an erupting crater, or along a crack (docs/design/volcano.md "The look"): clots of melt on arcs, new ones
// all the time, each worked out from the clock alone. Only a picture; the rocks that hurt are VolcanoSystem's bombs.
struct Clot {
    float x = 0.0f, y = 0.0f, z = 0.0f;     // metres from the vent
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;  // metres a second
    float size = 0.3f;                      // its radius
    float heat = 1.0f;                      // 0..1
};

constexpr float kFall = 9.81f;

// `strength` 0..1 how hard it plays now, `speed` metres a second straight up of the best of them, `wide` metres the vent is across.
// `alongX`, `alongY`: half a crack's length each way, 0 for a round vent. `floor`: metres from the vent to where they are gone.
inline void clots(std::vector<Clot>& out, int count, float strength, float speed, float wide, float alongX, float alongY, float clock, uint32_t seed, float floor) {
    if (strength <= 0.01f) {
        return;
    }
    const auto unit = [seed](int i, int turn, uint32_t salt) {
        return VolcanoShape::hash((static_cast<uint64_t>(static_cast<uint32_t>(i)) << 32 | static_cast<uint32_t>(turn)) * 0x9E3779B97F4A7C15ULL ^ (static_cast<uint64_t>(seed) * 0x632BE59BD9B4E019ULL + salt * 0xD6E8FEB86659FD93ULL));
    };
    const float most = 2.0f * speed / kFall;  // seconds the best of them fly
    for (int i = 0; i < count; ++i) {
        const float life = most * (0.75f + 0.45f * unit(i, 1, 1));
        const float run = clock / life + unit(i, 2, 1);
        const int turn = static_cast<int>(std::floor(run));
        const float age = (run - std::floor(run)) * life;
        // It comes in surges, the same for all that left together.
        const float born = clock - age;
        const float surge = 0.55f + 0.25f * std::sin(born * 0.83f + static_cast<float>(seed % 7u)) + 0.20f * std::sin(born * 2.37f + 1.3f);
        if (unit(i, turn, 6) > strength) {
            continue;
        }
        const float way = 6.2831853f * unit(i, turn, 2);
        const float lean = 0.03f + 0.32f * unit(i, turn, 3) * unit(i, turn, 5);
        const float fast = speed * (0.45f + 0.55f * unit(i, turn, 4)) * (0.45f + 0.55f * surge) * std::sqrt(strength);
        const float side = 0.5f * wide * std::sqrt(unit(i, turn, 7)), at = 2.0f * unit(i, turn, 8) - 1.0f;
        Clot c;
        c.vx = std::cos(way) * std::sin(lean) * fast;
        c.vy = std::sin(way) * std::sin(lean) * fast;
        const float up = std::cos(lean) * fast;
        c.x = std::cos(way) * side + alongX * at + c.vx * age;
        c.y = std::sin(way) * side + alongY * at + c.vy * age;
        c.z = up * age - 0.5f * kFall * age * age;
        c.vz = up - kFall * age;
        if (c.z < floor) {
            continue;
        }
        const float roll = unit(i, turn, 9);
        c.size = speed * (0.004f + 0.013f * roll * roll);
        c.heat = std::clamp(1.04f - 0.62f * age / life - 0.10f * (1.0f - roll), 0.2f, 1.0f);
        out.push_back(c);
    }
}

}  // namespace colony::fountain
