#include "ColonySim/Defs.h"
#include "ColonySim/Loose.h"

#include <algorithm>
#include <cmath>
#include <doctest.h>
#include <memory>
#include <string>
#include <vector>

// What hangs limp on a loose thing: a jaw, a tongue, ears (docs/design/loose-things.md, "What hangs").
using namespace colony::loose;

namespace {

const Rules& hangRules() {
    static const Rules rules = [] {
        colony::DefDatabase db;
        std::vector<std::string> errors;
        colony::DefDatabase::loadDirectory(COLONY_DATA_DIR, db, errors);
        return readRules(db);
    }();
    return rules;
}

float hangDot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Quat hangTurn(const V3& axis, float angle) {
    const float s = std::sin(angle * 0.5f);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(angle * 0.5f)};
}

// A head that looks along x: a ball drawn out with a muzzle.
std::shared_ptr<const Shape> hangHead() {
    std::vector<V3> p;
    for (int i = 0; i < 300; ++i) {
        const float z = 1.0f - (2.0f * static_cast<float>(i) + 1.0f) / 300.0f;
        const float r = std::sqrt(1.0f - z * z), a = 2.39996f * static_cast<float>(i);
        p.push_back({r * std::cos(a) * 0.09f, r * std::sin(a) * 0.075f, z * 0.11f});
    }
    for (int i = 0; i < 16; ++i) {
        const float a = 0.3927f * static_cast<float>(i);
        p.push_back({0.15f, 0.03f * std::cos(a), -0.05f + 0.025f * std::sin(a)});
    }
    return std::make_shared<Shape>(makeShape(p.data(), p.size()));
}

// Its slack shapes, as a model names them.
std::vector<ShapeMove> hangShapes() {
    return {{"Face_AK_jawOpen", {0.14f, 0.0f, -0.07f}, {-0.02f, 0.0f, -0.05f}, 0, {}},
            {"KinTongueHang", {0.165f, 0.0f, -0.05f}, {0.005f, 0.0f, -0.04f}, 0, {}},
            {"KinTongueSide", {0.165f, 0.0f, -0.05f}, {0.0f, 0.03f, 0.0f}, 0, {}},
            {"KinEarBackL", {0.0f, 0.06f, 0.16f}, {-0.06f, 0.0f, -0.02f}, 0, {}},
            {"KinSnout", {0.2f, 0.0f, 0.0f}, {0.03f, 0.0f, 0.0f}, 0, {}}};
}

struct HangSeen {
    float jaw = 0.0f, tongue = 0.0f, side = 0.0f, ear = 0.0f;
};
HangSeen hangSee(const LooseWorld& w, Id id, const Hangs& h) {
    HangSeen s;
    float* const to[] = {&s.jaw, &s.tongue, &s.side, &s.ear};
    for (size_t i = 0; i < 4; ++i) CHECK(w.hung(id, static_cast<size_t>(h.of[i][0]), static_cast<size_t>(h.of[i][1]), *to[i]));
    return s;
}

Id hangPut(LooseWorld& w, const Hangs& h, const V3& at, const Quat& turned, Kind kind = Kind::Flesh) {
    static const std::shared_ptr<const Shape> head = hangHead();
    Lump l;
    l.shape = head;
    l.kg = 4.0f;
    l.kind = kind;
    l.at = at;
    l.turned = turned;
    const Id id = w.add(l);
    w.hang(id, h.hangs);
    w.fling(id, {}, {});  // let go of
    return id;
}

}  // namespace

TEST_CASE("hangs: found by the names of a model's shapes, the tongue on its jaw") {
    const Rules& rules = hangRules();
    CHECK(rules.hangs.size() >= 4);
    if (!(rules.hangs.size() >= 4)) return;
    const Hangs h = readHangs(hangShapes(), rules);
    CHECK(h.of.size() == 5);
    if (!(h.of.size() == 5)) return;
    CHECK(h.of[4][0] == -1);  // a snout hangs nowhere
    const Hang& jaw = h.hangs[static_cast<size_t>(h.of[0][0])];
    const Hang& tongue = h.hangs[static_cast<size_t>(h.of[1][0])];
    CHECK(h.of[1][0] == h.of[2][0]);  // one tongue, two ways
    CHECK(h.of[1][1] != h.of[2][1]);
    CHECK(jaw.on == -1);
    CHECK(tongue.on == h.of[0][0]);
    CHECK(tongue.carried.z == doctest::Approx(-0.05f));
    CHECK(h.hangs[static_cast<size_t>(h.of[3][0])].ways.size() == 1);
    CHECK(hangWay("KinWolf_jawOpen", rules) == hangWay("Face_MR_jawOpen", rules));
    CHECK(hangWay("Face_AK_mouthClose", rules)[0] == -1);
}

