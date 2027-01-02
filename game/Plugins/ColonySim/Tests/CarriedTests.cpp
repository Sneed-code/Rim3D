// What is in people's hands while they do something (Carried.h): nothing may appear, vanish or jump where somebody can see it,
// whatever happens to the one who holds it.
#include "ColonySim/Carried.h"
#include "ColonySim/Defs.h"
#include "ColonySim/WorkMotions.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#define CARRIED_REQUIRE(cond)              \
    do {                                   \
        const bool carriedOk_ = (cond);    \
        CHECK(carriedOk_);                 \
        if (!carriedOk_) return;           \
    } while (false)

using namespace colony;
using namespace colony::carried;

namespace {

const DefDatabase& carriedDefs() {
    static const DefDatabase db = [] {
        DefDatabase d;
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, d, errors);
        return d;
    }();
    return db;
}

const std::vector<Kind>& carriedKinds() {
    static const std::vector<Kind> kinds = readKinds(carriedDefs());
    return kinds;
}

// Somebody of 1.80 m who looks along +x, both fists before the belly.
Bearer carriedBody(double x = 0.0, double lift = 0.0) {
    Bearer b;
    b.head = V3{x, 0.0, 180.0};
    b.shoulderR = V3{x, 18.0, 148.0};
    b.shoulderL = V3{x, -18.0, 148.0};
    b.hipR = V3{x, 16.0, 98.0};
    b.hipL = V3{x, -16.0, 98.0};
    const auto hand = [&](double side, bool right) {
        holds::Hand h;
        h.right = right;
        h.wrist = V3{x + 25.0, side, 105.0 + lift};
        h.index1 = V3{x + 34.0, side - (right ? 2.0 : -2.0), 107.0 + lift};
        h.index2 = V3{x + 37.0, side - (right ? 4.0 : -4.0), 106.0 + lift};
        h.index3 = V3{x + 37.0, side - (right ? 5.0 : -5.0), 104.0 + lift};
        h.middle1 = V3{x + 34.0, side, 105.0 + lift};
        h.middle2 = V3{x + 37.0, side - (right ? 2.0 : -2.0), 104.0 + lift};
        h.pinky1 = V3{x + 33.0, side, 101.0 + lift};
        h.thumb3 = V3{x + 34.0, side - (right ? 5.0 : -5.0), 108.0 + lift};
        return h;
    };
    b.right = hand(16.0, true);
    b.left = hand(-16.0, false);
    return b;
}

double carriedGap(const V3& a, const V3& b) { return arm::length(arm::sub(a, b)); }

Span carriedSpan(const char* thing, By by, float from, float to, Source source, End end) {
    Span s;
    s.thing = thing;
    s.by = by;
    s.from = from;
    s.to = to;
    s.source = source;
    s.end = end;
    return s;
}

// Steps a carrier and watches every thing it shows: how far the quickest went in one frame, how small the smallest showed first and last.
struct CarriedWatch {
    Carrier carrier;
    std::vector<Loose> lying;
    std::vector<Shown> before;
    double furthest = 0.0;
    double biggestNew = 0.0;
    double biggestGone = 0.0;
    size_t fell = 0;

