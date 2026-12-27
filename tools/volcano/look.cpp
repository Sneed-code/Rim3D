// Draws the volcano and its lava with the game's own look (Plugins/LiveGas/Shaders/Private/VolcanoLook.ush) over the game's own ground and
// lava (tools/volcano/film_sim.cpp). The land, trees and light round it are the preview's.
//   g++ -O3 -march=native -ffast-math -fopenmp -fsingle-precision-constant -std=c++20 -Igame/Plugins/ColonySim/Source/ColonySim/Public tools/volcano/look.cpp -o look
//   ./look sim/ textures/ view.txt out/ first last      out/NNNN.ppm
// view: w h | eye x y up | look x y up | lens | sun x y z | sunlight r g b | skylight r g b | exposure | wind x y | ash | haze
// `up` is over the ground at the eye. textures/*.f32: 512 x 512 x 4 floats (colour, height): soil, bare, rock; rope (assets/textures/lava_skin.png).
// textures/rock_<0..2>.raw: assets/textures/volcano_rock_<n>.png as 1024 x 1024 x 4 bytes. What stands and lies about: ColonySim/VolcanoShards.h.
#include "../spellfx/hlsl.h"
#include "../../game/Plugins/LiveGas/Source/LiveGas/Public/CycloneNoise.h"
#include "ColonySim/VolcanoFountain.h"
#include "ColonySim/VolcanoShards.h"

#include <cstdio>
#include <cstring>
#include <string>

using std::log;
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
struct Tex {
    static constexpr int N = 512;
    std::vector<std::vector<float4>> mip;
    bool load(const std::string& name) {
        std::vector<float4> a(size_t(N) * N);
        FILE* f = fopen(name.c_str(), "rb");
        if (!f) return false;
        const bool ok = fread(a.data(), 16, a.size(), f) == a.size();
        fclose(f);
        mip.push_back(a);
        for (int n = N / 2; n >= 1; n /= 2) {
            std::vector<float4> b(size_t(n) * n);
            const auto& s = mip.back();
            for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x)
                b[size_t(y * n + x)] = (s[size_t(2 * y * 2 * n + 2 * x)] + s[size_t(2 * y * 2 * n + 2 * x + 1)] + s[size_t((2 * y + 1) * 2 * n + 2 * x)] + s[size_t((2 * y + 1) * 2 * n + 2 * x + 1)]) * 0.25f;
            mip.push_back(b);
        }
        return ok;
    }
    float4 at(float u, float v, float width) const {  // width: of a pixel, in repeats
        const int m = clamp(int(std::log2(max(width * N, 1.0f)) + 0.5f), 0, int(mip.size()) - 1), n = N >> m;
        const float x = frac(u) * float(n), y = frac(v) * float(n);
        const int i = int(x) % n, j = int(y) % n; const float a = x - floor(x), b = y - floor(y);
        const auto& s = mip[size_t(m)];
        const int i2 = (i + 1) % n, j2 = (j + 1) % n;
        return (s[size_t(j * n + i)] * (1 - a) + s[size_t(j * n + i2)] * a) * (1 - b) + (s[size_t(j2 * n + i)] * (1 - a) + s[size_t(j2 * n + i2)] * a) * b;
    }
};
static Tex Soil, Bare, Rock, Rope;
static thread_local float Wide = 0.0f;  // metres a pixel covers where the ray meets the ground
static float3 ropeAt(float2 uv, float wide) { const float4 t = Rope.at(uv.x, uv.y, wide / 5.0f); return float3(t.x, t.y, t.z); }
#define VO_ARGS
#define VO_PASS
#define VO_NOISE(q) noiseAt(q)
#define VO_ROPE_ARGS
#define VO_ROPE_PASS
#define VO_ROPE(uv) ropeAt((uv), Wide)
#include "../../game/Plugins/LiveGas/Shaders/Private/VolcanoLook.ush"

