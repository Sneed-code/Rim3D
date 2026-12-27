// A wild fire (docs/design/wild-fire.md) worked out and drawn in the cloud, with the very text the graphics card runs:
//   g++ -O3 -march=native -ffast-math -fopenmp -fsingle-precision-constant -std=c++20 tools/wildfire/preview.cpp -o wildfire
//   ./wildfire <scene.txt> <out folder>
// A scene, one thing a line, metres:
//   burn x0 y0 x1 y1 arrives leaves flames lasts: that ground burns from then to then, flames that high (m), stuff that lasts (0 to 1)
//   line y0 speed flames lasts x0 x1: a fire line along x that starts at y0 and goes that fast toward +y
//   near x y (the middle of the near box; none: no near box) | box x0 y0 z0 x1 y1 z1 | body ax ay az bx by bz fat vx vy [burns 0 to 1] [1: air goes through]: that is where it is at the first frame
//   track file: where every body is, 60 times a second from the first frame on (ax ay az bx by bz of each, floats)
//   flame x y z tall wide leanx leany vx vy loose: one flame by itself (the kit's SetFlame), over the rest
//   wind x y | sun x y z | day sunR sunG sunB skyR skyG skyB | bright b | clear c | warm seconds before the first frame | film seconds a-second
//   eye x y z tx ty tz lens w h [depth.f32]: metres along the ray to the first solid thing (none: flat ground)
//   distant 1: the near box is worked out but not drawn, as for an eye farther off
//   smooth n: each picture is the mean of n, as the screen's own smoothing over the last frames has it; a depth with %d in its name is one a frame
//   set name value: Steps, Rich, Lift, Whirl, Rough, Sooty, DarkSmoke
//   again: with a third argument, only draws the last frame once more from what <out folder>/state holds, after a change to the look
// Writes for each frame <n>.f32 (premultiplied rgb and cover), <n>.map (what KMap left: 1024 x 1024 x 4 bytes) and says how long a step took.
#include "../../game/Plugins/WildFire/Source/WildFire/Public/WildFirePlan.h"
#include "gpu.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

struct Body { float4 a, b, c; };
struct Pressure { int3 n; std::vector<float> d; float get(int3 p) const { return d[size_t(p.x + n.x * (p.y + n.y * p.z))]; } };

static int3 Size, Shift; static int Mode = 0, Fresh = 0, Bodies = 0, Turn = 0, MapTexels = WildFirePlan::MapTexels, ReachTexels = WildFirePlan::ReachTexels;
static float Cell, Dt, Way, Whirl = 14, Rough = 13, Lift = 13, Rich = 9, Sooty = 0.05f, Dark = 1.6f, Clock = 0, MapTexel = WildFirePlan::MapTexel;
static float3 Low, Wind, Sun(0.3f, 0.2f, 0.9f); static float2 MapLow(-256, -256), CellsLow(-256, -256); static Body bodies[32];
static const Volume *Walls, *OpenIn, *VelIn, *GasIn, *VelFrom, *GasFrom, *VelOn, *GasOn, *VelBack, *GasBack, *CurlIn, *WantIn, *LampIn;
static const Plane *MapIn, *ReachIn, *CellsIn; static Plane* OutMap; static Volume *OutA, *OutB, *OutR; static Bytes *OutBytes; static Pressure* Press;
#define BodyA(i) bodies[i].a
#define BodyB(i) bodies[i].b
#define BodyC(i) bodies[i].c
#define GET(t, p) (t)->get(p)
#define TAP(t, q) (t)->tap(q)
#define TAPL(t, q) (t)->tap(q)
#define GET2(t, p) (t)->get(p)
#define TAP2(t, q) (t)->tap(q)
#define PUT(t, p, v) put(t, p, v)
#define PUT2(t, p, v) (t)->d[size_t((p).y) * size_t((t)->n) + size_t((p).x)] = (v)
#define GETP(p) Press->get(p)
#define PUTP(p, v) Press->d[size_t((p).x + Press->n.x * ((p).y + Press->n.y * (p).z))] = (v)
#define OUT(t) t&
static inline void put(Volume* t, int3 p, float4 v) { if (OutBytes && t == OutA) OutBytes->put(p, v); else t->d[t->at(p.x, p.y, p.z)] = v; }
static inline void put(Volume* t, int3 p, float v) { t->d[t->at(p.x, p.y, p.z)] = float4(v, 0, 0, 0); }
#include "../../game/Plugins/WildFire/Shaders/Private/WildFireSolver.ush"

