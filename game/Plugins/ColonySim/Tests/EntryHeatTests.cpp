#include "doctest.h"

#include "ColonySim/Defs.h"
#include "ColonySim/EntryHeat.h"

#include <string>
#include <vector>

using namespace colony::entry;

namespace {

EntryBody entryPod() {
    EntryBody pod;
    pod.lengthM = 2.7f;
    pod.widthM = 1.8f;
    pod.heightM = 1.8f;
    return pod;
}

}  // namespace

TEST_CASE("entry: air thins and cools with height as the standard atmosphere") {
    CHECK(airDensity(0.0f) == doctest::Approx(1.225f));
    CHECK(airDensity(7200.0f) == doctest::Approx(1.225f / 2.71828f).epsilon(0.001));
    CHECK(airTemperatureK(0.0f) == doctest::Approx(288.15f));
    CHECK(airTemperatureK(15000.0f) == doctest::Approx(216.65f));
    CHECK(speedOfSound(0.0f) == doctest::Approx(340.3f).epsilon(0.01));
    CHECK(speedOfSound(15000.0f) == doctest::Approx(295.1f).epsilon(0.01));
}

TEST_CASE("entry: nose heating follows Sutton-Graves and the skin its radiative equilibrium") {
    // A 1 m nose at 7 km/s at 60 km: about 0.6 MW/m2 (a capsule's heating is in the megawatts per square metre).
    const float q = stagnationHeatFlux(airDensity(60000.0f), 1.0f, 7000.0f);
    CHECK(q > 3.0e5f);
    CHECK(q < 1.5e6f);
    // Heating goes with the cube of speed, and a sharper nose heats more.
    CHECK(stagnationHeatFlux(0.01f, 1.0f, 2000.0f) == doctest::Approx(8.0f * stagnationHeatFlux(0.01f, 1.0f, 1000.0f)));
    CHECK(stagnationHeatFlux(0.01f, 0.25f, 1000.0f) == doctest::Approx(2.0f * stagnationHeatFlux(0.01f, 1.0f, 1000.0f)));
    // 1 MW/m2 holds a skin at about 2100 K; nothing holds it at the air's.
    CHECK(radiativeEquilibriumK(1.0e6f) == doctest::Approx(2130.0f).epsilon(0.02));
    CHECK(radiativeEquilibriumK(0.0f) == doctest::Approx(kAmbientK));
}

TEST_CASE("entry: the bow shock stands off a blunt nose and opens to the Mach cone") {
    // Billig at high Mach: the standoff is about 0.14 of the nose radius, the vertex curvature about 1.15.
    CHECK(shockStandoffM(1.0f, 20.0f) == doctest::Approx(0.144f).epsilon(0.02));
    CHECK(shockCurvatureM(1.0f, 20.0f) == doctest::Approx(1.17f).epsilon(0.02));
    // Slower, the shock stands further off.
    CHECK(shockStandoffM(1.0f, 2.0f) > shockStandoffM(1.0f, 10.0f));
    // Near the vertex it is a parabola (r^2 = 2 Rc d); far behind it grows by the cone's tangent.
    const float near = shockRadiusAt(0.01f, 1.0f, 10.0f);
    CHECK(near == doctest::Approx(std::sqrt(2.0f * 0.01f)).epsilon(0.02));
    const float far1 = shockRadiusAt(200.0f, 1.0f, 10.0f);
    const float far2 = shockRadiusAt(300.0f, 1.0f, 10.0f);
    CHECK((far2 - far1) / 100.0f == doctest::Approx(std::tan(10.0f * 0.0174533f)).epsilon(0.02));
    CHECK(machAngleDeg(2.0f) == doctest::Approx(30.0f));
}

TEST_CASE("entry: a pod plunging glows hot high up and has cooled to nothing at parachute speeds") {
    const EntryRules rules;
    const EntryBody pod = entryPod();
    const EntryLook high = evaluate(rules, pod, 6500.0f, 42000.0f);
    const EntryLook mid = evaluate(rules, pod, 3500.0f, 25000.0f);
    const EntryLook low = evaluate(rules, pod, 180.0f, 1200.0f);
    CHECK(high.plasma > 0.85f);
    CHECK(mid.plasma > 0.3f);
    CHECK(mid.plasma < high.plasma);
    CHECK(low.plasma == 0.0f);
    CHECK(low.wakeM == 0.0f);
    CHECK(high.hullTargetK > 2000.0f);
    CHECK(high.hullTargetK <= rules.hullMaxK);
    CHECK(high.mach > 20.0f);
    CHECK(high.wakeM > 20.0f * pod.across());
    CHECK(high.standoffM == doctest::Approx(0.143f * pod.noseRadiusM()).epsilon(0.05));
    CHECK(high.sparksPerSecond > mid.sparksPerSecond);
    CHECK(high.lightCandelas > mid.lightCandelas);
}

