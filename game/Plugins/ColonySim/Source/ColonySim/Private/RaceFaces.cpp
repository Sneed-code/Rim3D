#include "ColonySim/RaceFaces.h"

#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

const char* const kRaceSides[2] = {".women.", ".men."};

float raceNumber(const Def& def, const std::string& key, float otherwise, float most) {
    return std::clamp(static_cast<float>(def.number(key.c_str(), otherwise)), 0.0f, most);
}

// The usual size of a way of the most anybody has, and all ways of one face together (mh_uneven.py SPREAD, MOST).
constexpr float kUnevenSpread = 0.42f;
constexpr float kUnevenMost = 1.5f;

uint32_t unevenMix(uint32_t x) {
    x = (x ^ (x >> 16)) * 0x45D9F3Bu;
    x = (x ^ (x >> 16)) * 0x45D9F3Bu;
    return x ^ (x >> 16);
}

// The one of these that a throw of 0 to 1 lands on, by how often each comes.
template <typename Shares>
size_t racePick(size_t count, float dice, const Shares& share) {
    float total = 0.0f;
    for (size_t i = 0; i < count; ++i) total += share(i);
    float left = dice * total;
    for (size_t i = 0; i + 1 < count; ++i) {
        left -= share(i);
        if (left < 0.0f) return i;
    }
    return count - 1;
}

// One of these colours with a little of another in it.
bool raceColour(const std::vector<RaceFace::Skin>& skins, uint64_t seed, uint64_t stream, float (&colour)[3]) {
    if (skins.empty()) return false;
    Rng rng(seed, stream);
    const auto share = [&skins](size_t i) { return skins[i].share; };
    const RaceFace::Skin& one = skins[racePick(skins.size(), rng.unit(), share)];
    const RaceFace::Skin& other = skins[racePick(skins.size(), rng.unit(), share)];
    const float blend = 0.35f * rng.unit();
    for (size_t c = 0; c < 3; ++c) colour[c] = one.colour[c] + (other.colour[c] - one.colour[c]) * blend;
    return true;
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
    out.irisSize = std::max(0.7f, raceNumber(*def, race + ".irisSize", out.irisSize, 1.4f));
    for (size_t i = 0; i < 2 && def->count((race + ".skinShade").c_str()) == 2; ++i) out.skinShade[i] = std::clamp(static_cast<float>(def->numberAt((race + ".skinShade").c_str(), i, 1.0)), 0.3f, 1.5f);
    out.own = raceNumber(*def, race + ".own", out.own, 1.0f);
    out.uneven = raceNumber(*def, race + ".uneven", out.uneven, 1.5f);
    out.fiendish = static_cast<int>(raceNumber(*def, race + ".fiendish", 0.0f, static_cast<float>(kRaceFaces)));
    out.chipped = raceNumber(*def, race + ".chipped", out.chipped, 100.0f);
    for (size_t s = 0; s < 2; ++s) {
        const std::string side = race + kRaceSides[s];
        for (size_t i = 0; i < std::min<size_t>(kRaceFaces, def->count((side + "names").c_str())); ++i) {
            RaceFacePreset preset;
            preset.name = def->textAt((side + "names").c_str(), i);
            preset.seed = static_cast<uint32_t>(std::max(0.0, def->numberAt((side + "seeds").c_str(), i, 0.0)));
            out.presets[s].push_back(std::move(preset));
        }
        const auto list = [&](const char* name, std::vector<float>& into) {
            const std::string key = race + kRaceSides[s] + name;
            for (size_t i = 0; i < def->count(key.c_str()); ++i) into.push_back(std::max(0.0f, static_cast<float>(def->numberAt(key.c_str(), i, 0.0))));
        };
        const auto colours = [&](const char* name, std::vector<RaceFace::Skin>& into) {
            std::vector<float> rows;
            list(name, rows);  // share, red, green, blue
            for (size_t i = 0; i + 4 <= rows.size(); i += 4) {
                RaceFace::Skin skin;
                skin.share = rows[i];
                for (size_t c = 0; c < 3; ++c) skin.colour[c] = std::min(rows[i + 1 + c], 1.0f);
                into.push_back(skin);
            }
        };
        colours("skins", out.skins[s]);
        colours("hairs", out.hairs[s]);
        for (size_t i = 0; i < def->count((side + "hair").c_str()); ++i) {
            const float share = static_cast<float>(def->numberAt((side + "hairShare").c_str(), i, 0.0));
            out.styles[s].emplace_back(std::max(0.0f, share), def->textAt((side + "hair").c_str(), i));
        }
        const std::string builds = race + kRaceSides[s] + "builds";  // share, height, weight, muscle, frame, belly, hips, upper
        for (size_t i = 0; i + 8 <= def->count(builds.c_str()); i += 8) {
            const auto at = [&](size_t k) { return static_cast<float>(def->numberAt(builds.c_str(), i + k, 0.0)); };
            RaceBuild build;
            build.height = std::clamp(at(1), 0.7f, 1.3f);
            float* const into[] = {&build.weight, &build.muscle, &build.frame, &build.belly, &build.hips, &build.upper};
            for (size_t k = 0; k < 6; ++k) *into[k] = std::clamp(at(k + 2), -2.0f, 2.0f);
            out.builds[s].emplace_back(std::max(0.0f, at(0)), build);
        }
        list("brows", out.browWear[s]);
        list("makeup", out.makeupWear[s]);
    }
    return out;
}

