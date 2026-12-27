// Opens a singularity in the game beside a wooden and a stone wall and writes what bends, breaks, lies and flies in each frame, for film.py:
//   film_sim <data dir> <out> <seconds>
// Everything here is the game's own rule; what comes off is thrown as UGravitySubsystem throws it (CycloneDebris.h).
// Out, as tools/cyclone/film_sim.cpp: "frame n", "well x y z strength seconds spin reach peak", "wall id x y stuff", "soft id share limber" (gravity::bendAt; when it changed), "gone id", "roof x y",
// "off x y", "roofsoft x y share", "item id kind x y z qw qx qy qz hx hy hz", "bit id kind look left x y z qw qx qy qz hx hy hz".
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/CycloneDebris.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Gravity.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony;

int main(int argc, char** argv) {
    if (argc < 4) return 1;
    auto defs = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(argv[1], *defs, errors);
    FILE* out = std::fopen(argv[2], "w");
    if (!errors.empty() || out == nullptr) return 1;
    const float seconds = std::strtof(argv[3], nullptr);
    Sim sim(SimSettings{7, 128, 0, 0, true}, defs);
    for (int y = 0; y < 128; ++y) for (int x = 0; x < 128; ++x) sim.plants().remove(CellPos{x, y, 0});
    entt::registry& reg = sim.things().registry();
    std::map<uint32_t, int> walls;
    std::map<uint32_t, float> softs;
    std::map<std::pair<int, int>, float> roofSofts;
    const auto build = [&](int stuffNo, int x, int y) {
        const char* names[2] = {"WoodLog", "BlocksGranite"};
        const Entity e = sim.things().spawn("Wall", CellPos{x, y, 0});
        const DefId stuff = defs->idOf("Things", names[stuffNo]);
        reg.emplace_or_replace<BuiltOf>(e, BuiltOf{stuff});
        HitPoints& hp = reg.get<HitPoints>(e);
        hp.max = static_cast<int>(std::lround(static_cast<double>(hp.max) * defs->get(stuff).number("stuffProps.statFactors.maxHitPoints", 1.0)));
        hp.current = hp.max;
        walls[entt::to_integral(e)] = stuffNo;
        std::fprintf(out, "wall %u %d %d %d\n", entt::to_integral(e), x, y, stuffNo);
    };
    // A wooden hut to the left, a stone one to the right, 3.5 metres off either.
    std::vector<CellPos> roof;
    for (int which = 0; which < 2; ++which) {
        const int x0 = which == 0 ? 51 : 62, y0 = 60;
        for (int y = 0; y < 6; ++y) for (int x = 0; x < 5; ++x) {
            roof.push_back(CellPos{x0 + x, y0 + y, 0});
            if (x == 0 || y == 0 || x == 4 || y == 5) build(which, x0 + x, y0 + y);
        }
    }
    sim.rooms().addThinRoofs(roof);
    const char* loose[4] = {"WoodLog", "Steel", "Cloth", "BlocksGranite"};
    const int at[14][2] = {{57, 58}, {63, 57}, {59, 66}, {62, 67}, {57, 55}, {64, 54}, {60, 53}, {61, 57}, {53, 57}, {61, 69}, {58, 70}, {55, 55}, {62, 55}, {60, 57}};
    for (int i = 0; i < 14; ++i) sim.things().spawn(loose[i % 4], CellPos{at[i][0], at[i][1], 0}, i % 4 == 1 ? 20 : 10);
    sim.step();
    std::set<std::pair<int, int>> roofed;
    for (const CellPos& c : sim.rooms().thinRoofCells()) { roofed.insert({c.x, c.y}); std::fprintf(out, "roof %d %d\n", c.x, c.y); }
    const auto ground = [&](float x, float y) { return sim.map().heightAt(x, y, 0); };
    const auto solid = [&](float x, float y, float z) {
        const CellPos cell{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
        return sim.map().inBounds(cell) && sim.map().obstacleDm(cell) >= 18 && z < ground(x, y) + 3.0f;
    };
    CycloneDebris bits(500);
    auto unit = [n = uint64_t{99}]() mutable { n = splitMix64(n); return static_cast<float>(n & 0xFFFFu) / 65535.0f; };
    const auto shed = [&](int kind, int look, float x, float y, float z, float hx, float hy, float hz, float density) {
        DebrisPiece p;
        p.kind = static_cast<uint16_t>(kind); p.look = static_cast<uint16_t>(look);
        p.x = x; p.y = y; p.z = z; p.hx = hx; p.hy = hy; p.hz = hz; p.kg = 8.0f * hx * hy * hz * density;
        p.vz = 0.6f + unit();
        p.wx = (unit() - 0.5f) * 3.0f; p.wy = (unit() - 0.5f) * 3.0f; p.wz = (unit() - 0.5f) * 2.0f;
        bits.add(p);
    };
    float owed = 0.0f;
    for (int step = 0; step < static_cast<int>(seconds * 30.0f); ++step) {
        if (step == 30) {
            GravityWell w;
            w.x = 58.9f; w.y = 62.5f; w.seed = 5;
            sim.gravity().open(w);
        }
        sim.step();
        std::fprintf(out, "frame %d\n", step);
        for (const GravityWell& w : sim.gravity().wells()) {
            std::fprintf(out, "well %.3f %.3f %.3f %.4f %.3f %.0f %.1f %.1f\n", w.x, w.y, w.z, gravity::strength(w), static_cast<float>(w.age) / 30.0f, w.spin, w.reach, w.peak);
            // Grit, twigs and leaves off the ground.
            owed += 1.6f * std::min(1.0f, gravity::strength(w));
            for (; owed > 1.0f; owed -= 1.0f) {
                const float turn = 6.2831853f * unit(), r = 1.5f + 8.0f * std::sqrt(unit()), x = w.x + r * std::cos(turn), y = w.y + r * std::sin(turn);
                if (sim.map().roof(CellPos{static_cast<int>(x), static_cast<int>(y), 0}) != Roof::None) continue;
                const bool twig = unit() < 0.35f;
                const float s = twig ? 0.006f + 0.010f * unit() : 0.012f + 0.035f * unit() * unit();
                shed(twig ? 3 : 4, step, x, y, ground(x, y) + 0.05f, s, s * 0.8f, twig ? 0.06f + 0.25f * unit() : s * 0.7f, twig ? 420.0f : 1500.0f);
            }
        }
        for (const Event& e : sim.events()) {
            if (e.type == EventType::RoofCollapsed) {
                const float z = ground(e.x, e.y) + 3.05f, x = static_cast<float>(e.cell.x) + 0.5f, y = static_cast<float>(e.cell.y) + 0.5f;
                for (int i = 0; i < 4; ++i) shed(0, i, x - 0.375f + 0.25f * static_cast<float>(i), y, z, 0.12f, 0.5f, 0.018f, 480.0f);
                if (unit() < 0.5f) shed(1, 0, x, y, z - 0.1f, 0.05f, 0.7f, 0.05f, 520.0f);
            }
            if (e.type == EventType::BuildingWrecked) {
                const float z = ground(e.x, e.y);
                if (e.message != "BlocksGranite") {
                    for (int i = 0; i < 5; ++i) shed(0, i, e.x - 0.4f + 0.2f * static_cast<float>(i), e.y, z + 0.9f + 0.5f * unit(), 0.095f, 0.022f, 0.6f + 0.75f * unit(), 480.0f);
                    for (int i = 0; i < 5; ++i) shed(0, i, e.x - 0.4f + 0.2f * static_cast<float>(i), e.y, z + 2.2f, 0.095f, 0.022f, 0.3f + 0.4f * unit(), 480.0f);
                    shed(1, 0, e.x, e.y, z + 1.5f, 0.06f, 0.06f, 1.35f, 520.0f);
                } else {
                    for (int i = 0; i < 16; ++i) shed(2, i, e.x + unit() - 0.5f, e.y + 0.2f * (unit() - 0.5f), z + 0.2f + 2.6f * unit(), 0.12f + 0.1f * unit(), 0.10f, 0.09f, 2500.0f);
                }
            }
        }
        for (auto it = walls.begin(); it != walls.end();) {
            const Entity e = static_cast<Entity>(it->first);
            if (!reg.valid(e) || !sim.things().spawned(e)) {
                std::fprintf(out, "gone %u\n", it->first);
                it = walls.erase(it);
                continue;
            }
            if (const float s = sim.gravity().softOf(e); s != softs[it->first]) { softs[it->first] = s; std::fprintf(out, "soft %u %.5f %.3f\n", it->first, s, sim.gravity().limberOf(e)); }
            ++it;
        }
        std::set<std::pair<int, int>> now;
        for (const CellPos& r : sim.rooms().thinRoofCells()) {
            now.insert({r.x, r.y});
            if (const float s = sim.gravity().softOfRoof(r); s != roofSofts[{r.x, r.y}]) { roofSofts[{r.x, r.y}] = s; std::fprintf(out, "roofsoft %d %d %.5f\n", r.x, r.y, s); }
        }
        for (auto it = roofed.begin(); it != roofed.end();) {
            if (now.count(*it) == 0) { std::fprintf(out, "off %d %d\n", it->first, it->second); it = roofed.erase(it); } else ++it;
        }
        bits.step({}, 1.0f / 30.0f, ground, solid, 1.0e9f, sim.gravity().wells());
        for (const DebrisPiece& p : bits.pieces()) std::fprintf(out, "bit %u %d %d %.3f %.3f %.3f %.3f %.4f %.4f %.4f %.4f %.3f %.3f %.3f\n", p.id, p.kind, p.look, 1.0f - p.ground, p.x, p.y, p.z, p.qw, p.qx, p.qy, p.qz, p.hx, p.hy, p.hz);
        const auto kindOf = [&](Entity e) { const std::string& n = defs->get(reg.get<Thing>(e).def).defName(); return n == "WoodLog" ? 0 : n == "Steel" ? 1 : n == "Cloth" ? 2 : 3; };
        for (const FlungBody& b : sim.flung().bodies()) std::fprintf(out, "item %u %d %.3f %.3f %.3f %.4f %.4f %.4f %.4f %.3f %.3f %.3f\n", entt::to_integral(b.thing), kindOf(b.thing), b.x, b.y, b.z, b.qw, b.qx, b.qy, b.qz, b.hx, b.hy, b.hz);
        for (const auto [e, thing, p] : reg.view<const Thing, const Position>().each()) {
            if (thing.category != ThingCategory::Item || sim.map().roof(cellOf(p)) != Roof::None) continue;
            float hx = 0, hy = 0, hz = 0; sim.flung().halfSize(e, hx, hy, hz);
            std::fprintf(out, "item %u %d %.3f %.3f %.3f 1 0 0 0 %.3f %.3f %.3f\n", entt::to_integral(e), kindOf(e), p.x, p.y, ground(p.x, p.y) + hz, hx, hy, hz);
        }
    }
    std::fclose(out);
    std::printf("ground %.3f, walls left %zu, roof left %zu, bits %zu\n", ground(60.0f, 60.0f), walls.size(), roofed.size(), bits.pieces().size());
    return 0;
}
