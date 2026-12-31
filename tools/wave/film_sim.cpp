// Runs the game with a crushing wave cast at people, loose things and two walls, and writes every step from the cast on, for motion.py and look.cpp:
//   film_sim <data dir> <out folder> <seconds> [b]
// fields.bin: a frame a step (look.cpp). scene.txt: "frame n", "wave seconds", "wall id x y stuff", "hurt id left", "gone id", "body k x y z vx vy vz state"
// (0 the caster; state 0 stands, 1 in the air, 2 lies), "item id def x y z qw qx qy qz hx hy hz", "bit kind look x y z qw qx qy qz hx hy hz".
// Everything here is the game's own rule; what comes off a wall is thrown as UWaveSubsystem throws it.
#include "ColonySim/Abilities.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/CycloneDebris.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Waves.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

int main(int argc, char** argv) {
    if (argc < 4) return 1;
    auto defs = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(argv[1], *defs, errors);
    const std::string out = argv[2];
    FILE* scene = std::fopen((out + "/scene.txt").c_str(), "w");
    FILE* fields = std::fopen((out + "/fields.bin").c_str(), "wb");
    for (const std::string& e : errors) std::fprintf(stderr, "%s\n", e.c_str());
    if (!errors.empty() || scene == nullptr || fields == nullptr) return 1;
    Sim sim(SimSettings{7, 128, 0, 0, true}, defs);
    sim.spares().friends = false;
    for (int y = 0; y < 128; ++y) for (int x = 0; x < 128; ++x) sim.plants().remove(CellPos{x, y, 0});
    entt::registry& reg = sim.things().registry();
    std::vector<Entity> people;
    std::vector<std::pair<float, float>> spots{{40.5f, 40.5f}, {46.6f, 41.4f}, {49.2f, 38.7f}, {56.7f, 43.9f}};
    for (const auto& [x, y] : spots) {
        const Entity e = sim.things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0}, 1);
        (void)reg.get_or_emplace<Colonist>(e);
        people.push_back(e);
        sim.step();
        sim.submit(DraftCommand{e, true});
    }
    std::map<uint32_t, int> walls;
    const auto wall = [&](const char* stuffName, int stuffNo, int x, int y) {
        const Entity e = sim.things().spawn("Wall", CellPos{x, y, 0});
        const DefId stuff = defs->idOf("Things", stuffName);
        reg.emplace_or_replace<BuiltOf>(e, BuiltOf{stuff});
        HitPoints& hp = reg.get<HitPoints>(e);
        hp.max = static_cast<int>(std::lround(static_cast<double>(hp.max) * defs->get(stuff).number("stuffProps.statFactors.maxHitPoints", 1.0)));
        hp.current = hp.max;
        walls[entt::to_integral(e)] = hp.current;
        std::fprintf(scene, "wall %u %d %d %d\n", entt::to_integral(e), x, y, stuffNo);
    };
    for (int y = 35; y <= 39; ++y) wall("WoodLog", 0, 53, y);
    for (int y = 42; y <= 46; ++y) wall("BlocksGranite", 1, 54, y);
    const char* loose[] = {"WoodLog", "Steel", "Cloth"};
    for (int i = 0; i < 9; ++i) sim.things().spawn(loose[i % 3], CellPos{46 + i, 37 + (i * 5) % 7, 0}, 12);
    const auto order = [&](AbilityAction action) {
        AbilityCommand c;
        c.action = action; c.pawn = people[0]; c.key = "CrushingWave";
        c.aimX = 60.5f; c.aimY = 40.5f; c.aimZ = sim.map().heightAt(c.aimX, c.aimY) + 1.2f;
        sim.submit(c);
    };
    order(AbilityAction::Grant);
    for (int i = 0; i < 4; ++i) sim.step();
    for (size_t i = 0; i < people.size(); ++i) {
        reg.get<Position>(people[i]).x = spots[i].first;
        reg.get<Position>(people[i]).y = spots[i].second;
        reg.get<Posture>(people[i]).facingX = 1.0f;
        reg.get<Posture>(people[i]).facingY = 0.0f;
    }
    order(AbilityAction::Cast);
    const auto ground = [&](float x, float y) { return sim.map().heightAt(x, y, 0); };
    std::vector<float> wet(static_cast<size_t>(wave::kSide * wave::kSide));
    wave::Field none;
    none.clear(41.0f, 40.5f - 0.25f * static_cast<float>(wave::kSide));
    CycloneDebris bits(300);
    auto unit = [n = uint64_t{99}]() mutable { n = splitMix64(n); return static_cast<float>(n & 0xFFFFu) / 65535.0f; };
    const auto shed = [&](int kind, int look, float x, float y, float z, float hx, float hy, float hz, float density) {
        DebrisPiece p;
        p.kind = static_cast<uint16_t>(kind); p.look = static_cast<uint16_t>(look); p.x = x; p.y = y; p.z = z; p.hx = hx; p.hy = hy; p.hz = hz; p.kg = 8.0f * hx * hy * hz * density;
        p.vx = 5.0f + 4.0f * unit(); p.vy = 2.0f * (unit() - 0.5f); p.vz = 2.0f * unit(); p.wy = 3.0f * unit(); p.wx = 2.0f * (unit() - 0.5f); p.wz = 2.0f * (unit() - 0.5f);
        bits.add(p);
    };
    const auto solid = [&](float x, float y, float z) {
        const CellPos cell{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
        return sim.map().inBounds(cell) && sim.map().obstacleDm(cell) >= 18 && z < ground(x, y) + 3.0f;
    };
    int shown = 0;
    for (int step = 0; step < static_cast<int>(std::strtof(argv[3], nullptr) * 30.0f); ++step) {
        sim.step();
        const std::vector<Wave>& all = sim.waves().all();
        const wave::Field& f = all.empty() ? none : all.front().water;
        if (!all.empty()) { none = f; for (auto* v : {&none.h, &none.mx, &none.my, &none.foam}) for (float& q : *v) q = 0.0f; ++shown; }
        const float corner[2] = {f.x0, f.y0};
        std::fwrite(corner, 4, 2, fields);
        for (const auto* v : {&f.h, &f.mx, &f.my, &f.bed, &f.foam}) std::fwrite(v->data(), 4, v->size(), fields);
        for (int iy = 0; iy < wave::kSide; ++iy) for (int ix = 0; ix < wave::kSide; ++ix) {
            const size_t i = wave::Field::at(ix, iy);
            const float g = static_cast<float>(f.ground[i]);
            std::fwrite(&g, 4, 1, fields);
            wet[i] = sim.waves().wetAt(CellPos{static_cast<int>(std::floor(f.middleX(ix))), static_cast<int>(std::floor(f.middleY(iy))), 0});
        }
        std::fwrite(wet.data(), 4, wet.size(), fields);
        std::fprintf(scene, "frame %d\nwave %.3f\n", step, all.empty() ? -1.0f : static_cast<float>(all.front().age) / 30.0f);
        for (const Event& e : sim.events()) if (e.type == EventType::Spell) std::fprintf(scene, "event %s %.2f %.2f %.2f %.3f\n", e.message.c_str(), e.x, e.y, e.z, e.amount);
        for (size_t i = 0; i < people.size(); ++i) {
            const Position& p = reg.get<Position>(people[i]);
            const Thrown* t = reg.try_get<Thrown>(people[i]);
            const bool lies = reg.get<Health>(people[i]).downed || reg.get<Posture>(people[i]).stance == Stance::Prone;
            std::fprintf(scene, "body %zu %.3f %.3f %.3f %.3f %.3f %.3f %d\n", i, p.x, p.y, t ? t->z : ground(p.x, p.y), t ? t->vx * 30 : 0.0f, t ? t->vy * 30 : 0.0f, t ? t->vz * 30 : 0.0f, t ? 1 : lies ? 2 : 0);
        }
        for (auto it = walls.begin(); it != walls.end();) {
            const Entity e = static_cast<Entity>(it->first);
            if (!reg.valid(e) || !sim.things().spawned(e)) { std::fprintf(scene, "gone %u\n", it->first); it = walls.erase(it); continue; }
            if (const int hp = reg.get<HitPoints>(e).current; hp != it->second) { it->second = hp; std::fprintf(scene, "hurt %u %.3f\n", it->first, static_cast<float>(hp) / static_cast<float>(reg.get<HitPoints>(e).max)); }
            ++it;
        }
        for (const Event& e : sim.events()) {
            if (e.type != EventType::BuildingWrecked) continue;
            const float z = ground(e.x, e.y);
            if (e.message == "BlocksGranite") { for (int i = 0; i < 16; ++i) shed(2, i, e.x, e.y + unit() - 0.5f, z + 0.2f + 2.6f * unit(), 0.10f, 0.12f + 0.1f * unit(), 0.09f, 2500.0f); continue; }
            for (int i = 0; i < 5; ++i) shed(0, i, e.x, e.y - 0.4f + 0.2f * static_cast<float>(i), z + 0.9f + 0.5f * unit(), 0.022f, 0.095f, 0.6f + 0.75f * unit(), 480.0f);
            for (int i = 0; i < 5; ++i) shed(0, i, e.x, e.y - 0.4f + 0.2f * static_cast<float>(i), z + 2.2f, 0.022f, 0.095f, 0.3f + 0.4f * unit(), 480.0f);
            shed(1, 0, e.x, e.y, z + 1.5f, 0.06f, 0.06f, 1.35f, 520.0f);
        }
        for (int k = 0; k < 2; ++k) {
            bits.wash(1.0f / 60.0f, ground, [&](float x, float y, float& d, float& vx, float& vy) { return f.sample(x, y, d, vx, vy); });
            bits.step({}, 1.0f / 60.0f, ground, solid, 1.0e9f);
        }
        for (const DebrisPiece& p : bits.pieces()) std::fprintf(scene, "bit %d %d %.3f %.3f %.3f %.4f %.4f %.4f %.4f %.3f %.3f %.3f\n", p.kind, p.look, p.x, p.y, p.z, p.qw, p.qx, p.qy, p.qz, p.hx, p.hy, p.hz);
        const auto item = [&](Entity e, float x, float y, float z, float qw, float qx, float qy, float qz, float hx, float hy, float hz) {
            std::fprintf(scene, "item %u %s %.3f %.3f %.3f %.4f %.4f %.4f %.4f %.3f %.3f %.3f\n", entt::to_integral(e), defs->get(reg.get<Thing>(e).def).defName().c_str(), x, y, z, qw, qx, qy, qz, hx, hy, hz);
        };
        for (const FlungBody& b : sim.flung().bodies()) item(b.thing, b.x, b.y, b.z, b.qw, b.qx, b.qy, b.qz, b.hx, b.hy, b.hz);
        for (const auto [e, thing, at] : reg.view<const Thing, const Position>().each()) {
            if (thing.category != ThingCategory::Item) continue;
            float hx = 0, hy = 0, hz = 0; sim.flung().halfSize(e, hx, hy, hz);
            item(e, at.x, at.y, ground(at.x, at.y) + hz, 1, 0, 0, 0, hx, hy, hz);
        }
    }
    std::fclose(scene); std::fclose(fields);
    std::printf("ground %.3f, wave steps %d, walls left %zu\n", ground(45.0f, 40.0f), shown, walls.size());
    for (const Entity e : people) std::printf("%.2f %.2f\n", reg.get<Position>(e).x, reg.get<Position>(e).y);
    return 0;
}
