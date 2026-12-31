// A cone of cold in the cloud, by the game's own code: the wind the sim freezes with (ColdFlow), the ice it leaves (IceShape), the
// splinters in it (FrostBits.h) and the pieces it breaks into (Loose). Writes what film.py draws, and the scene for spellfx/live.cpp.
//   g++ -std=c++20 -O3 -fopenmp -I.../ColonySim/Public tools/coldfx/cone.cpp IceShape.cpp ColdFlow.cpp <colonysim objects> -o cone
//   cone <scene.txt> <out folder> [seconds] [fps]
// Scene, one thing a line, metres:
//   blast x y z dx dy dz | box x0 y0 z0 x1 y1 z1 | body x y z0 z1 radius <skin file> | thing x0 y0 z0 x1 y1 z1 (a box with ice of its own)
//   go x y z: whoever casts runs on, and their hands with them, m/s
//   shove metres t0 seconds: the wind drives the bodies on along y, from t0 on (skin files: where that leaves them)
//   loose <mesh file> kg t vx vy vz: a light thing the wind takes at t (4-byte counts, places, triangles; where it stands)
//   blow t x y z dx dy dz speed: breaks the ice of the body or thing it is nearest to
// A skin file: "x y z" a line.
#include "../../game/Source/Rim3D/FrostBits.h"
#include "ColonySim/ColdFlow.h"
#include "ColonySim/IceShape.h"
#include "ColonySim/Loose.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

using namespace colony;

namespace {

struct Box { float lo[3], hi[3]; };
struct Frozen {
    Box box{};
    bool round = false;
    float x = 0, y = 0, r = 0;
    std::vector<ice::Point> skin;
    std::vector<ice::Hit> hits;
    ice::Shape shape;
};

double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

void write(const std::string& path, const ice::Mesh& m) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return;
    const int32_t n[2] = {int32_t(m.vertices.size()), int32_t(m.triangles.size() / 3)};
    fwrite(n, 4, 2, f);
    static_assert(sizeof(ice::Vertex) == 48);
    fwrite(m.vertices.data(), sizeof(ice::Vertex), m.vertices.size(), f);
    fwrite(m.triangles.data(), 4, m.triangles.size(), f);
    fclose(f);
}