    void step(Carrier::Ask ask) {
        ask.lying = &lying;
        ask.dt = 1.0 / 30.0;
        const size_t lay = lying.size();
        std::vector<V3> wasLying;
        for (const Loose& l : lying) wasLying.push_back(l.at().at);
        carrier.step(carriedKinds(), ask);
        size_t dropped = lying.size() > lay ? lying.size() - lay : 0;
        fell += dropped;
        for (const Shown& s : carrier.shown()) {
            const auto was = std::find_if(before.begin(), before.end(), [&](const Shown& o) { return o.id == s.id; });
            if (was != before.end()) {
                furthest = std::max(furthest, carriedGap(was->at.at, s.at.at));
                continue;
            }
            const bool pickedUp = std::any_of(wasLying.begin(), wasLying.end(), [&](const V3& p) { return carriedGap(p, s.at.at) < 25.0; });
            if (!pickedUp) biggestNew = std::max(biggestNew, s.scale);
        }
        for (const Shown& o : before) {
            const bool still = std::any_of(carrier.shown().begin(), carrier.shown().end(), [&](const Shown& s) { return s.id == o.id; });
            if (still) continue;
            if (dropped > 0) {
                --dropped;
                CHECK(std::any_of(lying.begin(), lying.end(), [&](const Loose& l) { return carriedGap(l.at().at, o.at.at) < 30.0; }));  // it falls from where it was
            } else {
                biggestGone = std::max(biggestGone, o.scale);
            }
        }
        before = carrier.shown();
        for (Loose& l : lying) l.step(ask.dt, ask.floor);
    }
};

Carrier::Ask carriedAsk(const std::vector<Span>* spans, float time, float length, uint32_t serial) {
    Carrier::Ask a;
    a.spans = spans;
    a.time = time;
    a.length = length;
    a.serial = serial;
    a.body = carriedBody();
    return a;
}

}  // namespace

TEST_CASE("carried: every thing a town motion names is known, lies on something and lasts no longer than its clip") {
    const MotionBook book = MotionBook::read(carriedDefs());
    int counted = 0;
    for (const WorkMotion& m : book.motions) {
        for (const auto* things : {&m.things, &m.partnerThings}) {
            for (const Span& s : *things) {
                INFO(m.name, " ", s.thing);
                ++counted;
                const auto kind = std::find_if(carriedKinds().begin(), carriedKinds().end(), [&](const Kind& k) { return k.name == s.thing; });
                CARRIED_REQUIRE(kind != carriedKinds().end());
                CHECK(kind->lies >= 0.0);
                CHECK(kind->hold != Hold::None);
                CHECK((s.to == 0.0f || s.to > s.from));
                CHECK(s.from <= book.takes[static_cast<size_t>(m.main)].seconds);
                CHECK(!(kind->big && s.source == Source::Belt && !m.upper));  // no pocket holds it
            }
        }
    }
    CHECK(counted > 30);
}

TEST_CASE("carried: a small thing glides out of the belt and back, and nothing is left") {
    const std::vector<Span> spans{carriedSpan("Flute", By::Both, 0.2f, 0.0f, Source::Belt, End::Belt)};
    CarriedWatch w;
    for (int i = 0; i < 60; ++i) w.step(carriedAsk(&spans, static_cast<float>(i) / 30.0f, 4.0f, 1));
    CARRIED_REQUIRE(w.carrier.shown().size() == 1);
    CHECK(w.carrier.shown()[0].scale == doctest::Approx(1.0));
    for (int i = 0; i < 30; ++i) w.step(carriedAsk(nullptr, 0.0f, 0.0f, 1));
    CHECK(w.carrier.empty());
    CHECK(w.lying.empty());
    CHECK(w.biggestNew < 0.5);   // it comes out of the clothes
    CHECK(w.biggestGone < 0.5);  // and goes back into them
    CHECK(w.furthest < 12.0);
}

TEST_CASE("carried: whoever is hit lets go, it falls, lies still, and is never seen to vanish") {
    for (const Kind& k : carriedKinds()) {
        INFO(k.name);
        const std::vector<Span> spans{carriedSpan(k.name.c_str(), k.hold == Hold::Fist || k.hold == Hold::None || k.hold == Hold::Palm || k.hold == Hold::Hang || k.hold == Hold::Staff ? By::Right : By::Both, 0.0f,
                                                  0.0f, k.big ? Source::Goods : Source::Belt, End::Belt)};
        CarriedWatch w;
        for (int i = 0; i < 20; ++i) w.step(carriedAsk(&spans, static_cast<float>(i) / 30.0f, 4.0f, 1));
        CARRIED_REQUIRE(w.carrier.shown().size() == 1);
        Carrier::Ask hit = carriedAsk(nullptr, 0.0f, 0.0f, 1);
        hit.leaves = Leaves::Loses;
        w.step(hit);
        CHECK(w.carrier.empty());
        CARRIED_REQUIRE(w.lying.size() == 1);
        for (int i = 0; i < 240; ++i) {
            const V3 was = w.lying[0].at().at;
            w.step(hit);
            CHECK(carriedGap(was, w.lying[0].at().at) < 40.0);
        }
        CHECK(w.lying[0].still());
        CHECK(w.lying[0].at().at.z == doctest::Approx(k.lies).epsilon(0.02));
    }
}