struct Seen { const Bytes *near, *stock, *smoke; const Plane *map, *reach, *ground; };
#define WF_ARGS const Seen &S,
#define WF_PASS S,
#define WF_ONE_ARGS const Seen &S,
#define WF_ONE_PASS S,
#define NEAR(u) S.near->at(u)
#define STOCK(u) S.stock->at(u)
#define SMOKE(u) S.smoke->at(u)
#define MAP(u) S.map->at(u)
#define REACH(u) S.reach->at(u)
#define GROUND(u) float4()
#include "../../game/Plugins/WildFire/Shaders/Private/WildFireLook.ush"

template <class F> static void run(int3 s, F f) {
#pragma omp parallel for collapse(2) schedule(dynamic, 8)
    for (int z = 0; z < s.z; ++z) for (int y = 0; y < s.y; ++y) for (int x = 0; x < s.x; ++x) f(int3(x, y, z));
}
template <class F> static void run2(int n, F f) {
#pragma omp parallel for schedule(dynamic, 8)
    for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) f(int2(x, y));
}
static int3 half(int3 n, int l) { return int3(n.x >> l, n.y >> l, n.z >> l); }

struct Box {
    static constexpr int L = WildFirePlan::Levels;
    int mode; int3 N; float cell; float3 low; bool fresh = true;
    Volume walls, V, G, V1, G1, V2, G2, V3, G3, curl, lamp, a, b; std::vector<Volume> open, want, left, up; std::vector<Pressure> press; double busy = 0; int steps = 0; double hottest = 0;
    Box(WildFirePlan::EBox which, WildFirePlan::FBoxSize s) : mode(int(which)), N(s.X, s.Y, s.Z), cell(s.Cell), walls(N), V(N), G(N), V1(N), G1(N), V2(N), G2(N), V3(N), G3(N), curl(N), lamp(half(N, 2)), a(half(N, 2)), b(half(N, 2)) {
        for (int l = 0; l < L; ++l) { const int3 k = half(N, l); open.emplace_back(k); want.emplace_back(k); left.emplace_back(k); up.emplace_back(k); press.push_back({k, std::vector<float>(size_t(k.x) * size_t(k.y) * size_t(k.z))}); }
    }
    void set() { Mode = mode; Size = N; Cell = cell; Low = low; Dark = mode == 2 ? 0.55f : 1.6f; Shift = int3(); OpenIn = &open[0]; OutBytes = nullptr; }
    void opening() {
        set(); Walls = &walls; OutA = &open[0]; run(N, KOpen);
        for (int l = 1; l < L; ++l) { OpenIn = &open[size_t(l - 1)]; OutA = &open[size_t(l)]; run(half(N, l), KOpenDown); }
    }
    void step(float dt, float clock) {
        const auto from = std::chrono::steady_clock::now();
        set(); Dt = dt; Clock = clock;
        if (fresh) { opening(); set(); Fresh = 1; VelIn = &V1; GasIn = &G1; OutA = &V; OutB = &G; run(N, KMove); Fresh = 0; fresh = false; }
        VelIn = &V; GasIn = &G; VelFrom = &V; GasFrom = &G; Way = 1; OutA = &V1; OutB = &G1; run(N, KCarry);
        VelFrom = &V1; GasFrom = &G1; Way = -1; OutA = &V2; OutB = &G2; run(N, KCarry);
        VelOn = &V1; GasOn = &G1; VelBack = &V2; GasBack = &G2; OutA = &V3; OutB = &G3; run(N, KPutRight);
        VelIn = &V3; OutA = &curl; run(N, KCurl); CurlIn = &curl; GasIn = &G3; OutA = &V; OutB = &G; run(N, KBurn);
        VelIn = &V; OutR = &want[0]; run(N, KWant);
        const auto smooth = [&](size_t l, int times) { Press = &press[l]; OpenIn = &open[l]; WantIn = &want[l]; for (int i = 0; i < times * 2; ++i) { Turn = i & 1; run(half(N, int(l)), KSmooth); } };
        std::fill(press[0].d.begin(), press[0].d.end(), 0.0f);
        for (int l = 0; l + 1 < L; ++l) {
            Size = half(N, l); Cell = cell * float(1 << l); smooth(size_t(l), 2); OutR = &left[size_t(l)]; run(Size, KLeft);
            WantIn = &left[size_t(l)]; OutR = &want[size_t(l + 1)]; Press = &press[size_t(l + 1)]; run(half(N, l + 1), KDown);
        }
        Size = half(N, L - 1); Cell = cell * float(1 << (L - 1)); smooth(size_t(L - 1), 8);
        for (int l = L - 2; l >= 0; --l) {
            Size = half(N, l); Cell = cell * float(1 << l); Volume& u = up[size_t(l + 1)]; for (size_t i = 0; i < u.d.size(); ++i) u.d[i].x = press[size_t(l + 1)].d[i];
            WantIn = &u; Walls = &open[size_t(l + 1)]; Press = &press[size_t(l)]; OpenIn = &open[size_t(l)]; run(Size, KUp); smooth(size_t(l), 2);
        }
        Size = N; Cell = cell; Press = &press[0]; OpenIn = &open[0]; VelIn = &V; OutA = &V1; run(N, KSettle); std::swap(V, V1);
        ++steps; busy += std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
    }
    void show(Bytes& to) {
        set(); GasIn = &G; OutR = &lamp; run(half(N, 2), KLamp); a = lamp; WantIn = &lamp;
        for (int i = 0; i < (mode == 2 ? 16 : 8); ++i) { LampIn = &a; OutR = &b; run(half(N, 2), KGlow); std::swap(a, b); }
        LampIn = &a; OutA = &V2; OutBytes = &to; run(N, KShow); OutBytes = nullptr;
    }
    void keep(Bytes& to, int moment) {
        set(); GasIn = &G; Shift = int3((moment % WildFirePlan::AcrossX) * N.x, (moment / WildFirePlan::AcrossX) * N.y, 0); OutA = &V2; OutBytes = &to; run(N, KKeep); OutBytes = nullptr; Shift = int3();
    }
    void say(const char* what) const {
        float tall[4] = {}, hot = 0, soot = 0; double sum = 0;
        for (int z = 0; z < N.z; ++z) for (int y = 0; y < N.y; ++y) for (int x = 0; x < N.x; ++x) { const float4 k = G.d[G.at(x, y, z)]; hot = max(hot, k.x); soot = max(soot, k.z); sum += double(k.z); const int q = mode == 1 ? (x >= N.x / 2) + 2 * (y >= N.y / 2) : 0; if (k.x > 0.4f) tall[q] = max(tall[q], (float(z) + 0.5f) * cell); }
        fprintf(stderr, "%s: hottest %.2f, thickest soot %.2f, all soot %.1f, flames %.2f %.2f %.2f %.2f m high, %.0f ms a step\n", what, double(hot), double(soot), sum, double(tall[0]), double(tall[1]), double(tall[2]), double(tall[3]), busy / max(steps, 1) * 1000);
    }
};

