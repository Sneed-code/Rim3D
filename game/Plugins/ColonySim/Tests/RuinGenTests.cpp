// Tests of the generator alone; how the game uses it is in ProcgenMapTests.cpp.
#include "ProcgenTestUtil.h"

#include <doctest.h>

#include "ColonySim/RuinGen.h"
#include "ColonySim/Random.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <queue>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {

using namespace colony::ruins;

RuinRules ruinTestLoadRules() {
    RuinRules rules{};
    std::string err;
    const bool ok =
        loadRules(COLONY_DATA_DIR "/defs/Rules/RuinRules.json", COLONY_DATA_DIR "/../tools/procgen/ruins/data/ruin_textures.json", COLONY_DATA_DIR "/defs/Rules/RuinRules.json", rules, &err);
    CHECK_MESSAGE(ok, err);
    return rules;
}

TerrainGrid ruinTestMakeGrid(int w, int h, uint64_t seed, bool withObstacles) {
    TerrainGrid g{};
    g.width_ = w;
    g.height_ = h;
    g.cellSizeM_ = 1.0f;
    g.windDirDeg_ = 235.0f;
    const size_t n = static_cast<size_t>(w * h);
    g.heights_.assign(n, 0.0f);
    g.moisture_.assign(n, 0.62f);
    g.waterMask_.assign(n, 0);
    g.roadMask_.assign(n, 0);
    g.cliffMask_.assign(n, 0);

    const float px = static_cast<float>(colony::splitMix64(seed) & 0xFFFFULL) * 0.001f;
    const float py = static_cast<float>(colony::splitMix64(seed ^ 0x1234ULL) & 0xFFFFULL) * 0.001f;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = g.idx(x, y);
            const float fx = static_cast<float>(x);
            const float fy = static_cast<float>(y);
            float z = 0.36f * std::sin(fx * 0.04f + px) * std::cos(fy * 0.04f + py);
            if (withObstacles) {
                const float riverY = static_cast<float>(h) * 0.75f + 10.0f * std::sin(fx * 0.02f);
                if (std::abs(fy - riverY) < 8.0f) {
                    g.waterMask_[i] = 1;
                    z -= 2.0f;
                }
                const float roadY = static_cast<float>(h) * 0.30f;
                if (std::abs(fy - roadY) < 4.0f) {
                    g.roadMask_[i] = 1;
                }
                const float cliffD = std::hypot(fx - static_cast<float>(w) * 0.82f, fy - static_cast<float>(h) * 0.22f);
                if (cliffD < 26.0f) {
                    const float u = 1.0f - cliffD / 26.0f;
                    z += 15.0f * u * u;
                    if (cliffD < 18.0f) {
                        g.cliffMask_[i] = 1;
                    }
                }
            }
            g.heights_[i] = z;
        }
    }
    return g;
}