// The three scans of the volcano's rock, with their smaller sizes.
struct Scan {
    std::vector<std::vector<float4>> mip;
    bool load(const std::string& name) {
        constexpr int N = 1024;
        std::vector<uint8_t> raw(size_t(N) * N * 4);
        FILE* f = fopen(name.c_str(), "rb");
        if (!f || fread(raw.data(), 1, raw.size(), f) != raw.size()) return false;
        fclose(f);
        std::vector<float4> a(size_t(N) * N);
        for (size_t i = 0; i < a.size(); ++i) a[i] = float4(raw[i * 4], raw[i * 4 + 1], raw[i * 4 + 2], raw[i * 4 + 3]) * (1.0f / 255.0f);
        mip.push_back(a);
        for (int n = N / 2; n >= 1; n /= 2) {
            std::vector<float4> b(size_t(n) * n);
            const auto& m = mip.back();
            for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) b[size_t(y * n + x)] = (m[size_t(2 * y * 2 * n + 2 * x)] + m[size_t(2 * y * 2 * n + 2 * x + 1)] + m[size_t((2 * y + 1) * 2 * n + 2 * x)] + m[size_t((2 * y + 1) * 2 * n + 2 * x + 1)]) * 0.25f;
            mip.push_back(b);
        }
        return true;
    }
    float4 one(float u, float v, int m) const {
        const int n = 1024 >> m;
        const float x = frac(u) * float(n), y = frac(v) * float(n);
        const int i = int(x) % n, j = int(y) % n, i2 = (i + 1) % n, j2 = (j + 1) % n; const float a = x - floor(x), b = y - floor(y);
        const auto& s = mip[size_t(m)];
        return (s[size_t(j * n + i)] * (1 - a) + s[size_t(j * n + i2)] * a) * (1 - b) + (s[size_t(j2 * n + i)] * (1 - a) + s[size_t(j2 * n + i2)] * a) * b;
    }
    float4 at(float2 uv, float2 dx, float2 dy) const {
        // Seen at a slant: several looks along the way it is stretched, as the graphics card does.
        const float2 far = length(dx) > length(dy) ? dx : dy; const float narrow = max(min(length(dx), length(dy)), length(far) / 8);
        const float m = clamp(std::log2(max(narrow * 1024.0f, 1.0f)), 0.0f, 9.0f); const int k = int(m), taps = clamp(int(length(far) / max(narrow, 1e-9f) + 0.5f), 1, 8);
        float4 sum;
        for (int i = 0; i < taps; ++i) {
            const float2 q = uv + far * ((float(i) + 0.5f) / float(taps) - 0.5f);
            sum = sum + one(q.x, q.y, k) * (1 - (m - float(k))) + one(q.x, q.y, k + 1) * (m - float(k));
        }
        return sum / float(taps);
    }
};
static Scan Scans[3];
#define VR_ARGS
#define VR_PASS
#define VR_SCAN(uv, layer, dx, dy) Scans[int(layer)].at((uv), (dx), (dy))
#define VR_OUT(type) type&
#include "../../game/Plugins/LiveGas/Shaders/Private/VolcanoRock.ush"

