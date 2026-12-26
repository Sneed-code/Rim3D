// Draws what a spell leaves along its way with the game's own look (Plugins/LiveGas/Shaders/Private/SpellStreak.ush):
//   g++ -O3 -march=native -ffast-math -fopenmp -fsingle-precision-constant -std=c++20 tools/spellfx/streak.cpp -o streak
//   ./streak view.txt out.rgba [depth.f32]     out: w x h x 4 floats, premultiplied; depth: metres along each ray, w x h floats
// view: w h | eye x y z | look x y z | lens (mm, 36 wide) | sunlight r g b | skylight r g b, all in one row; then a row for each stretch, the farthest first:
//   ax ay az bx by bz | head (m) tail (s) pace (m/s) room (m) kind seed strong
#include "hlsl.h"

#include <cstdio>

#define SS_OUT(t) t&
#define LG_ARGS
#define LOOK(u) float4()
#define MORE(u) float4()
#include "../../game/Plugins/LiveGas/Shaders/Private/LiveGasLook.ush"
#include "../../game/Plugins/LiveGas/Shaders/Private/SpellStreak.ush"

int main(int argc, char** argv) {
    if (argc < 3) return 1;
    float v[15]; FILE* f = fopen(argv[1], "r"); if (!f) return 1;
    for (float& x : v) if (fscanf(f, "%f", &x) != 1) return 1;
    struct One { float k[13]; };
    std::vector<One> all;
    for (One o; fscanf(f, "%f", o.k) == 1;) { for (int i = 1; i < 13; ++i) if (fscanf(f, "%f", o.k + i) != 1) return 1; all.push_back(o); }
    fclose(f);
    const int w = int(v[0]), h = int(v[1]); const float3 eye(v[2], v[3], v[4]), to(v[5], v[6], v[7]);
    std::vector<float> depth(size_t(w) * size_t(h), 1000.0f);
    if (argc > 3) { f = fopen(argv[3], "rb"); if (!f || fread(depth.data(), 4, depth.size(), f) != depth.size()) return 1; fclose(f); }
    const float3 F = normalize(to - eye), R = normalize(float3(F.y, -F.x, 0)), U = cross(R, F); const float k = 18.0f / v[8];
    std::vector<float4> out(size_t(w) * size_t(h));
#pragma omp parallel for schedule(dynamic, 4)
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const float a = ((float(x) + 0.5f) / float(w) * 2 - 1) * k, b = (1 - (float(y) + 0.5f) / float(h) * 2) * k * float(h) / float(w);
        const float3 way = normalize(F + R * a + U * b); const size_t o = size_t(y) * size_t(w) + size_t(x);
        for (const One& s : all) {
            const float3 from(s.k[0], s.k[1], s.k[2]), on = float3(s.k[3], s.k[4], s.k[5]) - from; const float far1 = length(on);
            const float4 c = SpellStreak(eye - from, way, depth[o], on / far1, far1, s.k[6], s.k[7], s.k[8], s.k[9], s.k[10], s.k[11], s.k[12], 48.0f, float3(v[9], v[10], v[11]), float3(v[12], v[13], v[14]));
            const float left = 1 - c.w; out[o] = float4(out[o].x * left + c.x, out[o].y * left + c.y, out[o].z * left + c.z, out[o].w * left + c.w);
        }
    }
    f = fopen(argv[2], "wb"); if (!f) return 1; fwrite(out.data(), 16, out.size(), f); fclose(f);
}
