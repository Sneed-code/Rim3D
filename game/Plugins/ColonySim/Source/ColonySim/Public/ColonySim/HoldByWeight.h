#pragma once

#include "ColonySim/Defs.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace colony {

// How long something that grips the feet holds a body (sneed 2026-12-31: "lasts up to 8 seconds, heavier things break free sooner (2 sec) -
// that's kind of true for entangling roots too. heaviest is like, an elephant / huge mech. beyond a certain size ie tanks they're not
// affected"). One rule for whatever roots somebody: a person for the whole time, an elephant for the short one, by the logarithm of the
// weight between them, and nothing at all over the limit.
struct HoldByWeight {
    float most = 8.0f;        // seconds, a body of `light` kilograms and less
    float least = 2.0f;       // and one of `heavy` and more
    float light = 90.0f;
    float heavy = 5000.0f;
    float limit = 10000.0f;   // heavier than this it doesn't feel it

    bool holds(float kg) const { return kg <= limit; }
    float seconds(float kg) const {
        const float t = std::log(std::max(1.0f, kg) / light) / std::log(heavy / light);
        return most + (std::min(least, most) - most) * std::clamp(t, 0.0f, 1.0f);
    }
    // The keys under `at` of an Abilities def: most comes from elsewhere.
    void read(const Def& def, const std::string& at) {
        const auto num = [&](const char* key, float& value) { value = std::max(0.0f, static_cast<float>(def.number((at + key).c_str(), static_cast<double>(value)))); };
        num("holdHeavy", least);
        num("light", light);
        num("heavy", heavy);
        num("limit", limit);
        light = std::max(1.0f, light);
        heavy = std::max(light * 1.01f, heavy);
    }
};

}  // namespace colony
