#pragma once
// What tools/spellfx/hlsl.h lacks for a wild fire: maps seen from above, and volumes of bytes.
#include "../spellfx/hlsl.h"

struct int2 { int x = 0, y = 0; int2() = default; int2(int a, int b) : x(a), y(b) {} };
inline float2 operator/(float2 a, float k) { return {a.x / k, a.y / k}; }
inline float log2(float a) { return std::log2(a); }

struct Plane {
    int n;
    std::vector<float4> d;
    explicit Plane(int k) : n(k), d(size_t(k) * size_t(k)) {}
    float4 get(int2 p) const { return p.x < 0 || p.y < 0 || p.x >= n || p.y >= n ? float4() : d[size_t(p.y) * size_t(n) + size_t(p.x)]; }
    float4 tap(float2 q) const {
        const float x = clamp(q.x, 0.0f, float(n - 1)), y = clamp(q.y, 0.0f, float(n - 1));
        const int i = min(int(x), n - 2), j = min(int(y), n - 2);
        const float a = x - float(i), b = y - float(j);
        const float4* o = d.data() + size_t(j) * size_t(n) + size_t(i);
        return (o[0].v * (1 - a) + o[1].v * a) * (1 - b) + (o[n].v * (1 - a) + o[n + 1].v * a) * b;
    }
    float4 at(float2 u) const { return tap(float2(u.x * float(n) - 0.5f, u.y * float(n) - 0.5f)); }
};

// Up to four bytes a cell, as the graphics card keeps them.
struct Bytes {
    int3 n;
    std::vector<uint8_t> d;
    explicit Bytes(int3 k) : n(k), d(size_t(k.x) * size_t(k.y) * size_t(k.z) * 4) {}
    void put(int3 p, float4 v) { uint8_t* o = d.data() + 4 * (size_t(p.x) + size_t(n.x) * (size_t(p.y) + size_t(n.y) * size_t(p.z))); for (int i = 0; i < 4; ++i) o[i] = uint8_t(saturate(v.v[i]) * 255.0f + 0.5f); }
    float4 at(float3 u) const {
        const float x = clamp(u.x * float(n.x) - 0.5f, 0.0f, float(n.x - 1)), y = clamp(u.y * float(n.y) - 0.5f, 0.0f, float(n.y - 1)), z = clamp(u.z * float(n.z) - 0.5f, 0.0f, float(n.z - 1));
        const int i = min(int(x), n.x - 2), j = min(int(y), n.y - 2), k = min(int(z), n.z - 2);
        const float a = x - float(i), b = y - float(j), c = z - float(k);
        const size_t X = 4, Y = 4 * size_t(n.x), Z = Y * size_t(n.y); const uint8_t* o = d.data() + X * size_t(i) + Y * size_t(j) + Z * size_t(k);
        const auto g = [](const uint8_t* q) { return V4{float(q[0]), float(q[1]), float(q[2]), float(q[3])}; };
        const V4 l = (g(o) * (1 - a) + g(o + X) * a) * (1 - b) + (g(o + Y) * (1 - a) + g(o + Y + X) * a) * b;
        const V4 h = (g(o + Z) * (1 - a) + g(o + Z + X) * a) * (1 - b) + (g(o + Z + Y) * (1 - a) + g(o + Z + Y + X) * a) * b;
        return (l * (1 - c) + h * c) * (1.0f / 255.0f);
    }
};