TEST_CASE("carried: a big thing lifted is carried on by the next motion, up onto the head, and set down again") {
    std::vector<Span> lift{carriedSpan("HeadBasket", By::Both, 1.0f, 0.0f, Source::Ground, End::Stay)};
    std::vector<Span> walk{carriedSpan("HeadBasket", By::Both, 0.0f, 0.0f, Source::Partner, End::Ground)};
    walk[0].hold = Hold::Head;
    lift[0].end = End::Ground;
    CarriedWatch w;
    const auto basket = std::find_if(carriedKinds().begin(), carriedKinds().end(), [](const Kind& k) { return k.name == "HeadBasket"; });
    CARRIED_REQUIRE(basket != carriedKinds().end());
    Placed onGround;
    onGround.at = V3{45.0, 0.0, basket->lies};
    w.lying.emplace_back(*basket, onGround, V3{}, true);
    w.lying.back().rest();
    for (int i = 0; i < 60; ++i) w.step(carriedAsk(&lift, static_cast<float>(i) / 30.0f, 2.0f, 1));
    CHECK(w.lying.empty());  // the very one that lay there
    CARRIED_REQUIRE(w.carrier.shown().size() == 1);
    const int id = w.carrier.shown()[0].id;
    for (int i = 0; i < 8; ++i) w.step(carriedAsk(nullptr, 0.0f, 0.0f, 1));  // a few frames between the two motions
    CHECK(w.carrier.holds(true));
    for (int i = 0; i < 60; ++i) w.step(carriedAsk(&walk, static_cast<float>(i) / 30.0f, 4.0f, 2));
    CARRIED_REQUIRE(w.carrier.shown().size() == 1);
    CHECK(w.carrier.shown()[0].id == id);
    CHECK(w.carrier.shown()[0].at.at.z > 170.0);
    CHECK(w.furthest < 14.0);
    for (int i = 0; i < 150; ++i) w.step(carriedAsk(nullptr, 0.0f, 0.0f, 2));
    CHECK(w.carrier.empty());
    CARRIED_REQUIRE(w.lying.size() == 1);
    CHECK(w.lying[0].still());
}

TEST_CASE("carried: something given goes from hand to hand") {
    const std::vector<Span> gives{carriedSpan("Loaf", By::Right, 0.0f, 1.0f, Source::Belt, End::Partner)};
    const std::vector<Span> takes{carriedSpan("Loaf", By::Right, 1.0f, 0.0f, Source::Partner, End::Belt)};
    Carrier giver, taker;
    std::vector<Loose> lying;
    V3 last{};
    bool seen = false;
    double furthest = 0.0;
    for (int i = 0; i < 75; ++i) {
        const float time = static_cast<float>(i) / 30.0f;
        Carrier::Ask a = carriedAsk(&gives, time, 3.0f, 1);
        Carrier::Ask b = carriedAsk(&takes, time, 3.0f, 1);
        a.dt = b.dt = 1.0 / 30.0;
        a.lying = b.lying = &lying;
        b.body = carriedBody(30.0);
        a.partner = &taker;
        b.partner = &giver;
        taker.step(carriedKinds(), b);
        giver.step(carriedKinds(), a);
        const Carrier& has = taker.shown().empty() ? giver : taker;
        CARRIED_REQUIRE(has.shown().size() == 1);
        if (seen) furthest = std::max(furthest, carriedGap(last, has.shown()[0].at.at));
        last = has.shown()[0].at.at;
        seen = true;
        if (time > 1.2f) CHECK(giver.shown().empty());
    }
    CHECK(furthest < 14.0);
    CHECK(lying.empty());
}

