// The ground a meteor breaks up, as the game makes it (ColonySim/MeteorGround.h) and paints it (MeteorLook.ush: MeteorSoil, MeteorEmbers), for film.py:
//   g++ -O3 -march=native -ffast-math -fopenmp -fsingle-precision-constant -std=c++20 -I game/Plugins/ColonySim/Source/ColonySim/Public tools/meteor/ground.cpp -o ground
//   ./ground <film_sim's out> <scan.f32> <scan side> <scan metres> <out folder> [seconds since the strike[:share of the soot left] ...]
// scan: a soil picture, side x side x rgb floats, linear. Out: skin.bin (int corners, int triangles, corners as 6 floats, triangles as 3 ints),
// soil_<n>.hdr and glow_<n>.hdr for each of the seconds, over 4 x the hollow's radius each way.
#include "../spellfx/hlsl.h"

#include "ColonySim/MeteorGround.h"

#include <cstdio>
#include <cstring>
#include <string>

#define LG_ARGS
#define LOOK(u) float4()
#define MORE(u) float4()
using std::log;
using std::exp2;
using std::log2;
#include "../../game/Plugins/LiveGas/Shaders/Private/LiveGasLook.ush"
#define MT_OUT(t) t&
#include "../../game/Plugins/LiveGas/Shaders/Private/MeteorLook.ush"

static void hdr(const std::string& name, const std::vector<float3>& c, int side) {
    FILE* f = fopen(name.c_str(), "wb");
    fprintf(f, "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y %d +X %d\n", side, side);
    std::vector<unsigned char> row(size_t(side) * 4);
    for (int y = side - 1; y >= 0; --y) {
        for (int x = 0; x < side; ++x) {
            const float3 q = c[size_t(y) * size_t(side) + size_t(x)];
            const float m = std::max({q.x, q.y, q.z}); unsigned char* o = &row[size_t(x) * 4]; int e = 0;
            if (m < 1e-9f) { memset(o, 0, 4); continue; }
            const float k = std::frexp(m, &e) * 256.0f / m;
            o[0] = (unsigned char)(q.x * k); o[1] = (unsigned char)(q.y * k); o[2] = (unsigned char)(q.z * k); o[3] = (unsigned char)(e + 128);
        }
        fwrite(row.data(), 1, row.size(), f);
    }
    fclose(f);
}