float boxDistance(const Box& b, const ice::V3& p) {
    const float c[3] = {p.x, p.y, p.z};
    float out = 0, in = -1e9f;
    for (int i = 0; i < 3; ++i) {
        const float d = std::max(b.lo[i] - c[i], c[i] - b.hi[i]);
        out += d > 0 ? d * d : 0;
        in = std::max(in, d);
    }
    return in > 0 ? std::sqrt(out) : in;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) return 1;
    const std::string out = std::string(argv[2]) + "/";
    const float seconds = argc > 3 ? std::strtof(argv[3], nullptr) : 4.5f, fps = argc > 4 ? std::strtof(argv[4], nullptr) : 24.0f;
    std::vector<Box> boxes;
    std::vector<Frozen> things;
    cold::Vec mouth, way, go;
    const auto handsAt = [&](float t) { t = std::min(t, 0.45f); return cold::Vec{mouth.x + go.x * t, mouth.y + go.y * t, mouth.z + go.z * t}; };
    float blow[8] = {-1};
    float shove[3] = {0, 0, 1};
    struct Light { std::string file; float kg = 1, t = 0; loose::V3 v; loose::Id id{}; bool gone = false; };
    std::vector<Light> lights;
    std::ifstream in(argv[1]);
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream s(line);
        std::string w;
        s >> w;
        if (w == "blast") s >> mouth.x >> mouth.y >> mouth.z >> way.x >> way.y >> way.z;
        if (w == "go") s >> go.x >> go.y >> go.z;
        if (w == "blow") for (float& v : blow) s >> v;
        if (w == "shove") for (float& v : shove) s >> v;
        if (w == "loose") { Light l; s >> l.file >> l.kg >> l.t >> l.v.x >> l.v.y >> l.v.z; lights.push_back(l); }
        if (w == "box" || w == "thing") {
            Box b;
            s >> b.lo[0] >> b.lo[1] >> b.lo[2] >> b.hi[0] >> b.hi[1] >> b.hi[2];
            if (w == "box") { boxes.push_back(b); continue; }
            Frozen f;
            f.box = b;
            for (int k = 0; k < 6; ++k) {
                const int a = k / 2, u = (a + 1) % 3, v = (a + 2) % 3;
                const float e = 0.03f;
                for (float i = b.lo[u] + e / 2; i < b.hi[u]; i += e) for (float j = b.lo[v] + e / 2; j < b.hi[v]; j += e) {
                    float c[3];
                    c[a] = k & 1 ? b.hi[a] - 0.02f : b.lo[a] + 0.02f; c[u] = i; c[v] = j;
                    f.skin.push_back({{c[0], c[1], c[2]}, 0.02f});
                }
            }
            things.push_back(std::move(f));
        }
        if (w == "body") {
            Frozen f;
            float z0, z1;
            std::string skin;
            s >> f.x >> f.y >> z0 >> z1 >> f.r >> skin;
            f.round = true;
            f.box = Box{{f.x - f.r, f.y - f.r, z0}, {f.x + f.r, f.y + f.r, z1}};
            std::ifstream p(skin);
            ice::V3 v;
            while (p >> v.x >> v.y >> v.z) f.skin.push_back({v, 0.022f});
            things.push_back(std::move(f));
        }
    }
    // ---- The wind, as Frost.cpp runs it: thirty steps a second.
    const auto moved = [&](float t) { const float u = std::clamp((t - shove[1]) / shove[2], 0.0f, 1.0f); return shove[0] * (1 - (1 - u) * (1 - u)) - shove[0]; };
    float clock = 0;
    const auto meets = [&](const cold::Vec& a, const cold::Vec& b, Entity last, cold::Met& met) {
        bool hit = false;
        const float d[3] = {b.x - a.x, b.y - a.y, b.z - a.z}, o[3] = {a.x, a.y, a.z};
        const auto take = [&](float t, const cold::Vec& n, int thing, bool pawn) {
            if (t < 0 || t > 1 || (hit && t >= met.t)) return;
            hit = true;
            met.t = t; met.normal = n; met.pawn = pawn; met.thing = thing < 0 ? kNoEntity : static_cast<Entity>(thing);
            met.at = {a.x + d[0] * t, a.y + d[1] * t, a.z + d[2] * t};
        };
        if (d[2] < 0 && a.z > 0.02f && b.z <= 0.02f) take((0.02f - a.z) / d[2], {0, 0, 1}, -1, false);
        const auto slab = [&](const Box& q, int thing) {
            float t0 = 0, t1 = 1; int axis = -1; float side = 0;
            for (int i = 0; i < 3; ++i) {
                if (std::fabs(d[i]) < 1e-6f) { if (o[i] < q.lo[i] || o[i] > q.hi[i]) return; continue; }
                float u = (q.lo[i] - o[i]) / d[i], v = (q.hi[i] - o[i]) / d[i]; const float s = d[i] > 0 ? -1.0f : 1.0f;
                if (u > v) std::swap(u, v);
                if (u > t0) { t0 = u; axis = i; side = s; }
                t1 = std::min(t1, v);
            }
            if (t0 > t1 || axis < 0) return;
            take(t0, {axis == 0 ? side : 0, axis == 1 ? side : 0, axis == 2 ? side : 0}, thing, false);
        };
        for (const Box& q : boxes) slab(q, -1);
        for (size_t i = 0; i < things.size(); ++i) {
            const Frozen& f = things[i];
            if (!f.round) { slab(f.box, int(i)); continue; }
            if (last == static_cast<Entity>(i)) continue;
            const float ox = a.x - f.x, oy = a.y - f.y - moved(clock), A = d[0] * d[0] + d[1] * d[1], B = ox * d[0] + oy * d[1], C = ox * ox + oy * oy - f.r * f.r, D = B * B - A * C;
            if (A < 1e-8f || D <= 0 || C <= 0) continue;
            const float t = (-B - std::sqrt(D)) / A, z = a.z + d[2] * t;
            if (z > f.box.lo[2] && z < f.box.hi[2]) take(t, {(ox + d[0] * t) / f.r, (oy + d[1] * t) / f.r, 0}, int(i), true);
        }
        return hit;
    };
    cold::Stream stream(cold::Numbers{}, mouth, way, 12345);
    std::vector<ice::Hit> world;
    int met = 0;
    double t0 = now();
    int steps = 0;
    for (float t = 0; !stream.over() && t < 4; t += 1.0f / 30.0f, ++steps) {
        clock = t;
        std::vector<cold::Strike> strikes;
        stream.step(1.0f / 30.0f, handsAt(t), true, meets, strikes, [](const cold::Parcel&, const cold::Vec&) {});
        for (const cold::Strike& s : strikes) {
            ice::Hit h{{s.at.x, s.at.y, s.at.z}, {s.way.x, s.way.y, s.way.z}, s.cold, t};
            const int i = s.thing == kNoEntity ? -1 : int(s.thing);
            if (i >= 0 && things[size_t(i)].round) h.at.y -= moved(t);
            (i < 0 ? world : things[size_t(i)].hits).push_back(h);
            ++met;
        }
    }
    fprintf(stderr, "wind: %d steps, %.3f ms a step, %d hits\n", steps, (now() - t0) / std::max(1, steps) * 1000, met);
    if (FILE* h = fopen((out + "hits.txt").c_str(), "w")) {
        for (const ice::Hit& k : world) fprintf(h, "%.3f %.3f %.3f %.3f %.3f %.3f %.3f\n", double(k.at.x), double(k.at.y), double(k.at.z), double(k.way.x), double(k.way.y), double(k.cold), double(k.when));
        fclose(h);
    }
    // ---- The ice.
    ice::Numbers numbers;
    for (size_t i = 0; i < things.size(); ++i) {
        t0 = now();
        numbers.seed = uint32_t(31 + i * 17);
        Frozen& f = things[i];
        if (f.hits.empty()) continue;
        f.shape = ice::Shape::onBody(numbers, f.skin, f.hits, {way.x, way.y, way.z});
        const ice::Mesh m = f.shape.mesh();
        fprintf(stderr, "ice on %zu: %zu hits, %d cells, %zu triangles, %.0f ms\n", i, f.hits.size(), f.shape.cells(), m.triangles.size() / 3, (now() - t0) * 1000);
        write(out + "ice" + std::to_string(i) + ".bin", m);
    }
    t0 = now();
    ice::Place site;
    for (const Box& b : boxes) {
        FireBlock k; k.corners = 4; k.zMin = b.lo[2]; k.zMax = b.hi[2];
        k.x[0] = b.lo[0]; k.y[0] = b.lo[1]; k.x[1] = b.hi[0]; k.y[1] = b.lo[1]; k.x[2] = b.hi[0]; k.y[2] = b.hi[1]; k.x[3] = b.lo[0]; k.y[3] = b.hi[1];
        site.blocks.push_back(k);
    }
    const ice::Mesh crust = ice::onSite(ice::worldNumbers(5), site, world);
    write(out + "crust0.bin", crust);
    const size_t blocks = 1, triangles = crust.triangles.size() / 3;
    fprintf(stderr, "ice on the world: %zu hits, %zu mesh, %zu triangles, %.0f ms\n", world.size(), blocks, triangles, (now() - t0) * 1000);
    // ---- Splinters, and the pieces when it breaks.
    std::vector<ice::Chunk> chunks;
    loose::LooseWorld loosened;
    std::vector<loose::Id> ids;
    loose::Place place;
    place.ground = [](float, float, float) { return 0.0f; };
    place.blocks = [&](float x0, float y0, float x1, float y1, float, std::vector<loose::Block>& o) {
        for (const Box& b : boxes) if (b.hi[0] > x0 && b.lo[0] < x1 && b.hi[1] > y0 && b.lo[1] < y1) {
            loose::Block k; k.outline = {{b.lo[0], b.lo[1]}, {b.hi[0], b.lo[1]}, {b.hi[0], b.hi[1]}, {b.lo[0], b.hi[1]}}; k.low = b.lo[2]; k.high = b.hi[2]; o.push_back(k);
        }
    };
    loosened.setPlace(place);
    std::vector<frostbits::FBit> bits;
    frostbits::FDice luck{77123u};
    FILE* f = fopen((out + "bits.txt").c_str(), "w");
    FILE* g = fopen((out + "chunks.txt").c_str(), "w");
    int broken = -1;
    const auto stands = [&](float x, float y, float z) { const ice::V3 p{x, y, z}; for (const Box& b : boxes) if (boxDistance(b, p) < 0) return true; for (const Frozen& q : things) if (q.round ? (x - q.x) * (x - q.x) + (y - q.y - moved(clock)) * (y - q.y - moved(clock)) < 0.05f && z < q.box.hi[2] : boxDistance(q.box, p) < 0) return true; return false; };
    FILE* h = fopen((out + "light.txt").c_str(), "w");
    for (Light& l : lights) {
        FILE* m = fopen(l.file.c_str(), "rb");
        int32_t n[2];
        if (!m || fread(n, 4, 2, m) != 2) return 2;
        std::vector<loose::V3> p(static_cast<size_t>(n[0]));
        std::vector<uint32_t> tri(static_cast<size_t>(n[1]) * 3);
        if (fread(p.data(), 12, p.size(), m) != p.size() || fread(tri.data(), 4, tri.size(), m) != tri.size()) return 2;
        fclose(m);
        loose::Lump q;
        q.shape = std::make_shared<loose::Shape>(loose::makeShape(p.data(), p.size(), tri.data(), tri.size()));
        q.kg = l.kg;
        l.id = loosened.add(q);
    }
    const int sub = 4;
    for (int frame = 0; float(frame) / fps < seconds; ++frame) {
        for (int k = 0; k < sub; ++k) {
            const float dt = 1.0f / fps / float(sub), t = float(frame) / fps + float(k) * dt;
            if (t < 0.45f) { const int n = int(720.0f * (t + dt)) - int(720.0f * t); const cold::Vec from = handsAt(t); frostbits::Blow(bits, from.x, from.y, from.z, way.x, way.y, way.z, 0.55f, 46.0f, n, luck); }
            if (blow[0] > 0 && t >= blow[0] && broken < 0) {
                float best = 1e9f;
                for (size_t i = 0; i < things.size(); ++i) { const Box& b = things[i].box; const float d = boxDistance(b, {blow[1], blow[2], blow[3]}); if (d < best) { best = d; broken = int(i); } }
                t0 = now();
                chunks = things[size_t(broken)].shape.shatter({blow[1], blow[2], blow[3]});
                fprintf(stderr, "broken into %zu pieces, %.0f ms\n", chunks.size(), (now() - t0) * 1000);
                float kgs = 0;
                for (size_t i = 0; i < chunks.size(); ++i) {
                    const ice::Chunk& c = chunks[i];
                    write(out + "chunk" + std::to_string(i) + ".bin", c.mesh);
                    std::vector<loose::V3> p;
                    for (const ice::Vertex& v : c.mesh.vertices) p.push_back({v.at.x, v.at.y, v.at.z});
                    loose::Lump l;
                    l.shape = std::make_shared<loose::Shape>(loose::makeShape(p.data(), p.size(), c.mesh.triangles.data(), c.mesh.triangles.size()));
                    l.kind = loose::Kind::Glass;
                    l.kg = std::max(0.05f, c.litres * 0.9f); kgs += l.kg;
                    l.at = {c.middle.x, c.middle.y, c.middle.z};
                    const loose::Id id = loosened.add(l);
                    ids.push_back(id);
                    // Off the body it sat on, and on with the blow, hardest where it struck.
                    const Box& b = things[size_t(broken)].box;
                    float ox = c.middle.x - (b.lo[0] + b.hi[0]) / 2, oy = c.middle.y - (b.lo[1] + b.hi[1]) / 2; const float ol = std::sqrt(ox * ox + oy * oy) + 0.05f;
                    const float dx = c.middle.x - blow[1], dy = c.middle.y - blow[2], dz = c.middle.z - blow[3], near = 1.0f / (1.0f + 3.0f * (dx * dx + dy * dy + dz * dz));
                    const float force = blow[7];
                    const loose::V3 v{ox / ol * (0.7f + 1.6f * near) + blow[4] * force * near * luck.Between(0.6f, 1.2f), oy / ol * (0.7f + 1.6f * near) + blow[5] * force * near * luck.Between(0.6f, 1.2f), luck.Between(0.0f, 1.8f) * near + 0.2f + blow[6] * force * near};
                    loosened.fling(id, v, {luck.Between(-5, 5) * (0.3f + near), luck.Between(-5, 5) * (0.3f + near), luck.Between(-5, 5) * (0.3f + near)});
                    frostbits::Burst(bits, c.middle.x, c.middle.y, c.middle.z, blow[4] * 0.6f, blow[5] * 0.6f, 0.1f, 1.5f + 5.0f * near, 7, luck);
                }
                fprintf(stderr, "%.1f kg of ice\n", double(kgs));
            }
            frostbits::Step(bits, dt, [](float, float) { return 0.0f; }, stands, luck);
            clock = t;
            bool flies = !ids.empty();
            for (Light& l : lights) {
                if (!l.gone && t >= l.t) { l.gone = true; loosened.fling(l.id, l.v, {luck.Between(-9, -4), luck.Between(-3, 3), luck.Between(-3, 3)}); }
                flies = flies || l.gone;
            }
            if (flies) loosened.step(dt);
        }
        for (const frostbits::FBit& b : bits) fprintf(f, "%d %.4f %.4f %.4f %.3f %.3f %.3f %.3f %.4f %.3f %u %.2f %.2f %.2f\n", frame, double(b.X), double(b.Y), double(b.Z), double(b.AX), double(b.AY), double(b.AZ), double(b.Turn), double(b.Size * (0.3f + 0.7f * frostbits::Left(b))), double(b.Slim), b.Shape, double(b.VX), double(b.VY), double(b.VZ));
        for (size_t i = 0; i < lights.size(); ++i) { loose::Pose p; if (loosened.pose(lights[i].id, p)) fprintf(h, "%d %zu %.4f %.4f %.4f %.4f %.4f %.4f %.4f\n", frame, i, double(p.at.x), double(p.at.y), double(p.at.z), double(p.turned.x), double(p.turned.y), double(p.turned.z), double(p.turned.w)); }
        for (size_t i = 0; i < ids.size(); ++i) { loose::Pose p; if (loosened.pose(ids[i], p)) fprintf(g, "%d %zu %.4f %.4f %.4f %.4f %.4f %.4f %.4f\n", frame, i, double(p.at.x), double(p.at.y), double(p.at.z), double(p.turned.x), double(p.turned.y), double(p.turned.z), double(p.turned.w)); }
    }
    fclose(f); fclose(g); fclose(h);
    fprintf(stderr, "%zu things, broken: %d\n", things.size(), broken);
}
