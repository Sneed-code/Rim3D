// Draws a falling meteor's trail and the earth it throws up with the game's own look (Plugins/LiveGas/Shaders/Private/MeteorLook.ush):
//   g++ -O3 -march=native -ffast-math -fopenmp -fsingle-precision-constant -std=c++20 tools/meteor/look.cpp -o look
//   ./look view.txt depth.f32 trail.rgba [earth.rgba]      out: w x h x 4 floats, premultiplied; depth: metres along each ray
// view, all in one row: w h | eye x y z | look x y z | lens (mm, 36 wide) | sun x y z | sunlight r g b | skylight r g b | dirt r g b | wind x y |
//   rock x y z | way x y z | speed size track since thin seed bright | hollow lean-x lean-y seconds since it struck (0: no earth) | firelight r g b | finer
#include "../spellfx/hlsl.h"

#include <cstdio>

#define LG_ARGS
#define LOOK(u) float4()
#define MORE(u) float4()
using std::log;
#include "../../game/Plugins/LiveGas/Shaders/Private/LiveGasLook.ush"
#define MT_OUT(t) t&
#include "../../game/Plugins/LiveGas/Shaders/Private/MeteorLook.ush"

int main(int argc, char** argv) {
    if (argc < 4) return 1;
    float v[43]; FILE* f = fopen(argv[1], "r"); if (!f) return 1;
    for (float& x : v) if (fscanf(f, "%f", &x) != 1) { fprintf(stderr, "a short view\n"); return 1; }
    fclose(f);
    const int W = int(v[0]), H = int(v[1]), S = int(v[42]); const size_t n = size_t(W) * size_t(H);
    std::vector<float> depth(n, 5000.0f); f = fopen(argv[2], "rb"); if (f) { if (fread(depth.data(), 4, n, f) != n) return 1; fclose(f); }
    auto V = [&](int i) { return float3(v[i], v[i + 1], v[i + 2]); };
    const float3 eye = V(2), F = normalize(V(5) - eye), R = normalize(float3(F.y, -F.x, 0)), U = cross(R, F), sun = normalize(V(9)), sunL = V(12), sky = V(15), dirt = V(18), wind(v[21], v[22], 0), rock = V(23), go = normalize(V(26));
    const float kx = 18.0f / v[8], ky = kx * float(H) / float(W);
    const float3 side = normalize(abs(go.z) > 0.95f ? cross(go, float3(1, 0, 0)) : cross(go, float3(0, 0, 1))), rise = cross(side, go);
    std::vector<float4> out(n), earth(n);
#pragma omp parallel for schedule(dynamic, 4)
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        const size_t o = size_t(y) * size_t(W) + size_t(x); float4 sum, soil;
        for (int q = 0; q < S * S; ++q) {
            const float sx = float(x) + (float(q % S) + 0.5f) / float(S), sy = float(y) + (float(q / S) + 0.5f) / float(S);
            const float3 way = normalize(F + R * ((sx / float(W) * 2 - 1) * kx) + U * ((1 - sy / float(H) * 2) * ky));
            const float j = frac(52.9829189f * frac(0.06711056f * sx * float(S) + 0.00583715f * sy * float(S)));
            sum = sum + MeteorTrail(eye - rock, way, depth[o], go, side, rise, float3(0, 0, 1), v[29], v[30], v[31], v[32], v[33], v[34], wind, 48, j, v[35], sun, sunL, sky);
            if (v[38] > 0.0f) {
                soil = soil + MeteorEarth(eye - rock, way, depth[o], v[38], v[36], float3(v[37], 0, 0), v[34], 72, j, sun, sunL, sky, dirt, V(39), 0.0f);
            }
        }
        out[o] = sum / float(S * S); earth[o] = soil / float(S * S);
    }
    for (int i = 3; i < argc && i < 5; ++i) { f = fopen(argv[i], "wb"); if (!f) return 1; fwrite((i == 3 ? out : earth).data(), 16, n, f); fclose(f); }
}
