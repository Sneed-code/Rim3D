// Lays a dimensional door over film.py's plates with the game's own look (Plugins/LiveGas/Shaders/Private/DoorLook.ush):
//   g++ -O3 -march=native -ffast-math -fopenmp -fsingle-precision-constant -std=c++20 tools/door/look.cpp -o look
//   ./look view.txt scene.rgb depth.f32 who.f32 seen0.rgb seen1.rgb out.rgb
// scene, seen and out: w x h x 3 floats; depth: metres straight ahead; who: 1 where somebody stands who is on their way through (drawn in front).
// view: w h | eye | look at | lens (mm, 36 wide) | clock | then for both ends: middle x y z, radius, open, seed
#include "../spellfx/hlsl.h"

#include <cstdio>

#include "../../game/Plugins/LiveGas/Shaders/Private/DoorLook.ush"

static int W, H;
static float3 tap(const std::vector<float>& from, float px, float py) {
    const float x = clamp(px - 0.5f, 0.0f, float(W - 1) - 0.001f), y = clamp(py - 0.5f, 0.0f, float(H - 1) - 0.001f);
    const int i = int(x), j = int(y); const float a = x - float(i), b = y - float(j); float3 s;
    for (int e = 0; e < 4; ++e) { const float w = (e & 1 ? a : 1 - a) * (e & 2 ? b : 1 - b); const float* o = &from[(size_t(j + (e >> 1)) * size_t(W) + size_t(i + (e & 1))) * 3]; s += float3(o[0], o[1], o[2]) * w; }
    return s;
}
static float3 Eye1, F1, R1, U1; static float Kx, Ky;
static float2 pixel(float3 p) { const float3 d = p - Eye1; const float z = max(dot(d, F1), 0.0001f); return float2((0.5f + 0.5f * dot(d, R1) / z / Kx) * float(W), (0.5f - 0.5f * dot(d, U1) / z / Ky) * float(H)); }
static bool read(const char* name, std::vector<float>& to, size_t n) { to.resize(n); FILE* f = fopen(name, "rb"); if (!f) return false; const bool good = fread(to.data(), 4, n, f) == n; fclose(f); return good; }

int main(int argc, char** argv) {
    if (argc < 8) return 1;
    float v[22]; FILE* f = fopen(argv[1], "r"); if (!f) return 1;
    for (float& x : v) if (fscanf(f, "%f", &x) != 1) { fprintf(stderr, "a short view\n"); return 1; }
    fclose(f);
    W = int(v[0]); H = int(v[1]); const size_t n = size_t(W) * size_t(H); std::vector<float> scene, depth, who, seen[2];
    if (!read(argv[2], scene, n * 3) || !read(argv[3], depth, n) || !read(argv[4], who, n) || !read(argv[5], seen[0], n * 3) || !read(argv[6], seen[1], n * 3)) return 1;
    const float3 eye(v[2], v[3], v[4]), to(v[5], v[6], v[7]), F = normalize(to - eye), R = normalize(float3(F.y, -F.x, 0)), U = cross(R, F);
    const float kx = 18.0f / v[8], ky = kx * float(H) / float(W), clock = v[9]; F1 = F; R1 = R; U1 = U; Kx = kx; Ky = ky; std::vector<float> out = scene;
    const int first = length(float3(v[10], v[11], v[12]) - eye) > length(float3(v[16], v[17], v[18]) - eye) ? 0 : 1;  // the farther one first
    for (int turn = 0; turn < 2; ++turn) {
        const int k = turn == 0 ? first : 1 - first; const float* q = v + 10 + 6 * k; const float3 mid(q[0], q[1], q[2]); const float rad = q[3]; const float3 from = (eye - mid) / rad;
        const float ahead = max(dot(mid - eye, F), 0.1f), perPixel = float(W) * 0.5f / kx * rad / ahead;  // pixels a radius of the ball is wide
        const std::vector<float> under = out; Eye1 = from;
#pragma omp parallel for schedule(dynamic, 4)
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            const size_t o = size_t(y) * size_t(W) + size_t(x); float3 sum; const float3 plain(under[o * 3], under[o * 3 + 1], under[o * 3 + 2]);
            for (int s = 0; s < 4; ++s) {
                const float sx = float(x) + 0.25f + 0.5f * float(s & 1), sy = float(y) + 0.25f + 0.5f * float(s >> 1);
                const float3 ray = F + R * ((sx / float(W) * 2 - 1) * kx) + U * ((1 - sy / float(H) * 2) * ky); const float l = length(ray); const float3 way = ray / l;
                const DoorSeen d = DoorLook(from, way, q[4], clock, q[5], 0.5f / perPixel);
                const float along = -dot(from, way), miss = length(from + way * along), half = sqrt(max(0.0f, q[4] * q[4] - miss * miss)), solid = depth[o] * l / rad;
                float3 c = plain;
                const float2 bent = pixel(d.At + d.Bend); const float bx = d.Window + d.Shade + length(d.Bend) > 0 ? bent.x - sx : 0, by = d.Window + d.Shade + length(d.Bend) > 0 ? bent.y - sy : 0;
                if (abs(bx) + abs(by) > 0.05f && solid > along) {  // what stands before the ball isn't bent
                    const float3 a = tap(under, sx + bx * (1 + d.Split), sy + by * (1 + d.Split)), b = tap(under, sx + bx, sy + by), e = tap(under, sx + bx * (1 - d.Split), sy + by * (1 - d.Split)); c = float3(a.x, b.y, e.z);
                }
                if (solid > along - half && !(who[o] > 0.5f && solid < along + half)) {
                    const float3 other = tap(seen[k], pixel(d.At + d.Off).x, pixel(d.At + d.Off).y);
                    c = lerp(c, other, d.Window) * (1 - d.Shade) + d.Glow;
                }
                sum += c;
            }
            sum = sum / 4.0f; out[o * 3] = sum.x; out[o * 3 + 1] = sum.y; out[o * 3 + 2] = sum.z;
        }
    }
    f = fopen(argv[7], "wb"); if (!f) return 1; fwrite(out.data(), 4, out.size(), f); fclose(f);
}
