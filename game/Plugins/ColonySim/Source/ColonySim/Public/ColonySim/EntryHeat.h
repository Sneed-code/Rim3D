#pragma once

#include "ColonySim/Api.h"

#include <algorithm>
#include <cmath>

namespace colony {

class DefDatabase;

// Atmospheric entry heating, the rules behind how anything plunging into the air glows (docs/design/entry-fx.md).
// Cosmetic only, never sim state: it lives in the sim plugin so it builds and is tested without Unreal. Unreal's
// UEntryFxSubsystem asks it, every frame, for each falling body (a landing pod, a ship chunk, a drop pod, a mech, any
// shape and size) how hot its air and its hull are, how far the shock wave stands off it, how long its glowing wake is,
// and how much it smokes, from three things only: the body's size along and across the way it flies, its speed and its
// height.
//
// sneed 2026-12-21: "the atmosphere entry is just a basic low poly fire thing. its just awful and trailing fumes are the
// same ... this has to be a rule too - that can be applied to other stuff of all shapes and sizes."
//
// The physics is the standard textbook set, so the look follows real entries without hand-tuned per-object numbers:
// - air: an exponential atmosphere (sea level 1.225 kg/m3, scale height 7.2 km) and the standard atmosphere's
//   temperature for the speed of sound;
// - heating at the nose: Sutton-Graves, q = k sqrt(rho / Rn) v^3, k = 1.7415e-4 for air (W/m2);
// - the hull: radiative equilibrium, sigma eps T^4 = q, reached with a lag (a thick hull heats and cools over seconds);
// - the bow shock: Billig's sphere correlations, standoff Rn 0.143 exp(3.24 / M^2), shock curvature Rn 1.143
//   exp(0.54 / (M - 1)^1.2), a hyperbola that opens to the Mach angle far behind.
// What a person sees from that (how bright, how long a wake, when smoke starts) is set by EntryRules (data/defs/Rules/
// EntryRules.json); the defaults below are its values.

namespace entry {

inline constexpr float kSeaLevelDensity = 1.225f;  // kg/m3
inline constexpr float kScaleHeightM = 7200.0f;
inline constexpr float kSuttonGraves = 1.7415e-4f;  // air, SI units
inline constexpr float kStefanBoltzmann = 5.670374e-8f;
inline constexpr float kHullEmissivity = 0.85f;
inline constexpr float kAmbientK = 288.0f;

// Air density at a height (kg/m3).
inline float airDensity(float altitudeM) {
    return kSeaLevelDensity * std::exp(-std::max(0.0f, altitudeM) / kScaleHeightM);
}

// The standard atmosphere's air temperature (K) up to 86 km, by its layers.
inline float airTemperatureK(float altitudeM) {
    const float h = std::clamp(altitudeM, 0.0f, 86000.0f);
    if (h < 11000.0f) {
        return 288.15f - 0.0065f * h;
    }
    if (h < 20000.0f) {
        return 216.65f;
    }
    if (h < 32000.0f) {
        return 216.65f + 0.001f * (h - 20000.0f);
    }
    if (h < 47000.0f) {
        return 228.65f + 0.0028f * (h - 32000.0f);
    }
    if (h < 51000.0f) {
        return 270.65f;
    }
    if (h < 71000.0f) {
        return 270.65f - 0.0028f * (h - 51000.0f);
    }
    return 214.65f - 0.002f * (h - 71000.0f);
}

inline float speedOfSound(float altitudeM) {
    return std::sqrt(1.4f * 287.05f * airTemperatureK(altitudeM));
}

// Heat flux into the nose (W/m2), Sutton-Graves.
inline float stagnationHeatFlux(float densityKgM3, float noseRadiusM, float speedMps) {
    const float rn = std::max(0.05f, noseRadiusM);
    const float v = std::max(0.0f, speedMps);
    return kSuttonGraves * std::sqrt(std::max(0.0f, densityKgM3) / rn) * v * v * v;
}

// The temperature a surface settles at when it radiates away all the heat it takes in (K).
inline float radiativeEquilibriumK(float fluxWm2) {
    const float q = std::max(0.0f, fluxWm2);
    const float t4 = q / (kStefanBoltzmann * kHullEmissivity) + kAmbientK * kAmbientK * kAmbientK * kAmbientK;
    return std::sqrt(std::sqrt(t4));
}

// Billig: how far ahead of the nose the bow shock stands (m), and its curvature at the vertex (m). Only meaningful above
// Mach 1; slower than that there is no shock and these return a far-off, flat front.
inline float shockStandoffM(float noseRadiusM, float mach) {
    const float m = std::max(1.05f, mach);
    return noseRadiusM * 0.143f * std::exp(3.24f / (m * m));
}

inline float shockCurvatureM(float noseRadiusM, float mach) {
    const float m = std::max(1.05f, mach);
    return noseRadiusM * 1.143f * std::exp(0.54f / std::pow(m - 1.0f, 1.2f));
}

// The bow shock's radius (m) a distance `behindVertexM` behind its vertex: Billig's hyperbola, a parabola near the nose
// opening to the cone `coneDeg` (at least the Mach angle) far behind.
inline float shockRadiusAt(float behindVertexM, float curvatureM, float coneDeg) {
    const float d = std::max(0.0f, behindVertexM);
    const float tanB = std::tan(std::clamp(coneDeg, 1.0f, 80.0f) * 0.0174533f);
    const float rc = std::max(1e-3f, curvatureM);
    const float a = 1.0f + d * tanB * tanB / rc;
    return rc / tanB * std::sqrt(std::max(0.0f, a * a - 1.0f));
}

// The Mach angle (degrees), the shock's far half-angle.
inline float machAngleDeg(float mach) {
    return mach <= 1.0f ? 90.0f : std::asin(1.0f / mach) * 57.29578f;
}

// A body as the air sees it: its length along the way it flies and its two widths across (m). The nose radius of a blunt
// body (a capsule's heat shield) is about half its narrower width; a pointed one has a smaller nose (bluntness below 1).
struct EntryBody {
    float lengthM = 2.0f;
    float widthM = 2.0f;
    float heightM = 2.0f;
    float bluntness = 1.0f;

