// Draws a crushing wave with the game's own look (Plugins/LiveGas/Shaders/Private/WaveLook.ush, WaveDress.h) into plates:
//   g++ -O3 -march=native -ffast-math -fopenmp -fsingle-precision-constant -std=c++20 tools/wave/look.cpp -o look
//   ./look film.txt     film: fields.bin plates-folder out-folder w h ss first last step sky.f32(1024x512x3) sunx suny sunz sunr sung sunb high speed seed, then a camera a frame
//                       (eye xyz, look xyz, lens). Frame n is step n of the fields. plates: NNNN.f32, w x h x 4 (linear colour, metres along the ray); without: bare ground.
// fields.bin (film_sim.cpp): a frame: corner x y, then h, mx, my, bed, foam, ground, wet, 72 x 72 floats each.
// What the game's own engine does to the water's body (light swallowed by depth, sky mirrored, the ground behind bent) is done here by hand, after
// Unreal's single layer water with M_WaveWater's numbers.
#include "../spellfx/hlsl.h"
#include "../../game/Plugins/LiveGas/Source/LiveGas/Public/CycloneNoise.h"
#include "../../game/Plugins/LiveGas/Source/LiveGas/Public/WaveDress.h"

#include <cstdio>
#include <cstring>
#include <string>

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
static WaveDress::FPictures Pic;
static float4 tap(const std::vector<WaveDress::FTexel>& t, float2 q) {
    const int n = Pic.Side; const float x = clamp(q.x * n - 0.5f, 0.0f, n - 1.001f), y = clamp(q.y * n - 0.5f, 0.0f, n - 1.001f); const int i = int(x), j = int(y); const float a = x - i, b = y - j;
    const auto g = [&](int X, int Y) { const auto& T = t[size_t(Y) * n + X]; return float4(T.X, T.Y, T.Z, T.W); };
    return (g(i, j) * (1 - a) + g(i + 1, j) * a) * (1 - b) + (g(i, j + 1) * (1 - a) + g(i + 1, j + 1) * a) * b;
}
#define CY_ARGS
#define CY_PASS
#define CY_NOISE(q) noiseAt(q)
#define WAVE_PREVIEW
#define WV_ARGS
#define WV_PASS
#define WV_OUT(kind) kind&
#define WV_WATER(q) tap(Pic.Water, q)
#define WV_AIR(q) tap(Pic.Air, q)
#include "../../game/Plugins/LiveGas/Shaders/Private/WaveLook.ush"

static std::vector<float> Sky;
static float3 sky(float3 d) {
    if (Sky.empty()) return lerp(float3(.75f, .8f, .85f), float3(.25f, .42f, .75f), saturate(d.z * 1.4f));
    const float u = frac(0.5f + std::atan2(-d.y, d.x) / 6.2831853f) * 1024, v = std::acos(clamp(d.z, -1.0f, 1.0f)) / 3.14159265f * 511; const int i = int(u) & 1023, j = int(v); const float* p = &Sky[size_t(j * 1024 + i) * 3];
    const int i2 = (i + 1) & 1023; const float* r = &Sky[size_t(j * 1024 + i2) * 3]; const float a = u - floor(u); return float3(p[0], p[1], p[2]) * (1 - a) + float3(r[0], r[1], r[2]) * a;
}

