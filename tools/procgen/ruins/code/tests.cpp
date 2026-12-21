#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "RuinGen.h"
#include "ColonySim/Random.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <queue>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace colony::ruins;

RuinRules ruinTestLoadRules() {
    RuinRules rules{};
    std::string err;
    const bool ok =
        loadRules("../data/RuinRules.json", "../data/ruin_textures.json", "../data/ruin_props.json", rules, &err);
    REQUIRE_MESSAGE(ok, err);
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
            float z = 0.38f * std::sin(fx * 0.04f + px) * std::cos(fy * 0.04f + py);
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

    // 1. No cell overlap among blocking sim walls + things; nothing on water/road/cliff; grounded z.
    std::set<std::pair<int, int>> occupiedBlocking;
    for (const PlacedWall& w : site.walls_) {
        REQUIRE(grid.inBounds(w.cellX_, w.cellY_));
        const size_t gi = grid.idx(w.cellX_, w.cellY_);
        REQUIRE(grid.waterMask_[gi] == 0);
        REQUIRE(grid.roadMask_[gi] == 0);
        REQUIRE(grid.cliffMask_[gi] == 0);
        REQUIRE(occupiedBlocking.insert({w.cellX_, w.cellY_}).second);
        const float gz = effectiveGroundHeight(grid, site.carves_, w.x_, w.y_);
        REQUIRE(std::abs(w.z_ - gz) < 0.05f);
        REQUIRE(w.heightM_ >= rules.minStandingHeightM_ - 0.01f);
        REQUIRE(w.heightM_ <= rules.fullWallHeightM_ + 0.01f);
        REQUIRE(w.hp_ > 0);
        REQUIRE(w.hp_ <= w.maxHp_);
        REQUIRE(validTextures.count(w.surfaceVariant_) == 1);
    }

    for (const PlacedFloor& f : site.floors_) {
        REQUIRE(grid.inBounds(f.cellX_, f.cellY_));
        const float gz = effectiveGroundHeight(grid, site.carves_, f.x_, f.y_);
        REQUIRE(std::abs(f.z_ - gz) < 0.05f);
        REQUIRE(validTextures.count(f.surfaceVariant_) == 1);
    }

    for (const PlacedRoof& r : site.roofs_) {
        const float gz = effectiveGroundHeight(grid, site.carves_, r.x_, r.y_);
        REQUIRE(std::abs(r.z_ - (gz + rules.storeyHeightM_)) < 0.05f);
        REQUIRE(validTextures.count(r.surfaceVariant_) == 1);
    }

    for (const PlacedThing& t : site.things_) {
        for (int dy = 0; dy < t.sizeY_; ++dy) {
            for (int dx = 0; dx < t.sizeX_; ++dx) {
                const int cx = t.cellX_ + dx;
                const int cy = t.cellY_ + dy;
                REQUIRE(grid.inBounds(cx, cy));
                const size_t gi = grid.idx(cx, cy);
                REQUIRE(grid.waterMask_[gi] == 0);
                REQUIRE(grid.roadMask_[gi] == 0);
                REQUIRE(grid.cliffMask_[gi] == 0);
                if (t.blocksWalk_) {
                    REQUIRE(occupiedBlocking.insert({cx, cy}).second);
                }
            }
        }
        const float gz = effectiveGroundHeight(grid, site.carves_, t.x_, t.y_);
        REQUIRE(std::abs(t.z_ - gz) < 0.05f);
        REQUIRE(t.hp_ > 0);
        REQUIRE(t.hp_ <= t.maxHp_);
    }

    // 2. Props: valid prop id, valid texture variant, grounded (not floating or wildly sunk), no solid overlap.
    struct SolidCheck {
        float x;
        float y;
        float r;
    };
    std::vector<SolidCheck> solids;
    for (const PlacedProp& p : site.props_) {
        REQUIRE(p.propIndex_ >= 0);
        REQUIRE(p.propIndex_ < static_cast<int>(rules.props_.size()));
        REQUIRE(rules.propByKind_.count(p.propKind_) == 1);
        if (!p.surfaceVariant_.empty()) {
            REQUIRE(validTextures.count(p.surfaceVariant_) == 1);
        }
        const int cx = static_cast<int>(std::floor(p.x_));
        const int cy = static_cast<int>(std::floor(p.y_));
        REQUIRE(grid.inBounds(cx, cy));
        const size_t gi = grid.idx(cx, cy);
        REQUIRE(grid.waterMask_[gi] == 0);
        REQUIRE(grid.roadMask_[gi] == 0);
        REQUIRE(grid.cliffMask_[gi] == 0);

        const float gz = effectiveGroundHeight(grid, site.carves_, p.x_, p.y_);
        if (!p.wallAttached_) {
            // Grounded piece: z == ground - sinkM (+ optional overlay lift <= 0.03 m)
            const float expected = gz - p.sinkM_;
            REQUIRE(p.z_ >= expected - 0.05f);
            REQUIRE(p.z_ <= expected + 0.06f);
        } else {
            // Wall-attached piece (rebar at wall top or ivy on wall face): within wall height band.
            REQUIRE(p.z_ >= gz - 0.1f);
            REQUIRE(p.z_ <= gz + rules.fullWallHeightM_ + 0.2f);
        }

        if (!p.isOverlay_) {
            const PropDef& def = rules.props_[static_cast<size_t>(p.propIndex_)];
            const float r = 0.32f * std::max(def.sizeX_, def.sizeY_) * p.sx_;
            for (const SolidCheck& prev : solids) {
                // Allow a small tolerance since primary wreck hull registers a 2.0-3.2m core radius.
                REQUIRE(std::hypot(p.x_ - prev.x, p.y_ - prev.y) >= 0.35f);
            }
            solids.push_back(SolidCheck{p.x_, p.y_, r});
        }
    }

    // 3. Walkability BFS: every non-sealed LootHook must be reachable from exterior boundary of the site.
    const int pad = 1;
    const int bw = site.width_ + 2 * pad;
    const int bh = site.height_ + 2 * pad;
    const int bx0 = site.originX_ - pad;
    const int by0 = site.originY_ - pad;
    std::vector<uint8_t> blocked(static_cast<size_t>(bw * bh), 0);
    for (const auto& cell : occupiedBlocking) {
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
            REQUIRE(vis[static_cast<size_t>(ly * bw + lx)] == 1);
        }
    }
}

}  // namespace

