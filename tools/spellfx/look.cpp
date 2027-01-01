// Draws frames of tools/spellfx/live.cpp with the game's own look (LiveGasLook.ush):
//   g++ -O3 -march=native -ffast-math -fopenmp -fsingle-precision-constant -std=c++20 tools/spellfx/look.cpp -o look -lz
//   ./look view.txt frame.liv out.rgba [depth.f32]     out: w x h x 4 floats, premultiplied; depth: metres along each ray, w x h floats
// view: w h | eye x y z | look x y z | lens (mm, 36 wide) | sooty bright | sun x y z | sunlight r g b | skylight r g b, all in one row; then, if not
// 4.5 and still air: reach | wind x y; for icy wind then the way it blows x y z; for ink 0 0 0 and 1 for its owner's eyes, 0 for others'.
#include "hlsl.h"
#include "../../game/Plugins/LiveGas/Source/LiveGas/Public/LiveGasPlan.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <zlib.h>

static Volume Look(128), More(128);
static float4 tapU(const Volume& v, float3 u) { return v.tap(float3(u.x * float(v.n.x), u.y * float(v.n.y), u.z * float(v.n.z)) - float3(0.5f, 0.5f, 0.5f)); }
#define LG_ARGS
#define LOOK(u) tapU(Look, u)
#define MORE(u) tapU(More, u)
#include "../../game/Plugins/LiveGas/Shaders/Private/LiveGasLook.ush"

