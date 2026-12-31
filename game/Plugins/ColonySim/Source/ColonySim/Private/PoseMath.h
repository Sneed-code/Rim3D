#pragma once

// The sums behind the poses worked out by rule (FlightPose.cpp, RestPose.cpp).

#include "ColonySim/FlightPose.h"

#include <algorithm>
#include <cmath>

namespace colony {

inline constexpr float kPosePi = 3.14159265f;
inline constexpr float kPoseDeg = kPosePi / 180.0f;

inline float poseClamp(float v, float low, float high) { return std::min(std::max(v, low), high); }
// 0 below a, 1 above b, smooth between.
inline float poseEase(float v, float a, float b) {
    const float t = poseClamp((v - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
inline float poseMix(float a, float b, float t) { return a + (b - a) * t; }
// How steeply (radians) a part of a tail may go down when its upper end is `z` over the ground, so that the tail comes down in a curve
// of radius `bend` and lies along the ground from there.
inline float poseLayDown(float z, float reach, float bend) {
    if (z <= 0.0f) {
        return std::asin(poseClamp(z / reach, -0.7f, 0.0f));
    }
    float down = 0.5f * kPosePi;
    for (int i = 0; i < 5; ++i) {
        const float middle = std::max(0.0f, z - 0.5f * reach * std::sin(down));
        down = 0.5f * (down + std::acos(poseClamp(1.0f - middle / bend, 0.0f, 1.0f)));
    }
    return std::min(down, std::asin(poseClamp(z / reach, 0.0f, 1.0f)));
}

inline PoseVec operator+(const PoseVec& a, const PoseVec& b) { return PoseVec{a.x + b.x, a.y + b.y, a.z + b.z}; }
inline PoseVec operator-(const PoseVec& a, const PoseVec& b) { return PoseVec{a.x - b.x, a.y - b.y, a.z - b.z}; }
inline PoseVec operator*(const PoseVec& a, float s) { return PoseVec{a.x * s, a.y * s, a.z * s}; }
inline float poseLen(const PoseVec& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
inline PoseVec poseUnit(const PoseVec& a) { return a * (1.0f / std::max(1.0e-6f, poseLen(a))); }
inline PoseVec poseCross(const PoseVec& a, const PoseVec& b) { return PoseVec{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float poseDot(const PoseVec& a, const PoseVec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

inline PoseTurn poseUnit(const PoseTurn& q) {
    const float n = 1.0f / std::max(1.0e-6f, std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w));
    return PoseTurn{q.x * n, q.y * n, q.z * n, q.w * n};
}
inline PoseTurn poseAbout(const PoseVec& axis, float angle) {
    const PoseVec a = poseUnit(axis);
    const float s = std::sin(angle * 0.5f);
    return PoseTurn{a.x * s, a.y * s, a.z * s, std::cos(angle * 0.5f)};
}
inline PoseTurn poseX(float angle) { return poseAbout(PoseVec{1.0f, 0.0f, 0.0f}, angle); }
inline PoseTurn poseY(float angle) { return poseAbout(PoseVec{0.0f, 1.0f, 0.0f}, angle); }
inline PoseTurn poseZ(float angle) { return poseAbout(PoseVec{0.0f, 0.0f, 1.0f}, angle); }
inline PoseTurn poseBlend(const PoseTurn& a, const PoseTurn& b, float t) {
    if (t <= 0.0f) {
        return a;
    }
    const float side = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0.0f ? -t : t;
    const float keep = 1.0f - t;
    return poseUnit(PoseTurn{a.x * keep + b.x * side, a.y * keep + b.y * side, a.z * keep + b.z * side, a.w * keep + b.w * side});
}
// The least turn that brings `from` onto `to`.
inline PoseTurn poseSwing(const PoseVec& from, const PoseVec& to) {
    const PoseVec a = poseUnit(from);
    const PoseVec b = poseUnit(to);
    const PoseVec c = poseCross(a, b);
    return poseUnit(PoseTurn{c.x, c.y, c.z, 1.0f + poseDot(a, b) + 1.0e-6f});
}

}  // namespace colony
