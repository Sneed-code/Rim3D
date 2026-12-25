// Tests of the generator alone; how the game uses it is in ProcgenMapTests.cpp.
#include "ProcgenTestUtil.h"

#include <doctest.h>

#include <nlohmann/json.hpp>

#include "ColonySim/CaveGen.h"
#include "ColonySim/Random.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <queue>
#include <set>
#include <string>
#include <vector>

namespace {

using namespace colony::caves;

const char* kCaveTestRulesPath = COLONY_DATA_DIR "/defs/Rules/CaveRules.json";
const char* kCaveTestPropsPath = COLONY_DATA_DIR "/defs/Rules/CaveRules.json";
const char* kCaveTestTexturesPath = COLONY_DATA_DIR "/../tools/procgen/caves/data/cave_textures.json";

float caveTestHash(uint64_t seed, int x, int y) {
    uint64_t h = colony::splitMix64(seed);
    h = colony::splitMix64(h ^ static_cast<uint64_t>(x * 0x9E3779B185EBCA87ULL));
    h = colony::splitMix64(h ^ static_cast<uint64_t>(y * 0xC2B2AE3D27D4EB4FULL));
    return static_cast<float>(h >> 40) * (1.0f / 16777216.0f);
}

float caveTestNoise(uint64_t seed, float x, float y, float span) {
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
    const float a = caveTestHash(seed, x0, y0);
    const float b = caveTestHash(seed, x0 + 1, y0);
    const float c = caveTestHash(seed, x0, y0 + 1);
    const float d = caveTestHash(seed, x0 + 1, y0 + 1);
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
}

CaveMapInput caveTestBuildMap(uint64_t seed, int size, bool withRiver, bool withCoast, bool withCliffMine) {
    CaveMapInput in;
    in.width_ = size;
    in.height_ = size;
    in.seed_ = seed;
    in.waterTable_ = 13.2f;
    const size_t n = static_cast<size_t>(size) * static_cast<size_t>(size);
    in.terrain_.assign(n, CellTerrain::Soil);
    in.roof_.assign(n, CellRoof::None);
    in.groundHeight_.assign(n, 15.5f);
    in.rockHeight_.assign(n, 4.0f);
    in.riverMask_.assign(n, 0);
    in.coastalMask_.assign(n, 0);
    in.oreKind_.assign(n, OreKind::None);
    in.rockKind_.assign(n, RockKind::Limestone);

    const float half = static_cast<float>(size) * 0.5f;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x);
            const float fx = static_cast<float>(x);
            const float fy = static_cast<float>(y);
            in.groundHeight_[i] = 15.3f + caveTestNoise(seed ^ 0x1010ULL, fx, fy, 30.0f) * 0.8f;

