// The belt field's own shader (BeltFieldShader.hlsl) on the processor, for pictures: colours for look.py's shell mesh.
// g++ -O2 -shared -fPIC -std=c++20 -I<game/Source/Rim3DEditor> field.cpp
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
float3 operator+(float3 a, float b) { return {a.x + b, a.y + b, a.z + b}; }
float dot(float3 a, float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float length(float3 a) { return std::sqrt(dot(a, a)); }
float saturate(float a) { return std::clamp(a, 0.0f, 1.0f); }
float frac(float a) { return a - std::floor(a); }
float3 floor(float3 a) { return {std::floor(a.x), std::floor(a.y), std::floor(a.z)}; }
float step(float e, float x) { return x >= e ? 1.0f : 0.0f; }
float smoothstep(float a, float b, float x) { const float t = saturate((x - a) / (b - a)); return t * t * (3 - 2 * t); }
float3 lerp(float3 a, float3 b, float t) { return a + (b - a) * t; }
using std::abs, std::exp, std::max, std::min, std::pow, std::sin;

float3 field(float3 P, float3 N, float3 V, float T, float4 HitA, float4 HitB, float4 Life, float Belt, float Gain) {
#include "field_shader.inc"  // the .hlsl with its numbers written 1.0f (look.py makes it)
}
}  // namespace

extern "C" void belt_field(const float* p, const float* n, const float* v, int count, float t, const float* hits, const float* life, float belt, float gain, float* out) {
    for (int i = 0; i < count; ++i) {
        const float3 c = field({p[i * 3], p[i * 3 + 1], p[i * 3 + 2]}, {n[i * 3], n[i * 3 + 1], n[i * 3 + 2]}, {v[i * 3], v[i * 3 + 1], v[i * 3 + 2]}, t,
                               {hits[0], hits[1], hits[2], hits[3]}, {hits[4], hits[5], hits[6], hits[7]}, {life[0], life[1], life[2], life[3]}, belt, gain);
        out[i * 3] = c.x; out[i * 3 + 1] = c.y; out[i * 3 + 2] = c.z;
    }
}
