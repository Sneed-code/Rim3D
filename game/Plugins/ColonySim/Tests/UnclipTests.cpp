// The no-clipping rule (docs/design/no-clipping.md): tubes measured from skin, limbs eased out of bodies.

#include "doctest.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "ColonySim/Unclip.h"

using namespace colony;
using arm::V3;
using unclip::Frame;
using unclip::Tube;

namespace {

Frame unclipAt(double x, double y, double z) { return Frame{{x, y, z}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}}; }

// A stick person of rings of skin: hips 0, waist 1, chest 2, and an arm: upper 3, lower 4, hand 5.
struct Doll {
    std::vector<int> parent{-1, 0, 1, 2, 3, 4};
    std::vector<Frame> rest{unclipAt(0, 0, 1.0), unclipAt(0, 0, 1.2), unclipAt(0, 0, 1.4), unclipAt(0.22, 0, 1.45), unclipAt(0.5, 0, 1.45), unclipAt(0.76, 0, 1.45)};
    unclip::Rig rig;
    unclip::Solver solver;

    Doll() {
        std::vector<unclip::Skin> skin;
        const auto ring = [&skin](int bone, const V3& a, const V3& b, double r) {
            const bool up = std::abs(b.z - a.z) > std::abs(b.x - a.x);
            for (int i = 0; i <= 8; ++i) {
                for (int k = 0; k < 16; ++k) {
                    const double t = 6.283185307179586 * k / 16.0;
                    const V3 mid = arm::add(a, arm::mul(arm::sub(b, a), i / 8.0));
                    skin.push_back({arm::add(mid, up ? V3{r * std::cos(t), r * std::sin(t), 0} : V3{0, r * std::cos(t), r * std::sin(t)}), bone});
                }
            }
        };
        ring(0, {0, 0, 0.9}, {0, 0, 1.15}, 0.13);
        ring(1, {0, 0, 1.15}, {0, 0, 1.35}, 0.12);
        ring(2, {0, 0, 1.35}, {0, 0, 1.6}, 0.13);
        ring(3, {0.22, 0, 1.45}, {0.5, 0, 1.45}, 0.045);
        ring(4, {0.5, 0, 1.45}, {0.76, 0, 1.45}, 0.035);
        ring(5, {0.76, 0, 1.45}, {0.94, 0, 1.45}, 0.03);
        rig.build(parent, rest, unclip::measure(parent, rest, skin), {unclip::Limb{{3, 4, 5}, 0.15, true, false}});
    }

    // The arm's joints put where they are asked, each bone turned along.
    std::vector<Frame> posed(const V3& elbow, const V3& wrist, double x = 0.0) const {
        std::vector<Frame> p = rest;
        const V3 joints[3] = {rest[3].at, elbow, wrist};
        for (size_t k = 0; k < 3; ++k) {
            Frame& f = p[3 + k];
            f.at = joints[k];
            f.x = arm::normal(k < 2 ? arm::sub(joints[k + 1], joints[k]) : arm::sub(joints[2], joints[1]));
            f.y = arm::normal(arm::cross(std::abs(f.x.z) < 0.9 ? V3{0, 0, 1} : V3{0, 1, 0}, f.x));
            f.z = arm::cross(f.x, f.y);
        }
        for (Frame& f : p) {
            f.at.x += x;
        }
        return p;
    }
    double deep(const std::vector<Frame>& pose, const std::vector<unclip::Other>& others = {}) const {
        return unclip::clipping(rig, unclip::place(rig.tubes(), pose), others, unclip::Floor{}, unclip::Tuning{});
    }
};

double unclipApart(const Frame& a, const Frame& b) { return arm::length(arm::sub(a.at, b.at)); }

// An elbow and a wrist at the doll's own bone lengths, the hand across the belly and far inside it.
const V3 kElbow{0.22, -0.02, 1.1706};
const V3 kWrist{0.02, -0.03, 1.0049};

}  // namespace

