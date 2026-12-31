#include "ColonySim/Defs.h"
#include "ColonySim/Loose.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <doctest.h>
#include <string>
#include <utility>
#include <vector>

using colony::loose::Bone;
using colony::loose::How;
using colony::loose::Id;
using colony::loose::Kind;
using colony::loose::Limbs;
using colony::loose::LooseWorld;
using colony::loose::Lump;
using colony::loose::Part;
using colony::loose::Pose;
using colony::loose::Pusher;
using colony::loose::Quat;
using colony::loose::readLimbs;
using colony::loose::Ride;
using colony::loose::Rules;
using colony::loose::V3;

namespace {

const Rules& limbRules() {
    static const Rules rules = [] {
        colony::DefDatabase db;
        std::vector<std::string> errors;
        colony::DefDatabase::loadDirectory(COLONY_DATA_DIR, db, errors);
        return colony::loose::readRules(db);
    }();
    return rules;
}

V3 limbSum(const V3& a, const V3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 limbGap(const V3& a, const V3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float limbDots(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float limbLength(const V3& a) { return std::sqrt(limbDots(a, a)); }

// A round limb's skin between two points.
std::vector<V3> limbSkin(const V3& a, const V3& b, float thick, float thin) {
    std::vector<V3> skin;
    const V3 way = limbGap(b, a);
    const float l = limbLength(way);
    const V3 d{way.x / l, way.y / l, way.z / l};
    V3 u = std::fabs(d.z) < 0.9f ? V3{-d.y, d.x, 0.0f} : V3{1.0f, 0.0f, 0.0f};
    const float ul = limbLength(u);
    u = {u.x / ul, u.y / ul, u.z / ul};
    const V3 v{d.y * u.z - d.z * u.y, d.z * u.x - d.x * u.z, d.x * u.y - d.y * u.x};
    for (int i = 0; i <= 4; ++i) {
        const float k = static_cast<float>(i) / 4.0f, r = thick + (thin - thick) * k;
        for (int s = 0; s < 10; ++s) {
            const float t = 0.6283185f * static_cast<float>(s);
            const float c = r * std::cos(t), e = r * std::sin(t);
            skin.push_back({a.x + way.x * k + u.x * c + v.x * e, a.y + way.y * k + u.y * c + v.y * e, a.z + way.z * k + u.z * c + v.z * e});
        }
    }
    return skin;
}

// An arm torn off below the shoulder, its elbow a little bent, with the game's own bone names.
std::vector<Bone> limbArm() {
    std::vector<Bone> b;
    b.push_back({"upperarm_l", -1, {0.0f, 0.0f, 0.0f}, limbSkin({0.04f, 0.0f, 0.0f}, {0.29f, 0.0f, 0.0f}, 0.05f, 0.042f)});
    b.push_back({"upperarm_twist_01_l", 0, {0.1f, 0.0f, 0.0f}, {}});
    b.push_back({"lowerarm_l", 0, {0.29f, 0.0f, 0.0f}, limbSkin({0.29f, 0.0f, 0.0f}, {0.54f, 0.08f, 0.0f}, 0.042f, 0.028f)});
    b.push_back({"hand_l", 2, {0.54f, 0.08f, 0.0f}, limbSkin({0.54f, 0.08f, 0.0f}, {0.64f, 0.115f, 0.0f}, 0.036f, 0.04f)});
    int i = 0;
    for (const char* name : {"index", "middle", "ring", "pinky"}) {
        const float z = 0.03f - 0.02f * static_cast<float>(i++);
        const int at = static_cast<int>(b.size());
        b.push_back({std::string(name) + "_01_l", 3, {0.64f, 0.115f, z}, limbSkin({0.64f, 0.115f, z}, {0.69f, 0.133f, z}, 0.009f, 0.008f)});
        b.push_back({std::string(name) + "_02_l", at, {0.69f, 0.133f, z}, limbSkin({0.69f, 0.133f, z}, {0.73f, 0.147f, z}, 0.008f, 0.006f)});
    }
    return b;
}

// A beast on its four legs with names nobody planned for: only their pose tells how they bend.
std::vector<Bone> limbBeast() {
    std::vector<Bone> b;
    b.push_back({"Armature", -1, {0.0f, 0.0f, 0.0f}, {}});
    b.push_back({"Bone", 0, {-0.4f, 0.0f, 0.8f}, limbSkin({-0.4f, 0.0f, 0.8f}, {0.1f, 0.0f, 0.82f}, 0.18f, 0.2f)});
    b.push_back({"Bone.001", 1, {0.1f, 0.0f, 0.82f}, limbSkin({0.1f, 0.0f, 0.82f}, {0.5f, 0.0f, 0.85f}, 0.2f, 0.17f)});
    b.push_back({"Neck", 2, {0.5f, 0.0f, 0.88f}, limbSkin({0.5f, 0.0f, 0.88f}, {0.75f, 0.0f, 1.12f}, 0.11f, 0.08f)});
    b.push_back({"Head", 3, {0.75f, 0.0f, 1.12f}, limbSkin({0.75f, 0.0f, 1.12f}, {1.02f, 0.0f, 1.06f}, 0.09f, 0.05f)});
    b.push_back({"Tail", 1, {-0.45f, 0.0f, 0.9f}, limbSkin({-0.45f, 0.0f, 0.9f}, {-0.6f, 0.0f, 0.55f}, 0.03f, 0.02f)});
    int leg = 10;
    for (const float x : {-0.35f, 0.4f}) {
        for (const float y : {-0.12f, 0.12f}) {
            const std::string name = "Bone.0" + std::to_string(leg++);
            const int at = static_cast<int>(b.size());
            b.push_back({name, x < 0.0f ? 1 : 2, {x, y, 0.72f}, limbSkin({x, y, 0.72f}, {x + 0.1f, y, 0.4f}, 0.08f, 0.045f)});
            b.push_back({name + ".low", at, {x + 0.1f, y, 0.4f}, limbSkin({x + 0.1f, y, 0.4f}, {x - 0.04f, y, 0.03f}, 0.04f, 0.03f)});
        }
    }
    return b;
}

Id limbPut(LooseWorld& w, const Limbs& limbs, float kg, const V3& at, const Quat& turned = {}) {
    Lump t;
    t.kind = Kind::Flesh;
    t.kg = kg;
    t.at = at;
    t.turned = turned;
    return w.addJointed(limbs.parts, t);
}

// How far the worst joint has come apart, and the worst a part is past its limits (radians).
void limbState(const LooseWorld& w, Id id, const Limbs& limbs, float& apart, float& past) {
    apart = past = 0.0f;
    for (size_t i = 1; i < limbs.parts.size(); ++i) {
        const auto& j = limbs.parts[i].joint;
        Pose a, b;
        w.partPose(id, j.parent, a);
        w.partPose(id, static_cast<int>(i), b);
        apart = std::max(apart, limbLength(limbGap(limbSum(a.at, turn(a.turned, j.at)), limbSum(b.at, turn(b.turned, j.at)))));
        const V3 pinA = turn(a.turned, j.axis), pinB = turn(b.turned, j.axis);
        past = std::max(past, std::acos(std::clamp(limbDots(pinA, pinB), -1.0f, 1.0f)) - j.swing);
        const V3 side = std::fabs(j.axis.x) < 0.8f ? V3{1.0f, 0.0f, 0.0f} : V3{0.0f, 1.0f, 0.0f};
        const float d = limbDots(side, j.axis);
        const V3 flat{side.x - j.axis.x * d, side.y - j.axis.y * d, side.z - j.axis.z * d};
        const V3 u = turn(a.turned, flat), v = turn(b.turned, flat);
        const V3 c{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
        const float angle = std::atan2(limbDots(c, pinB), limbDots(u, v));
        if (j.swing < 0.2f) past = std::max({past, angle - j.high, j.low - angle});
    }
}

float limbRest(LooseWorld& w, Id id, float most = 16.0f) {
    float t = 0.0f;
    while (t < most && !w.still(id)) {
        w.step(1.0f / 60.0f);
        t += 1.0f / 60.0f;
    }
    return t;
}

Pusher limbWheel(float x, float speed, uint64_t key = 7, float radius = 0.36f) {
    Pusher p;
    p.at = {x, 0.0f, 0.0f};
    p.speed = {speed, 0.0f, 0.0f};
    p.half = radius;
    p.wide = 0.11f;
    p.high = radius * 2.0f;
    p.kg = 400.0f;
    p.force = 400.0f * 9.81f * 3.0f;
    p.wheel = true;
    p.key = key;
    return p;
}

}  // namespace

TEST_CASE("loose joints: an arm's joints are read from its own bones") {
    const Limbs limbs = readLimbs(limbArm(), limbRules());
    CHECK(limbs.parts.size() == 4);  // upper arm, forearm, hand, the four fingers together
    CHECK(limbs.partOf[1] == 0);     // a twist bone bends nothing
    CHECK(limbs.partOf[2] == 1);
    CHECK(limbs.partOf[3] == 2);
    CHECK(limbs.partOf[4] == 3);
    CHECK(limbs.partOf[11] == 3);
    const auto& elbow = limbs.parts[1].joint;
    CHECK(elbow.parent == 0);
    CHECK(std::fabs(elbow.axis.z) > 0.99f);  // across the bend it was drawn with
    CHECK(elbow.low == doctest::Approx(-0.31f).epsilon(0.1));  // straight, and no further
    CHECK(elbow.high > 2.0f);
    CHECK(limbs.parts[2].joint.swing > 0.8f);
}

TEST_CASE("loose joints: a beast nobody described still bends at its knees, its neck and its tail") {
    const Limbs limbs = readLimbs(limbBeast(), limbRules());
    CHECK(limbs.parts.size() >= 13);
    CHECK(limbs.partOf[0] == limbs.partOf[1]);  // the bare root is one with the trunk
    const auto& knee = limbs.parts[static_cast<size_t>(limbs.partOf[7])].joint;
    CHECK(std::fabs(knee.axis.y) > 0.98f);
    CHECK(knee.low < -0.4f);
    CHECK(knee.low > -1.2f);
    CHECK(knee.high > 0.3f);
}

TEST_CASE("loose joints: no more parts than asked for") {
    CHECK(readLimbs(limbBeast(), limbRules(), 6).parts.size() == 6);
    CHECK(readLimbs(limbArm(), limbRules(), 1).parts.size() == 1);
    CHECK(readLimbs({}, limbRules()).parts.empty());
}

TEST_CASE("loose joints: a thrown arm bends, holds together, keeps to its limits and lies still in the end") {
    const Limbs limbs = readLimbs(limbArm(), limbRules());
    for (int i = 0; i < 12; ++i) {
        LooseWorld w(limbRules());
        const float a = static_cast<float>(i) * 0.9f;
        const Id id = limbPut(w, limbs, 3.8f, {0.0f, 0.0f, 1.3f}, {std::sin(a) * 0.5f, std::cos(a) * 0.5f, 0.3f, 0.6f});
        CHECK(w.parts(id) == 4);
        CHECK(w.kg(id) == doctest::Approx(3.8f));
        w.fling(id, {3.0f * std::cos(a), 3.0f * std::sin(a), 1.5f}, {4.0f, 3.0f * std::sin(a), 2.0f});
        float worst = 0.0f, past = 0.0f, bends = 0.0f, t = 0.0f;
        while (t < 14.0f && !w.still(id)) {
            w.step(1.0f / 60.0f);
            t += 1.0f / 60.0f;
            float apart = 0.0f, over = 0.0f;
            limbState(w, id, limbs, apart, over);
            worst = std::max(worst, apart);
            past = std::max(past, over);
            Pose u, f;
            w.partPose(id, 0, u);
            w.partPose(id, 1, f);
            bends = std::max(bends, limbLength(limbGap(turn(u.turned, {1.0f, 0.0f, 0.0f}), turn(f.turned, {1.0f, 0.0f, 0.0f}))));
        }
        CAPTURE(i);
        CHECK(t < 8.0f);
        CHECK(worst < 0.03f);
        CHECK(past < 0.45f);
        CHECK(bends > 0.15f);  // no plastic
        float apart = 0.0f, over = 0.0f;
        limbState(w, id, limbs, apart, over);
        CHECK(apart < 0.006f);
        CHECK(over < 0.15f);
        // All of it on the ground, none in it.
        for (int p = 0; p < w.parts(id); ++p) {
            Pose at;
            w.partPose(id, p, at);
            float low = 1e9f;
            const auto& shape = *limbs.parts[static_cast<size_t>(p)].shape;
            for (const V3& c : shape.corners) low = std::min(low, limbSum(at.at, turn(at.turned, limbSum(c, shape.centre))).z);
            CHECK(low > -0.012f);
            CHECK(low < 0.06f);
        }
    }
}

TEST_CASE("loose joints: a knock on the hand runs up the arm, and none of it is lost") {
    const Limbs limbs = readLimbs(limbArm(), limbRules());
    LooseWorld w(limbRules());
    const Id id = limbPut(w, limbs, 4.0f, {0.0f, 0.0f, 3.0f});
    w.fling(id, {}, {});
    w.knock(id, {0.0f, 6.0f, 0.0f}, {0.6f, 0.1f, 3.0f});
    CHECK(w.speed(id).y == doctest::Approx(1.5f).epsilon(0.05));
    for (int i = 0; i < 12; ++i) w.step(1.0f / 60.0f);
    CHECK(w.speed(id).y == doctest::Approx(1.5f).epsilon(0.15));  // the joints only hand it on
    Pose u, h;
    w.partPose(id, 0, u);
    w.partPose(id, 2, h);
    CHECK(limbLength(limbGap(turn(u.turned, {1.0f, 0.0f, 0.0f}), turn(h.turned, {1.0f, 0.0f, 0.0f}))) > 0.3f);
}

TEST_CASE("loose joints: a dead beast let go of folds up and comes to rest") {
    const Limbs limbs = readLimbs(limbBeast(), limbRules());
    LooseWorld w(limbRules());
    const Id id = limbPut(w, limbs, 90.0f, {0.0f, 0.0f, 0.02f});
    w.fling(id, {0.3f, 0.6f, 0.0f}, {});
    const float t = limbRest(w, id);
    CHECK(t < 10.0f);
    float apart = 0.0f, past = 0.0f;
    limbState(w, id, limbs, apart, past);
    CHECK(apart < 0.012f);
    CHECK(past < 0.2f);
    CHECK(w.middle(id).z < 0.45f);  // it stood at 0.75
    // And it lies there.
    Pose was, now;
    w.partPose(id, 3, was);
    for (int i = 0; i < 60; ++i) w.step(1.0f / 60.0f);
    w.partPose(id, 3, now);
    CHECK(was.at.x == now.at.x);
    CHECK(w.has(id));
    w.remove(id);
    CHECK(!w.has(id));
    CHECK(w.counts().things == 0);
}

TEST_CASE("loose joints: a monster on many legs goes down limp, and does not tremble on for ever") {
    // A heavy trunk with a rigid cage on six short legs and two long arms: its limbs end up caught under it.
    std::vector<Bone> bones;
    bones.push_back({"Body", -1, {0.0f, 0.0f, 0.8f}, limbSkin({-0.7f, 0.0f, 0.8f}, {0.7f, 0.0f, 0.8f}, 0.3f, 0.3f)});
    bones.push_back({"helper", 0, {0.0f, 0.0f, 1.0f}, limbSkin({0.0f, -0.3f, 1.2f}, {0.0f, 0.3f, 1.2f}, 0.05f, 0.05f)});
    for (const float x : {-0.55f, 0.0f, 0.55f}) {
        for (const float y : {-1.0f, 1.0f}) {
            const int at = static_cast<int>(bones.size());
            bones.push_back({"upperarm", 0, {x, 0.25f * y, 0.75f}, limbSkin({x, 0.25f * y, 0.75f}, {x, 0.55f * y, 0.5f}, 0.09f, 0.06f)});
            bones.push_back({"elbow", at, {x, 0.55f * y, 0.5f}, limbSkin({x, 0.55f * y, 0.5f}, {x, 0.6f * y, 0.06f}, 0.06f, 0.05f)});
            bones.push_back({"hand", at + 1, {x, 0.6f * y, 0.06f}, limbSkin({x, 0.6f * y, 0.05f}, {x + 0.2f, 0.65f * y, 0.03f}, 0.04f, 0.03f)});
        }
    }
    const Limbs limbs = readLimbs(bones, limbRules(), 40);
    CHECK(limbs.partOf[1] == 0);  // the cage never bends
    CHECK(limbs.parts.size() >= 13);
    for (const float push : {0.0f, 0.6f, 4.0f}) {
        CAPTURE(push);
        LooseWorld w(limbRules());
        const Id id = limbPut(w, limbs, 230.0f, {0.0f, 0.0f, 0.0f});
        const float stood = w.middle(id).z;
        w.fling(id, {push, 0.0f, 0.0f}, {});
        CHECK(limbRest(w, id) < 7.0f);
        CHECK(w.middle(id).z < 0.62f * stood);
        for (int part = 0; part < w.parts(id); ++part) {
            Pose p;
            w.partPose(id, part, p);
            const V3 middle = limbSum(p.at, turn(p.turned, limbs.parts[static_cast<size_t>(part)].shape->centre));
            CHECK(middle.z > -0.01f);
        }
    }
}

TEST_CASE("loose joints: a body taken up as it lies keeps that pose, and its own limits") {
    const Limbs limbs = readLimbs(limbArm(), limbRules());
    // The elbow is bent 60 degrees more than the model stands.
    const auto& elbow = limbs.parts[1].joint;
    const Quat bent{elbow.axis.x * 0.5f, elbow.axis.y * 0.5f, elbow.axis.z * 0.5f, 0.8660254f};
    std::vector<Pose> posed(limbs.parts.size());
    for (size_t i = 0; i < posed.size(); ++i) {
        posed[i].at = {0.0f, 0.0f, 0.045f};
        if (i > 0) {
            posed[i].turned = bent;
            posed[i].at = limbSum(posed[0].at, limbGap(elbow.at, turn(bent, elbow.at)));
        }
    }
    LooseWorld w(limbRules());
    Lump t;
    t.kind = Kind::Flesh;
    t.kg = 4.0f;
    const Id id = w.addJointed(limbs.parts, t, &posed);
    float apart = 0.0f, past = 0.0f;
    limbState(w, id, limbs, apart, past);
    CHECK(apart < 0.001f);
    CHECK(past < 0.001f);
    CHECK(w.still(id));
    Pose now;
    w.partPose(id, 2, now);
    CHECK(limbLength(limbGap(now.at, posed[2].at)) < 0.001f);
    posed.pop_back();
    CHECK(w.addJointed(limbs.parts, t, &posed) == 0);
}

TEST_CASE("loose joints: far off it flies in one piece, in the pose it had, and lies on the ground") {
    const Limbs limbs = readLimbs(limbBeast(), limbRules());
    LooseWorld w(limbRules());
    w.setEye({500.0f, 0.0f, 0.0f});
    const Id id = limbPut(w, limbs, 90.0f, {0.0f, 0.0f, 0.02f});
    w.fling(id, {2.0f, 1.0f, 3.0f}, {1.0f, 0.0f, 0.0f});
    w.step(1.0f / 60.0f);
    CHECK(w.how(id) == How::Arc);
    CHECK(limbRest(w, id) < 5.0f);
    float apart = 0.0f, past = 0.0f;
    limbState(w, id, limbs, apart, past);
    CHECK(apart < 0.002f);
    CHECK(std::fabs(w.middle(id).x) > 0.8f);
    float low = 1e9f;
    for (int p = 0; p < w.parts(id); ++p) {
        Pose at;
        w.partPose(id, p, at);
        const auto& shape = *limbs.parts[static_cast<size_t>(p)].shape;
        for (const V3& c : shape.corners) low = std::min(low, limbSum(at.at, turn(at.turned, limbSum(c, shape.centre))).z);
    }
    CHECK(std::fabs(low) < 0.05f);
    // Shot in the middle of the next one it is limp again.
    w.setEye({});
    w.fling(id, {0.0f, 0.0f, 3.0f}, {});
    w.step(1.0f / 60.0f);
    CHECK(w.how(id) == How::Full);
}

TEST_CASE("loose wheels: a wheel rolls over an arm: up, over and down again") {
    const Limbs limbs = readLimbs(limbArm(), limbRules());
    LooseWorld w(limbRules());
    const Id id = limbPut(w, limbs, 3.8f, {-0.3f, 0.0f, 0.06f}, {0.0f, 0.0f, 0.7071f, 0.7071f});
    w.fling(id, {}, {});
    limbRest(w, id);
    Pusher wheel = limbWheel(-3.0f, 4.0f);
    float top = 0.0f, deepest = 0.0f;
    for (int i = 0; i < 120; ++i) {
        wheel.at.x += wheel.speed.x / 60.0f;
        w.step(1.0f / 60.0f, {wheel});
        const float lift = w.wheelLift(7);
        top = std::max(top, lift);
        // Nothing of it deeper in the wheel than flesh gives.
        for (int p = 0; p < w.parts(id); ++p) {
            Pose at;
            w.partPose(id, p, at);
            const auto& shape = *limbs.parts[static_cast<size_t>(p)].shape;
            for (const V3& c : shape.corners) {
                const V3 q = limbSum(at.at, turn(at.turned, limbSum(c, shape.centre)));
                if (std::fabs(q.y) > 0.1f) continue;
                deepest = std::max(deepest, 0.36f - std::hypot(q.x - wheel.at.x, q.z - 0.36f - lift));
            }
        }
    }
    CHECK(top > 0.03f);
    CHECK(top < 0.12f);
    CHECK(deepest < 0.05f);
    CHECK(w.wheelLift(7) < 0.001f);
    limbRest(w, id);
    CHECK(w.middle(id).z < 0.09f);
    CHECK(w.middle(id).z > 0.0f);
    float apart = 0.0f, past = 0.0f;
    limbState(w, id, limbs, apart, past);
    CHECK(apart < 0.012f);
}

TEST_CASE("loose wheels: a tall crate is shoved, not climbed") {
    std::vector<V3> p;
    for (int i = 0; i < 8; ++i) p.push_back({i & 1 ? 0.35f : -0.35f, i & 2 ? 0.35f : -0.35f, i & 4 ? 0.35f : -0.35f});
    Lump crate;
    crate.shape = std::make_shared<colony::loose::Shape>(colony::loose::makeShape(p.data(), p.size()));
    crate.kind = Kind::Wood;
    crate.kg = 30.0f;
    crate.at = {0.0f, 0.0f, 0.35f};
    LooseWorld w(limbRules());
    const Id id = w.add(crate);
    Pusher wheel = limbWheel(-2.0f, 3.0f);
    float top = 0.0f;
    for (int i = 0; i < 90; ++i) {
        wheel.at.x += wheel.speed.x / 60.0f;
        w.step(1.0f / 60.0f, {wheel});
        top = std::max(top, w.wheelLift(7));
    }
    CHECK(top < 0.02f);
    CHECK(w.middle(id).x > wheel.at.x + 0.3f);
}

TEST_CASE("loose wheels: parked on something it stays up on it") {
    const Limbs limbs = readLimbs(limbArm(), limbRules());
    LooseWorld w(limbRules());
    const Id id = limbPut(w, limbs, 3.8f, {0.0f, -0.15f, 0.06f}, {0.0f, 0.0f, 0.7071f, 0.7071f});
    w.fling(id, {}, {});
    limbRest(w, id);
    Pusher wheel = limbWheel(-1.0f, 2.0f);
    for (int i = 0; i < 30; ++i) {
        wheel.at.x += wheel.speed.x / 60.0f;
        w.step(1.0f / 60.0f, {wheel});
    }
    wheel.at.x = w.middle(id).x;
    wheel.speed = {};
    for (int i = 0; i < 240; ++i) w.step(1.0f / 60.0f, {wheel});
    CHECK(w.wheelLift(7) > 0.02f);
    CHECK(w.still(id));
    w.step(1.0f / 60.0f);
    CHECK(w.wheelLift(7) == 0.0f);  // it has driven off the map
}

TEST_CASE("loose wheels: a car rocks as its wheels climb, a light one more than a heavy one, and settles again") {
    const auto rock = [](float kg, float speed, float& nose) {
        Ride ride;
        ride.legs = {{1.3f, 0.7f}, {1.3f, -0.7f}, {-1.3f, 0.7f}, {-1.3f, -0.7f}};
        ride.kg = kg;
        float most = 0.0f;
        nose = 0.0f;
        for (int i = 0; i < 600; ++i) {
            const float gone = speed * static_cast<float>(i) / 120.0f - 1.0f;  // a bump a foot long under the left front wheel
            const float up = gone > 0.0f && gone < 0.3f ? 0.12f * std::sin(gone / 0.3f * 3.14159f) : 0.0f;
            stepRide(ride, {up, 0.0f, 0.0f, 0.0f}, 1.0f / 120.0f);
            most = std::max(most, std::fabs(ride.roll));
            nose = std::max(nose, ride.pitch);
        }
        CHECK(ride.still());
        return most;
    };
    float nose = 0.0f, other = 0.0f;
    const float light = rock(400.0f, 2.0f, nose);
    const float heavy = rock(6000.0f, 2.0f, other);
    CHECK(light > 0.01f);
    CHECK(light < 0.2f);
    CHECK(nose > 0.004f);
    CHECK(heavy < light * 0.85f);
    CHECK(rock(400.0f, 12.0f, other) < light);  // fast, its springs swallow it
}

TEST_CASE("loose joints: a heap of limbs stays cheap") {
    const Limbs arm = readLimbs(limbArm(), limbRules());
    const Limbs beast = readLimbs(limbBeast(), limbRules());
    LooseWorld w(limbRules());
    std::vector<Id> all;
    for (int i = 0; i < 60; ++i) {
        const float a = static_cast<float>(i) * 2.4f, r = 0.4f * std::sqrt(static_cast<float>(i));
        const Limbs& what = i % 6 == 0 ? beast : arm;
        all.push_back(limbPut(w, what, i % 6 == 0 ? 90.0f : 3.8f, {r * std::cos(a), r * std::sin(a), 0.5f}));
        w.fling(all.back(), {2.0f * std::cos(a), 2.0f * std::sin(a), 3.0f}, {2.0f, 1.0f, 0.0f});
    }
    double most = 0.0, sum = 0.0;
    int frames = 0;
    for (; frames < 900; ++frames) {
        const auto from = std::chrono::steady_clock::now();
        w.step(1.0f / 60.0f);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
        most = std::max(most, ms);
        sum += ms;
        if (w.counts().full + w.counts().plain + w.counts().arcs == 0) break;
    }
    MESSAGE("60 jointed pieces: worst " << most << " ms, mean " << sum / frames << " ms over " << frames << " frames");
    CHECK(frames < 900);
    CHECK(most < 60.0);  // (a slow test machine; about 2 ms on a desktop)
    const auto from = std::chrono::steady_clock::now();
    for (int i = 0; i < 100; ++i) w.step(1.0f / 60.0f);
    CHECK(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() < 60.0);
}