int main(int argc, char** argv) {
    if (argc < 4) return 1;
    float v[20]; FILE* f = fopen(argv[1], "r"); if (!f) return 1;
    for (float& x : v) if (fscanf(f, "%f", &x) != 1) return 1;
    float reach = 4.5f, windX = 0, windY = 0; if (fscanf(f, "%f %f %f", &reach, &windX, &windY) < 1 || reach < 0.1f) reach = 4.5f;
    float cx = 0, cy = 0, cz = 0; const bool cold = fscanf(f, "%f %f %f", &cx, &cy, &cz) == 3; float see = 0; const bool ink = cold && fscanf(f, "%f", &see) == 1; fclose(f);
    const int w = int(v[0]), h = int(v[1]); const float3 eye(v[2], v[3], v[4]), to(v[5], v[6], v[7]);
    f = fopen(argv[2], "rb"); if (!f) return 1;
    char magic[4]; int n; float head[5]; if (fread(magic, 1, 4, f) != 4 || fread(&n, 4, 1, f) != 1 || fread(head, 4, 5, f) != 5 || n != 128) return 1;
    std::vector<uint8_t> packed(64u << 20); packed.resize(fread(packed.data(), 1, packed.size(), f)); fclose(f);
    const bool flat = magic[3] == '2'; float also[4] = {}; if (flat) { std::memmove(also, packed.data(), 16); packed.erase(packed.begin(), packed.begin() + 16); Look = Volume(int3(256, 256, 32)); More = Volume(int3(256, 256, 32)); }
    const size_t c = size_t(n) * size_t(n) * size_t(n); std::vector<uint8_t> raw(c * 6 + 131072); uLongf m = uLongf(raw.size()); if (uncompress(raw.data(), &m, packed.data(), uLong(packed.size())) != Z_OK) return 1;
    for (size_t i = 0; i < c; ++i) { const uint8_t* a = &raw[i * 4]; Look.d[i] = float4(a[0], a[1], a[2], a[3]) / 255.0f; const uint8_t* b = &raw[c * 4 + i * 2]; More.d[i] = float4(b[0], b[1], 0, 0) / 255.0f; if (flat) { const uint8_t* q = &raw[c * 6 + (i % 65536) * 2]; More.d[i].z = float(q[0] + 256 * q[1]) / 65535.0f; } }
    std::vector<float> depth(size_t(w) * size_t(h), 1000.0f);
    if (argc > 4) { f = fopen(argv[4], "rb"); if (!f || fread(depth.data(), 4, depth.size(), f) != depth.size()) return 1; fclose(f); }
    const float3 F = normalize(to - eye), R = normalize(float3(F.y, -F.x, 0)), U(R.y * F.z - R.z * F.y, R.z * F.x - R.x * F.z, R.x * F.y - R.y * F.x); const float k = 18.0f / v[8];
    LiveGasPlan::FVeil veil = LiveGasPlan::VeilAt(head[4], reach, windX, windY); float grain = LiveGasPlan::GrainOf(reach);
    if (const char* driven = std::getenv("FLAME")) { const float wide = head[3] * 128.0f; veil = {head[0] + wide / 2, head[1] + wide / 2, 0.5f * wide, wide}; grain = LiveGasPlan::Flame::GrainOf(reach, driven[0] == 'r'); }  // FLAME=ring or breath
    std::vector<float4> out(size_t(w) * size_t(h));
#pragma omp parallel for schedule(dynamic, 4)
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const float a = ((float(x) + 0.5f) / float(w) * 2 - 1) * k, b = (1 - (float(y) + 0.5f) / float(h) * 2) * k * float(h) / float(w);
        const float3 way = normalize(F + R * a + U * b); const size_t o = size_t(y) * size_t(w) + size_t(x);
        float stop = depth[o]; if (way.z < 0 && !flat) stop = min(stop, (eye.z - 0.01f) / -way.z);
        if (const char* q = std::getenv("GLOOM")) { float hx = 0, hy = 0, hz = 0; std::sscanf(q, "%f,%f,%f", &hx, &hy, &hz); out[o] = LiveGloom(eye, way, stop, float3(head[0], head[1], head[2]), head[3] * 128.0f, float3(hx, hy, hz), reach, head[4], 110.0f, normalize(float3(v[11], v[12], v[13])), float3(v[14], v[15], v[16]), float3(v[17], v[18], v[19])); continue; }  // GLOOM=x,y,z: where a shadowbolt broke
        if (const char* q = std::getenv("NOVA")) { namespace M = LiveGasPlan::Nova; const float speed = std::strtof(q, nullptr); out[o] = LiveNova(eye, way, stop, float3(head[0], head[1], head[2]), head[3] * 256.0f, head[3] * 32.0f, also[0], also[1], M::FrontAt(head[4], reach, speed), M::RushAt(head[4], reach, speed), 3.0f, head[4], 110.0f, normalize(float3(v[11], v[12], v[13])), float3(v[14], v[15], v[16]), float3(v[17], v[18], v[19])); continue; }  // NOVA=its speed
        if (flat) { namespace M = LiveGasPlan::Miasma; out[o] = LiveMiasma(eye, way, stop, float3(head[0], head[1], head[2]), head[3] * 256.0f, head[3] * 32.0f, also[0], also[1], also[2], also[3], M::Grain, head[4], 110.0f, normalize(float3(v[11], v[12], v[13])), float3(v[14], v[15], v[16]), float3(v[17], v[18], v[19]), float3(0.40f, 0.21f, 0.95f)); continue; }
        if (ink) { out[o] = LiveInk(eye, way, stop, float3(head[0], head[1], head[2]), head[3] * 128.0f, LiveGasPlan::Ink::GrainOf(reach), head[4], 120.0f, see, 0.0f, normalize(float3(v[11], v[12], v[13])), float3(v[14], v[15], v[16]), float3(v[17], v[18], v[19])); continue; }
        if (cold) { namespace C = LiveGasPlan::Cold; out[o] = LiveCold(eye, way, stop, float3(head[0], head[1], head[2]), head[3] * 128.0f, float3(cx, cy, cz), C::GoneAt(head[4]), C::RushAt(head[4]), C::GrainOf(reach), head[4], 110.0f, normalize(float3(v[11], v[12], v[13])), float3(v[14], v[15], v[16]), float3(v[17], v[18], v[19])); continue; }
        out[o] = LiveGas(eye, way, stop, float3(head[0], head[1], head[2]), head[3] * 128.0f, float4(veil.MidX, veil.MidY, veil.Rim, veil.Top), grain, head[4], 110.0f, v[9], v[10], normalize(float3(v[11], v[12], v[13])), float3(v[14], v[15], v[16]), float3(v[17], v[18], v[19]), float3(0.07f, 0.068f, 0.066f), float3(0.42f, 0.33f, 0.24f));
    }
    f = fopen(argv[3], "wb"); if (!f) return 1; fwrite(out.data(), 16, out.size(), f); fclose(f);
}
