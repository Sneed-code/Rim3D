#include "ColonySim/RuinGen.h"

#include "ColonySim/Random.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

namespace {

colony::ruins::TerrainGrid ruinCliMakeTerrain(int w, int h, uint64_t seed, bool withObstacles) {
    colony::ruins::TerrainGrid grid{};
    grid.width_ = w;
    grid.height_ = h;
    grid.cellSizeM_ = 1.0f;
    grid.windDirDeg_ = 235.0f;
    const size_t n = static_cast<size_t>(w * h);
    grid.heights_.assign(n, 0.0f);
    grid.moisture_.assign(n, 0.55f);
    grid.waterMask_.assign(n, 0);
    grid.roadMask_.assign(n, 0);
    grid.cliffMask_.assign(n, 0);

    const float phaseX = static_cast<float>(colony::splitMix64(seed) & 0xFFFFULL) * 0.001f;
    const float phaseY = static_cast<float>(colony::splitMix64(seed ^ 0x55AAULL) & 0xFFFFULL) * 0.001f;

    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = grid.idx(x, y);
            const float fx = static_cast<float>(x);
            const float fy = static_cast<float>(y);
            // Gentle undulating tropical ground (~0.8 m gentle swells)
            float z = 0.45f * std::sin(fx * 0.045f + phaseX) * std::cos(fy * 0.042f + phaseY) +
                      0.20f * std::sin((fx + fy) * 0.09f);
            float moist = 0.52f + 0.30f * std::sin(fx * 0.03f + fy * 0.025f);

            if (withObstacles) {
                // River meandering along north-west strip
                const float riverY = static_cast<float>(h) * 0.78f + 12.0f * std::sin(fx * 0.025f);
                if (std::abs(fy - riverY) < 7.0f) {
                    grid.waterMask_[i] = 1;
                    z -= 1.5f;
                    moist = 1.0f;
                }
                // Road running east-west near south-third
                const float roadY = static_cast<float>(h) * 0.28f + 4.0f * std::sin(fx * 0.015f);
                if (std::abs(fy - roadY) < 3.5f) {
                    grid.roadMask_[i] = 1;
                }
                // Steep rocky hill in north-east corner
                const float hillD = std::hypot(fx - static_cast<float>(w) * 0.85f, fy - static_cast<float>(h) * 0.20f);
                if (hillD < 28.0f) {
                    const float u = 1.0f - hillD / 28.0f;
                    z += 14.0f * u * u;
                    if (hillD < 18.0f) {
                        grid.cliffMask_[i] = 1;
                    }
                }
            }
            grid.heights_[i] = z;
            grid.moisture_[i] = std::max(0.0f, std::min(1.0f, moist));
        }
    }
    return grid;
}

void ruinCliPrintUsage() {
    std::fprintf(stderr,
                 "Usage: ruin_cli --rules <RuinRules.json> --textures <ruin_textures.json> --props <ruin_props.json>\n"
                 "                --out <out.json> [--seed <u64>] [--kind <archetype|map|diorama>] [--size <int>]\n"
                 "                [--age <0..1>] [--era <pre_lattice|lattice|early_fray|recent_reach>]\n");
}

}  // namespace

