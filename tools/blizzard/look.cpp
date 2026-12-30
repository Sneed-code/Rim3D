// Draws a blizzard with the game's own look (Plugins/LiveGas/Shaders/Private/BlizzardLook.ush):
//   g++ -O3 -march=native -ffast-math -fopenmp -fsingle-precision-constant -std=c++20 tools/blizzard/look.cpp -o look
//   ./look view.txt out.rgba [depth.f32]     out: w x h x 4 floats, premultiplied; depth: metres along each ray, w x h floats
// view: w h | eye x y z | look x y z | lens (mm, 36 wide) | sun x y z | sunlight r g b | skylight r g b | steps, then the storm:
//   x y z radius high strong gather rime seconds seed
#include "../spellfx/hlsl.h"
#include "../../game/Plugins/LiveGas/Source/LiveGas/Public/CycloneNoise.h"

#include <cstdio>

static std::vector<float> Grain;
static float2 noiseAt(float3 q) {
    constexpr int N = CycloneNoise::Cells;
    const float x = frac(q.x) * N, y = frac(q.y) * N, z = frac(q.z) * N;
    const int i = int(x) % N, j = int(y) % N, k = int(z) % N;
    const float a = x - floor(x), b = y - floor(y), c = z - floor(z);
    float2 s;
    for (int e = 0; e < 8; ++e) {
        const float w = (e & 1 ? a : 1 - a) * (e & 2 ? b : 1 - b) * (e & 4 ? c : 1 - c);
        const float* o = &Grain[size_t(((i + (e & 1)) % N) + N * (((j + (e >> 1 & 1)) % N) + N * ((k + (e >> 2)) % N))) * 2];
        s = s + float2(o[0], o[1]) * w;
    }
    return s;
}
#define CY_ARGS
#define CY_PASS
#define CY_NOISE(q) noiseAt(q)
using std::log;
#include "../../game/Plugins/LiveGas/Shaders/Private/CycloneLook.ush"
#define CLOUD_PREVIEW
#include "../../game/Plugins/LiveGas/Shaders/Private/BlizzardLook.ush"

// The rime and the cloud's shade on a plate: ./look rime view.txt in out scan.   in: w x h x 17 floats: place, normal, place on what it grows on (for the
// ground the same), rime (under 0: the ground), base colour, picture, how much of the sun gets there. scan: 1024 x 1024 x 4 floats, snow's colour (mean 1), height.
static int rime(char** argv) {
    float v[29]; FILE* f = fopen(argv[2], "r"); if (!f) return 1;
    for (float& x : v) if (fscanf(f, "%f", &x) != 1) return 1;
    fclose(f);
    for (const uint8_t b : CycloneNoise::Make()) Grain.push_back(float(b) / 255.0f);
    const int w = int(v[0]), h = int(v[1]); std::vector<float> in(size_t(w) * h * 17), scan(1024 * 1024 * 4), out(size_t(w) * h * 3);
    f = fopen(argv[3], "rb"); if (!f || fread(in.data(), 4, in.size(), f) != in.size()) return 1; fclose(f);
    f = fopen(argv[5], "rb"); if (!f || fread(scan.data(), 4, scan.size(), f) != scan.size()) return 1; fclose(f);
    const float3 mid(v[19], v[20], v[21]), sun = normalize(float3(v[9], v[10], v[11])), sunlight(v[12], v[13], v[14]), sky(v[15], v[16], v[17]); const float radius = v[22], high = v[23], gather = v[25], all = v[26], seed = v[28];
    const auto snow = [&](float3 p, float3 n) {  // from the side it faces most, two metres a sheet
        const float ax = abs(n.x), ay = abs(n.y), az = abs(n.z); const float a = az >= ax && az >= ay ? p.x : ax > ay ? p.y : p.x, b = az >= ax && az >= ay ? p.y : p.z;
        const float s = frac(a / 1.6f) * 1024, t = frac(b / 1.6f) * 1024; const int i = int(s) & 1023, j = int(t) & 1023; const float fs = s - floor(s), ft = t - floor(t); float4 r;
        for (int e = 0; e < 4; ++e) { const float* q = &scan[size_t(((j + (e >> 1)) & 1023) * 1024 + ((i + (e & 1)) & 1023)) * 4]; r = r + float4(q[0], q[1], q[2], q[3]) * ((e & 1 ? fs : 1 - fs) * (e >> 1 ? ft : 1 - ft)); }
        return r; };
#pragma omp parallel for schedule(dynamic, 4)
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const size_t o = size_t(y) * w + x; const float* q = &in[o * 17]; const float3 P = float3(q[0], q[1], q[2]) - mid, N(q[3], q[4], q[5]), G(q[6], q[7], q[8]); const float3 base(q[10], q[11], q[12]), pic(q[13], q[14], q[15]);
        const float wide = length(float3(q[0] - v[2], q[1] - v[3], q[2] - v[4])) * 36.0f / v[8] / float(w);
        const bool ground = q[9] < 0; const float much = ground ? BlGroundRime(P, radius, all, seed) : q[9], drift = ground ? BlDrift(P, radius, seed) : 0.5f;
        const float2 left = BlShade(P, radius, high, gather, sun); const float facing = max(dot(N, sun), 0.0f), lit = q[16];
        // What of the picture is sun and what is sky.
        const float3 direct = sunlight * (facing * lit), whole = direct + sky; float3 c = pic * ((direct * left.x + sky * left.y) / whole);
        if (much > 0.001f && base.x + base.y + base.z > 0.0f) {
            const float4 s = snow(G, N); const float4 r = ground ? BlRime(G, N, much, drift, float3(s.x, s.y, s.z)) : BlBodyRime(G, N, much, wide); const float e = 0.006f;
            const auto hi = [&](float3 g) { return !ground ? 0.004f * BlBodyRime(g, N, much, wide).w : BlRimeHigh(g, N, much, drift, snow(g, N).w); };
            const float h0 = hi(G); float3 g = float3(hi(G + float3(e, 0, 0)) - h0, hi(G + float3(0, e, 0)) - h0, hi(G + float3(0, 0, e)) - h0) / e; g = g - N * dot(g, N); const float3 n = normalize(N - g * 1.2f);
            const float3 light = sunlight * (max(dot(n, sun), 0.0f) * lit * left.x) + sky * (left.y * (0.66f + 0.34f * n.z));
            // It hands light on inside itself: never quite dark on the side away from it.
            // On a body it gets the very light the body got, what the snow round it throws back too.
            const float got = (c.x + c.y + c.z) / std::max(0.12f, base.x + base.y + base.z), of = std::max(0.01f, (light.x + light.y + light.z) / 3.0f); const float3 own = ground ? light : lerp(light / of, float3(1.0f, 1.0f, 1.0f), 0.5f) * (got * (0.88f + 0.12f * n.z));
            c = lerp(c, float3(r.x, r.y, r.z) * own, r.w); }
        out[o * 3] = c.x; out[o * 3 + 1] = c.y; out[o * 3 + 2] = c.z; }
    f = fopen(argv[4], "wb"); if (!f) return 1; fwrite(out.data(), 4, out.size(), f); fclose(f); return 0;
}

