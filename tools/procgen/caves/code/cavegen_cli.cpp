#include "CaveGen.h"

#include "ColonySim/Random.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace {

bool caveCliParseU64(const char* s, uint64_t& out) {
    if (s == nullptr || s[0] == '\0' || s[0] == '-') {
        return false;
    }
    char* end = nullptr;
    const unsigned long long v = std::strtoull(s, &end, 10);
    if (end == s || *end != '\0') {
        return false;
    }
    out = static_cast<uint64_t>(v);
    return true;
}

float caveCliHash(uint64_t seed, int x, int y) {
    uint64_t h = colony::splitMix64(seed);
    h = colony::splitMix64(h ^ static_cast<uint64_t>(x * 0x9E3779B185EBCA87ULL));
    h = colony::splitMix64(h ^ static_cast<uint64_t>(y * 0xC2B2AE3D27D4EB4FULL));
    return static_cast<float>(h >> 40) * (1.0f / 16777216.0f);
}

float caveCliNoise(uint64_t seed, float x, float y, float span) {
    const float gx = x / span;
    const float gy = y / span;
    const float x0f = std::floor(gx);
    const float y0f = std::floor(gy);
    const int x0 = static_cast<int>(x0f);
    const int y0 = static_cast<int>(y0f);
    const float fx = gx - x0f;
    const float fy = gy - y0f;
    const float tx = fx * fx * (3.0f - 2.0f * fx);
    const float ty = fy * fy * (3.0f - 2.0f * fy);
    const float a = caveCliHash(seed, x0, y0);
    const float b = caveCliHash(seed, x0 + 1, y0);
    const float c = caveCliHash(seed, x0, y0 + 1);
    const float d = caveCliHash(seed, x0 + 1, y0 + 1);
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
}

