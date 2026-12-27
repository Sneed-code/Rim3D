#include "ColonySim/FaceLooks.h"

#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

// The order of a look's numbers in FaceLooks.json: shadow colour (sRGB) and amount, liner, blush, lip colour and amount, gloss.
constexpr size_t kMakeupNumbers = 11;
constexpr float kLightest = 0.8f;  // a makeup colour against the skin it is on, at most

float makeupLinear(float c) {
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

float makeupLight(float r, float g, float b) {
    return 0.3f * r + 0.59f * g + 0.11f * b;
}

}  // namespace

FaceLookRules FaceLookRules::read(const DefDatabase& defs) {
    FaceLookRules r;
    const Def* def = defs.find("Rules", "FaceLooks");
    if (def == nullptr) {
        r.looks.push_back({"None", {}, {1.0f, 1.0f}});
        return r;
    }
    const std::string sides[2] = {"women.", "men."};
    for (size_t i = 0; i < def->count("makeup"); ++i) {
        FaceMakeupLook look;
        look.name = def->textAt("makeup", i);
        const std::string key = "makeupValues." + look.name;
        std::array<float, kMakeupNumbers> v = {};
        for (size_t k = 0; k < v.size(); ++k) v[k] = std::clamp(static_cast<float>(def->numberAt(key.c_str(), k, 0.0)), 0.0f, 1.0f);
        look.worn.shadow = {makeupLinear(v[0]), makeupLinear(v[1]), makeupLinear(v[2]), v[3]};
        look.worn.liner = v[4];
        look.worn.blush = v[5];
        look.worn.lip = {makeupLinear(v[6]), makeupLinear(v[7]), makeupLinear(v[8]), v[9]};
        look.worn.gloss = v[10];
        for (size_t s = 0; s < 2; ++s) look.wear[s] = std::max(0.0f, static_cast<float>(def->numberAt((sides[s] + "wear").c_str(), i, 0.0)));
        r.looks.push_back(std::move(look));
    }
    if (r.looks.empty()) r.looks.push_back({"None", {}, {1.0f, 1.0f}});
    for (size_t i = 0; i < def->count("lipLight") && def->count("lipTint") >= 3 * (i + 1); ++i) {
        LipTint lip;
        lip.light = static_cast<float>(def->numberAt("lipLight", i, 0.0));
        for (size_t k = 0; k < 3; ++k) lip.tint[k] = std::clamp(static_cast<float>(def->numberAt("lipTint", 3 * i + k, 1.0)), 0.05f, 2.0f);
        r.lips.push_back(lip);
    }
    for (size_t s = 0; s < 2; ++s) {
        r.lipShows[s] = std::clamp(static_cast<float>(def->number((sides[s] + "lipShows").c_str(), 0.0)), 0.0f, 1.0f);
        r.lipSpread[s] = std::clamp(static_cast<float>(def->numberAt("lipSpread", s, 0.0)), 0.0f, 0.5f);
        r.gloss[s] = std::clamp(static_cast<float>(def->number((sides[s] + "gloss").c_str(), r.gloss[s])), 0.0f, 1.0f);
        const std::string names = sides[s] + "skins";
        for (size_t i = 0; i < def->count(names.c_str()); ++i) {
            r.skins[s].push_back({def->textAt(names.c_str(), i), static_cast<float>(def->numberAt((sides[s] + "skinLight").c_str(), i, 0.5))});
        }
    }
    return r;
}

int ownMakeup(const FaceLookRules& rules, bool female, uint32_t seed) {
    const size_t s = female ? 0 : 1;
    float all = 0.0f;
    for (const FaceMakeupLook& look : rules.looks) all += look.wear[s];
    Rng rng(0x3a4e0b00ull + seed, 13);
    float at = rng.unit() * all;
    for (size_t i = 0; i < rules.looks.size(); ++i) {
        at -= rules.looks[i].wear[s];
        if (at < 0.0f) return static_cast<int>(i);
    }
    return 0;
}

