// Drool that hangs, swings, snaps and drips (docs/design/drool.md).
#include "ColonySim/Drool.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace colony::drool;

namespace {

const Mouth::Ground kDroolFlat = [](const V&) { return 0.0f; };

// Two teeth over one another and a chin, a metre and a half up. `open`: how far the jaw is.
std::vector<V> droolTestAt(float open, float x = 0.0f) {
    return {{x, 0.0f, 1.5f}, {x, 0.0f, 1.5f - open}, {x + 0.05f, 0.1f, 1.4f - open}};
}
const std::vector<V> kDroolOut(3, V{1.0f, 0.0f, 0.0f});

std::vector<Place> droolTestPlaces() {
    Place tooth, under, chin;
    tooth.with = 1;
    under.wet = 0.0f;
    return {tooth, under, chin};
}

bool droolTestSound(const Mouth& m) {
    Mesh mesh;
    m.draw(mesh, 5);
    bool ok = mesh.points.size() == mesh.normals.size();
    for (const V& p : mesh.points) {
        ok = ok && std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) && p.z > -0.05f && p.z < 4.0f && std::fabs(p.x) < 60.0f;
    }
    for (const int i : mesh.triangles) {
        ok = ok && i >= 0 && i < static_cast<int>(mesh.points.size());
    }
    return ok;
}

}  // namespace

TEST_CASE("Drool: a mouth at rest lets threads down, they break and the drops land") {
    Mouth m;
    m.begin(droolTestPlaces(), 1.0f, 7);
    int most = 0, wet = 0;
    float longest = 0.0f;
    bool sound = true;
    for (int f = 0; f < 60 * 60; ++f) {
        m.step({}, 1.0f / 60.0f, droolTestAt(0.12f), kDroolOut, 0.5f, {}, kDroolFlat);
        const Mouth::Count c = m.count();
        most = std::max(most, c.hanging);
        longest = std::max(longest, c.longest);
        for (const Landing& l : m.landed()) {
            ++wet;
            CHECK(l.radius > 0.001f);
            CHECK(l.radius < 0.012f);
            CHECK(l.at.z == doctest::Approx(0.0f));
        }
        sound = sound && (f % 20 || droolTestSound(m));
    }
    CHECK(sound);
    CHECK(most >= 2);
    CHECK(wet >= 3);
    CHECK(m.count().broke >= wet);
    CHECK(longest > 0.08f);
    CHECK(longest <= 0.36f);
}

TEST_CASE("Drool: it runs faster when it hunts, and a dead mouth stops") {
    int fell[2] = {};
    for (int hunts = 0; hunts < 2; ++hunts) {
        Mouth m;
        m.begin(droolTestPlaces(), 1.0f, 11);
        for (int f = 0; f < 60 * 90; ++f) {
            m.step({}, 1.0f / 60.0f, droolTestAt(0.12f), kDroolOut, hunts ? 1.0f : 0.35f, {}, kDroolFlat);
        }
        fell[hunts] = m.count().fell;
        for (int f = 0; f < 60 * 40; ++f) {
            m.step({}, 1.0f / 60.0f, droolTestAt(0.12f), kDroolOut, 0.0f, {}, kDroolFlat);
        }
        const Mouth::Count dead = m.count();
        CHECK(dead.hanging + dead.falling + dead.between == 0);
    }
    CHECK(fell[1] > fell[0] * 3 / 2);
}