float raceFaceSlider(const DefDatabase& defs, const std::string& race, bool female, const char* key) {
    const Def* def = race.empty() ? nullptr : defs.find("Rules", "RaceFaces");
    return def != nullptr ? static_cast<float>(def->number((race + kRaceSides[female ? 0 : 1] + "sliders." + key).c_str(), 0.0)) : 0.0f;
}

RaceFaceWeights raceOwnFace(const RaceFace& race, bool female, uint32_t seed) {
    RaceFaceWeights out = {};
    const int faces = static_cast<int>(race.presets[female ? 0 : 1].size());
    if (faces == 0) return out;
    Rng rng(0xface0000ull + seed, 37);
    const int plain = faces - std::min(race.fiendish, faces);
    if (race.fiendish > 0 && plain > 0) {  // one of the human-like ones and a little of another, then as fiendish as they are
        const int first = std::min(static_cast<int>(rng.unit() * static_cast<float>(plain)), plain - 1);
        const float share = 0.3f * rng.unit();
        const int second = plain > 1 ? (first + 1 + std::min(static_cast<int>(rng.unit() * static_cast<float>(plain - 1)), plain - 2)) % plain : -1;
        return raceFiend(race, female, raceBlendFace(race, female, first, second, share, 1.0f), seed, raceFiendish(race, seed));
    }
    const int first = std::min(static_cast<int>(rng.unit() * static_cast<float>(faces)), faces - 1);
    const float share = 0.3f * rng.unit();
    const int second = faces > 1 ? (first + 1 + std::min(static_cast<int>(rng.unit() * static_cast<float>(faces - 1)), faces - 2)) % faces : -1;
    return raceBlendFace(race, female, first, second, share, 1.0f);
}

RaceFaceWeights raceBlendFace(const RaceFace& race, bool female, int first, int second, float share, float strength) {
    RaceFaceWeights out = {};
    const int faces = static_cast<int>(race.presets[female ? 0 : 1].size());
    share = second >= 0 && second < faces ? std::clamp(share, 0.0f, 1.0f) : 0.0f;
    strength = std::clamp(strength, 0.0f, 1.5f);
    if (first >= 0 && first < faces) out[static_cast<size_t>(first)] += (1.0f - share) * strength;
    if (share > 0.0f) out[static_cast<size_t>(second)] += share * strength;
    return out;
}

float raceFiendish(const RaceFace& race, uint32_t seed) {
    if (race.fiendish <= 0) return 0.0f;
    Rng rng(0xf1e40000ull + seed, 67);
    const float kind = rng.unit();
    const float place = rng.unit();
    // Half way between two heads is the least of a face, so few stand there.
    return kind < 0.60f ? 0.15f * place : kind < 0.70f ? 0.25f + 0.3f * place : 0.8f + 0.2f * place;
}