void ruinTestAssertSiteValid(const TerrainGrid& grid, const RuinRules& rules, const RuinSite& site) {
    const std::set<std::string> validTextures(rules.allTextureLayers_.begin(), rules.allTextureLayers_.end());

    // 1. No (cx, cy, storey) overlap among blocking sim walls + things; nothing on water/road/cliff; grounded z.
    std::set<std::tuple<int, int, int>> occupiedBlocking3D;
    std::set<std::pair<int, int>> occupiedGround;
    for (const PlacedWall& w : site.walls_) {
        CHECK(grid.inBounds(w.cellX_, w.cellY_));
        const size_t gi = grid.idx(w.cellX_, w.cellY_);
        CHECK(grid.waterMask_[gi] == 0);
        CHECK(grid.roadMask_[gi] == 0);
        CHECK(grid.cliffMask_[gi] == 0);
        CHECK(occupiedBlocking3D.insert({w.cellX_, w.cellY_, w.storey_}).second);
        if (w.storey_ == 0) {
            occupiedGround.insert({w.cellX_, w.cellY_});
        }
        const float gz = effectiveGroundHeight(grid, site.carves_, w.x_, w.y_) +
                         static_cast<float>(w.storey_) * rules.storeyHeightM_;
        CHECK(std::abs(w.z_ - gz) < 0.06f);
        CHECK(w.heightM_ >= rules.minStandingHeightM_ - 0.01f);
        CHECK(w.heightM_ <= rules.fullWallHeightM_ + 0.01f);
        CHECK(w.hp_ > 0);
        CHECK(w.hp_ <= w.maxHp_);
        CHECK(validTextures.count(w.surfaceVariant_) == 1);
        // Every truncated non-sealed wall must seed BuildingHoles hits!
        if (!w.isSealedVault_ && w.heightM_ < rules.holeSeedThresholdM_ && w.hp_ < w.maxHp_) {
            CHECK(!w.holeSeeds_.empty());
            for (const WallHoleSeed& hs : w.holeSeeds_) {
                CHECK(hs.damage_ > 0);
                CHECK(hs.hpBefore_ <= w.maxHp_);
                CHECK(hs.z_ >= w.z_);
                CHECK(hs.z_ <= w.z_ + w.heightM_ + 0.05f);
            }
        }
    }

    for (const PlacedFloor& f : site.floors_) {
        CHECK(grid.inBounds(f.cellX_, f.cellY_));
        const float gz = effectiveGroundHeight(grid, site.carves_, f.x_, f.y_) +
                         static_cast<float>(f.storey_) * rules.storeyHeightM_;
        CHECK(std::abs(f.z_ - gz) < 0.06f);
        CHECK(validTextures.count(f.surfaceVariant_) == 1);
        if (f.storey_ > 0) {
            CHECK(f.floorDef_ == "UpperFloor");
        }
    }

    for (const PlacedRoof& r : site.roofs_) {
        const float gz = effectiveGroundHeight(grid, site.carves_, r.x_, r.y_) +
                         static_cast<float>(r.storey_ + 1) * rules.storeyHeightM_;
        CHECK(std::abs(r.z_ - gz) < 0.06f);
        CHECK(validTextures.count(r.surfaceVariant_) == 1);
    }

    for (const PlacedThing& t : site.things_) {
        for (int dy = 0; dy < t.sizeY_; ++dy) {
            for (int dx = 0; dx < t.sizeX_; ++dx) {
                const int cx = t.cellX_ + dx;
                const int cy = t.cellY_ + dy;
                CHECK(grid.inBounds(cx, cy));
                const size_t gi = grid.idx(cx, cy);
                CHECK(grid.waterMask_[gi] == 0);
                CHECK(grid.roadMask_[gi] == 0);
                CHECK(grid.cliffMask_[gi] == 0);
                if (t.blocksWalk_) {
                    CHECK(occupiedBlocking3D.insert({cx, cy, t.storey_}).second);
                    if (t.storey_ == 0) {
                        occupiedGround.insert({cx, cy});
                    }
                }
            }
        }
        const float gz = effectiveGroundHeight(grid, site.carves_, t.x_, t.y_) +
                         static_cast<float>(t.storey_) * rules.storeyHeightM_;
        CHECK(std::abs(t.z_ - gz) < 0.06f);
        CHECK(t.hp_ > 0);
        CHECK(t.hp_ <= t.maxHp_);
    }

    // 2. Props: valid prop id, valid texture variant, grounded (not floating or wildly sunk), no solid overlap.
    struct SolidCheck {
        float x;
        float y;
    };
    std::vector<SolidCheck> solids;
    const float maxWallAttachedZ =
        static_cast<float>(std::max(1, site.storeys_)) * rules.storeyHeightM_ + rules.gablePeakHeightM_ + 0.5f;

    for (const PlacedProp& p : site.props_) {
        CHECK(p.propIndex_ >= 0);
        CHECK(p.propIndex_ < static_cast<int>(rules.props_.size()));
        CHECK(rules.propByKind_.count(p.propKind_) == 1);
        if (!p.surfaceVariant_.empty()) {
            CHECK(validTextures.count(p.surfaceVariant_) == 1);
        }
        const int cx = static_cast<int>(std::floor(p.x_));
        const int cy = static_cast<int>(std::floor(p.y_));
        CHECK(grid.inBounds(cx, cy));
        const size_t gi = grid.idx(cx, cy);
        CHECK(grid.waterMask_[gi] == 0);
        CHECK(grid.roadMask_[gi] == 0);
        CHECK(grid.cliffMask_[gi] == 0);

        const float gz = effectiveGroundHeight(grid, site.carves_, p.x_, p.y_);
        if (!p.wallAttached_) {
            const float expected = gz - p.sinkM_;
            CHECK(p.z_ >= expected - 0.06f);
            CHECK(p.z_ <= expected + 0.07f);
        } else {
            CHECK(p.z_ >= gz - 0.15f);
            CHECK(p.z_ <= gz + maxWallAttachedZ);
        }

        if (!p.isOverlay_) {
            for (const SolidCheck& prev : solids) {
                CHECK(std::hypot(p.x_ - prev.x, p.y_ - prev.y) >= 0.35f);
            }
            solids.push_back(SolidCheck{p.x_, p.y_});
        }
    }

    // 3. Walkability BFS on ground storey: every non-sealed LootHook must be reachable from site exterior.
    const int pad = 1;
    const int bw = site.width_ + 2 * pad;
    const int bh = site.height_ + 2 * pad;
    const int bx0 = site.originX_ - pad;
    const int by0 = site.originY_ - pad;
    std::vector<uint8_t> blocked(static_cast<size_t>(bw * bh), 0);
    for (const auto& cell : occupiedGround) {
        const int lx = cell.first - bx0;
        const int ly = cell.second - by0;
        if (lx >= 0 && lx < bw && ly >= 0 && ly < bh) {
            blocked[static_cast<size_t>(ly * bw + lx)] = 1;
        }
    }
    std::vector<uint8_t> vis(static_cast<size_t>(bw * bh), 0);
    std::queue<int> q;
    auto push = [&](int lx, int ly) {
        if (lx < 0 || lx >= bw || ly < 0 || ly >= bh) return;
        const size_t i = static_cast<size_t>(ly * bw + lx);
        if (vis[i] == 0 && blocked[i] == 0) {
            vis[i] = 1;
            q.push(ly * bw + lx);
        }
    };
    for (int x = 0; x < bw; ++x) {
        push(x, 0);
        push(x, bh - 1);
    }
    for (int y = 0; y < bh; ++y) {
        push(0, y);
        push(bw - 1, y);
    }
    static constexpr int kDx[4] = {1, -1, 0, 0};
    static constexpr int kDy[4] = {0, 0, 1, -1};
    while (!q.empty()) {
        const int cur = q.front();
        q.pop();
        const int cx = cur % bw;
        const int cy = cur / bw;
        for (int d = 0; d < 4; ++d) push(cx + kDx[d], cy + kDy[d]);
    }
    for (const LootHook& lh : site.lootHooks_) {
        if (lh.sealed_) {
            continue;
        }
        const int lx = lh.cellX_ - bx0;
        const int ly = lh.cellY_ - by0;
        if (lx >= 0 && lx < bw && ly >= 0 && ly < bh) {
            CHECK(vis[static_cast<size_t>(ly * bw + lx)] == 1);
        }
    }
}

}  // namespace

