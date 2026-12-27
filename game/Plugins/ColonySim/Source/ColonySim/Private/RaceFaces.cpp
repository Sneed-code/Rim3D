#include "ColonySim/RaceFaces.h"

#include "ColonySim/Random.h"

#include <algorithm>
#include <utility>

namespace colony {

namespace {

const char* const kRaceSides[2] = {".women.", ".men."};

float raceNumber(const Def& def, const std::string& key, float otherwise, float most) {
    return std::clamp(static_cast<float>(def.number(key.c_str(), otherwise)), 0.0f, most);
}

}  // namespace

RaceFace raceFace(const DefDatabase& defs, const std::string& race) {
    RaceFace out;
    const Def* def = defs.find("Rules", "RaceFaces");
    if (def == nullptr || race.empty()) return out;
    out.real = raceNumber(*def, race + ".real", out.real, 1.4f);
    for (size_t i = 0; i < 2; ++i) out.features[i] = std::clamp(static_cast<float>(def->numberAt((race + ".features").c_str(), i, 1.0)), 0.3f, 1.2f);
    out.lips = raceNumber(*def, race + ".lips", out.lips, 1.0f);
    out.flush = raceNumber(*def, race + ".flush", out.flush, 2.0f);
    out.freckles = raceNumber(*def, race + ".freckles", out.freckles, 2.0f);
    out.browThickness = raceNumber(*def, race + ".browThickness", out.browThickness, 2.0f);
    out.browFullness = raceNumber(*def, race + ".browFullness", out.browFullness, 2.0f);
    out.browArch = std::clamp(static_cast<float>(def->number((race + ".browArch").c_str(), 0.0)), -1.0f, 1.0f);
    out.browShade = raceNumber(*def, race + ".browShade", out.browShade, 2.0f);
    out.own = raceNumber(*def, race + ".own", out.own, 1.0f);
    for (size_t s = 0; s < 2; ++s) {
        const std::string side = race + kRaceSides[s];
        const std::vector<std::string> keys = [&] {
            std::vector<std::string> all;
            for (size_t i = 0; i < def->count((race + ".presetKeys").c_str()); ++i) all.push_back(def->textAt((race + ".presetKeys").c_str(), i));
            return all;
        }();
        for (size_t i = 0; i < def->count((side + "names").c_str()); ++i) {
            RaceFacePreset preset;
            preset.name = def->textAt((side + "names").c_str(), i);
            preset.seed = static_cast<uint32_t>(std::max(0.0, def->numberAt((side + "seeds").c_str(), i, 0.0)));
            const std::string values = side + "presetValues." + preset.name;
            for (size_t k = 0; k < keys.size(); ++k) {
                const float value = std::clamp(static_cast<float>(def->numberAt(values.c_str(), k, 0.0)), -1.0f, 1.0f);
                if (value != 0.0f) preset.sliders.emplace_back(keys[k], value);
            }
            out.presets[s].push_back(std::move(preset));
        }
        const auto list = [&](const char* name, std::vector<float>& into) {
            const std::string key = race + kRaceSides[s] + name;
            for (size_t i = 0; i < def->count(key.c_str()); ++i) into.push_back(std::max(0.0f, static_cast<float>(def->numberAt(key.c_str(), i, 0.0))));
        };
        list("brows", out.browWear[s]);
        list("makeup", out.makeupWear[s]);
    }
    return out;
}

float raceFaceSlider(const DefDatabase& defs, const std::string& race, bool female, const char* key) {
    const Def* def = race.empty() ? nullptr : defs.find("Rules", "RaceFaces");
    return def != nullptr ? static_cast<float>(def->number((race + kRaceSides[female ? 0 : 1] + "sliders." + key).c_str(), 0.0)) : 0.0f;
}

int raceOwnPreset(const RaceFace& race, bool female, uint32_t seed, float& share) {
    const std::vector<RaceFacePreset>& presets = race.presets[female ? 0 : 1];
    share = 0.0f;
    if (presets.empty()) return -1;
    Rng rng(0xface0000ull + seed, 37);
    const float pick = rng.unit() * static_cast<float>(presets.size());
    share = 0.6f + 0.4f * rng.unit();
    return std::min(static_cast<int>(pick), static_cast<int>(presets.size()) - 1);
}

float racePresetSlider(const RaceFace& race, bool female, int preset, const char* key) {
    const std::vector<RaceFacePreset>& presets = race.presets[female ? 0 : 1];
    if (preset < 0 || preset >= static_cast<int>(presets.size())) return 0.0f;
    for (const auto& [slider, value] : presets[static_cast<size_t>(preset)].sliders) {
        if (slider == key) return value;
    }
    return 0.0f;
}

float raceFeatures(const RaceFace& race, uint32_t seed) {
    Rng rng(0xfea70000ull + seed, 31);
    return race.features[0] + (race.features[1] - race.features[0]) * rng.unit();
}

RealFaceWeights raceRealFace(const RaceFace& race, const RealFaceWeights& own) {
    RealFaceWeights out = own;
    for (float& way : out) way *= race.real;
    return out;
}

BrowStyle raceBrows(const RaceFace& race, const BrowRules& rules, bool female, uint32_t seed) {
    const size_t s = female ? 0 : 1;
    BrowStyle style;
    if (race.browWear[s].empty()) {
        style = ownBrows(rules, female, seed);
    } else {
        BrowRules theirs = rules;
        for (size_t i = 0; i < theirs.shapes.size(); ++i) theirs.shapes[i].wear[s] = i < race.browWear[s].size() ? race.browWear[s][i] : 0.0f;
        style = ownBrows(theirs, female, seed);
    }
    style.thickness *= race.browThickness;
    style.fullness *= race.browFullness;
    style.arch += race.browArch;
    return tidyBrows(rules, style);
}

int raceMakeup(const RaceFace& race, const FaceLookRules& rules, bool female, uint32_t seed) {
    const size_t s = female ? 0 : 1;
    if (race.makeupWear[s].empty()) return ownMakeup(rules, female, seed);
    FaceLookRules theirs;
    theirs.looks = rules.looks;
    for (size_t i = 0; i < theirs.looks.size(); ++i) theirs.looks[i].wear[s] = i < race.makeupWear[s].size() ? race.makeupWear[s][i] : 0.0f;
    return ownMakeup(theirs, female, seed);
}

}  // namespace colony
