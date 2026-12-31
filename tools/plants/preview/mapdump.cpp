// Writes what the game would draw of plants on one piece of a real map: every plant, ground cover and forest piece with its model.
//   mapdump <repo data folder> <seed> <x0> <y0> <width> <height> <out prefix> [<cover x0> <y0> <width> <height>]
// The one start map (docs/design/start-location.md), 1000 m. <out>.txt: one line a plant, `mesh x y z yaw scale scaleZ how` in map metres
// (y grows south), how = plant, cover, edge, dress, hang or side (yaw is then the way the bark faces). <out>.f32: ground heights at
// half metres, row by row. With a cover rectangle: ground cover only in it, and the land itself for tools/terrain_preview/start_view.py:
// <out>.top.f32 the same heights with the rock on them, <out>.kind one byte a cell (Terrain, + 64 on rocky shore), <out>.props the rocks and
// driftwood TerrainDress lays (`kind x y z yaw sx sy sz lean`), <out>.far.f32 the land past the map: 601 x 601 points 40 m apart round the map's middle, ground
// then water level (-999 none), <out>.json the numbers. The picking follows UTerrainSubsystem (PlantKind, PlantTransform, GatherCover) and UProcDressSubsystem.
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/MapPlan.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/PlantLibrary.h"
#include "ColonySim/Plants.h"
#include "ColonySim/ProcDress.h"
#include "ColonySim/Procgen.h"
#include "ColonySim/Sim.h"
#include "ColonySim/TerrainDress.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

static uint64_t hash(uint64_t v) {  // TerrHash
    v += 0x9E3779B97F4A7C15ULL;
    v = (v ^ (v >> 30)) * 0xBF58476D1CE4E5B9ULL;
    v = (v ^ (v >> 27)) * 0x94D049BB133111EBULL;
    return v ^ (v >> 31);
}
static float part(uint64_t h, int at) { return static_cast<float>((h >> at) & 0xFFFF) / 65535.0f; }