            bool isRock = false;
            float distIn = 0.0f;
            if (withCliffMine) {
                const float cliffY = static_cast<float>(size) * 0.34f;
                if (fx > 6.0f && fx < static_cast<float>(size) - 6.0f && fy >= cliffY && fy < static_cast<float>(size) - 6.0f) {
                    isRock = true;
                    distIn = std::min({fy - cliffY, static_cast<float>(size) - 6.0f - fy, fx - 6.0f, static_cast<float>(size) - 6.0f - fx});
                }
            } else if (withCoast) {
                const float coastY = static_cast<float>(size) * 0.24f;
                if (fy < coastY) {
                    in.coastalMask_[i] = 1;
                    const float ds = coastY - fy;
                    in.terrain_[i] = (ds < 2.5f) ? CellTerrain::Sand : ((ds < 6.0f) ? CellTerrain::ShallowWater : CellTerrain::Water);
                    in.groundHeight_[i] = (ds < 2.5f) ? (in.waterTable_ + 0.3f) : ((ds < 6.0f) ? (in.waterTable_ - 0.35f) : (in.waterTable_ - 2.0f));
                } else if (fx > 8.0f && fx < static_cast<float>(size) - 8.0f && fy < static_cast<float>(size) - 10.0f) {
                    isRock = true;
                    distIn = std::min({fy - coastY + 6.0f, static_cast<float>(size) - 10.0f - fy, fx - 8.0f, static_cast<float>(size) - 8.0f - fx});
                }
            } else {
                const float dx = (fx - half) / (static_cast<float>(size) * 0.38f);
                const float dy = (fy - static_cast<float>(size) * 0.56f) / (static_cast<float>(size) * 0.34f);
                const float r = std::sqrt(dx * dx + dy * dy);
                if (r < 1.0f) {
                    isRock = true;
                    distIn = (1.0f - r) * static_cast<float>(size) * 0.35f;
                }
            }
            if (isRock) {
                in.terrain_[i] = CellTerrain::Rock;
                in.roof_[i] = CellRoof::Thick;
                in.rockHeight_[i] = std::min(38.0f, (withCliffMine || withCoast ? 9.0f : 5.0f) + distIn * 0.85f);
                const float rk = caveTestNoise(seed ^ 0x55AAULL, fx, fy, 40.0f);
                in.rockKind_[i] = (rk < 0.5f) ? RockKind::Limestone : RockKind::Granite;
            }
        }
    }

    if (withRiver) {
        const float riverX = static_cast<float>(size) * 0.28f;
        for (int y = 0; y < size; ++y) {
            const float center = riverX + (caveTestNoise(seed ^ 0x7777ULL, 0.0f, static_cast<float>(y), 32.0f) - 0.5f) * 8.0f;
            for (int x = 0; x < size; ++x) {
                const float d = std::abs(static_cast<float>(x) - center);
                if (d <= 5.0f) {
                    const size_t i = static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x);
                    in.riverMask_[i] = 1;
                    in.roof_[i] = CellRoof::None;
                    in.terrain_[i] = (d <= 2.0f) ? CellTerrain::Water : ((d <= 3.6f) ? CellTerrain::ShallowWater : CellTerrain::Sand);
                    in.groundHeight_[i] = (d <= 2.0f) ? (in.waterTable_ - 1.5f) : ((d <= 3.6f) ? (in.waterTable_ - 0.35f) : (in.waterTable_ + 0.2f));
                }
            }
        }
        WaterfallZone wf;
        wf.lipX_ = static_cast<float>(size) * 0.74f;
        wf.lipY_ = static_cast<float>(size) * 0.30f;
        wf.poolX_ = wf.lipX_;
        wf.poolY_ = wf.lipY_ - 5.0f;
        wf.poolRadiusM_ = 4.5f;
        in.waterfalls_.push_back(wf);
    }

    colony::Rng oreRng(colony::splitMix64(seed ^ 0x4F5245ULL), 19);
    const OreKind ores[4] = {OreKind::Steel, OreKind::Copper, OreKind::Silver, OreKind::Gold};
    for (int lump = 0; lump < 24; ++lump) {
        const int sx = 8 + static_cast<int>(oreRng.below(static_cast<uint32_t>(size - 16)));
        const int sy = 8 + static_cast<int>(oreRng.below(static_cast<uint32_t>(size - 16)));
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                if (dx * dx + dy * dy <= 5) {
                    const size_t i = static_cast<size_t>(sy + dy) * static_cast<size_t>(size) + static_cast<size_t>(sx + dx);
                    if (in.terrain_[i] == CellTerrain::Rock) {
                        in.oreKind_[i] = ores[lump % 4];
                    }
                }
            }
        }
    }
    return in;
}

bool caveTestWalkable(CellTerrain t) {
    return t != CellTerrain::Rock && t != CellTerrain::Water && t != CellTerrain::Air;
}

struct CaveTestBox {
    float minX, maxX, minY, maxY, minZ, maxZ;
};

CaveTestBox caveTestPieceBox(const CavePiece& p) {
    const float rad = p.yawDeg_ * 3.14159265358979323846f / 180.0f;
    const float c = std::abs(std::cos(rad));
    const float s = std::abs(std::sin(rad));
    const float hx = 0.5f * (p.sx_ * c + p.sy_ * s);
    const float hy = 0.5f * (p.sx_ * s + p.sy_ * c);
    return CaveTestBox{p.x_ - hx, p.x_ + hx, p.y_ - hy, p.y_ + hy, p.z_, p.z_ + p.sz_};
}

bool caveTestBoxesOverlap(const CaveTestBox& a, const CaveTestBox& b) {
    return !(a.maxX <= b.minX + 0.01f || b.maxX <= a.minX + 0.01f ||
             a.maxY <= b.minY + 0.01f || b.maxY <= a.minY + 0.01f ||
             a.maxZ <= b.minZ + 0.01f || b.maxZ <= a.minZ + 0.01f);
}

