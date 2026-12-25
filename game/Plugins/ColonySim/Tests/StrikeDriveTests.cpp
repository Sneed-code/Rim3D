#include "ColonySim/StrikeDrive.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>

using namespace colony;

// These tests check docs/design/insect-motion.md "Hits".

TEST_CASE("Strike: the body draws back, drives in fastest as the blow lands, and gathers itself without a jump") {
    const float hit = 0.6f;
    float backMost = 0.0f;
    float fastest = 0.0f;
    float fastestAt = 0.0f;
    StrikeBody was;
    for (int i = 1; i <= 400; ++i) {
        const float t = static_cast<float>(i) * 0.005f;
        const StrikeBody b = strikeBody(t, hit, 1.0f, 10.0f, 220.0f);
        CHECK(std::fabs(b.ahead - was.ahead) < 0.03f);  // no jump, the blow itself included
        CHECK(std::fabs(b.up - was.up) < 0.02f);
        CHECK(std::fabs(b.pitchDeg - was.pitchDeg) < 1.2f);
        backMost = std::min(backMost, b.ahead);
        if (b.ahead - was.ahead > fastest) {
            fastest = b.ahead - was.ahead;
            fastestAt = t;
        }
        CHECK(b.up <= 1e-5f);
        was = b;
    }
    CHECK(backMost < -0.10f);
    CHECK(fastestAt > 0.55f);
    CHECK(fastestAt <= hit + 0.006f);
    CHECK(std::fabs(was.ahead) < 1e-3f);  // back where it stood
    CHECK(std::fabs(was.up) < 1e-3f);
}

TEST_CASE("Strike: the body never goes further than its room, and a heavy one takes longer to gather") {
    for (const float room : {-1.0f, 0.0f, 0.07f, 0.2f}) {
        for (int i = 0; i < 300; ++i) {
            CHECK(strikeBody(static_cast<float>(i) * 0.01f, 0.5f, 1.3f, room, 220.0f).ahead <= std::max(0.0f, room) + 1e-6f);
        }
    }
    CHECK(strikeBody(1.0f, 0.5f, 1.0f, 1.0f, 900.0f).ahead > strikeBody(1.0f, 0.5f, 1.0f, 1.0f, 20.0f).ahead + 0.03f);
    CHECK(strikeBody(0.4f, 0.0f, 1.0f, 1.0f, 70.0f).ahead == 0.0f);  // no blow in the clip: nothing
}

TEST_CASE("Strike: a blow is as heavy as the one who gives it") {
    CHECK(strikeWeight(70.0f, 80.0f, 1.8f) == 1.0f);
    CHECK(strikeWeight(220.0f, 70.0f, 1.8f) == doctest::Approx(std::sqrt(220.0f / 70.0f)));
    CHECK(strikeWeight(5000.0f, 70.0f, 1.8f) == doctest::Approx(1.8f));
    CHECK(strikeWeight(2.0f, 70.0f, 1.8f) == doctest::Approx(1.0f / 1.8f));
    CHECK(strikeClipRate(0.01f) < 0.5f);
    CHECK(strikeClipRate(-1.0f) == 1.0f);
    CHECK(strikeClipRate(0.1f) == 1.0f);
}