struct Burn { float x0, y0, x1, y1, from, to, tall, lasts; };
struct Flame { float3 at; float tall, wide; float2 lean; float3 go; float loose, away; };
struct Line { float y0, speed, tall, lasts, x0, x1; };

int main(int argc, char** argv) {
    if (argc < 3) return 1;
    std::vector<Burn> burns; std::vector<Line> lines; std::vector<Flame> flames; std::vector<std::array<float, 6>> boxes; float warm = 20, film = 1, rate = 24, bright = 2.2f, clear = 1; bool close = false; float2 mid; float3 eye(0, -10, 1.7f), tgt(0, 0, 1.5f), sunL, skyL(0.01f, 0.012f, 0.018f); float lens = 28; int W = 640, H = 360; std::string depth; std::map<std::string, float*> knobs{{"Rich", &Rich}, {"Lift", &Lift}, {"Whirl", &Whirl}, {"Rough", &Rough}, {"Sooty", &Sooty}};
    std::vector<float> track; int smooth1 = 1; bool distant = false; float steps = 300; knobs["Steps"] = &steps;
    FILE* f = fopen(argv[1], "r"); if (!f) return 1;
    char line[400];
    while (fgets(line, sizeof line, f)) {
        float v[12] = {}; char what[32] = "", name[32] = "";
        const int got = sscanf(line, "%31s %f %f %f %f %f %f %f %f %f %f %f", what, v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7, v + 8, v + 9, v + 10); const std::string w = what;
        if (w == "set" && sscanf(line, "%*s %31s %f", name, v) == 2 && knobs.count(name)) *knobs[name] = v[0];
        if (char file[256] = ""; w == "track" && sscanf(line, "%*s %255s", file) == 1) { if (FILE* o = fopen(file, "rb")) { for (float q; fread(&q, 4, 1, o) == 1;) track.push_back(q); fclose(o); } }
        if (got < 2) continue;
        if (w == "burn") burns.push_back({v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]});
        if (w == "line") lines.push_back({v[0], v[1], v[2], v[3], v[4], v[5]});
        if (w == "near") { close = true; mid = float2(v[0], v[1]); }
        if (w == "box") boxes.push_back({v[0], v[1], v[2], v[3], v[4], v[5]});
        if (w == "body") { bodies[Bodies].a = float4(v[0], v[1], v[2], v[6]); bodies[Bodies].b = float4(v[3], v[4], v[5], v[9]); bodies[Bodies++].c = float4(v[7], v[8], 0, v[10]); }
        if (w == "flame") flames.push_back({float3(v[0], v[1], v[2]), v[3], v[4], float2(v[5], v[6]), float3(v[7], v[8], 0), v[9], 0});
        if (w == "wind") Wind = float3(v[0], v[1], 0);
        if (w == "sun") Sun = normalize(float3(v[0], v[1], v[2]));
        if (w == "day") { sunL = float3(v[0], v[1], v[2]); skyL = float3(v[3], v[4], v[5]); }
        if (w == "distant") distant = v[0] > 0;
        if (w == "smooth") smooth1 = max(1, int(v[0]));
        if (w == "bright") bright = v[0];
        if (w == "clear") clear = v[0];
        if (w == "warm") warm = v[0];
        if (w == "film") { film = v[0]; rate = v[1]; }
        if (w == "eye") { eye = float3(v[0], v[1], v[2]); tgt = float3(v[3], v[4], v[5]); lens = v[6]; W = int(v[7]); H = int(v[8]); char d[256] = ""; if (sscanf(line, "%*s %*f %*f %*f %*f %*f %*f %*f %*f %*f %255s", d) == 1) depth = d; }
    }
    fclose(f);
    Box stock(WildFirePlan::EBox::Stock, WildFirePlan::Stock), smoke(WildFirePlan::EBox::Smoke, WildFirePlan::Smoke), near1(WildFirePlan::EBox::Near, close ? WildFirePlan::Near : WildFirePlan::FBoxSize{32, 32, 32, 0.085f});
    stock.low = float3(-2.88f, -2.88f, 0); smoke.low = float3(-124.8f, -124.8f, 0); near1.low = float3(mid.x - 0.5f * near1.cell * float(near1.N.x), mid.y - 0.5f * near1.cell * float(near1.N.y), 0);
    if (close) { Low = near1.low; Cell = near1.cell; run(near1.N, [&](int3 p) { const float3 m = Metres(p); for (const auto& q : boxes) if (m.x > q[0] && m.y > q[1] && m.z > q[2] && m.x < q[3] && m.y < q[4] && m.z < q[5]) near1.walls.d[near1.walls.at(p.x, p.y, p.z)].x = 1; }); }
    Bytes nearB(near1.N), stockB(int3(stock.N.x * WildFirePlan::AcrossX, stock.N.y * WildFirePlan::AcrossY, stock.N.z)), smokeB(smoke.N);
    Plane mapA(MapTexels), mapB(MapTexels), cells(WildFirePlan::CellsAcross), reachA(ReachTexels), reachB(ReachTexels);
    const auto tell = [&](float t) {
        for (int y = 0; y < cells.n; ++y) for (int x = 0; x < cells.n; ++x) {
            const float mx = CellsLow.x + float(x) + 0.5f, my = CellsLow.y + float(y) + 0.5f; float4 c;
            for (const Burn& b : burns) if (mx > b.x0 && mx < b.x1 && my > b.y0 && my < b.y1 && t >= b.from) c = t < b.to ? float4(min(1.0f, 0.1f + 0.2f * (t - b.from)), 1, b.tall / 12, b.lasts) : float4(0, 1, b.tall / 12, b.lasts);
            for (const Line& l : lines) if (mx > l.x0 && mx < l.x1) { const float bend = 5 * std::sin(mx * 0.11f) + 3 * std::sin(mx * 0.31f + 2) + 3 * Hash(int3(x, y, 0), 5), since = t - (my - l.y0 + bend) / l.speed; if (since > 0) c = since < 45 ? float4(min(1.0f, 0.1f + 0.2f * since), 1, l.tall / 12, l.lasts) : float4(0, 1, l.tall / 12, l.lasts); }
            cells.d[size_t(y) * size_t(cells.n) + size_t(x)] = c;
        }
    };
    bool freshMap = true;
    const auto spread = [&](float t, float dt) {
        Clock = t; Dt = dt; Shift = int3(); Fresh = freshMap; freshMap = false; MapIn = &mapA; CellsIn = &cells; OutMap = &mapB;
        // Where nothing burns or has burned within eight metres there is nothing to work out.
        std::vector<char> some(64 * 64); for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) for (int j = max(0, y * 8 - 8); j < min(512, y * 8 + 16); ++j) for (int i = max(0, x * 8 - 8); i < min(512, x * 8 + 16); ++i) some[size_t(y * 64 + x)] |= cells.d[size_t(j * 512 + i)].y > 0;
        run2(MapTexels, [&](int2 p) { if (some[size_t(p.y / 16 * 64 + p.x / 16)]) KMap(p); }); std::swap(mapA.d, mapB.d); Fresh = 0;
        OutMap = &reachB; run2(ReachTexels, KReach); ReachIn = &reachB; OutMap = &reachA; run2(ReachTexels, KReachOver); MapIn = &mapA; ReachIn = &reachA;
    };
    for (Flame& q : flames) q.away = length(q.at - eye);
    std::sort(flames.begin(), flames.end(), [](const Flame& a, const Flame& b) { return a.away > b.away; });
    std::vector<float> stop(size_t(W) * size_t(H));
    const auto deep = [&](int n) {
        if (depth.empty()) return true;
        std::string name = depth; if (const size_t at = name.find("%d"); at != std::string::npos) name.replace(at, 2, std::to_string(n)); else if (n > 0) return true;
        FILE* d = fopen(name.c_str(), "rb"); const bool good = d && fread(stop.data(), 4, stop.size(), d) == stop.size(); if (d) fclose(d); return good;
    };
    const float3 F = normalize(tgt - eye), R = normalize(cross(F, float3(0, 0, 1))), U = cross(R, F);
    const auto ray = [&](int x, int y) { const float k = 18.0f / lens; return normalize(F + R * (((float(x) + 0.5f) / float(W) * 2 - 1) * k) + U * ((1 - (float(y) + 0.5f) / float(H) * 2) * k * float(H) / float(W))); };
    // The map and the smoke go back a long way, the flames only seconds.
    const std::vector<Body> stand(bodies, bodies + Bodies);
    float t = 0, nextStock = max(0.0f, warm - 3.6f), nextSmoke = max(0.0f, warm - 40.0f), nextTell = 0, nextMap = 0; int moment = 0, kept = 0, frame = 0; const float dt = 1.0f / 60.0f, last = warm + film;
    const auto state = [&](const char* how) {
        FILE* o = fopen((std::string(argv[2]) + "/state").c_str(), how); if (!o) return false;
        const auto one = [&](void* d, size_t n) { return (how[0] == 'w' ? fwrite(d, 1, n, o) : fread(d, 1, n, o)) == n; };
        bool good = one(&moment, 4) && one(&t, 4); for (Bytes* b : {&nearB, &stockB, &smokeB}) good = good && one(b->d.data(), b->d.size()); for (Plane* b : {&mapA, &reachA}) good = good && one(b->d.data(), b->d.size() * sizeof(float4));
        fclose(o); return good;
    };
    const bool again = argc > 3; if (again && !state("rb")) return 3;
    while (t < last) {
        if (again) t = last;
        const bool fine = t >= warm - 3.6f; const float go = fine ? dt : 0.2f;
        if (!again) {
        if (t >= nextTell) { tell(t); nextTell = t + 0.5f; }
        // The game asks the map every frame; here ten times a second will do.
        if (t >= nextMap) { const float every = fine ? 0.1f : 0.2f; spread(t, every); nextMap = t + every - 0.001f; }
        if (t >= nextSmoke) { smoke.step(WildFirePlan::SmokeStep * (fine ? 1.0f : 4.0f), t); nextSmoke += WildFirePlan::SmokeStep * (fine ? 1.0f : 4.0f); }
        if (fine && t >= nextStock) { stock.step(WildFirePlan::StockStep, t); moment = kept++ % WildFirePlan::Moments; stock.keep(stockB, moment); nextStock += WildFirePlan::StockStep; }
        if (close && t >= warm - 2.5f) {
            for (int i = 0; i < Bodies; ++i) { const float3 go1 = float3(bodies[i].c.x, bodies[i].c.y, 0) * (t - warm); bodies[i].a = stand[size_t(i)].a + float4(go1.x, go1.y, 0, 0); bodies[i].b = stand[size_t(i)].b + float4(go1.x, go1.y, 0, 0); }
            if (const size_t one = size_t(Bodies) * 6, many = one ? track.size() / one : 0; many > 1) {
                const float at = clamp((t - warm) * 60.0f, 0.0f, float(many - 2)); const size_t n = size_t(at); const float k = at - float(n), moves = t > warm ? 30.0f : 0.0f;
                for (size_t i = 0; i < size_t(Bodies); ++i) {
                    const float* p = &track[n * one + i * 6]; const float* q = p + one;
                    const float3 a = float3(p[0], p[1], p[2]) * (1 - k) + float3(q[0], q[1], q[2]) * k, b = float3(p[3], p[4], p[5]) * (1 - k) + float3(q[3], q[4], q[5]) * k;
                    bodies[i].a = float4(a.x, a.y, a.z, bodies[i].a.w); bodies[i].b = float4(b.x, b.y, b.z, bodies[i].b.w);
                    bodies[i].c = float4((q[0] - p[0] + q[3] - p[3]) * moves, (q[1] - p[1] + q[4] - p[4]) * moves, 0, bodies[i].c.w);
                }
            }
            if (Bodies > 0) near1.opening();
            near1.step(dt, t);
        }
        t += go;
        }
        if (t < warm + float(frame) / rate) continue;
        if (!again) { smoke.show(smokeB); if (close) near1.show(nearB); state("wb");
        stock.say("stock"); smoke.say("smoke"); if (close) near1.say("near"); }
        if (!deep(frame)) return 2;
        const Seen S{&nearB, &stockB, &smokeB, &mapA, &reachA, nullptr}; std::vector<float> out(size_t(W) * size_t(H) * 4);
        const auto from = std::chrono::steady_clock::now();
#pragma omp parallel for schedule(dynamic, 4)
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            const float3 way = ray(x, y); const size_t i = size_t(y) * size_t(W) + size_t(x); float s = stop[i]; if (depth.empty()) s = way.z < -0.0005f ? -eye.z / way.z : 1e5f;
            float4 mean; for (int g = 0; g < smooth1; ++g) { const float now = t + 0.004f * float(g);
            const float4 c = WildFire(S, eye, way, s, float3(-250, -250, -1), float3(250, 250, 124), float2(near1.low.x, near1.low.y), close && !distant ? 1.0f : 0.0f, float2(smoke.low.x, smoke.low.y), MapLow, float(moment), saturate(length(Wind) / 3), now, steps, bright, clear, sunL, skyL, float3(0.16f, 0.15f, 0.145f), max(Sun.z, 0.0f));
            float4 all = c;
            for (size_t n = 0; n < flames.size(); ++n) {  // as UWildFireSubsystem::DrawFlames has them, the farthest first
                const Flame& q = flames[n]; const float m = q.tall / 2.3f, tall = q.tall * 2.4f, stretch = clamp(q.wide / max(q.tall * 0.52f, 0.01f), 0.6f, 2.5f), turn = 2.4f * float(n), cs = std::cos(turn), sn = std::sin(turn);
                const auto in = [&](float3 u) { return float3(u.x * cs + u.y * sn, u.y * cs - u.x * sn, u.z); }; const float3 lean = in(float3(q.lean.x, q.lean.y, 0));
                const float4 one = WildFlame(S, in(eye - q.at - q.go * (t - warm)), in(way), s, 0.26f * tall * max(stretch, 1.0f), tall, stretch, m < 0.54f ? 0.0f : m < 1.17f ? 1.0f : m < 2.5f ? 2.0f : 3.0f, std::floor(Hash(int3(int(n), 3, 1), 9) * 36), float(moment), now + float(n) * 7, bright, float2(lean.x, lean.y), 1, q.loose);
                all = one + all * (1 - one.w);
            }
            mean = mean + all * (1.0f / float(smooth1)); }
            for (int k = 0; k < 4; ++k) out[i * 4 + size_t(k)] = mean.v[k];
        }
        fprintf(stderr, "%d at %.2f s, drawn in %.1f s\n", frame, double(t), std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count());
        const auto save = [&](const char* end, const void* what, size_t bytes) { FILE* o = fopen((std::string(argv[2]) + "/" + std::to_string(1000 + frame) + end).c_str(), "wb"); if (o) { fwrite(what, 1, bytes, o); fclose(o); } };
        save(".f32", out.data(), out.size() * 4);
        std::vector<uint8_t> m(size_t(MapTexels) * size_t(MapTexels) * 4); for (size_t i = 0; i < mapA.d.size(); ++i) { const float4 q = mapA.d[i]; m[i * 4] = uint8_t(saturate(q.x / 12) * 255); m[i * 4 + 1] = uint8_t(saturate(q.y) * 255); m[i * 4 + 2] = uint8_t(saturate(q.z) * 255); m[i * 4 + 3] = uint8_t(saturate(q.w) * 255); }
        save(".map", m.data(), m.size()); ++frame;
    }
}