    float across() const { return std::max(widthM, heightM); }
    float noseRadiusM() const { return std::max(0.05f, 0.5f * std::min(widthM, heightM) * std::clamp(bluntness, 0.1f, 2.0f)); }
    float frontalAreaM2() const { return 0.785398f * widthM * heightM; }
};

// What a person sees, turned from the physics into numbers to draw by (data/defs/Rules/EntryRules.json).
struct EntryRules {
    // Plasma glow (0 to 1) climbs with the log of the heat flux from glowFluxOn to glowFluxFull (W/m2), and needs the air
    // to ionise: a shock layer lights from ionStartMps and is fully lit by ionFullMps.
    float glowFluxOn = 3.0e4f;
    float glowFluxFull = 2.0e6f;
    float ionStartMps = 1800.0f;
    float ionFullMps = 4000.0f;
    // The glowing wake behind the body, in its widths, from no glow to full; the ionised trail's life (s).
    float wakeWidthsMin = 4.0f;
    float wakeWidthsMax = 28.0f;
    float trailSecondsMin = 0.4f;
    float trailSecondsMax = 2.2f;
    // The shock's far cone is drawn at least this wide (deg): the true Mach angle at Mach 20 is 3 degrees and the layer
    // you see is the hot gas inside it, which spreads wider.
    float minConeDeg = 9.0f;
    // The hull: seconds to come up to heat and (slower) to cool; it glows from glowFromK; it smokes (ablating, outgassing)
    // between smokeFromK and smokeFullK.
    float hullHeatSeconds = 1.5f;
    float hullCoolSeconds = 6.0f;
    float hullGlowFromK = 800.0f;
    float smokeFromK = 650.0f;
    float smokeFullK = 1700.0f;
    float hullMaxK = 3200.0f;
    // Smoke puffs one per smokeSpacingWidths of the body's width flown, living smokeSeconds (bigger bodies' smoke lingers
    // longer: times sqrt(width)).
    float smokeSpacingWidths = 0.6f;
    float smokeSeconds = 9.0f;
    // Burning flakes shed a second per square metre of front at full glow; the light it gives (candelas per square metre).
    float sparksPerM2 = 6.0f;
    float lightPerM2 = 160000.0f;
};

// The rules from data/defs/Rules/EntryRules.json (any number missing keeps its default above).
COLONY_API EntryRules entryRulesFrom(const DefDatabase& defs);

// The whole look of one body at one moment.
struct EntryLook {
    float density = 0.0f;   // kg/m3
    float mach = 0.0f;
    float fluxWm2 = 0.0f;   // into the nose
    float plasma = 0.0f;    // 0 none to 1 full shock-layer glow
    float hullTargetK = kAmbientK;  // where the nose's skin is heading
    float standoffM = 0.0f;
    float shockCurvatureM = 0.0f;
    float coneDeg = 90.0f;
    float wakeM = 0.0f;
    float trailSeconds = 0.0f;
    float sparksPerSecond = 0.0f;
    float lightCandelas = 0.0f;
};

inline float smooth01(float edge0, float edge1, float x) {
    if (edge1 <= edge0) {
        return x >= edge1 ? 1.0f : 0.0f;
    }
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline EntryLook evaluate(const EntryRules& rules, const EntryBody& body, float speedMps, float altitudeM) {
    EntryLook look;
    const float v = std::max(0.0f, speedMps);
    look.density = airDensity(altitudeM);
    look.mach = v / speedOfSound(altitudeM);
    const float rn = body.noseRadiusM();
    look.fluxWm2 = stagnationHeatFlux(look.density, rn, v);
    look.hullTargetK = std::min(rules.hullMaxK, radiativeEquilibriumK(look.fluxWm2));
    float glow = 0.0f;
    if (look.fluxWm2 > rules.glowFluxOn && rules.glowFluxFull > rules.glowFluxOn) {
        glow = std::clamp(std::log(look.fluxWm2 / rules.glowFluxOn) / std::log(rules.glowFluxFull / rules.glowFluxOn), 0.0f, 1.0f);
    }
    look.plasma = glow * smooth01(rules.ionStartMps, rules.ionFullMps, v);
    if (look.mach > 1.0f) {
        look.standoffM = shockStandoffM(rn, look.mach);
        look.shockCurvatureM = shockCurvatureM(rn, look.mach);
        look.coneDeg = std::max(rules.minConeDeg, machAngleDeg(look.mach));
    }
    const float across = body.across();
    look.wakeM = across * (rules.wakeWidthsMin + (rules.wakeWidthsMax - rules.wakeWidthsMin) * look.plasma) * (look.plasma > 0.0f ? 1.0f : 0.0f);
    look.trailSeconds = look.plasma > 0.0f ? rules.trailSecondsMin + (rules.trailSecondsMax - rules.trailSecondsMin) * look.plasma : 0.0f;
    look.sparksPerSecond = rules.sparksPerM2 * body.frontalAreaM2() * look.plasma * look.plasma;
    look.lightCandelas = rules.lightPerM2 * body.frontalAreaM2() * std::pow(look.plasma, 1.5f);
    return look;
}

// The nose's skin temperature one step on: it heats toward `targetK` over hullHeatSeconds and cools over hullCoolSeconds.
inline float stepHullK(const EntryRules& rules, float currentK, float targetK, float seconds) {
    const float tau = targetK > currentK ? rules.hullHeatSeconds : rules.hullCoolSeconds;
    if (tau <= 0.0f) {
        return targetK;
    }
    const float k = 1.0f - std::exp(-std::max(0.0f, seconds) / tau);
    return currentK + (targetK - currentK) * k;
}

// How hard the hull glows (0 to 1, the nose) and smokes (0 to 1) at a skin temperature.
inline float hullGlow(const EntryRules& rules, float hullK) {
    return smooth01(rules.hullGlowFromK, rules.hullGlowFromK + 900.0f, hullK);
}

inline float hullSmoke(const EntryRules& rules, float hullK) {
    return smooth01(rules.smokeFromK, rules.smokeFullK, hullK);
}

// A hot body's colour (linear RGB, brightest channel 1), the usual fit to the blackbody curve, 1000 K to 40000 K.
struct EntryColour {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
};

inline EntryColour blackbody(float kelvin) {
    const float t = std::clamp(kelvin, 1000.0f, 40000.0f) / 100.0f;
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    if (t <= 66.0f) {
        g = 0.3900816f * std::log(t) - 0.6318414f;
        b = t <= 19.0f ? 0.0f : 0.5432068f * std::log(t - 10.0f) - 1.1962541f;
    } else {
        r = 1.2929362f * std::pow(t - 60.0f, -0.1332048f);
        g = 1.1298909f * std::pow(t - 60.0f, -0.0755148f);
    }
    const auto lin = [](float c) { return std::pow(std::clamp(c, 0.0f, 1.0f), 2.2f); };
    EntryColour colour{lin(r), lin(g), lin(b)};
    const float top = std::max({colour.r, colour.g, colour.b, 1e-4f});
    colour.r /= top;
    colour.g /= top;
    colour.b /= top;
    return colour;
}

}  // namespace entry
}  // namespace colony
