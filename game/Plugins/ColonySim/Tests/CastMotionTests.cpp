#include "doctest.h"

#include "ColonySim/CastMotion.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>
#include <vector>

// The one casting motion (docs/design/abilities.md "The body in it"): it begins from nothing, never jerks, wherever it is broken
// off or begun again, ends as it began, and leaves the feet where they were.
using namespace colony::cast;
using colony::arm::add;
using colony::arm::length;
using colony::arm::mul;
using colony::arm::sub;

namespace {

constexpr float kCastFrame = 1.0f / 60.0f;
constexpr Kind kCastKinds[] = {Kind::Fire, Kind::Storm, Kind::Mind, Kind::Frost, Kind::Knell, Kind::Bolt, Kind::Maw, Kind::Blink, Kind::Chain, Kind::Rise, Kind::Crush, Kind::Halt, Kind::Roots, Kind::Bound, Kind::Haul, Kind::Scream, Kind::Blizzard, Kind::Braced, Kind::Nova, Kind::Shadow, Kind::Ward, Kind::Cover, Kind::Tide};

// The spells' own courses. 1.5 s to full and a throw of a third of a second; two seconds to the strike; half a second's hold, then drawn back.
Input castCourse(Kind kind, double t) {
    Input in;
    in.kind = kind;
    in.on = true;
    if (kind == Kind::Fire) {
        in.power = static_cast<float>(std::min(1.0, t / 1.5));
        in.ball = 0.5f * in.power;
        in.swing = t > 2.0 ? static_cast<float>((t - 2.0) / 0.33) : -1.0f;
        in.on = t < 2.33;
    } else if (kind == Kind::Storm) {
        in.power = static_cast<float>(t / 2.0);
        in.on = t < 2.0;
    } else if (kind == Kind::Frost) {
        in.power = static_cast<float>(std::min(1.0, t / 0.6));
        in.swing = t > 0.6 ? static_cast<float>((t - 0.6) / 0.42) : -1.0f;
        in.on = t < 1.02;
    } else if (kind == Kind::Knell) {  // a fifth of a second, then three pulses a sixth apart
        in.power = static_cast<float>(std::min(1.0, t / 0.2));
        const int shot = std::min(2, static_cast<int>((t - 0.2) / 0.17));
        in.swing = t > 0.2 ? static_cast<float>(std::min(1.0, (t - 0.2) / 0.17 - shot)) : -1.0f;
        in.left = shot == 1;
        in.more = shot < 2;
        in.on = t < 0.77;
    } else if (kind == Kind::Bolt) {
        in.power = static_cast<float>(std::min(1.0, t / 0.6));
        in.swing = t > 1.0 ? static_cast<float>((t - 1.0) / 0.27) : -1.0f;
        in.on = t < 1.27;
    } else if (kind == Kind::Maw || kind == Kind::Crush) {
        in.power = static_cast<float>(std::min(1.0, t / 0.9));
        in.swing = t > 0.9 ? static_cast<float>((t - 0.9) / 0.4) : -1.0f;
        in.on = t < 1.3;
    } else if (kind == Kind::Nova) {
        in.power = static_cast<float>(std::min(1.0, t / 0.45));
        in.swing = t > 0.45 ? static_cast<float>((t - 0.45) / 0.467) : -1.0f;
        in.on = t < 0.917;
    } else if (kind == Kind::Shadow) {
        in.power = static_cast<float>(std::min(1.0, t / 0.45));
        in.ball = 0.31f * in.power;
        in.swing = t > 0.45 ? static_cast<float>((t - 0.45) / 0.4) : -1.0f;
        in.on = t < 0.85;
    } else if (kind == Kind::Haul || kind == Kind::Blizzard || kind == Kind::Tide) {
        in.power = static_cast<float>(std::min(1.0, t));
        in.swing = t > 1.0 ? static_cast<float>((t - 1.0) / 0.47) : -1.0f;
        in.on = t < 1.47;
    } else if (kind == Kind::Blink) {
        in.swing = static_cast<float>(t / 0.3);
        in.on = t < 0.3;
    } else if (kind == Kind::Chain || kind == Kind::Rise || kind == Kind::Halt || kind == Kind::Scream) {
        const double gathers = kind == Kind::Rise ? 0.5 : kind == Kind::Scream ? 0.55 : kind == Kind::Halt ? 1.1 : 0.4, goes = kind == Kind::Chain ? 0.4 : kind == Kind::Halt ? 0.9 : kind == Kind::Rise ? 0.33 : 0.6;
        in.power = static_cast<float>(std::min(1.0, t / gathers));
        in.swing = t > gathers ? static_cast<float>((t - gathers) / goes) : -1.0f;
        in.on = t < gathers + goes;
    } else if (kind == Kind::Roots) {
        in.power = static_cast<float>(std::min(1.0, t / 0.5));
        in.swing = t > 0.5 ? static_cast<float>((t - 0.5) / 0.4) : -1.0f;
        in.on = t < 0.9;
    } else if (kind == Kind::Ward || kind == Kind::Cover) {  // a guard, or arms up under blows: two seconds, struck three times
        const double hit = std::min({t > 0.6 ? t - 0.6 : 9.0, t > 1.0 ? t - 1.0 : 9.0, t > 1.5 ? t - 1.5 : 9.0});
        in.power = static_cast<float>(std::min(1.0, 0.5 * t));
        in.swing = static_cast<float>(std::clamp(1.0 - hit / 0.35, 0.0, 1.0));
        in.on = t < 2.15;
    } else if (kind == Kind::Bound || kind == Kind::Braced) {  // no spell of theirs: roots round them
        in.power = static_cast<float>(std::min(1.0, t / 0.4));
        in.on = t < 3.5;  // (five seconds in the game; the test leaves too little time to settle after those)
    } else {
        in.power = static_cast<float>(std::min(1.0, 0.35 + t));
        in.heavy = 0.8f;
        in.both = true;
        in.go = {0.0, 2.0 * std::sin(3.0 * t), 0.0};
        in.swing = t > 1.8 ? static_cast<float>((t - 1.8) / 0.3) : -1.0f;
        in.on = t < 2.1;
    }
    return in;
}

// Where the hands of it are, from the shoulders, as far as they are its own.
std::vector<double> castNumbers(const Pose& p) {
    std::vector<double> all{p.bend * 0.01, p.twist * 0.01, p.lean * 0.01, p.sink, p.raise[0] * 0.01, p.raise[1] * 0.01, p.heed * 0.2};
    for (const ArmPose& a : p.arm) {
        const V3 hand = mul(sub(a.hand, {0.0, 0.0, -0.95}), a.weight);  // against an arm that hangs
        all.insert(all.end(), {hand.x, hand.y, hand.z});
    }
    return all;
}

struct CastRun {
    double step = 0.0;  // the most anything changed in a frame,
    double jerk = 0.0;  // and the most that change changed
    double left = 0.0;  // and what was still to be seen of it 1.5 s after it ended
};

CastRun castPlay(Kind kind, double stop, double again = 1.0e9) {
    Motion m;
    CastRun run;
    std::vector<double> was = castNumbers(m.pose()), speed(was.size(), 0.0);
    double ended = -1.0;
    for (int i = 0; i < 600; ++i) {
        const double t = i * static_cast<double>(kCastFrame);
        Input in = castCourse(kind, t >= again ? t - again : t);
        in.on = in.on && (t < stop || t >= again);
        const Pose& p = m.step(in, kCastFrame);
        const std::vector<double> now = castNumbers(p);
        for (size_t k = 0; k < now.size(); ++k) {
            const double by = now[k] - was[k];
            run.step = std::max(run.step, std::abs(by));
            run.jerk = std::max(run.jerk, std::abs(by - speed[k]));
            speed[k] = by;
        }
        was = now;
        if (in.on) {
            ended = -1.0;
        } else if (ended < 0.0) {
            ended = t;
        }
        if (!in.on && t - ended > 1.5) {
            for (const double n : now) {
                run.left = std::max(run.left, std::abs(n));
            }
        }
    }
    CHECK(m.over());
    return run;
}

// A plain body, 1.8 m: x ahead, y to its right, z up.
struct CastBody {
    std::vector<std::string> names;
    std::vector<int> parent;
    std::vector<Frame> rest;
    int bone(const std::string& name, int under, V3 at) {
        names.push_back(name);
        parent.push_back(under);
        rest.push_back(Frame{at, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}});
        return static_cast<int>(names.size()) - 1;
    }
    CastBody() {
        const int hips = bone("pelvis", bone("root", -1, {}), {0, 0, 0.95});
        const int low = bone("spine_01", hips, {0, 0, 1.05});
        const int mid = bone("spine_02", low, {0, 0, 1.2});
        const int high = bone("spine_03", mid, {0, 0, 1.35});
        bone("head", bone("neck_01", high, {0, 0, 1.52}), {0, 0, 1.62});
        for (const int side : {0, 1}) {
            const std::string end = side == 0 ? "_l" : "_r";
            const double y = side == 0 ? -1.0 : 1.0;
            const int hand = bone("hand" + end, bone("lowerarm" + end, bone("upperarm" + end, bone("clavicle" + end, high, {0, 0.03 * y, 1.45}), {0, 0.18 * y, 1.45}), {-0.02, 0.2 * y, 1.17}), {0.02, 0.2 * y, 0.91});
            int k = 0;
            for (const char* finger : {"index_0", "middle_0", "ring_0", "pinky_0"}) {
                int above = hand;
                for (int i = 1; i <= 3; ++i) {
                    above = bone(finger + std::to_string(i) + end, above, {0.05 - 0.02 * k, 0.2 * y - 0.004 * i * y, 0.83 - 0.03 * (i - 1)});
                }
                ++k;
            }
            const int foot = bone("foot" + end, bone("calf" + end, bone("thigh" + end, hips, {0, 0.1 * y, 0.92}), {0.03, 0.1 * y, 0.5}), {0, 0.1 * y, 0.08});
            bone("ball" + end, foot, {0.14, 0.1 * y, 0.02});
        }
    }
    int find(const char* name) const { return static_cast<int>(std::find(names.begin(), names.end(), name) - names.begin()); }
};

}  // namespace

