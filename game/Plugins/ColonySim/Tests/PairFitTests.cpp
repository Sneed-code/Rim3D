#include "ColonySim/ArmPose.h"
#include "ColonySim/PairFit.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace colony;
using namespace colony::pairfit;
using arm::add;
using arm::dot;
using arm::length;
using arm::mul;
using arm::sub;

// Motions for two on bodies of any size (docs/design/pair-motions.md): hands on the other's body as it is, the taller one
// bent to the shorter, heads clear of each other, and nothing that jumps.

namespace {

const V3 kPairUp{0.0, 0.0, 1.0};

// Someone standing at x, looking along +x (way 1) or -x (way -1), arms held out ahead. Centimetres.
Body pairStanding(double size, double girth, double x, double way) {
    const double m = size * 100.0;
    const V3 front{way, 0.0, 0.0};
    const V3 right{0.0, way, 0.0};  // ahead x right = up
    const auto at = [&](double ahead, double side, double up) { return add(add(V3{x, 0.0, up * m}, mul(front, ahead * m)), mul(right, side * m)); };
    Body b;
    b.pelvis = at(0.0, 0.0, 0.98);
    b.chest = at(0.0, 0.0, 1.30);
    b.neck = at(0.0, 0.0, 1.50);
    b.head = at(0.02, 0.0, 1.62);
    for (int s = 0; s < 2; ++s) {
        const double side = s == 1 ? 1.0 : -1.0;
        b.shoulder[s] = at(0.0, side * 0.17, 1.43);
        b.elbow[s] = at(0.18, side * 0.22, 1.24);
        b.wrist[s] = at(0.41, side * 0.16, 1.33);
        b.knuckle[s] = at(0.50, side * 0.15, 1.34);
        b.hip[s] = at(0.0, side * 0.10, 0.95);
        b.knee[s] = at(0.03, side * 0.10, 0.52);
    }
    b.front = front;
    b.size = m;
    b.girth = girth;
    return b;
}

std::vector<Touch> pairHug() {
    return {{0, 0, Spot::UpperBack, 0, 1.0f, 3.0f}, {0, 1, Spot::UpperBack, 1, 1.0f, 3.0f}, {1, 0, Spot::UpperBack, 1, 1.0f, 3.0f},
            {1, 1, Spot::UpperBack, 0, 1.0f, 3.0f}};
}

struct PairSizes {
    double tall;
    double heavy;
    double small;
    double thin;
};
const PairSizes kPairSizes[] = {{1.0, 0.0, 1.0, 0.0}, {1.05, 1.0, 0.88, -1.0}, {1.05, -1.0, 0.92, 1.0}, {0.97, 0.0, 0.95, 1.0}};

}  // namespace

TEST_CASE("Pair fit: in a hug every hand comes to the other's back, whatever the two sizes") {
    for (const PairSizes& s : kPairSizes) {
        const double apart = pairApart(0.36, s.tall, s.small, s.heavy, s.thin) * 100.0;
        const Body a = pairStanding(s.tall, s.heavy, 0.0, 1.0);
        const Body b = pairStanding(s.small, s.thin, apart, -1.0);
        for (int me = 0; me < 2; ++me) {
            const Body& mine = me == 0 ? a : b;
            const Body& other = me == 0 ? b : a;
            const Fit fit = fitPair(mine, other, me, pairHug(), 2.0f, 4.0f, false, kPairUp);
            for (int h = 0; h < 2; ++h) {
                CHECK(fit.hand[h].weight > 0.5);
                // Behind the other, between the waist and the neck, no wider than the body.
                const V3 off = sub(fit.hand[h].wrist, other.chest);
                CHECK(dot(off, other.front) < -5.0);
                CHECK(fit.hand[h].wrist.z > other.pelvis.z);
                CHECK(fit.hand[h].wrist.z < other.neck.z + 8.0);
                CHECK(std::fabs(off.y) < 30.0);
                CHECK(dot(fit.hand[h].frame.palm, other.front) > 0.5);  // the palm on the back
            }
        }
        const Fit tall = fitPair(a, b, 0, pairHug(), 2.0f, 4.0f, false, kPairUp);
        const Fit small = fitPair(b, a, 1, pairHug(), 2.0f, 4.0f, false, kPairUp);
        CHECK(small.lean == doctest::Approx(0.0));
        CHECK((tall.lean > 12.0) == (s.tall - s.small > 0.1));  // little for a little difference
    }
}

