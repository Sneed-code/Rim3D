#include "ColonySim/Loose.h"

#include "ColonySim/Defs.h"

#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony::loose;

namespace {

std::shared_ptr<const Shape> looseBox(float x, float y, float z) {
    std::vector<V3> p;
    for (int i = 0; i < 8; ++i) p.push_back({i & 1 ? x : -x, i & 2 ? y : -y, i & 4 ? z : -z});
    return std::make_shared<Shape>(makeShape(p.data(), p.size()));
}

// A head's shape: a ball drawn out, with a chin that sticks out in front.
std::shared_ptr<const Shape> looseHead() {
    std::vector<V3> p;
    for (int i = 0; i < 400; ++i) {
        const float z = 1.0f - (2.0f * static_cast<float>(i) + 1.0f) / 400.0f;
        const float r = std::sqrt(1.0f - z * z), a = 2.39996f * static_cast<float>(i);
        V3 v{r * std::cos(a) * 0.1f, r * std::sin(a) * 0.08f, z * 0.125f};
        if (v.z < -0.03f && v.x > 0.0f) v.x *= 1.15f;
        p.push_back(v);
    }
    return std::make_shared<Shape>(makeShape(p.data(), p.size()));
}

// Lowest and highest a corner stands over flat ground at 0.
void looseEnds(const LooseWorld& w, Id id, const Shape& s, float& low, float& high, int& down) {
    Pose p;
    CHECK(w.pose(id, p));
    low = 1e9f;
    high = -1e9f;
    for (const V3& c : s.corners) {
        const V3 model{c.x + s.centre.x, c.y + s.centre.y, c.z + s.centre.z};
        const V3 at = turn(p.turned, model);
        low = std::min(low, at.z + p.at.z);
        high = std::max(high, at.z + p.at.z);
    }
    down = 0;
    for (const V3& c : s.corners) {
        const V3 at = turn(p.turned, V3{c.x + s.centre.x, c.y + s.centre.y, c.z + s.centre.z});
        down += at.z + p.at.z < low + 0.004f ? 1 : 0;
    }
}

float looseRun(LooseWorld& w, Id id, float most = 12.0f, const std::vector<Pusher>& pushers = {}) {
    float t = 0.0f;
    while (t < most && !w.still(id)) {
        w.step(1.0f / 60.0f, pushers);
        t += 1.0f / 60.0f;
    }
    return t;
}

Lump looseThing(std::shared_ptr<const Shape> s, float kg, V3 at, Kind kind = Kind::Hard, Quat turned = {}) {
    Lump t;
    t.shape = std::move(s);
    t.kg = kg;
    t.at = at;
    t.kind = kind;
    t.turned = turned;
    return t;
}

// The game's own numbers.
const Rules& looseRules() {
    static const Rules rules = [] {
        colony::DefDatabase db;
        std::vector<std::string> errors;
        colony::DefDatabase::loadDirectory(COLONY_DATA_DIR, db, errors);
        return readRules(db);
    }();
    return rules;
}

}  // namespace

TEST_CASE("loose: a box's shape has its sides, volume and weight's middle") {
    const auto s = looseBox(0.5f, 0.3f, 0.2f);
    CHECK(s->corners.size() == 8);
    CHECK(s->faces.size() == 6);
    CHECK(s->volume == doctest::Approx(0.24f).epsilon(0.01));
    CHECK(std::fabs(s->centre.x) < 1e-4f);
    // (1/3)(b^2 + c^2) a kilogram, a little more for thin things' sake.
    CHECK(s->spread[0] == doctest::Approx((0.09f + 0.04f) / 3.0f).epsilon(0.15));
    CHECK(s->inner == doctest::Approx(0.2f).epsilon(0.01));
}