void caveTestAssertInvariants(const CaveMapInput& in, const CaveOutput& out, const CaveRules& rules) {
    const int w = out.width_;
    const int h = out.height_;
    const size_t n = static_cast<size_t>(w) * static_cast<size_t>(h);
    CHECK(out.terrain_.size() == n);
    CHECK(out.roof_.size() == n);
    CHECK(out.groundHeight_.size() == n);

    // 1. River & waterfall non-interference
    for (size_t i = 0; i < n; ++i) {
        if (!in.riverMask_.empty() && in.riverMask_[i] != 0) {
            CHECK(out.terrain_[i] == in.terrain_[i]);
            CHECK(out.roof_[i] == in.roof_[i]);
            CHECK(out.groundHeight_[i] == doctest::Approx(in.groundHeight_[i]).epsilon(1e-4));
        }
    }
    for (const WaterfallZone& wf : in.waterfalls_) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const float dl = std::hypot(static_cast<float>(x) + 0.5f - wf.lipX_, static_cast<float>(y) + 0.5f - wf.lipY_);
                const float dp = std::hypot(static_cast<float>(x) + 0.5f - wf.poolX_, static_cast<float>(y) + 0.5f - wf.poolY_);
                if (dl <= wf.poolRadiusM_ || dp <= wf.poolRadiusM_) {
                    const size_t i = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                    CHECK(out.cellZone_[i] == CaveZone::None);
                }
            }
        }
    }

    // 2. Roof support invariant: every Roof::Thick carved cell has rock or support column/timber within 6.9 m
    std::vector<uint8_t> support(n, 0);
    for (size_t i = 0; i < n; ++i) {
        if (out.terrain_[i] == CellTerrain::Rock) {
            support[i] = 1;
        }
    }
    const int colIdx = rules.findPropIndex("Cave_Flowstone_Column");
    const int timberIdx = rules.findPropIndex("Mine_TimberSet_Intact");
    for (const CavePiece& p : out.pieces_) {
        if (static_cast<int>(p.kind_) == colIdx || static_cast<int>(p.kind_) == timberIdx) {
            const int gx = static_cast<int>(std::floor(p.x_));
            const int gy = static_cast<int>(std::floor(p.y_));
            if (gx >= 0 && gy >= 0 && gx < w && gy < h) {
                support[static_cast<size_t>(gy) * static_cast<size_t>(w) + static_cast<size_t>(gx)] = 1;
            }
        }
    }
    const int supR = static_cast<int>(std::ceil(rules.roofSupportRadiusM_));
    int unsupportedThickCells = 0;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (out.roof_[i] != CellRoof::Thick || out.terrain_[i] == CellTerrain::Rock) {
                continue;
            }
            bool supported = false;
            for (int ny = std::max(0, y - supR); ny <= std::min(h - 1, y + supR) && !supported; ++ny) {
                for (int nx = std::max(0, x - supR); nx <= std::min(w - 1, x + supR); ++nx) {
                    if (support[static_cast<size_t>(ny) * static_cast<size_t>(w) + static_cast<size_t>(nx)] != 0) {
                        if (std::hypot(static_cast<float>(nx - x), static_cast<float>(ny - y)) <= rules.roofSupportRadiusM_) {
                            supported = true;
                            break;
                        }
                    }
                }
            }
            if (!supported) {
                ++unsupportedThickCells;
            }
        }
    }
    CHECK(unsupportedThickCells == 0);

    // 3. BFS reachability from open exterior walkable cells to every cave/mine/quarry entrance portal
    std::vector<uint8_t> reachable(n, 0);
    std::queue<int> q;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (out.cellZone_[i] == CaveZone::None && caveTestWalkable(out.terrain_[i])) {
                reachable[i] = 1;
                q.push(static_cast<int>(i));
            }
        }
    }
    constexpr int dx4[4] = {1, -1, 0, 0};
    constexpr int dy4[4] = {0, 0, 1, -1};
    while (!q.empty()) {
        const int cur = q.front();
        q.pop();
        const int cx = cur % w;
        const int cy = cur / w;
        for (int d = 0; d < 4; ++d) {
            const int nx = cx + dx4[d];
            const int ny = cy + dy4[d];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
            const size_t ni = static_cast<size_t>(ny) * static_cast<size_t>(w) + static_cast<size_t>(nx);
            if (reachable[ni] == 0 && caveTestWalkable(out.terrain_[ni])) {
                reachable[ni] = 1;
                q.push(static_cast<int>(ni));
            }
        }
    }
    for (const CaveEntrance& ent : out.entrances_) {
        const size_t pi = static_cast<size_t>(ent.portalY_) * static_cast<size_t>(w) + static_cast<size_t>(ent.portalX_);
        CHECK(reachable[pi] == 1);
    }

    // 4. Every piece has valid kind index, no floating/sunk pieces, ceiling pieces strictly under Roof::Thick,
    //    and zero overlaps among solid blocking props
    std::vector<CaveTestBox> solidBoxes;
    for (const CavePiece& p : out.pieces_) {
        CHECK(p.kind_ < rules.props_.size());
        CHECK(p.x_ >= 0.0f);
        CHECK(p.x_ <= static_cast<float>(w));
        CHECK(p.y_ >= 0.0f);
        CHECK(p.y_ <= static_cast<float>(h));
        const int gx = std::clamp(static_cast<int>(std::floor(p.x_)), 0, w - 1);
        const int gy = std::clamp(static_cast<int>(std::floor(p.y_)), 0, h - 1);
        const size_t gi = static_cast<size_t>(gy) * static_cast<size_t>(w) + static_cast<size_t>(gx);
        const float gz = out.groundHeight_[gi];

        if (p.anchor_ == PropAnchor::Floor || p.anchor_ == PropAnchor::Rail) {
            CHECK(p.z_ >= gz - 0.30f);
            CHECK(p.z_ <= gz + 0.30f);
        } else if (p.anchor_ == PropAnchor::Ceiling) {
            CHECK(out.roof_[gi] == CellRoof::Thick);
            const float topZ = p.z_ + p.sz_;
            CHECK(topZ == doctest::Approx(gz + rules.ceilingHeightM_).epsilon(0.05));
            CHECK(p.z_ >= gz + rules.stalactiteClearanceFloorM_ - 0.05f);
        } else if (p.anchor_ == PropAnchor::Wall) {
            CHECK(p.z_ >= gz - 0.20f);
            CHECK(p.z_ <= gz + rules.ceilingHeightM_);
            // No interior wall prop/decal may poke above the 4 m tunnel ceiling
            if (out.roof_[gi] == CellRoof::Thick) {
                CHECK(p.z_ + p.sz_ <= gz + rules.ceilingHeightM_ + 0.25f);
            }
        } else if (p.anchor_ == PropAnchor::RockTop) {
            const float expectedTop = in.groundHeight_[gi] + in.rockHeight_[gi];
            CHECK(p.z_ == doctest::Approx(expectedTop).epsilon(0.20));
        }

        if (p.blocksWalk_) {
            const CaveTestBox box = caveTestPieceBox(p);
            for (const CaveTestBox& other : solidBoxes) {
                CHECK(!caveTestBoxesOverlap(box, other));
            }
            solidBoxes.push_back(box);
        }
    }
}

}  // namespace

