#include "ColonySim/AnimalLook.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace colony {

AnimalLookRules readAnimalLook(const Def& def) {
    AnimalLookRules out;
    const auto read = [&def](const char* path, float& value, float low, float high) {
        value = std::clamp(static_cast<float>(def.number(path, static_cast<double>(value))), low, high);
    };
    read("race.look.size", out.size, 0.0f, 0.4f);
    read("race.look.male", out.male, 0.5f, 2.0f);
    read("race.look.female", out.female, 0.5f, 2.0f);
    read("race.look.newborn", out.newborn, 0.1f, 1.0f);
    read("race.look.light", out.light, 0.0f, 0.6f);
    read("race.look.warmth", out.warmth, 0.0f, 0.4f);
    read("race.look.greying", out.greying, 0.0f, 1.0f);
    read("race.look.maleDark", out.maleDark, 0.0f, 0.6f);
    // Coats by name (sorted): {"weight": 2, "tint": [0.6, 0.5, 0.4]}.
    for (const std::string& name : def.keys("race.look.coats")) {
        const std::string at = "race.look.coats." + name;
        AnimalCoat coat;
        coat.name = name;
        coat.weight = std::max(0.0f, static_cast<float>(def.number((at + ".weight").c_str(), 1.0)));
        const std::string tint = at + ".tint";
        coat.r = static_cast<float>(def.numberAt(tint.c_str(), 0, 1.0));
        coat.g = static_cast<float>(def.numberAt(tint.c_str(), 1, 1.0));
        coat.b = static_cast<float>(def.numberAt(tint.c_str(), 2, 1.0));
        out.coats.push_back(coat);
    }
    return out;
}

AnimalLook makeAnimalLook(const AnimalLookRules& rules, uint64_t salt, bool female, float grown, float lived) {
    AnimalLook out;
    Rng rng(splitMix64(salt ^ 0x636F6174636F6174ULL), 23);
    // Always the same draws in the same order, so growing up never changes the rest. The sum of two lies near the middle
    // more often than at the ends: most are ordinary, a few are not.
    const float big = rng.unit() + rng.unit() - 1.0f;
    const float light = rng.unit() + rng.unit() - 1.0f;
    const float warm = rng.unit() + rng.unit() - 1.0f;
    const float pick = rng.unit();
    out.variant = static_cast<uint8_t>(rng.below(256));

    // Fast growth first, slower later; the sexes only differ once they are growing up.
    const float age = std::clamp(grown, 0.0f, 1.0f);
    const float size = rules.newborn + (1.0f - rules.newborn) * std::pow(age, 0.7f);
    const float sex = 1.0f + ((female ? rules.female : rules.male) - 1.0f) * age;
    out.scale = size * sex * (1.0f + rules.size * big);

    float total = 0.0f;
    for (const AnimalCoat& coat : rules.coats) {
        total += coat.weight;
    }
    if (total > 0.0f) {
        float left = pick * total;
        size_t chosen = rules.coats.size() - 1;
        for (size_t i = 0; i < rules.coats.size(); ++i) {
            left -= rules.coats[i].weight;
            if (left < 0.0f) {
                chosen = i;
                break;
            }
        }
        out.coat = static_cast<uint8_t>(chosen);
        out.r = rules.coats[chosen].r;
        out.g = rules.coats[chosen].g;
        out.b = rules.coats[chosen].b;
    }
    const float shade = (1.0f + rules.light * light) * (female ? 1.0f : 1.0f - rules.maleDark * age);
    out.r = std::clamp(out.r * shade * (1.0f + rules.warmth * warm), 0.0f, 2.0f);
    out.g = std::clamp(out.g * shade, 0.0f, 2.0f);
    out.b = std::clamp(out.b * shade * (1.0f - rules.warmth * warm), 0.0f, 2.0f);
    // It greys over the last third of its life.
    out.grey = rules.greying * std::clamp((lived - 0.67f) / 0.33f, 0.0f, 1.0f);
    return out;
}

}  // namespace colony