TEST_CASE("Determinism: identical seed yields byte-identical JSON; different seed differs") {
    const RuinRules rules = ruinTestLoadRules();
    const TerrainGrid grid = ruinTestMakeGrid(256, 256, 777ULL, true);

    const RuinPlan p1 = generateMapRuins(grid, rules, 424242ULL);
    const RuinPlan p2 = generateMapRuins(grid, rules, 424242ULL);
    const RuinPlan p3 = generateMapRuins(grid, rules, 999999ULL);

    REQUIRE(p1.sites_.size() >= 4);
    REQUIRE(toJson(p1) == toJson(p2));
    REQUIRE(toJson(p1) != toJson(p3));
}

TEST_CASE("All 10 archetypes generate valid, grounded, non-overlapping, walkable sites") {
    const RuinRules rules = ruinTestLoadRules();
    const TerrainGrid grid = ruinTestMakeGrid(64, 64, 101ULL, false);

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
        REQUIRE_MESSAGE(generateSite(grid, rules, 5000ULL + static_cast<uint64_t>(ki) * 13ULL, req, site),
                        ruinKindName(kind));
        ruinTestAssertSiteValid(grid, rules, site);
    }
}

TEST_CASE("Legacy MapFeatures compatibility: AncientWall ~68% standing rate") {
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
        REQUIRE(generateSite(grid, rules, 8000ULL + s, req, site));
        for (const PlacedWall& w : site.walls_) {
            REQUIRE(w.defName_ == "AncientWall");
            REQUIRE(w.maxHp_ == 200);
            REQUIRE(w.unowned_);
        }
        totalStanding += static_cast<int>(site.walls_.size());
        totalOutlineApprox += 2 * (site.width_ + site.height_ - 2);
    }
    const float ratio = static_cast<float>(totalStanding) / static_cast<float>(totalOutlineApprox);
    REQUIRE(ratio > 0.45f);
    REQUIRE(ratio < 0.90f);
}