TEST_CASE("loose: a hammer is heavy at its head") {
    // Two closed boxes: a thin handle along x and a big head at its end.
    std::vector<V3> p;
    std::vector<uint32_t> t;
    const auto box = [&](V3 mid, V3 half) {
        const uint32_t at = static_cast<uint32_t>(p.size());
        for (int i = 0; i < 8; ++i) p.push_back({mid.x + (i & 1 ? half.x : -half.x), mid.y + (i & 2 ? half.y : -half.y), mid.z + (i & 4 ? half.z : -half.z)});
        for (const uint32_t c : {0u, 2u, 1u, 1u, 2u, 3u, 4u, 5u, 6u, 5u, 7u, 6u, 0u, 1u, 4u, 1u, 5u, 4u, 2u, 6u, 3u, 3u, 6u, 7u, 0u, 4u, 2u, 2u, 4u, 6u, 1u, 3u, 5u, 3u, 7u, 5u}) t.push_back(at + c);
    };
    box({0.0f, 0.0f, 0.0f}, {0.4f, 0.015f, 0.015f});
    box({0.42f, 0.0f, 0.0f}, {0.05f, 0.05f, 0.09f});
    const Shape s = makeShape(p.data(), p.size(), t.data(), t.size());
    CHECK(s.centre.x > 0.25f);
    const Shape hull = makeShape(p.data(), p.size());
    CHECK(s.centre.x > hull.centre.x + 0.05f);
}

TEST_CASE("loose: whatever way it is dropped it ends flat on the ground, not on an edge or in the air") {
    const std::vector<std::shared_ptr<const Shape>> shapes{looseBox(0.4f, 0.4f, 0.4f), looseBox(0.45f, 0.1f, 0.03f), looseHead(), looseBox(0.35f, 0.07f, 0.06f)};
    int seed = 0;
    for (const auto& s : shapes) {
        for (int i = 0; i < 12; ++i, ++seed) {
            LooseWorld w(looseRules());
            const float a = static_cast<float>(seed) * 0.7f;
            const Quat q{std::sin(a) * 0.6f, std::cos(a * 1.7f) * 0.5f, std::sin(a * 2.3f) * 0.4f, std::cos(a)};
            const Id id = w.add(looseThing(s, 5.0f, {0.0f, 0.0f, 1.2f}, i % 2 ? Kind::Flesh : Kind::Wood, q));
            w.fling(id, {std::cos(a) * 2.0f, std::sin(a) * 2.0f, 1.0f}, {3.0f * std::sin(a), 2.0f, -2.0f * std::cos(a)});
            const float t = looseRun(w, id);
            CAPTURE(seed);
            CHECK(t < 8.0f);
            float low = 0.0f, high = 0.0f;
            int down = 0;
            looseEnds(w, id, *s, low, high, down);
            CHECK(std::fabs(low) < 0.004f);
            CHECK(down >= 3);
            // And it stays there.
            Pose was, now;
            w.pose(id, was);
            for (int k = 0; k < 60; ++k) w.step(1.0f / 60.0f);
            w.pose(id, now);
            CHECK(was.at.x == now.at.x);
            CHECK(was.at.z == now.at.z);
        }
    }
}

TEST_CASE("loose: the resting side is the one its weight picks") {
    // A plank balanced on its thin edge goes over onto its broad side.
    const auto s = looseBox(0.4f, 0.1f, 0.02f);
    const Quat onEdge{std::sin(0.75f), 0.0f, 0.0f, std::cos(0.75f)};  // 86 degrees about x
    const Quat q = restTurn(*s, onEdge, {0.0f, 0.0f, 1.0f});
    // (86 degrees is within its thin side's own balance: it may stand; past the corner it must fall.)
    const Quat past{std::sin(0.6f), 0.0f, 0.0f, std::cos(0.6f)};
    CHECK(restHeight(*s, restTurn(*s, past, {0.0f, 0.0f, 1.0f}), {0.0f, 0.0f, 1.0f}) == doctest::Approx(0.02f).epsilon(0.05));
    CHECK(restHeight(*s, q, {0.0f, 0.0f, 1.0f}) < 0.101f);
    // A head never stays on its chin or its crown's point: its centre is no higher than its half length.
    const auto h = looseHead();
    for (int i = 0; i < 20; ++i) {
        const float a = static_cast<float>(i);
        const Quat any{std::sin(a), std::cos(a * 1.3f), std::sin(a * 0.7f), 0.3f};
        CHECK(restHeight(*h, restTurn(*h, Quat{any.x * 0.6f, any.y * 0.6f, any.z * 0.5f, 0.2f}, {0.0f, 0.0f, 1.0f}), {0.0f, 0.0f, 1.0f}) < 0.115f);
    }
}