TEST_CASE("Pair fit: a giant and obese body is given its real room") {
    const double plain = pairApart(0.36, 1.0, 1.0, 0.0, 0.0);
    const double heavy = pairApart(0.36, 1.0, 1.0, 1.0, 0.0) - plain;
    const double huge = pairApart(0.36, 1.0, 1.0, 2.9, 0.0) - plain;
    CHECK(heavy == doctest::Approx(0.018));
    CHECK(huge > 0.10);  // it stands out 10 to 12 cm further than an average one
    CHECK(huge < 0.15);
    CHECK(pairApart(0.36, 1.0, 1.0, 9.0, 0.0) == doctest::Approx(pairApart(0.36, 1.0, 1.0, 3.0, 0.0)));
}

TEST_CASE("Pair fit: two of one size who don't touch keep the clip as it is") {
    const Body a = pairStanding(1.0, 0.0, 0.0, 1.0);
    const Body b = pairStanding(1.0, 0.0, 120.0, -1.0);
    const Fit fit = fitPair(a, b, 0, {}, 1.0f, 4.0f, false, kPairUp);
    CHECK(fit.hand[0].weight == doctest::Approx(0.0));
    CHECK(fit.hand[1].weight == doctest::Approx(0.0));
    CHECK(fit.lean == doctest::Approx(0.0));
    CHECK(fit.nod == doctest::Approx(0.0));
    CHECK(fit.aside == doctest::Approx(0.0));
}

TEST_CASE("Pair fit: a taller one looks down at the shorter, who looks up") {
    const Body a = pairStanding(1.05, 0.0, 0.0, 1.0);
    const Body b = pairStanding(0.88, 0.0, 110.0, -1.0);
    CHECK(fitPair(a, b, 0, {}, 1.0f, 4.0f, false, kPairUp).nod > 5.0);
    CHECK(fitPair(b, a, 1, {}, 1.0f, 4.0f, false, kPairUp).nod < -5.0);
}

TEST_CASE("Pair fit: heads in one place part to either side") {
    const Body a = pairStanding(1.0, 0.0, 0.0, 1.0);
    const Body b = pairStanding(1.0, 0.0, 12.0, -1.0);
    const Fit fa = fitPair(a, b, 0, pairHug(), 2.0f, 4.0f, false, kPairUp);
    const Fit fb = fitPair(b, a, 1, pairHug(), 2.0f, 4.0f, false, kPairUp);
    CHECK(std::fabs(fa.aside) > 3.0);
    CHECK(fa.aside * fb.aside > 0.0);  // each to its own right (or left): away from the other
}

TEST_CASE("Pair fit: a hand that can't get there stays with the clip") {
    const Body a = pairStanding(1.0, 0.0, 0.0, 1.0);
    const Body b = pairStanding(1.0, 0.0, 300.0, -1.0);
    CHECK(fitPair(a, b, 0, pairHug(), 2.0f, 4.0f, false, kPairUp).hand[0].weight == doctest::Approx(0.0));
}

TEST_CASE("Pair fit: a touch comes and goes softly, over a loop's seam too") {
    const Touch t{0, 0, Spot::Shoulder, 0, 1.0f, 2.0f};
    CHECK(touchWeight(t, 1.5f, 4.0f, false) == doctest::Approx(1.0));
    CHECK(touchWeight(t, 0.0f, 4.0f, false) == doctest::Approx(0.0));
    CHECK(touchWeight(t, 3.0f, 4.0f, false) == doctest::Approx(0.0));
    const Touch seam{0, 0, Spot::Shoulder, 0, 3.0f, 5.0f};
    CHECK(touchWeight(seam, 0.5f, 4.0f, true) == doctest::Approx(1.0));
    CHECK(touchWeight(seam, 2.0f, 4.0f, true) == doctest::Approx(0.0));
}

TEST_CASE("Pair fit: followed from frame to frame nothing jumps, and everything is let go of at the end") {
    for (const PairSizes& s : kPairSizes) {
        const Body a = pairStanding(s.tall, s.heavy, 0.0, 1.0);
        Follow follow;
        Fit last;
        double drawn[2] = {0.0, 0.0};
        const double dt = 1.0 / 60.0;
        for (int frame = 0; frame < 240; ++frame) {
            const float time = static_cast<float>(frame * dt);
            // They walk into each other's arms, and one sways.
            const double gap = 36.0 + 120.0 * std::max(0.0, 1.0 - static_cast<double>(time));
            const Body b = pairStanding(s.small, s.thin, gap + 2.0 * std::sin(static_cast<double>(time) * 6.0), -1.0);
            const Fit fit = follow.step(a, b, 0, pairHug(), time, 4.0f, false, kPairUp, 1.0, dt);
            for (int h = 0; h < 2; ++h) {
                CHECK(std::fabs(fit.hand[h].weight - last.hand[h].weight) < 0.06);
                if (last.hand[h].weight > 0.0 && fit.hand[h].weight > 0.0) {
                    CHECK(length(sub(fit.hand[h].wrist, last.hand[h].wrist)) < 6.0);
                }
                drawn[h] = std::max(drawn[h], fit.hand[h].weight);
                CHECK((length(follow.pole(h)) > 0.5) == (fit.hand[h].weight > 0.0));
            }
            CHECK(std::fabs(fit.lean - last.lean) < 3.0);
            CHECK(std::fabs(fit.aside - last.aside) < 3.0);
            last = fit;
        }
        CHECK(drawn[0] > 0.5);
        CHECK(drawn[1] > 0.5);
        for (int frame = 0; frame < 180; ++frame) {
            follow.release(dt);
        }
        CHECK(follow.idle());
    }
}

