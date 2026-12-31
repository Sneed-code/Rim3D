// A pre-made building of the game in the city (docs/design/city-rooms.md "Whole buildings"): the rules only keep its ground free, pave the
// street before its front and light it. The building itself is walls, doors and beds like the colony's own (CityPresets.cpp).
#include <algorithm>
#include <cmath>

#include "CityVenueKit.h"

namespace colony::district {

void dressPreset(VenueSite& s) {
    const double hw = s.info.halfWidth;
    const double front = -s.info.halfDepth;
    const double street = s.venue.street;
    if (street < 1.0) {
        return;
    }
    s.paving(-hw, hw, front, front + street + 1.0);
    Rng rng = s.stream("front");
    const int posts = std::max(2, static_cast<int>(2.0 * hw / 5.0));
    for (int i = 0; i <= posts; ++i) {
        const double x = -hw + 0.6 + (2.0 * hw - 1.2) * i / posts;
        if (i % 3 == 1 || !s.clear(x, front + 0.7, 0.4)) {
            continue;  // carts and stretchers go through between them
        }
        s.e.piece("VN_GA_Bollard", x, front + 0.7, 0.0, rng).lit = 1.0f;
        s.e.light("lantern", x, front + 0.7, 1.1, 2600, 9);
    }
    for (const double x : {-hw + 2.0, hw - 2.0}) {
        s.palm(x, front + 0.5 * street, rng);
    }
    const int folk = 4 + static_cast<int>(hw / 4.0);
    for (int i = 0; i < folk; ++i) {
        s.e.person(chance(rng, 0.6) ? "walk" : "chat", (2.0 * rng.unit() - 1.0) * (hw - 4.0), front + 2.0 + (street - 3.0) * rng.unit(), 0.02, 360.0 * rng.unit(), rng);
    }
}

}  // namespace colony::district