TEST_CASE("Caves: JSON integrity: every rule, prop, and texture ID exists") {
    CaveRules rules;
    std::string err;
    PROCGEN_REQUIRE_MESSAGE(loadCaveRules(kCaveTestRulesPath, kCaveTestPropsPath, rules, &err), err);

    CHECK(rules.minRockClusterCells_ == 300);
    CHECK(rules.tunnelsPerRockCells_ == doctest::Approx(3000.0f));
    CHECK(rules.branchChancePerStep_ == doctest::Approx(0.10f));
    CHECK(rules.roofSupportRadiusM_ == doctest::Approx(6.9f));
    CHECK(rules.aditTimberSpacingM_ == doctest::Approx(1.5f));
    CHECK(rules.props_.size() >= 85);
    CHECK(rules.findPropIndex("Cliff_Face_4m_A") >= 0);
    CHECK(rules.findPropIndex("Cliff_Corner_Outer") >= 0);
    CHECK(rules.findPropIndex("Cliff_Corner_Inner") >= 0);
    CHECK(rules.findPropIndex("Mine_Rail_Switch") >= 0);
    CHECK(rules.findPropIndex("Mine_Collapse_RubbleCone") >= 0);
    CHECK(rules.findPropIndex("Mine_VentShaft_Collar") >= 0);

    // Every hivePropKind exists in cave_props.json
    PROCGEN_REQUIRE(!rules.hivePropKinds_.empty());
    for (const std::string& hk : rules.hivePropKinds_) {
        CHECK_MESSAGE(rules.findPropIndex(hk) >= 0, "Missing hive prop: " << hk);
    }

    // Load cave_textures.json and verify every layer referenced by CaveRules.json exists there
    std::ifstream tf(kCaveTestTexturesPath);
    PROCGEN_REQUIRE(tf.is_open());
    const nlohmann::json texJson = nlohmann::json::parse(tf, nullptr, false);
    PROCGEN_REQUIRE(!texJson.is_discarded());
    PROCGEN_REQUIRE(texJson.contains("layers"));
    const auto& layers = texJson["layers"];
    for (size_t si = 0; si < kCaveSurfaceCount; ++si) {
        const auto& grp = rules.surfaces_[si];
        CHECK(grp.layers_.size() >= 6);
        for (const std::string& lyr : grp.layers_) {
            CHECK_MESSAGE(layers.contains(lyr), "Missing texture layer in cave_textures.json: " << lyr);
        }
    }
}

