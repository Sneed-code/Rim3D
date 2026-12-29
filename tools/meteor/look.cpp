// Draws a falling meteor's trail and the earth it throws up with the game's own look (Plugins/LiveGas/Shaders/Private/MeteorLook.ush):
//   g++ -O3 -march=native -ffast-math -fopenmp -fsingle-precision-constant -std=c++20 tools/meteor/look.cpp -o look
//   ./look view.txt depth.f32 trail.rgba [earth.rgba]      out: w x h x 4 floats, premultiplied; depth: metres along each ray
// view, all in one row: w h | eye x y z | look x y z | lens (mm, 36 wide) | sun x y z | sunlight r g b | skylight r g b | dirt r g b | wind x y |
//   rock x y z | way x y z | speed size track since thin seed bright | hollow lean-x lean-y seconds since it struck (0: no earth) | firelight r g b | finer | reach of the burst, seconds since it (0: no smoke over the hollow); the smoke lies over all else, about where the rock struck
#include "../spellfx/hlsl.h"

#include <cstdio>

#define LG_ARGS
#define LOOK(u) float4()
#define MORE(u) float4()
using std::log;
using std::exp2;
using std::log2;
#include "../../game/Plugins/LiveGas/Shaders/Private/LiveGasLook.ush"
#define MT_OUT(t) t&
#include "../../game/Plugins/LiveGas/Shaders/Private/MeteorLook.ush"