TEST_CASE("Ruins: Determinism: identical seed yields byte-identical JSON; different seed differs") {
    const RuinRules rules = ruinTestLoadRules();
    const TerrainGrid grid = ruinTestMakeGrid(256, 256, 777ULL, true);

    const RuinPlan p1 = generateMapRuins(grid, rules, 424242ULL);
    const RuinPlan p2 = generateMapRuins(grid, rules, 424242ULL);
    const RuinPlan p3 = generateMapRuins(grid, rules, 999999ULL);

    PROCGEN_REQUIRE(p1.sites_.size() >= 4);
    PROCGEN_REQUIRE(toJson(p1) == toJson(p2));
    PROCGEN_REQUIRE(toJson(p1) != toJson(p3));
}

TEST_CASE("Ruins: All 11 archetypes (including TenementShell) generate valid, grounded, non-overlapping, walkable sites") {
    const RuinRules rules = ruinTestLoadRules();
    const TerrainGrid grid = ruinTestMakeGrid(72, 72, 101ULL, false);

    for (int ki = 0; ki < static_cast<int>(RuinKind::Count); ++ki) {
        const RuinKind kind = static_cast<RuinKind>(ki);
        SiteRequest req{};
        req.forceKind_ = true;
        req.kind_ = kind;
        req.allowSmallMap_ = true;
        req.forceOrigin_ = true;
        req.originX_ = 6;
        req.originY_ = 6;
        RuinSite site{};
        PROCGEN_REQUIRE_MESSAGE(generateSite(grid, rules, 5000ULL + static_cast<uint64_t>(ki) * 13ULL, req, site),
                        ruinKindName(kind));
        ruinTestAssertSiteValid(grid, rules, site);
    }
}

