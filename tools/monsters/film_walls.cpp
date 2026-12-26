// Runs the game's own wall running (docs/design/wall-running.md) in a street and writes where each creature is at every
// step, for film_hard.py:   film_walls <the repo's data folder> <out> <walls: "x0,y0,x1,y1;..."> <prey x,y> <def> <x,y;x,y;...> <steps>
// Out, one line a step and creature: number step move leapStep leapSteps  x y z  up x y z  ahead x y z  strikes
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hunter.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/WallRun.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::vector<std::vector<int>> filmNumbers(const std::string& text) {
    std::vector<std::vector<int>> out;
    std::stringstream groups(text);
    for (std::string group; std::getline(groups, group, ';');) {
        std::stringstream parts(group);
        out.emplace_back();
        for (std::string part; std::getline(parts, part, ',');) {
            out.back().push_back(std::atoi(part.c_str()));
        }
    }
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 8) {
        std::fprintf(stderr, "see the head of film_walls.cpp\n");
        return 2;
    }
    auto defs = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(argv[1], *defs, errors);
    SimSettings s;
    s.seed = 11;
    s.mapSize = 128;
    s.flatMap = true;
    s.startSecond = 20 * kSecondsPerDay + 22 * kSecondsPerHour;
    Sim sim(s, defs);
    entt::registry& reg = sim.things().registry();
    for (const auto& w : filmNumbers(argv[3])) {
        for (int y = w[1]; y <= w[3]; ++y) {
            for (int x = w[0]; x <= w[2]; ++x) {
                (void)sim.things().spawn("Wall", CellPos{x, y, 0});
            }
        }
    }
    const std::vector<int> at = filmNumbers(argv[4])[0];
    const Entity prey = sim.things().spawn("Human", CellPos{at[0], at[1], 0});
    (void)reg.get_or_emplace<Colonist>(prey);
    reg.emplace_or_replace<Stunned>(prey, Stunned{100000});
    std::vector<Entity> pack;
    for (const auto& c : filmNumbers(argv[6])) {
        const Entity m = sim.things().spawn(argv[5], CellPos{c[0], c[1], 0});
        reg.emplace_or_replace<Faction>(m, Faction{sim.raids().factionId("Haunts")});
        Fighter& f = sim.fighters().enlist(m, "hunting");
        f.advances = true;
        f.hasGoal = true;
        f.goal = CellPos{at[0], at[1], 0};
        Hunter h;
        h.aloneSince = std::max<int64_t>(1, sim.time().seconds);
        reg.emplace_or_replace<Hunter>(m, h);
        pack.push_back(m);
    }
    FILE* out = std::fopen(argv[2], "w");
    if (out == nullptr) {
        return 1;
    }
    for (int step = 0; step < std::atoi(argv[7]); ++step) {
        sim.step();
        for (size_t i = 0; i < pack.size(); ++i) {
            const Position& p = reg.get<Position>(pack[i]);
            const Posture& q = reg.get<Posture>(pack[i]);
            WallRunner w;
            w.at.x = p.x;
            w.at.y = p.y;
            w.at.z = sim.map().heightAt(p.x, p.y);
            w.fx = q.facingX;
            w.fy = q.facingY;
            w.fz = 0.0f;
            if (sim.walls().running(pack[i])) {
                w = *sim.walls().of(pack[i]);
            }
            std::fprintf(out, "%d %d %d %d %d  %.4f %.4f %.4f  %.4f %.4f %.4f  %.4f %.4f %.4f  %d\n", static_cast<int>(i), step, static_cast<int>(w.move), w.step, w.leapSteps,
                         static_cast<double>(w.at.x), static_cast<double>(w.at.y), static_cast<double>(w.at.z), static_cast<double>(w.at.nx), static_cast<double>(w.at.ny),
                         static_cast<double>(w.at.nz), static_cast<double>(w.fx), static_cast<double>(w.fy), static_cast<double>(w.fz), static_cast<int>(sim.walls().strikes()));
        }
    }
    std::fclose(out);
    return 0;
}