TEST_CASE("Pair fit: a hand kept near someone's shoulder is found to lie on it") {
    std::vector<Body> lead;
    std::vector<Body> partner;
    for (int f = 0; f < 90; ++f) {
        Body a = pairStanding(1.0, 0.0, 0.0, 1.0);
        const bool near = f >= 30 && f < 75;
        const Body b = pairStanding(1.0, 0.0, near ? 70.0 : 250.0, -1.0);
        if (near) {
            // Its right hand, straight ahead of its right shoulder, is over the other's left one: 8 cm off.
            V3 at;
            V3 out;
            CHECK(spotOn(b, Spot::Shoulder, 0, at, out));
            a.wrist[1] = add(at, V3{-9.0, 0.0, 8.0});
            a.knuckle[1] = add(at, V3{0.0, 0.0, 8.0});
        }
        lead.push_back(a);
        partner.push_back(b);
    }
    const std::vector<Touch> found = findTouches(lead, partner, 30.0f, false, kPairUp);
    bool seen = false;
    for (const Touch& t : found) {
        if (t.by == 0 && t.hand == 1 && t.on == Spot::Shoulder) {
            seen = true;
            CHECK(t.side == 0);
            CHECK(t.from == doctest::Approx(1.0).epsilon(0.1));
            CHECK(t.to == doctest::Approx(2.5).epsilon(0.1));
        }
    }
    CHECK(seen);
}

TEST_CASE("Pair fit: every spot has a name that reads back, and lies on the skin") {
    const Body b = pairStanding(1.0, 0.0, 0.0, 1.0);
    for (int i = 1; i < kSpots; ++i) {
        const Spot spot = static_cast<Spot>(i);
        CHECK(spotFrom(spotName(spot)) == spot);
        V3 at;
        V3 out;
        CHECK(spotOn(b, spot, 1, at, out));
        CHECK(length(out) == doctest::Approx(1.0));
        CHECK(length(sub(at, b.pelvis)) < 90.0);
    }
    CHECK(spotFrom("Nose") == Spot::None);
}

TEST_CASE("Motions for two: a hand strokes an animal on its back, however high that is") {
    // Kneeling, the right hand held out over a back; and dogs and cats side on, half a metre before it.
    Body b = pairStanding(1.0, 0.0, 0.0, 1.0);
    const auto down = [](V3& p) { p = sub(p, V3{0.0, 0.0, 74.0}); };  // as low as the clip kneels
    for (V3* p : {&b.pelvis, &b.chest, &b.neck, &b.head, &b.shoulder[0], &b.shoulder[1], &b.elbow[0], &b.elbow[1], &b.wrist[0], &b.wrist[1], &b.knuckle[0],
                  &b.knuckle[1]}) {
        down(*p);
    }
    const std::vector<Touch> strokes{{0, 1, Spot::None, 0, 2.0f, 6.5f}};
    const auto animal = [](double back, double thick) {
        return std::vector<unclip::Tube>{{V3{50.0, -35.0, back - thick}, V3{50.0, 35.0, back - thick}, thick, thick},
                                         {V3{50.0, 30.0, 0.0}, V3{50.0, 30.0, back - thick}, 3.0, 3.0}};
    };
    const double arm = length(sub(b.elbow[1], b.shoulder[1])) + length(sub(b.wrist[1], b.elbow[1]));
    double lean = 0.0;
    for (const double back : {62.0, 55.0, 40.0, 26.0}) {
        CAPTURE(back);
        const auto beast = animal(back, back * 0.22);
        const Fit fit = strokeFit(b, beast, strokes, 4.0f, 9.867f, false, kPairUp);
        CHECK(fit.hand[1].weight > 0.7);
        CHECK(fit.hand[0].weight == doctest::Approx(0.0));
        const V3 palm = add(fit.hand[1].wrist, mul(fit.hand[1].frame.fingers, 8.0));
        CHECK(palm.z > back - 5.0);  // on it, not in it
        CHECK(palm.z < back + 4.0);
        CHECK(dot(fit.hand[1].frame.palm, kPairUp) < -0.55);
        CHECK(fit.lean >= lean);  // the lower, the deeper it bends
        lean = fit.lean;
        CHECK((lean > 0.0 || length(sub(fit.hand[1].wrist, b.shoulder[1])) <= arm));
    }
    CHECK(lean > 0.0);
    // Before and after the strokes, or with nothing there, the hands are the clip's.
    CHECK(strokeFit(b, animal(55.0, 12.0), strokes, 0.5f, 9.867f, false, kPairUp).hand[1].weight == doctest::Approx(0.0));
    CHECK(strokeFit(b, {}, strokes, 4.0f, 9.867f, false, kPairUp).hand[1].weight == doctest::Approx(0.0));

    // Frame by frame nothing jumps, and it lets go at the end.
    Follow follow;
    const auto beast = animal(55.0, 12.0);
    V3 last;
    bool held = false;
    for (int i = 0; i < 300; ++i) {
        const Fit& fit = follow.stroke(b, beast, strokes, static_cast<float>(i) / 30.0f, 9.867f, false, kPairUp, 1.0 / 30.0);
        if (fit.hand[1].weight > 0.0) {
            if (held) {
                CHECK(length(sub(fit.hand[1].wrist, last)) < 6.0);
            }
            last = fit.hand[1].wrist;
            held = true;
        }
    }
    CHECK(held);
    CHECK(follow.idle());
}