TEST_CASE("Ruins: Legacy MapFeatures compatibility: AncientWall ~68% standing rate") {
    const RuinRules rules = ruinTestLoadRules();
    const TerrainGrid grid = ruinTestMakeGrid(48, 48, 202ULL, false);

    int totalStanding = 0;
    int totalOutlineApprox = 0;
    for (uint64_t s = 1; s <= 25; ++s) {
        SiteRequest req{};
        req.forceKind_ = true;
        req.kind_ = RuinKind::LegacyRuin;
        req.allowSmallMap_ = true;
        req.forceOrigin_ = true;
        req.originX_ = 6;
        req.originY_ = 6;
        RuinSite site{};
        PROCGEN_REQUIRE(generateSite(grid, rules, 8000ULL + s, req, site));
        for (const PlacedWall& w : site.walls_) {
            PROCGEN_REQUIRE(w.defName_ == "AncientWall");
            PROCGEN_REQUIRE(w.maxHp_ == 200);
            PROCGEN_REQUIRE(w.unowned_);
        }
        totalStanding += static_cast<int>(site.walls_.size());
        totalOutlineApprox += 2 * (site.width_ + site.height_ - 2);
    }
    const float ratio = static_cast<float>(totalStanding) / static_cast<float>(totalOutlineApprox);
    PROCGEN_REQUIRE(ratio > 0.45f);
    PROCGEN_REQUIRE(ratio < 0.90f);
}

TEST_CASE("Ruins: Colony house: coherent wall runs, window openings, gable ends, rubble cones, hole seeds, tropical overgrowth") {
    const RuinRules rules = ruinTestLoadRules();
    const TerrainGrid grid = ruinTestMakeGrid(48, 48, 303ULL, false);

    int cornerCount = 0;
    int nonCornerCount = 0;
    float cornerHeightSum = 0.0f;
    float nonCornerHeightSum = 0.0f;
    int youngWalls = 0;
    int oldWalls = 0;
    int youngOvergrowth = 0;
    int oldOvergrowth = 0;
    int totalWindows = 0;
    int totalGables = 0;
    int totalRubbleCones = 0;
    int totalHoleSeeds = 0;
    int liftedSlabs = 0;
    int northMossHigher = 0;

    for (uint64_t s = 1; s <= 20; ++s) {
        SiteRequest reqYoung{};
        reqYoung.forceKind_ = true;
        reqYoung.kind_ = RuinKind::ColonyHouse;
        reqYoung.forceAge_ = true;
        reqYoung.age01_ = 0.14f;
        reqYoung.allowSmallMap_ = true;
        reqYoung.forceOrigin_ = true;
        reqYoung.originX_ = 6;
        reqYoung.originY_ = 6;
        RuinSite youngSite{};
        PROCGEN_REQUIRE(generateSite(grid, rules, 10000ULL + s, reqYoung, youngSite));
        youngWalls += static_cast<int>(youngSite.walls_.size());
        for (const PlacedWall& w : youngSite.walls_) {
            if (w.opening_ == WallOpeningKind::Window) ++totalWindows;
            totalHoleSeeds += static_cast<int>(w.holeSeeds_.size());
        }
        for (const PlacedProp& p : youngSite.props_) {
            if (p.group_.rfind("overgrowth_", 0) == 0) ++youngOvergrowth;
            if (p.propKind_ == "Ruin_GableTriangle_A") ++totalGables;
            if (p.propKind_ == "Ruin_RubbleCone_A") ++totalRubbleCones;
        }

        SiteRequest reqOld = reqYoung;
        reqOld.age01_ = 0.86f;
        RuinSite oldSite{};
        PROCGEN_REQUIRE(generateSite(grid, rules, 10000ULL + s, reqOld, oldSite));
        oldWalls += static_cast<int>(oldSite.walls_.size());
        for (const PlacedWall& w : oldSite.walls_) {
            if (w.isCorner_ || w.isJunction_) {
                ++cornerCount;
                cornerHeightSum += w.heightM_;
            } else {
                ++nonCornerCount;
                nonCornerHeightSum += w.heightM_;
            }
            if (w.northMoss_ > w.moss_ + 0.05f) ++northMossHigher;
        }
        for (const PlacedFloor& f : oldSite.floors_) {
            if (f.liftM_ > 0.02f) ++liftedSlabs;
        }
        for (const PlacedProp& p : oldSite.props_) {
            if (p.group_.rfind("overgrowth_", 0) == 0) ++oldOvergrowth;
        }
    }

    PROCGEN_REQUIRE(youngWalls > oldWalls);
    PROCGEN_REQUIRE(oldOvergrowth > youngOvergrowth);
    PROCGEN_REQUIRE(totalWindows >= 10);
    PROCGEN_REQUIRE(totalGables >= 6);
    PROCGEN_REQUIRE(totalRubbleCones >= 10);
    PROCGEN_REQUIRE(totalHoleSeeds >= 20);
    PROCGEN_REQUIRE(liftedSlabs >= 5);
    PROCGEN_REQUIRE(northMossHigher >= 20);
    PROCGEN_REQUIRE(cornerCount > 0);
    PROCGEN_REQUIRE(nonCornerCount > 0);
    PROCGEN_REQUIRE((cornerHeightSum / static_cast<float>(cornerCount)) >=
            (nonCornerHeightSum / static_cast<float>(nonCornerCount)));
}