TEST_CASE("Unclip: skin is measured into tubes of its own thickness") {
    const Doll doll;
    bool arm = false;
    for (const unclip::BoneTube& t : doll.rig.tubes()) {
        if (t.bone == 3) {
            arm = true;
            CHECK(t.tube.ra == doctest::Approx(0.045).epsilon(0.05));
            CHECK(arm::length(arm::sub(t.tube.b, t.tube.a)) + t.tube.ra + t.tube.rb == doctest::Approx(0.28).epsilon(0.1));
        }
    }
    CHECK(arm);
    CHECK(doll.deep(doll.rest) == 0.0);
}

TEST_CASE("Unclip: a clean pose is left exactly as it was") {
    Doll doll;
    std::vector<Frame> pose = doll.rest;
    const unclip::Report r = doll.solver.step(doll.rig, doll.parent, pose, {}, unclip::Floor{}, 1.0 / 30.0);
    CHECK(r.moved == 0.0);
    CHECK(doll.solver.idle());
    for (size_t i = 0; i < pose.size(); ++i) {
        CHECK(pose[i].at.x == doll.rest[i].at.x);
        CHECK(pose[i].at.z == doll.rest[i].at.z);
    }
}

TEST_CASE("Unclip: a hand inside the belly comes out and the arm keeps its length") {
    Doll doll;
    const std::vector<Frame> wanted = doll.posed(kElbow, kWrist);
    CHECK(doll.deep(wanted) > 0.08);
    std::vector<Frame> pose = wanted;
    doll.solver.step(doll.rig, doll.parent, pose, {}, unclip::Floor{}, 1.0 / 30.0);
    CHECK(doll.deep(pose) < 0.01);
    CHECK(unclipApart(pose[3], pose[4]) == doctest::Approx(unclipApart(wanted[3], wanted[4])).epsilon(0.001));
    CHECK(unclipApart(pose[4], pose[5]) == doctest::Approx(unclipApart(wanted[4], wanted[5])).epsilon(0.001));
    CHECK(unclipApart(pose[3], wanted[3]) == doctest::Approx(0.0));
}

TEST_CASE("Unclip: it eases in and out, never faster than its speed") {
    Doll doll;
    const unclip::Tuning tuning;
    const double dt = 1.0 / 30.0;
    std::vector<Frame> last = doll.rest;
    doll.solver.step(doll.rig, doll.parent, last, {}, unclip::Floor{}, dt);
    double fastest = 0.0;
    std::vector<V3> off(6);
    for (int i = 0; i < 90; ++i) {
        // Into the belly over ten frames, there for a second, then out again.
        const double t = std::clamp(i < 45 ? i / 10.0 : (55 - i) / 10.0, 0.0, 1.0);
        const V3 e = arm::mul(arm::normal(arm::sub(arm::add(arm::mul(V3{0.5, 0, 1.45}, 1 - t), arm::mul(kElbow, t)), doll.rest[3].at)), 0.28);
        const V3 elbow = arm::add(doll.rest[3].at, e);
        const V3 w = arm::mul(arm::normal(arm::sub(arm::add(arm::mul(V3{0.76, 0, 1.45}, 1 - t), arm::mul(kWrist, t)), elbow)), 0.26);
        const std::vector<Frame> wanted = doll.posed(elbow, arm::add(elbow, w));
        std::vector<Frame> pose = wanted;
        doll.solver.step(doll.rig, doll.parent, pose, {}, unclip::Floor{}, dt);
        for (size_t k = 4; k < 6; ++k) {
            const V3 now = arm::sub(pose[k].at, wanted[k].at);
            fastest = std::max(fastest, arm::length(arm::sub(now, off[k])) / dt);
            off[k] = now;
        }
    }
    CHECK(fastest < 2.0 * tuning.speed);  // the lengths of the bones may add a little to it
    CHECK(arm::length(off[5]) < 0.01);    // and back on its animation at the end
}

