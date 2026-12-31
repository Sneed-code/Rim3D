// The wind a blast makes (BlastAir.h), and that cloth takes it.

#include "ColonySim/BlastAir.h"
#include "ColonySim/ClothMotion.h"

#include "doctest.h"

#include <cmath>

using namespace colony;

TEST_CASE("Blast air: a front, a shove out, a pull back, then still") {
    BlastAirs airs;
    CHECK(airs.still());
    airs.add({{0.0f, 0.0f, 1.0f}, 4.5f, blastAirSpeed(4.5f, true), 0.0f, false});
    const cloth::Vec close{3.0f, 0.0f, 1.0f};
    CHECK(airs.airAt({9.0f, 0.0f, 1.0f}, 1.0f).x == 0.0f);  // it has not come that far yet
    float most = 0.0f, least = 0.0f, mostFar = 0.0f;
    for (int i = 0; i < 300; ++i) {
        most = std::max(most, airs.airAt(close, 1.0f).x);
        least = std::min(least, airs.airAt(close, 1.0f).x);
        mostFar = std::max(mostFar, airs.airAt({15.0f, 0.0f, 1.0f}, 1.0f).x);
        airs.pass(0.01f);
    }
    CHECK(most > 8.0f);
    CHECK(least < -0.5f);
    CHECK(least > -0.3f * most);
    CHECK(mostFar > 0.3f);
    CHECK(mostFar < 0.3f * most);
    CHECK(airs.still());
}

TEST_CASE("Blast air: a roof keeps most of it on its own side") {
    BlastAir b{{0.0f, 0.0f, 1.0f}, 3.0f, 20.0f, 0.05f, true};
    const cloth::Vec p{2.0f, 0.0f, 1.0f};
    CHECK(blastAirAt(b, p, 0.0f).x > 4.0f * blastAirAt(b, p, 1.0f).x);
    b.indoors = false;
    CHECK(blastAirAt(b, p, 1.0f).x > 4.0f * blastAirAt(b, p, 0.0f).x);
}

TEST_CASE("Blast air: more than there is room for take the oldest one's place") {
    BlastAirs airs;
    for (int i = 0; i < 12; ++i) {
        airs.add({{static_cast<float>(i), 0.0f, 0.0f}, 5.0f, 20.0f, 0.0f, false});
        airs.pass(0.01f);
    }
    float first = 1000.0f;
    for (const BlastAir& b : airs.all) {
        first = std::min(first, b.at.x);
    }
    CHECK(first == 6.0f);
}
