#include "ColonySim/EntryHeat.h"

#include "ColonySim/Defs.h"

namespace colony::entry {

EntryRules entryRulesFrom(const DefDatabase& defs) {
    EntryRules rules;
    const Def* def = defs.find("Rules", "EntryRules");
    if (def == nullptr) {
        return rules;
    }
    const auto read = [def](const char* name, float& value) { value = static_cast<float>(def->number(name, value)); };
    read("glowFluxOn", rules.glowFluxOn);
    read("glowFluxFull", rules.glowFluxFull);
    read("ionStartMps", rules.ionStartMps);
    read("ionFullMps", rules.ionFullMps);
    read("wakeWidthsMin", rules.wakeWidthsMin);
    read("wakeWidthsMax", rules.wakeWidthsMax);
    read("trailSecondsMin", rules.trailSecondsMin);
    read("trailSecondsMax", rules.trailSecondsMax);
    read("minConeDeg", rules.minConeDeg);
    read("hullHeatSeconds", rules.hullHeatSeconds);
    read("hullCoolSeconds", rules.hullCoolSeconds);
    read("hullGlowFromK", rules.hullGlowFromK);
    read("smokeFromK", rules.smokeFromK);
    read("smokeFullK", rules.smokeFullK);
    read("hullMaxK", rules.hullMaxK);
    read("smokeSpacingWidths", rules.smokeSpacingWidths);
    read("smokeSeconds", rules.smokeSeconds);
    read("sparksPerM2", rules.sparksPerM2);
    read("lightPerM2", rules.lightPerM2);
    return rules;
}

}  // namespace colony::entry
