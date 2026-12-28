#include "ColonySim/CarryPose.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace colony;
using namespace colony::carrypose;

// docs/design/pawn-carry.md: a limp body flush on any back, and the carrier's elbows out of its legs.

namespace {

// A made-up back, cm: up the spine from the hips, with shoulder blades that stand `blades` proud, a small of the back
// `hollow` deep and a seat that comes out again; half as wide as `half`.
struct CarryBack {
    float blades = 1.5f;
    float hollow = 2.0f;
    float half = 17.0f;
    float size = 1.0f;
};

float carryProfile(const CarryBack& b, float up, float right) {
    const float u = up / b.size;
    const float round = 0.018f * right * right / b.size;  // the ribs fall away to the sides
    const float blade = b.blades * std::exp(-(u + 6.0f) * (u + 6.0f) / 90.0f) * std::exp(-(std::fabs(right) - 8.0f) * (std::fabs(right) - 8.0f) / 40.0f);
    const float loin = -b.hollow * std::exp(-(u + 32.0f) * (u + 32.0f) / 110.0f);
    return 12.0f * b.size + blade + loin - round;
}

std::vector<BackPoint> carryMine(const CarryBack& b) {
    std::vector<BackPoint> out;
    for (float up = -52.0f * b.size; up <= 6.0f; up += 0.8f) {
        for (float right = -b.half; right <= b.half; right += 1.0f) out.push_back({up, right, carryProfile(b, up, right)});
    }
    return out;
}

// The other back, facing away from it, `off` cm further out than it will lie.
std::vector<BackPoint> carryTheirs(const CarryBack& b, float off) {
    std::vector<BackPoint> out = carryMine(b);
    for (BackPoint& p : out) p.back = 24.0f + off - p.back;
    return out;
}

BackFitInput carryPair(const CarryBack& mine, const CarryBack& theirs, float off) {
    BackFitInput in;
    in.carrier = carryMine(mine);
    in.carried = carryTheirs(theirs, off);
    in.chest = {-8.0f, 0.0f, 24.0f + off};
    return in;
}

// The move a fit asks for, made: tipped at the chest, then up and out (degrees, cm).
void carryMove(BackFitInput& in, float tilt, float slide, float push) {
    const float c = std::cos(tilt * 0.01745329252f);
    const float s = std::sin(tilt * 0.01745329252f);
    for (BackPoint& p : in.carried) {
        const float up = p.up - in.chest.up;
        const float back = p.back - in.chest.back;
        p.up = in.chest.up + up * c + back * s + slide;
        p.back = in.chest.back + back * c - up * s + push;
    }
    for (BackPoint& p : in.carriedHead) {
        const float up = p.up - in.chest.up;
        const float back = p.back - in.chest.back;
        p.up = in.chest.up + up * c + back * s + slide;
        p.back = in.chest.back + back * c - up * s + push;
    }
    in.chest.up += slide;
    in.chest.back += push;
}

const CarryBack kCarrySlim{0.8f, 1.5f, 14.0f, 0.95f};
const CarryBack kCarryBroad{3.5f, 4.0f, 21.0f, 1.08f};
const CarryBack kCarryHuge{4.0f, 4.5f, 26.0f, 1.3f};
const CarryBack kCarrySmall{0.6f, 1.0f, 11.0f, 0.75f};

double carryRoom(const ArmAside& arm, const V3& shoulder, const std::vector<Limb>& limbs) {
    double least = 1e9;
    for (const Limb& limb : limbs) {
        double s = 0.0;
        double t = 0.0;
        least = std::min(least, segmentDistance(shoulder, arm.elbow, limb.a, limb.b, s, t) - limb.room);
        least = std::min(least, segmentDistance(arm.elbow, arm.wrist, limb.a, limb.b, s, t) - limb.room);
    }
    return least;
}

}  // namespace