TEST_CASE("casting: nothing jumps, whenever it is broken off or begun again") {
    for (const Kind kind : kCastKinds) {
        for (double stop = 0.05; stop < 3.0; stop += 0.15) {
            const CastRun run = castPlay(kind, stop);
            CAPTURE(static_cast<int>(kind));
            CAPTURE(stop);
            CHECK(run.step < 0.30);   // arm's lengths in a sixtieth of a second: a hard throw is 0.2
            CHECK(run.jerk < 0.09);
            CHECK(run.left < 0.05);   // and it is over soon
            const CastRun twice = castPlay(kind, stop, stop + 0.2);
            CHECK(twice.step < 0.30);
            CHECK(twice.jerk < 0.09);
        }
    }
}

TEST_CASE("casting: a pose doesn't hang on the frame rate, and stands still while the game does") {
    for (const Kind kind : kCastKinds) {
        Motion fine, rough;
        for (int i = 0; i < 120; ++i) {
            const Input in = castCourse(kind, i / 60.0);
            fine.step(in, 1.0f / 60.0f);
            if (i % 6 == 5) {
                rough.step(in, 0.1f);
            }
        }
        for (const int side : {0, 1}) {
            CHECK(length(sub(fine.pose().arm[side].hand, rough.pose().arm[side].hand)) < 0.20);  // it hears of what happens up to 0.1 s later
        }
        const V3 hand = fine.pose().arm[1].hand;
        fine.step(castCourse(kind, 2.0), 0.0f);
        CHECK(length(sub(fine.pose().arm[1].hand, hand)) == 0.0);
    }
}