static int S = 0;
static std::vector<float> Z, Crown;       // the ground, and the tops of the trees over it (half metres)
static std::vector<uint8_t> Kind;
struct Lava { float bed = 0, melt = -1, heat = 0, crust = 0, vx = 0, vy = 0; };
static std::vector<Lava> L;
static float corner(int x, int y) { x = clamp(x, 0, S - 1); y = clamp(y, 0, S - 1); const Lava& l = L[size_t(y * S + x)]; return l.melt >= 0 ? l.bed + l.melt : Z[size_t(y * S + x)]; }
static float ground(float x, float y) {
    const int i = int(floor(x)), j = int(floor(y)); const float a = x - floor(x), b = y - floor(y);
    return (corner(i, j) * (1 - a) + corner(i + 1, j) * a) * (1 - b) + (corner(i, j + 1) * (1 - a) + corner(i + 1, j + 1) * a) * b;
}
static float crown(float x, float y) {
    const int i = int(x * 2), j = int(y * 2);
    return x < 0 || y < 0 || i >= 2 * S || j >= 2 * S ? 0.0f : Crown[size_t(j) * size_t(2 * S) + size_t(i)];
}
static float top(float x, float y) { return ground(x, y) + crown(x, y); }
struct Seen { float melt = 0, heat = 0, crust = 0, vx = 0, vy = 0, on = 0; };
static Seen lavaAt(float x, float y) {
    Seen s;
    const int i = int(floor(x)), j = int(floor(y)); const float a = x - floor(x), b = y - floor(y);
    float sum = 0;
    for (int e = 0; e < 4; ++e) {
        const int cx = i + (e & 1), cy = j + (e >> 1); const float w = (e & 1 ? a : 1 - a) * (e & 2 ? b : 1 - b);
        if (cx < 0 || cy < 0 || cx >= S || cy >= S) continue;
        const Lava& l = L[size_t(cy * S + cx)];
        if (l.melt < 0) continue;
        sum += w; s.melt += w * l.melt; s.heat += w * l.heat; s.crust += w * l.crust; s.vx += w * l.vx; s.vy += w * l.vy;
    }
    if (sum > 0) { s.melt /= sum; s.heat /= sum; s.crust /= sum; s.vx /= sum; s.vy /= sum; }
    s.on = sum;
    return s;
}
// The volcano's own ground, a cell each: how much of it is that, 1 obsidian .. -1 cinder, sulphur; and what stands there (VolcanoShape::stands).
struct Rocky { float on = 0, glass = 0, stain = 0; int stands = 0; };
static std::vector<Rocky> Rough;
static Rocky rockAt(float x, float y) {
    Rocky o;
    const float fx = x - 0.5f, fy = y - 0.5f;
    const int i = int(floor(fx)), j = int(floor(fy)); const float a = fx - floor(fx), b = fy - floor(fy);
    for (int e = 0; e < 4; ++e) {
        const float w = (e & 1 ? a : 1 - a) * (e & 2 ? b : 1 - b);
        const Rocky& r = Rough[size_t(clamp(j + (e >> 1), 0, S - 1) * S + clamp(i + (e & 1), 0, S - 1))];
        o.on += w * r.on; o.glass += w * r.glass; o.stain += w * r.stain;
    }
    return o;
}
// What stands and lies about, as the game places it.
struct Model { colony::shards::Mesh mesh; float reach = 0; };
struct Stone { const Model* model; float3 at; float turn, size, glass; };
static std::vector<Stone> Stones;
static std::vector<std::vector<int>> Near;  // by cell
struct Struck { float t = -1; float3 n; float glass = 0; };
static Struck stoneHit(float3 from, float3 way, float far) {
    Struck o;
    const float flat = max(sqrt(way.x * way.x + way.y * way.y), 1e-5f);
    int cx = int(floor(from.x)), cy = int(floor(from.y));
    const int sx = way.x > 0 ? 1 : -1, sy = way.y > 0 ? 1 : -1;
    const float ix = 1 / max(abs(way.x), 1e-6f), iy = 1 / max(abs(way.y), 1e-6f);
    float tx = (way.x > 0 ? float(cx + 1) - from.x : from.x - float(cx)) * ix, ty = (way.y > 0 ? float(cy + 1) - from.y : from.y - float(cy)) * iy, t = 0;
    (void)flat;
    while (t < far && (o.t < 0 || t < o.t)) {
        if (cx >= 0 && cy >= 0 && cx < S && cy < S) for (const int id : Near[size_t(cy * S + cx)]) {
            const Stone& k = Stones[size_t(id)];
            const float3 d = from - k.at; const float b = dot(d, way), reach = k.model->reach * k.size;
            const float q = b * b - dot(d, d) + reach * reach;
            if (q < 0 || -b + sqrt(q) < 0) continue;
            const float c = cos(k.turn), s = sin(k.turn);
            const auto turned = [&](float3 v) { return float3(c * v.x + s * v.y, c * v.y - s * v.x, v.z); };
            const float3 p = turned(d) / k.size, w = turned(way) / k.size;
            for (size_t i = 0; i + 2 < k.model->mesh.size(); i += 3) {
                const auto* v = &k.model->mesh[i];
                const float3 A(v[0].at.x, v[0].at.y, v[0].at.z), e1 = float3(v[1].at.x, v[1].at.y, v[1].at.z) - A, e2 = float3(v[2].at.x, v[2].at.y, v[2].at.z) - A;
                const float3 h = cross(w, e2); const float det = dot(e1, h);
                if (det < 1e-9f) continue;
                const float3 g = p - A; const float u = dot(g, h) / det; if (u < 0 || u > 1) continue;
                const float3 m = cross(g, e1); const float y = dot(w, m) / det; if (y < 0 || u + y > 1) continue;
                const float at = dot(e2, m) / det;
                if (at > 0.0005f && at < far && (o.t < 0 || at < o.t)) {
                    o.t = at;
                    const auto n = [&](int j) { return float3(v[j].normal.x, v[j].normal.y, v[j].normal.z); };
                    const float3 l = normalize(n(0) * (1 - u - y) + n(1) * u + n(2) * y);
                    o.n = float3(c * l.x - s * l.y, s * l.x + c * l.y, l.z); o.glass = k.glass;
                }
            }
        }
        if (tx < ty) { t = tx; tx += ix; cx += sx; } else { t = ty; ty += iy; cy += sy; }
    }
    return o;
}
struct Lamp { float3 at, light; };