TEST_CASE("CarryPose: any back lies flush on any other, however far off or deep it starts") {
    const CarryBack backs[] = {kCarrySlim, kCarryBroad, kCarryHuge, kCarrySmall, CarryBack{}};
    for (const CarryBack& mine : backs) {
        for (const CarryBack& theirs : backs) {
            for (const float off : {-3.0f, 6.0f}) {
                CAPTURE(mine.half);
                CAPTURE(theirs.half);
                CAPTURE(off);
                const BackFit fit = fitBacks(carryPair(mine, theirs, off));
                CHECK(fit.ok);
                CHECK(fit.gap < 3.5f);
                CHECK(std::fabs(fit.tilt) <= kTiltMost + 2.01f);
                CHECK(fit.slide >= -0.01f);
                CHECK(fit.slide <= kSlideMost + 0.01f);
            }
        }
    }
}

TEST_CASE("CarryPose: the push takes up exactly what the start was off") {
    const BackFit in = fitBacks(carryPair(kCarryBroad, kCarryBroad, 0.0f));
    const BackFit out = fitBacks(carryPair(kCarryBroad, kCarryBroad, 5.0f));
    CHECK(in.ok);
    CHECK(out.ok);
    CHECK(out.pushNow == doctest::Approx(in.pushNow - 5.0f).epsilon(0.02));  // straight out
    CHECK(out.pressNow < in.pressNow - 1.0f);                                 // by the shortest way out
    CHECK(out.gapNow == doctest::Approx(in.gapNow + 5.0f).epsilon(0.02));
    CHECK(out.push == doctest::Approx(in.push - 5.0f).epsilon(0.1));
}

TEST_CASE("CarryPose: a back that already lies well keeps its place") {
    BackFitInput pair = carryPair(kCarrySlim, kCarrySlim, 0.0f);
    const BackFit fit = fitBacks(pair);
    CHECK(fit.ok);
    CHECK(fit.slide == 0.0f);
}

TEST_CASE("CarryPose: fit after fit it comes to lie well and stays, and slides no further than it may") {
    const CarryBack backs[] = {kCarrySlim, kCarryBroad, kCarryHuge, kCarrySmall, CarryBack{}};
    for (const CarryBack& mine : backs) {
        for (const CarryBack& theirs : backs) {
            for (const float tipped : {-35.0f, 0.0f, 35.0f}) {
                CAPTURE(mine.half);
                CAPTURE(theirs.half);
                CAPTURE(tipped);
                BackFitInput pair = carryPair(mine, theirs, 6.0f);
                carryMove(pair, tipped, 0.0f, 0.0f);
                BackFit fit;
                int fits = 0;
                for (; fits < 8; ++fits) {
                    fit = fitBacks(pair);
                    CHECK(fit.ok);
                    if (!fit.ok || fit.lies) break;
                    carryMove(pair, fit.tilt, fit.slide, fit.push);
                    pair.slide += fit.slide;
                    // What was worked out is what then is there.
                    CHECK(fitBacks(pair).gapNow == doctest::Approx(fit.gap).epsilon(0.05));
                }
                CHECK(fit.lies);
                CHECK(fit.gapNow < 3.9f);
                CHECK(fit.pressNow < 2.1f);
                CHECK(fit.deepestNow < 3.5f);
                CHECK(pair.slide >= -0.01f);
                CHECK(pair.slide <= kSlideMost + 0.01f);
            }
        }
    }
}

TEST_CASE("CarryPose: a back that rises under a held body tells how far out it has to go") {
    BackFitInput pair = carryPair(CarryBack{}, CarryBack{}, 0.0f);
    BackFit fit;
    for (int fits = 0; fits < 8; ++fits) {
        fit = fitBacks(pair);
        CHECK(fit.ok);
        if (!fit.ok || fit.lies) break;
        carryMove(pair, fit.tilt, fit.slide, fit.push);
        pair.slide += fit.slide;
    }
    CHECK(fit.lies);
    CHECK(fit.pushNow < 0.21f);
    for (BackPoint& p : pair.carrier) p.back += 0.5f;
    const BackFit risen = fitBacks(pair);
    CHECK(risen.pushNow == doctest::Approx(fit.pushNow + 0.5f).epsilon(0.02));
    CHECK_FALSE(risen.lies);
    carryMove(pair, 0.0f, 0.0f, risen.pushNow);
    CHECK(std::fabs(fitBacks(pair).pushNow) < 0.05f);
}