TEST_CASE("Pair fit: a hand that strokes a back slides along it on the skin, whatever the two sizes") {
    for (const PairSizes& sizes : kPairSizes) {
        const double m = sizes.small * 100.0;
        // Someone on their front on a table, head towards +y, the other beside them at -x.
        Body lies = pairStanding(sizes.small, sizes.thin, 0.0, 1.0);
        for (V3* p : {&lies.pelvis, &lies.chest, &lies.neck, &lies.head, &lies.shoulder[0], &lies.shoulder[1], &lies.elbow[0], &lies.elbow[1], &lies.wrist[0],
                      &lies.wrist[1], &lies.knuckle[0], &lies.knuckle[1], &lies.hip[0], &lies.hip[1], &lies.knee[0], &lies.knee[1]}) {
            *p = V3{p->y, p->z - 0.98 * m, 95.0 - p->x};
        }
        lies.front = V3{0.0, 0.0, -1.0};
        std::vector<Body> leads;
        std::vector<Body> partners;
        double low = 1.0e9;
        double high = -1.0e9;
        for (int i = 0; i <= 30; ++i) {
            const double y = (0.10 + 0.012 * i) * m;
            Body gives = pairStanding(sizes.tall, sizes.heavy, 0.0, 1.0);
            const double k = sizes.tall * 100.0;
            gives.shoulder[0] = V3{-0.35 * k, 0.45 * k, 1.35 * k};
            gives.shoulder[1] = V3{-0.35 * k, 0.15 * k, 1.35 * k};
            for (int h = 0; h < 2; ++h) {
                gives.wrist[h] = V3{-0.05 * k, y, 95.0 + 0.20 * k};
                gives.knuckle[h] = V3{0.04 * k, y, 95.0 + 0.20 * k};
                gives.elbow[h] = V3{-0.22 * k, y, 95.0 + 0.32 * k};
            }
            leads.push_back(gives);
            partners.push_back(lies);
            const Fit fit = fitPair(gives, lies, 0, {{0, 0, Spot::UpperBack, 0, 0.0f, 1.0f, true}}, 0.5f, 1.0f, true, kPairUp);
            CHECK(fit.hand[0].weight > 0.9);
            CHECK(fit.lean == doctest::Approx(0.0));
            CHECK(fit.hand[0].frame.palm.z < -0.95);  // flat on it
            const double over = (fit.hand[0].wrist.z - 95.0) / m;
            CHECK(over > 0.10);
            CHECK(over < 0.21);
            low = std::min(low, fit.hand[0].wrist.y);
            high = std::max(high, fit.hand[0].wrist.y);
        }
        CHECK(high - low > 0.2 * m);  // it goes on stroking
        const std::vector<Touch> found = findTouches(leads, partners, 30.0f, false, kPairUp);
        bool slides = false;
        for (const Touch& t : found) {
            slides = slides || (t.by == 0 && t.slides);
        }
        CHECK(slides);
        CHECK(closerBy(leads, partners, found, 30.0f, kPairUp) == doctest::Approx(0.0));
    }
}
