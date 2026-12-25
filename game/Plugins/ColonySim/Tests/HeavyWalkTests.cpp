#include "ColonySim/HeavyWalk.h"

#include <doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

using namespace colony;

// docs/design/big-animals.md "The heavy walk": what makes an elephant's walk one, checked on a skeleton of sticks.

namespace {

int stickBone(std::vector<WalkBone>& bones, const std::string& name, int parent, double x, double y, double z) {
    WalkBone bone;
    bone.name = name;
    bone.parent = parent;
    bone.at = {x, y, z};
    bones.push_back(bone);
    return static_cast<int>(bones.size()) - 1;
}

// An elephant three metres tall in centimetres, looking along +x: the legs in three pieces and a foot, a neck, a head, a trunk
// of seven bones, two ears and a tail.
std::vector<WalkBone> stickElephant(double k = 100.0) {
    std::vector<WalkBone> b;
    const int root = stickBone(b, "Root", -1, 0, 0, 0);
    const int hips = stickBone(b, "Pelvis", root, -1.1 * k, 0, 2.0 * k);
    const int back = stickBone(b, "Spine1", hips, -0.3 * k, 0, 2.1 * k);
    const int chest = stickBone(b, "Spine2", back, 0.6 * k, 0, 2.1 * k);
    for (const double side : {1.0, -1.0}) {
        const std::string at = side > 0 ? "L_" : "R_";
        const int thigh = stickBone(b, at + "Thigh", hips, -1.1 * k, 0.4 * side * k, 1.75 * k);
        const int calf = stickBone(b, at + "Calf", thigh, -1.0 * k, 0.4 * side * k, 0.95 * k);
        const int hind = stickBone(b, at + "HindFoot", calf, -1.15 * k, 0.4 * side * k, 0.3 * k);
        stickBone(b, at + "HindToe", hind, -1.0 * k, 0.4 * side * k, 0.05 * k);
        const int arm = stickBone(b, at + "UpperArm", chest, 0.8 * k, 0.4 * side * k, 1.7 * k);
        const int fore = stickBone(b, at + "ForeArm", arm, 0.7 * k, 0.4 * side * k, 1.05 * k);
        const int hand = stickBone(b, at + "Hand", fore, 0.75 * k, 0.4 * side * k, 0.3 * k);
        stickBone(b, at + "Finger", hand, 0.9 * k, 0.4 * side * k, 0.05 * k);
    }
    const int neck = stickBone(b, "Neck", chest, 1.1 * k, 0, 2.3 * k);
    const int head = stickBone(b, "Head", neck, 1.5 * k, 0, 2.5 * k);
    stickBone(b, "L_Ear", head, 1.5 * k, 0.4 * k, 2.6 * k);
    stickBone(b, "R_Ear", head, 1.5 * k, -0.4 * k, 2.6 * k);
    int last = head;
    for (int i = 0; i < 7; ++i) {
        last = stickBone(b, "Trunk" + std::to_string(i + 1), last, (2.0 + 0.03 * i) * k, 0, (2.1 - 0.28 * i) * k);
    }
    last = hips;
    for (int i = 0; i < 4; ++i) {
        last = stickBone(b, "Tail" + std::to_string(i + 1), last, (-1.6 - 0.03 * i) * k, 0, (2.0 - 0.25 * i) * k);
    }
    return b;
}

}  // namespace

TEST_CASE("Heavy walk: a standing foot stays in its print and two feet or more always carry the animal") {
    const std::vector<WalkBone> bones = stickElephant();
    const HeavyWalk walk = makeHeavyWalk(bones, {0, 0, 1}, {1, 0, 0}, 100.0);
    CAPTURE(walk.why);
    CHECK(walk.ok);
    if (!walk.ok) {
        return;
    }
    CHECK(walk.worstSlideM < 0.02);
    CHECK(walk.worstReachM < 0.03);
    CHECK(walk.metresPerSecond > 0.9);
    CHECK(walk.metresPerSecond < 1.8);
    CHECK(walk.seconds > 0.8);
    CHECK(walk.seconds < 2.6);
    const size_t keys = walk.turns.front().size();
    std::array<int, 4> downs{0, 0, 0, 0};
    for (size_t k = 0; k + 1 < keys; ++k) {
        int down = 0;
        for (size_t leg = 0; leg < 4; ++leg) {
            const size_t foot = static_cast<size_t>(walk.feet[leg]);
            double lowest = 1.0e9;
            for (size_t j = 0; j < keys; ++j) {
                lowest = std::min(lowest, walk.points[foot][j][2]);
            }
            const double ahead = walk.points[foot][k + 1][0] - walk.points[foot][k][0];
            const bool stands = ahead < 0.0;  // on the ground it goes back under the body
            down += stands ? 1 : 0;
            downs[leg] += stands ? 1 : 0;
        }
        CHECK(down >= 2);
    }
    for (const int d : downs) {
        CHECK(static_cast<double>(d) / static_cast<double>(keys - 1) > 0.6);
    }
}