TEST_CASE("CarryPose: one spot that stands out never goes deep, on a back or a pack") {
    BackFitInput pair = carryPair(CarryBack{}, CarryBack{}, 0.0f);
    for (float up = -22.0f; up <= -19.0f; up += 0.5f) {
        for (float right = -2.0f; right <= 2.0f; right += 0.5f) pair.carrier.push_back({up, right, 17.0f});
    }
    const BackFit fit = fitBacks(pair);
    CHECK(fit.ok);
    CHECK(fit.deepestNow > 3.5f);
    CHECK(fit.deepUp == doctest::Approx(-20.5f).epsilon(0.15));
    CHECK(std::fabs(fit.deepRight) < 3.1f);
    CHECK_FALSE(fit.deepOnPack);
    carryMove(pair, fit.tilt, fit.slide, fit.push);
    CHECK(fitBacks(pair).deepestNow < 3.1f);
}

TEST_CASE("CarryPose: a body tipped over a pack keeps its head off the carrier's") {
    for (const float lean : {0.0f, 0.5f, 0.9f}) {
        CAPTURE(lean);
        // A pack whose face leans, so the flattest place for the body is tipped with its head to the carrier.
        BackFitInput pair = carryPair(CarryBack{}, CarryBack{}, 26.0f);
        pair.body = pair.carrier;
        for (float up = -34.0f; up <= -2.0f; up += 0.8f) {
            for (float right = -12.0f; right <= 12.0f; right += 1.0f) pair.pack.push_back({up, right, 26.0f - (up + 2.0f) * lean});
        }
        pair.carrier.insert(pair.carrier.end(), pair.pack.begin(), pair.pack.end());
        pair.carriedHead[0] = {14.0f, 0.0f, pair.chest.back};
        pair.carriedHead[1] = {25.0f, 0.0f, pair.chest.back};
        const auto settle = [](BackFitInput in) {
            for (int fits = 0; fits < 8; ++fits) {
                const BackFit fit = fitBacks(in);
                CHECK(fit.ok);
                if (!fit.ok || fit.lies) break;
                carryMove(in, fit.tilt, fit.slide, fit.push);
                in.slide += fit.slide;
            }
            return in;
        };
        const BackFitInput before = settle(pair);
        // The carrier's head just where that would lay the other one.
        BackFitInput close = pair;
        close.head[0] = {before.carriedHead[0].up - 14.0f, 0.0f, before.carriedHead[0].back - 14.0f};
        close.head[1] = {before.carriedHead[1].up - 14.0f, 0.0f, before.carriedHead[1].back - 14.0f};
        close.headApart = 21.0f;
        const BackFitInput after = settle(close);
        const BackFit now = fitBacks(after);
        CHECK(now.ok);
        CHECK(now.lies);
        CHECK(now.headShortNow < 0.5f);
        CHECK(now.deepestNow < 2.5f);
        CHECK(now.gapNow < 8.0f);
        // Without the rule it had lain nearer than that.
        BackFitInput old = before;
        old.head[0] = close.head[0];
        old.head[1] = close.head[1];
        old.headApart = 21.0f;
        CHECK(fitBacks(old).headShortNow > 1.0f);
    }
}