TEST_CASE("Drool: a thread between two teeth is drawn out as the jaw opens and snaps") {
    Mouth m;
    m.begin(droolTestPlaces(), 1.0f, 3);
    int between = 0;
    for (int f = 0; f < 60 * 20; ++f) {
        m.step({}, 1.0f / 60.0f, droolTestAt(0.03f), kDroolOut, 1.0f, {}, kDroolFlat);
        between = std::max(between, m.count().between);
    }
    CHECK(between <= 2);  // teeth kept together don't gather more and more
    CHECK(between >= 1);
    for (int f = 0; f < 60 * 20 && m.count().between == 0; ++f) {
        m.step({}, 1.0f / 60.0f, droolTestAt(0.03f), kDroolOut, 1.0f, {}, kDroolFlat);
    }
    const int broke = m.count().broke;
    float open = 0.03f;
    bool drawn = false;
    for (int f = 0; f < 60 * 3; ++f) {
        open = std::min(0.40f, open + 0.004f);
        m.step({}, 1.0f / 60.0f, droolTestAt(open), kDroolOut, 0.2f, {}, kDroolFlat);
        drawn = drawn || (open > 0.085f && m.count().between > 0);
    }
    CHECK(drawn);
    CHECK(m.count().between == 0);
    CHECK(m.count().broke > broke);
}

TEST_CASE("Drool: it swings behind a head that moves, never into the chin, and a jump leaves nothing behind") {
    Mouth m;
    m.begin(droolTestPlaces(), 1.0f, 5);
    for (int f = 0; f < 60 * 30 && m.count().longest < 0.09f; ++f) {
        m.step({}, 1.0f / 60.0f, droolTestAt(0.12f), kDroolOut, 1.0f, {}, kDroolFlat);
    }
    float x = 0.0f, behind = 0.0f;
    for (int f = 0; f < 60; ++f) {
        x += 5.0f / 60.0f;
        m.step({}, 1.0f / 60.0f, droolTestAt(0.12f, x), std::vector<V>(3, V{0.0f, 1.0f, 0.0f}), 1.0f, {}, kDroolFlat);
        Mesh mesh;
        m.draw(mesh, 5);
        for (const V& p : mesh.points) {
            behind = std::max(behind, x - p.x);
        }
    }
    CHECK(behind > 0.02f);
    CHECK(droolTestSound(m));
    m.step({}, 1.0f / 60.0f, droolTestAt(0.12f, x + 30.0f), kDroolOut, 1.0f, {}, kDroolFlat);
    CHECK(m.count().hanging + m.count().falling + m.count().between <= 1);
}

TEST_CASE("Drool: a jaw torn open throws drops, and the same seed gives the same drool") {
    Mouth a, b;
    a.begin(droolTestPlaces(), 1.5f, 9);
    b.begin(droolTestPlaces(), 1.5f, 9);
    for (int f = 0; f < 60 * 10; ++f) {
        const float open = 0.15f + 0.14f * std::sin(static_cast<float>(f) * 0.6f);
        for (Mouth* m : {&a, &b}) {
            m->step({}, 1.0f / 60.0f, droolTestAt(open), kDroolOut, 1.0f, {}, kDroolFlat);
        }
    }
    CHECK(a.count().thrown > 3);
    Mesh ma, mb;
    a.draw(ma, 4);
    b.draw(mb, 4);
    CHECK(ma.points.size() == mb.points.size());
    bool same = ma.points.size() == mb.points.size();
    for (size_t i = 0; same && i < ma.points.size(); ++i) {
        same = ma.points[i].x == mb.points[i].x && ma.points[i].z == mb.points[i].z;
    }
    CHECK(same);
}

TEST_CASE("Drool: what a dying mouth had falls, all of it, in a moment") {
    Mouth m;
    m.begin(droolTestPlaces(), 1.0f, 21);
    for (int f = 0; f < 60 * 15; ++f) {
        m.step({}, 1.0f / 60.0f, droolTestAt(0.05f), kDroolOut, 1.0f, {}, kDroolFlat);
    }
    CHECK(m.count().hanging + m.count().between > 0);
    m.letGo();
    CHECK(m.count().hanging + m.count().between == 0);
    CHECK(m.count().falling > 0);
    for (int f = 0; f < 60; ++f) {
        m.step({}, 1.0f / 60.0f, droolTestAt(0.05f), kDroolOut, 0.0f, {}, kDroolFlat);
    }
    CHECK(m.count().falling == 0);
    Mesh mesh;
    m.draw(mesh, 5);
    CHECK(mesh.points.empty());
}
