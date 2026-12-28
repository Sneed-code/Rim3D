#include "doctest.h"

#include "ColonySim/ArmPose.h"

#include <cmath>

using namespace colony::arm;

namespace {

// Unreal's axes (x ahead, y right, z up), cm: a 1.70 m body standing at the origin.
BodyBones bcBody() {
    BodyBones b;
    b.waist = {0.0, 0.0, 105.0};
    b.chest = {0.0, 0.0, 138.0};
    b.neck = {0.0, 0.0, 146.0};
    b.head = {0.0, 0.0, 154.0};
    b.shoulderL = {0.0, -17.0, 142.0};
    b.shoulderR = {0.0, 17.0, 142.0};
    b.hipL = {0.0, -9.0, 95.0};
    b.hipR = {0.0, 9.0, 95.0};
    b.kneeL = {2.0, -10.0, 50.0};
    b.kneeR = {2.0, 10.0, 50.0};
    b.bLegs = true;
    return b;
}

struct BcShape {
    Capsule items[kBodyMaxCapsules];
    ArmObstacles body;
};

void bcFill(BcShape& s, const BodyBones& b) {
    s.body.items = s.items;
    s.body.count = bodyCapsules(b, s.items, kBodyMaxCapsules);
    s.body.upperRadius = 4.5;
    s.body.lowerRadius = 3.8;
    s.body.handFree = 4.0;
    s.body.shoulderFree = 6.0;
    s.body.skin = 1.0;
}

double bcLen(const V3& a, const V3& b) {
    return length(sub(a, b));
}

}  // namespace

TEST_CASE("Body clear: the body's tubes cover chest, neck, skull, hips, thighs") {
    Capsule items[kBodyMaxCapsules];
    const int n = bodyCapsules(bcBody(), items, kBodyMaxCapsules);
    CHECK(n == 7);
    // The skull sits above the head bone.
    bool skull = false;
    for (int i = 0; i < n; ++i) {
        skull = skull || (items[i].a.z > 155.0 && items[i].radius > 8.0);
    }
    CHECK(skull);
    // Breasts add two balls.
    BodyBones b = bcBody();
    b.breastL = {10.0, -8.0, 128.0};
    b.breastR = {10.0, 8.0, 128.0};
    b.breastRadius = 6.0;
    CHECK(bodyCapsules(b, items, kBodyMaxCapsules) == 9);
}

TEST_CASE("Body clear: a bigger head takes more room above the same neck") {
    Capsule made[kBodyMaxCapsules];
    Capsule grown[kBodyMaxCapsules];
    BodyBones b = bcBody();
    const int n = bodyCapsules(b, made, kBodyMaxCapsules);
    b.headSize = 1.3;
    CHECK(bodyCapsules(b, grown, kBodyMaxCapsules) == n);
    int larger = 0;
    for (int i = 0; i < n; ++i) {
        if (grown[i].radius > made[i].radius) {
            ++larger;
            CHECK(grown[i].radius == doctest::Approx(1.3 * made[i].radius));
            CHECK(bcLen(grown[i].a, b.head) == doctest::Approx(1.3 * bcLen(made[i].a, b.head)));
        }
    }
    CHECK(larger == 1);
}

TEST_CASE("Body clear: arms that don't clip are left exactly as animated") {
    BcShape s;
    bcFill(s, bcBody());
    // Hanging at the side, a little out.
    const V3 sh{0.0, 17.0, 142.0};
    const V3 el{-2.0, 23.0, 113.0};
    const V3 wr{4.0, 26.0, 87.0};
    const BodyClear c = clearArmOfBody(sh, el, wr, s.body);
    CHECK_FALSE(c.changed);
    CHECK(c.clipBefore <= 1.5);
    CHECK(bcLen(c.elbow, el) == doctest::Approx(0.0));
    CHECK(bcLen(c.wrist, wr) == doctest::Approx(0.0));
    // Reaching forward, and raised overhead.
    CHECK_FALSE(clearArmOfBody(sh, {28.0, 22.0, 138.0}, {54.0, 18.0, 136.0}, s.body).changed);
    CHECK_FALSE(clearArmOfBody(sh, {0.0, 22.0, 170.0}, {4.0, 20.0, 196.0}, s.body).changed);
}

