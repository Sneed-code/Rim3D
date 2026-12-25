#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

// ClothDamage.hlsl as C++, for Tools/cloth and Tests/ClothTests.cpp: enough of HLSL to read it as it is. Never used by the game.
namespace colony::cloth::damagesum {

struct float3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
struct float4 {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;
};
inline float3 operator+(const float3& a, const float3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline float3 operator*(const float3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float3 lerp(const float3& a, const float3& b, float t) { return {lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.z, b.z, t)}; }
inline float min(float a, float b) { return std::min(a, b); }
inline float max(float a, float b) { return std::max(a, b); }
inline float floor(float a) { return std::floor(a); }
inline float sin(float a) { return std::sin(a); }
inline float cos(float a) { return std::cos(a); }
inline float sqrt(float a) { return std::sqrt(a); }
inline float atan2(float a, float b) { return std::atan2(a, b); }

#define CLOTH_MARKS 16
inline const std::vector<float>*& tearsRow() {
    static thread_local const std::vector<float>* row = nullptr;
    return row;
}
inline float3 DamageRow(float a, float b, float c) { return {a, b, c}; }
inline float4 DamageMark(int, int n) {
    const std::vector<float>& all = *tearsRow();
    const size_t at = static_cast<size_t>(n) * 4U;
    return {all[at], all[at + 1U], all[at + 2U], all[at + 3U]};
}
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
namespace {
#include "ColonySim/ClothDamage.hlsl"
#include "ColonySim/ClothFolds.hlsl"
}
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

}  // namespace colony::cloth::damagesum
