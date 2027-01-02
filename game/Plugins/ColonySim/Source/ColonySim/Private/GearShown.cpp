#include "ColonySim/GearShown.h"

#include "ColonySim/Facilities.h"
#include "ColonySim/Genes.h"

#include <algorithm>
#include <cmath>

namespace colony {

ShieldPlace shieldPlaceFor(const GearUse& use) {
    if (use.slung || use.noArm || use.carrying || use.carried || use.asleep) {
        return ShieldPlace::Hidden;
    }
    if (use.armBusy) {
        return backGearShown(use) ? ShieldPlace::Back : ShieldPlace::Hidden;
    }
    return ShieldPlace::Arm;
}

bool backGearShown(const GearUse& use) { return !use.winged && !use.carrying && !use.carried; }

bool putAwayShown(const GearUse& use) { return !use.winged; }

bool ownWings(const DefDatabase& defs, const ExtraGenes& extra) {
    return std::any_of(extra.genes.begin(), extra.genes.end(), [&defs](const std::string& name) {
        const Def* gene = defs.find("Genes", name);
        return gene != nullptr && gene->has("visual.wings");
    });
}

bool lineageHasWings(const DefDatabase& defs, const Def& lineage) {
    return lineageGeneWith(defs, lineage, "visual.wings") != nullptr || lineageGeneWith(defs, lineage, "visual.harpyParts") != nullptr;
}

ShieldFit shieldFitOf(const std::vector<std::array<float, 3>>& points) {
    constexpr float kBarHalf = 1.2f;    // half the grip bar's thickness
    constexpr float kFistBehind = 7.0f;  // the hand's grip behind a plate with no bar
    constexpr float kFlat = 2.0f;       // a middle standing back less than this from the plate beside it has no bar
    ShieldFit fit;
    if (points.empty()) {
        return fit;
    }
    std::array<float, 3> lo = points.front();
    std::array<float, 3> hi = points.front();
    for (const std::array<float, 3>& p : points) {
        for (size_t a = 0; a < 3; ++a) {
            lo[a] = std::min(lo[a], p[a]);
            hi[a] = std::max(hi[a], p[a]);
        }
    }
    fit.midY = 0.5f * (lo[1] + hi[1]);
    fit.midZ = 0.5f * (lo[2] + hi[2]);
    fit.frontX = hi[0];
    // The bar is within a hand of the middle; the plate is seen above and below the arm, past the straps.
    float bar = hi[0];
    float plate = hi[0];
    bool sawBar = false;
    bool sawPlate = false;
    for (const std::array<float, 3>& p : points) {
        const float y = std::fabs(p[1] - fit.midY);
        const float z = std::fabs(p[2] - fit.midZ);
        if (y <= 12.0f && z <= 8.0f) {
            bar = std::min(bar, p[0]);
            sawBar = true;
        } else if (y <= 18.0f && z >= 9.0f && z <= 20.0f) {
            plate = std::min(plate, p[0]);
            sawPlate = true;
        }
    }
    fit.plateX = sawPlate ? plate : lo[0];
    fit.hasGrip = sawBar && sawPlate && bar < plate - kFlat;
    if (!fit.hasGrip) {
        fit.gripX = fit.plateX - kFistBehind;
        return fit;
    }
    fit.gripX = bar + kBarHalf;
    float sum = 0.0f;
    int n = 0;
    for (const std::array<float, 3>& p : points) {
        if (std::fabs(p[1] - fit.midY) <= 12.0f && std::fabs(p[2] - fit.midZ) <= 8.0f && p[0] <= bar + 2.0f * kBarHalf) {
            sum += p[1] - fit.midY;
            ++n;
        }
    }
    const float along = sum / static_cast<float>(std::max(n, 1));
    // Within 2 cm of the middle it is a centre grip: no side to choose.
    fit.mirror = along < -2.0f;
    fit.gripY = std::fabs(along) <= 2.0f ? 0.0f : std::fabs(along);
    return fit;
}

float shieldPushOut(const ShieldFit& fit, float armOut, float size) {
    return std::clamp(armOut - (fit.plateX - fit.gripX) * size, 0.0f, 12.0f);
}

}  // namespace colony
