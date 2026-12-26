#include "ColonySim/LivingFace.h"

#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kFaceTwoPi = 6.2831853f;

float faceUnit(float v) { return std::clamp(v, 0.0f, 1.0f); }

// Never still and never the same twice in a while: two slow waves whose lengths don't fit into each other. -1 to 1.
float faceDrift(float seconds, float each, float phase) {
    const float turn = kFaceTwoPi * seconds / (2.0f * std::max(each, 0.1f));
    return 0.6f * std::sin(turn + phase) + 0.4f * std::sin(turn * 1.618f + phase * 2.3f);
}

}  // namespace

LivingFaceRules LivingFaceRules::read(const DefDatabase& defs) {
    LivingFaceRules r;
    const Def* def = defs.find("Rules", "LivingFace");
    if (def == nullptr) return r;
    const auto num = [&](const char* key, float& value) { value = std::max(0.0f, static_cast<float>(def->number(key, value))); };
    const auto span = [&](const char* key, float (&value)[2]) {
        value[0] = std::max(0.0f, static_cast<float>(def->numberAt(key, 0, value[0])));
        value[1] = std::max(value[0], static_cast<float>(def->numberAt(key, 1, value[1])));
    };
    span("lid", r.lid);
    num("lidTired", r.lidTired);
    num("lidOld", r.lidOld);
    span("squint", r.squint);
    span("browIn", r.browIn);
    span("browOut", r.browOut);
    span("corner", r.corner);
    num("cornerSad", r.cornerSad);
    span("part", r.part);
    num("mouthSide", r.mouthSide);
    num("uneven", r.uneven);
    r.uneven = std::min(r.uneven, 0.6f);
    num("drift", r.drift);
    num("driftSeconds", r.driftSeconds);
    return r;
}

LivingFace livingFace(const LivingFaceRules& rules, const LivingFaceInput& in) {
    // Every number of a person is drawn in the same order, so each stays theirs whatever else changes.
    Rng rng(0x51f0ace5u + in.person);
    const auto pick = [&rng](const float (&range)[2]) { return rng.range(range[0], range[1]); };
    const auto lean = [&rng]() { return rng.range(-0.5f, 0.5f) + rng.range(-0.5f, 0.5f); };  // -1 to 1, mostly near 0
    const auto sway = [&](float phase) { return rules.drift * faceDrift(in.seconds, rules.driftSeconds, phase); };

    LivingFace face;
    float sides[3];
    for (float& side : sides) side = rules.uneven * lean();
    for (int s = 0; s < 2; ++s) {
        const float sign = s == 0 ? 1.0f : -1.0f;
        face.brows[s] = 1.0f + sign * sides[0];
        face.eyes[s] = 1.0f + sign * sides[1];
        face.mouth[s] = 1.0f + sign * sides[2];
    }
    const float phase = rng.range(0.0f, kFaceTwoPi);
    const float open = 1.0f - faceUnit(in.afraid);
    const float tired = in.rest >= 0.0f ? faceUnit(1.0f - in.rest / 0.35f) : 0.0f;  // shows under about a third
    const float sad = in.mood >= 0.0f ? faceUnit(1.0f - in.mood / 40.0f) : 0.0f;

    const float lid = pick(rules.lid) + rules.lidTired * tired + rules.lidOld * faceUnit(in.older);
    const float squint = pick(rules.squint);
    const float browOut = pick(rules.browOut);
    const float corner = pick(rules.corner);
    for (int s = 0; s < 2; ++s) {
        face.blink[s] = std::max(0.0f, lid * face.eyes[s] + 0.4f * sway(phase)) * open;
        face.squint[s] = std::max(0.0f, squint * face.eyes[s] + 0.5f * sway(phase + 1.1f)) * open;
        face.browOuterUp[s] = std::max(0.0f, browOut * face.brows[s] + sway(phase + 2.3f));
        face.smile[s] = std::max(0.0f, (corner * (1.0f - sad)) * face.mouth[s] + (1.0f - sad) * sway(phase + 3.7f));
        face.frown[s] = rules.cornerSad * sad * face.mouth[s];
    }
    face.browInnerUp = std::max(0.0f, pick(rules.browIn) + sway(phase + 4.1f));
    face.jawOpen = std::max(0.0f, pick(rules.part) + 0.3f * sway(phase + 5.3f));
    const float side = rules.mouthSide * lean();
    face.mouthSide[side > 0.0f ? 0 : 1] = std::fabs(side);
    return face;
}

}  // namespace colony
