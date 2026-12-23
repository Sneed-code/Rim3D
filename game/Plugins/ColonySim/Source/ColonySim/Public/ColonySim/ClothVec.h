#pragma once

#include "ColonySim/Cloth.h"

#include <cmath>

// Sums on cloth::Vec, for the cloth's own files.
namespace colony::cloth {

inline Vec operator+(const Vec& a, const Vec& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec operator-(const Vec& a, const Vec& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec operator*(const Vec& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(const Vec& a, const Vec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec cross(const Vec& a, const Vec& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(const Vec& a) { return std::sqrt(dot(a, a)); }
inline float distance(const Vec& a, const Vec& b) { return length(b - a); }
inline Vec unit(const Vec& a) {
    const float size = length(a);
    return size > 1e-9f ? a * (1.0f / size) : Vec{0.0f, 0.0f, 1.0f};
}
inline Vec mix(const Vec& a, const Vec& b, float t) { return a + (b - a) * t; }

}  // namespace colony::cloth