int main(int argc, char** argv) {
    if (argc < 2) return 1;
    FILE* t = fopen(argv[1], "r"); if (!t) return 1;
    char fields[400], plates[400], outs[400], skies[400]; int w, h, ss, first, last, step; float3 sun, light; float high, speed, seed;
    if (fscanf(t, "%399s %399s %399s %d %d %d %d %d %d %399s %f %f %f %f %f %f %f %f %f", fields, plates, outs, &w, &h, &ss, &first, &last, &step, skies, &sun.x, &sun.y, &sun.z, &light.x, &light.y, &light.z, &high, &speed, &seed) != 19) return 1;
    struct Cam { float3 eye, to; float lens; }; std::vector<Cam> cams; Cam c; while (fscanf(t, "%f %f %f %f %f %f %f", &c.eye.x, &c.eye.y, &c.eye.z, &c.to.x, &c.to.y, &c.to.z, &c.lens) == 7) cams.push_back(c); fclose(t);
    if (FILE* f = fopen(skies, "rb")) { Sky.resize(1024 * 512 * 3); if (fread(Sky.data(), 4, Sky.size(), f) != Sky.size()) Sky.clear(); fclose(f); }
    for (const uint8_t b : CycloneNoise::Make()) Grain.push_back(float(b) / 255.0f);
    sun = normalize(sun); float3 amb; for (int k = 0; k < 256; ++k) { const float z = (k + .5f) / 256, r = sqrt(1 - z * z), a = k * 2.3999632f; amb += sky(float3(r * cos(a), r * sin(a), z)) * (2 * z / 256); }
    constexpr int N = 72; constexpr size_t M = N * N; std::vector<float> raw(M * 7); WaveDress::FDrops drops; FILE* f = fopen(fields, "rb"); if (!f) return 1;
    const int W = w * ss, H = h * ss; std::vector<float> plate(size_t(w) * h * 4); const float4 shape(high, speed, N * 0.5f, 1.0f / N);
    for (int n = 0; n <= last; ++n) {
        float corner[2]; if (fread(corner, 4, 2, f) != 2 || fread(raw.data(), 4, raw.size(), f) != raw.size()) break;
        std::vector<uint8_t> ground(M); for (size_t i = 0; i < M; ++i) ground[i] = uint8_t(raw[M * 5 + i]);
        const WaveDress::FWater water{&raw[0], &raw[M], &raw[M * 2], &raw[M * 3], &raw[M * 4], ground.data(), N, 0.5f};
        WaveDress::Paint(water, Pic, &Pic); drops.Step(Pic, 0.5f, high, 1 / 30.0f);
        if (n < first || (n - first) % step) continue;
        const float clock = n / 30.0f; const Cam& k = cams[std::min(size_t(n), cams.size() - 1)]; const float3 org(corner[0], corner[1], 0), eye = k.eye - org;
        const float3 F = normalize(k.to - k.eye), R = normalize(float3(F.y, -F.x, 0)), U = cross(R, F); const float lens = 18.0f / k.lens, tall = lens * H / W;
        bool has = false; char name[900]; snprintf(name, sizeof name, "%s/%04d.f32", plates, n); if (FILE* p = fopen(name, "rb")) { has = fread(plate.data(), 4, plate.size(), p) == plate.size(); fclose(p); }
        { std::vector<float> was(raw.begin() + M * 6, raw.end()); for (int y = 1; y < N - 1; ++y) for (int x = 1; x < N - 1; ++x) { float s = 0; for (int b = -1; b < 2; ++b) for (int a = -1; a < 2; ++a) s += was[(y + b) * N + x + a] * (a ? 1 : 2) * (b ? 1 : 2); raw[M * 6 + y * N + x] = s / 16; } }
        // The surface, as the graphics card would draw its mesh: a dot every eighth of a metre.
        constexpr int G = 288; const float e = N * 0.5f / G; std::vector<float3> P((G + 1) * (G + 1)), Q(P.size()); std::vector<float2> Up(P.size()); std::vector<float4> S(P.size());
#pragma omp parallel for schedule(dynamic, 4)
        for (int y = 0; y <= G; ++y) for (int x = 0; x <= G; ++x) { const size_t i = size_t(y) * (G + 1) + x; const float2 at(x * e, y * e); P[i] = WvPoint(at, shape, clock, seed, Up[i]); if (WvSmooth(at, shape).x > 0.002f) Q[i] = WvNormal(at, shape, clock, seed); else Q[i] = float3(0, 0, 1);
            const float3 d = P[i] - eye; const float z = dot(d, F); S[i] = float4((dot(d, R) / (z * lens) * .5f + .5f) * W, (.5f - dot(d, U) / (z * tall) * .5f) * H, z, 0); }
        struct Hit { float z = 1e9f; int tri = -1; float a = 0, b = 0; }; std::vector<Hit> buf(size_t(W) * H);
        const auto tri = [&](int id, size_t i0, size_t i1, size_t i2, int y0, int y1) {
            const float4 &A = S[i0], &B = S[i1], &C = S[i2]; if (A.z < .1f || B.z < .1f || C.z < .1f) return; const float det = (B.x - A.x) * (C.y - A.y) - (C.x - A.x) * (B.y - A.y); if (abs(det) < 1e-6f) return;
            const int l = max(0, int(floor(min(A.x, min(B.x, C.x))))), r = min(W - 1, int(max(A.x, max(B.x, C.x))) + 1), o = max(y0, int(floor(min(A.y, min(B.y, C.y))))), u = min(y1 - 1, int(max(A.y, max(B.y, C.y))) + 1);
            for (int y = o; y <= u; ++y) for (int x = l; x <= r; ++x) { const float px = x + .5f - A.x, py = y + .5f - A.y, a = (px * (C.y - A.y) - py * (C.x - A.x)) / det, b = (py * (B.x - A.x) - px * (B.y - A.y)) / det; if (a < 0 || b < 0 || a + b > 1) continue;
                const float iz = (1 - a - b) / A.z + a / B.z + b / C.z, z = 1 / iz; Hit& q = buf[size_t(y) * W + x]; if (z < q.z) q = Hit{z, id, a / B.z * z, b / C.z * z}; } };
        const auto corners = [&](int id, size_t o[3]) { const int q = id / 2, x = q % G, y = q / G; const size_t a = size_t(y) * (G + 1) + x; if (id & 1) { o[0] = a + 1; o[1] = a + G + 2; o[2] = a + G + 1; } else { o[0] = a; o[1] = a + 1; o[2] = a + G + 1; } };
#pragma omp parallel for schedule(dynamic, 1)
        for (int band = 0; band < 24; ++band) for (int id = 0; id < G * G * 2; ++id) { size_t o[3]; corners(id, o); tri(id, o[0], o[1], o[2], H * band / 24, H * (band + 1) / 24); }
        std::vector<float3> out(size_t(W) * H); std::vector<float> dist(size_t(W) * H);
        const auto wetAt = [&](float3 p) { const float x = clamp(p.x * 2 - .5f, 0.f, N - 1.01f), y = clamp(p.y * 2 - .5f, 0.f, N - 1.01f); const int i = int(x), j = int(y); const float a = x - i, b = y - j; const float* q = &raw[M * 6]; return (q[j * N + i] * (1 - a) + q[j * N + i + 1] * a) * (1 - b) + (q[(j + 1) * N + i] * (1 - a) + q[(j + 1) * N + i + 1] * a) * b; };
        const auto under = [&](float px, float py, float3 way, float& z) -> float3 {  // the plate there: colour, metres along the ray
            const int x = clamp(int(px / ss), 0, w - 1), y = clamp(int(py / ss), 0, h - 1); const float* q = &plate[(size_t(y) * w + x) * 4];
            if (has) { z = q[3]; return float3(q[0], q[1], q[2]); }
            if (way.z > -.001f) { z = 5000; return sky(way); }
            z = -(eye.z) / way.z; const float3 p = eye + way * z; const float g = noiseAt(p * .3f).x * .6f + noiseAt(p * 1.7f).y * .5f + noiseAt(p * 7.f).x * .3f; return float3(.30f, .24f, .17f) * (g * .8f + .2f) * (light * sun.z + amb); };
        float box = 0; for (const auto& T : Pic.Air) if (T.Y > .004f) box = 1;
#pragma omp parallel for schedule(dynamic, 4)
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            const size_t o = size_t(y) * W + x; const float3 way = normalize(F + R * (((x + .5f) / W * 2 - 1) * lens) + U * ((1 - (y + .5f) / H * 2) * tall)); float zp; float3 col = under(x + .5f, y + .5f, way, zp);
            const auto damp = [&](float3 c, float z) { const float3 p = eye + way * z; if (z > 900 || p.x < 0 || p.y < 0 || p.x > 36 || p.y > 36) return c; float shade = 1; const float4 a = tap(Pic.Air, float2(p.x / 36, p.y / 36));
                if (abs(p.z - a.x) < .25f) { const float wet = smoothstep(.0f, .8f, wetAt(p)); c = c * lerp(1.f, .50f, wet); const float3 r(way.x, way.y, -way.z); const float fr = .03f + .5f * pow(1 - saturate(-way.z), 5.f); const float g = smoothstep(.35f, .75f, noiseAt(p * .11f).x * .6f + noiseAt(p * .37f + float3(.3f, .1f, 0)).y * .4f); c += sky(normalize(r + float3(0, 0, .02f))) * (fr * wet * (.35f + .65f * g)); }
                for (int s = 1; s < 14; ++s) { const float3 q = p + sun * (s * .45f); if (q.x < 0 || q.y < 0 || q.x > 36 || q.y > 36) break; const float2 u(q.x / 36, q.y / 36); const float top = tap(Pic.Air, u).x + tap(Pic.Water, u).x; if (top > q.z + .1f && tap(Pic.Water, u).x > .15f) shade = min(shade, exp(-.55f * (top - q.z))); } return c * lerp(.42f, 1.f, shade); };
            const float zf = dot(way, F); const Hit& q = buf[o]; const float zw = q.z / zf; float zs = zp;
            if (q.tri >= 0 && zw < zp) {
                size_t i[3]; corners(q.tri, i); const float a = q.a, b = q.b, g = 1 - a - b; float3 n0 = normalize(Q[i[0]] * g + Q[i[1]] * a + Q[i[2]] * b); const float2 up = Up[i[0]] * g + Up[i[1]] * a + Up[i[2]] * b;
                const float2 at((i[0] % (G + 1)) * e * g + (i[1] % (G + 1)) * e * a + (i[2] % (G + 1)) * e * b, (i[0] / (G + 1)) * e * g + (i[1] / (G + 1)) * e * a + (i[2] / (G + 1)) * e * b);
                float4 skin; float3 n = WvSkin(at, n0, up, shape, clock, seed, zw * 2 * lens / W, skin); if (dot(n0, way) > 0) { n = n - way * (2 * dot(n, way)); } if (dot(n, way) > -.02f) n = normalize(n - way * (dot(n, way) + .02f));
                // Light bent into it: the plate a little to the side.
                const float bend = min(zp - zw, 1.2f) * .22f / zw / lens * W * .5f; float zb; float3 back = under(x + .5f + dot(n - n0 * .6f, R) * bend, y + .5f - dot(n - n0 * .6f, U) * bend, way, zb); if (zb < zw) { back = col; zb = zp; }
                back = damp(back, zb); const float deep = min(zb - zw, 6.0f);
                const float3 absorb(.95f, .30f, .34f), scat(.085f, .165f, .155f); const float3 ext = absorb + scat; const float3 T(exp(-ext.x * deep), exp(-ext.y * deep), exp(-ext.z * deep));
                const float face = max(dot(n, sun), 0.f), wrap = .5f + .5f * dot(n0, sun); const float3 body = float3(scat.x / ext.x, scat.y / ext.y, scat.z / ext.z) * (light * (.30f * wrap + .25f * face) * .55f + amb * .55f);
                float3 cw = back * T + body * (float3(1, 1, 1) - T);
                cw += float3(.11f, .27f, .21f) * light * (skin.z * (.30f + .9f * pow(saturate(dot(way, sun) * .5f + .5f), 3.f)) * .55f);
                float3 r = way - n * (2 * dot(way, n)); r.z = abs(r.z) * .97f + .03f; const float fr = .02f + .98f * pow(1 - saturate(-dot(n, way)), 5.f); const float hood = lerp(1.f, .45f, saturate(-n0.z * 2)); cw = lerp(cw, sky(normalize(r)) * hood, fr * (1 - skin.y * .7f));
                const float3 hv = normalize(sun - way); const float rr = max(skin.y * skin.y, .006f), nh = saturate(dot(n, hv)), dd = nh * nh * (rr * rr - 1) + 1; cw += light * min(6.f, rr * rr / (3.14159f * dd * dd) * .02f * 3.f) * (1 - skin.x);
                const float3 white = float3(.88f, .91f, .92f) * (light * (.62f * face + .20f * wrap) + amb * (.55f + .30f * n0.z)); cw = lerp(cw, white, skin.x * .96f);
                col = lerp(damp(col, zp), cw, smoothstep(0.f, .03f, zp - zw)); zs = zw;
            } else col = damp(col, zp);
            if (box > 0) { const float jit = frac(sin(x * 12.9898f + y * 78.233f + n * 3.7f) * 43758.547f); const float4 m = WvSpray(eye, way, zs, float3(.4f, .4f, Pic.Air[M / 2].X - 1), float3(35.6f, 35.6f, Pic.Air[M / 2].X + high * 2.6f), shape, clock, seed, 64, jit, sun, light, amb); col = col * (1 - m.w) + float3(m.x, m.y, m.z); }
            out[o] = col; dist[o] = zs;
        }
        for (const WaveDress::FDrop& d : drops.All()) {  // drops: streaks as long as a fortieth of a second
            const float3 v(d.VX, d.VY, d.VZ), p0 = float3(d.X, d.Y, d.Z) - eye, p1 = p0 - v * (1 / 45.f); const float z0 = dot(p0, F), z1 = dot(p1, F); if (z0 < .3f || z1 < .3f) continue;
            const float x0 = (dot(p0, R) / (z0 * lens) * .5f + .5f) * W, y0 = (.5f - dot(p0, U) / (z0 * tall) * .5f) * H, x1 = (dot(p1, R) / (z1 * lens) * .5f + .5f) * W, y1 = (.5f - dot(p1, U) / (z1 * tall) * .5f) * H; const float rad = max(d.Size / (z0 * lens) * W * .25f, .3f), cover = min(1.f, d.Size / (z0 * lens) * W * .25f / .3f);
            const float ln = std::hypot(x1 - x0, y1 - y0), dens = min(1.f, 2.4f * rad / (ln + rad)) * .62f * cover; const float zl = length(p0);
            for (int yy = max(0, int(min(y0, y1) - rad - 1)); yy <= min(H - 1, int(max(y0, y1) + rad + 1)); ++yy) for (int xx = max(0, int(min(x0, x1) - rad - 1)); xx <= min(W - 1, int(max(x0, x1) + rad + 1)); ++xx) {
                const size_t o = size_t(yy) * W + xx; if (dist[o] < zl) continue; const float px = xx + .5f - x0, py = yy + .5f - y0, u = ln > .01f ? saturate((px * (x1 - x0) + py * (y1 - y0)) / (ln * ln)) : 0; const float dd = std::hypot(px - (x1 - x0) * u, py - (y1 - y0) * u); const float a = saturate(rad + .5f - dd) * dens; if (a > 0) out[o] = lerp(out[o], light * .42f + amb * .85f, a); } }
        std::vector<uint8_t> img(size_t(w) * h * 3);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { float3 s; for (int b = 0; b < ss; ++b) for (int a = 0; a < ss; ++a) { float3 q = out[size_t(y * ss + b) * W + x * ss + a] * .9f; q = float3(q.x * (2.51f * q.x + .03f) / (q.x * (2.43f * q.x + .59f) + .14f), q.y * (2.51f * q.y + .03f) / (q.y * (2.43f * q.y + .59f) + .14f), q.z * (2.51f * q.z + .03f) / (q.z * (2.43f * q.z + .59f) + .14f)); s += q; } s = s / float(ss * ss);
            uint8_t* o = &img[(size_t(y) * w + x) * 3]; o[0] = uint8_t(pow(saturate(s.x), 1 / 2.2f) * 255 + .5f); o[1] = uint8_t(pow(saturate(s.y), 1 / 2.2f) * 255 + .5f); o[2] = uint8_t(pow(saturate(s.z), 1 / 2.2f) * 255 + .5f); }
        snprintf(name, sizeof name, "%s/%04d.ppm", outs, n); if (FILE* p = fopen(name, "wb")) { fprintf(p, "P6 %d %d 255\n", w, h); fwrite(img.data(), 1, img.size(), p); fclose(p); }
        printf("%d drops %zu\n", n, drops.All().size()); fflush(stdout);
    }
    fclose(f);
}