TEST_CASE("Caves: Determinism: same seed produces byte-identical JSON and state") {
    CaveRules rules;
    PROCGEN_REQUIRE(loadCaveRules(kCaveTestRulesPath, kCaveTestPropsPath, rules));

    const CaveMapInput in = caveTestBuildMap(42, 128, true, false, false);
    const CaveOutput outA = generate(in, rules);
    const CaveOutput outB = generate(in, rules);

    CHECK(outA.terrain_ == outB.terrain_);
    CHECK(outA.roof_ == outB.roof_);
    CHECK(outA.pieces_ == outB.pieces_);
    CHECK(outA.lights_ == outB.lights_);
    CHECK(outA.fogVolumes_ == outB.fogVolumes_);
    CHECK(outA.hiveSpots_ == outB.hiveSpots_);
    CHECK(outA.entrances_ == outB.entrances_);

    const std::string jsonA = toJson(outA, rules, &in);
    const std::string jsonB = toJson(outB, rules, &in);
    CHECK(jsonA == jsonB);

    const CaveMapInput inDiff = caveTestBuildMap(99, 128, true, false, false);
    const CaveOutput outDiff = generate(inDiff, rules);
    CHECK(outDiff.pieces_ != outA.pieces_);
}

TEST_CASE("Caves: Karst mountain, rivers, waterfalls, roof support, clearances & grounding") {
    CaveRules rules;
    PROCGEN_REQUIRE(loadCaveRules(kCaveTestRulesPath, kCaveTestPropsPath, rules));

    const CaveMapInput in = caveTestBuildMap(42, 128, true, false, false);
    const CaveOutput out = generate(in, rules);
    caveTestAssertInvariants(in, out, rules);

    bool hasNatural = false;
    bool hasCenote = false;
    bool hasRiverCave = false;
    for (const CaveFeatureSummary& f : out.features_) {
        if (f.kind_ == FeatureKind::NaturalCave) hasNatural = true;
        if (f.kind_ == FeatureKind::Cenote) hasCenote = true;
        if (f.kind_ == FeatureKind::RiverCave) hasRiverCave = true;
    }
    CHECK(hasNatural);
    CHECK(hasCenote);
    CHECK(hasRiverCave);
    CHECK(!out.entrances_.empty());
    CHECK(!out.pieces_.empty());
    CHECK(!out.fogVolumes_.empty());

    // Pass 2: verify rock-kit tunnel wall lining & corner breaking pieces exist
    int wallFaceCount = 0;
    int cornerCount = 0;
    for (const CavePiece& p : out.pieces_) {
        const std::string& grp = rules.props_[p.kind_].group_;
        if (grp == "tunnel_wall") ++wallFaceCount;
        if (grp == "tunnel_corner") ++cornerCount;
    }
    CHECK(wallFaceCount >= 20);
    CHECK(cornerCount >= 6);
}