int main(int argc, char** argv) {
    if (argc < 7) return 1;
    const std::string sim = argv[1], tex = argv[2], out = argv[4];
    float v[23]; FILE* f = fopen(argv[3], "r"); if (!f) return 1;
    for (float& x : v) if (fscanf(f, "%f", &x) != 1) { fprintf(stderr, "a short view\n"); return 1; }
    fclose(f);
    for (const uint8_t b : CycloneNoise::Make()) Grain.push_back(float(b) / 255.0f);
    if (!Soil.load(tex + "/soil.f32") || !Bare.load(tex + "/bare.f32") || !Rock.load(tex + "/rock.f32") || !Rope.load(tex + "/rope.f32")) return 1;
    for (int i = 0; i < 3; ++i) if (!Scans[i].load(tex + "/rock_" + char('0' + i) + ".raw")) return 1;
    f = fopen((sim + "/ground.bin").c_str(), "rb"); if (!f) return 1;
    float head[7];
    if (fread(&S, 4, 1, f) != 1 || fread(head, 4, 7, f) != 7) return 1;
    const float water = head[0]; const float3 vent(head[1], head[2], head[6] + head[4] * (1 - 22.0f / 160.0f) + 2);
    Z.resize(size_t(S) * S); Kind.resize(Z.size());
    if (fread(Z.data(), 4, Z.size(), f) != Z.size() || fread(Kind.data(), 1, Kind.size(), f) != Kind.size()) return 1;
    std::vector<uint8_t> rough(Kind.size() * 4);
    if (fread(rough.data(), 1, rough.size(), f) != rough.size()) return 1;
    fclose(f);
    Rough.resize(Kind.size());
    for (size_t i = 0; i < Rough.size(); ++i) Rough[i] = {float(rough[4 * i]) / 255, float(int8_t(rough[4 * i + 1])) / 127, float(rough[4 * i + 2]) / 255, rough[4 * i + 3]};
    const auto rnd = [](int x, int y, int k) { return CycloneNoise::Hash(x, y, k, 5); };
    Crown.assign(size_t(4 * S) * S, 0.0f);
    for (int y = 0; y < S; ++y) for (int x = 0; x < S; ++x) if ((Kind[size_t(y * S + x)] & 128) && std::hypot(float(x) - v[2], float(y) - v[3]) > 9.0f) {
        const float r = 1.6f + 2.6f * rnd(x, y, 1), tall = 4.0f + 3.2f * r, cx = float(x) + rnd(x, y, 2), cy = float(y) + rnd(x, y, 3);
        for (int j = int((cy - r) * 2); j <= int((cy + r) * 2); ++j) for (int i = int((cx - r) * 2); i <= int((cx + r) * 2); ++i) if (i >= 0 && j >= 0 && i < 2 * S && j < 2 * S) {
            const float dx = (float(i) + 0.5f) * 0.5f - cx, dy = (float(j) + 0.5f) * 0.5f - cy, q = (dx * dx + dy * dy) / (r * r);
            if (q < 1) { float& c = Crown[size_t(j) * size_t(2 * S) + size_t(i)]; c = max(c, tall - r * 1.2f + r * 1.2f * sqrt(1 - q) + (rnd(i, j, 4) - 0.5f) * 1.3f); }
        }
    }
    const std::vector<float> Tall = Crown;
    const int w = int(v[0]), h = int(v[1]);
    L.assign(Z.size(), Lava{});
    const float3 eye(v[2], v[3], ground(v[2], v[3]) + v[4]), to(v[5], v[6], ground(v[2], v[3]) + v[7]);
    const float3 F = normalize(to - eye), R = normalize(float3(-F.y, F.x, 0)), U = cross(F, R) * (cross(F, R).z > 0 ? 1.0f : -1.0f); const float lens = 18.0f / v[8];
    const float3 Sun = normalize(float3(v[9], v[10], v[11])), SunLight(v[12], v[13], v[14]), SkyLight(v[15], v[16], v[17]);
    // Blades, boulders and what lies about: loose pieces only near the eye, as in the game.
    std::vector<Model> glassModels, boulders, splinters;
    const auto model = [](colony::shards::Mesh m) { Model o{std::move(m), 0}; for (const auto& c : o.mesh) o.reach = max(o.reach, sqrt(c.at.x * c.at.x + c.at.y * c.at.y + c.at.z * c.at.z)); return o; };
    for (int i = 0; i < colony::shards::kObsidianModels; ++i) glassModels.push_back(model(colony::shards::obsidian(i)));
    for (int i = 0; i < colony::shards::kBoulderModels; ++i) boulders.push_back(model(colony::shards::boulder(i)));
    for (int i = 0; i < colony::shards::kSplinterModels; ++i) splinters.push_back(model(colony::shards::splinters(i)));
    Near.resize(Z.size());
    const auto stand = [&](const colony::shards::Lying& l, const Model& m, float glass) {
        const float r = m.reach * l.size, sink = 0.04f * l.size;
        for (int y = int(l.y - r); y <= int(l.y + r); ++y) for (int x = int(l.x - r); x <= int(l.x + r); ++x) if (x >= 0 && y >= 0 && x < S && y < S) Near[size_t(y * S + x)].push_back(int(Stones.size()));
        Stones.push_back({&m, float3(l.x, l.y, ground(l.x, l.y) - sink), l.turn, l.size, glass});
    };
    for (int y = 0; y < S; ++y) for (int x = 0; x < S; ++x) {
        const Rocky& r = Rough[size_t(y * S + x)];
        if (r.stands > 0) { const auto l = colony::shards::standing(x, y, r.stands == 2); stand(l, (r.stands == 2 ? glassModels : boulders)[size_t(l.model)], r.stands == 2 ? 1.0f : 0.0f); }
        else if (std::hypot(float(x) - eye.x, float(y) - eye.y) < 60) { std::vector<colony::shards::Lying> some; colony::shards::lying(some, x, y, r.on, r.glass); for (const auto& l : some) { const bool chips = l.what == colony::shards::Lying::What::Splinters; stand(l, (chips ? splinters : boulders)[size_t(l.model)], chips ? 1.0f : r.glass > 0.4f ? 1.0f : min(r.glass, 0.0f)); } }
    }
    fprintf(stderr, "%zu stones\n", Stones.size());
    const float expose = v[18], ash = v[21], haze = v[22]; const float2 wind(v[19], v[20]);
    for (int frame = atoi(argv[5]); frame <= atoi(argv[6]); ++frame) {
        char name[32]; snprintf(name, sizeof name, "/%04d", frame);
        f = fopen((sim + name + ".bin").c_str(), "rb"); if (!f) return 1;
        float st[6]; int nb = 0, nc = 0;
        if (fread(st, 4, 6, f) != 6 || fread(&nb, 4, 1, f) != 1) return 1;
        std::vector<float> bombs(size_t(nb) * 7); if (fread(bombs.data(), 4, bombs.size(), f) != bombs.size() || fread(&nc, 4, 1, f) != 1) return 1;
        std::vector<float> cells(size_t(nc) * 7); if (fread(cells.data(), 4, cells.size(), f) != cells.size()) return 1;
        fclose(f);
        std::fill(L.begin(), L.end(), Lava{});
        std::vector<float3> glow(size_t((S / 12 + 1) * (S / 12 + 1)));
        for (int i = 0; i < nc; ++i) {
            const float* c = &cells[size_t(i) * 7]; const int at = int(c[0]);
            L[size_t(at)] = Lava{c[1], c[2], c[3], c[4], c[5], c[6]};
            const int x = at % S, y = at / S;
            glow[size_t(y / 12 * (S / 12 + 1) + x / 12)] += VoGlow(c[3] * (c[2] > 0 ? 0.92f - 0.45f * c[4] : 0.4f)) * 0.55f;
            for (int j = 0; j < 4; ++j) Crown[size_t(2 * y + (j >> 1)) * size_t(2 * S) + size_t(2 * x + (j & 1))] = 0;
        }
        std::vector<Lamp> lamps;
        for (int y = 0; y <= S / 12; ++y) for (int x = 0; x <= S / 12; ++x) { const float3 g = glow[size_t(y * (S / 12 + 1) + x)]; if (g.x > 0.5f) lamps.push_back({float3(float(x) * 12 + 6, float(y) * 12 + 6, ground(float(x) * 12 + 6, float(y) * 12 + 6) + 3), g}); }
        const float clock = st[0];
        // The fountain: clots of melt on arcs out of the vent, each its own age, new ones all the time.
        struct Clot { float3 a, b; float r, heat; };
        std::vector<Clot> clots;
        std::vector<colony::fountain::Clot> made;
        colony::fountain::clots(made, 520, st[2], 34.0f * sqrt(st[3]), 9.0f, 0.0f, 0.0f, clock, 7u, -20.0f);
        for (const auto& c : made) {
            const float3 p = vent + float3(c.x, c.y, c.z);
            if (p.z > ground(p.x, p.y) - 1) clots.push_back({p, p - float3(c.vx, c.vy, c.vz) * 0.045f, c.size, c.heat});
        }
        for (int i = 0; i < nb; ++i) { const float* b = &bombs[size_t(i) * 7]; const float3 p(b[0], b[1], b[2]); clots.push_back({p, p - float3(b[3], b[4], b[5]) * 0.045f, b[6] * 0.8f, 0.72f}); }
        const auto sky = [&](float3 way) {
            const float up = saturate(way.z);
            float3 c = lerp(SkyLight * 1.25f + SunLight * 0.05f, SkyLight * 0.55f, pow(up, 0.5f));
            c += SunLight * (0.10f * pow(saturate(dot(way, Sun)), 6.0f));
            const float2 n = noiseAt(float3(way.x / (up + 0.25f) * 0.35f, way.y / (up + 0.25f) * 0.35f, 0.2f)), m = noiseAt(float3(way.x / (up + 0.25f) * 1.3f, way.y / (up + 0.25f) * 1.3f, 0.6f));
            return lerp(c, SkyLight * 0.9f + SunLight * 0.16f, 0.6f * smoothstep(0.52f, 0.78f, 0.65f * n.x + 0.35f * m.y));
        };
        std::vector<float3> pix(size_t(w) * h);
        std::vector<float> depth(pix.size());
#pragma omp parallel for schedule(dynamic, 4)
        for (int py = 0; py < h; ++py) for (int px = 0; px < w; ++px) {
            const float a = ((float(px) + 0.5f) / float(w) * 2 - 1) * lens, b = (1 - (float(py) + 0.5f) / float(h) * 2) * lens * float(h) / float(w);
            const float3 way = normalize(F + R * a + U * b);
            const float cone = 2 * lens / float(w);
            float3 c = sky(way);
            float t = 0.3f, hit = -1;
            for (int k = 0; k < 900 && t < 1800; ++k) {
                const float3 p = eye + way * t;
                if (p.z > 230 && way.z > 0) break;
                const float gap = p.x > -300 && p.y > -300 && p.x < float(S) + 300 && p.y < float(S) + 300 ? p.z - top(p.x, p.y) : p.z - top(p.x, p.y);
                if (gap < 0.0015f * t) { hit = t; break; }
                t += max(0.12f + 0.0012f * t, gap * 0.42f);
            }
            const Struck stone = stoneHit(eye, way, hit > 0 ? min(hit + 0.2f, 260.0f) : 260.0f);
            if (hit > 0) {
                float lo = max(0.0f, hit - 1.0f - 0.004f * hit), hi = hit;
                for (int k = 0; k < 9; ++k) { const float m = 0.5f * (lo + hi); const float3 p = eye + way * m; (p.z < top(p.x, p.y) ? hi : lo) = m; }
                hit = hi;
            }
            const bool onStone = stone.t > 0 && (hit < 0 || stone.t < hit);
            if (onStone) hit = stone.t;
            if (hit > 0) {
                float3 p = eye + way * hit;
                Wide = hit * cone / max(0.25f, 1.0f);
                const float tree = onStone ? 0.0f : crown(p.x, p.y), e = max(1.0f, 1.5f * Wide);
                const Seen l = lavaAt(p.x, p.y);
                const float2 wob = noiseAt(float3(p.x / 7, p.y / 7, 0.5f));
                const bool on = l.on > 0.40f + 0.25f * (wob.y - 0.5f) + 0.1f;
                float3 n = normalize(float3(top(p.x - e, p.y) - top(p.x + e, p.y), top(p.x, p.y - e) - top(p.x, p.y + e), 2 * e));
                const float3 face = onStone ? stone.n : n;
                float3 hue, own(0, 0, 0); float gloss = 0.9f, shine = 0.0f, hollow = 0.0f;
                const Rocky here = rockAt(p.x, p.y);
                const float3 across = normalize(cross(face, way)), along = cross(face, across);
                const auto rocky = [&](float glass, float stain) { return VolcanoRock(p, face, across * (hit * cone), along * (hit * cone / max(0.12f, -dot(face, way))), glass, stain); };
                const int cx = clamp(int(p.x), 0, S - 1), cy = clamp(int(p.y), 0, S - 1), kind = Kind[size_t(cy * S + cx)] & 127;
                if (onStone) {
                    const VrRock k = rocky(stone.glass, 0.35f * here.stain);
                    n = normalize(face + k.Bump); hue = k.Hue; gloss = k.Rough; shine = k.Shine; hollow = k.Hollow;
                } else if (on) {
                    const auto skin = [&](float x, float y) { const Seen s = lavaAt(x, y); return LavaSkin(float2(x, y), float2(s.vx, s.vy), s.heat, s.crust, s.melt > 0.02f ? 1.0f : 0.0f, clock); };
                    const VoSkin k = skin(p.x, p.y);
                    const float d = max(0.08f, 0.7f * Wide);
                    const float hx = skin(p.x + d, p.y).Height - k.Height, hy = skin(p.x, p.y + d).Height - k.Height;
                    n = normalize(n + float3(-hx / d, -hy / d, 0) * 0.9f);
                    hue = k.Hue;
                    own = k.Glow;
                } else if (tree > 0.4f) {
                    const float2 q = noiseAt(float3(p.x / 5, p.y / 5, p.z / 5)); hue = lerp(float3(0.018f, 0.035f, 0.010f), float3(0.060f, 0.085f, 0.022f), q.y * (0.5f + 0.5f * rnd(int(p.x / 4), int(p.y / 4), 9)));
                    n = normalize(n + float3(q.x - 0.5f, q.y - 0.5f, 0.3f) * 0.9f);
                } else {
                    const auto tile = [&](const Tex& T, float m) { const float4 x = T.at(p.x / m, p.y / m, Wide / m), y = T.at((p.x * 0.8f - p.y * 0.6f) / (m * 2.7f), (p.x * 0.6f + p.y * 0.8f) / (m * 2.7f), Wide / m / 2.7f); return x * 0.6f + y * 0.4f; };
                    const float2 big = noiseAt(float3(p.x / 90, p.y / 90, 0.3f));
                    float bare = (kind == 4 || kind == 3) && here.on < 0.01f ? 1.0f : 0.0f;
                    if (kind == 1) bare = 0.0f;
                    const float4 g = tile(Soil, 5), s = tile(Bare, 4), r = tile(Rock, 9);
                    const float steep = smoothstep(0.80f, 0.62f, n.z);
                    const float4 b4 = lerp(s * (0.55f + 0.5f * big.y), r * 0.55f, steep);
                    const float4 m = lerp(g, b4, bare);
                    hue = float3(m.x, m.y, m.z) * (0.40f + 0.3f * big.x);
                    const float dd = max(0.1f, Wide); const Tex& T = bare > 0.5f ? Bare : Soil;
                    const float hh = T.at(p.x / 4, p.y / 4, Wide / 4).w;
                    n = normalize(n + float3(hh - T.at((p.x + dd) / 4, p.y / 4, Wide / 4).w, hh - T.at(p.x / 4, (p.y + dd) / 4, Wide / 4).w, 0) * (0.28f / dd));
                    // The game's ground: the volcano's rock over whatever else is there, its edge as broken as the rock is.
                    const float take = smoothstep(0.30f, 0.45f, here.on + (wob.y - 0.5f) * 0.4f);
                    if (take > 0.01f) {
                        const VrRock k = rocky(here.glass, here.stain);
                        n = normalize(lerp(n, face + k.Bump, take)); hue = lerp(hue, k.Hue, take); gloss = lerp(0.9f, k.Rough, take); shine = k.Shine * take; hollow = k.Hollow * take;
                    }
                    if (p.z < water + 0.05f && kind == 1) hue = float3(0.02f, 0.05f, 0.06f);
                }
                // The sun, past hills, trees and smoke.
                float sun = max(saturate(dot(n, Sun)), shine > 0 && dot(face, Sun) > -0.2f ? 1e-3f : 0.0f), clear = 1;
                const float lean = sun;
                if (sun > 0 && hit < 260 && stoneHit(p + face * 0.004f, Sun, 9).t > 0) sun = 0;
                if (sun > 0) for (float g = 1.0f; g < 260; g *= 1.35f) { const float3 q = p + float3(0, 0, 0.3f) + Sun * g; const float gap = q.z - top(q.x, q.y); if (gap < 0) { sun *= saturate(1 + gap / (0.03f * g + 0.3f)); if (sun < 0.01f) break; } }
                clear = lean > 0 ? sun / lean : 0.0f;
                float open = (0.5f + 0.5f * n.z) * (1 - 0.7f * hollow);
                if (tree > 0.4f) open *= 0.45f + 0.55f * saturate(tree / 9);
                else open *= 1 - 0.55f * saturate(0.25f * (top(p.x + 3, p.y) + top(p.x - 3, p.y) + top(p.x, p.y + 3) + top(p.x, p.y - 3)) - p.z) / 1.0f * 0.8f;
                float3 lit = SunLight * sun + SkyLight * max(open, 0.12f);
                for (const Lamp& q : lamps) { const float3 d = q.at - p; const float dd = dot(d, d) + 60; lit += q.light * (saturate(dot(n, d) / sqrt(dd) * 0.8f + 0.2f) / dd); }
                { const float3 d = vent + float3(0, 0, 45) - p; const float dd = dot(d, d) + 900; lit += float3(1, 0.3f, 0.06f) * (9000 * st[2] / dd * saturate(dot(n, d) / sqrt(dd) * 0.8f + 0.2f)) * 0.12f; }
                c = hue * lit + own;
                if (shine > 0) {
                    // What it mirrors: the sun as a small bright spot, the sky, or the dark rock next to it.
                    if (dot(n, way) > -0.05f) n = normalize(n - way * (dot(n, way) + 0.05f));
                    const float a2 = pow(max(gloss, 0.05f), 4.0f), nv = saturate(-dot(n, way)), nl = saturate(dot(n, Sun));
                    const float3 half = normalize(Sun - way); const float nh = saturate(dot(n, half)), d = nh * nh * (a2 - 1) + 1;
                    const float fr = 0.08f * shine + (1 - 0.08f * shine) * pow(1 - saturate(-dot(way, half)), 5.0f);
                    const float k = gloss * gloss * 0.5f, vis = 1 / (4 * (nl * (1 - k) + k) * (nv * (1 - k) + k) + 1e-3f);
                    c += SunLight * (min(a2 / (3.1416f * d * d), 400.0f) * fr * vis * nl * clear);
                    const float3 back = way - n * (2 * dot(way, n));
                    float seen = smoothstep(-0.10f, 0.25f, back.z);
                    if (gloss < 0.5f && hit < 60 && stoneHit(p + face * 0.004f, back, 4).t > 0) seen *= 0.15f;
                    for (float g = 1.5f; g < 60 && seen > 0.05f && gloss < 0.5f; g *= 1.7f) { const float3 q = p + back * g; if (q.z < top(q.x, q.y)) seen *= 0.3f; }
                    const float env = (0.08f * shine + (max(1 - gloss, 0.08f * shine) - 0.08f * shine) * pow(1 - nv, 5.0f)) * (1 - 0.5f * gloss) * (1 - hollow);
                    float3 mirror = lerp(SkyLight * 0.10f, sky(normalize(back + float3(0, 0, 0.3f * gloss))), seen);
                    const float3 v2 = vent + float3(0, 0, 20) - p; const float dv = length(v2);
                    mirror += float3(1, 0.3f, 0.06f) * (st[2] * 0.5f * smoothstep(0.90f - 0.1f * gloss, 1.0f, dot(back, v2) / dv) * seen);
                    c += mirror * env;
                }
                const float air = 1 - exp(-hit * haze);
                c = lerp(c, SkyLight * 1.1f + SunLight * 0.06f + float3(1, 0.3f, 0.07f) * (0.03f * st[2]), air);
                depth[size_t(py * w + px)] = hit;
            } else depth[size_t(py * w + px)] = 6000;
            const float jitter = frac(52.9829189f * frac(0.06711056f * float(px) + 0.00583715f * float(py)));
            const float4 s = VolcanoPlume(eye - vent, way, depth[size_t(py * w + px)], 48, st[3], st[1], st[2], ash, wind, clock, 0.37f, 0, 72, jitter, Sun, SunLight, SkyLight);
            pix[size_t(py * w + px)] = c * (1 - s.w) + float3(s.x, s.y, s.z);
        }
        // What flies, over all that.
        for (const Clot& k : clots) {
            const auto shot = [&](float3 p, float& x, float& y) { const float3 d = p - eye; const float z = dot(d, F); if (z < 1) return -1.0f; x = (dot(d, R) / z / lens + 1) * 0.5f * float(w); y = (1 - dot(d, U) / z / lens * float(w) / float(h)) * 0.5f * float(h); return z; };
            float x0, y0, x1, y1; const float z = shot(k.a, x0, y0); if (z < 0 || shot(k.b, x1, y1) < 0) continue;
            const float r0 = k.r / z / lens * 0.5f * float(w), r = max(r0, 0.55f), pale = min(1.0f, r0 * r0 / (r * r) * 1.6f + 0.12f);
            const float3 g = VoGlow(k.heat) * (1.3f * pale);
            for (int y = int(min(y0, y1) - r - 2); y <= int(max(y0, y1) + r + 2); ++y) for (int x = int(min(x0, x1) - r - 2); x <= int(max(x0, x1) + r + 2); ++x) if (x >= 0 && y >= 0 && x < w && y < h && depth[size_t(y * w + x)] > z - 3) {
                const float dx = x1 - x0, dy = y1 - y0, u = saturate(((float(x) + 0.5f - x0) * dx + (float(y) + 0.5f - y0) * dy) / max(dx * dx + dy * dy, 1e-4f));
                const float ex = float(x) + 0.5f - x0 - u * dx, ey = float(y) + 0.5f - y0 - u * dy, q = saturate(r + 0.5f - sqrt(ex * ex + ey * ey));
                pix[size_t(y * w + x)] += g * q;
            }
        }
        // The eye's own: a little bloom, then the film's curve.
        const int bw = w / 4, bh = h / 4; std::vector<float3> bl(size_t(bw) * bh), tmp(bl.size());
        for (int y = 0; y < bh; ++y) for (int x = 0; x < bw; ++x) { float3 s; for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) s += min(max(pix[size_t((y * 4 + j) * w + x * 4 + i)] * expose - float3(0.8f, 0.8f, 0.8f), float3(0, 0, 0)), float3(9, 9, 9)); bl[size_t(y * bw + x)] = s / 16.0f; }
        for (int pass = 0; pass < 2; ++pass) for (int ax = 0; ax < 2; ++ax) {
            for (int y = 0; y < bh; ++y) for (int x = 0; x < bw; ++x) { float3 s; float ws = 0; for (int k = -9; k <= 9; ++k) { const int xx = clamp(x + (ax ? 0 : k), 0, bw - 1), yy = clamp(y + (ax ? k : 0), 0, bh - 1); const float g = exp(-float(k * k) / 30.0f); s += bl[size_t(yy * bw + xx)] * g; ws += g; } tmp[size_t(y * bw + x)] = s / ws; }
            bl.swap(tmp);
        }
        std::vector<uint8_t> img(size_t(w) * h * 3);
        const auto curve = [](float x) { x = max(0.0f, x); x = (x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f); return pow(saturate(x), 1 / 2.2f); };
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            const float fx = clamp((float(x) + 0.5f) / 4 - 0.5f, 0.0f, float(bw) - 1.01f), fy = clamp((float(y) + 0.5f) / 4 - 0.5f, 0.0f, float(bh) - 1.01f); const int i = int(fx), j = int(fy); const float a = fx - float(i), b = fy - float(j);
            const float3 g = (bl[size_t(j * bw + i)] * (1 - a) + bl[size_t(j * bw + i + 1)] * a) * (1 - b) + (bl[size_t((j + 1) * bw + i)] * (1 - a) + bl[size_t((j + 1) * bw + i + 1)] * a) * b;
            float3 c = pix[size_t(y * w + x)] * expose + g * 0.22f;
            const float m = max(c.x, max(c.y, c.z)); if (m > 1) c = lerp(c, float3(m, m, m), saturate((m - 1) * 0.035f));
            uint8_t* o = &img[size_t(y * w + x) * 3]; o[0] = uint8_t(curve(c.x) * 255.0f); o[1] = uint8_t(curve(c.y) * 255.0f); o[2] = uint8_t(curve(c.z) * 255.0f);
        }
        f = fopen((out + name + ".ppm").c_str(), "wb"); if (!f) return 1; fprintf(f, "P6 %d %d 255\n", w, h); fwrite(img.data(), 1, img.size(), f); fclose(f);
        Crown = Tall;
    }
}
