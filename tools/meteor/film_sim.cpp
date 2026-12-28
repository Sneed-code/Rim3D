// Calls a meteor down on a two-storey wooden house in the game and writes what happens in each frame, for film.py:
//   film_sim <data dir> <out> <seconds>
// Everything here is the game's own rule; the boards that come off are thrown by the blast and fly as in a storm (CycloneDebris.h).
// Out: "wall id x y level stuff", "roof x y", "floor x y level", "land x0 y0 step n" + n rows of n heights (metres; again when the ground changed),
// "frame n", "rock x y z dx dy dz speed half age fall struck crater", "lump i x y z half down", "gone id", "off x y", "hole x y level", "tell what x y z",
// "fire x y level size", "bit id kind look x y z qw qx qy qz hx hy hz".
#include "ColonySim/Construction.h"
#include "ColonySim/CycloneDebris.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Map.h"
#include "ColonySim/Meteors.h"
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
#include <tuple>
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
    // Two storeys, 9 by 7, wood; a stone shed to one side that only gets the blast.
    std::map<uint32_t, CellPos> walls;
    std::set<std::tuple<int, int, int>> floors;
    const auto wall = [&](CellPos c, int stuffNo) {
        const char* names[2] = {"WoodLog", "BlocksGranite"};
        const Entity e = sim.things().spawn("Wall", c);
        const DefId stuff = defs->idOf("Things", names[stuffNo]);
        reg.emplace_or_replace<BuiltOf>(e, BuiltOf{stuff});
        HitPoints& hp = reg.get<HitPoints>(e);
        hp.max = static_cast<int>(std::lround(static_cast<double>(hp.max) * defs->get(stuff).number("stuffProps.statFactors.maxHitPoints", 1.0)));
        hp.current = hp.max;
        walls[entt::to_integral(e)] = c;
        std::fprintf(out, "wall %u %d %d %d %d\n", entt::to_integral(e), c.x, c.y, c.level, stuffNo);
    };
    const auto house = [&](int x0, int y0, int wide, int deep, int storeys, int stuffNo) {
        std::vector<CellPos> roof;
        for (int level = 0; level < storeys; ++level) for (int y = y0; y < y0 + deep; ++y) for (int x = x0; x < x0 + wide; ++x) {
            const CellPos c{x, y, level};
            if (level > 0 && const_cast<Map&>(sim.map()).setUpperFloor(c, true)) { floors.insert({x, y, level}); std::fprintf(out, "floor %d %d %d\n", x, y, level); }
            const bool door = stuffNo == 1 && y == y0 && x == x0 + 2;
            if ((x == x0 || y == y0 || x == x0 + wide - 1 || y == y0 + deep - 1) && !door) wall(c, stuffNo);
            if (level == storeys - 1) roof.push_back(c);
        }
        sim.rooms().addThinRoofs(roof);
    };
    house(60, 61, 9, 7, 2, 0);
    house(76, 60, 5, 5, 1, 1);
    sim.step();
    std::set<std::tuple<int, int, int>> roofed;
    for (const CellPos& c : sim.rooms().thinRoofCells()) { roofed.insert({c.x, c.y, c.level}); std::fprintf(out, "roof %d %d %d\n", c.x, c.y, c.level); }
    const auto ground = [&](float x, float y) { return sim.map().heightAt(x, y, 0); };
    const auto land = [&] {
        std::fprintf(out, "land 44 44 0.25 161\n");
        for (int j = 0; j < 161; ++j) { for (int i = 0; i < 161; ++i) std::fprintf(out, "%.3f ", ground(44.0f + 0.25f * static_cast<float>(i), 44.0f + 0.25f * static_cast<float>(j))); std::fprintf(out, "\n"); }
    };
    land();
    const auto solid = [&](float x, float y, float z) {
        for (int level = 0; level < 2; ++level) {
            const CellPos cell{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
            const float foot = ground(x, y) + 3.0f * static_cast<float>(level);
            if (sim.map().inBounds(cell) && sim.map().obstacleDm(cell) >= 18 && z > foot && z < foot + 3.0f) return true;
        }
        return false;
    };
    CycloneDebris bits(1400);
    auto unit = [n = uint64_t{99}]() mutable { n = splitMix64(n); return static_cast<float>(n & 0xFFFFu) / 65535.0f; };
    float bx = 64.5f, by = 64.5f, bz = ground(64.5f, 64.5f);
    int struck = -1;
    const auto shed = [&](int kind, int look, float x, float y, float z, float hx, float hy, float hz, float density, float blow) {
        DebrisPiece p;
        p.kind = static_cast<uint16_t>(kind); p.look = static_cast<uint16_t>(look);
        p.x = x; p.y = y; p.z = z; p.hx = hx; p.hy = hy; p.hz = hz; p.kg = 8.0f * hx * hy * hz * density;
        const float dx = x - bx, dy = y - by, dz = z - bz + 1.2f, d = std::max(0.8f, std::sqrt(dx * dx + dy * dy + dz * dz));
        const float v = blow * (0.45f + 0.8f * unit()) * std::min(1.0f, 6.0f / d) * std::min(1.0f, std::sqrt(9.0f / std::max(1.0f, p.kg)) + 0.25f);
        p.vx = dx / d * v + 2.0f * (unit() - 0.5f); p.vy = dy / d * v + 2.0f * (unit() - 0.5f); p.vz = dz / d * v + 0.18f * blow * unit();
        p.wx = (unit() - 0.5f) * 0.7f * v; p.wy = (unit() - 0.5f) * 0.7f * v; p.wz = (unit() - 0.5f) * 0.5f * v;
        bits.add(p);
    };
    for (int step = 0; step < static_cast<int>(seconds * 30.0f); ++step) {
        if (step == 0) sim.meteors().call(kNoEntity, 64.5f, 64.5f, 0, 0.35f, 1.0f, 7.0f, 12.0f, 150.0f, "Meteor", 11);
        sim.step();
        std::fprintf(out, "frame %d\n", step);
        bool changed = false;
        for (const Event& e : sim.events()) if (e.type == EventType::Spell) {
            std::fprintf(out, "tell %s %.3f %.3f %.3f\n", e.message.c_str(), e.x, e.y, e.z);
            if (e.message == "impact") { bx = e.x; by = e.y; bz = e.z; struck = step; changed = true; }
        }
        for (const MeteorFall& m : sim.meteors().all()) {
            float x = 0, y = 0, z = 0; meteor::at(m, static_cast<float>(m.age), x, y, z);
            if (m.struck >= 0) { x = m.x; y = m.y; z = m.z; }
            std::fprintf(out, "rock %.3f %.3f %.3f %.5f %.5f %.5f %.2f %.3f %d %d %d\n", x, y, z, m.dirX, m.dirY, m.dirZ, m.speed, meteor::sizeNow(m), m.age, m.fall, m.struck);
            for (size_t i = 0; i < m.chunks.size(); ++i) {
                float cx = 0, cy = 0, cz = 0; meteor::chunkAt(m.chunks[i], static_cast<float>(m.age), cx, cy, cz);
                std::fprintf(out, "lump %zu %.3f %.3f %.3f %.3f %d\n", i, cx, cy, cz, m.chunks[i].size, m.chunks[i].down ? 1 : 0);
            }
        }
        for (const Event& e : sim.events()) {
            if (e.type == EventType::RoofCollapsed) {
                const float x = static_cast<float>(e.cell.x) + 0.5f, y = static_cast<float>(e.cell.y) + 0.5f, z = ground(x, y) + 3.0f * static_cast<float>(e.cell.level) + 3.05f;
                for (int i = 0; i < 4; ++i) shed(0, i, x - 0.375f + 0.25f * static_cast<float>(i), y, z, 0.12f, 0.5f, 0.018f, 480.0f, 17.0f);
                shed(1, 0, x, y, z - 0.1f, 0.05f, 0.5f, 0.05f, 520.0f, 15.0f);
            }
            if (e.type == EventType::BuildingWrecked) {
                const float z = ground(e.x, e.y) + 3.0f * static_cast<float>(e.cell.level);
                if (e.message != "BlocksGranite") {
                    for (int i = 0; i < 5; ++i) shed(0, i, e.x - 0.4f + 0.2f * static_cast<float>(i), e.y, z + 0.9f + 0.5f * unit(), 0.095f, 0.022f, 0.4f + 0.85f * unit(), 480.0f, 19.0f);
                    for (int i = 0; i < 5; ++i) shed(0, i, e.x - 0.4f + 0.2f * static_cast<float>(i), e.y, z + 2.2f, 0.095f, 0.022f, 0.3f + 0.4f * unit(), 480.0f, 19.0f);
                    shed(1, 0, e.x, e.y, z + 1.5f, 0.06f, 0.06f, 0.7f + 0.65f * unit(), 520.0f, 15.0f);
                } else {
                    for (int i = 0; i < 16; ++i) shed(2, i, e.x + unit() - 0.5f, e.y + 0.2f * (unit() - 0.5f), z + 0.2f + 2.6f * unit(), 0.12f + 0.1f * unit(), 0.10f, 0.09f, 2500.0f, 13.0f);
                }
            }
        }
        for (auto it = walls.begin(); it != walls.end();) {
            const Entity e = static_cast<Entity>(it->first);
            if (!reg.valid(e) || !sim.things().spawned(e)) { std::fprintf(out, "gone %u\n", it->first); it = walls.erase(it); } else ++it;
        }
        std::set<std::tuple<int, int, int>> now;
        for (const CellPos& r : sim.rooms().thinRoofCells()) now.insert({r.x, r.y, r.level});
        for (auto it = roofed.begin(); it != roofed.end();) {
            if (now.count(*it) == 0) { std::fprintf(out, "off %d %d %d\n", std::get<0>(*it), std::get<1>(*it), std::get<2>(*it)); it = roofed.erase(it); } else ++it;
        }
        for (auto it = floors.begin(); it != floors.end();) {
            const auto [x, y, level] = *it;
            if (!sim.map().upperFloor(CellPos{x, y, level})) {
                std::fprintf(out, "hole %d %d %d\n", x, y, level);
                const float z = ground(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f) + 3.0f * static_cast<float>(level);
                for (int i = 0; i < 4; ++i) shed(0, i, static_cast<float>(x) + 0.125f + 0.25f * static_cast<float>(i), static_cast<float>(y) + 0.5f, z, 0.12f, 0.3f + 0.2f * unit(), 0.02f, 520.0f, 16.0f);
                it = floors.erase(it);
            } else ++it;
        }
        if (changed) land();
        if (struck >= 0 && step % 3 == 0) for (const auto& [index, f] : sim.fire().all()) { const CellPos c = sim.map().cellAt(index); std::fprintf(out, "fire %d %d %d %.2f\n", c.x, c.y, c.level, f.size); }
        bits.step({}, 1.0f / 30.0f, ground, solid, 1.0e9f, {});
        for (const DebrisPiece& p : bits.pieces()) std::fprintf(out, "bit %u %d %d %.3f %.3f %.3f %.4f %.4f %.4f %.4f %.3f %.3f %.3f\n", p.id, p.kind, p.look, p.x, p.y, p.z, p.qw, p.qx, p.qy, p.qz, p.hx, p.hy, p.hz);
    }
    std::fclose(out);
    std::printf("ground %.3f, walls left %zu, roof left %zu, floors left %zu, bits %zu, fires %zu\n", ground(64.5f, 40.0f), walls.size(), roofed.size(), floors.size(), bits.pieces().size(), sim.fire().count());
    return 0;
}
