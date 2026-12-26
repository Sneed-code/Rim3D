// How a shield belt lies on a body (ColonySim/BeltWear.h): on a made-up trunk with two thighs. tools/shieldbelt/fit.py runs
// the same code on real bodies.
#include "doctest.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "ColonySim/BeltWear.h"

using namespace colony::beltfit;

namespace {

// A trunk (an ellipse, 34 x 24 cm, with a hollow back) on bone 0 up to the belt and bone 1 above, and thighs on 2 and 3.
std::vector<BodyPoint> beltWearBody() {
    std::vector<BodyPoint> p;
    for (int i = 0; i <= 60; ++i) {
        const double z = -0.15 + 0.005 * i;
        for (int j = 0; j < 90; ++j) {
            const double a = j * 6.283185307 / 90;
            const double hollow = std::cos(a) < -0.8 && std::abs(std::sin(a)) < 0.3 ? 0.02 : 0.0;
            BodyPoint q;
            q.at = P3{0.12 * std::cos(a) + hollow, 0.17 * std::sin(a), z};
            const float up = static_cast<float>(std::clamp(0.5 + z / 0.2, 0.0, 1.0));
            q.bone = {0, 1, -1, -1};
            q.share = {1.0f - up, up, 0.0f, 0.0f};
            p.push_back(q);
        }
    }
    for (int leg = 0; leg < 2; ++leg) {
        for (int i = 0; i <= 40; ++i) {
            for (int j = 0; j < 40; ++j) {
                const double a = j * 6.283185307 / 40;
                BodyPoint q;
                q.at = P3{0.09 * std::cos(a), (leg == 0 ? 0.09 : -0.09) + 0.08 * std::sin(a), -0.16 - 0.005 * i};
                q.bone = {2 + leg, -1, -1, -1};
                q.share = {1.0f, 0.0f, 0.0f, 0.0f};
                q.thigh = 1.0f;
                p.push_back(q);
            }
        }
    }
    return p;
}

// Turned by `a` about the left axis through (0, 0, z): forward for a > 0.
Move3 beltWearBend(double a, double z) {
    Move3 t;
    const double c = std::cos(a);
    const double s = std::sin(a);
    const double m[12] = {c, 0, s, -s * z, 0, 1, 0, 0, -s, 0, c, z - c * z};
    std::copy(m, m + 12, t.m);
    return t;
}

std::vector<Move3> beltWearMoves(const Worn& worn, const std::vector<Move3>& bones) {
    std::vector<Move3> out;
    for (const int b : worn.bones) {
        out.push_back(bones[static_cast<size_t>(b)]);
    }
    return out;
}

// How far (metres) the deepest point of the body lies inside a unit.
double beltWearDeepest(const std::vector<BodyPoint>& body, const std::vector<Move3>& bones, const Worn& worn, const Posed& at) {
    double deep = 0.0;
    for (const BodyPoint& p : body) {
        P3 now;
        for (size_t j = 0; j < 4; ++j) {
            if (p.bone[j] >= 0) {
                now = plus(now, moved(bones[static_cast<size_t>(p.bone[j])], p.at), static_cast<double>(p.share[j]));
            }
        }
        for (size_t u = 0; u < at.units.size(); ++u) {
            const P3 d = plus(now, at.units[u].at, -1.0);
            const double out = dot(d, at.units[u].out);
            if (std::abs(dot(d, at.units[u].left)) < worn.units[u].width / 2 && std::abs(dot(d, at.units[u].up)) < worn.units[u].height / 2 && out < worn.units[u].depth) {
                deep = std::max(deep, out);
            }
        }
    }
    return deep;
}

double beltWearVolume(const Skin3& skin) {
    double six = 0.0;
    for (size_t i = 0; i + 2 < skin.triangles.size(); i += 3) {
        const P3& a = skin.corners[static_cast<size_t>(skin.triangles[i])].at;
        const P3& b = skin.corners[static_cast<size_t>(skin.triangles[i + 1])].at;
        const P3& c = skin.corners[static_cast<size_t>(skin.triangles[i + 2])].at;
        six += dot(a, across(b, c));
    }
    return six / 6.0;
}

}  // namespace

TEST_CASE("Belt on a body: it spans hollows, lies outside the trunk and its units clear it, in every size") {
    const std::vector<BodyPoint> body = beltWearBody();
    const std::vector<Move3> still(4);
    for (int size = 0; size < 3; ++size) {
        const Worn worn = wear(body, size, 1.0);
        CHECK(worn.valid());
        CHECK(worn.length > 0.90);
        CHECK(worn.length < 0.99);
        CHECK(worn.units.size() == beltSpec(size).units.size());
        Posed at;
        pose(worn, beltWearMoves(worn, still), true, at);
        CHECK(at.spots.size() == static_cast<size_t>(kSpots));
        double leastBack = 1.0;
        for (const Frame3& f : at.spots) {
            CHECK((f.at.x < -0.08 || std::pow(f.at.x / 0.12, 2) + std::pow(f.at.y / 0.17, 2) > 1.0));
            CHECK(dot(f.out, f.up) == doctest::Approx(0.0));
            leastBack = std::min(leastBack, f.at.x);
        }
        CHECK(leastBack < -0.105);  // over the hollow, not into it
        CHECK(beltWearDeepest(body, still, worn, at) == 0.0);
        CHECK(at.units[0].out.x > 0.9);
    }
}

TEST_CASE("Belt on a body: it gives way to a bent trunk and slides up over raised thighs") {
    const std::vector<BodyPoint> body = beltWearBody();
    std::vector<Move3> bones(4);
    bones[1] = beltWearBend(0.25, 0.0);
    bones[2] = beltWearBend(-1.4, -0.12);
    bones[3] = beltWearBend(-1.4, -0.12);
    const Worn worn = wear(body, 2, 1.0);
    CHECK(worn.valid());
    Posed stiff;
    Posed at;
    pose(worn, beltWearMoves(worn, bones), false, stiff);
    pose(worn, beltWearMoves(worn, bones), true, at);
    CHECK(beltWearDeepest(body, bones, worn, stiff) > 0.01);
    CHECK(beltWearDeepest(body, bones, worn, at) < 0.004);
    CHECK(at.units[0].at.z > stiff.units[0].at.z);
}

TEST_CASE("Belt on a body: strap and cables are closed skins facing out, always the same count") {
    const std::vector<BodyPoint> body = beltWearBody();
    std::vector<Move3> bones(4);
    const Worn worn = wear(body, 1, 1.0);
    Posed at;
    Skin3 strap;
    Skin3 cables;
    pose(worn, beltWearMoves(worn, bones), true, at);
    strapMesh(worn, at, strap);
    cableMesh(worn, at, cables);
    CHECK(beltWearVolume(strap) == doctest::Approx(worn.length * worn.high * kStrapThick).epsilon(0.08));
    CHECK(beltWearVolume(cables) > 0.0);
    for (const Skin3* skin : {&strap, &cables}) {
        for (const Skin3::Corner& c : skin->corners) {
            CHECK(dot(c.normal, c.normal) == doctest::Approx(1.0).epsilon(0.01));
        }
    }
    const size_t before = strap.corners.size();
    bones[1] = beltWearBend(0.4, 0.0);
    pose(worn, beltWearMoves(worn, bones), true, at);
    strapMesh(worn, at, strap);
    CHECK(strap.corners.size() == before);
}

TEST_CASE("Belt on a body: no waist, no belt") {
    CHECK_FALSE(wear({}, 1, 1.0).valid());
    Posed at;
    pose(Worn{}, {}, true, at);
    CHECK(at.spots.empty());
}