TEST_CASE("loose: a knock moves a thing by its weight") {
    LooseWorld w(looseRules());
    const auto s = looseBox(0.15f, 0.15f, 0.15f);
    const Id light = w.add(looseThing(s, 2.0f, {0.0f, 0.0f, 0.15f}));
    const Id heavy = w.add(looseThing(s, 20.0f, {5.0f, 0.0f, 0.15f}));
    const Id huge = w.add(looseThing(s, 400.0f, {10.0f, 0.0f, 0.15f}));
    w.knock(light, {0.0f, 10.0f, 3.0f}, {0.0f, -0.15f, 0.1f});
    w.knock(heavy, {0.0f, 10.0f, 3.0f}, {5.0f, -0.15f, 0.1f});
    w.knock(huge, {0.0f, 10.0f, 3.0f}, {10.0f, -0.15f, 0.1f});
    CHECK(w.still(huge));
    looseRun(w, light);
    looseRun(w, heavy);
    CHECK(w.middle(light).y > 0.8f);
    CHECK(w.middle(heavy).y < 0.25f);
    CHECK(w.middle(heavy).y > 0.0f);
    CHECK(w.middle(huge).y == 0.0f);
}

TEST_CASE("loose: a gale takes what is light, by its weight, and a breeze takes nothing") {
    for (const float frame : {1.0f / 60.0f, 0.1f}) {
        LooseWorld w(looseRules());
        const auto s = looseBox(0.15f, 0.15f, 0.15f);
        const Id light = w.add(looseThing(s, 2.0f, {0.0f, 0.0f, 0.15f}));
        const Id huge = w.add(looseThing(s, 400.0f, {10.0f, 0.0f, 0.15f}));
        CHECK(w.gale([](const V3&) { return V3{3.0f, 0.0f, 0.0f}; }, frame) == 0);
        CHECK(w.still(light));
        CHECK(w.gale([](const V3&) { return V3{0.0f, 55.0f, 6.0f}; }, frame) == 1);
        CHECK(!w.still(light));
        CHECK(w.still(huge));
        looseRun(w, light);
        CHECK(w.middle(light).y > 0.02f);
    }
}

TEST_CASE("loose: a bullet takes the first thing on its line, and only a hit counts") {
    LooseWorld w(looseRules());
    const auto s = looseHead();
    const Id a = w.add(looseThing(s, 4.5f, {3.0f, 0.0f, 0.1f}, Kind::Flesh));
    const Id b = w.add(looseThing(s, 4.5f, {6.0f, 0.0f, 0.1f}, Kind::Flesh));
    CHECK(w.shot({0.0f, 0.0f, 0.4f}, {10.0f, 0.0f, 0.4f}, 7.0f) == 0);
    CHECK(w.shot({0.0f, 0.0f, 0.12f}, {10.0f, 0.0f, 0.12f}, 7.0f) == a);
    CHECK(w.still(b));
    looseRun(w, a);
    CHECK(w.middle(a).x > 3.1f);
}