std::array<float, 4> ownLips(const FaceLookRules& rules, bool female, const std::array<float, 3>& skin, uint32_t seed) {
    if (rules.lips.empty()) return {};
    const float light = makeupLight(skin[0], skin[1], skin[2]);
    size_t at = 0;
    while (at + 1 < rules.lips.size() && rules.lips[at + 1].light < light) ++at;
    const LipTint& a = rules.lips[at];
    const LipTint& b = rules.lips[std::min(at + 1, rules.lips.size() - 1)];
    const float t = b.light > a.light ? std::clamp((light - a.light) / (b.light - a.light), 0.0f, 1.0f) : 0.0f;
    Rng rng(0x11b50000ull + seed, 19);
    const auto about = [&rng]() { return rng.unit() + rng.unit() - 1.0f; };  // -1 to 1, mostly near 0
    const float deeper = 1.0f + about() * rules.lipSpread[0];
    const float pinker = about() * rules.lipSpread[1];
    std::array<float, 4> out = {};
    const float ways[3] = {deeper, deeper * (1.0f - pinker * 0.6f), deeper * (1.0f + pinker)};
    for (size_t i = 0; i < 3; ++i) out[i] = std::clamp(skin[i] * (a.tint[i] + (b.tint[i] - a.tint[i]) * t) * ways[i], 0.0f, 1.0f);
    out[3] = rules.lipShows[female ? 0 : 1];
    return out;
}

FaceMakeup makeupOn(const FaceLookRules& rules, int index, float amount, bool female, const std::array<float, 3>& skin, uint32_t seed, float bareLips) {
    FaceMakeup out;
    out.lip = ownLips(rules, female, skin, seed);
    out.lip[3] *= std::clamp(bareLips, 0.0f, 1.0f);
    out.gloss = rules.gloss[female ? 0 : 1];
    if (index < 0 || index >= static_cast<int>(rules.looks.size())) return out;
    amount = std::clamp(amount, 0.0f, 1.5f);
    const FaceMakeup& worn = rules.looks[static_cast<size_t>(index)].worn;
    const float most = kLightest * makeupLight(skin[0], skin[1], skin[2]);
    const auto put = [&](const std::array<float, 4>& colour) {
        std::array<float, 4> c = colour;
        const float light = makeupLight(c[0], c[1], c[2]);
        const float scale = light > most && light > 0.0f ? most / light : 1.0f;
        for (size_t i = 0; i < 3; ++i) c[i] *= scale;
        c[3] = std::min(1.0f, c[3] * amount);
        return c;
    };
    out.shadow = put(worn.shadow);
    // Lipstick over the bare lips: one colour and how much of it, as if both were put on one after the other.
    const std::array<float, 4> stick = put(worn.lip);
    if (stick[3] > 0.0f) {
        const float under = out.lip[3] * (1.0f - stick[3]);
        for (size_t i = 0; i < 3; ++i) out.lip[i] = (stick[i] * stick[3] + out.lip[i] * under) / (stick[3] + under);
        out.lip[3] = stick[3] + under;
    }
    out.liner = std::min(1.0f, worn.liner * amount);
    out.blush = std::min(1.0f, worn.blush * amount);
    out.gloss = std::max(out.gloss, worn.gloss * std::min(1.0f, amount));
    return out;
}

int ownSkin(const FaceLookRules& rules, bool female, float light, uint32_t seed) {
    const std::vector<ScannedSkin>& skins = rules.skins[female ? 0 : 1];
    if (skins.empty()) return 0;
    std::vector<size_t> order(skins.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return std::abs(skins[a].light - light) < std::abs(skins[b].light - light); });
    const size_t choices = std::min<size_t>(3, order.size());
    Rng rng(0x5c1a0000ull + seed, 17);
    return static_cast<int>(order[std::min(choices - 1, static_cast<size_t>(rng.unit() * static_cast<float>(choices)))]);
}

}  // namespace colony
