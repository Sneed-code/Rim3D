// Runs the game with a storm over two houses and writes what stands, what lies and what flies in each frame, for film.py:
//   film_sim <data dir> <out> <seconds> <kind 0|1> <core> <peak> <travel> <starts at y> [steps before] [x]
// Two houses of nine by nine, one of wood and one of stone, crates and cloth in the open. Everything here is the game's own rule; what
// comes off is thrown as UCycloneSubsystem throws it (CycloneDebris.h).
// Out: "frame n", "storm x y strength seconds", "wall id x y stuff hp" (what stands, when it changed), "gone id", "roof x y" / "off x y",
// "item id x y z qw qx qy qz hx hy hz", "bit id kind look x y z qw qx qy qz hx hy hz".
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Cyclone.h"
#include "ColonySim/CycloneDebris.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Flung.h"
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
    if (argc < 9) return 1;
    auto defs = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(argv[1], *defs, errors);
    FILE* out = std::fopen(argv[2], "w");
    if (!errors.empty() || out == nullptr) return 1;
    const float seconds = std::strtof(argv[3], nullptr);
    Sim sim(SimSettings{7, 128, 0, 0, true}, defs);
    for (int y = 0; y < 128; ++y) for (int x = 0; x < 128; ++x) sim.plants().remove(CellPos{x, y, 0});
    entt::registry& reg = sim.things().registry();
    std::map<uint32_t, int> walls;  // id, hit points
    std::map<uint32_t, int> stuffOf;
    const auto build = [&](const char* def, int stuffNo, int x, int y) {
        const char* names[2] = {"WoodLog", "BlocksGranite"};
        const Entity e = sim.things().spawn(def, CellPos{x, y, 0});
        const DefId stuff = defs->idOf("Things", names[stuffNo]);
        reg.emplace_or_replace<BuiltOf>(e, BuiltOf{stuff});
        HitPoints& hp = reg.get<HitPoints>(e);
        hp.max = static_cast<int>(std::lround(static_cast<double>(hp.max) * defs->get(stuff).number("stuffProps.statFactors.maxHitPoints", 1.0)));
        hp.current = hp.max;
        walls[entt::to_integral(e)] = hp.current;
        stuffOf[entt::to_integral(e)] = stuffNo;
        std::fprintf(out, "%s %u %d %d %d\n", def[0] == 'D' ? "door" : "wall", entt::to_integral(e), x, y, stuffNo);
    };
    std::set<std::pair<int, int>> roofed;
    for (int which = 0; which < 2; ++which) {
        const int x0 = which == 0 ? 52 : 68, y0 = 60;
        std::vector<CellPos> roof;
        for (int y = 0; y < 9; ++y) for (int x = 0; x < 9; ++x) {
            roof.push_back(CellPos{x0 + x, y0 + y, 0});
            if (x == 0 || y == 0 || x == 8 || y == 8) build(y == 0 && x == 4 ? "Door" : "Wall", which, x0 + x, y0 + y);
        }
        sim.rooms().addThinRoofs(roof);
    }
    for (int i = 0; i < 9; ++i) sim.things().spawn(i % 3 == 0 ? "WoodLog" : i % 3 == 1 ? "Cloth" : "Steel", CellPos{50 + 3 * i, 56 - i % 2, 0}, i % 3 == 2 ? 20 : 8);
    sim.step();
    for (const CellPos& c : sim.rooms().thinRoofCells()) { roofed.insert({c.x, c.y}); std::fprintf(out, "roof %d %d\n", c.x, c.y); }
    CycloneCommand c;
    c.kind = std::atoi(argv[4]); c.core = std::strtof(argv[5], nullptr); c.peak = std::strtof(argv[6], nullptr); c.travel = std::strtof(argv[7], nullptr);
    c.x = argc > 10 ? std::strtof(argv[10], nullptr) : 60.0f; c.y = std::strtof(argv[8], nullptr); c.dirX = 0.12f; c.dirY = 1.0f; c.seconds = 200.0f;
    sim.submit(c);
    CycloneDebris bits(500);
    auto unit = [n = uint64_t{99}]() mutable { n = splitMix64(n); return static_cast<float>(n & 0xFFFFu) / 65535.0f; };
    const auto wind = [&](float x, float y) { return sim.cyclones().windAt(x, y, 2.0f); };
    const auto ground = [&](float x, float y) { return sim.map().heightAt(x, y, 0); };
    const auto solid = [&](float x, float y, float z) {
        const CellPos cell{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
        return sim.map().inBounds(cell) && sim.map().obstacleDm(cell) >= 18 && z < sim.map().heightAt(x, y, 0) + 3.0f;
    };
    const auto shed = [&](int kind, int look, float x, float y, float z, float hx, float hy, float hz, float density) {
        const CycloneWind w = wind(x, y);
        DebrisPiece p;
        p.kind = static_cast<uint16_t>(kind); p.look = static_cast<uint16_t>(look);
        p.x = x; p.y = y; p.z = z; p.hx = hx; p.hy = hy; p.hz = hz; p.kg = 8.0f * hx * hy * hz * density;
        p.vx = w.x * 0.08f; p.vy = w.y * 0.08f; p.vz = 1.0f + 2.0f * unit();
        p.wx = (unit() - 0.5f) * 3.0f; p.wy = (unit() - 0.5f) * 3.0f; p.wz = (unit() - 0.5f) * 2.0f;
        bits.add(p);
    };
    const int skip = argc > 9 ? std::atoi(argv[9]) : 0;
    for (int s = 0; s < skip; ++s) sim.step();
    for (int step = 0; step < static_cast<int>(seconds * 30.0f); ++step) {
        sim.step();
        std::fprintf(out, "frame %d\n", step);
        for (const CycloneStorm& k : sim.cyclones().storms()) std::fprintf(out, "storm %.3f %.3f %.3f %.3f %.1f %.1f %.1f %d\n", k.x, k.y, k.strength, static_cast<float>(k.age) / 30.0f, k.core, k.outer, k.peak, static_cast<int>(k.kind));
        for (const Event& e : sim.events()) {
            if (e.type == EventType::RoofCollapsed) {
                const float z = ground(e.x, e.y) + 3.05f, x = static_cast<float>(e.cell.x) + 0.5f, y = static_cast<float>(e.cell.y) + 0.5f;
                for (int i = 0; i < 4; ++i) shed(0, i, x - 0.375f + 0.25f * static_cast<float>(i), y, z, 0.12f, 0.5f, 0.018f, 480.0f);
                if (unit() < 0.5f) shed(1, 0, x, y, z - 0.1f, 0.05f, 0.7f, 0.05f, 520.0f);
            }
        }
        for (auto it = walls.begin(); it != walls.end();) {
            const Entity e = static_cast<Entity>(it->first);
            if (!reg.valid(e) || !sim.things().spawned(e)) {
                std::fprintf(out, "gone %u\n", it->first);
                it = walls.erase(it);
                continue;
            }
            if (const int hp = reg.get<HitPoints>(e).current; hp != it->second) { it->second = hp; std::fprintf(out, "hurt %u %.3f\n", it->first, static_cast<float>(hp) / static_cast<float>(reg.get<HitPoints>(e).max)); }
            ++it;
        }
        for (const Event& e : sim.events()) {
            if (e.type != EventType::BuildingWrecked) continue;
            const bool wood = e.message != "BlocksGranite";
            const float z = ground(e.x, e.y);
            if (wood) {
                for (int i = 0; i < 5; ++i) shed(0, i, e.x - 0.4f + 0.2f * static_cast<float>(i), e.y, z + 0.9f + 0.5f * unit(), 0.095f, 0.022f, 0.6f + 0.75f * unit(), 480.0f);
                for (int i = 0; i < 5; ++i) shed(0, i, e.x - 0.4f + 0.2f * static_cast<float>(i), e.y, z + 2.2f, 0.095f, 0.022f, 0.3f + 0.4f * unit(), 480.0f);
                shed(1, 0, e.x, e.y, z + 1.5f, 0.06f, 0.06f, 1.35f, 520.0f);
            } else {
                for (int i = 0; i < 16; ++i) shed(2, i, e.x + unit() - 0.5f, e.y + 0.2f * (unit() - 0.5f), z + 0.2f + 2.6f * unit(), 0.12f + 0.1f * unit(), 0.10f, 0.09f, 2500.0f);
            }
        }
        std::set<std::pair<int, int>> now;
        for (const CellPos& r : sim.rooms().thinRoofCells()) now.insert({r.x, r.y});
        for (auto it = roofed.begin(); it != roofed.end();) {
            if (now.count(*it) == 0) { std::fprintf(out, "off %d %d\n", it->first, it->second); it = roofed.erase(it); } else ++it;
        }
        bits.step(sim.cyclones().storms(), 1.0f / 30.0f, ground, solid, 1.0e9f);
        for (const DebrisPiece& p : bits.pieces()) std::fprintf(out, "bit %u %d %d %.3f %.3f %.3f %.4f %.4f %.4f %.4f %.3f %.3f %.3f\n", p.id, p.kind, p.look, p.x, p.y, p.z, p.qw, p.qx, p.qy, p.qz, p.hx, p.hy, p.hz);
        for (const FlungBody& b : sim.flung().bodies()) std::fprintf(out, "item %u %.3f %.3f %.3f %.4f %.4f %.4f %.4f %.3f %.3f %.3f\n", entt::to_integral(b.thing), b.x, b.y, b.z, b.qw, b.qx, b.qy, b.qz, b.hx, b.hy, b.hz);
        for (const auto [e, thing, at] : reg.view<const Thing, const Position>().each()) {
            if (thing.category != ThingCategory::Item || sim.map().roof(cellOf(at)) != Roof::None) continue;
            float hx = 0, hy = 0, hz = 0; sim.flung().halfSize(e, hx, hy, hz);
            std::fprintf(out, "item %u %.3f %.3f %.3f 1 0 0 0 %.3f %.3f %.3f\n", entt::to_integral(e), at.x, at.y, ground(at.x, at.y) + hz, hx, hy, hz);
        }
    }
    std::fclose(out);
    std::printf("ground %.3f, walls left %zu, roof left %zu, bits %zu\n", ground(60.0f, 60.0f), walls.size(), roofed.size(), bits.pieces().size());
    return 0;
}