TEST_CASE("loose: a walker kicks a head along but not an anvil; a vehicle takes both") {
    for (const bool car : {false, true}) {
        LooseWorld w(looseRules());
        const Id head = w.add(looseThing(looseHead(), 4.5f, {2.0f, 0.05f, 0.09f}, Kind::Flesh));
        const Id anvil = w.add(looseThing(looseBox(0.25f, 0.12f, 0.15f), 130.0f, {3.5f, 0.0f, 0.15f}, Kind::Metal));
        Pusher p;
        p.speed = {car ? 12.0f : 1.6f, 0.0f, 0.0f};
        if (car) {
            p.half = 2.0f;
            p.wide = 0.9f;
            p.high = 1.5f;
            p.kg = 1800.0f;
            p.force = 60000.0f;
        } else {
            p.half = p.wide = 0.14f;
        }
        for (int i = 0; i < 240; ++i) {
            p.at.x += p.speed.x / 60.0f;
            w.step(1.0f / 60.0f, {p});
        }
        CHECK(w.middle(head).x > (car ? 5.0f : 2.4f));
        if (car) {
            CHECK(w.middle(anvil).x > 4.0f);
        } else {
            CHECK(w.middle(anvil).x == doctest::Approx(3.5f).epsilon(0.001));
        }
    }
}

TEST_CASE("loose: what lies flat is scuffed along by a foot or a wheel, never carried off or pressed down") {
    for (const bool wheel : {false, true}) {
        LooseWorld world(looseRules());
        const Id id = world.add(looseThing(looseBox(0.06f, 0.5f, 0.025f), 3.9f, {0.0f, 0.0f, 0.025f}, Kind::Metal));
        Pusher p;
        p.speed = {wheel ? 9.0f : 1.4f, 0.0f, 0.0f};
        p.half = wheel ? 0.3f : 0.14f;
        p.wide = 0.13f;
        p.high = wheel ? 0.6f : 0.5f;
        p.kg = wheel ? 1700.0f : 12.0f;
        p.force = wheel ? 16000.0f : 260.0f;
        for (int i = 0; i < 150; ++i) {
            p.at = {-1.0f + p.speed.x * static_cast<float>(i) / 60.0f, 0.2f, 0.0f};
            world.step(1.0f / 60.0f, {p});
        }
        Pose pose;
        CHECK(world.pose(id, pose));
        CHECK(pose.at.x > (wheel ? 0.4f : 0.03f));
        CHECK(pose.at.x < (wheel ? 6.0f : 1.6f));
        CHECK(std::fabs(pose.at.z - 0.025f) < 0.01f);
        CHECK(world.still(id));
    }
}

TEST_CASE("loose: a bumper higher than a crate's middle still takes the crate with it") {
    LooseWorld w(looseRules());
    const Id crate = w.add(looseThing(looseBox(0.45f, 0.25f, 0.22f), 24.0f, {3.5f, 0.0f, 0.22f}, Kind::Wood));
    Pusher p;
    p.speed = {9.0f, 0.0f, 0.0f};
    p.half = 2.3f;
    p.wide = 0.9f;
    p.high = 1.3f;
    p.kg = 1700.0f;
    p.force = 16000.0f;
    for (int i = 0; i < 60; ++i) {
        p.at = {-1.0f + p.speed.x * static_cast<float>(i) / 60.0f, 0.1f, 0.25f};
        w.step(1.0f / 60.0f, {p});
    }
    Pose pose;
    CHECK(w.pose(crate, pose));
    CHECK(pose.at.x > p.at.x + p.half);
}

TEST_CASE("loose: a bent arm weighs less than its hull filled up, a head about as much") {
    std::vector<V3> p;
    for (int i = 0; i <= 20; ++i) {
        const float along = static_cast<float>(i) / 20.0f, bend = along < 0.5f ? 0.0f : (along - 0.5f) * 0.9f;
        for (int k = 0; k < 8; ++k) {
            const float a = 0.785f * static_cast<float>(k);
            p.push_back({along * 0.55f, bend * 0.55f + 0.045f * std::cos(a), 0.045f * std::sin(a)});
        }
    }
    const Shape arm = makeShape(p.data(), p.size());
    CHECK(arm.solid < arm.volume * 0.85f);
    CHECK(arm.solid > 0.0025f);
    CHECK(arm.solid < 0.0050f);
    const auto head = looseHead();
    CHECK(head->solid > head->volume * 0.85f);
    CHECK(scaled(arm, {2.0f, 2.0f, 2.0f}).solid == doctest::Approx(arm.solid * 8.0f).epsilon(0.01));
}