TEST_CASE("Unclip: two bodies in one place part, half each, and stay on the ground") {
    Doll one;
    Doll two;
    std::vector<Frame> a = one.rest;
    std::vector<Frame> b = two.rest;
    for (int i = 0; i < 40; ++i) {
        a = one.rest;
        b = two.rest;
        for (Frame& f : b) {
            f.at.y += 0.18;  // two chests of 0.13 m
        }
        const std::vector<Tube> ta = unclip::place(one.rig.tubes(), a);
        const std::vector<Tube> tb = unclip::place(two.rig.tubes(), b);
        one.solver.step(one.rig, one.parent, a, {{tb.data(), static_cast<int>(tb.size()), 0.5, nullptr}}, unclip::Floor{}, 1.0 / 30.0);
        two.solver.step(two.rig, two.parent, b, {{ta.data(), static_cast<int>(ta.size()), 0.5, nullptr}}, unclip::Floor{}, 1.0 / 30.0);
    }
    CHECK(b[0].at.y - a[0].at.y > 0.24);
    CHECK(a[0].at.y < -0.02);
    CHECK(b[0].at.y > 0.20);
    CHECK(a[0].at.z == doctest::Approx(1.0));
}

TEST_CASE("Unclip: an arm run through someone goes round them") {
    Doll one;
    Doll two;
    // They stand a little beyond the elbow; the arm reaches straight through to their back.
    std::vector<Frame> b = two.rest;
    for (Frame& f : b) {
        f.at.x += 0.55;
    }
    const std::vector<Tube> tb = unclip::place(two.rig.tubes(), b);
    std::vector<unsigned char> trunk;
    for (size_t i = 0; i < tb.size(); ++i) {
        trunk.push_back(two.rig.limbOf(static_cast<int>(i)) < 0 ? 1 : 0);
    }
    const std::vector<unclip::Other> others{{tb.data(), static_cast<int>(tb.size()), 0.5, trunk.data()}};
    CHECK(one.deep(one.rest, others) > 0.08);
    std::vector<Frame> pose;
    for (int i = 0; i < 40; ++i) {
        pose = one.rest;
        one.solver.step(one.rig, one.parent, pose, others, unclip::Floor{}, 1.0 / 30.0);
    }
    CHECK(one.deep(pose, others) < 0.02);
}

TEST_CASE("Unclip: a hand that stands out from what it touches lies down on it") {
    Doll doll;
    // A broad back beside the hand, turned 20 degrees from it, the wrist against it.
    const V3 along{std::cos(0.35), -std::sin(0.35), 0.0};
    const V3 off{std::sin(0.35), std::cos(0.35), 0.0};
    const V3 wrist = doll.rest[5].at;
    const V3 mid = arm::sub(wrist, arm::mul(off, 0.2 + 0.042));
    const Tube back{arm::sub(mid, arm::mul(along, 0.05)), arm::add(mid, arm::mul(along, 0.4)), 0.2, 0.2};
    const std::vector<unclip::Other> others{{&back, 1, 1.0, nullptr}};
    std::vector<Frame> pose;
    for (int i = 0; i < 40; ++i) {
        pose = doll.rest;
        doll.solver.step(doll.rig, doll.parent, pose, others, unclip::Floor{}, 1.0 / 30.0);
    }
    CHECK(arm::dot(pose[5].x, off) < 0.7 * arm::dot(doll.rest[5].x, off));
    CHECK(unclipApart(pose[5], doll.rest[5]) < 0.02);
    CHECK(doll.deep(pose, others) < 0.005);
    for (int i = 0; i < 60; ++i) {  // and stands as animated again once the back is gone
        pose = doll.rest;
        doll.solver.step(doll.rig, doll.parent, pose, {}, unclip::Floor{}, 1.0 / 30.0);
    }
    CHECK(arm::dot(pose[5].x, doll.rest[5].x) > 0.95);
}