TEST_CASE("hangs: a mouth hangs open however the head falls, on a slope too, and it all comes to rest") {
    const Hangs h = readHangs(hangShapes(), hangRules());
    for (const float slope : {0.0f, 0.35f}) {
        LooseWorld w(hangRules());
        Place place;
        place.ground = [slope](float x, float, float) { return x * slope; };
        w.setPlace(place);
        for (int n = 0; n < 24; ++n) {
            const float a = static_cast<float>(n);
            const V3 axis{std::sin(a * 1.7f), std::cos(a * 1.7f) * std::sin(a), std::cos(a * 1.7f) * std::cos(a)};
            const V3 at{static_cast<float>(n % 6) * 1.5f, static_cast<float>(n / 6) * 1.5f, 1.2f + static_cast<float>(n % 6) * 1.5f * slope};
            const Id id = hangPut(w, h, at, hangTurn(axis, a * 0.9f));
            w.fling(id, {0.6f, 0.2f, 1.0f}, {4.0f * axis.x, 5.0f, 3.0f});
            float t = 0.0f, most = 0.0f, least = 1.0f;
            while (t < 12.0f && (!w.still(id) || t < 1.0f)) {
                w.step(1.0f / 60.0f, {});
                t += 1.0f / 60.0f;
                const HangSeen s = hangSee(w, id, h);
                most = std::max(most, s.jaw);
                least = std::min(least, s.jaw);
                CHECK(s.tongue >= 0.0f);
                CHECK(s.tongue <= 1.0f);
            }
            CHECK(w.still(id));
            CHECK(least >= 0.55f - 1e-4f);  // never shut
            CHECK(most > least + 0.02f);    // it swung on the way
            // A moment after the head lies, what hangs on it lies too, and then nothing of it is worked out any more.
            for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f, {});
            const HangSeen a1 = hangSee(w, id, h);
            for (int i = 0; i < 30; ++i) w.step(1.0f / 60.0f, {});
            const HangSeen a2 = hangSee(w, id, h);
            CHECK(a1.jaw == a2.jaw);
            CHECK(a1.tongue == a2.tongue);
            bool named = false;
            w.moved([&](Id one) { named = named || one == id; });
            CHECK_FALSE(named);
            w.remove(id);
        }
    }
}

TEST_CASE("hangs: a tongue falls to the lower side") {
    const Hangs h = readHangs(hangShapes(), hangRules());
    const auto lies = [&](const Quat& turned) {
        LooseWorld w(hangRules());
        const Id id = hangPut(w, h, {0.0f, 0.0f, 0.3f}, turned);
        for (int i = 0; i < 900; ++i) w.step(1.0f / 60.0f, {});
        Pose p;
        CHECK(w.pose(id, p));
        return std::pair<HangSeen, Quat>(hangSee(w, id, h), p.turned);
    };
    for (const float roll : {1.4f, -1.4f}) {
        const auto [s, q] = lies(hangTurn({1.0f, 0.0f, 0.0f}, roll));
        const float side = turn(q, V3{0.0f, 1.0f, 0.0f}).z;  // which way up its left side came to lie
        CHECK(std::fabs(side) > 0.3f);
        if (!(std::fabs(side) > 0.3f)) return;
        CHECK(s.side * side < 0.0f);
    }
}

TEST_CASE("hangs: nothing hangs in a free fall, and a landing jerks it") {
    const Hangs h = readHangs(hangShapes(), hangRules());
    LooseWorld w(hangRules());
    const Id id = hangPut(w, h, {0.0f, 0.0f, 6.0f}, {});
    for (int i = 0; i < 55; ++i) w.step(1.0f / 60.0f, {});
    const HangSeen fall = hangSee(w, id, h);
    float widest = 0.0f;
    for (int i = 0; i < 60; ++i) {
        w.step(1.0f / 60.0f, {});
        widest = std::max(widest, hangSee(w, id, h).jaw);
    }
    CHECK(fall.jaw == doctest::Approx(0.68f).epsilon(0.12));  // where dead flesh leaves it
    CHECK(widest > fall.jaw + 0.1f);
}

TEST_CASE("hangs: what the ground is in the way of stays out of it") {
    const Hangs h = readHangs(hangShapes(), hangRules());
    for (int n = 0; n < 40; ++n) {
        LooseWorld w(hangRules());
        const float a = static_cast<float>(n) * 0.61f;
        const Id id = hangPut(w, h, {0.0f, 0.0f, 0.5f}, hangTurn({std::sin(a), std::cos(a) * 0.8f, std::cos(a) * 0.6f}, a * 1.3f));
        for (int i = 0; i < 700; ++i) w.step(1.0f / 60.0f, {});
        Pose p;
        CHECK(w.pose(id, p));
        const HangSeen s = hangSee(w, id, h);
        const std::vector<ShapeMove> shapes = hangShapes();
        const auto high = [&](V3 tip) { return turn(p.turned, tip).z + p.at.z; };
        const auto moved = [](V3 at, const V3& by, float on) { return V3{at.x + by.x * on, at.y + by.y * on, at.z + by.z * on}; };
        // (The jaw is never shut further than it hangs: the head's own shape is measured with it that far open.)
        const V3 shut = moved(shapes[0].tip, shapes[0].moves, 0.55f);
        CHECK(high(moved(shapes[0].tip, shapes[0].moves, s.jaw)) > std::min(high(shut), 0.0f) - 0.006f);
        CHECK(high(moved(shapes[3].tip, shapes[3].moves, s.ear)) > std::min({high(moved(shapes[3].tip, shapes[3].moves, 1.0f)), high(moved(shapes[3].tip, shapes[3].moves, -0.5f)), 0.0f}) - 0.006f);
    }
}

TEST_CASE("hangs: a jaw bone opens away from the skull, whichever way a model stands") {
    for (int n = 0; n < 20; ++n) {
        const Quat stands = hangTurn({0.6f, 0.0f, 0.8f}, static_cast<float>(n) * 0.4f);
        const V3 hinge = turn(stands, V3{0.0f, 0.0f, 0.0f});
        const V3 jaw = turn(stands, V3{0.1f, 0.0f, -0.04f});
        const V3 head = turn(stands, V3{0.03f, 0.0f, 0.06f});
        const V3 axis = openingAxis(hinge, jaw, head);
        CHECK(hangDot(axis, axis) == doctest::Approx(1.0f));
        const V3 open = turn(hangTurn(axis, 0.4f), jaw);
        const auto far = [&head](const V3& p) { return std::sqrt((p.x - head.x) * (p.x - head.x) + (p.y - head.y) * (p.y - head.y) + (p.z - head.z) * (p.z - head.z)); };
        CHECK(far(open) > far(jaw) + 0.01f);
    }
}