TEST_CASE("CarryPose: a body tips far over a pack at once, where small steps would leave it half way") {
    // High tanks: flat behind the shoulders, then sloping down steeply. A body stiffly on the tanks' top edge lies better
    // than one tipped a little more; tipped right over, it lies on the slope.
    BackFitInput pair = carryPair(CarryBack{}, CarryBack{}, 26.0f);
    pair.body = pair.carrier;
    for (float up = -36.0f; up <= -2.0f; up += 0.8f) {
        for (float right = -12.0f; right <= 12.0f; right += 1.0f) pair.pack.push_back({up, right, 14.0f - (up + 2.0f) * 0.9f});
    }
    pair.carrier.insert(pair.carrier.end(), pair.pack.begin(), pair.pack.end());
    const BackFit fit = fitBacks(pair);
    CHECK(fit.ok);
    CHECK(fit.tilt > kTiltMost + 3.0f);
    carryMove(pair, fit.tilt, fit.slide, fit.push);
    const BackFit then = fitBacks(pair);
    CHECK(then.gapNow < 5.0f);
    CHECK(then.deepestNow < 1.1f);
}

TEST_CASE("CarryPose: two steep backs that only touch are not deep, and a real spot on them is") {
    // A body tipped far over a pack: both surfaces fall away steeply, 3 cm and more within one cell of the grid.
    for (const float slope : {0.0f, 0.8f, 1.6f, -1.6f}) {
        for (const float deep : {0.0f, 3.0f}) {
            CAPTURE(slope);
            CAPTURE(deep);
            BackFitInput pair;
            pair.chest = {-8.0f, 0.0f, 24.0f};
            for (float up = -40.0f; up <= -4.0f; up += 0.7f) {
                for (float right = -14.0f; right <= 14.0f; right += 0.9f) {
                    const bool spot = std::fabs(up + 20.0f) < 1.5f && std::fabs(right) < 2.0f;
                    pair.carrier.push_back({up, right, 12.0f + up * slope + (spot ? deep : 0.0f)});
                    pair.carried.push_back({up + 0.3f, right + 0.4f, 12.0f + (up + 0.3f) * slope});
                }
            }
            const BackFit fit = fitBacks(pair);
            CHECK(fit.ok);
            // By the shortest way out: 3 cm straight out of a surface that falls away by 58 degrees are 1.6 cm of flesh.
            CHECK(fit.deepestNow == doctest::Approx(deep / std::sqrt(1.0f + slope * slope)).epsilon(0.02));
            CHECK(std::fabs(fit.pressNow) < 0.05f);
            if (deep > 0.0f) {
                CHECK(std::fabs(fit.deepUp + 20.0f) < 2.1f);
                CHECK(std::fabs(fit.deepRight) < 3.1f);
            }
        }
    }
}

TEST_CASE("CarryPose: both backs as short lines for the log") {
    BackFitInput pair;
    pair.carrier = {{1.0f, 0.0f, 12.34f}, {1.0f, -16.0f, 5.0f}};
    pair.carried = {{1.5f, 0.0f, 14.0f}, {-10.0f, 4.0f, -2.0f}};
    const std::vector<std::string> lines = backsText(pair);
    CHECK(lines.size() == 2);
    if (lines.size() == 2) {
        CHECK(lines[0] == "2: 50 . . . 123 . . . . | . . . . 140 . . . .");
        CHECK(lines[1] == "-10: . . . . . . . . . | . . . . . -20 . . .");
    }
    CHECK(backsText(BackFitInput{}).empty());
}

TEST_CASE("CarryPose: on a pack the body rests on the pack's face, pressing it less") {
    BackFitInput pair = carryPair(CarryBack{}, CarryBack{}, 20.0f);
    pair.body = pair.carrier;
    for (float up = -34.0f; up <= -2.0f; up += 0.8f) {
        for (float right = -12.0f; right <= 12.0f; right += 1.0f) pair.pack.push_back({up, right, 26.0f});
    }
    pair.carrier.insert(pair.carrier.end(), pair.pack.begin(), pair.pack.end());
    const BackFit fit = fitBacks(pair);
    CHECK(fit.ok);
    CHECK(fit.gap < 4.0f);
    // Bare, the same pair has to come 14 cm closer.
    BackFitInput bare = pair;
    bare.carrier = pair.body;
    bare.pack.clear();
    bare.body.clear();
    const BackFit close = fitBacks(bare);
    CHECK(close.ok);
    CHECK(fit.push - close.push > 9.0f);
}