TEST_CASE("Ruins: Multi-storey shells: TenementShell (3-4 storeys), PreWarBunker & IndustrialYard upper floors, stairs, hanging slabs") {
    const RuinRules rules = ruinTestLoadRules();
    const TerrainGrid grid = ruinTestMakeGrid(64, 64, 505ULL, false);

    int tenementUpperWalls = 0;
    int tenementUpperFloors = 0;
    int tenementStairs = 0;
    int tenementHangingSlabs = 0;
    int maxStoreysSeen = 0;

    for (uint64_t s = 1; s <= 12; ++s) {
        SiteRequest req{};
        req.forceKind_ = true;
        req.kind_ = RuinKind::TenementShell;
        req.allowSmallMap_ = true;
        req.forceOrigin_ = true;
        req.originX_ = 6;
        req.originY_ = 6;
        RuinSite site{};
        PROCGEN_REQUIRE(generateSite(grid, rules, 31000ULL + s, req, site));
        ruinTestAssertSiteValid(grid, rules, site);
        PROCGEN_REQUIRE(site.storeys_ >= 3);
        PROCGEN_REQUIRE(site.storeys_ <= 4);
        maxStoreysSeen = std::max(maxStoreysSeen, site.storeys_);
        for (const PlacedWall& w : site.walls_) {
            if (w.storey_ >= 1) ++tenementUpperWalls;
        }
        for (const PlacedFloor& f : site.floors_) {
            if (f.storey_ >= 1) ++tenementUpperFloors;
        }
        for (const PlacedThing& t : site.things_) {
            if (t.defName_ == "Stairs") ++tenementStairs;
        }
        for (const PlacedProp& p : site.props_) {
            if (p.propKind_ == "Ruin_HangingSlab_Rebar") ++tenementHangingSlabs;
            if (p.propKind_ == "Ruin_BrokenStairs_A" || p.propKind_ == "Ruin_BrokenStairs_B") ++tenementStairs;
        }
    }
    PROCGEN_REQUIRE(maxStoreysSeen == 4);
    PROCGEN_REQUIRE(tenementUpperWalls >= 100);
    PROCGEN_REQUIRE(tenementUpperFloors >= 40);
    PROCGEN_REQUIRE(tenementStairs >= 6);
    PROCGEN_REQUIRE(tenementHangingSlabs >= 4);

    // Also verify PreWarBunker & IndustrialYard produce 2-storey shells across seeds
    int multiBunkers = 0;
    int multiInds = 0;
    for (uint64_t s = 1; s <= 10; ++s) {
        SiteRequest req{};
        req.forceKind_ = true;
        req.allowSmallMap_ = true;
        req.forceOrigin_ = true;
        req.originX_ = 6;
        req.originY_ = 6;

        req.kind_ = RuinKind::PreWarBunker;
        RuinSite bSite{};
        PROCGEN_REQUIRE(generateSite(grid, rules, 32000ULL + s, req, bSite));
        ruinTestAssertSiteValid(grid, rules, bSite);
        if (bSite.storeys_ >= 2) ++multiBunkers;

        req.kind_ = RuinKind::IndustrialYard;
        RuinSite iSite{};
        PROCGEN_REQUIRE(generateSite(grid, rules, 33000ULL + s, req, iSite));
        ruinTestAssertSiteValid(grid, rules, iSite);
        if (iSite.storeys_ >= 2) ++multiInds;
    }
    PROCGEN_REQUIRE(multiBunkers >= 4);
    PROCGEN_REQUIRE(multiInds >= 4);
}