TEST_CASE("Unclip: a leg held between jaws leaves by the gap between the lips") {
    // The trunk lies along x in the mouth; the leg starts above the gap and points up through the upper lip.
    unclip::Rig rig;
    const std::vector<int> parent{-1, 0, 1, 2};
    const std::vector<Frame> rest{unclipAt(0, 0, 0), unclipAt(0.1, 0, 0), unclipAt(0.5, 0, 0), unclipAt(0.9, 0, 0)};
    const std::vector<unclip::BoneTube> tubes{{0, {{-0.6, 0, 0}, {-0.4, 0, 0}, 0.12, 0.12}}, {0, {{-0.4, 0, 0}, {-0.2, 0, 0}, 0.12, 0.12}}, {0, {{-0.2, 0, 0}, {0.05, 0, 0}, 0.12, 0.12}},
                                              {1, {{0, 0, 0}, {0.4, 0, 0}, 0.07, 0.06}},
                                              {2, {{0, 0, 0}, {0.4, 0, 0}, 0.05, 0.04}}, {3, {{0, 0, 0}, {0.1, 0, 0}, 0.04, 0.04}}};
    rig.build(parent, rest, tubes, {unclip::Limb{{1, 2, 3}, 0.3, false, true}});
    const V3 up = arm::normal(V3{0.8, 0.0, 0.6});
    std::vector<Frame> pose = rest;
    for (size_t k = 1; k < 4; ++k) {
        pose[k].at = arm::add(rest[1].at, arm::mul(up, 0.4 * static_cast<double>(k - 1)));
        pose[k].x = up;
        pose[k].z = arm::cross(up, V3{0, 1, 0});
    }
    unclip::Tuning tuning;
    tuning.shift = 0.0;
    tuning.gripped = 0.985;
    tuning.lane = {1, 0, 0};
    tuning.open = {0, 0, 1};
    tuning.gap = {0, 0, -0.15};
    tuning.lips = 0.42;
    unclip::Solver solver;
    const Tube snout{{0.0, 0.0, 0.2}, {0.35, 0.0, 0.2}, 0.1, 0.1};
    solver.step(rig, parent, pose, {{&snout, 1, 1.0, nullptr}}, unclip::Floor{}, 1.0 / 30.0, tuning);
    const V3 thigh = arm::normal(arm::sub(pose[2].at, pose[1].at));
    const V3 wanted = arm::normal(V3{0.32, 0.0, -0.15});
    CHECK(arm::dot(thigh, wanted) > 0.98);
    CHECK(arm::length(arm::sub(pose[2].at, pose[1].at)) == doctest::Approx(0.4).epsilon(0.01));
}

TEST_CASE("Unclip: a giant's shoulders may rise to his jaw, but nothing else of his may") {
    // Chest 0, neck 1 and head 2, and beside the neck a shoulder 3; an upper arm 4 hangs on it. Every bone is one block of skin.
    const std::vector<int> parent{-1, 0, 1, 0, 3};
    const std::vector<Frame> rest{unclipAt(0, 0, 1.3), unclipAt(0, 0, 1.5), unclipAt(0, 0, 1.62), unclipAt(0.05, 0, 1.45), unclipAt(0.2, 0, 1.45)};
    std::vector<unclip::BoneTube> tubes;
    for (int b = 0; b < 5; ++b) {
        tubes.push_back({b, Tube{{0, 0, 0}, {b >= 3 ? 0.1 : 0.0, 0, b >= 3 ? 0.0 : 0.1}, 0.04, 0.04}});
    }
    unclip::Rig rig;
    rig.build(parent, rest, tubes, {unclip::Limb{{1, 2}, 0.3, false, true}});
    CHECK(rig.allowed(2, 3) > 100.0);
    CHECK(rig.allowed(3, 2) > 100.0);
    CHECK(rig.allowed(2, 4) < 0.01);
    CHECK(rig.allowed(2, 0) < 0.01);
}

TEST_CASE("Unclip: a thick body sits higher on what it rides, a thin one where it was") {
    const Doll doll;
    std::vector<Tube> own = unclip::place(doll.rig.tubes(), doll.rest);
    // A horse's back under the hips, which are 0.13 thick and end at 0.9.
    const auto high = [&](double top) {
        const Tube back{{0, -0.6, top - 0.25}, {0, 0.6, top - 0.25}, 0.25, 0.25};
        return unclip::seatRise(doll.rig, own, unclip::Other{&back, 1, 1.0, nullptr}, {0, 0, 1}, 0.015, 0.15);
    };
    CHECK(high(0.7) == doctest::Approx(0.0));
    const double some = high(0.95);
    CHECK(some > 0.01);
    CHECK(some < 0.08);
    CHECK(high(1.0) > some);
    CHECK(high(1.4) <= 0.15);
}