int main(int argc, char** argv) {
    if (argc > 5 && argv[1][0] == 'r') return rime(argv);
    if (argc < 3) return 1;
    float v[29]; FILE* f = fopen(argv[1], "r"); if (!f) return 1;
    for (float& x : v) if (fscanf(f, "%f", &x) != 1) { fprintf(stderr, "a short view\n"); return 1; }
    fclose(f);
    for (const uint8_t b : CycloneNoise::Make()) Grain.push_back(float(b) / 255.0f);
    const int w = int(v[0]), h = int(v[1]); const float3 eye(v[2], v[3], v[4]), to(v[5], v[6], v[7]);
    std::vector<float> depth(size_t(w) * size_t(h), 5000.0f);
    if (argc > 3) { f = fopen(argv[3], "rb"); if (!f || fread(depth.data(), 4, depth.size(), f) != depth.size()) return 1; fclose(f); }
    const float3 F = normalize(to - eye), R = normalize(float3(F.y, -F.x, 0)), U = cross(R, F); const float k = 18.0f / v[8];
    const float3 mid(v[19], v[20], v[21]);
    std::vector<float4> out(size_t(w) * size_t(h));
#pragma omp parallel for schedule(dynamic, 4)
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const float a = ((float(x) + 0.5f) / float(w) * 2 - 1) * k, b = (1 - (float(y) + 0.5f) / float(h) * 2) * k * float(h) / float(w);
        const float3 way = normalize(F + R * a + U * b); const size_t o = size_t(y) * size_t(w) + size_t(x);
        const float jitter = frac(52.9829189f * frac(0.06711056f * float(x) + 0.00583715f * float(y)));
        out[o] = BlizzardLook(eye - mid, way, depth[o], v[22], v[23], v[24], v[25], v[26], v[27], v[28], v[18], jitter, 2 * k / float(w),
                              normalize(float3(v[9], v[10], v[11])), float3(v[12], v[13], v[14]), float3(v[15], v[16], v[17]));
    }
    f = fopen(argv[2], "wb"); if (!f) return 1; fwrite(out.data(), 16, out.size(), f); fclose(f);
}