int main(int argc, char** argv) {
    if (argc < 6) return 1;
    using namespace colony;
    MeteorScar s; s.seed = 11; FILE* f = fopen(argv[1], "r"); char line[4096]; std::vector<float> land; float x0 = 0, y0 = 0, st = 1; int n = 0;
    while (f && fscanf(f, "%4095s", line) == 1) {
        if (!strcmp(line, "land")) { if (fscanf(f, "%f %f %f %d", &x0, &y0, &st, &n) != 4) return 1; land.assign(size_t(n) * size_t(n), 0.0f); for (float& h : land) if (fscanf(f, "%f", &h) != 1) return 1; }
        else if (!strcmp(line, "rock")) { float r[11]; for (float& q : r) if (fscanf(f, "%f", &q) != 1) return 1; if (r[10] >= 0) { s.x = r[0]; s.y = r[1]; s.dirX = r[3]; s.dirY = r[4]; s.radius = 4.4f * std::cbrt(std::min(1.0f, std::pow(r[7] / 1.2f, 3.0f))); } }
        else if (!fgets(line, sizeof line, f)) break;
    }
    const auto height = [&](float x, float y) {
        const float u = std::clamp((x - x0) / st, 0.0f, float(n) - 1.01f), v = std::clamp((y - y0) / st, 0.0f, float(n) - 1.01f); const int i = int(u), j = int(v); const float a = u - float(i), b = v - float(j);
        const auto h = [&](int p, int q) { return land[size_t(q) * size_t(n) + size_t(p)]; };
        return (h(i, j) * (1 - a) + h(i + 1, j) * a) * (1 - b) + (h(i, j + 1) * (1 - a) + h(i + 1, j + 1) * a) * b;
    };
    const float grain = 0.06f; const std::string out = argv[5];
    const meteor::BrokenSkin skin = meteor::brokenSkin(s, grain, height, [](float, float) { return true; });
    FILE* g = fopen((out + "/skin.bin").c_str(), "wb"); const int cn = int(skin.corners.size()), tn = int(skin.triangles.size() / 3); fwrite(&cn, 4, 1, g); fwrite(&tn, 4, 1, g);
    for (const auto& c : skin.corners) { const float q[6] = {c.x, c.y, c.z, c.nx, c.ny, c.nz}; fwrite(q, 4, 6, g); }
    fwrite(skin.triangles.data(), 4, skin.triangles.size(), g); fclose(g);
    printf("%.3f %.3f %.3f corners %d triangles %d\n", s.x, s.y, s.radius, cn, tn);
    const int side = atoi(argv[3]); const float metres = strtof(argv[4], nullptr); std::vector<float> scan(size_t(side) * size_t(side) * 3); g = fopen(argv[2], "rb"); if (!g || fread(scan.data(), 4, scan.size(), g) != scan.size()) return 1; fclose(g);
    double mean = 0; for (size_t i = 0; i < scan.size(); i += 3) mean += .2126 * scan[i] + .7152 * scan[i + 1] + .0722 * scan[i + 2]; mean /= double(scan.size() / 3);
    // What the corners know, between them as the graphics card has it: no finer than the skin itself.
    const float reach = meteor::brokenReach(s); const int m = int(2 * reach / grain) + 2; std::vector<meteor::Broken> all(size_t(m) * size_t(m));
#pragma omp parallel for
    for (int j = 0; j < m; ++j) for (int i = 0; i < m; ++i) all[size_t(j) * size_t(m) + size_t(i)] = meteor::broken(s, s.x - reach + grain * float(i), s.y - reach + grain * float(j));
    const int W = 1600; std::vector<float3> soil(size_t(W) * size_t(W)), glow(soil.size());
    for (int k = 6; k < argc; ++k) {
        const float since = strtof(argv[k], nullptr); const char* colon = strchr(argv[k], ':'); const float black = colon ? strtof(colon + 1, nullptr) : 1.0f;
#pragma omp parallel for schedule(dynamic, 8)
        for (int y = 0; y < W; ++y) for (int x = 0; x < W; ++x) {
            const float px = 2 * reach * (float(x) + .5f) / float(W), py = 2 * reach * (float(y) + .5f) / float(W); const float u = px / grain, v = py / grain; const int i = int(u), j = int(v); const float a = u - float(i), b = v - float(j);
            const auto mix = [&](float meteor::Broken::*q) { const auto h = [&](int p, int r) { return all[size_t(r) * size_t(m) + size_t(p)].*q; }; return (h(i, j) * (1 - a) + h(i + 1, j) * a) * (1 - b) + (h(i, j + 1) * (1 - a) + h(i + 1, j + 1) * a) * b; };
            const float wx = s.x - reach + px, wy = s.y - reach + py; const int tx = int(frac(wx / metres) * float(side)) % side, ty = int(frac(wy / metres) * float(side)) % side; const float* t = &scan[(size_t(ty) * size_t(side) + size_t(tx)) * 3];
            const float3 p(px - reach, py - reach, 0.0f); const float3 up(0, 0, 1); const size_t o = size_t(y) * size_t(W) + size_t(x);
            soil[o] = MeteorSoil(float3(t[0], t[1], t[2]), float(mean), p, up, mix(&meteor::Broken::burnt), mix(&meteor::Broken::crust), mix(&meteor::Broken::deep), float3(0.20f, 0.145f, 0.10f), black);
            glow[o] = MeteorEmbers(p, mix(&meteor::Broken::skin), mix(&meteor::Broken::crack), since);
        }
        char name[64]; snprintf(name, sizeof name, "/soil_%03d.hdr", k - 6); hdr(out + name, soil, W); snprintf(name, sizeof name, "/glow_%03d.hdr", k - 6); hdr(out + name, glow, W);
    }
    return 0;
}
