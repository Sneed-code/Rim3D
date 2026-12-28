// Draws a twister or a cyclone with the game's own look (Plugins/LiveGas/Shaders/Private/CycloneLook.ush):
//   g++ -O3 -march=native -ffast-math -fopenmp -fsingle-precision-constant -std=c++20 tools/cyclone/look.cpp -o look
//   ./look view.txt out.rgba [depth.f32]     out: w x h x 4 floats, premultiplied; depth: metres along each ray, w x h floats
// view: w h | eye x y z | look x y z | lens (mm, 36 wide) | sun x y z | sunlight r g b | skylight r g b | dirt r g b | steps, all in one row; then the storm:
//   x y z core outer peak spin strength seconds wide top seed dry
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

int main(int argc, char** argv) {
    if (argc < 3) return 1;
    float v[35]; FILE* f = fopen(argv[1], "r"); if (!f) return 1;
    for (float& x : v) if (fscanf(f, "%f", &x) != 1) { fprintf(stderr, "a short view\n"); return 1; }
    fclose(f);
    for (const uint8_t b : CycloneNoise::Make()) Grain.push_back(float(b) / 255.0f);
    const int w = int(v[0]), h = int(v[1]); const float3 eye(v[2], v[3], v[4]), to(v[5], v[6], v[7]);
    std::vector<float> depth(size_t(w) * size_t(h), 5000.0f);
    if (argc > 3) { f = fopen(argv[3], "rb"); if (!f || fread(depth.data(), 4, depth.size(), f) != depth.size()) return 1; fclose(f); }
    const float3 F = normalize(to - eye), R = normalize(float3(F.y, -F.x, 0)), U = cross(R, F); const float k = 18.0f / v[8];
    const float3 mid(v[22], v[23], v[24]);
    std::vector<float4> out(size_t(w) * size_t(h));
#pragma omp parallel for schedule(dynamic, 4)
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const float a = ((float(x) + 0.5f) / float(w) * 2 - 1) * k, b = (1 - (float(y) + 0.5f) / float(h) * 2) * k * float(h) / float(w);
        const float3 way = normalize(F + R * a + U * b); const size_t o = size_t(y) * size_t(w) + size_t(x);
        const float jitter = frac(52.9829189f * frac(0.06711056f * float(x) + 0.00583715f * float(y)));
        out[o] = CycloneLook(eye - mid, way, depth[o], v[25], v[26], v[27], v[28], v[29], v[30], v[31], v[32], v[33], v[34], v[21], jitter,
                             normalize(float3(v[9], v[10], v[11])), float3(v[12], v[13], v[14]), float3(v[15], v[16], v[17]), float3(v[18], v[19], v[20]));
    }
    f = fopen(argv[2], "wb"); if (!f) return 1; fwrite(out.data(), 16, out.size(), f); fclose(f);
}