TEST_CASE("loose: it stops at a wall, and lies on a table or leans, never inside") {
    LooseWorld w(looseRules());
    Place place;
    place.blocks = [](float x0, float, float x1, float, float, std::vector<Block>& out) {
        if (x1 > 3.0f && x0 < 3.3f) out.push_back({{{3.0f, -5.0f}, {3.3f, -5.0f}, {3.3f, 5.0f}, {3.0f, 5.0f}}, 0.0f, 3.0f});
    };
    w.setPlace(place);
    std::vector<Id> all;
    const std::vector<std::shared_ptr<const Shape>> shapes{looseBox(0.35f, 0.05f, 0.04f), looseHead(), looseBox(0.2f, 0.2f, 0.2f)};
    for (int i = 0; i < 9; ++i) {
        const Id id = w.add(looseThing(shapes[static_cast<size_t>(i % 3)], 4.0f, {0.5f, static_cast<float>(i) - 4.0f, 0.8f}, Kind::Wood));
        w.fling(id, {7.0f + static_cast<float>(i % 4) * 2.0f, 0.0f, 1.5f}, {4.0f, 5.0f, 1.0f});
        all.push_back(id);
    }
    for (int i = 0; i < 900; ++i) w.step(1.0f / 60.0f);
    for (size_t i = 0; i < all.size(); ++i) {
        CHECK(w.still(all[i]));
        const Shape& s = *shapes[i % 3];
        Pose p;
        w.pose(all[i], p);
        float far = -1e9f;
        for (const V3& c : s.corners) far = std::max(far, p.at.x + turn(p.turned, {c.x + s.centre.x, c.y + s.centre.y, c.z + s.centre.z}).x);
        CHECK(far < 3.01f);
    }
}

TEST_CASE("loose: a pile holds itself up and falls when its foot is kicked away") {
    LooseWorld w(looseRules());
    const auto s = looseBox(0.2f, 0.2f, 0.2f);
    std::vector<Id> pile;
    for (int i = 0; i < 3; ++i) pile.push_back(w.add(looseThing(s, 8.0f, {0.02f * static_cast<float>(i), 0.0f, 0.2f + 0.4f * static_cast<float>(i)}, Kind::Wood)));
    w.stir({0.0f, 0.0f, 0.6f}, 2.0f);
    for (int i = 0; i < 300; ++i) w.step(1.0f / 60.0f);
    CHECK(w.middle(pile[2]).z == doctest::Approx(1.0f).epsilon(0.03));
    CHECK(w.still(pile[2]));
    w.knock(pile[0], {60.0f, 0.0f, 0.0f}, {-0.2f, 0.0f, 0.2f});
    for (int i = 0; i < 600; ++i) w.step(1.0f / 60.0f);
    CHECK(w.middle(pile[2]).z < 0.75f);
    for (const Id id : pile) CHECK(w.still(id));
}

