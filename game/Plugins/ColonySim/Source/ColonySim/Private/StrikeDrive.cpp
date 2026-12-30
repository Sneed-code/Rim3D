#include "ColonySim/StrikeDrive.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {
float strikeSmooth(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}
}  // namespace

StrikeBody strikeBody(float t, float hitAt, float size, float room, float kg, const StrikeRules& rules) {
    StrikeBody out;
    if (!(hitAt > 0.0f) || !(t > 0.0f) || !(size > 0.0f)) {
        return out;
    }
    const float most = std::max(0.0f, room);
    const float reach = std::min(rules.reachShare * size, most);
    // Little room: it goes in less, so it leans in less too.
    const float full = rules.reachShare > 0.0f ? reach / (rules.reachShare * size) : 0.0f;
    if (t < hitAt) {
        const float u = t / hitAt;
        const float share = std::clamp(rules.windupShare, 0.05f, 0.95f);
        const float back = strikeSmooth(u / share);
        const float drive = std::pow(std::clamp((u - share) / (1.0f - share), 0.0f, 1.0f), 2.2f);  // faster and faster into the blow
        out.ahead = -rules.backShare * size * back * (1.0f - drive) + reach * drive;
        out.up = -rules.crouchShare * size * back * (1.0f - drive) - rules.diveShare * size * drive;
        out.pitchDeg = rules.backPitchDeg * back * (1.0f - drive) - rules.reachPitchDeg * full * drive;
    } else {
        const float s = t - hitAt;
        const float slow = std::clamp(std::pow(std::max(kg, 1.0f) / 70.0f, 0.25f), 0.6f, 2.2f);
        const float gather = std::max(0.05f, rules.gatherSeconds * slow);
        const float sink = std::sin(3.14159265f * std::min(1.0f, s / gather));
        const float left = 1.0f - strikeSmooth((s - 0.25f * gather) / gather);
        out.ahead = reach * left + rules.followShare * size * full * sink;
        out.up = -rules.diveShare * size * left - 0.6f * rules.followShare * size * sink;
        out.pitchDeg = -rules.reachPitchDeg * full * left;
    }
    out.ahead = std::min(out.ahead, most);
    return out;
}

float strikeClipRate(float sinceStruck, const StrikeRules& rules) {
    return sinceStruck >= 0.0f && sinceStruck < rules.stopSeconds ? rules.stopRate : 1.0f;
}

float strikeWeight(float attackerKg, float struckKg, float most) {
    if (!(attackerKg > 0.0f) || !(struckKg > 0.0f)) {
        return 1.0f;
    }
    const float ratio = attackerKg / struckKg;
    if (ratio > 0.75f && ratio < 1.35f) {
        return 1.0f;  // near enough equals: people keep the push their weapons were tuned with
    }
    const float top = std::max(1.0f, most);
    return std::clamp(std::sqrt(ratio), 1.0f / top, top);
}

}  // namespace colony