TEST_CASE("Body clear: a left forearm through the head swings out round it, the hand where it was") {
    // The zeushammer's wind-up (sneed 2026-12-10, "the left arm disappears"): both hands up behind the right shoulder,
    // the left elbow aimed out and down, so the left forearm crossed through the skull.
    BcShape s;
    bcFill(s, bcBody());
    const V3 sh{0.0, -17.0, 142.0};
    const V3 wr{-6.0, 10.0, 172.0};  // behind and above the right shoulder
    // An elbow that puts the forearm through the skull (the elbow on the left of the face, the forearm across it).
    const double upper = 29.0, lower = 26.0;
    const ArmSolve bad = solveArm(sh, upper, lower, wr, V3{1.0, -0.6, 0.6});
    const double before = bodyClip(sh, bad.elbow, bad.wrist, s.body, 4.0);
    CHECK(before > 3.0);
    const BodyClear c = clearArmOfBody(sh, bad.elbow, bad.wrist, s.body);
    CHECK(c.changed);
    CHECK(c.clipAfter < 1.0);
    CHECK(c.clipAfter < before);
    CHECK(bcLen(c.wrist, bad.wrist) == doctest::Approx(0.0).epsilon(1e-6));  // the hand (and the weapon) stays
    // The bones keep their lengths.
    CHECK(bcLen(c.elbow, sh) == doctest::Approx(bcLen(bad.elbow, sh)).epsilon(1e-6));
    CHECK(bcLen(c.wrist, c.elbow) == doctest::Approx(bcLen(bad.wrist, bad.elbow)).epsilon(1e-6));
}

TEST_CASE("Body clear: a hand inside the chest comes out of it; a hand on a grip never moves") {
    BcShape s;
    bcFill(s, bcBody());
    const V3 sh{0.0, 17.0, 142.0};
    const V3 wr{2.0, 3.0, 125.0};  // in the ribcage
    const ArmSolve in = solveArm(sh, 29.0, 26.0, wr, V3{0.2, 1.0, -0.4});
    const BodyClear c = clearArmOfBody(sh, in.elbow, in.wrist, s.body);
    CHECK(c.changed);
    CHECK(c.pushed > 3.0);
    CHECK(c.clipAfter < c.clipBefore);
    CHECK(c.clipAfter <= 1.5);
    const BodyClear held = clearArmOfBody(sh, in.elbow, in.wrist, s.body, 0.0, 4.0, 1.5, 12.0, true);
    CHECK(bcLen(held.wrist, in.wrist) == doctest::Approx(0.0));
}

TEST_CASE("Body clear: the swing eases back over frames once clear, never jumping") {
    BcShape s;
    bcFill(s, bcBody());
    const V3 sh{0.0, 17.0, 142.0};
    const V3 el{-2.0, 23.0, 113.0};
    const V3 wr{4.0, 26.0, 87.0};
    double swivel = 60.0;
    for (int frame = 0; frame < 10; ++frame) {
        const BodyClear c = clearArmOfBody(sh, el, wr, s.body, swivel);
        CHECK(std::fabs(c.swivel - swivel) <= 12.0 + 1e-9);
        CHECK(std::fabs(c.swivel) <= std::fabs(swivel));
        swivel = c.swivel;
    }
    CHECK(std::fabs(swivel) < 0.5);
}

TEST_CASE("Body clear: a worn pack is an obstacle like the body") {
    BcShape s;
    bcFill(s, bcBody());
    // A pack on the back: a tube behind the chest.
    s.items[s.body.count++] = Capsule{{-22.0, 0.0, 110.0}, {-22.0, 0.0, 140.0}, 13.0};
    const V3 sh{0.0, -17.0, 142.0};
    const V3 wr{-30.0, -4.0, 128.0};  // the hand behind the back, inside the pack
    const ArmSolve in = solveArm(sh, 29.0, 26.0, wr, V3{0.0, -1.0, 0.0});
    const BodyClear c = clearArmOfBody(sh, in.elbow, in.wrist, s.body);
    CHECK(c.clipBefore > 3.0);
    CHECK(c.clipAfter < c.clipBefore);
}
