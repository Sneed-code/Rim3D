#pragma once
// Just enough of the shader language in C++ for the game's own shader text to run in the cloud (live.cpp, look.cpp).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

using uint = uint32_t;
struct int3 { int x = 0, y = 0, z = 0; int3() = default; int3(int a, int b, int c) : x(a), y(b), z(c) {} };
inline int3 operator+(int3 a, int3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline int3 operator-(int3 a, int3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline int3 operator*(int3 a, int k) { return {a.x * k, a.y * k, a.z * k}; }
struct float2 { float x = 0, y = 0; float2() = default; float2(float a, float b) : x(a), y(b) {} };
inline float2 operator+(float2 a, float2 b) { return {a.x + b.x, a.y + b.y}; }
inline float2 operator-(float2 a, float2 b) { return {a.x - b.x, a.y - b.y}; }
inline float2 operator*(float2 a, float k) { return {a.x * k, a.y * k}; }
struct float3 { float x = 0, y = 0, z = 0; float3() = default; float3(float a, float b, float c) : x(a), y(b), z(c) {} };
#define EACH3(op) \
    inline float3 operator op(float3 a, float3 b) { return {a.x op b.x, a.y op b.y, a.z op b.z}; } \
    inline float3 operator op(float3 a, float k) { return {a.x op k, a.y op k, a.z op k}; } \
    inline float3 operator op(float k, float3 a) { return {k op a.x, k op a.y, k op a.z}; } \
    inline float3& operator op##=(float3& a, float3 b) { a = a op b; return a; } \
    inline float3& operator op##=(float3& a, float k) { a = a op k; return a; }
EACH3(+) EACH3(-) EACH3(*) EACH3(/)
typedef float V4 __attribute__((vector_size(16)));
struct float4 { union { V4 v; struct { float x, y, z, w; }; }; float4() : v{0, 0, 0, 0} {} float4(V4 a) : v(a) {} float4(float a, float b, float c, float d) : v{a, b, c, d} {} float4(float3 a, float d) : v{a.x, a.y, a.z, d} {} };
inline float4 operator+(float4 a, float4 b) { return a.v + b.v; }
inline float4 operator-(float4 a, float4 b) { return a.v - b.v; }
inline float4 operator*(float4 a, float k) { return a.v * k; }
inline float4 operator/(float4 a, float k) { return a.v / k; }
inline float4 min(float4 a, float4 b) { return a.v < b.v ? a.v : b.v; }
inline float4 max(float4 a, float4 b) { return a.v > b.v ? a.v : b.v; }
inline float4 clamp(float4 a, float4 l, float4 h) { return min(max(a, l), h); }
inline float min(float a, float b) { return a < b ? a : b; }
inline float max(float a, float b) { return a > b ? a : b; }
inline int min(int a, int b) { return a < b ? a : b; }
inline int max(int a, int b) { return a > b ? a : b; }
inline float3 min(float3 a, float3 b) { return {min(a.x, b.x), min(a.y, b.y), min(a.z, b.z)}; }
inline float3 max(float3 a, float3 b) { return {max(a.x, b.x), max(a.y, b.y), max(a.z, b.z)}; }
inline float clamp(float a, float l, float h) { return min(max(a, l), h); }
inline int clamp(int a, int l, int h) { return min(max(a, l), h); }
inline float saturate(float a) { return clamp(a, 0.0f, 1.0f); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float3 lerp(float3 a, float3 b, float t) { return a + (b - a) * t; }
inline float2 lerp(float2 a, float2 b, float t) { return a + (b - a) * t; }
inline float4 lerp(float4 a, float4 b, float t) { return a + (b - a) * t; }
inline float dot(float3 a, float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(float3 a) { return std::sqrt(dot(a, a)); }
inline float length(float2 a) { return std::sqrt(a.x * a.x + a.y * a.y); }
inline float3 cross(float3 a, float3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float3 normalize(float3 a) { return a / length(a); }
inline float frac(float a) { return a - std::floor(a); }
inline float3 frac(float3 a) { return {frac(a.x), frac(a.y), frac(a.z)}; }
inline float3 floor(float3 a) { return {std::floor(a.x), std::floor(a.y), std::floor(a.z)}; }
inline float smoothstep(float a, float b, float x) { const float t = saturate((x - a) / (b - a)); return t * t * (3.0f - 2.0f * t); }
inline float abs(float a) { return std::fabs(a); }
inline float step(float a, float b) { return b >= a ? 1.0f : 0.0f; }
using std::exp; using std::floor; using std::sqrt; using std::pow; using std::sin; using std::cos; using std::atan2;

struct Volume {
    int3 n;
    std::vector<float4> d;
    explicit Volume(int k = 0) : n(k, k, k), d(static_cast<size_t>(k) * static_cast<size_t>(k) * static_cast<size_t>(k)) {}
    explicit Volume(int3 k) : n(k), d(static_cast<size_t>(k.x) * static_cast<size_t>(k.y) * static_cast<size_t>(k.z)) {}
    size_t at(int x, int y, int z) const { return static_cast<size_t>(x + n.x * (y + n.y * z)); }
    float4 get(int3 p) const { return p.x < 0 || p.y < 0 || p.z < 0 || p.x >= n.x || p.y >= n.y || p.z >= n.z ? float4() : d[at(p.x, p.y, p.z)]; }
    float4 tap(float3 q) const {
        const float x = clamp(q.x, 0.0f, float(n.x - 1)), y = clamp(q.y, 0.0f, float(n.y - 1)), z = clamp(q.z, 0.0f, float(n.z - 1));
        const int i = min(int(x), n.x - 2), j = min(int(y), n.y - 2), k = min(int(z), n.z - 2);
        const float a = x - float(i), b = y - float(j), c = z - float(k);
        const float4* o = d.data() + at(i, j, k); const size_t Y = size_t(n.x), Z = size_t(n.x) * size_t(n.y);
        const V4 l = (o[0].v * (1 - a) + o[1].v * a) * (1 - b) + (o[Y].v * (1 - a) + o[Y + 1].v * a) * b;
        const V4 h = (o[Z].v * (1 - a) + o[Z + 1].v * a) * (1 - b) + (o[Z + Y].v * (1 - a) + o[Z + Y + 1].v * a) * b;
        return l * (1 - c) + h * c;
    }
};