int main(int argc, char** argv) {
    if (argc < 4) return 1;
    float v[45]; FILE* f = fopen(argv[1], "r"); if (!f) return 1;
    for (float& x : v) if (fscanf(f, "%f", &x) != 1) { fprintf(stderr, "a short view\n"); return 1; }
    fclose(f);
    const int W = int(v[0]), H = int(v[1]), S = int(v[42]); const size_t n = size_t(W) * size_t(H);
    std::vector<float> depth(n, 5000.0f); f = fopen(argv[2], "rb"); if (f) { if (fread(depth.data(), 4, n, f) != n) return 1; fclose(f); }
    auto V = [&](int i) { return float3(v[i], v[i + 1], v[i + 2]); };
    const float3 eye = V(2), F = normalize(V(5) - eye), R = normalize(float3(F.y, -F.x, 0)), U = cross(R, F), sun = normalize(V(9)), sunL = V(12), sky = V(15), dirt = V(18), wind(v[21], v[22], 0), rock = V(23), go = normalize(V(26));
    const float kx = 18.0f / v[8], ky = kx * float(H) / float(W);
    const float3 side = normalize(abs(go.z) > 0.95f ? cross(go, float3(1, 0, 0)) : cross(go, float3(0, 0, 1))), rise = cross(side, go);
    std::vector<float4> out(n), earth(n), pall(n);
#pragma omp parallel for schedule(dynamic, 4)
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        const size_t o = size_t(y) * size_t(W) + size_t(x); float4 sum, soil;
        for (int q = 0; q < S * S; ++q) {
            const float sx = float(x) + (float(q % S) + 0.5f) / float(S), sy = float(y) + (float(q / S) + 0.5f) / float(S);
            const float3 way = normalize(F + R * ((sx / float(W) * 2 - 1) * kx) + U * ((1 - sy / float(H) * 2) * ky));
            // Smoke is soft: one look a pixel is enough for it, the clods get S by S.
            const float j = frac(52.9829189f * frac(0.06711056f * float(x) + 0.00583715f * float(y)) + float(q) / float(S * S));  // the looks of one pixel fall between each other
            if (q == 0) sum = MeteorTrail(eye - rock, way, depth[o], go, side, rise, float3(0, 0, 1), v[29], v[30], v[31], v[32], v[33], v[34], wind, 48, j, v[35], sun, sunL, sky);
            if (q == 0 && v[44] > 0.0f) pall[o] = MeteorPall(eye - rock, way, depth[o], v[44], v[43], wind, v[34], 0.0f, 56, j, sun, sunL, sky, dirt);
            if (v[38] > 0.0f) {
                soil = soil + MeteorEarth(eye - rock, way, depth[o], v[38], v[36], float3(v[37], 0, 0), v[34], 72, j, sun, sunL, sky, dirt, V(39), 0.0f);
            }
        }
        out[o] = sum; earth[o] = soil / float(S * S);
    }
    // The smoke the burning lumps left where they flew ("x y z radius thick grey seed", the farthest first): round puffs that stay in the air.
    if (FILE* g = argc > 6 ? fopen(argv[6], "r") : nullptr) {
        float l[7];
        while (fscanf(g, "%f %f %f %f %f %f %f", l, l + 1, l + 2, l + 3, l + 4, l + 5, l + 6) == 7) {
            const float3 q = float3(l[0], l[1], l[2]) - eye; const float z = dot(q, F); if (z < 1.0f) continue;
            const float px = (dot(q, R) / (z * kx) * 0.5f + 0.5f) * float(W), py = (0.5f - dot(q, U) / (z * ky) * 0.5f) * float(H), pr = l[3] / (z * kx) * 0.5f * float(W), away = length(q);
            for (int y = std::max(0, int(py - pr)); y <= std::min(H - 1, int(py + pr)); ++y) for (int x = std::max(0, int(px - pr)); x <= std::min(W - 1, int(px + pr)); ++x) {
                const float u = (float(x) + 0.5f - px) / std::max(pr, 0.5f), w = (float(y) + 0.5f - py) / std::max(pr, 0.5f), rr = u * u + w * w; const size_t o = size_t(y) * size_t(W) + size_t(x); if (rr >= 1.0f || depth[o] < away) continue;
                const float a = l[4] * (1 - rr) * saturate(2.4f * (MtRough(float3(u * 1.6f + l[6] * 50.0f, w * 1.6f, l[6] * 90.0f)) - 0.30f)); const float3 c = float3(l[5], l[5], l[5]) * (sunL * (0.35f - 0.25f * w) + sky * 0.7f);
                out[o] = out[o] * (1 - a) + float4(c.x * a, c.y * a, c.z * a, a);
            }
        }
        fclose(g);
    }
    // The burning lumps: the same fire, small, behind each ("x y z dx dy dz speed half track", the farthest first).
    if (FILE* g = argc > 5 ? fopen(argv[5], "r") : nullptr) {
        float l[9];
        while (fscanf(g, "%f %f %f %f %f %f %f %f %f", l, l + 1, l + 2, l + 3, l + 4, l + 5, l + 6, l + 7, l + 8) == 9) {
            const float3 at(l[0], l[1], l[2]), to = normalize(float3(l[3], l[4], l[5]));
            const float3 aside = normalize(abs(to.z) > 0.95f ? cross(to, float3(1, 0, 0)) : cross(to, float3(0, 0, 1))), over = cross(aside, to);
#pragma omp parallel for schedule(dynamic, 4)
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                const size_t o = size_t(y) * size_t(W) + size_t(x);
                const float3 way = normalize(F + R * (((float(x) + 0.5f) / float(W) * 2 - 1) * kx) + U * ((1 - (float(y) + 0.5f) / float(H) * 2) * ky));
                const float4 c = MeteorTrail(eye - at, way, depth[o], to, aside, over, float3(0, 0, 1), l[6], l[7], l[8], 0.0f, 0.35f, frac(l[7] * 37.0f), wind, 32, frac(52.9829189f * frac(0.06711056f * float(x) + 0.00583715f * float(y))), v[35] * l[7], sun, sunL, sky);
                if (c.w > 0.0f || c.x > 0.0f) out[o] = out[o] * (1.0f - c.w) + c;
            }
        }
        fclose(g);
    }
    for (size_t o = 0; o < n; ++o) out[o] = out[o] * (1.0f - pall[o].w) + pall[o];
    for (int i = 3; i < argc && i < 5; ++i) { f = fopen(argv[i], "wb"); if (!f) return 1; fwrite((i == 3 ? out : earth).data(), 16, n, f); fclose(f); }
}