TEST_CASE("Caves: Mines (abandoned & working), timber sets at 1.5 m, rails, carts, headframes & quarries") {
    CaveRules rules;
    PROCGEN_REQUIRE(loadCaveRules(kCaveTestRulesPath, kCaveTestPropsPath, rules));

    // Working mine + quarry
    CaveMapInput inWork = caveTestBuildMap(213, 128, false, false, true);
    inWork.forceWorkingMine_ = true;
    inWork.enableQuarry_ = true;
    const CaveOutput outWork = generate(inWork, rules);
    caveTestAssertInvariants(inWork, outWork, rules);

    bool hasMine = false;
    bool hasQuarry = false;
    for (const CaveFeatureSummary& f : outWork.features_) {
        if (f.kind_ == FeatureKind::MineWorking) hasMine = true;
        if (f.kind_ == FeatureKind::Quarry) hasQuarry = true;
    }
    CHECK(hasMine);
    CHECK(hasQuarry);

    int timberCount = 0;
    int railCount = 0;
    int lampCount = 0;
    for (const CavePiece& p : outWork.pieces_) {
        const std::string& grp = rules.props_[p.kind_].group_;
        if (grp == "mine_timber") ++timberCount;
        if (grp == "mine_rail") ++railCount;
        if (grp == "mine_lamp") ++lampCount;
    }
    CHECK(timberCount >= 10);
    CHECK(railCount >= 12);
    CHECK(lampCount >= 2);
    CHECK(!outWork.lights_.empty());

    // Abandoned mine: verify collapse rubble cone, volume-sized spoil heap, rail spurs & ventilation shaft
    bool sawCollapseCone = false;
    bool sawVentShaft = false;
    bool sawRailSpur = false;
    bool sawSpoilVol = false;
    for (uint64_t mSeed : {uint64_t{107}, uint64_t{108}, uint64_t{109}, uint64_t{110}}) {
        CaveMapInput inAband = caveTestBuildMap(mSeed, 128, false, false, true);
        inAband.forceAbandonedMine_ = true;
        inAband.enableQuarry_ = false;
        const CaveOutput outAband = generate(inAband, rules);
        caveTestAssertInvariants(inAband, outAband, rules);
        for (const CaveFeatureSummary& f : outAband.features_) {
            if (f.kind_ == FeatureKind::MineAbandoned) {
                if (f.spoilVolumeM3_ > 0.0f && f.excavatedVolumeM3_ > 0.0f && f.spoilRadiusM_ >= rules.aditSpoilRadiusMinM_) {
                    sawSpoilVol = true;
                }
                if (f.hasVentShaft_) sawVentShaft = true;
                if (f.hasRailSpur_) sawRailSpur = true;
            }
        }
        for (const CavePiece& p : outAband.pieces_) {
            if (rules.props_[p.kind_].kind_ == "Mine_Collapse_RubbleCone") sawCollapseCone = true;
        }
    }
    CHECK(sawSpoilVol);
    CHECK(sawCollapseCone);
    CHECK(sawRailSpur);
    CHECK(sawVentShaft);
}

TEST_CASE("Caves: simrun --dress-json loader reads real terrain export format cleanly") {
    CaveRules rules;
    PROCGEN_REQUIRE(loadCaveRules(kCaveTestRulesPath, kCaveTestPropsPath, rules));

    // Synthesize a minimal simrun --dress-json export (80x80 with steep eroded mountain range + waterfall)
    const int w = 80;
    const int h = 80;
    nlohmann::json dj;
    dj["x"] = 600;
    dj["y"] = 700;
    dj["w"] = w;
    dj["h"] = h;
    dj["table"] = 13.2;
    dj["names"] = nlohmann::json::array();
    nlohmann::json cells = nlohmann::json::array();
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const bool isRock = (x >= 10 && x <= 70 && y >= 26 && y <= 70);
            const float gz = 15.4f;
            const float rh = isRock ? (10.0f + std::min({x - 10, 70 - x, y - 26, 70 - y}) * 0.9f) : 0.0f;
            const int terr = isRock ? 3 : 2;
            cells.push_back({gz, gz + rh, terr, 0, 0, 0, 0, 128, 0});
        }
    }
    dj["cells"] = std::move(cells);
    dj["pieces"] = nlohmann::json::array();
    dj["falls"] = nlohmann::json::array({{655.0, 726.0, 0.0, -1.0, 30.0, 13.2, 3.0}});

    const std::string tmpPath = "_cave_test_dress_export.json";
    {
        std::ofstream ofs(tmpPath);
        PROCGEN_REQUIRE(ofs.is_open());
        ofs << dj.dump();
    }

    CaveMapInput in;
    std::string err;
    PROCGEN_REQUIRE_MESSAGE(loadDressJson(tmpPath, 314, in, &err), err);
    CHECK(in.width_ == w);
    CHECK(in.height_ == h);
    CHECK(in.waterfalls_.size() == 1);
    const CaveOutput out = generate(in, rules);
    caveTestAssertInvariants(in, out, rules);
    CHECK(!out.features_.empty());
    std::remove(tmpPath.c_str());
}