TEST_CASE("Ruins: Crash site: deep 1.5-3m gouge, ploughed berms, 2-3 hull sections, snapped entry trees, thinning debris") {
    const RuinRules rules = ruinTestLoadRules();
    const TerrainGrid grid = ruinTestMakeGrid(64, 64, 404ULL, false);

    SiteRequest req{};
    req.forceKind_ = true;
    req.kind_ = RuinKind::CrashSite;
    req.allowSmallMap_ = true;
    req.forceOrigin_ = true;
    req.originX_ = 6;
    req.originY_ = 6;
    RuinSite site{};
    PROCGEN_REQUIRE(generateSite(grid, rules, 22222ULL, req, site));
    ruinTestAssertSiteValid(grid, rules, site);

    float deepestGouge = 0.0f;
    float highestBerm = 0.0f;
    int scorchedCells = 0;
    for (const TrenchCarve& tc : site.carves_) {
        deepestGouge = std::min(deepestGouge, tc.deltaZ_);
        highestBerm = std::max(highestBerm, tc.deltaZ_);
        if (tc.scorch_ >= 0.35f) ++scorchedCells;
    }
    PROCGEN_REQUIRE(deepestGouge <= -1.35f);
    PROCGEN_REQUIRE(highestBerm >= 0.45f);
    PROCGEN_REQUIRE(scorchedCells >= 30);

    int hullSections = 0;
    int snappedTrees = 0;
    for (const PlacedProp& p : site.props_) {
        if ((p.group_ == "wreck_aircraft" || p.group_ == "wreck_ship") &&
            p.damagedMaterial_ == DamagedMaterialFlag::Burnt) {
            ++hullSections;
        }
        if (p.group_ == "wreck_tree_damage") {
            ++snappedTrees;
        }
    }
    PROCGEN_REQUIRE(hullSections >= 2);
    PROCGEN_REQUIRE(snappedTrees >= 4);
    PROCGEN_REQUIRE(site.props_.size() >= 24);
}

TEST_CASE("Ruins: Battlefield: zigzag trench, foxholes, sandbags, barbed wire, crater clusters, burnt vehicle, casings, bunker, age overgrowth") {
    const RuinRules rules = ruinTestLoadRules();
    const TerrainGrid grid = ruinTestMakeGrid(64, 64, 606ULL, false);

    SiteRequest reqYoung{};
    reqYoung.forceKind_ = true;
    reqYoung.kind_ = RuinKind::BattlefieldRemnant;
    reqYoung.forceAge_ = true;
    reqYoung.age01_ = 0.10f;
    reqYoung.allowSmallMap_ = true;
    reqYoung.forceOrigin_ = true;
    reqYoung.originX_ = 6;
    reqYoung.originY_ = 6;
    RuinSite bfYoung{};
    PROCGEN_REQUIRE(generateSite(grid, rules, 44444ULL, reqYoung, bfYoung));
    ruinTestAssertSiteValid(grid, rules, bfYoung);

    int wireCount = 0;
    int craterCount = 0;
    int casingCount = 0;
    int burntVeh = 0;
    int youngVeg = 0;
    for (const PlacedProp& p : bfYoung.props_) {
        if (p.propKind_ == "Mil_BarbedWire_Coil") ++wireCount;
        if (p.propKind_ == "Ruin_CraterRim_A") ++craterCount;
        if (p.propKind_ == "Mil_SpentCasings_Decal") ++casingCount;
        if (p.group_ == "wreck_vehicle") ++burntVeh;
        if (p.group_.rfind("overgrowth_", 0) == 0) ++youngVeg;
    }
    PROCGEN_REQUIRE(bfYoung.carves_.size() >= 100);
    PROCGEN_REQUIRE(wireCount >= 3);
    PROCGEN_REQUIRE(craterCount >= 6);
    PROCGEN_REQUIRE(casingCount >= 4);
    PROCGEN_REQUIRE(burntVeh >= 1);
    PROCGEN_REQUIRE(bfYoung.walls_.size() >= 6);  // destroyed bunker walls

    // Old battlefield should have dramatically more tropical overgrowth!
    SiteRequest reqOld = reqYoung;
    reqOld.age01_ = 0.85f;
    RuinSite bfOld{};
    PROCGEN_REQUIRE(generateSite(grid, rules, 44444ULL, reqOld, bfOld));
    ruinTestAssertSiteValid(grid, rules, bfOld);
    int oldVeg = 0;
    for (const PlacedProp& p : bfOld.props_) {
        if (p.group_.rfind("overgrowth_", 0) == 0) ++oldVeg;
    }
    PROCGEN_REQUIRE(oldVeg > youngVeg + 12);
}

