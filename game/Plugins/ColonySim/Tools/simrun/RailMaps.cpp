#include "RailMaps.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Highway.h"
#include "ColonySim/Railway.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trains.h"
#include "ColonySim/World.h"

#include <stb_image_write.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

namespace railmaps {

namespace {

constexpr int kRailPx = 3;  // pixels a metre

struct RailRgb {
    float r, g, b;
};

bool draw(const colony::Sim& sim, const std::string& file) {
    const colony::Map& map = sim.map();
    const int w = map.width() * kRailPx;
    const int h = map.height() * kRailPx;
    std::vector<unsigned char> px(static_cast<size_t>(w) * static_cast<size_t>(h) * 3);
    const auto put = [&](int x, int y, RailRgb c) {
        if (x < 0 || y < 0 || x >= w || y >= h) {
            return;
        }
        unsigned char* p = &px[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 3];
        p[0] = static_cast<unsigned char>(std::clamp(c.r, 0.0f, 255.0f));
        p[1] = static_cast<unsigned char>(std::clamp(c.g, 0.0f, 255.0f));
        p[2] = static_cast<unsigned char>(std::clamp(c.b, 0.0f, 255.0f));
    };
    for (int y = 0; y < map.height(); ++y) {
        for (int x = 0; x < map.width(); ++x) {
            const colony::CellPos c{x, y, 0};
            RailRgb col{118, 128, 78};
            switch (map.terrain(c)) {
                case colony::Terrain::Water: col = {44, 78, 110}; break;
                case colony::Terrain::ShallowWater: col = {78, 122, 144}; break;
                case colony::Terrain::Sand: col = {196, 180, 132}; break;
                case colony::Terrain::Rock: col = {88, 82, 78}; break;
                case colony::Terrain::RoughStone: col = {136, 128, 116}; break;
                case colony::Terrain::Marsh:
                case colony::Terrain::Mud: col = {92, 96, 66}; break;
                default: break;
            }
            if (const colony::DefId floor = sim.floors().at(c); floor.valid()) {
                const std::string& name = sim.defs().get(floor).defName();
                col = name == "RailBallast" ? RailRgb{112, 104, 98} : name == "RailPlatform" ? RailRgb{206, 202, 192}
                      : name == "RoadAsphalt" ? RailRgb{46, 46, 50} : name == "BrokenAsphalt" ? RailRgb{62, 60, 60} : name == "PackedDirt" ? RailRgb{150, 116, 78} : RailRgb{160, 152, 138};
            } else if (sim.plants().isTree(c)) {
                col = {58, 92, 48};
            }
            if (map.hasDeck(c)) {
                col = {170, 150, 120};
            } else if (map.passage(c) == colony::Passage::Blocked) {
                col = {40, 34, 32};
            }
            const float slope = x > 0 && y > 0 ? (map.groundHeight(x, y) - map.groundHeight(x - 1, y - 1)) : 0.0f;
            const float light = std::clamp(1.0f + 0.5f * slope, 0.6f, 1.4f);
            for (int k = 0; k < kRailPx * kRailPx; ++k) {
                put(x * kRailPx + k % kRailPx, y * kRailPx + k / kRailPx, RailRgb{col.r * light, col.g * light, col.b * light});
            }
        }
    }
    if (const colony::RailLayout* rail = sim.railway()) {
        for (const colony::RailRoute& r : rail->routes) {
            for (float s = static_cast<float>(r.ownFrom) * colony::kRailStepM; s < static_cast<float>(r.ownTo) * colony::kRailStepM; s += 0.2f) {
                for (const float track : {-colony::kRailTrackM, colony::kRailTrackM}) {
                    for (const float gauge : {-0.72f, 0.72f}) {
                        const colony::RailPose p = r.at(s, track + gauge);
                        put(static_cast<int>(p.x * kRailPx), static_cast<int>(p.y * kRailPx), RailRgb{30, 28, 30});
                    }
                }
            }
        }
        if (sim.trains() != nullptr) {
            for (const colony::TrainView& t : sim.trains()->trains()) {
                for (const colony::TrainCar& car : t.cars) {
                    for (float a = -11.6f; a < 11.6f; a += 0.25f) {
                        for (float b = -1.45f; b < 1.45f; b += 0.25f) {
                            put(static_cast<int>((car.pose.x + car.pose.dirX * a - car.pose.dirY * b) * kRailPx),
                                static_cast<int>((car.pose.y + car.pose.dirY * a + car.pose.dirX * b) * kRailPx), car.head ? RailRgb{190, 30, 36} : RailRgb{232, 230, 224});
                        }
                    }
                }
            }
        }
    }
    return stbi_write_png(file.c_str(), w, h, 3, px.data(), w * 3) != 0;
}

}  // namespace

int run(unsigned long long seed, const std::string& dir, bool check, std::shared_ptr<const colony::DefDatabase> defs, bool home) {
    colony::SimSettings s;
    s.seed = seed;
    s.mapSize = 256;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    s.world.seed = seed;
    s.world.generator = home ? colony::World::kHomeGenerator : 0;
    s.checkpointEvery = 0;
    colony::Sim sim(s, defs);
    const colony::World* world = sim.world();
    if (world == nullptr || world->railStops().empty()) {
        std::fprintf(stderr, "no railway in this world\n");
        return 2;
    }
    std::vector<int> tiles;
    for (const colony::WorldRailStop& stop : world->railStops()) {
        tiles.push_back(stop.tile);
    }
    std::set<int> seen(tiles.begin(), tiles.end());
    for (const std::vector<int>& line : world->railLines()) {
        for (size_t i = 1; i + 1 < line.size(); i += 3) {
            if (seen.insert(line[i]).second && tiles.size() < world->railStops().size() + 6) {
                tiles.push_back(line[i]);
            }
        }
    }
    // And along the highways from the start (Highway.h).
    size_t highways = 0;
    for (const colony::WorldRoad& r : world->roads()) {
        if (r.kind == colony::RoadKind::Highway && highways < 14 && (highways % 2 == 0 || world->tile(r.tileA).settlement != colony::kNoSettlement) && r.tileA != world->cityTile() && seen.insert(r.tileA).second) {
            tiles.push_back(r.tileA);
        }
        highways += r.kind == colony::RoadKind::Highway ? 1 : 0;
    }
    // The traveller stands about in towns that may be at war with the colony.
    for (const colony::GodModeAction guard : {colony::GodModeAction::SafeOn, colony::GodModeAction::PeaceOn}) {
        colony::GodModeCommand on;
        on.action = guard;
        sim.submit(on);
    }
    sim.step();
    int failures = 0;
    for (const int tile : tiles) {
        colony::GodModeCommand go;
        go.action = colony::GodModeAction::Travel;
        go.recipe = std::to_string(tile);
        const auto start = std::chrono::steady_clock::now();
        sim.submit(go);
        sim.step();
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        const colony::Sim* there = sim.otherMap(tile);
        if (there == nullptr) {
            std::string why;
            for (const colony::Event& e : sim.events()) {
                why = e.type == colony::EventType::CommandFailed ? e.message : why;
            }
            std::printf("tile %d: no map (%s)\n", tile, why.c_str());
            ++failures;
            continue;
        }
        const colony::RailLayout* rail = there->railway();
        // On to the next train, so that it shows.
        const int64_t wait = there->trains() != nullptr ? there->trains()->timetable().nextAt(tile, there->time().steps) : -1;
        std::printf("tile %d (%d,%d) %s: map %d, %.0f ms, %zu routes, town %d at %d,%d, %zu bridge cells, %s, next train in %lld steps\n", tile, world->tileX(tile),
                    world->tileY(tile), sim.placeName(tile).c_str(), there->map().width(), ms, rail != nullptr ? rail->routes.size() : 0,
                    rail != nullptr ? rail->townSize : 0, rail != nullptr ? rail->town.x : 0, rail != nullptr ? rail->town.y : 0,
                    rail != nullptr ? rail->bridges.size() : 0, there->trains() != nullptr && there->trains()->blocked() ? "BLOCKED" : "clear", static_cast<long long>(wait));
        if (const colony::HighwayLayout* road = there->highway()) {
            float steep = 0.0f;
            float metres = 0.0f;
            for (const colony::RailRoute& r : road->lines) {
                for (size_t i = 1; i < r.z.size(); ++i) {
                    steep = std::max(steep, std::fabs(r.z[i] - r.z[i - 1]) / colony::kRailStepM);
                }
                metres += r.length();
            }
            std::printf("  highway: %zu lines, %.0f m, steepest %.1f %%\n", road->lines.size(), static_cast<double>(metres), 100.0 * static_cast<double>(steep));
        }
        if (world->tile(tile).road == colony::RoadKind::Highway && tile != world->cityTile()) {
            failures += there->highway() == nullptr ? 1 : 0;
        }
        failures += (rail == nullptr && world->tile(tile).rail) || (there->trains() != nullptr && there->trains()->blocked()) ? 1 : 0;
        for (int64_t i = 0; i < std::min<int64_t>(wait, 1500); ++i) {
            sim.step();
        }
        if (!draw(*there, dir + "/rail-" + std::to_string(tile) + ".png")) {
            std::fprintf(stderr, "could not write into %s\n", dir.c_str());
            return 1;
        }
    }
    return check && failures > 0 ? 1 : 0;
}

}  // namespace railmaps