TEST_CASE("Unclip: a hand on a grip stays on it") {
    Doll doll;
    // The hand in front of the chest, the elbow pressed into the ribs.
    const V3 elbow{0.08, -0.05, 1.2146};
    const V3 wrist = arm::add(elbow, arm::mul(arm::normal(V3{0.05, -0.9, 0.3}), 0.26));
    std::vector<Frame> pose = doll.posed(elbow, wrist);
    const double before = doll.deep(pose);
    CHECK(before > 0.03);
    unclip::Tuning tuning;
    tuning.fixed = 1u;
    doll.solver.step(doll.rig, doll.parent, pose, {}, unclip::Floor{}, 1.0 / 30.0, tuning);
    CHECK(arm::length(arm::sub(pose[5].at, wrist)) < 0.005);
    CHECK(doll.deep(pose) < 0.5 * before);
}

TEST_CASE("Unclip: an arm the arm solver poses stays exactly as it is, frame after frame") {
    Doll doll;
    const V3 elbow{0.08, -0.05, 1.2146};
    const V3 wrist = arm::add(elbow, arm::mul(arm::normal(V3{0.05, -0.9, 0.3}), 0.26));
    const std::vector<Frame> held = doll.posed(elbow, wrist);
    // Free at first, so that it has been moved off its animation; then a hand on a grip.
    std::vector<Frame> pose = held;
    doll.solver.step(doll.rig, doll.parent, pose, {}, unclip::Floor{}, 1.0 / 30.0);
    CHECK(arm::length(arm::sub(pose[4].at, elbow)) > 0.01);
    unclip::Tuning tuning;
    tuning.still = 1u;
    for (int frame = 0; frame < 60; ++frame) {
        pose = held;
        doll.solver.step(doll.rig, doll.parent, pose, {}, unclip::Floor{}, 1.0 / 30.0, tuning);
        if (frame >= 10) {
            CHECK(arm::length(arm::sub(pose[4].at, elbow)) < 1e-6);
            CHECK(arm::length(arm::sub(pose[5].at, wrist)) < 1e-6);
        }
    }
    // Somebody else in its way doesn't move it either.
    const Tube post{{0.05, -0.2, 1.0}, {0.05, -0.2, 1.5}, 0.08, 0.08};
    const std::vector<unclip::Other> others{unclip::Other{&post, 1, 1.0, nullptr}};
    pose = held;
    doll.solver.step(doll.rig, doll.parent, pose, others, unclip::Floor{}, 1.0 / 30.0, tuning);
    CHECK(arm::length(arm::sub(pose[5].at, wrist)) < 1e-6);
}

TEST_CASE("Unclip: the same poses give the same answer") {
    Doll one;
    Doll two;
    std::vector<Frame> a = one.posed(kElbow, kWrist);
    std::vector<Frame> b = a;
    one.solver.step(one.rig, one.parent, a, {}, unclip::Floor{}, 0.03);
    two.solver.step(two.rig, two.parent, b, {}, unclip::Floor{}, 0.03);
    CHECK(a[5].at.x == b[5].at.x);
    CHECK(a[5].at.y == b[5].at.y);
}

TEST_CASE("Unclip: a bone drawn larger carries larger tubes") {
    Frame f{{1.0, 2.0, 3.0}, {0, 1, 0}, {-1, 0, 0}, {0, 0, 1}};
    f.size = 1.3;
    const V3 at = unclip::toWorld(f, {0.1, 0.2, 0.3});
    CHECK(arm::length(arm::sub(at, f.at)) == doctest::Approx(1.3 * arm::length(V3{0.1, 0.2, 0.3})));
    const V3 back = unclip::toLocal(f, at);
    CHECK(back.x == doctest::Approx(0.1));
    CHECK(back.y == doctest::Approx(0.2));
    CHECK(back.z == doctest::Approx(0.3));
    const std::vector<Tube> drawn = unclip::place({unclip::BoneTube{0, Tube{{0, 0, 0}, {0, 0, 0.1}, 0.05, 0.04}}}, {f});
    CHECK(drawn.size() == 1);
    CHECK(drawn[0].ra == doctest::Approx(0.065));
    CHECK(drawn[0].rb == doctest::Approx(0.052));
    CHECK(drawn[0].b.z == doctest::Approx(3.13));
}