int main(int argc, char** argv) {
    std::string rulesPath = "../../../../data/defs/Rules/RuinRules.json";
    std::string texturesPath = "../data/ruin_textures.json";
    std::string propsPath = "../../../../data/defs/Rules/RuinRules.json";
    std::string outPath = "ruin_out.json";
    std::string mode = "map";
    std::string eraStr;
    uint64_t seed = 42ULL;
    int mapSize = 0;
    float forcedAge = -1.0f;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--rules" && i + 1 < argc) {
            rulesPath = argv[++i];
        } else if (arg == "--textures" && i + 1 < argc) {
            texturesPath = argv[++i];
        } else if (arg == "--props" && i + 1 < argc) {
            propsPath = argv[++i];
        } else if (arg == "--out" && i + 1 < argc) {
            outPath = argv[++i];
        } else if (arg == "--seed" && i + 1 < argc) {
            seed = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--kind" && i + 1 < argc) {
            mode = argv[++i];
        } else if (arg == "--size" && i + 1 < argc) {
            mapSize = std::atoi(argv[++i]);
        } else if (arg == "--age" && i + 1 < argc) {
            forcedAge = std::strtof(argv[++i], nullptr);
        } else if (arg == "--era" && i + 1 < argc) {
            eraStr = argv[++i];
        } else if (arg == "-h" || arg == "--help") {
            ruinCliPrintUsage();
            return 0;
        }
    }

    colony::ruins::RuinRules rules{};
    std::string err;
    if (!colony::ruins::loadRules(rulesPath, texturesPath, propsPath, rules, &err)) {
        std::fprintf(stderr, "Error loading rules: %s\n", err.c_str());
        return 1;
    }

    const auto t0 = std::chrono::steady_clock::now();
    colony::ruins::RuinPlan plan{};
    colony::ruins::TerrainGrid grid{};
    bool exportTerrain = false;

    if (mode == "map") {
        const int sz = (mapSize > 0) ? mapSize : 512;
        grid = ruinCliMakeTerrain(sz, sz, seed, true);
        plan = colony::ruins::generateMapRuins(grid, rules, seed);
    } else if (mode == "diorama") {
        const int sz = (mapSize > 0) ? mapSize : 88;
        grid = ruinCliMakeTerrain(sz, sz, seed, false);
        exportTerrain = true;
        plan.seed_ = seed;
        plan.mapWidth_ = sz;
        plan.mapHeight_ = sz;
        plan.windDirDeg_ = grid.windDirDeg_;
        struct Slot {
            colony::ruins::RuinKind kind;
            int ox;
            int oy;
        };
        const Slot slots[6] = {
            {colony::ruins::RuinKind::ColonyHouse, 4, 4},
            {colony::ruins::RuinKind::PreWarBunker, 24, 4},
            {colony::ruins::RuinKind::OvergrownTemple, 48, 4},
            {colony::ruins::RuinKind::CrashSite, 4, 30},
            {colony::ruins::RuinKind::BattlefieldRemnant, 48, 30},
            {colony::ruins::RuinKind::TenementShell, 28, 60},
        };
        for (int s = 0; s < 6; ++s) {
            colony::ruins::SiteRequest req{};
            req.forceKind_ = true;
            req.kind_ = slots[s].kind;
            req.forceOrigin_ = true;
            req.originX_ = slots[s].ox;
            req.originY_ = slots[s].oy;
            req.allowSmallMap_ = true;
            colony::ruins::RuinSite site{};
            if (colony::ruins::generateSite(grid, rules, colony::splitMix64(seed ^ static_cast<uint64_t>(s + 1)), req,
                                            site)) {
                site.id_ = static_cast<int>(plan.sites_.size());
                plan.sites_.push_back(std::move(site));
            }
        }
        for (const auto& s : plan.sites_) {
            plan.totalWalls_ += static_cast<int>(s.walls_.size());
            plan.totalFloors_ += static_cast<int>(s.floors_.size());
            plan.totalRoofs_ += static_cast<int>(s.roofs_.size());
            plan.totalThings_ += static_cast<int>(s.things_.size());
            plan.totalProps_ += static_cast<int>(s.props_.size());
            plan.totalCarves_ += static_cast<int>(s.carves_.size());
            for (const auto& w : s.walls_) plan.totalHoleSeeds_ += static_cast<int>(w.holeSeeds_.size());
            plan.totalLootHooks_ += static_cast<int>(s.lootHooks_.size());
            plan.totalDangerHooks_ += static_cast<int>(s.dangerHooks_.size());
        }
    } else {
        colony::ruins::RuinKind k = colony::ruins::RuinKind::ColonyHouse;
        if (!colony::ruins::parseRuinKind(mode, k)) {
            std::fprintf(stderr, "Unknown --kind: %s\n", mode.c_str());
            return 1;
        }
        const int defaultSz = (k == colony::ruins::RuinKind::CrashSite)
                                  ? 46
                                  : ((k == colony::ruins::RuinKind::BattlefieldRemnant) ? 34 : 28);
        const int sz = (mapSize > 0) ? mapSize : defaultSz;
        grid = ruinCliMakeTerrain(sz, sz, seed, false);
        exportTerrain = true;
        colony::ruins::SiteRequest req{};
        req.forceKind_ = true;
        req.kind_ = k;
        req.allowSmallMap_ = true;
        req.forceOrigin_ = true;
        req.originX_ = 4;
        req.originY_ = 4;
        if (forcedAge >= 0.0f) {
            req.forceAge_ = true;
            req.age01_ = forcedAge;
        }
        if (!eraStr.empty()) {
            colony::ruins::EraKind ek = colony::ruins::EraKind::EarlyFray;
            if (colony::ruins::parseEraKind(eraStr, ek)) {
                req.forceEra_ = true;
                req.era_ = ek;
            }
        }
        colony::ruins::RuinSite site{};
        if (!colony::ruins::generateSite(grid, rules, seed, req, site)) {
            std::fprintf(stderr, "Failed to generate single site of kind %s\n", mode.c_str());
            return 1;
        }
        plan.seed_ = seed;
        plan.mapWidth_ = sz;
        plan.mapHeight_ = sz;
        plan.windDirDeg_ = grid.windDirDeg_;
        plan.totalWalls_ = static_cast<int>(site.walls_.size());
        plan.totalFloors_ = static_cast<int>(site.floors_.size());
        plan.totalRoofs_ = static_cast<int>(site.roofs_.size());
        plan.totalThings_ = static_cast<int>(site.things_.size());
        plan.totalProps_ = static_cast<int>(site.props_.size());
        plan.totalCarves_ = static_cast<int>(site.carves_.size());
        for (const auto& w : site.walls_) plan.totalHoleSeeds_ += static_cast<int>(w.holeSeeds_.size());
        plan.totalLootHooks_ = static_cast<int>(site.lootHooks_.size());
        plan.totalDangerHooks_ = static_cast<int>(site.dangerHooks_.size());
        plan.sites_.push_back(std::move(site));
    }

    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    const std::string json = colony::ruins::toJson(plan, exportTerrain ? &grid : nullptr);
    std::ofstream ofs(outPath, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        std::fprintf(stderr, "Failed to open output file: %s\n", outPath.c_str());
        return 1;
    }
    ofs.write(json.data(), static_cast<std::streamsize>(json.size()));

    std::printf("Generated %s (seed=%llu, %dx%d) in %.2f ms: %d sites | walls=%d floors=%d roofs=%d things=%d props=%d "
                "carves=%d holeSeeds=%d loot=%d danger=%d -> %s\n",
                mode.c_str(), static_cast<unsigned long long>(seed), plan.mapWidth_, plan.mapHeight_, ms,
                static_cast<int>(plan.sites_.size()), plan.totalWalls_, plan.totalFloors_, plan.totalRoofs_,
                plan.totalThings_, plan.totalProps_, plan.totalCarves_, plan.totalHoleSeeds_, plan.totalLootHooks_,
                plan.totalDangerHooks_, outPath.c_str());
    return 0;
}
