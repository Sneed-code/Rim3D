#include "ColonySim/RealFaces.h"

#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

float realFaceLength(const RealFaceWeights& w) {
    float sum = 0.0f;
    for (float v : w) sum += v * v;
    return std::sqrt(sum);
}

}  // namespace

RealFaceRules RealFaceRules::read(const DefDatabase& defs) {
    RealFaceRules r;
    const Def* def = defs.find("Rules", "RealFaces");
    if (def == nullptr) return r;
    const auto num = [&](const char* key, float& value) { value = std::max(0.0f, static_cast<float>(def->number(key, value))); };
    num("spread", r.spread);
    num("most", r.most);
    num("lopsided", r.lopsided);
    num("ownRoll", r.ownRoll);
    num("peoples", r.peoples);
    num("peoplesLids", r.peoplesLids);
    for (size_t i = 0; i < def->count("lopsidedWays"); ++i) {
        const int way = static_cast<int>(def->numberAt("lopsidedWays", i, -1.0));
        if (way >= 0 && way < kRealFaceWays) r.lopsidedWays[static_cast<size_t>(way)] = true;
    }
    for (size_t i = 0; i < r.sexWay.size(); ++i) r.sexWay[i] = static_cast<float>(def->numberAt("sexWay", i, 0.0));
    if (const float length = realFaceLength(r.sexWay); length > 0.0f) {
        for (float& v : r.sexWay) v /= length;
    }
    const char* const names[2] = {"women.names", "men.names"};
    const char* const seeds[2] = {"women.seeds", "men.seeds"};
    for (int s = 0; s < 2; ++s) {
        for (size_t i = 0; i < std::min(def->count(names[s]), def->count(seeds[s])); ++i) {
            r.presets[s].push_back({def->textAt(names[s], i), static_cast<uint32_t>(def->numberAt(seeds[s], i, 0.0))});
        }
    }
    for (size_t i = 0; i < def->count("frameKeys"); ++i) r.frameKeys.push_back(def->textAt("frameKeys", i));
    num("frameOwnRoll", r.frameOwnRoll);
    const std::string sides[2] = {"women.", "men."};
    for (int s = 0; s < 2; ++s) {
        const std::string list = sides[s] + "frames";
        for (size_t i = 0; i < def->count(list.c_str()); ++i) {
            BodyFramePreset frame;
            frame.name = def->textAt(list.c_str(), i);
            const std::string values = sides[s] + "frameValues." + frame.name;
            for (size_t k = 0; k < r.frameKeys.size(); ++k) frame.values.push_back(static_cast<float>(def->numberAt(values.c_str(), k, 0.0)));
            r.frames[s].push_back(std::move(frame));
        }
    }
    return r;
}

RealFaceWeights realFace(const RealFaceRules& rules, uint32_t seed) {
    Rng rng(0xface0000ull + seed, 7);
    RealFaceWeights w = {};
    float sexed = 0.0f;
    for (size_t i = 0; i < w.size(); ++i) {
        // A bell curve of spread 1 without far ends: six even rolls.
        float roll = -3.0f;
        for (int k = 0; k < 6; ++k) roll += rng.unit();
        w[i] = roll * 1.41421356f * rules.spread * (rules.lopsidedWays[i] ? rules.lopsided : 1.0f);
        sexed += w[i] * rules.sexWay[i];
    }
    for (size_t i = 0; i < w.size(); ++i) w[i] -= sexed * rules.sexWay[i];
    if (const float length = realFaceLength(w); length > rules.most) {
        for (float& v : w) v *= rules.most / length;
    }
    return w;
}

RealFaceWeights blendFaces(const RealFaceWeights& a, const RealFaceWeights& b, float share, float strength) {
    share = std::clamp(share, 0.0f, 1.0f);
    strength = std::clamp(strength, 0.0f, 1.5f);
    RealFaceWeights out = {};
    for (size_t i = 0; i < out.size(); ++i) out[i] = (a[i] + (b[i] - a[i]) * share) * strength;
    return out;
}

float realFaceSlider(const DefDatabase& defs, bool female, const char* key) {
    const Def* def = defs.find("Rules", "RealFaces");
    return def != nullptr ? static_cast<float>(def->number(((female ? "women.sliders." : "men.sliders.") + std::string(key)).c_str(), 0.0)) : 0.0f;
}

float bodyFrameSlider(const RealFaceRules& rules, bool female, uint32_t seed, const char* key) {
    const std::vector<BodyFramePreset>& frames = rules.frames[female ? 0 : 1];
    const auto found = std::find(rules.frameKeys.begin(), rules.frameKeys.end(), key);
    if (frames.empty() || found == rules.frameKeys.end()) return 0.0f;
    const size_t slot = static_cast<size_t>(found - rules.frameKeys.begin());
    Rng rng(0xb0d1f000ull + seed, 11);
    const size_t first = std::min(frames.size() - 1, static_cast<size_t>(rng.unit() * static_cast<float>(frames.size())));
    const size_t second = std::min(frames.size() - 1, static_cast<size_t>(rng.unit() * static_cast<float>(frames.size())));
    const float share = 0.4f * rng.unit();
    const float strength = 0.7f + 0.3f * rng.unit();
    return (frames[first].values[slot] * (1.0f - share) + frames[second].values[slot] * share) * strength;
}

float scalpUnderHair(const DefDatabase& defs, const std::string& style) {
    const Def* def = defs.find("Rules", "RealFaces");
    return def != nullptr ? std::clamp(static_cast<float>(def->number(("scalp." + style).c_str(), 1.0)), 0.0f, 1.0f) : 0.0f;
}

}  // namespace colony