TEST_CASE("Ruins: Variety: different seeds produce distinct shapes, sizes, orientations, and states per archetype") {
    const RuinRules rules = ruinTestLoadRules();
    const TerrainGrid grid = ruinTestMakeGrid(64, 64, 707ULL, false);

    std::set<std::string> houseVariants;
    std::set<int> houseOrients;
    std::set<std::pair<int, int>> houseSizes;
    for (uint64_t s = 1; s <= 16; ++s) {
        SiteRequest req{};
        req.forceKind_ = true;
        req.kind_ = RuinKind::ColonyHouse;
        req.allowSmallMap_ = true;
        req.forceOrigin_ = true;
        req.originX_ = 6;
        req.originY_ = 6;
        RuinSite site{};
        PROCGEN_REQUIRE(generateSite(grid, rules, 55000ULL + s * 97ULL, req, site));
        houseVariants.insert(site.variantTag_);
        houseOrients.insert(site.orientationDeg_);
        houseSizes.insert({site.width_, site.height_});
    }
    PROCGEN_REQUIRE(houseVariants.size() >= 3);
    PROCGEN_REQUIRE(houseOrients.size() >= 3);
    PROCGEN_REQUIRE(houseSizes.size() >= 4);
}

TEST_CASE("Ruins: Texture variety: no single variant exceeds 25% share over a large area") {
    const RuinRules rules = ruinTestLoadRules();
    const std::vector<std::string> groups = {
        "weathered_concrete", "broken_plaster", "rusted_metal", "scorched_paint", "mossy_stone", "cracked_tiles"};

    for (const std::string& g : groups) {
        std::map<std::string, int> counts;
        int total = 0;
        for (int y = 0; y < 512; y += 8) {
            for (int x = 0; x < 512; x += 8) {
                const std::string v =
                    pickSurfaceVariant(rules, g, static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, 12345ULL);
                PROCGEN_REQUIRE(!v.empty());
                ++counts[v];
                ++total;
            }
        }
        PROCGEN_REQUIRE(counts.size() >= 8);
        for (const auto& kv : counts) {
            const float share = static_cast<float>(kv.second) / static_cast<float>(total);
            PROCGEN_REQUIRE_MESSAGE(share <= 0.25f, g << " variant " << kv.first << " share=" << share);
        }
    }
}

TEST_CASE("Ruins: Full 512x512 map scatter: placement safety, spacing, variety, and performance budget") {
    const RuinRules rules = ruinTestLoadRules();
    const TerrainGrid grid = ruinTestMakeGrid(512, 512, 512ULL, true);

    const auto t0 = std::chrono::steady_clock::now();
    const RuinPlan plan = generateMapRuins(grid, rules, 77777ULL);
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    PROCGEN_REQUIRE(plan.sites_.size() >= 6);
    const float midX = 256.0f;
    const float midY = 256.0f;
    for (size_t i = 0; i < plan.sites_.size(); ++i) {
        const RuinSite& s = plan.sites_[i];
        PROCGEN_REQUIRE(std::hypot(s.centerX_ - midX, s.centerY_ - midY) >= rules.centreClearRadiusM_ - 0.1f);
        for (size_t j = i + 1; j < plan.sites_.size(); ++j) {
            const RuinSite& o = plan.sites_[j];
            PROCGEN_REQUIRE(std::hypot(s.centerX_ - o.centerX_, s.centerY_ - o.centerY_) >= rules.minSiteSpacingM_);
        }
        ruinTestAssertSiteValid(grid, rules, s);
    }

    std::printf("[BUDGET] 512x512 map scatter: %.2f ms | sites=%d walls=%d floors=%d roofs=%d things=%d props=%d "
                "carves=%d holeSeeds=%d loot=%d danger=%d\n",
                ms, static_cast<int>(plan.sites_.size()), plan.totalWalls_, plan.totalFloors_, plan.totalRoofs_,
                plan.totalThings_, plan.totalProps_, plan.totalCarves_, plan.totalHoleSeeds_, plan.totalLootHooks_,
                plan.totalDangerHooks_);
    PROCGEN_REQUIRE(ms < 5000.0);
    PROCGEN_REQUIRE(plan.totalProps_ < 4000);
}
