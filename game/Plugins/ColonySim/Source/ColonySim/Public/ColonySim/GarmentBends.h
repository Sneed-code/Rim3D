#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace colony {

// Garment bend shapes (docs/design/clothes-draw.md "Bend shapes"). Cosmetic only, never sim state: it lives in the sim
// plugin so it builds and is tested without Unreal. Each MakeHuman garment carries corrective morphs Bend_* made in
// Blender (tools/makehuman/mh_bend_shapes.py) that keep its cloth outside the skin when a joint bends far; the pawn
// measures its joints every frame and this turns them into the morphs' weights.
//
// sneed 2026-12-12: clothes clip through the body at the elbows, armpits, hips, crotch and knees.
//
// Everything here is built from joint positions and two rotations, so Blender (right-handed) and Unreal (mirrored axes)
// agree on it. Keep the examples and the maths in step with mh_bend_shapes.py (tools/tests/test_bend_shapes.py checks
// the numbers match).

struct BendVec {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

// Joint positions (bone heads, any one space) and the chest's (spine_03) and pelvis's rotations from their rest pose
// in that space (row-major 3x3: out = m * v). The rest pose is the same struct with identity rotations.
struct BendJoints {
    BendVec pelvis, neck, thighL, thighR, calfL, calfR, footL, footR, ballL;
    BendVec upperarmL, upperarmR, lowerarmL, lowerarmR, handL, handR;
    std::array<float, 9> chest{1, 0, 0, 0, 1, 0, 0, 0, 1};
    std::array<float, 9> pelvisRot{1, 0, 0, 0, 1, 0, 0, 0, 1};
};

namespace bends {

struct Example {
    const char* name;
    float side, forward, up;  // the bone's direction in its frame (out to the side, forward, up)
};

// The upper arm in the chest's frame (mh_bend_shapes.ARM_EXAMPLES).
inline constexpr std::array<Example, 6> kArmExamples{{
    {"ArmDown", 0.12f, 0.05f, -1.0f},
    {"ArmSide", 1.0f, 0.0f, 0.0f},
    {"ArmUp", 0.3f, 0.0f, 1.0f},
    {"ArmFront", 0.1f, 1.0f, 0.0f},
    {"ArmAcross", -0.5f, 0.85f, -0.1f},
    {"ArmBack", 0.25f, -0.6f, -0.75f},
}};
// The thigh in the pelvis's frame (mh_bend_shapes.LEG_EXAMPLES).
inline constexpr std::array<Example, 5> kLegExamples{{
    {"LegFront45", 0.08f, 0.7f, -0.7f},
    {"LegFront90", 0.1f, 1.0f, 0.05f},
    {"LegFront120", 0.12f, 0.85f, 0.5f},
    {"LegSide", 0.7f, 0.0f, -0.7f},
    {"LegBack", 0.05f, -0.5f, -0.86f},
}};
inline constexpr float kElbowBend = 140.0f;  // degrees: Bend_Elbow_<s> at full weight
inline constexpr float kKneeBend = 130.0f;   // degrees: Bend_Knee_<s>
inline constexpr float kShepardPower = 2.0f;

// Morphs per side: the arm's examples, the elbow, the leg's examples, the knee.
inline constexpr int kPerSide = static_cast<int>(kArmExamples.size() + 1 + kLegExamples.size() + 1);
inline constexpr int kMorphCount = 2 * kPerSide;

inline BendVec sub(const BendVec& a, const BendVec& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline BendVec scale(const BendVec& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(const BendVec& a, const BendVec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline BendVec cross(const BendVec& a, const BendVec& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline BendVec unit(const BendVec& a) {
    const float n = std::sqrt(dot(a, a));
    return n > 1e-9f ? scale(a, 1.0f / n) : a;
}
inline BendVec rotate(const std::array<float, 9>& m, const BendVec& v) {
    return {m[0] * v.x + m[1] * v.y + m[2] * v.z, m[3] * v.x + m[4] * v.y + m[5] * v.z, m[6] * v.x + m[7] * v.y + m[8] * v.z};
}
inline float angleBetween(const BendVec& a, const BendVec& b) {
    return std::acos(std::clamp(dot(unit(a), unit(b)), -1.0f, 1.0f));
}

// The rest pose's (side, forward, up): up = neck - pelvis, side = thighL - thighR made square to up, forward their
// cross, turned round if the toes (footL -> ballL) say forward is the other way (mirrored axes).
struct Frame {
    BendVec side, forward, up;
};
inline Frame restFrame(const BendJoints& rest) {
    Frame f;
    f.up = unit(sub(rest.neck, rest.pelvis));
    const BendVec s = sub(rest.thighL, rest.thighR);
    f.side = unit(sub(s, scale(f.up, dot(s, f.up))));
    f.forward = unit(cross(f.side, f.up));
    if (dot(sub(rest.ballL, rest.footL), f.forward) < 0.0f) {
        f.forward = scale(f.forward, -1.0f);
    }
    return f;
}

struct Features {
    BendVec arm[2];   // l, r: the upper arm's (side, forward, up) in the chest's frame; the right's side mirrored
    BendVec leg[2];   // the thigh's in the pelvis's frame
    float elbow[2] = {0.0f, 0.0f};  // degrees
    float knee[2] = {0.0f, 0.0f};
};

inline BendVec inFrame(const BendVec& d, const Frame& f, const std::array<float, 9>& rot, float sideSign) {
    const BendVec v = unit(d);
    return {sideSign * dot(v, rotate(rot, f.side)), dot(v, rotate(rot, f.forward)), dot(v, rotate(rot, f.up))};
}

inline Features features(const BendJoints& j, const Frame& f) {
    constexpr float kDeg = 57.29577951308232f;
    Features out;
    out.arm[0] = inFrame(sub(j.lowerarmL, j.upperarmL), f, j.chest, 1.0f);
    out.arm[1] = inFrame(sub(j.lowerarmR, j.upperarmR), f, j.chest, -1.0f);
    out.leg[0] = inFrame(sub(j.calfL, j.thighL), f, j.pelvisRot, 1.0f);
    out.leg[1] = inFrame(sub(j.calfR, j.thighR), f, j.pelvisRot, -1.0f);
    out.elbow[0] = angleBetween(sub(j.lowerarmL, j.upperarmL), sub(j.handL, j.lowerarmL)) * kDeg;
    out.elbow[1] = angleBetween(sub(j.lowerarmR, j.upperarmR), sub(j.handR, j.lowerarmR)) * kDeg;
    out.knee[0] = angleBetween(sub(j.calfL, j.thighL), sub(j.footL, j.calfL)) * kDeg;
    out.knee[1] = angleBetween(sub(j.calfR, j.thighR), sub(j.footR, j.calfR)) * kDeg;
    return out;
}

// Inverse-distance weights (on the angle) of each example direction, with the rest direction as one more example that
// has no morph: they sum to 1 with the rest's share left out, and are exactly 1 at an example.
template <std::size_t N>
inline void shepard(const BendVec& now, const BendVec& rest, const std::array<Example, N>& examples, float* out) {
    float inv[N + 1];
    const float dRest = angleBetween(now, rest);
    if (dRest < 1e-5f) {
        for (std::size_t i = 0; i < N; ++i) {
            out[i] = 0.0f;
        }
        return;
    }
    inv[0] = 1.0f / std::pow(dRest, kShepardPower);
    float total = inv[0];
    for (std::size_t i = 0; i < N; ++i) {
        const float d = angleBetween(now, {examples[i].side, examples[i].forward, examples[i].up});
        if (d < 1e-5f) {
            for (std::size_t k = 0; k < N; ++k) {
                out[k] = k == i ? 1.0f : 0.0f;
            }
            return;
        }
        inv[i + 1] = 1.0f / std::pow(d, kShepardPower);
        total += inv[i + 1];
    }
    for (std::size_t i = 0; i < N; ++i) {
        out[i] = inv[i + 1] / total;
    }
}

inline float hinge(float angle, float rest, float target) {
    return std::clamp((angle - rest) / std::max(target - rest, 1e-3f), 0.0f, 1.0f);
}

// The weight of each morph, in morphName() order.
inline std::array<float, kMorphCount> weights(const Features& now, const Features& rest) {
    std::array<float, kMorphCount> out{};
    for (int s = 0; s < 2; ++s) {
        float* w = out.data() + s * kPerSide;
        shepard(now.arm[s], rest.arm[s], kArmExamples, w);
        w += kArmExamples.size();
        *w++ = hinge(now.elbow[s], rest.elbow[s], kElbowBend);
        shepard(now.leg[s], rest.leg[s], kLegExamples, w);
        w += kLegExamples.size();
        *w = hinge(now.knee[s], rest.knee[s], kKneeBend);
    }
    return out;
}

// "Bend_<example>_<l|r>" for morph i (as mh_bend_shapes.morph_names()).
inline void morphName(int i, char* buf, int size) {
    const int s = i / kPerSide;
    int k = i % kPerSide;
    const char* name = nullptr;
    if (k < static_cast<int>(kArmExamples.size())) {
        name = kArmExamples[static_cast<std::size_t>(k)].name;
    } else if ((k -= static_cast<int>(kArmExamples.size())) == 0) {
        name = "Elbow";
    } else if (--k < static_cast<int>(kLegExamples.size())) {
        name = kLegExamples[static_cast<std::size_t>(k)].name;
    } else {
        name = "Knee";
    }
    std::snprintf(buf, static_cast<std::size_t>(size), "Bend_%s_%s", name, s == 0 ? "l" : "r");
}

}  // namespace bends
}  // namespace colony