TEST_CASE("Caves: Coastal sea caves & cenotes") {
    CaveRules rules;
    PROCGEN_REQUIRE(loadCaveRules(kCaveTestRulesPath, kCaveTestPropsPath, rules));

    CaveMapInput in = caveTestBuildMap(425, 128, false, true, false);
    in.enableMines_ = false;
    in.enableQuarry_ = false;
    const CaveOutput out = generate(in, rules);
    caveTestAssertInvariants(in, out, rules);

    bool hasSeaCave = false;
    bool hasCenote = false;
    for (const CaveFeatureSummary& f : out.features_) {
        if (f.kind_ == FeatureKind::SeaCave) hasSeaCave = true;
        if (f.kind_ == FeatureKind::Cenote) hasCenote = true;
    }
    CHECK(hasSeaCave);
    CHECK(hasCenote);
}

TEST_CASE("Caves: Texture variety: no single scan exceeds 25% over a large cave area") {
    CaveRules rules;
    PROCGEN_REQUIRE(loadCaveRules(kCaveTestRulesPath, kCaveTestPropsPath, rules));

    // Aggregate over 3 large seeds to measure steady-state surface variant distribution
    std::array<std::array<int, CaveSurfaceBlend::kMaxVariants>, kCaveSurfaceCount> counts{};
    std::array<int, kCaveSurfaceCount> totals{};

    for (uint64_t seed : {uint64_t{42}, uint64_t{107}, uint64_t{213}}) {
        const CaveMapInput in = caveTestBuildMap(seed, 192, true, false, false);
        const CaveOutput out = generate(in, rules);
        for (size_t i = 0; i < out.cellZone_.size(); ++i) {
            if (out.cellZone_[i] == CaveZone::None) continue;
            const size_t si = static_cast<size_t>(out.surfaceGroup_[i]);
            if (out.surfaceBlend_[i].count_ == 0) continue;
            const uint8_t dom = out.surfaceBlend_[i].dominant();
            ++counts[si][dom];
            ++totals[si];
        }
    }

    int checkedGroups = 0;
    for (size_t si = 0; si < kCaveSurfaceCount; ++si) {
        if (totals[si] < 120) continue;  // only check statistically large areas
        ++checkedGroups;
        for (size_t v = 0; v < rules.surfaces_[si].layers_.size(); ++v) {
            const double share = static_cast<double>(counts[si][v]) / static_cast<double>(totals[si]);
            CHECK_MESSAGE(share <= 0.25, "Surface " << std::string(caveSurfaceName(static_cast<CaveSurface>(si)))
                          << " variant " << v << " share = " << share);
        }
    }
    CHECK(checkedGroups >= 2);
}

TEST_CASE("Caves: Player mining reuse: dressMinedCell exposes ore glints and updates chunks deterministically") {
    CaveRules rules;
    PROCGEN_REQUIRE(loadCaveRules(kCaveTestRulesPath, kCaveTestPropsPath, rules));

    CaveMapInput in = caveTestBuildMap(42, 96, false, false, true);
    // Find a rock cell adjacent to an ore cell
    int targetX = -1;
    int targetY = -1;
    for (int y = 10; y < 80 && targetX < 0; ++y) {
        for (int x = 10; x < 80; ++x) {
            const size_t i = static_cast<size_t>(y) * 96u + static_cast<size_t>(x);
            if (in.terrain_[i] == CellTerrain::Rock && in.oreKind_[i + 1] != OreKind::None) {
                targetX = x;
                targetY = y;
                break;
            }
        }
    }
    PROCGEN_REQUIRE(targetX >= 0);

    CaveOutput liveA = generate(in, rules);
    CaveOutput liveB = liveA;
    const uint32_t verBefore = liveA.chunkVersion(targetX / kCaveChunkM, targetY / kCaveChunkM);

    // Ensure ore glint always triggers on at least one deterministic seed
    std::vector<CavePiece> addedA;
    std::vector<CavePiece> addedB;
    for (uint64_t s = 1; s <= 10; ++s) {
        addedA = dressMinedCell(in, liveA, rules, targetX, targetY, s);
        addedB = dressMinedCell(in, liveB, rules, targetX, targetY, s);
        CHECK(addedA == addedB);
        if (!addedA.empty()) break;
    }
    CHECK(!addedA.empty());
    CHECK(liveA.terrain_[static_cast<size_t>(targetY) * 96u + static_cast<size_t>(targetX)] == CellTerrain::RoughStone);
    CHECK(liveA.chunkVersion(targetX / kCaveChunkM, targetY / kCaveChunkM) > verBefore);
}

