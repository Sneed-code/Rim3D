#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"

#include <functional>

namespace colony {

class DefDatabase;
class Map;

// How badly a fall hurts (sneed 2026-12-23: "a very high height is kill ... unless its water", docs/design/falls.md): the one
// rule for whoever steps off an edge (Parkour.h) and whoever is flung or dropped through the air (Thrown.h).
struct FallRules {
    float safeM = 5.0f;     // it lands on its feet unhurt from this high (ParkourRules hardFromM)...
    float hurt = 6.0f;      // ...from higher it takes this much blunt damage (hardLandDamage)...
    float hurtPerM = 3.0f;  // ...and this for every metre over it (hardLandDamagePerM)
    float deadlyM = 25.0f;  // from here nobody lives
    float waterM = 1.4f;    // water this deep takes the whole fall
};

struct FallHurt {
    float blunt = 0.0f;
    bool deadly = false;
};

class COLONY_API FallRule {
public:
    FallRule(const DefDatabase& defs, const Map& map);

    const FallRules& rules() const { return rules_; }
    // Metres more a pawn can fall than anyone else, over both the safe and the deadly height (a talent; 0 without). Unset: 0.
    void setSpare(std::function<float(Entity)> spare) { spare_ = std::move(spare); }
    float spare(Entity pawn) const { return spare_ ? spare_(pawn) : 0.0f; }

    // Whether a fall of `metres` ends in a hard landing for this pawn (on ground: water is asked about by its place).
    bool hard(Entity pawn, float metres) const { return metres >= rules_.safeM + spare(pawn); }
    bool deadly(Entity pawn, float metres) const { return metres >= rules_.deadlyM + spare(pawn); }
    // The hurt of coming down on hard ground from `metres`; none when it isn't hard.
    FallHurt hurt(Entity pawn, float metres) const;
    // Whether the water at (x, y) is deep enough to fall into from any height.
    bool softAt(float x, float y, int level) const;

private:
    const Map& map_;
    FallRules rules_;
    std::function<float(Entity)> spare_;
};

}  // namespace colony