TEST_CASE("entry: the same rules fit any size: a big body glows more, makes a longer wake and more light") {
    const EntryRules rules;
    EntryBody chunk;
    chunk.lengthM = 0.6f;
    chunk.widthM = 0.5f;
    chunk.heightM = 0.4f;
    EntryBody ship;
    ship.lengthM = 30.0f;
    ship.widthM = 12.0f;
    ship.heightM = 8.0f;
    const EntryLook small = evaluate(rules, chunk, 5000.0f, 40000.0f);
    const EntryLook big = evaluate(rules, ship, 5000.0f, 40000.0f);
    // Sutton-Graves: the smaller nose takes MORE heat per square metre (its skin is hotter) ...
    CHECK(small.fluxWm2 > big.fluxWm2);
    CHECK(small.hullTargetK > big.hullTargetK);
    // ... but the big body's wake, light and shed sparks are far bigger, all in proportion to its size.
    CHECK(big.wakeM > 10.0f * small.wakeM);
    CHECK(big.lightCandelas > 100.0f * small.lightCandelas);
    CHECK(big.standoffM > small.standoffM);
    // A pointed nose heats more than a blunt one of the same width.
    EntryBody dart = chunk;
    dart.bluntness = 0.3f;
    CHECK(evaluate(rules, dart, 5000.0f, 40000.0f).fluxWm2 > small.fluxWm2);
}

TEST_CASE("entry: the hull heats over seconds and cools more slowly, glowing then smoking as it cools") {
    const EntryRules rules;
    float k = kAmbientK;
    for (int i = 0; i < 60; ++i) {
        k = stepHullK(rules, k, 2400.0f, 1.0f / 30.0f);
    }
    // Two seconds at 1.5 s: most of the way up.
    CHECK(k > 1700.0f);
    CHECK(k < 2400.0f);
    const float hot = k;
    for (int i = 0; i < 60; ++i) {
        k = stepHullK(rules, k, kAmbientK, 1.0f / 30.0f);
    }
    // Cooling is slower: after the same two seconds it is still glowing.
    CHECK(hot - k < 0.5f * (hot - kAmbientK));
    CHECK(hullGlow(rules, k) > 0.3f);
    CHECK(hullSmoke(rules, k) > 0.5f);
    CHECK(hullGlow(rules, 500.0f) == 0.0f);
    CHECK(hullSmoke(rules, 500.0f) == 0.0f);
}

TEST_CASE("entry: blackbody colours run red to white") {
    const EntryColour red = blackbody(1200.0f);
    const EntryColour white = blackbody(6600.0f);
    const EntryColour blue = blackbody(12000.0f);
    CHECK(red.r == doctest::Approx(1.0f));
    CHECK(red.b < 0.05f);
    CHECK(red.g < 0.3f);
    CHECK(white.g > 0.9f);
    CHECK(white.b > 0.85f);
    CHECK(blue.b == doctest::Approx(1.0f));
}

TEST_CASE("entry: EntryRules def loads and matches the built-in defaults") {
    colony::DefDatabase defs;
    std::vector<std::string> errors;
    colony::DefDatabase::loadDirectory(COLONY_DATA_DIR, defs, errors);
    const bool found = defs.find("Rules", "EntryRules") != nullptr;
    CHECK(found);
    if (!found) {
        return;
    }
    const EntryRules fromDef = entryRulesFrom(defs);
    const EntryRules builtIn;
    CHECK(fromDef.glowFluxFull == doctest::Approx(builtIn.glowFluxFull));
    CHECK(fromDef.hullCoolSeconds == doctest::Approx(builtIn.hullCoolSeconds));
    CHECK(fromDef.smokeSpacingWidths == doctest::Approx(builtIn.smokeSpacingWidths));
    CHECK(fromDef.lightPerM2 == doctest::Approx(builtIn.lightPerM2));
}
