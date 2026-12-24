#pragma once

#include "ColonySim/ClothVec.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace colony {

// The wind a blast makes (docs/design/abilities.md "Blast wind"): a front that runs out from it, a hard shove as it passes and a
// weaker pull back after, as real blasts have. One rule for everything that feels the wind: hair, clothes, flags, curtains, smoke.
// Only for show; metres and seconds.
struct BlastAir {
    cloth::Vec at;
    float radius = 0.0f;   // the blast's own; 0: none
    float speed = 0.0f;    // the air's within half of that, m/s
    float age = 0.0f;
    bool indoors = false;  // under a roof: the open air outside feels little of it, and the other way round
};

constexpr float kBlastAirFront = 90.0f;   // m/s; slower than the real one's, so that the eye sees it come
constexpr float kBlastAirShove = 0.16f;   // seconds the shove lasts, before the pull back
constexpr float kBlastAirReach = 7.0f;    // radii; past that it is a breath
constexpr float kBlastAirThrough = 0.2f;  // what a roof and its walls let through
constexpr int kBlastAirs = 6;

// How fast the air in the middle of a blast that big goes. A fire's shock is weak for its size.
inline float blastAirSpeed(float radius, bool fire) {
    return std::clamp((fire ? 11.0f : 17.0f) + (fire ? 2.0f : 3.0f) * radius, 0.0f, 45.0f);
}

inline bool blastAirOver(const BlastAir& b) {
    return b.radius <= 0.0f || b.age > b.radius * kBlastAirReach / kBlastAirFront + 8.0f * kBlastAirShove;
}

// The air's velocity there, m/s; `open` 0 under a roof to 1 under the sky.
inline cloth::Vec blastAirAt(const BlastAir& b, const cloth::Vec& p, float open) {
    const cloth::Vec way = p - b.at;
    const float r = std::sqrt(cloth::dot(way, way));
    if (blastAirOver(b) || r > b.radius * kBlastAirReach) {
        return {};
    }
    const float t = (b.age - r / kBlastAirFront) / kBlastAirShove;
    if (t < 0.0f) {
        return {};
    }
    const float core = std::max(0.5f * b.radius, 0.3f);
    const float left = 1.0f - r / (b.radius * kBlastAirReach);
    const float fall = std::pow(std::min(1.0f, core / std::max(r, 0.01f)), 1.25f) * std::min(1.0f, 3.0f * left);
    const float same = b.indoors ? 1.0f - open : open;
    const float gust = b.speed * fall * (1.0f - t) * std::exp(-t) * (kBlastAirThrough + (1.0f - kBlastAirThrough) * std::clamp(same, 0.0f, 1.0f));
    return way * (gust / std::max(r, 0.05f));
}

struct BlastAirs {
    std::array<BlastAir, kBlastAirs> all{};

    void add(const BlastAir& b) {
        // In the place of one that is over, or of the oldest.
        BlastAir* to = &all[0];
        for (BlastAir& one : all) {
            if (blastAirOver(one)) {
                to = &one;
                break;
            }
            if (one.age > to->age) {
                to = &one;
            }
        }
        *to = b;
    }
    void pass(float seconds) {
        for (BlastAir& b : all) {
            if (b.radius > 0.0f) {
                b.age += seconds;
                if (blastAirOver(b)) {
                    b = {};
                }
            }
        }
    }
    bool still() const {
        return std::all_of(all.begin(), all.end(), [](const BlastAir& b) { return b.radius <= 0.0f; });
    }
    cloth::Vec airAt(const cloth::Vec& p, float open) const {
        cloth::Vec sum;
        for (const BlastAir& b : all) {
            if (b.radius > 0.0f) {
                sum = sum + blastAirAt(b, p, open);
            }
        }
        return sum;
    }
};

}  // namespace colony
