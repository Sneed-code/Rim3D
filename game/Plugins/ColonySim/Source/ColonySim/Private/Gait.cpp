#include "ColonySim/Gait.h"

#include "ColonySim/Defs.h"

namespace colony {

GaitRules gaitRulesFrom(const DefDatabase& defs) {
    GaitRules r;
    const Def* def = defs.find("Rules", "GaitRules");
    if (def == nullptr) {
        return r;
    }
    const auto num = [&](const char* key, float& out) { out = static_cast<float>(def->number(key, out)); };
    num("walkFactor", r.walkFactor);
    num("runFactor", r.runFactor);
    num("sprintFactor", r.sprintFactor);
    num("aiEverydayFactor", r.aiEverydayFactor);
    num("sprintStaminaPerSecond", r.sprintStaminaPerSecond);
    num("breatherShare", r.breatherShare);
    num("windedRecoverShare", r.windedRecoverShare);
    num("sprintMinSpeed", r.sprintMinSpeed);
    num("aiWalkBelow", r.aiWalkBelow);
    r.sprintPauseSteps = static_cast<int>(def->number("sprintPauseSteps", r.sprintPauseSteps));
    return r;
}

const char* gaitName(Gait gait) {
    switch (gait) {
        case Gait::Walk:
            return "walk";
        case Gait::Run:
            return "run";
        case Gait::Sprint:
            return "sprint";
    }
    return "run";
}

}  // namespace colony
