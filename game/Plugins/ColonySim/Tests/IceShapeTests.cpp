#include "ColonySim/IceShape.h"

#include "doctest.h"

#include <cmath>

// Exceptions are off, so a failed step ends the test case.
#define ICE_REQUIRE(...)                                   \
    do {                                                     \
        const bool frostOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(frostOk, #__VA_ARGS__);                \
        if (!frostOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

using namespace colony;
using namespace colony::ice;

namespace {

FireBlock iceTestCrate() {
    FireBlock b;
    b.corners = 4;
    b.x[0] = 1.0f; b.y[0] = 1.0f;
    b.x[1] = 1.8f; b.y[1] = 1.0f;
    b.x[2] = 1.8f; b.y[2] = 1.7f;
    b.x[3] = 1.0f; b.y[3] = 1.7f;
    b.zMin = 0.0f;
    b.zMax = 0.9f;
    return b;
}

std::vector<Hit> iceTestHits() {
    std::vector<Hit> hits;
    for (int i = 0; i < 60; ++i) {
        hits.push_back(Hit{V3{1.0f, 1.05f + 0.01f * static_cast<float>(i), 0.1f + 0.012f * static_cast<float>(i * 7 % 60)}, V3{1.0f, 0.0f, 0.0f}, 0.8f, 0.01f * static_cast<float>(i)});
    }
    return hits;
}

// The volume a closed mesh holds, litres: right only when it is closed and faces out.
float iceTestLitres(const Mesh& m) {
    double sum = 0.0;
    for (size_t t = 0; t + 2 < m.triangles.size(); t += 3) {
        const V3& a = m.vertices[m.triangles[t]].at;
        const V3& b = m.vertices[m.triangles[t + 1]].at;
        const V3& c = m.vertices[m.triangles[t + 2]].at;
        sum += static_cast<double>(a.x * (b.y * c.z - b.z * c.y) + a.y * (b.z * c.x - b.x * c.z) + a.z * (b.x * c.y - b.y * c.x)) / 6.0;
    }
    return static_cast<float>(sum * 1000.0);
}

}  // namespace

TEST_CASE("ice: how far a place is from what stands there") {
    Place site;
    site.blocks.push_back(iceTestCrate());
    CHECK(distance(site, V3{0.5f, 1.3f, 0.4f}) == doctest::Approx(0.4f));  // the ground is nearer than the crate
    CHECK(distance(site, V3{0.8f, 1.3f, 0.6f}) == doctest::Approx(0.2f));
    CHECK(distance(site, V3{1.4f, 1.35f, 0.8f}) == doctest::Approx(-0.1f));
    CHECK(distance(site, V3{0.6f, 0.7f, 5.9f}) == doctest::Approx(std::sqrt(0.25f + 25.0f)));
    site.net = 3;
    site.step = 2.0f;
    site.ground = {0.0f, 1.0f, 2.0f, 0.0f, 1.0f, 2.0f, 0.0f, 1.0f, 2.0f};
    site.blocks.clear();
    CHECK(distance(site, V3{1.0f, 3.0f, 2.0f}) == doctest::Approx(1.5f));
}

TEST_CASE("ice: on a crate it lies outside it, and breaks into closed pieces") {
    Place site;
    site.blocks.push_back(iceTestCrate());
    const std::vector<Hit> hits = iceTestHits();
    const Mesh all = onSite(worldNumbers(3), site, hits);
    ICE_REQUIRE(all.triangles.size() > 300);
    int outside = 0;
    for (const Vertex& v : all.vertices) {
        outside += distance(site, v.at) > 0.0f ? 1 : 0;  // (the rest closes it inside the crate, where nobody sees it)
        CHECK(distance(site, v.at) < 0.45f);
        CHECK(std::isfinite(v.normal.x + v.normal.y + v.normal.z + v.white + v.deep + v.when));
    }
    CHECK(outside > 200);
    const Shape piece = pieceOf(worldNumbers(3), site, hits);
    const std::vector<Chunk> chunks = piece.shatter(V3{1.0f, 1.3f, 0.5f});
    ICE_REQUIRE(chunks.size() >= 4);
    for (const Chunk& c : chunks) {
        CHECK(iceTestLitres(c.mesh) > 0.0f);
        CHECK(c.litres > 0.0f);
    }
    // The same hits and seed: the same ice.
    CHECK(onSite(worldNumbers(3), site, hits).vertices.size() == all.vertices.size());
    CHECK(onSite(worldNumbers(3), site, {}).triangles.empty());
}

TEST_CASE("ice: round a body, spikes along the wind") {
    std::vector<Point> skin;
    for (int z = 0; z < 60; ++z) {
        for (int a = 0; a < 24; ++a) {
            const float t = 0.2618f * static_cast<float>(a);
            skin.push_back(Point{V3{0.16f * std::cos(t), 0.16f * std::sin(t), 0.03f * static_cast<float>(z)}, 0.03f});
        }
    }
    std::vector<Hit> hits;
    for (int i = 0; i < 40; ++i) {
        hits.push_back(Hit{V3{-0.17f, 0.08f - 0.004f * static_cast<float>(i), 0.04f * static_cast<float>(i)}, V3{1.0f, 0.0f, 0.0f}, 1.0f, 0.0f});
    }
    const Shape shape = Shape::onBody(Numbers{}, skin, hits, V3{1.0f, 0.0f, 0.0f});
    ICE_REQUIRE(!shape.empty());
    const Mesh mesh = shape.mesh();
    float ahead = 0.0f, behind = 0.0f;
    for (const Vertex& v : mesh.vertices) {
        ahead = std::max(ahead, v.at.x);
        behind = std::min(behind, v.at.x);
    }
    CHECK(ahead - 0.19f > -behind - 0.19f);  // drawn out the way the wind went
    CHECK(shape.shatter(V3{-0.2f, 0.0f, 1.2f}).size() >= 8);
}

TEST_CASE("ice: feet frozen to the ground, on two legs or eight, small or as big as an elephant") {
    for (const float size : {0.5f, 1.0f, 2.4f}) {
        for (const int legs : {2, 4, 8}) {
            std::vector<Point> skin;
            const float thick = 0.055f * size;
            for (int leg = 0; leg < legs; ++leg) {
                const float along = 6.2831853f * static_cast<float>(leg) / static_cast<float>(legs), out = (legs > 2 ? 0.45f : 0.12f) * size;
                for (int z = 0; z < 40; ++z) {
                    for (int a = 0; a < 16; ++a) {
                        const float t = 0.3927f * static_cast<float>(a);
                        skin.push_back(Point{V3{out * std::cos(along) + thick * std::cos(t), out * std::sin(along) + thick * std::sin(t), 1.0f + 0.02f * size * static_cast<float>(z)}, 0.02f * size});
                    }
                }
            }
            Numbers numbers;
            numbers.seed = 7;
            numbers.cell *= std::max(0.7f, size);
            const float high = 0.36f * size;
            const auto ground = [](float, float) { return 1.0f; };
            const Shape shape = onFeet(numbers, skin, V3{-4.0f, 0.0f, 1.0f}, high, size, ground);
            ICE_REQUIRE(!shape.empty());
            const Mesh mesh = shape.mesh();
            float top = 0.0f, wide = 0.0f, ahead = 0.0f, behind = 0.0f;
            for (const Vertex& v : mesh.vertices) {
                top = std::max(top, v.at.z - 1.0f);
                wide = std::max(wide, std::hypot(v.at.x, v.at.y));
                ahead = std::max(ahead, v.at.x);
                behind = std::max(behind, -v.at.x);
            }
            CAPTURE(size);
            CAPTURE(legs);
            CHECK(top > 0.5f * high);          // it climbs the legs,
            CHECK(top < 1.9f * high + 0.12f);  // and stays below the knees but for a spike
            CHECK(wide > (legs > 2 ? 0.5f : 0.2f) * size);
            CHECK(wide < 1.4f * size + 0.15f);
            CHECK(ahead > behind - 0.06f * size);  // away from where the cold came from
            CHECK(shape.shatter(V3{-0.3f * size, 0.0f, 1.0f + 0.2f * size}).size() >= 5);
            CHECK(onFeet(numbers, skin, V3{-4.0f, 0.0f, 1.0f}, high, size, ground).mesh().vertices.size() == mesh.vertices.size());
        }
    }
    CHECK(onFeet(Numbers{}, {}, V3{}, 0.3f, 1.0f, [](float, float) { return 0.0f; }).empty());
}

TEST_CASE("ice: crystals in a frost nova's front stand where they may, lean outwards and come as the ring does") {
    const auto free = [](float x, float y) { return !(x > 2.0f && std::fabs(y) < 2.0f); };  // somebody stands there, say
    const auto ground = [](float x, float) { return 0.1f * x; };
    const Mesh m = onRing(77u, 8.0f, 18.0f, free, ground);
    ICE_REQUIRE(!m.vertices.empty());
    CHECK(m.triangles.size() / 3 < 18000);
    int stray = 0, high = 0, early = 0, buried = 0;
    for (const Vertex& v : m.vertices) {
        const float d = std::hypot(v.root.x, v.root.y);
        stray += !free(v.root.x, v.root.y) && !free(v.root.x - 0.25f, v.root.y - 0.25f) && !free(v.root.x - 0.25f, v.root.y + 0.25f) ? 1 : 0;
        high += v.at.z - ground(v.at.x, 0.0f) > 1.15f || d > 8.0f ? 1 : 0;
        early += v.when < kRingClock * (d / 18.0f - 0.14f) ? 1 : 0;
        buried += v.root.z > ground(v.root.x, 0.0f) ? 1 : 0;
    }
    CHECK(stray == 0);
    CHECK(high == 0);
    CHECK(early == 0);
    CHECK(buried == 0);
    CHECK(onRing(78u, 8.0f, 18.0f, free, ground).vertices.size() != m.vertices.size());
}