TEST_CASE("carried: three balls fly in an arc, and all three fall when the juggler is hit") {
    Span s = carriedSpan("JuggleBall", By::Both, 0.0f, 0.0f, Source::Belt, End::Belt);
    for (int i = 0; i < 8; ++i) s.throws.push_back(0.1f + 0.36f * static_cast<float>(i));
    const std::vector<Span> spans{s};
    const auto name = std::find_if(carriedKinds().begin(), carriedKinds().end(), [&](const Kind& k) { return k.name == s.thing || k.name == "JuggleBall"; });
    CARRIED_REQUIRE(name != carriedKinds().end());
    std::vector<Span> use = spans;
    use[0].thing = name->name;
    CarriedWatch w;
    double highest = 0.0;
    for (int i = 0; i < 260; ++i) {
        w.step(carriedAsk(&use, static_cast<float>(i % 87) / 30.0f, 2.9f, 1));
        CHECK(w.carrier.shown().size() == 3);
        for (const Shown& b : w.carrier.shown()) highest = std::max(highest, b.at.at.z);
    }
    CHECK(highest > 125.0);
    CHECK(w.furthest < 22.0);
    Carrier::Ask hit = carriedAsk(nullptr, 0.0f, 0.0f, 1);
    hit.leaves = Leaves::Loses;
    for (int i = 0; i < 200; ++i) w.step(hit);
    CHECK(w.lying.size() == 3);
    for (const Loose& l : w.lying) CHECK(l.still());
}

TEST_CASE("carried: what two lift hangs level between the hands of both, across the way from one to the other, and is set down there") {
    const std::vector<Span> spans{carriedSpan("Chest", By::Both, 0.5f, 2.0f, Source::Ground, End::Ground)};
    CarriedWatch a;
    CarriedWatch b;
    const auto kind = std::find_if(carriedKinds().begin(), carriedKinds().end(), [](const Kind& k) { return k.name == "Chest"; });
    CARRIED_REQUIRE(kind != carriedKinds().end());
    CHECK(kind->shared);
    Placed stood;
    stood.at = V3{67.0, 0.0, kind->lies};
    stood.x = V3{0.0, 1.0, 0.0};
    a.lying.emplace_back(*kind, stood, V3{}, true);
    a.lying.back().rest();
    for (int i = 0; i < 90; ++i) {
        const float t = static_cast<float>(i) / 30.0f;
        const double lift = t < 0.5f || t > 1.9f ? -90.0 : -90.0 + 60.0 * std::min(1.0, std::min(t - 0.5, 1.9 - t) * 2.0);
        Carrier::Ask other = carriedAsk(nullptr, t, 3.0f, 1);
        other.body = carriedBody(0.0, lift);
        for (V3* p : {&other.body.right.wrist, &other.body.right.index1, &other.body.right.middle1, &other.body.right.pinky1, &other.body.left.wrist, &other.body.left.index1,
                      &other.body.left.middle1, &other.body.left.pinky1}) {
            p->x = 134.0 - p->x;  // face to face, 1.34 m off
        }
        b.step(other);
        Carrier::Ask ask = carriedAsk(&spans, t, 3.0f, 1);
        ask.body = carriedBody(0.0, lift);
        ask.partner = &b.carrier;
        a.step(ask);
        if (t > 1.0f && t < 1.9f) {
            CARRIED_REQUIRE(a.carrier.shown().size() == 1);
            const Placed& at = a.carrier.shown()[0].at;
            CHECK(std::fabs(at.at.x - 67.0) < 1.0);
            CHECK(std::fabs(at.at.y) < 2.5);
            CHECK(at.x.y > 0.99);  // never turned round
            CHECK(at.z.z > 0.99);
        }
    }
    CHECK(a.furthest < 12.0);
    CHECK(a.fell == 1);
    CARRIED_REQUIRE(a.lying.size() == 1);
    CHECK(std::fabs(a.lying[0].at().at.z - kind->lies) < 0.5);
    CHECK(carriedGap(a.lying[0].at().at, stood.at) < 5.0);
}

