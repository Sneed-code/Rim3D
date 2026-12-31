// The force field's own shader (FieldBubbleShader.hlsl) on the processor, for films (film.py makes field_shader.inc of it).
// g++ -O2 -fopenmp -shared -fPIC -std=c++20 -I<where field_shader.inc is> shader.cpp
#include <algorithm>
#include <cmath>

namespace {
struct float3 {
    float x, y, z;
    float3(float a, float b, float c) : x(a), y(b), z(c) {}
};
struct float4 {
    float x, y, z, w;
};
float3 operator+(float3 a, float3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
float3 operator-(float3 a, float3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float3 operator*(float3 a, float b) { return {a.x * b, a.y * b, a.z * b}; }
float3 floor(float3 a) { return {std::floor(a.x), std::floor(a.y), std::floor(a.z)}; }
float dot(float3 a, float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float3 cross(float3 a, float3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float length(float3 a) { return std::sqrt(dot(a, a)); }
float3 normalize(float3 a) { return a * (1.0f / length(a)); }
float clamp(float a, float lo, float hi) { return std::clamp(a, lo, hi); }
float saturate(float a) { return std::clamp(a, 0.0f, 1.0f); }
float frac(float a) { return a - std::floor(a); }
float step(float e, float x) { return x >= e ? 1.0f : 0.0f; }
float smoothstep(float a, float b, float x) { const float t = saturate((x - a) / (b - a)); return t * t * (3 - 2 * t); }
float3 lerp(float3 a, float3 b, float t) { return a + (b - a) * t; }
using std::abs, std::acos, std::asin, std::atan2, std::cos, std::exp, std::floor, std::log, std::max, std::min, std::pow, std::sin, std::sqrt;

float3 field(float3 D, float Facing, float Radius, float Px, float T, float4 HitA, float4 HitB, float4 HitC, float4 HitD, float4 Life, float On, float3 Tint, float Gain, float4 Front) {
#include "field_shader.inc"
}
}  // namespace

extern "C" void field_bubble(const float* d, const float* facing, const float* px, int count, float radius, float t, const float* hits, const float* life, float on, const float* tint,
                             float gain, float* out, const float* front) {
    const float4 wall = front != nullptr ? float4{front[0], front[1], front[2], front[3]} : float4{1.0f, 0.0f, 0.0f, -2.0f};
    const float4* h = reinterpret_cast<const float4*>(hits);
#pragma omp parallel for schedule(dynamic, 4096)
    for (int i = 0; i < count; ++i) {
        const float3 c = field({d[i * 3], d[i * 3 + 1], d[i * 3 + 2]}, facing[i], radius, px[i], t, h[0], h[1], h[2], h[3], {life[0], life[1], life[2], life[3]}, on,
                               {tint[0], tint[1], tint[2]}, gain, wall);
        out[i * 3] = c.x;
        out[i * 3 + 1] = c.y;
        out[i * 3 + 2] = c.z;
    }
}
