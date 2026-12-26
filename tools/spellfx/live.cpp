// The game's live fire (LiveGasKernels.ush, LiveGasPlan.h: the same text the graphics card runs) worked out in the cloud:
//   g++ -O3 -march=native -fopenmp -fsingle-precision-constant -std=c++20 tools/spellfx/live.cpp -o live -lz && ./live <scene.txt> <out folder> [seconds] [reach]
// A scene, one thing a line, metres, the burst at x y z of "heart":
//   cold x y z dx dy dz speed radius: icy wind out of there, that way (then `reach` is how far it goes, 8)
//   ink x y z shuts: a starless maw there on the floor, `reach` wide, that shuts after so many seconds
//   go x y z: whoever casts runs on, and the mouth of the wind with them, m/s
//   shove metres t0 seconds: the bodies are driven on along y from t0 on
//   heart x y z | wind x y | sun x y z | seed n | box x0 y0 z0 x1 y1 z1 | body ax ay az bx by bz fat vx vy vz | turned box: rbox cx cy z0 hx hy z1 degrees
// Writes one file for each thirtieth of a second (magic LIV1; cells; low x y z; cell; what KShow writes, both, a byte each).
#include "../../game/Plugins/LiveGas/Source/LiveGas/Public/LiveGasPlan.h"
#include "hlsl.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <zlib.h>

struct Body { float4 a, b, c; };
struct Solid { float x, y, hx, hy, z0, z1, turn; };
struct Pressure { int n; std::vector<float> d; float get(int3 p) const { return d[size_t(p.x + n * (p.y + n * p.z))]; } };

static int3 Size; static float Cell, Dt, OldCell, Ball, Blow, Way, Whirl = 9.0f, Rough, Quick, Dusty = 1.0f, Scale, Clock; static float3 Low, OldLow, Heart, Ring, Wind, Sun(0.4f, 0.3f, 0.85f); static float4 JetAt, JetWay; static int Seed = 5, Bodies = 0, Chunks = 0, Turn = 0;
static Body bodies[32], chunks[32]; static float shove[3] = {0, 0, 1}; static float3 Goes(0, 0, 0);
static const Volume *Walls, *OpenIn, *VelIn, *GasIn, *VelFrom, *GasFrom, *VelOn, *GasOn, *VelBack, *GasBack, *CurlIn, *WantIn, *LampIn;
static Volume *OutA, *OutB, *OutR; static Pressure* Press;
#define BodyA(i) bodies[i].a
#define BodyB(i) bodies[i].b
#define BodyC(i) bodies[i].c
#define ChunkA(i) chunks[i].a
#define ChunkB(i) chunks[i].b
#define GET(t, p) (t)->get(p)
#define TAP(t, q) (t)->tap(q)
#define TAPL(t, q) (t)->tap(q)
#define PUT(t, p, v) put(t, p, v)
#define GETP(p) Press->get(p)
#define PUTP(p, v) Press->d[size_t((p).x + Press->n * ((p).y + Press->n * (p).z))] = (v)
#define OUT(t) t&
static inline void put(Volume* t, int3 p, float4 v) { t->d[t->at(p.x, p.y, p.z)] = v; }
static inline void put(Volume* t, int3 p, float v) { t->d[t->at(p.x, p.y, p.z)] = float4(v, 0, 0, 0); }
#include "../../game/Plugins/LiveGas/Shaders/Private/LiveGasKernels.ush"

template <class F> static void run(int n, F f) {
#pragma omp parallel for schedule(dynamic, 2)
    for (int z = 0; z < n; ++z) for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) f(int3(x, y, z));
}