TEST_CASE("carried: a scroll is as wide as the one who reads it holds it") {
    const std::vector<Span> spans{carriedSpan("Scroll", By::Both, 0.0f, 0.0f, Source::Belt, End::Belt)};
    double scales[2] = {0.0, 0.0};
    for (const int wide : {0, 1}) {
        CarriedWatch w;
        for (int i = 0; i < 60; ++i) {
            Carrier::Ask ask = carriedAsk(&spans, static_cast<float>(i) / 30.0f, 4.0f, 1);
            for (V3* p : {&ask.body.right.wrist, &ask.body.right.index1, &ask.body.right.pinky1}) p->y += 4.0 + 10.0 * wide;
            w.step(ask);
        }
        CARRIED_REQUIRE(w.carrier.shown().size() == 1);
        scales[wide] = w.carrier.shown()[0].scale;
    }
    CHECK(scales[0] > 0.84);
    CHECK(scales[1] > scales[0] + 0.15);
    CHECK(scales[1] < 1.41);
}

namespace {

// What is between a palm as the gripper wants it and the place on the thing it should hold.
double carriedGripGap(const Kind& kind, const Placed& at, const Bearer& body, const Gripper& gripper, bool right) {
    const Want& w = gripper.hand(right);
    return w.turned ? carriedGap(palmOf(w.wrist, w.frame, body.size), gripAt(kind, at, body, right)) : 1.0e9;
}

// The same body, `size` as tall and wide.
Bearer carriedSized(Bearer b, double size) {
    for (V3* p : {&b.head, &b.shoulderR, &b.shoulderL, &b.hipR, &b.hipL}) *p = arm::mul(*p, size);
    for (holds::Hand* h : {&b.right, &b.left}) {
        for (V3* p : {&h->wrist, &h->index1, &h->index2, &h->index3, &h->middle1, &h->middle2, &h->pinky1, &h->thumb3}) *p = arm::mul(*p, size);
        h->size = size;
    }
    b.size = size;
    return b;
}
// Face to face with whoever stands at 0, `off` cm away.
Bearer carriedOpposite(Bearer b, double off) {
    const auto turn = [off](V3& p) { p = V3{off - p.x, -p.y, p.z}; };
    for (V3* p : {&b.head, &b.shoulderR, &b.shoulderL, &b.hipR, &b.hipL}) turn(*p);
    for (holds::Hand* h : {&b.right, &b.left}) {
        for (V3* p : {&h->wrist, &h->index1, &h->index2, &h->index3, &h->middle1, &h->middle2, &h->pinky1, &h->thumb3}) turn(*p);
    }
    b.ahead = V3{-1.0, 0.0, 0.0};
    return b;
}

}  // namespace

TEST_CASE("carried: every big thing says where hands take hold of it") {
    for (const Kind& kind : carriedKinds()) {
        if (kind.shared) CHECK_MESSAGE(kind.grip.on, kind.name);
        if (kind.grip.on && !kind.grip.mouth) CHECK_MESSAGE(std::max(kind.grip.x, kind.grip.y) > 5.0, kind.name);
    }
}