TEST_CASE("Heavy walk: the feet follow one another, hind before fore on each side, never two at a time as in a trot") {
    const std::vector<WalkBone> bones = stickElephant();
    const HeavyWalk walk = makeHeavyWalk(bones, {0, 0, 1}, {1, 0, 0}, 100.0);
    CHECK(walk.ok);
    if (!walk.ok) {
        return;
    }
    const int cycle = static_cast<int>(walk.turns.front().size()) - 1;
    std::array<int, 4> swings{0, 0, 0, 0};  // the key a foot is highest above the ground
    for (size_t leg = 0; leg < 4; ++leg) {
        const size_t foot = static_cast<size_t>(walk.feet[leg]);
        for (int k = 0; k < cycle; ++k) {
            if (walk.points[foot][static_cast<size_t>(k)][2] > walk.points[foot][static_cast<size_t>(swings[leg])][2]) {
                swings[leg] = k;
            }
        }
    }
    for (size_t leg = 0; leg < 4; ++leg) {
        const int after = (swings[(leg + 1) % 4] - swings[leg] + cycle) % cycle;
        CAPTURE(leg);
        CHECK(after > cycle / 8);
        CHECK(after < cycle * 3 / 8);
    }
    // The hind foot comes down in the print of the forefoot of its side or behind it, never past it into the forefoot: hips and
    // shoulders are 1.9 m apart and the forefoot leaves a quarter of a cycle later.
    CHECK(walk.strideM * 0.75 < 1.95);
}

TEST_CASE("Heavy walk: it closes on itself, sways the trunk, and takes the speed it is told") {
    const std::vector<WalkBone> bones = stickElephant();
    HeavyWalkRules rules;
    rules.metresPerSecond = 1.25;
    const HeavyWalk walk = makeHeavyWalk(bones, {0, 0, 1}, {1, 0, 0}, 100.0, rules);
    CHECK(walk.ok);
    if (!walk.ok) {
        return;
    }
    CHECK(walk.metresPerSecond == doctest::Approx(1.25));
    CHECK(walk.strideM / walk.seconds == doctest::Approx(1.25).epsilon(0.02));
    CHECK(walk.trunk.size() >= 6);
    double left = 0.0;
    double right = 0.0;
    double lowest = 1.0e9;
    for (const WalkVec& at : walk.points[static_cast<size_t>(walk.trunk.back())]) {
        left = std::max(left, at[1]);
        right = std::min(right, at[1]);
        lowest = std::min(lowest, at[2]);
    }
    CHECK(left > 5.0);
    CHECK(right < -5.0);
    CHECK(lowest > 0.0);
    for (size_t bone = 0; bone < bones.size(); ++bone) {
        double same = 0.0;
        for (size_t i = 0; i < 4; ++i) {
            same += walk.turns[bone].front()[i] * walk.turns[bone].back()[i];
        }
        CHECK(std::abs(same) > 0.99999);
    }
}

TEST_CASE("Heavy walk: a skeleton without four legs is refused, not bent") {
    std::vector<WalkBone> bones;
    int last = -1;
    for (int i = 0; i < 9; ++i) {
        last = stickBone(bones, "B" + std::to_string(i), last, 10.0 * i, 0, 20);
    }
    const HeavyWalk walk = makeHeavyWalk(bones, {0, 0, 1}, {1, 0, 0}, 100.0);
    CHECK_FALSE(walk.ok);
    CHECK_FALSE(walk.why.empty());
}