colony::caves::CaveMapInput caveCliMakeScenario(const std::string& scenario, uint64_t seed, int size) {
    using namespace colony::caves;
    CaveMapInput in;
    in.width_ = size;
    in.height_ = size;
    in.seed_ = seed;
    in.waterTable_ = 13.2f;
    const size_t n = static_cast<size_t>(size) * static_cast<size_t>(size);
    in.terrain_.assign(n, CellTerrain::Soil);
    in.roof_.assign(n, CellRoof::None);
    in.groundHeight_.assign(n, 15.6f);
    in.rockHeight_.assign(n, 4.0f);
    in.riverMask_.assign(n, 0);
    in.coastalMask_.assign(n, 0);
    in.oreKind_.assign(n, OreKind::None);
    in.rockKind_.assign(n, RockKind::Limestone);

    const float half = static_cast<float>(size) * 0.5f;
    const bool hasRiver = (scenario == "river_waterfall_cave" || scenario == "karst_mountain");
    const bool hasCoast = (scenario == "coastal_cenote");
    if (scenario == "abandoned_mine") {
        in.forceAbandonedMine_ = true;
        in.enableQuarry_ = false;
    } else if (scenario == "working_mine_quarry") {
        in.forceWorkingMine_ = true;
        in.enableQuarry_ = true;
    } else if (scenario == "coastal_cenote") {
        in.enableMines_ = false;
        in.enableQuarry_ = false;
    } else if (scenario == "river_waterfall_cave") {
        in.enableQuarry_ = false;
    }

    // 1. Build tropical mountain massif with cliffs and rolling plain
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x);
            const float fx = static_cast<float>(x);
            const float fy = static_cast<float>(y);
            const float plainN = caveCliNoise(seed ^ 0x1111ULL, fx, fy, 28.0f);
            in.groundHeight_[i] = 15.2f + plainN * 1.1f;

            // Mountain footprint: big northern/central-east massif with natural irregular outline
            const float edgeNoise = (caveCliNoise(seed ^ 0x2222ULL, fx, fy, 18.0f) - 0.5f) * 14.0f;
            bool isRock = false;
            float distIn = 0.0f;

            if (scenario == "abandoned_mine" || scenario == "working_mine_quarry") {
                // Steep cliff running East-West across Y ~ 0.36 * size, massif to the North
                const float cliffY = static_cast<float>(size) * 0.36f + (caveCliNoise(seed ^ 0x3333ULL, fx, 0.0f, 34.0f) - 0.5f) * 6.0f;
                const bool inX = (fx > 6.0f && fx < static_cast<float>(size) - 6.0f);
                if (inX && fy >= cliffY && fy < static_cast<float>(size) - 6.0f) {
                    isRock = true;
                    distIn = std::min({fy - cliffY, static_cast<float>(size) - 6.0f - fy, fx - 6.0f, static_cast<float>(size) - 6.0f - fx});
                }
            } else if (hasCoast) {
                // Southern coast water (Y < 0.24 * size), coastal cliff massif in middle/north
                const float coastY = static_cast<float>(size) * 0.24f + (caveCliNoise(seed ^ 0x4444ULL, fx, 0.0f, 26.0f) - 0.5f) * 4.0f;
                if (fy < coastY) {
                    const float dShore = coastY - fy;
                    in.coastalMask_[i] = 1;
                    if (dShore < 2.5f) {
                        in.terrain_[i] = CellTerrain::Sand;
                        in.groundHeight_[i] = in.waterTable_ + 0.35f;
                    } else if (dShore < 6.0f) {
                        in.terrain_[i] = CellTerrain::ShallowWater;
                        in.groundHeight_[i] = in.waterTable_ - 0.4f;
                    } else {
                        in.terrain_[i] = CellTerrain::Water;
                        in.groundHeight_[i] = in.waterTable_ - 2.2f;
                    }
                } else if (fx > 8.0f && fx < static_cast<float>(size) - 8.0f && fy < static_cast<float>(size) - 10.0f) {
                    const float dN = static_cast<float>(size) - 10.0f - fy;
                    const float dS = fy - coastY;
                    const float dE = static_cast<float>(size) - 8.0f - fx;
                    const float dW = fx - 8.0f;
                    if (dS < 2.0f && fx > half * 0.35f && fx < half * 1.65f) {
                        // Direct coastal cliff meeting shallow water for sea caves
                        isRock = true;
                        distIn = 8.0f + dS;
                    } else if (dS >= 2.0f && dS + edgeNoise * 0.35f > 0.0f && dN + edgeNoise * 0.4f > 2.0f &&
                               dE + edgeNoise * 0.4f > 2.0f && dW + edgeNoise * 0.4f > 2.0f) {
                        isRock = true;
                        distIn = std::min({dS, dN, dE, dW});
                    }
                }
            } else {
                // Big organic mountain massif centered slightly north-east
                const float dx = (fx - half) / (static_cast<float>(size) * 0.38f);
                const float dy = (fy - static_cast<float>(size) * 0.56f) / (static_cast<float>(size) * 0.34f);
                const float r = std::sqrt(dx * dx + dy * dy);
                const float thresh = 1.0f + edgeNoise / (static_cast<float>(size) * 0.45f);
                if (r < thresh) {
                    isRock = true;
                    distIn = (thresh - r) * static_cast<float>(size) * 0.35f;
                }
            }

            if (isRock) {
                in.terrain_[i] = CellTerrain::Rock;
                in.roof_[i] = CellRoof::Thick;
                const float cliffBoost = (scenario == "abandoned_mine" || scenario == "working_mine_quarry" || hasCoast) ? 9.0f : 4.5f;
                const float slopeN = 0.65f + 0.55f * caveCliNoise(seed ^ 0x5555ULL, fx, fy, 20.0f);
                in.rockHeight_[i] = std::min(42.0f, cliffBoost + distIn * slopeN);
                // Rock strata
                const float rkN = caveCliNoise(seed ^ 0x6666ULL, fx, fy, 42.0f);
                if (rkN < 0.45f) in.rockKind_[i] = RockKind::Limestone;
                else if (rkN < 0.72f) in.rockKind_[i] = RockKind::Granite;
                else in.rockKind_[i] = RockKind::Slate;
            }
        }
    }

    // 2. Carve river gorge + waterfall if enabled (caves MUST NEVER break these!)
    if (hasRiver) {
        const float riverBaseX = static_cast<float>(size) * 0.28f;
        for (int y = 0; y < size; ++y) {
            const float center = riverBaseX + (caveCliNoise(seed ^ 0x7777ULL, 0.0f, static_cast<float>(y), 36.0f) - 0.5f) * 12.0f;
            for (int x = 0; x < size; ++x) {
                const float d = std::abs(static_cast<float>(x) - center);
                if (d <= 5.5f) {
                    const size_t i = static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x);
                    in.riverMask_[i] = 1;
                    in.roof_[i] = CellRoof::None;
                    if (d <= 2.2f) {
                        in.terrain_[i] = CellTerrain::Water;
                        in.groundHeight_[i] = in.waterTable_ - 1.6f;
                    } else if (d <= 4.0f) {
                        in.terrain_[i] = CellTerrain::ShallowWater;
                        in.groundHeight_[i] = in.waterTable_ - 0.35f;
                    } else {
                        in.terrain_[i] = CellTerrain::Sand;
                        in.groundHeight_[i] = in.waterTable_ + 0.25f;
                    }
                }
            }
        }
        // Add a protected waterfall right on the south-eastern mountain cliff face
        int wfX = static_cast<int>(static_cast<float>(size) * 0.72f);
        int wfY = static_cast<int>(static_cast<float>(size) * 0.30f);
        for (int y = 10; y < size - 10; ++y) {
            const size_t idxRock = static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(wfX);
            const size_t idxSouth = static_cast<size_t>(y - 1) * static_cast<size_t>(size) + static_cast<size_t>(wfX);
            if (in.terrain_[idxRock] == CellTerrain::Rock && in.terrain_[idxSouth] != CellTerrain::Rock) {
                wfY = y;
                break;
            }
        }
        WaterfallZone wf;
        wf.lipX_ = static_cast<float>(wfX) + 0.5f;
        wf.lipY_ = static_cast<float>(wfY) + 0.5f;
        wf.poolX_ = wf.lipX_;
        wf.poolY_ = wf.lipY_ - 4.2f;
        wf.poolRadiusM_ = 4.0f;
        in.waterfalls_.push_back(wf);
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                const float dp = std::hypot(static_cast<float>(x) + 0.5f - wf.poolX_, static_cast<float>(y) + 0.5f - wf.poolY_);
                if (dp <= wf.poolRadiusM_) {
                    const size_t i = static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x);
                    in.terrain_[i] = (dp <= wf.poolRadiusM_ * 0.55f) ? CellTerrain::Water : CellTerrain::ShallowWater;
                    in.roof_[i] = CellRoof::None;
                    in.groundHeight_[i] = (dp <= wf.poolRadiusM_ * 0.55f) ? (in.waterTable_ - 1.5f) : (in.waterTable_ - 0.3f);
                }
            }
        }
    }

    // 3. Seed realistic ore veins inside rock cells (Steel, Copper, Silver, Gold, Jade)
    colony::Rng oreRng(colony::splitMix64(seed ^ 0x4F524553ULL), 17);
    const OreKind oreTypes[5] = {OreKind::Steel, OreKind::Copper, OreKind::Silver, OreKind::Gold, OreKind::Jade};
    for (int lump = 0; lump < 22; ++lump) {
        const int sx = 8 + static_cast<int>(oreRng.below(static_cast<uint32_t>(size - 16)));
        const int sy = 8 + static_cast<int>(oreRng.below(static_cast<uint32_t>(size - 16)));
        const OreKind ok = oreTypes[lump % 5];
        const int rad = 2 + static_cast<int>(oreRng.below(3));
        for (int dy = -rad; dy <= rad; ++dy) {
            for (int dx = -rad; dx <= rad; ++dx) {
                if (dx * dx + dy * dy <= rad * rad) {
                    const size_t i = static_cast<size_t>(sy + dy) * static_cast<size_t>(size) + static_cast<size_t>(sx + dx);
                    if (in.terrain_[i] == CellTerrain::Rock) {
                        in.oreKind_[i] = ok;
                    }
                }
            }
        }
    }

    return in;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr,
                     "Usage: cavegen_cli <seed> <out.json> [scenario] [size] [rules.json] [props.json]\n"
                     "Scenarios: karst_mountain | abandoned_mine | working_mine_quarry | river_waterfall_cave | coastal_cenote\n");
        return 1;
    }

    uint64_t seed = 42;
    if (!caveCliParseU64(argv[1], seed)) {
        std::fprintf(stderr, "Invalid seed: %s\n", argv[1]);
        return 1;
    }
    const char* outPath = argv[2];
    const std::string scenario = (argc >= 4) ? argv[3] : "karst_mountain";
    const int size = (argc >= 5) ? std::max(64, std::min(512, std::atoi(argv[4]))) : 128;
    const std::string rulesPath = (argc >= 6) ? argv[5] : "../data/CaveRules.json";
    const std::string propsPath = (argc >= 7) ? argv[6] : "../data/cave_props.json";

    colony::caves::CaveRules rules;
    std::string err;
    if (!colony::caves::loadCaveRules(rulesPath, propsPath, rules, &err)) {
        std::fprintf(stderr, "Failed to load rules: %s\n", err.c_str());
        return 1;
    }

    const colony::caves::CaveMapInput input = caveCliMakeScenario(scenario, seed, size);
    const auto t0 = std::chrono::steady_clock::now();
    const colony::caves::CaveOutput output = colony::caves::generate(input, rules);
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    const std::string json = colony::caves::toJson(output, rules, &input);
    std::ofstream ofs(outPath, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        std::fprintf(stderr, "Cannot open output file: %s\n", outPath);
        return 1;
    }
    ofs.write(json.data(), static_cast<std::streamsize>(json.size()));
    if (!ofs.good()) {
        std::fprintf(stderr, "Failed to write output file: %s\n", outPath);
        return 1;
    }

    int carvedCells = 0;
    for (const colony::caves::CaveZone z : output.cellZone_) {
        if (z != colony::caves::CaveZone::None) {
            ++carvedCells;
        }
    }

    std::printf("Generated %s (seed=%llu, %dx%d) in %.2f ms: carved=%d cells, features=%zu, entrances=%zu, "
                "pieces=%zu, lights=%zu, fog=%zu, hives=%zu -> %s\n",
                scenario.c_str(),
                static_cast<unsigned long long>(seed),
                size, size, ms, carvedCells,
                output.features_.size(),
                output.entrances_.size(),
                output.pieces_.size(),
                output.lights_.size(),
                output.fogVolumes_.size(),
                output.hiveSpots_.size(),
                outPath);
    return 0;
}