TEST_CASE("carried: both hands of both carriers are at the handles, whatever their sizes, and ease on and off them") {
    const auto kind = std::find_if(carriedKinds().begin(), carriedKinds().end(), [](const Kind& k) { return k.name == "Chest"; });
    CARRIED_REQUIRE(kind != carriedKinds().end());
    const std::vector<Span> spans{carriedSpan("Chest", By::Both, 0.6f, 2.4f, Source::Ground, End::Ground)};
    const double off = 174.0;
    for (const double tall : {0.82, 1.0, 1.15}) {
        for (const double other : {0.82, 1.15}) {
            CAPTURE(tall);
            CAPTURE(other);
            CarriedWatch a;
            CarriedWatch b;
            Gripper mine;
            Gripper theirs;
            Placed stood;
            stood.at = V3{off * 0.5, 0.0, kind->lies};
            stood.x = V3{1.0, 0.0, 0.0};
            stood.x = kind->grip.y != 0.0 ? V3{0.0, 1.0, 0.0} : stood.x;
            a.lying.emplace_back(*kind, stood, V3{}, true);
            a.lying.back().rest();
            double was[4] = {0.0, 0.0, 0.0, 0.0};
            double worst = 0.0;
            double jump = 0.0;
            int held = 0;
            for (int i = 0; i < 105; ++i) {
                const float t = static_cast<float>(i) / 30.0f;
                const double up = std::clamp(std::min(t - 0.6, 2.4 - t) * 2.0, 0.0, 1.0);
                const Bearer one = carriedSized(carriedBody(0.0, -60.0 + 40.0 * up), tall);
                const Bearer two = carriedOpposite(carriedSized(carriedBody(0.0, -60.0 + 40.0 * up), other), off);
                Carrier::Ask helps = carriedAsk(nullptr, t, 3.5f, 1);
                helps.body = two;
                b.step(helps);
                Carrier::Ask ask = carriedAsk(&spans, t, 3.5f, 1);
                ask.body = one;
                ask.partner = &b.carrier;
                a.step(ask);
                Gripper::Ask grip;
                grip.spans = &spans;
                grip.time = t;
                grip.holder = &a.carrier;
                grip.body = one;
                grip.lying = &a.lying;
                grip.dt = 1.0 / 30.0;
                mine.step(carriedKinds(), grip);
                grip.body = two;
                grip.helps = true;
                theirs.step(carriedKinds(), grip);
                const double now[4] = {mine.hand(false).weight, mine.hand(true).weight, theirs.hand(false).weight, theirs.hand(true).weight};
                for (int h = 0; h < 4; ++h) {
                    jump = std::max(jump, std::fabs(now[h] - was[h]));
                    was[h] = now[h];
                }
                Placed at;
                if (!a.carrier.has("Chest", at)) continue;
                ++held;
                for (const bool right : {false, true}) {
                    CHECK(mine.hand(right).weight > 0.9);
                    CHECK(theirs.hand(right).weight > 0.9);
                    worst = std::max({worst, carriedGripGap(*kind, at, one, mine, right), carriedGripGap(*kind, at, two, theirs, right)});
                }
                // Each at its own end, its left and right hand not crossed over.
                CHECK(gripAt(*kind, at, one, true).x < at.at.x);
                CHECK(gripAt(*kind, at, two, true).x > at.at.x);
                CHECK(gripAt(*kind, at, one, true).y > gripAt(*kind, at, one, false).y);
                CHECK(gripAt(*kind, at, two, true).y < gripAt(*kind, at, two, false).y);
            }
            CHECK(held > 45);
            CHECK(worst < 2.0);  // cm
            CHECK(jump < 0.2);
            CHECK(mine.idle());  // and the clip has its hands back
            CHECK(theirs.idle());
        }
    }
}