TEST_CASE("Caves: rough rock covers the ceilings and floors, and leaves room under it") {
    CaveRules rules;
    PROCGEN_REQUIRE(loadCaveRules(kCaveTestRulesPath, kCaveTestPropsPath, rules));
    const CaveMapInput in = caveTestBuildMap(777, 256, true, false, false);
    const CaveOutput out = generate(in, rules);

    std::vector<CavePiece> ceilings;
    std::map<std::string, int> count;
    for (const CavePiece& p : out.pieces_) {
        const PropDef& kind = rules.props_[p.kind_];
        ++count[kind.kind_];
        if (kind.group_ == "cave_ceiling") {
            ceilings.push_back(p);
            const size_t i = static_cast<size_t>(p.y_) * static_cast<size_t>(out.width_) + static_cast<size_t>(p.x_);
            CHECK(p.z_ >= out.groundHeight_[i] + 3.0f);  // nothing at head height
        } else if (kind.group_ == "cave_floor") {
            CHECK(p.sz_ < 0.27f);  // stepped over, not into
            // On the ground, not under it: the pieces rise only a few centimetres over their own zero.
            const size_t i = static_cast<size_t>(p.y_) * static_cast<size_t>(out.width_) + static_cast<size_t>(p.x_);
            CHECK(p.z_ > out.groundHeight_[i] - 0.03f);
        }
        if (kind.group_ == "breakdown" && p.blocksWalk_) {
            CHECK(kind.kind_ == "Cave_Breakdown_A");
        }
    }
    CHECK(count["Cave_Wall_A"] > 0);
    CHECK(count["Cave_Floor_A"] + count["Cave_Floor_B"] > 0);
    CHECK(count["Cave_Breakdown_B"] > 0);
    CHECK(count["Cave_Straws"] > 0);
    CHECK(count["Cave_Foot_A"] > 20);
    CHECK(count["Cave_Foot_B"] > 20);
    CHECK(count["Cave_Pebbles_A"] + count["Cave_Pebbles_B"] > 20);
    int covered = 0;
    int under = 0;
    for (int y = 0; y < out.height_; ++y) {
        for (int x = 0; x < out.width_; ++x) {
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(out.width_) + static_cast<size_t>(x);
            const CaveZone z = out.cellZone_[i];
            if (out.terrain_[i] == CellTerrain::Rock || out.roof_[i] != CellRoof::Thick || (z != CaveZone::NaturalTunnel && z != CaveZone::Chamber)) {
                continue;
            }
            ++covered;
            for (const CavePiece& p : ceilings) {
                if (std::hypot(p.x_ - static_cast<float>(x) - 0.5f, p.y_ - static_cast<float>(y) - 0.5f) < 0.5f * p.sx_) {
                    ++under;
                    break;
                }
            }
        }
    }
    CHECK(covered > 0);
    CHECK(static_cast<float>(under) > 0.93f * static_cast<float>(covered));
}

TEST_CASE("Caves: Performance and instance budget benchmark (256x256 tropical mountain)") {
    CaveRules rules;
    PROCGEN_REQUIRE(loadCaveRules(kCaveTestRulesPath, kCaveTestPropsPath, rules));

    const CaveMapInput in = caveTestBuildMap(777, 256, true, false, false);
    const auto t0 = std::chrono::steady_clock::now();
    const CaveOutput out = generate(in, rules);
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    caveTestAssertInvariants(in, out, rules);

    std::map<std::string, int> byGroup;
    for (const CavePiece& p : out.pieces_) {
        ++byGroup[rules.props_[p.kind_].group_];
    }
    int carved = 0;
    for (const CaveZone z : out.cellZone_) {
        if (z != CaveZone::None) ++carved;
    }

    std::printf("\n[BUDGET 256x256 seed=777] time=%.2f ms | carved=%d cells | features=%zu | pieces=%zu | lights=%zu | fog=%zu | hives=%zu\n",
                ms, carved, out.features_.size(), out.pieces_.size(), out.lights_.size(), out.fogVolumes_.size(), out.hiveSpots_.size());
    for (const auto& kv : byGroup) {
        std::printf("  group %-16s : %d\n", kv.first.c_str(), kv.second);
    }
    CHECK(ms < 5000.0);
    CHECK(out.pieces_.size() < 25000);
}