TEST_CASE("loose: a body that falls to lumps comes down as a heap and lies: nothing shivers against its neighbours") {
    LooseWorld w(looseRules());
    std::vector<Id> ids;
    std::vector<V3> was, before;
    // They start inside one another, as lumps cut out of one body do.
    for (int i = 0; i < 48; ++i) {
        colony::loose::Lump t;
        const float size = 0.34f + 0.05f * static_cast<float>(i % 5);
        t.shape = looseBox(size, size * 0.8f, size * 0.7f);
        t.kind = Kind::Stone;
        t.kg = 900.0f * size * size * size;
        t.at = {0.3f * static_cast<float>(i % 4), 0.3f * static_cast<float>(i / 4 % 3), 0.3f + 0.4f * static_cast<float>(i / 12)};
        ids.push_back(w.add(t));
        w.fling(ids.back(), {0.1f * static_cast<float>(i % 3 - 1), 0.0f, 0.0f}, {0.3f, 0.2f * static_cast<float>(i % 2), 0.0f});
        was.push_back(w.middle(ids.back()));
        before.push_back({});
    }
    int turnedRound = 0;
    for (int f = 0; f < 300; ++f) {
        w.step(1.0f / 60.0f);
        for (size_t i = 0; i < ids.size(); ++i) {
            const V3 at = w.middle(ids[i]);
            const V3 now{(at.x - was[i].x) * 60.0f, (at.y - was[i].y) * 60.0f, (at.z - was[i].z) * 60.0f};
            const V3& then = before[i];
            const bool both = std::min(now.x * now.x + now.y * now.y + now.z * now.z, then.x * then.x + then.y * then.y + then.z * then.z) > 0.0009f;
            turnedRound += both && now.x * then.x + now.y * then.y + now.z * then.z < 0.0f ? 1 : 0;
            was[i] = at;
            before[i] = now;
        }
    }
    int still = 0;
    for (const Id id : ids) still += w.still(id) ? 1 : 0;
    CHECK(still == 48);
    CHECK(turnedRound < 48 * 5);
}

TEST_CASE("loose: a thing the sim owns never leaves its place") {
    LooseWorld w(looseRules());
    const auto s = looseBox(0.45f, 0.08f, 0.03f);
    for (int i = 0; i < 30; ++i) {
        Lump t = looseThing(s, 3.5f, {static_cast<float>(i) * 3.0f + 0.5f, 0.5f, 0.03f}, Kind::Metal);
        t.leashed = true;
        t.homeX = t.at.x;
        t.homeY = 0.5f;
        const Id id = w.add(t);
        const float a = static_cast<float>(i);
        if (i % 3 == 0) w.blast({t.at.x - 0.4f, 0.2f, 0.1f}, 3.0f);
        if (i % 3 == 1) w.knock(id, {30.0f * std::cos(a), 30.0f * std::sin(a), 10.0f}, t.at);
        if (i % 3 == 2) w.setEye({1000.0f, 0.0f, 0.0f});  // far away: the worked-out arc
        w.knock(id, {9.0f, 3.0f, 4.0f}, t.at);
        for (int k = 0; k < 400; ++k) {
            w.step(1.0f / 60.0f);
            const V3 m = w.middle(id);
            CHECK(std::hypot(m.x - t.homeX, m.y - t.homeY) < w.rules().leash + 0.08f);
        }
        CHECK(w.still(id));
        w.setEye({});
    }
}

TEST_CASE("loose: flesh gives and wobbles for a moment, wood does not") {
    for (const bool soft : {true, false}) {
        LooseWorld w(looseRules());
        const auto s = looseHead();
        const Id id = w.add(looseThing(s, 4.5f, {0.0f, 0.0f, 1.2f}, soft ? Kind::Flesh : Kind::Wood));
        w.fling(id, {}, {});
        float most = 0.0f;
        for (int i = 0; i < 600; ++i) {
            w.step(1.0f / 60.0f);
            Pose p;
            w.pose(id, p);
            most = std::max({most, std::fabs(p.swell.x), std::fabs(p.swell.y), std::fabs(p.swell.z)});
        }
        CHECK(w.still(id));
        Pose p;
        w.pose(id, p);
        CHECK(p.swell.z == 0.0f);
        CHECK(p.flop.x == 0.0f);
        if (soft) {
            CHECK(most > 0.02f);
            CHECK(most < 0.15f);
        } else {
            CHECK(most == 0.0f);
        }
    }
}