TEST_CASE("carried: one alone holds a crate by its two lower edges, and lets go in a moment when hit") {
    const auto kind = std::find_if(carriedKinds().begin(), carriedKinds().end(), [](const Kind& k) { return k.name == "Crate"; });
    CARRIED_REQUIRE(kind != carriedKinds().end());
    const std::vector<Span> spans{carriedSpan("Crate", By::Both, 0.0f, 0.0f, Source::Goods, End::Stay)};
    for (const double size : {0.82, 1.0, 1.15}) {
        CAPTURE(size);
        CarriedWatch w;
        Gripper gripper;
        const Bearer body = carriedSized(carriedBody(), size);
        for (int i = 0; i < 60; ++i) {
            Carrier::Ask ask = carriedAsk(&spans, static_cast<float>(i) / 30.0f, 9.0f, 1);
            ask.body = body;
            ask.leaves = i < 45 ? Leaves::Calm : Leaves::Loses;
            if (i >= 45) ask.spans = nullptr;
            w.step(ask);
            Gripper::Ask grip;
            grip.spans = ask.spans;
            grip.time = ask.time;
            grip.holder = &w.carrier;
            grip.loses = i >= 45;
            grip.body = body;
            grip.lying = &w.lying;
            grip.dt = 1.0 / 30.0;
            gripper.step(carriedKinds(), grip);
            Placed at;
            if (i == 40) {
                CARRIED_REQUIRE(w.carrier.has("Crate", at));
                for (const bool right : {false, true}) {
                    CHECK(gripper.hand(right).weight > 0.99);
                    CHECK(carriedGripGap(*kind, at, body, gripper, right) < 2.0);
                    CHECK(gripAt(*kind, at, body, right).z < at.at.z);                 // under it, not through it
                    CHECK((gripAt(*kind, at, body, right).y > at.at.y) == right);      // each at its own side
                }
            }
        }
        CHECK(w.fell == 1);
        CHECK(gripper.idle());
    }
}

TEST_CASE("carried: a flute is blown at the lips, level, and both hands are at it") {
    const auto kind = std::find_if(carriedKinds().begin(), carriedKinds().end(), [](const Kind& k) { return k.name == "Flute"; });
    CARRIED_REQUIRE(kind != carriedKinds().end());
    CHECK(kind->grip.mouth);
    for (const double size : {0.82, 1.0, 1.15}) {
        CAPTURE(size);
        Bearer body = carriedSized(carriedBody(), size);
        body.mouth = true;
        body.lips = V3{11.0 * size, 0.0, 165.0 * size};
        body.face = V3{1.0, 0.0, 0.0};
        const Placed at = bear(kind->hold, body, true, kind->thick);
        CHECK(carriedGap(at.at, body.lips) < 3.0);
        CHECK(std::fabs(at.x.z) < 0.15);
        CHECK(at.x.y > 0.9);  // out to its right
        CarriedWatch w;
        Gripper gripper;
        const std::vector<Span> spans{carriedSpan("Flute", By::Both, 0.0f, 0.0f, Source::Belt, End::Belt)};
        for (int i = 0; i < 40; ++i) {
            Carrier::Ask ask = carriedAsk(&spans, static_cast<float>(i) / 30.0f, 9.0f, 1);
            ask.body = body;
            w.step(ask);
            Gripper::Ask grip;
            grip.spans = &spans;
            grip.time = ask.time;
            grip.holder = &w.carrier;
            grip.body = body;
            grip.dt = 1.0 / 30.0;
            gripper.step(carriedKinds(), grip);
        }
        for (const bool right : {false, true}) {
            const Want& want = gripper.hand(right);
            const holds::Hand& hand = right ? body.right : body.left;
            CHECK(want.weight > 0.99);
            const V3 pads = arm::add(arm::mul(arm::add(hand.index3, hand.middle2), 0.5), arm::sub(want.wrist, hand.wrist));
            const V3 from = arm::sub(pads, at.at);
            const double along = arm::dot(from, at.x);
            CHECK(along > 5.0);
            CHECK(arm::length(arm::sub(from, arm::mul(at.x, along))) < 3.0);  // on the tube
        }
    }
}
