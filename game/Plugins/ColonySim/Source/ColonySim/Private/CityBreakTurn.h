// Internal to CityBreak*.cpp: how a placed piece is turned (yaw, then pitch, then roll, as every drawer does it).
#pragma once

#include <algorithm>
#include <cmath>

#include "ColonySim/CityBreak.h"

namespace colony::district {

inline constexpr double kBreakRad = 3.14159265358979323846 / 180.0;

struct BreakTurn {
    double m[3][3] = {};

    static BreakTurn of(const Instance& i) {
        const double a = static_cast<double>(i.yaw) * kBreakRad;
        const double b = static_cast<double>(i.pitch) * kBreakRad;
        const double g = static_cast<double>(i.roll) * kBreakRad;
        const double ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b), cg = std::cos(g), sg = std::sin(g);
        BreakTurn t;
        t.m[0][0] = ca * cb;
        t.m[0][1] = ca * sb * sg - sa * cg;
        t.m[0][2] = ca * sb * cg + sa * sg;
        t.m[1][0] = sa * cb;
        t.m[1][1] = sa * sb * sg + ca * cg;
        t.m[1][2] = sa * sb * cg - ca * sg;
        t.m[2][0] = -sb;
        t.m[2][1] = cb * sg;
        t.m[2][2] = cb * cg;
        return t;
    }
    // About a level axis, `tilt` degrees towards (dx, dy).
    static BreakTurn tip(double dx, double dy, double tilt) {
        const double ax = -dy, ay = dx;
        const double c = std::cos(tilt * kBreakRad), s = std::sin(tilt * kBreakRad);
        BreakTurn t;
        t.m[0][0] = c + ax * ax * (1.0 - c);
        t.m[0][1] = ax * ay * (1.0 - c);
        t.m[0][2] = ay * s;
        t.m[1][0] = ax * ay * (1.0 - c);
        t.m[1][1] = c + ay * ay * (1.0 - c);
        t.m[1][2] = -ax * s;
        t.m[2][0] = -ay * s;
        t.m[2][1] = ax * s;
        t.m[2][2] = c;
        return t;
    }
    BreakTurn after(const BreakTurn& first) const {
        BreakTurn t;
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) {
                t.m[r][c] = m[r][0] * first.m[0][c] + m[r][1] * first.m[1][c] + m[r][2] * first.m[2][c];
            }
        }
        return t;
    }
    void into(Instance& i) const {
        i.yaw = static_cast<float>(std::atan2(m[1][0], m[0][0]) / kBreakRad);
        i.pitch = static_cast<float>(std::asin(std::clamp(-m[2][0], -1.0, 1.0)) / kBreakRad);
        i.roll = static_cast<float>(std::atan2(m[2][1], m[2][2]) / kBreakRad);
    }
    Vec3 turn(const Vec3& p) const {
        return {m[0][0] * p.x + m[0][1] * p.y + m[0][2] * p.z, m[1][0] * p.x + m[1][1] * p.y + m[1][2] * p.z, m[2][0] * p.x + m[2][1] * p.y + m[2][2] * p.z};
    }
    Vec3 back(const Vec3& p) const {
        return {m[0][0] * p.x + m[1][0] * p.y + m[2][0] * p.z, m[0][1] * p.x + m[1][1] * p.y + m[2][1] * p.z, m[0][2] * p.x + m[1][2] * p.y + m[2][2] * p.z};
    }
};

inline double breakLength(const Vec3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

// The same place gives the same number: which of several models, which way round.
inline std::uint32_t breakHash(double x, double y, double z) {
    std::uint32_t h = 2166136261u;
    for (const double v : {x, y, z}) {
        h = (h ^ static_cast<std::uint32_t>(static_cast<std::int64_t>(std::floor(v * 4.0 + 0.5)))) * 16777619u;
        h ^= h >> 13;
    }
    return h;
}

// Out of a house: 0 its front, 1 its right, 2 its back, 3 its left.
inline constexpr int kBreakSideX[4] = {0, 1, 0, -1};
inline constexpr int kBreakSideY[4] = {-1, 0, 1, 0};

inline constexpr std::uint8_t kBreakStands = 1;
inline constexpr std::uint8_t kBreakBuilt = 2;
inline constexpr std::uint8_t breakOpen(int side) { return static_cast<std::uint8_t>(4u << static_cast<unsigned>(side)); }

}  // namespace colony::district