TEST_CASE("casting: the lightning's hand strains up and is torn down as it strikes, and only then") {
    const auto highest = [](double stop, double& pulled) {
        Motion m;
        double top = -9.0;
        pulled = 0.0;
        for (int i = 0; i < 180; ++i) {
            const double t = i / 60.0;
            Input in = castCourse(Kind::Storm, t);
            in.on = in.on && t < stop;
            const Pose& p = m.step(in, kCastFrame);
            top = std::max(top, p.arm[1].hand.z);
            pulled = std::max(pulled, static_cast<double>(p.bend));
            if (t < 0.4) {
                CHECK(p.arm[1].hand.z < 0.0);  // slowly: it starts low
            }
        }
        return top;
    };
    double pulled = 0.0;
    CHECK(highest(9.0, pulled) > 0.65);
    CHECK(pulled > 15.0);  // the back goes into it
    highest(1.5, pulled);  // knocked out of it before it struck: no pull
    CHECK(pulled < 13.0);
}

TEST_CASE("casting: the feet stay, the body goes back to exactly what the animation does") {
    const CastBody body;
    Rig rig;
    CHECK(rig.build(body.names, body.parent, body.rest));
    for (const Kind kind : kCastKinds) {
        Motion m;
        double moved = 0.0;
        double slid[2] = {0.0, 0.0};
        double high[2] = {0.0, 0.0};
        V3 was[2];
        for (int i = 0; i < 420; ++i) {
            const Pose& p = m.step(castCourse(kind, i / 60.0), kCastFrame);
            std::vector<Frame> bones = body.rest;
            rig.apply(p, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, bones);
            if (kind != Kind::Frost && kind != Kind::Chain && kind != Kind::Crush && kind != Kind::Halt && kind != Kind::Haul && kind != Kind::Scream && kind != Kind::Blizzard && kind != Kind::Shadow && kind != Kind::Tide) {
                for (const char* name : {"foot_l", "foot_r", "ball_l", "ball_r"}) {
                    const size_t b = static_cast<size_t>(body.find(name));
                    CHECK(length(sub(bones[b].at, body.rest[b].at)) < 0.005);
                }
            } else {
                // Put behind with the whole body, a foot steps out: over the ground, never along it, and never into it.
                for (const int side : {0, 1}) {
                    const size_t b = static_cast<size_t>(body.find(side == 0 ? "ball_l" : "ball_r"));
                    const V3 off = sub(bones[b].at, body.rest[b].at);
                    CHECK(off.z > -0.005);
                    high[side] = std::max(high[side], off.z);
                    if (std::max(off.z, was[side].z) < 0.01) {
                        slid[side] += std::hypot(off.x - was[side].x, off.y - was[side].y);
                    }
                    was[side] = off;
                }
            }
            const size_t head = static_cast<size_t>(body.find("head"));
            moved = std::max(moved, length(sub(bones[head].at, body.rest[head].at)));
            for (const int side : {0, 1}) {
                CHECK(std::abs(rig.armLength(bones, side) - rig.armLength(body.rest, side)) < 1.0e-6);  // no arm grows
            }
        }
        CHECK(slid[0] < 0.03);
        CHECK(slid[1] < 0.03);
        if (kind == Kind::Halt) {
            CHECK(std::min(high[0], high[1]) > 0.10);  // time stop: off the ground, and down again
        }
        CHECK((moved > 0.04 || kind == Kind::Cover));  // the whole body is in it (under blows only the arms: the reaction has the rest)
        CHECK(m.over());
        std::vector<Frame> bones = body.rest;
        rig.apply(m.pose(), {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, bones);
        CHECK(length(sub(bones[static_cast<size_t>(body.find("hand_r"))].at, body.rest[static_cast<size_t>(body.find("hand_r"))].at)) < 0.002);
    }
}

TEST_CASE("casting: cold is pushed out with the whole body, standing and running") {
    const CastBody body;
    Rig rig;
    CHECK(rig.build(body.names, body.parent, body.rest));
    const auto at = [&](const std::vector<Frame>& bones, const char* name) { return bones[static_cast<size_t>(body.find(name))].at; };
    for (const float speed : {0.0f, 4.2f}) {
        Motion m;
        double hips = 0.0, chest = 0.0, back = 0.0, step = 0.0, hand[2] = {0.0, 0.0};
        for (int i = 0; i < 300; ++i) {
            Input in = castCourse(Kind::Frost, i / 60.0);
            in.speed = speed;
            const Pose& p = m.step(in, kCastFrame);
            std::vector<Frame> bones = body.rest;
            rig.apply(p, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, bones);
            const auto ahead = [&](const char* name) { return sub(at(bones, name), at(body.rest, name)).x; };
            back = std::min(back, ahead("spine_03"));
            hips = std::max(hips, ahead("pelvis"));
            chest = std::max(chest, ahead("spine_03"));
            step = std::max(step, ahead("foot_l"));
            hand[0] = std::max(hand[0], sub(at(bones, "hand_l"), at(bones, "pelvis")).x);
            hand[1] = std::max(hand[1], sub(at(bones, "hand_r"), at(bones, "pelvis")).x);
            if (speed > 1.0f) {  // the legs run on as they were
                CHECK(length(sub(at(bones, "foot_l"), at(body.rest, "foot_l"))) < 0.005);
                CHECK(length(sub(at(bones, "foot_r"), at(body.rest, "foot_r"))) < 0.005);
            }
        }
        CHECK(back < -0.02);  // drawn back first
        CHECK(hips > (speed > 1.0f ? 0.05 : 0.20));
        CHECK(chest > hips + 0.08);
        CHECK(hand[0] > 0.45);
        CHECK(hand[1] > 0.45);
        CHECK((speed > 1.0f ? step < 0.005 : step > 0.25));
    }
}

TEST_CASE("casting: a body without arms casts without this") {
    Rig rig;
    CHECK(!rig.build({"root", "pelvis"}, {-1, 0}, {Frame{}, Frame{}}));
    std::vector<Frame> bones(2);
    rig.apply(Pose{}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, bones);
    CHECK(length(bones[1].at) == 0.0);
}
