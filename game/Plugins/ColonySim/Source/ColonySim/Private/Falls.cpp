// How badly a fall hurts (docs/design/falls.md).
#include "ColonySim/Falls.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Parkour.h"

namespace colony {

FallRule::FallRule(const DefDatabase& defs, const Map& map) : map_(map) {
    const ParkourRules landing = parkourRulesFrom(defs);
    rules_.safeM = landing.hardFromM;
    rules_.hurt = landing.hardLandDamage;
    rules_.hurtPerM = landing.hardLandDamagePerM;
    if (const Def* def = defs.find("Rules", "FallRules")) {
        rules_.deadlyM = static_cast<float>(def->number("deadlyM", rules_.deadlyM));
        rules_.waterM = static_cast<float>(def->number("waterM", rules_.waterM));
    }
}

FallHurt FallRule::hurt(Entity pawn, float metres) const {
    FallHurt out;
    const float over = metres - rules_.safeM - spare(pawn);
    if (over >= 0.0f) {
        out.blunt = rules_.hurt + rules_.hurtPerM * over;
        out.deadly = deadly(pawn, metres);
    }
    return out;
}

bool FallRule::softAt(float x, float y, int level) const { return level == 0 && map_.waterDepthAt(x, y) >= rules_.waterM; }

}  // namespace colony