TEST_CASE("loose: a slope tips it to the slope; nothing hangs over it") {
    LooseWorld w(looseRules());
    Place place;
    place.ground = [](float x, float, float) { return 0.2f * x; };
    w.setPlace(place);
    const auto s = looseBox(0.3f, 0.2f, 0.1f);
    const Id id = w.add(looseThing(s, 6.0f, {0.0f, 0.0f, 0.6f}, Kind::Wood));
    w.fling(id, {0.5f, 0.0f, 0.0f}, {1.0f, 2.0f, 0.0f});
    looseRun(w, id);
    CHECK(w.still(id));
    Pose p;
    w.pose(id, p);
    int down = 0;
    for (const V3& c : s->corners) {
        const V3 at = turn(p.turned, c);
        const float gap = at.z + p.at.z - 0.2f * (at.x + p.at.x);
        CHECK(gap > -0.006f);
        down += gap < 0.006f ? 1 : 0;
    }
    CHECK(down >= 4);
}

TEST_CASE("loose: a great many at once: a few in full, the rest plainer, all of them down in the end") {
    LooseWorld w(looseRules());
    const auto s = looseHead();
    std::vector<Id> all;
    for (int i = 0; i < 400; ++i) {
        const float a = static_cast<float>(i) * 0.37f;
        all.push_back(w.add(looseThing(s, 4.0f, {std::cos(a) * 0.02f * static_cast<float>(i), std::sin(a) * 0.02f * static_cast<float>(i), 0.1f}, Kind::Flesh)));
    }
    w.blast({0.0f, 0.0f, 0.2f}, 5.0f, 2.0f);
    const Counts before = w.counts();
    CHECK(before.full + before.plain > 200);
    const auto start = std::chrono::steady_clock::now();
    double slowest = 0.0;
    for (int i = 0; i < 60 * 12; ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        w.step(1.0f / 60.0f);
        slowest = std::max(slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        const Counts c = w.counts();
        CHECK(c.full <= w.rules().fullAwake + 40);  // (the ones struck in this step join in; the next one ranks them)
    }
    const double all12 = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    MESSAGE("400 heads blasted: ", all12 / 720.0, " ms a frame, slowest ", slowest);
    for (const Id id : all) {
        CHECK(w.still(id));
        if (!w.still(id)) MESSAGE(static_cast<int>(w.how(id)), " ", w.middle(id).x, " ", w.middle(id).y, " ", w.middle(id).z, " ", w.speed(id).x, " ", w.speed(id).z);
    }
}

TEST_CASE("loose: the same knocks give the same rest") {
    const auto run = [] {
        LooseWorld w(looseRules());
        const Id id = w.add(looseThing(looseHead(), 4.5f, {0.0f, 0.0f, 1.5f}, Kind::Flesh));
        w.fling(id, {2.0f, 1.0f, 2.0f}, {5.0f, -3.0f, 2.0f});
        looseRun(w, id);
        Pose p;
        w.pose(id, p);
        return p;
    };
    const Pose a = run(), b = run();
    CHECK(a.at.x == b.at.x);
    CHECK(a.turned.w == b.turned.w);
}

TEST_CASE("loose: ids of things that are gone are no longer anything") {
    LooseWorld w(looseRules());
    const Id a = w.add(looseThing(looseBox(0.1f, 0.1f, 0.1f), 1.0f, {}));
    const Id b = w.add(looseThing(looseBox(0.1f, 0.1f, 0.1f), 1.0f, {1.0f, 0.0f, 0.0f}));
    w.remove(a);
    CHECK_FALSE(w.has(a));
    CHECK(w.has(b));
    const Id c = w.add(looseThing(looseBox(0.1f, 0.1f, 0.1f), 1.0f, {}));
    CHECK(c != a);
    CHECK_FALSE(w.has(a));
    CHECK(w.middle(b).x == doctest::Approx(1.0f));
}

TEST_CASE("loose: the rules file is read") {
    const Rules& r = looseRules();
    CHECK(r.stuff[static_cast<size_t>(Kind::Flesh)].squash > 0.0f);
    CHECK(r.stuff[static_cast<size_t>(Kind::Metal)].squash == 0.0f);
    CHECK(r.stuff[static_cast<size_t>(Kind::Stone)].density > 2000.0f);
    CHECK(kindFromName("cloth") == Kind::Cloth);
}

TEST_CASE("loose: a thing drawn bigger or squeezed is the same as one measured that way") {
    // An uneven block: heavier at one end, off its own origin.
    std::vector<V3> small;
    std::vector<V3> big;
    const V3 by{2.0f, 1.0f, 0.5f};
    for (int i = 0; i < 8; ++i) {
        const float x = (i & 1) != 0 ? 0.5f : -0.1f;
        const float wide = x > 0.0f ? 0.1f : 0.25f;
        const V3 p{x, (i & 2) != 0 ? wide : -wide, (i & 4) != 0 ? 0.3f : 0.05f};
        small.push_back(p);
        big.push_back({p.x * by.x, p.y * by.y, p.z * by.z});
    }
    const Shape a = scaled(makeShape(small.data(), small.size()), by);
    const Shape b = makeShape(big.data(), big.size());
    CHECK(a.volume == doctest::Approx(b.volume).epsilon(0.01));
    CHECK(std::fabs(a.centre.x - b.centre.x) + std::fabs(a.centre.y - b.centre.y) + std::fabs(a.centre.z - b.centre.z) < 0.005f);
    for (size_t i = 0; i < 6; ++i) CHECK(std::fabs(a.spread[i] - b.spread[i]) < 0.02f * b.spread[0]);
    CHECK(a.reach == doctest::Approx(b.reach).epsilon(0.02));
    CHECK(a.inner == doctest::Approx(b.inner).epsilon(0.05));
}

TEST_CASE("loose: what things are made of follows from what they are, with no list to keep") {
    colony::DefDatabase db;
    std::vector<std::string> errors;
    colony::DefDatabase::loadDirectory(COLONY_DATA_DIR, db, errors);
    const auto kind = [&db](const char* name) {
        const colony::Def* def = db.find("Things", name);
        CHECK(def != nullptr);
        return def != nullptr ? colony::loose::kindOf(*def) : Kind::Hard;
    };
    CHECK(kind("Steel") == Kind::Metal);
    CHECK(kind("WoodLog") == Kind::Wood);
    CHECK(kind("ChunkGranite") == Kind::Stone);
    CHECK(kind("BlocksGranite") == Kind::Stone);
    CHECK(kind("Leather_Plain") == Kind::Cloth);
    CHECK(kind("Meat_Human") == Kind::Flesh);
    CHECK(kind("Gun_AssaultRifle") == Kind::Metal);
}

TEST_CASE("loose: what lies on a floor falls when the floor goes, and only that; a lifted thing drops back to its place") {
    LooseWorld w(looseRules());
    float floor = 3.0f;
    colony::loose::Place place;
    place.ground = [&floor](float x, float, float z) { return x > 5.0f && z > 2.0f ? floor : 0.0f; };
    w.setPlace(place);
    colony::loose::Lump t;
    t.shape = looseBox(0.3f, 0.2f, 0.1f);
    t.kind = Kind::Wood;
    t.kg = 4.0f;
    t.at = {6.0f, 0.0f, 3.1f};
    const auto up = w.add(t);
    t.at = {1.0f, 0.0f, 0.1f};
    t.leashed = true;
    t.homeX = 1.0f;
    const auto low = w.add(t);
    CHECK(w.recheck() == 0);
    floor = 0.0f;
    CHECK(w.recheck() == 1);
    w.lift(low, {0.1f, 0.0f, 1.0f});
    CHECK(w.middle(low).z > 1.0f);
    w.fling(low, {}, {2.0f, 1.0f, 0.0f});
    for (int i = 0; i < 400; ++i) w.step(1.0f / 60.0f);
    CHECK(w.still(up));
    CHECK(w.middle(up).z < 0.2f);
    CHECK(w.still(low));
    CHECK(w.middle(low).z < 0.2f);
    CHECK(std::fabs(w.middle(low).x - 1.0f) < w.rules().leash + 0.01f);
}