int main(int argc, char** argv) {
    if (argc < 3) return 1;
    const float perSecond = argc > 5 ? std::strtof(argv[5], nullptr) : 30.0f, seconds = argc > 3 ? std::strtof(argv[3], nullptr) : 3.0f, reach = argc > 4 ? std::strtof(argv[4], nullptr) : 4.5f;
    bool cold = false, ink = false; float shuts = 1e9f; std::vector<Solid> solids; Heart = float3(0, 0, 0.5f);
    FILE* f = fopen(argv[1], "r"); if (!f) return 1;
    char line[400];
    while (fgets(line, sizeof line, f)) {
        float v[12] = {}; char what[32] = "";
        const int got = sscanf(line, "%31s %f %f %f %f %f %f %f %f %f %f", what, v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7, v + 8, v + 9);
        const std::string w = what; if (got < 2) continue;
        if (w == "heart") Heart = float3(v[0], v[1], v[2]);
        if (w == "cold") { cold = true; Heart = float3(v[0], v[1], v[2]); const float3 way = normalize(float3(v[3], v[4], v[5])); JetWay = float4(way.x, way.y, way.z, v[6]); JetAt = float4(v[0], v[1], v[2], v[7]); }
        if (w == "ink") { ink = true; Heart = float3(v[0], v[1], v[2]); shuts = v[3]; }
        if (w == "go") Goes = float3(v[0], v[1], v[2]);
        if (w == "shove") for (int k = 0; k < 3; ++k) shove[k] = v[k];
        if (w == "wind") Wind = float3(v[0], v[1], 0);
        if (w == "sun") Sun = float3(v[0], v[1], v[2]);
        if (w == "seed") Seed = int(v[0]);
        if (w == "box") solids.push_back({(v[0] + v[3]) / 2, (v[1] + v[4]) / 2, (v[3] - v[0]) / 2, (v[4] - v[1]) / 2, v[2], v[5], 0});
        if (w == "rbox") solids.push_back({v[0], v[1], v[3], v[4], v[2], v[5], v[6] * 0.0174533f});
        if (w == "body" && Bodies < 24) { bodies[Bodies].a = float4(v[0], v[1], v[2], v[6]); bodies[Bodies].b = float4(v[3], v[4], v[5], 0); bodies[Bodies++].c = float4(v[7], v[8], v[9], 0); }
    }
    fclose(f); Sun = normalize(Sun); Scale = reach / 4.5f;
    const int n = LiveGasPlan::Cells, L = LiveGasPlan::Levels;
    Volume walls(n), V(n), G(n), V1(n), G1(n), V2(n), G2(n), curl(n), lampA(n / 4), lampB(n / 4), lamp0(n / 4), look(n), more(n);
    std::vector<Volume> open, want, left; std::vector<Pressure> press;
    for (int l = 0; l < L; ++l) { const int k = n >> l; open.emplace_back(k); want.emplace_back(k); left.emplace_back(k); press.push_back({k, std::vector<float>(size_t(k) * size_t(k) * size_t(k))}); }
    const auto place = [&](float t) { if (ink) { Cell = LiveGasPlan::Ink::CellOf(reach); Low = float3(Heart.x - 64 * Cell, Heart.y - 64 * Cell, Heart.z); return; } if (cold) { Cell = LiveGasPlan::Cold::CellOf(reach); Low = float3(LiveGasPlan::Cold::LowOf(Heart.x, JetWay.x, reach, false), LiveGasPlan::Cold::LowOf(Heart.y, JetWay.y, reach, false), LiveGasPlan::Cold::LowOf(Heart.z, JetWay.z, reach, true)); return; } Cell = LiveGasPlan::CellAt(t, reach); Low = float3(Heart.x + LiveGasPlan::LowAt(t, reach, Wind.x), Heart.y + LiveGasPlan::LowAt(t, reach, Wind.y), 0); };
    const auto wall = [&] {
        Size = int3(n, n, n); run(n, [&](int3 p) { const float3 m = Metres(p); float in = 0; for (const Solid& s : solids) { const float dx = m.x - s.x, dy = m.y - s.y, c = cos(s.turn), q = sin(s.turn); if (abs(dx * c + dy * q) < max(s.hx, Cell * 0.55f) && abs(-dx * q + dy * c) < max(s.hy, Cell * 0.55f) && m.z > s.z0 && m.z < s.z1) in = 1; } put(&walls, p, in); });
    };
    const auto opening = [&] {
        Size = int3(n, n, n); Walls = &walls; OutA = &open[0]; run(n, KOpen);
        for (int l = 1; l < L; ++l) { OpenIn = &open[size_t(l - 1)]; OutA = &open[size_t(l)]; run(n >> l, KOpenDown); }
        OpenIn = &open[0];
    };
    LiveGasPlan::FPiece flying[LiveGasPlan::Pieces]; LiveGasPlan::Throw(flying, Heart.z, reach, unsigned(Seed));
    const auto solid = [&](float x, float y, float z) { const float3 q = (float3(x, y, z) - Low) / Cell; const int3 c{int(std::floor(q.x)), int(std::floor(q.y)), int(std::floor(q.z))}; return z < 0.06f || walls.get(c).x > 0.5f; };
    place(0); wall(); opening(); Ball = LiveGasPlan::BallOf(reach); OutA = &V; OutB = &G; const float jet = JetWay.w; if (cold || ink) run(n, KStill); else run(n, KLight);
    float t = 0; int frame = 0, stage = 0; double busy = 0; int steps = 0;
    const auto write = [&] {
        GasIn = &G; OpenIn = &open[0]; OutR = &lamp0; run(n / 4, KLamp); lampA = lamp0; WantIn = &lamp0;
        for (int i = 0; i < 8; ++i) { LampIn = &lampA; OutR = &lampB; run(n / 4, KGlow); std::swap(lampA, lampB); }
        LampIn = &lampA; OutA = &look; OutB = &more; run(n, KShow);
        std::vector<uint8_t> raw; raw.reserve(size_t(n) * n * n * 6);
        for (const Volume* o : {&look, &more}) for (const float4& c : o->d) { raw.push_back(uint8_t(saturate(c.x) * 255 + 0.5f)); raw.push_back(uint8_t(saturate(c.y) * 255 + 0.5f)); if (o == &look) { raw.push_back(uint8_t(saturate(c.z) * 255 + 0.5f)); raw.push_back(uint8_t(saturate(c.w) * 255 + 0.5f)); } }
        uLongf m = compressBound(uLong(raw.size())); std::vector<uint8_t> packed(m); compress2(packed.data(), &m, raw.data(), uLong(raw.size()), 1);
        const std::string name = std::string(argv[2]) + "/" + std::to_string(1000 + frame) + ".liv"; FILE* o = fopen(name.c_str(), "wb"); if (!o) return;
        const float head[5] = {Low.x, Low.y, Low.z, Cell, t}; fwrite("LIV1", 4, 1, o); fwrite(&n, 4, 1, o); fwrite(head, 4, 5, o); fwrite(packed.data(), 1, m, o); fclose(o);
        // How big it is to the eye: the flames, and the smoke and dust.
        float wide = 0, tall = 0, smoke = 0, hot = 0, dust = 0, foot = 0; int count = 0;
        for (int z = 0; z < n; ++z) for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) { const float4 k = G.d[G.at(x, y, z)]; const float3 p = Metres(int3(x, y, z)); const float r = length(float2(p.x - Heart.x, p.y - Heart.y)); if (k.x > 0.35f && k.z + k.y > 0.05f) { ++count; wide = max(wide, r); tall = max(tall, p.z); if (p.z < 0.5f) foot = max(foot, r); } if (k.z > 0.08f) smoke = max(smoke, r); if (k.w > 0.08f) dust = max(dust, r); hot = max(hot, k.x); }
        fprintf(stderr, "%.3f s cell %.3f: fire %.1f m out (%.1f at the ground, a ball of %.2f), top %.1f m, hottest %.2f, smoke %.1f, dust %.1f m, step %.0f ms\n", double(t), double(Cell), double(wide), double(foot), double(std::cbrt(float(count) * Cell * Cell * Cell * 0.2387f)), double(tall), double(hot), double(smoke), double(dust), busy / max(steps, 1) * 1000);
        ++frame;
    };
    write();
    while (t < seconds - 0.0001f) {
        const auto from = std::chrono::steady_clock::now();
        if (!cold && !ink && LiveGasPlan::StageOf(t) != stage) {
            stage = LiveGasPlan::StageOf(t); OldLow = Low; OldCell = Cell; place(t); wall(); opening(); VelIn = &V; GasIn = &G; OutA = &V1; OutB = &G1; run(n, KAgain); std::swap(V, V1); std::swap(G, G1);
        }
        Dt = LiveGasPlan::StepFor(t, std::max(float(frame) / perSecond - t, 0.001f), 6); if (Dt <= 0) Dt = LiveGasPlan::StepAt(t); Blow = LiveGasPlan::BlowAt(t, Dt, reach); Rough = max(0.0f, 1 - t / 0.35f); Quick = 1.0f; Clock = t; Ring = float3(LiveGasPlan::FrontAt(t, reach), LiveGasPlan::FrontPull(t), 0);
        if (cold) { const float owed = std::max(float(frame) / perSecond - t, 0.001f), usual = LiveGasPlan::Cold::StepAt(t); Dt = owed / float(std::max(1, int(owed / usual + 0.749f))); JetWay.w = LiveGasPlan::Cold::SpeedAt(t, jet); if (t < LiveGasPlan::Cold::Blows) { JetAt.x += Goes.x * Dt; JetAt.y += Goes.y * Dt; JetAt.z += Goes.z * Dt; } }
        if (ink) { Dt = LiveGasPlan::Ink::StepFor(t, std::max(float(frame) / perSecond - t, 0.001f), 6); if (Dt <= 0) Dt = std::max(float(frame) / perSecond - t, 0.001f); JetAt = float4(Heart.x, Heart.y, Heart.z, LiveGasPlan::Ink::WideAt(t, reach)); JetWay = float4(0, 0, 0, t < shuts ? 1.0f : 0.0f); }
        VelIn = &V; GasIn = &G; VelFrom = &V; GasFrom = &G; Way = 1; OutA = &V1; OutB = &G1; run(n, KCarry);
        VelFrom = &V1; GasFrom = &G1; Way = -1; OutA = &V2; OutB = &G2; run(n, KCarry);
        VelOn = &V1; GasOn = &G1; VelBack = &V2; GasBack = &G2; Volume V3(n), G3(n); OutA = &V3; OutB = &G3; run(n, KPutRight);
        VelIn = &V3; OutA = &curl; run(n, KCurl); CurlIn = &curl; GasIn = &G3;
        Chunks = 0; if (!cold && !ink) for (LiveGasPlan::FPiece& c : flying) { LiveGasPlan::Step(c, Dt, solid); if (c.Heat > 0.3f) { chunks[Chunks].a = float4(c.WasX, c.WasY, c.WasZ, c.Fat); chunks[Chunks++].b = float4(c.X, c.Y, c.Z, c.Heat); } }
        OutA = &V; OutB = &G; if (ink) run(n, KInk); else if (cold) run(n, KCold); else run(n, KBurn);
        VelIn = &V; OutR = &want[0]; run(n, KWant);
        const float cell = Cell;
        const auto smooth = [&](size_t l, int times) { Press = &press[l]; OpenIn = &open[l]; WantIn = &want[l]; for (int i = 0; i < times * 2; ++i) { Turn = i & 1; run(n >> l, KSmooth); } };
        std::fill(press[0].d.begin(), press[0].d.end(), 0.0f);
        for (int cycle = 0; cycle < LiveGasPlan::RoundsAt(t); ++cycle) {
            for (int l = 0; l + 1 < L; ++l) {
                Size = int3(n >> l, n >> l, n >> l); Cell = cell * float(1 << l); smooth(size_t(l), 2); OutR = &left[size_t(l)]; run(n >> l, KLeft);
                const int3 fine = Size; (void)fine; WantIn = &left[size_t(l)]; OutR = &want[size_t(l + 1)]; Press = &press[size_t(l + 1)]; run(n >> (l + 1), KDown);
            }
            Size = int3(n >> (L - 1), n >> (L - 1), n >> (L - 1)); Cell = cell * float(1 << (L - 1)); smooth(size_t(L - 1), 12);
            for (int l = L - 2; l >= 0; --l) {
                Size = int3(n >> l, n >> l, n >> l); Cell = cell * float(1 << l); Volume up(n >> (l + 1)); for (size_t i = 0; i < up.d.size(); ++i) up.d[i].x = press[size_t(l + 1)].d[i];
                WantIn = &up; Walls = &open[size_t(l + 1)]; Press = &press[size_t(l)]; OpenIn = &open[size_t(l)]; run(n >> l, KUp); smooth(size_t(l), 2);
            }
        }
        Size = int3(n, n, n); Cell = cell; Press = &press[0]; OpenIn = &open[0];
        if (std::getenv("LIVE_CHECK")) { WantIn = &want[0]; OutR = &left[0]; run(n, KLeft); double a = 0, b = 0; float fast = 0; for (const float4& c : want[0].d) a += double(c.x) * double(c.x); for (const float4& c : left[0].d) b += double(c.x) * double(c.x); for (const float4& c : V.d) fast = max(fast, max(abs(c.x), abs(c.y))); fprintf(stderr, "  asked %.0f, left %.0f, fastest %.0f m/s\n", std::sqrt(a), std::sqrt(b), double(fast)); }
        VelIn = &V; OutA = &V1; run(n, KSettle); std::swap(V, V1);
        if (shove[0] > 0) { const float u = saturate((t - shove[1]) / shove[2]); for (int i = 0; i < Bodies; ++i) bodies[i].c.y = t < shove[1] || u >= 1 ? 0 : shove[0] * 2 * (1 - u) / shove[2]; }
        bool moved = false; for (int i = 0; i < Bodies; ++i) { const float3 go = BodySpeed(i) * Dt; if (length(go) > 0) moved = true; bodies[i].a.x += go.x; bodies[i].b.x += go.x; bodies[i].a.y += go.y; bodies[i].b.y += go.y; }
        if (moved) opening();
        t += Dt; ++steps; busy += std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
        if (t + 0.0001f >= float(frame) / perSecond) write();
    }
}