int main(int argc, char** argv) {
    if (argc < 8) return 2;
    auto defs = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(argv[1], *defs, errors);
    SimSettings settings{std::strtoull(argv[2], nullptr, 10), 1000, 0, 0};
    settings.scenario = "Crashlanded";
    settings.world.enabled = true;
    settings.world.generator = World::kHomeGenerator;
    const Sim sim(settings, defs);
    const int x0 = std::atoi(argv[3]), y0 = std::atoi(argv[4]), w = std::atoi(argv[5]), h = std::atoi(argv[6]);
    const std::string out = argv[7];
    const Map& map = sim.map();
    const bool land = argc >= 12;
    const int cx0 = land ? std::atoi(argv[8]) : x0, cy0 = land ? std::atoi(argv[9]) : y0;
    const int cx1 = cx0 + (land ? std::atoi(argv[10]) : w), cy1 = cy0 + (land ? std::atoi(argv[11]) : h);
    const Plants& plants = sim.plants();
    const PlantLibrary lib = PlantLibrary::from(*defs);
    const WorldSite* place = sim.site();
    bool coast = false;
    for (int d = 0; d < 8; ++d) {
        const int next = sim.world()->neighbour(place->tile, d);
        coast = coast || (next >= 0 && sim.world()->tile(next).water);
    }
    const PlantSites sites = PlantSites::from(map, plants, place->temperature, place->rainfall, coast);
    const uint64_t seed = place->mapSeed;
    std::FILE* f = std::fopen((out + ".f32").c_str(), "wb");
    for (int y = 0; y <= 2 * h; ++y) {
        for (int x = 0; x <= 2 * w; ++x) {
            const float z = map.heightAt(static_cast<float>(x0) + 0.5f * static_cast<float>(x), static_cast<float>(y0) + 0.5f * static_cast<float>(y));
            std::fwrite(&z, 4, 1, f);
        }
    }
    std::fclose(f);
    if (land) {
        const TerrainDress& dress = sim.terrainDress();
        f = std::fopen((out + ".top.f32").c_str(), "wb");
        for (int y = 0; y <= 2 * h; ++y) {
            for (int x = 0; x <= 2 * w; ++x) {
                const float px = static_cast<float>(x0) + 0.5f * static_cast<float>(x), py = static_cast<float>(y0) + 0.5f * static_cast<float>(y);
                const CellPos c{std::clamp(static_cast<int>(px), 0, map.width() - 1), std::clamp(static_cast<int>(py), 0, map.height() - 1), 0};
                const float z = map.terrain(c) == Terrain::Rock ? std::max(map.heightAt(px, py), dress.rockTop(map, px, py)) : map.heightAt(px, py);
                std::fwrite(&z, 4, 1, f);
            }
        }
        std::fclose(f);
        f = std::fopen((out + ".kind").c_str(), "wb");
        for (int y = y0; y < y0 + h; ++y) {
            for (int x = x0; x < x0 + w; ++x) {
                const MapCoast::Here here = map.coast().at(static_cast<float>(x), static_cast<float>(y));
                std::fputc(static_cast<int>(map.terrain({x, y, 0})) + (map.coast().on && here.rocky && here.s > -here.beachW ? 64 : 0), f);
            }
        }
        std::fclose(f);
        f = std::fopen((out + ".props").c_str(), "w");
        for (int cy = 0; cy < dress.chunksY(); ++cy) {
            for (int cx = 0; cx < dress.chunksX(); ++cx) {
                for (const TerrainPiece& p : dress.chunk(cx, cy)) {
                    std::fprintf(f, "%s %.2f %.2f %.2f %.1f %.3f %.3f %.3f %.1f\n", dress.pieceNames()[p.kind].c_str(), static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.z), static_cast<double>(p.yawDeg),
                                 static_cast<double>(p.sx), static_cast<double>(p.sy), static_cast<double>(p.sz), static_cast<double>(p.leanDeg));
                }
            }
        }
        std::fclose(f);
        f = std::fopen((out + ".far.f32").c_str(), "wb");
        for (int y = -300; y <= 300; ++y) {
            for (int x = -300; x <= 300; ++x) {
                const OuterLandPoint p = sim.outerLand()->at(500.0 + 40.0 * x, 500.0 + 40.0 * y);
                const float two[2] = {p.ground, p.hasWater() ? p.waterLevel : -999.0f};
                std::fwrite(two, 4, 2, f);
            }
        }
        std::fclose(f);
        f = std::fopen((out + ".json").c_str(), "w");
        std::fprintf(f, "{\"water\": %.3f, \"areas\": [", static_cast<double>(map.waterTable()));
        for (size_t i = 0; map.plan() != nullptr && i < map.plan()->areas().size(); ++i) {
            const PlanArea& a = map.plan()->areas()[i];
            std::fprintf(f, "%s[\"%s\", %.1f, %.1f, %.1f, %.1f]", i > 0 ? ", " : "", a.name.c_str(), static_cast<double>(a.x), static_cast<double>(a.y), static_cast<double>(a.rx), static_cast<double>(a.ry));
        }
        std::fprintf(f, "]}\n");
        std::fclose(f);
    }
    f = std::fopen((out + ".txt").c_str(), "w");
    const auto put = [&](int model, float x, float y, float z, float yaw, float s, float sz, const char* how) {
        std::fprintf(f, "%s %.3f %.3f %.3f %.1f %.3f %.3f %s\n", lib.models()[static_cast<size_t>(model)].mesh.c_str(), static_cast<double>(x), static_cast<double>(y), static_cast<double>(z),
                     static_cast<double>(yaw), static_cast<double>(s), static_cast<double>(sz), how);
    };
    const int open = lib.drawIndex("GroundCoverOpen"), shady = lib.drawIndex("GroundCoverShade"), edge = lib.drawIndex("GroundCoverEdge");
    const auto low = [&](PlantPick p, uint64_t roll, float most) {  // LibraryCover
        if (!p.valid() || lib.models()[static_cast<size_t>(p.model)].heightM <= most) return p.model;
        for (const auto& list : lib.species()[static_cast<size_t>(p.species)].models) {
            if (list.empty()) continue;
            const auto m = static_cast<int>(list[static_cast<size_t>(roll % list.size())]);
            if (lib.models()[static_cast<size_t>(m)].heightM <= most) return m;
        }
        return -1;
    };
    int none = 0;
    for (int y = y0; y < y0 + h; ++y) {
        for (int x = x0; x < x0 + w; ++x) {
            const CellPos c{x, y, 0};
            if (!map.inBounds(c)) continue;
            const int index = map.index(c);
            const float fx = static_cast<float>(x), fy = static_cast<float>(y);
            const PlantSite site = sites.at(fx + 0.5f, fy + 0.5f, plants.fertility(c));
            const bool has = plants.has(c);
            if (map.terrain(c) == Terrain::Soil && map.buildingAt(c) == kNoEntity && plants.fertility(c) >= 0.5f && open >= 0 && x >= cx0 && y >= cy0 && x < cx1 && y < cy1) {
                const float rich = std::clamp((plants.fertility(c) - 0.5f) / 0.9f, 0.0f, 1.0f);
                const uint64_t e = hash(static_cast<uint64_t>(index) * 8ULL + 7ULL + 0x3D91A7B5ULL);
                if (!has && site.shade > 0.04f && site.shade < 0.96f && part(e, 0) < 0.3f * 4.0f * site.shade * (1.0f - site.shade)) {
                    const float px = fx + 0.1f + 0.8f * part(e, 16), py = fy + 0.1f + 0.8f * part(e, 32), turn = part(e, 48);
                    const int m = low(lib.pick(edge, site, px, py, PlantAge::Young, seed), e >> 24, 1.3f);
                    if (m >= 0) put(m, px, py, map.heightAt(px, py) - 0.02f, turn * 7919.0f, 0.8f + 0.45f * turn, 0.8f + 0.45f * turn, "edge");
                }
                const float chance = (0.4f + 0.55f * rich) * (has ? 0.5f : 1.0f) * 1.3f;
                for (int t = 0; t < 3; ++t) {
                    const uint64_t r = hash(static_cast<uint64_t>(index) * 8ULL + static_cast<uint64_t>(t) + 0x6C8E9CF5ULL);
                    if (part(r, 0) >= chance) continue;
                    const float px = fx + 0.05f + part(r, 16) * 0.9f, py = fy + 0.05f + part(r, 32) * 0.9f, turn = part(r, 48);
                    const int m = low(lib.pick(site.shade > 0.3f + 0.15f * turn ? shady : open, site, px, py, PlantAge::Grown, seed), r >> 24, 0.6f);
                    const float s = (0.75f + 0.25f * rich) * (0.8f + 0.4f * turn);
                    if (m >= 0) put(m, px, py, map.heightAt(px, py) - 0.02f, turn * 7919.0f, s, s, "cover");
                }
            }
            if (!has) continue;
            const Def& def = defs->get(plants.defAt(c));
            const float grown = 0.2f + 0.8f * static_cast<float>(static_cast<int>(6.0 * plants.growth(c) / kPlantFullGrowth)) / 6.0f;
            const auto fit = static_cast<float>(def.number("visual.fitHeight", 0.0) * def.number("visual.scale", 1.0));
            const float life = static_cast<float>(plants.ageHours(c)) / static_cast<float>(std::max(plants.lifespanHours(plants.defAt(c)), 1u));
            const float health = static_cast<float>(plants.hitPoints(c)) / static_cast<float>(std::max(plants.maxHitPoints(c), 1));
            const PlantPick p = lib.pick(def.defName(), site, fx + 0.5f, fy + 0.5f, plantAgeOf(plants.growth(c), life, health, false), seed, fit);
            if (!p.valid()) {
                ++none;
                continue;
            }
            const float tall = lib.models()[static_cast<size_t>(p.model)].heightM;
            const uint64_t r = hash(static_cast<uint64_t>(index) + 0x517CC1B7ULL);
            float px = 0.0f, py = 0.0f;
            Plants::stemPoint(index, x, y, px, py);
            const float s = (fit > 0.0f ? std::clamp(fit * grown / tall, tall > 4.0f ? 0.6f : 0.75f, tall > 4.0f ? 1.6f : 1.3f) : 1.0f) * (1.0f + (part(r, 48) - 0.5f) * 0.3f);
            put(p.model, px, py, map.heightAt(px, py), part(r, 32) * 360.0f, s, s, "plant");
        }
    }
    int dressed = 0, plain = 0;
    if (sim.procgen() != nullptr) {
        const ProcDress& dress = sim.procgen()->dress();
        for (int cy = 0; cy < dress.chunksY(); ++cy) {
            for (int cx = 0; cx < dress.chunksX(); ++cx) {
                for (const ProcPiece& p : dress.chunk(cx, cy)) {
                    if (p.draw == 0 || p.x < static_cast<float>(x0) || p.y < static_cast<float>(y0) || p.x >= static_cast<float>(x0 + w) || p.y >= static_cast<float>(y0 + h)) continue;
                    const PlantPick k = dressPick(lib, sites, p, seed);
                    if (!k.valid()) {
                        ++plain;
                        continue;
                    }
                    ++dressed;
                    const float tall = lib.models()[static_cast<size_t>(k.model)].heightM, s = 0.8f + 0.4f * static_cast<float>(p.tint) / 255.0f;
                    if (p.attach == PlantAttach::CanopyHang) {
                        put(k.model, p.x, p.y, p.z + p.reach, p.yawDeg, s, std::clamp(p.reach / std::max(tall, 0.1f), 0.6f, 1.7f), "hang");
                    } else if (p.attach == PlantAttach::TrunkSide || p.attach == PlantAttach::TrunkBase) {
                        put(k.model, p.x, p.y, tall > 1.0f ? map.heightAt(p.x, p.y) - 0.05f : p.z, p.yawDeg, s, s, "side");
                    } else {
                        put(k.model, p.x, p.y, p.z, p.yawDeg, s, s, "dress");
                    }
                }
            }
        }
    }
    std::fclose(f);
    std::printf("plants without a library model %d, forest pieces drawn %d, left to their own mesh %d\n", none, dressed, plain);
    return 0;
}
