// Draws a singularity with the game's own look (Plugins/LiveGas/Shaders/Private/SingularityLook.ush):
//   g++ -O3 -march=native -ffast-math -fopenmp -fsingle-precision-constant -std=c++20 tools/singularity/look.cpp -o look
//   ./look view.txt scene.rgb depth.f32 out.rgb     scene and out: w x h x 3 floats; depth: metres straight ahead, w x h floats
// view, all in one row: w h | eye x y z | look x y z | lens (mm, 36 wide) | sun x y z | sunlight r g b | skylight r g b | dirt r g b | middle x y z |
//   weight reach | axis x y z | spin strength clock seed heat dusty steps | the picture's own finer samples each way (1, 2)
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
inline float2 lerp(float2 a, float2 b, float t) { return a + (b - a) * t; }
static int W, H; static float3 Eye0, F, R, U; static float Kx, Ky; static std::vector<float> Depth, Scene;
static float3 screenOf(float3 p) { const float3 d = p - Eye0; const float z = dot(d, F), w = max(abs(z), 0.0001f); return float3(0.5f + 0.5f * dot(d, R) / w / Kx, 0.5f - 0.5f * dot(d, U) / w / Ky, z); }
static float depthOf(float2 uv) { return Depth[size_t(clamp(int(uv.y * float(H)), 0, H - 1)) * size_t(W) + size_t(clamp(int(uv.x * float(W)), 0, W - 1))]; }
#define SG_ARGS
#define SG_PASS
#define SG_NOISE(q) noiseAt(q)
#define SG_SCREEN(p) screenOf(p)
#define SG_DEPTH(uv) depthOf(uv)
using std::log;
#include "../../game/Plugins/LiveGas/Shaders/Private/SingularityLook.ush"

static float3 sceneAt(float2 uv) {
    const float x = clamp(uv.x * float(W) - 0.5f, 0.0f, float(W - 1)), y = clamp(uv.y * float(H) - 0.5f, 0.0f, float(H - 1));
    const int i = min(int(x), W - 2), j = min(int(y), H - 2); const float a = x - float(i), b = y - float(j); float3 s;
    for (int e = 0; e < 4; ++e) { const float w = (e & 1 ? a : 1 - a) * (e & 2 ? b : 1 - b); const float* o = &Scene[(size_t(j + (e >> 1)) * size_t(W) + size_t(i + (e & 1))) * 3]; s += float3(o[0], o[1], o[2]) * w; }
    return s;
}

int main(int argc, char** argv) {
    if (argc < 5) return 1;
    float v[37]; FILE* f = fopen(argv[1], "r"); if (!f) return 1;
    for (float& x : v) if (fscanf(f, "%f", &x) != 1) { fprintf(stderr, "a short view\n"); return 1; }
    fclose(f);
    for (const uint8_t b : CycloneNoise::Make()) Grain.push_back(float(b) / 255.0f);
    W = int(v[0]); H = int(v[1]); const size_t n = size_t(W) * size_t(H); Depth.resize(n); Scene.resize(n * 3);
    f = fopen(argv[2], "rb"); if (!f || fread(Scene.data(), 4, n * 3, f) != n * 3) return 1; fclose(f);
    f = fopen(argv[3], "rb"); if (!f || fread(Depth.data(), 4, n, f) != n) return 1; fclose(f);
    const float3 mid(v[21], v[22], v[23]), eye(v[2], v[3], v[4]), to(v[5], v[6], v[7]);
    F = normalize(to - eye); R = normalize(float3(F.y, -F.x, 0)); U = cross(R, F); Kx = 18.0f / v[8]; Ky = Kx * float(H) / float(W); Eye0 = eye - mid;
    const int S = int(v[36]); std::vector<float> out(n * 3);
#pragma omp parallel for schedule(dynamic, 4)
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        const size_t o = size_t(y) * size_t(W) + size_t(x); float3 c;
        for (int q = 0; q < S * S; ++q) {
            const float sx = float(x) + (float(q % S) + 0.5f) / float(S), sy = float(y) + (float(q / S) + 0.5f) / float(S);
            const float3 ray = F + R * ((sx / float(W) * 2 - 1) * Kx) + U * ((1 - sy / float(H) * 2) * Ky); const float l = length(ray); const float3 way = ray / l;
            const float jitter = frac(52.9829189f * frac(0.06711056f * sx * float(S) + 0.00583715f * sy * float(S)));
            const SgSeen s = SingularityLook(Eye0, way, F, Depth[o] * l, v[24], v[25], normalize(float3(v[26], v[27], v[28])), v[29], v[30], v[31], v[32], v[33], v[34], v[35], jitter,
                                             normalize(float3(v[9], v[10], v[11])), float3(v[12], v[13], v[14]), float3(v[15], v[16], v[17]), float3(v[18], v[19], v[20]));
            const float3 plain = float3(Scene[o * 3], Scene[o * 3 + 1], Scene[o * 3 + 2]);
            c += lerp(plain, sceneAt(s.Behind), s.Bent) * (1 - s.Look.w) + float3(s.Look.x, s.Look.y, s.Look.z);
        }
        c = c / float(S * S); out[o * 3] = c.x; out[o * 3 + 1] = c.y; out[o * 3 + 2] = c.z;
    }
    f = fopen(argv[4], "wb"); if (!f) return 1; fwrite(out.data(), 4, out.size(), f); fclose(f);
}