RaceFaceWeights raceFiend(const RaceFace& race, bool female, const RaceFaceWeights& face, uint32_t seed, float amount) {
    const size_t faces = race.presets[female ? 0 : 1].size();
    const size_t fiends = std::min(static_cast<size_t>(std::max(race.fiendish, 0)), faces);
    const size_t plain = faces - fiends;
    if (fiends == 0 || plain == 0) return face;
    amount = std::clamp(amount, 0.0f, 1.0f);
    float worn[2] = {0.0f, 0.0f};
    for (size_t i = 0; i < faces; ++i) worn[i < plain ? 0 : 1] += face[i];
    const float all = worn[0] + worn[1];
    if (all <= 0.0f) return face;
    Rng rng(0xf1e50000ull + seed, 71);
    const size_t own[2] = {std::min(static_cast<size_t>(rng.unit() * static_cast<float>(plain)), plain - 1),
                           plain + std::min(static_cast<size_t>(rng.unit() * static_cast<float>(fiends)), fiends - 1)};
    const float wanted[2] = {all * (1.0f - amount), all * amount};
    RaceFaceWeights out = face;
    for (size_t kind = 0; kind < 2; ++kind) {
        for (size_t i = kind == 0 ? 0 : plain; i < (kind == 0 ? plain : faces); ++i) out[i] = worn[kind] > 0.0f ? face[i] / worn[kind] * wanted[kind] : 0.0f;
        if (worn[kind] <= 0.0f) out[own[kind]] = wanted[kind];
    }
    return out;
}

float raceSkinShade(const RaceFace& race, uint32_t seed) {
    Rng rng(0x5ade0000ull + seed, 41);
    return race.skinShade[0] + (race.skinShade[1] - race.skinShade[0]) * rng.unit();
}

bool raceSkin(const RaceFace& race, bool female, uint32_t seed, float (&colour)[3]) {
    return raceColour(race.skins[female ? 0 : 1], 0x5c1d0000ull + seed, 43, colour);
}

bool raceHairColour(const RaceFace& race, bool female, uint32_t seed, float (&colour)[3]) {
    return raceColour(race.hairs[female ? 0 : 1], 0x4a120000ull + seed, 59, colour);
}

std::string raceHair(const RaceFace& race, bool female, uint32_t seed) {
    const std::vector<std::pair<float, std::string>>& styles = race.styles[female ? 0 : 1];
    if (styles.empty()) return {};
    Rng rng(0x57e10000ull + seed, 61);
    return styles[racePick(styles.size(), rng.unit(), [&styles](size_t i) { return styles[i].first; })].second;
}

RaceBuild raceBuild(const RaceFace& race, bool female, uint32_t seed) {
    const std::vector<std::pair<float, RaceBuild>>& builds = race.builds[female ? 0 : 1];
    if (builds.empty()) return {};
    Rng rng(0xb0d70000ull + seed, 47);
    return builds[racePick(builds.size(), rng.unit(), [&builds](size_t i) { return builds[i].first; })].second;
}

UnevenWeights unevenFace(uint32_t seed, float much) {
    UnevenWeights out = {};
    float size = 0.0f;
    for (uint32_t i = 0; i < static_cast<uint32_t>(kUnevenWays); ++i) {
        double total = 0.0;  // four throws together: nearly a bell curve
        for (uint32_t k = 0; k < 4; ++k) total += static_cast<double>(unevenMix(seed * 31u + i * 101u + k * 7919u + 17u)) / 4294967295.0;
        out[i] = std::clamp(static_cast<float>((total - 2.0) / 0.5774) * kUnevenSpread, -1.0f, 1.0f);
        size += out[i] * out[i];
    }
    size = std::sqrt(size);
    const float keep = size > 0.0f ? much * std::min(1.0f, kUnevenMost / size) : 0.0f;
    for (float& way : out) way *= keep;
    return out;
}

RaceTeeth raceTeeth(const RaceFace& race, uint32_t seed) {
    Rng rng(0x7ee70000ull + seed, 53);
    RaceTeeth out;
    const float both = rng.unit() * 1.4f - 0.7f;
    for (size_t side = 0; side < 2; ++side) {
        out.longer[side] = std::clamp(both + rng.unit() * 0.6f - 0.3f, -0.9f, 0.9f);
        out.chipped[side] = rng.unit() * 100.0f < race.chipped;
    }
    return out;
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