TEST_CASE("CarryPose: nothing to lie on, no fit") {
    CHECK_FALSE(fitBacks(BackFitInput{}).ok);
    BackFitInput far = carryPair(CarryBack{}, CarryBack{}, 0.0f);
    for (BackPoint& p : far.carried) p.up += 200.0f;
    CHECK_FALSE(fitBacks(far).ok);
}

TEST_CASE("CarryPose: segment distance") {
    double s = 0.0;
    double t = 0.0;
    CHECK(segmentDistance({0, 0, 0}, {10, 0, 0}, {5, 3, -5}, {5, 3, 5}, s, t) == doctest::Approx(3.0));
    CHECK(s == doctest::Approx(0.5));
    CHECK(t == doctest::Approx(0.5));
    CHECK(segmentDistance({0, 0, 0}, {10, 0, 0}, {14, 3, 0}, {20, 3, 0}, s, t) == doctest::Approx(5.0));  // past both ends
    CHECK(segmentDistance({0, 0, 0}, {10, 0, 0}, {2, 4, 0}, {8, 4, 0}, s, t) == doctest::Approx(4.0));    // side by side
    CHECK(segmentDistance({1, 1, 1}, {1, 1, 1}, {1, 1, 4}, {1, 1, 9}, s, t) == doctest::Approx(3.0));      // a point
}

TEST_CASE("CarryPose: a swinging elbow keeps out of the legs behind it and moves smoothly") {
    // The left arm swings fore and aft (x ahead, y outward, z up); a thigh hangs down behind it from the hips.
    for (const double size : {0.8, 1.0, 1.3}) {
        const V3 shoulder{0.0, 18.0 * size, 45.0 * size};
        const std::vector<Limb> legs = {{{-26.0 * size, 9.0 * size, 0.0}, {-30.0 * size, 14.0 * size, 38.0 * size}, 12.0 * size + 2.0}};
        const V3 aside = arm::normal({0.6, 1.0, 0.0});
        ArmAside last;
        bool first = true;
        double most = 0.0;
        for (int i = 0; i <= 200; ++i) {
            const double swing = 45.0 * std::sin(i * 2.0 * 3.14159265 / 100.0);
            const double c = std::cos(swing * 3.14159265 / 180.0);
            const double sn = std::sin(swing * 3.14159265 / 180.0);
            const V3 elbow = arm::add(shoulder, arm::mul({-sn, 0.05, -c}, 28.0 * size));
            const V3 wrist = arm::add(elbow, arm::mul({-sn * 0.4 + 0.3, 0.0, -c}, 25.0 * size));
            const ArmAside arm = armAside(shoulder, elbow, wrist, aside, legs);
            CHECK(carryRoom(arm, shoulder, legs) > -0.6);
            CHECK(arm.degrees <= kArmAsideMost + 1e-6);
            // One piece: no bone gets longer.
            CHECK(arm::length(arm::sub(arm.elbow, shoulder)) == doctest::Approx(28.0 * size * std::sqrt(1.0025)).epsilon(0.001));
            CHECK(arm::length(arm::sub(arm.wrist, arm.elbow)) == doctest::Approx(arm::length(arm::sub(wrist, elbow))).epsilon(0.001));
            if (!first) {
                CHECK(arm::length(arm::sub(arm.elbow, last.elbow)) < 5.0 * size);
            }
            last = arm;
            first = false;
            most = std::max(most, arm.degrees);
        }
        CHECK(most > 1.0);  // it really was in the way
    }
    // Nothing near: it is left alone.
    const ArmAside freeArm = armAside({0, 18, 45}, {0, 18, 17}, {5, 18, -8}, {0, 1, 0}, {{{-60, 0, 0}, {-60, 0, 30}, 12.0}});
    CHECK(freeArm.degrees == 0.0);
    CHECK(freeArm.elbow.z == 17.0);
}