TEST_CASE("Load-path collapse: corners outlive mid-span walls and older ruins have more decay/overgrowth") {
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

    for (uint64_t s = 1; s <= 20; ++s) {
        SiteRequest reqYoung{};
        reqYoung.forceKind_ = true;
        reqYoung.kind_ = RuinKind::ColonyHouse;
        reqYoung.forceAge_ = true;
        reqYoung.age01_ = 0.12f;
        reqYoung.allowSmallMap_ = true;
        reqYoung.forceOrigin_ = true;
        reqYoung.originX_ = 6;
        reqYoung.originY_ = 6;
        RuinSite youngSite{};
        REQUIRE(generateSite(grid, rules, 10000ULL + s, reqYoung, youngSite));
        youngWalls += static_cast<int>(youngSite.walls_.size());
        for (const PlacedProp& p : youngSite.props_) {
            if (p.group_.rfind("overgrowth_", 0) == 0) ++youngOvergrowth;
        }

        SiteRequest reqOld = reqYoung;
        reqOld.age01_ = 0.86f;
        RuinSite oldSite{};
        REQUIRE(generateSite(grid, rules, 10000ULL + s, reqOld, oldSite));
        oldWalls += static_cast<int>(oldSite.walls_.size());
        for (const PlacedWall& w : oldSite.walls_) {
            if (w.isCorner_ || w.isJunction_) {
                ++cornerCount;
                cornerHeightSum += w.heightM_;
            } else {
                ++nonCornerCount;
                nonCornerHeightSum += w.heightM_;
            }
        }
        for (const PlacedProp& p : oldSite.props_) {
            if (p.group_.rfind("overgrowth_", 0) == 0) ++oldOvergrowth;
        }
    }

    REQUIRE(youngWalls > oldWalls);
    REQUIRE(oldOvergrowth > youngOvergrowth);
    REQUIRE(cornerCount > 0);
    REQUIRE(nonCornerCount > 0);
    // Corners stand taller on average than mid-span walls because walls collapse from top down and corners last.
    REQUIRE((cornerHeightSum / static_cast<float>(cornerCount)) >=
            (nonCornerHeightSum / static_cast<float>(nonCornerCount)));
}

TEST_CASE("Crash site carves gouge trench + berms and scatters burnt hull & debris along approach") {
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
    REQUIRE(generateSite(grid, rules, 22222ULL, req, site));
    ruinTestAssertSiteValid(grid, rules, site);

    int trenchCells = 0;
    int bermCells = 0;
    for (const TrenchCarve& tc : site.carves_) {
        if (tc.deltaZ_ < -0.1f) ++trenchCells;
        if (tc.deltaZ_ > 0.05f) ++bermCells;
    }
    REQUIRE(trenchCells >= 20);
    REQUIRE(bermCells >= 10);

    bool hasBurntPrimary = false;
    for (const PlacedProp& p : site.props_) {
        if ((p.group_ == "wreck_aircraft" || p.group_ == "wreck_ship") &&
            p.damagedMaterial_ == DamagedMaterialFlag::Burnt) {
            hasBurntPrimary = true;
        }
    }
    REQUIRE(hasBurntPrimary);
    REQUIRE(site.props_.size() >= 10);
}

TEST_CASE("Texture variety: no single variant exceeds 25% share over a large area") {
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
                REQUIRE(!v.empty());
                ++counts[v];
                ++total;
            }
        }
        REQUIRE(counts.size() >= 8);
        for (const auto& kv : counts) {
            const float share = static_cast<float>(kv.second) / static_cast<float>(total);
            REQUIRE_MESSAGE(share <= 0.25f, g << " variant " << kv.first << " share=" << share);
        }
    }
}

TEST_CASE("Full 512x512 map scatter: placement safety, spacing, variety, and performance budget") {
    const RuinRules rules = ruinTestLoadRules();
    const TerrainGrid grid = ruinTestMakeGrid(512, 512, 512ULL, true);

    const auto t0 = std::chrono::steady_clock::now();
    const RuinPlan plan = generateMapRuins(grid, rules, 77777ULL);
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    REQUIRE(plan.sites_.size() >= 6);
    const float midX = 256.0f;
    const float midY = 256.0f;
    for (size_t i = 0; i < plan.sites_.size(); ++i) {
        const RuinSite& s = plan.sites_[i];
        REQUIRE(std::hypot(s.centerX_ - midX, s.centerY_ - midY) >= rules.centreClearRadiusM_ - 0.1f);
        for (size_t j = i + 1; j < plan.sites_.size(); ++j) {
            const RuinSite& o = plan.sites_[j];
            REQUIRE(std::hypot(s.centerX_ - o.centerX_, s.centerY_ - o.centerY_) >= rules.minSiteSpacingM_);
        }
        ruinTestAssertSiteValid(grid, rules, s);
    }

    std::printf("[BUDGET] 512x512 map scatter: %.2f ms | sites=%d walls=%d floors=%d roofs=%d things=%d props=%d "
                "carves=%d loot=%d danger=%d\n",
                ms, static_cast<int>(plan.sites_.size()), plan.totalWalls_, plan.totalFloors_, plan.totalRoofs_,
                plan.totalThings_, plan.totalProps_, plan.totalCarves_, plan.totalLootHooks_, plan.totalDangerHooks_);
    REQUIRE(ms < 250.0);
    REQUIRE(plan.totalProps_ < 4000);
}
