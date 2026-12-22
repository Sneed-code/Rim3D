// Tests of the generator alone; how the game uses it is in ProcgenMapTests.cpp.
#include "ProcgenTestUtil.h"

#include <doctest.h>

#include "ColonySim/ForestGen.h"
#include "nlohmann/json.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <queue>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

const char* kTestRulesPath = COLONY_DATA_DIR "/defs/Rules/ForestRules.json";
const char* kTestPropsPath = COLONY_DATA_DIR "/defs/Rules/ForestRules.json";
const char* kTestTexturesPath = COLONY_DATA_DIR "/../tools/procgen/forests/data/forest_textures.json";
const char* kForestPlantsPath = COLONY_DATA_DIR "/defs/Things/ForestPlants.json";
const char* kGamePlantsPath = COLONY_DATA_DIR "/defs/Things/Plants.json";

colony::forest::ForestRules loadTestRules() {
    colony::forest::ForestRules rules{};
    std::string err;
    const bool ok = colony::forest::loadForestRules(kTestRulesPath, kTestPropsPath, rules, err);
    if (!ok) {
        std::fprintf(stderr, "loadForestRules failed: %s\n", err.c_str());
    }
    CHECK(ok);
    return rules;
}

float testSampleHeight(const colony::forest::ForestMapInput& input, float wx, float wy) {
    const float cx = std::clamp(wx - 0.5f, 0.0f, static_cast<float>(input.width - 1));
    const float cy = std::clamp(wy - 0.5f, 0.0f, static_cast<float>(input.height - 1));
    const int x0 = static_cast<int>(std::floor(cx));
    const int y0 = static_cast<int>(std::floor(cy));
    const int x1 = std::min(x0 + 1, input.width - 1);
    const int y1 = std::min(y0 + 1, input.height - 1);
    const float tx = cx - static_cast<float>(x0);
    const float ty = cy - static_cast<float>(y0);
    const size_t w = static_cast<size_t>(input.width);
    const float h00 = input.elevation[static_cast<size_t>(y0) * w + static_cast<size_t>(x0)];
    const float h10 = input.elevation[static_cast<size_t>(y0) * w + static_cast<size_t>(x1)];
    const float h01 = input.elevation[static_cast<size_t>(y1) * w + static_cast<size_t>(x0)];
    const float h11 = input.elevation[static_cast<size_t>(y1) * w + static_cast<size_t>(x1)];
    return (h00 + (h10 - h00) * tx) * (1.0f - ty) + (h01 + (h11 - h01) * tx) * ty;
}

}  // namespace

TEST_CASE("Forest: Determinism: identical seed produces byte-identical output") {
    const auto rules = loadTestRules();
    const auto mapA = colony::forest::makeScenarioMap("rainforest_gap", 128, 128, 1337);
    const auto mapB = colony::forest::makeScenarioMap("rainforest_gap", 128, 128, 1337);
    const auto mapC = colony::forest::makeScenarioMap("rainforest_gap", 128, 128, 9001);

    const auto resA = colony::forest::generateForest(mapA, rules);
    const auto resB = colony::forest::generateForest(mapB, rules);
    const auto resC = colony::forest::generateForest(mapC, rules);

    PROCGEN_REQUIRE(resA.simPlants == resB.simPlants);
    PROCGEN_REQUIRE(resA.chunks == resB.chunks);
    PROCGEN_REQUIRE(resA.gaps == resB.gaps);
    PROCGEN_REQUIRE(resA.standGrid == resB.standGrid);
    PROCGEN_REQUIRE(resA.floorGrid == resB.floorGrid);
    PROCGEN_REQUIRE(resA.shadeGrid == resB.shadeGrid);
    PROCGEN_REQUIRE(resA.floorSurfaceBlend(rules, 40, 50) == resB.floorSurfaceBlend(rules, 40, 50));

    PROCGEN_REQUIRE(resA.simPlants != resC.simPlants);
    PROCGEN_REQUIRE(resA.chunks != resC.chunks);
}

TEST_CASE("Forest: Manifest integrity: every emitted plant, prop, and texture ID exists in JSON") {
    const auto rules = loadTestRules();

    // Load game Plants.json + ForestPlants.json
    std::unordered_set<std::string> validPlants;
    for (const char* path : {kGamePlantsPath, kForestPlantsPath}) {
        std::ifstream gf(path);
        PROCGEN_REQUIRE(gf.is_open());
        const auto gj = nlohmann::json::parse(gf, nullptr, false);
        PROCGEN_REQUIRE(!gj.is_discarded());
        for (const auto& item : gj) {
            if (item.is_object() && item.contains("defName")) {
                validPlants.insert(item["defName"].get<std::string>());
            }
        }
    }

    // Load forest_props.json
    std::unordered_set<std::string> validProps;
    {
        std::ifstream pf(kTestPropsPath);
        PROCGEN_REQUIRE(pf.is_open());
        const auto pj = nlohmann::json::parse(pf, nullptr, false);
        PROCGEN_REQUIRE(!pj.is_discarded());
        for (const auto& item : pj[1]["props"]) {
            validProps.insert(item["kind"].get<std::string>());
        }
    }

    // Load forest_textures.json
    std::unordered_set<std::string> validLayers;
    {
        std::ifstream tf(kTestTexturesPath);
        PROCGEN_REQUIRE(tf.is_open());
        const auto tj = nlohmann::json::parse(tf, nullptr, false);
        PROCGEN_REQUIRE(!tj.is_discarded());
        for (auto it = tj["layers"].begin(); it != tj["layers"].end(); ++it) {
            validLayers.insert(it.key());
        }
        // Every forest floor variantGroup must have at least 6 scans
        for (auto git = tj["variantGroups"].begin(); git != tj["variantGroups"].end(); ++git) {
            PROCGEN_REQUIRE(git.value()["layers"].size() >= 6);
            for (const auto& ly : git.value()["layers"]) {
                PROCGEN_REQUIRE(validLayers.count(ly.get<std::string>()) == 1);
            }
        }
    }

    // Validate every rule-referenced floor surface layer exists in forest_textures.json
    for (size_t s = 0; s < colony::forest::kFloorSurfaceCount; ++s) {
        PROCGEN_REQUIRE(rules.floorGroups[s].layers.size() >= 6);
        for (const std::string& layerName : rules.floorGroups[s].layers) {
            PROCGEN_REQUIRE(validLayers.count(layerName) == 1);
        }
    }

    // Generate across all scenarios and validate every emitted plant and prop ID
    const std::vector<std::string> scenarios = {"rainforest_gap", "mangrove_coast", "cloud_forest_range",
                                                "bamboo_river"};
    for (const std::string& sc : scenarios) {
        const auto mapIn = colony::forest::makeScenarioMap(sc, 128, 128, 77);
        const auto res = colony::forest::generateForest(mapIn, rules);
        PROCGEN_REQUIRE(res.stats.totalPlants > 0);
        PROCGEN_REQUIRE(res.stats.totalProps > 0);
        for (const auto& p : res.simPlants) {
            PROCGEN_REQUIRE(p.plantId < rules.plantSpecs.size());
            PROCGEN_REQUIRE(validPlants.count(rules.plantSpecs[p.plantId].defName) == 1);
        }
        for (const auto& ch : res.chunks) {
            for (const auto& pr : ch.pieces) {
                PROCGEN_REQUIRE(pr.kind < rules.propCatalog.size());
                PROCGEN_REQUIRE(validProps.count(rules.propCatalog[pr.kind].kind) == 1);
            }
        }
    }
}

TEST_CASE("Forest: Support & No Overlaps: grounded plants, supported attachments, non-overlapping trunks") {
    const auto rules = loadTestRules();
    const std::vector<std::string> scenarios = {"rainforest_gap", "mangrove_coast", "cloud_forest_range",
                                                "bamboo_river"};

    for (const std::string& sc : scenarios) {
        const auto mapIn = colony::forest::makeScenarioMap(sc, 128, 128, 42);
        const auto res = colony::forest::generateForest(mapIn, rules);

        // 1. Every sim plant sits on terrain surface; trees never overlap each other
        std::vector<const colony::forest::SimPlantInstance*> trees;
        for (const auto& p : res.simPlants) {
            const float gz = testSampleHeight(mapIn, p.x, p.y);
            PROCGEN_REQUIRE(std::fabs(p.z - gz) <= 0.03f);
            if (p.isTree) {
                trees.push_back(&p);
            }
        }
        for (size_t i = 0; i < trees.size(); ++i) {
            for (size_t j = i + 1; j < trees.size(); ++j) {
                const float dx = trees[i]->x - trees[j]->x;
                const float dy = trees[i]->y - trees[j]->y;
                const float d = std::sqrt(dx * dx + dy * dy);
                PROCGEN_REQUIRE(d >= trees[i]->trunkRadius + trees[j]->trunkRadius);
            }
        }

        // 2. Every dressing piece is properly supported (never floating, never deeply sunk)
        for (const auto& ch : res.chunks) {
            for (const auto& pr : ch.pieces) {
                const auto& meta = rules.propCatalog[pr.kind];
                const float gz = testSampleHeight(mapIn, pr.x, pr.y);
                const float hM = meta.sizeZ * pr.sz;

                if (pr.attach == colony::forest::AttachMode::Ground ||
                    pr.attach == colony::forest::AttachMode::TrunkBase) {
                    // Bottom sits at or slightly below ground (embedded on slope), never floating > 0.05 m above ground
                    PROCGEN_REQUIRE(pr.z <= gz + 0.05f);
                    // Top must always emerge above local terrain surface (never completely buried)
                    PROCGEN_REQUIRE(pr.z + hM >= gz - 0.02f);
                } else if (pr.attach == colony::forest::AttachMode::TrunkSide) {
                    PROCGEN_REQUIRE(pr.parentTree >= 0);
                    PROCGEN_REQUIRE(static_cast<size_t>(pr.parentTree) < res.simPlants.size());
                    const auto& parent = res.simPlants[static_cast<size_t>(pr.parentTree)];
                    PROCGEN_REQUIRE(parent.isTree);
                    const float dx = pr.x - parent.x;
                    const float dy = pr.y - parent.y;
                    const float radial = std::sqrt(dx * dx + dy * dy);
                    PROCGEN_REQUIRE(radial <= parent.trunkRadius + 0.25f);
                    PROCGEN_REQUIRE(pr.z >= parent.z);
                    PROCGEN_REQUIRE(pr.z <= parent.z + parent.trunkHeight + 0.25f);
                } else if (pr.attach == colony::forest::AttachMode::CanopyHang) {
                    PROCGEN_REQUIRE(pr.parentTree >= 0);
                    PROCGEN_REQUIRE(static_cast<size_t>(pr.parentTree) < res.simPlants.size());
                    const auto& parent = res.simPlants[static_cast<size_t>(pr.parentTree)];
                    PROCGEN_REQUIRE(parent.isTree);
                    // Bottom above ground, top anchored inside canopy height
                    PROCGEN_REQUIRE(pr.z >= gz + 0.10f);
                    PROCGEN_REQUIRE(pr.z + hM <= parent.z + parent.trunkHeight + parent.crownHeight + 0.5f);
                } else if (pr.attach == colony::forest::AttachMode::LogTop) {
                    PROCGEN_REQUIRE(pr.z >= gz - 0.05f);
                    PROCGEN_REQUIRE(pr.z <= gz + 2.5f);
                }
            }
        }
    }
}

TEST_CASE("Forest: Clearances & Walkability: paths and footprints stay clear and connected") {
    const auto rules = loadTestRules();
    const auto mapIn = colony::forest::makeScenarioMap("full_1km", 256, 256, 2026);
    const auto res = colony::forest::generateForest(mapIn, rules);

    const int w = mapIn.width;
    const int h = mapIn.height;

    // 1. Zero plants on path or footprint cells; zero trees within clearance radius
    std::vector<uint8_t> treeCell(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    for (const auto& p : res.simPlants) {
        const size_t idx = static_cast<size_t>(p.cellY) * static_cast<size_t>(w) + static_cast<size_t>(p.cellX);
        PROCGEN_REQUIRE(mapIn.pathMask[idx] == 0);
        PROCGEN_REQUIRE(mapIn.footprintMask[idx] == 0);
        if (p.isTree) {
            treeCell[idx] = 1;
            // Verify surrounding 1 m cells are not path/footprint
            for (int oy = -1; oy <= 1; ++oy) {
                for (int ox = -1; ox <= 1; ++ox) {
                    const int nx = std::clamp(p.cellX + ox, 0, w - 1);
                    const int ny = std::clamp(p.cellY + oy, 0, h - 1);
                    const size_t nIdx = static_cast<size_t>(ny) * static_cast<size_t>(w) + static_cast<size_t>(nx);
                    PROCGEN_REQUIRE(mapIn.pathMask[nIdx] == 0);
                    PROCGEN_REQUIRE(mapIn.footprintMask[nIdx] == 0);
                }
            }
        }
    }

    // 2. Zero props on path or footprint cells
    for (const auto& ch : res.chunks) {
        for (const auto& pr : ch.pieces) {
            const int ix = std::clamp(static_cast<int>(pr.x), 0, w - 1);
            const int iy = std::clamp(static_cast<int>(pr.y), 0, h - 1);
            const size_t idx = static_cast<size_t>(iy) * static_cast<size_t>(w) + static_cast<size_t>(ix);
            PROCGEN_REQUIRE(mapIn.pathMask[idx] == 0);
            PROCGEN_REQUIRE(mapIn.footprintMask[idx] == 0);
        }
    }

    // 3. Tree density never exceeds RimWorld walkable cap
    PROCGEN_REQUIRE(res.stats.treeShare <= rules.maxMapTreeShare + 0.001f);

    // 4. BFS walkability across the east-west road stays 100% connected
    int startX = -1, startY = -1, goalX = -1, goalY = -1;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t idx = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (mapIn.pathMask[idx] != 0) {
                if (startX < 0 || x < startX) {
                    startX = x;
                    startY = y;
                }
                if (x > goalX) {
                    goalX = x;
                    goalY = y;
                }
            }
        }
    }
    PROCGEN_REQUIRE(startX >= 0);
    PROCGEN_REQUIRE(goalX > startX + 100);

    std::vector<uint8_t> visited(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    std::queue<std::pair<int, int>> q;
    q.push({startX, startY});
    visited[static_cast<size_t>(startY) * static_cast<size_t>(w) + static_cast<size_t>(startX)] = 1;
    bool reached = false;
    constexpr int kDx[4] = {1, -1, 0, 0};
    constexpr int kDy[4] = {0, 0, 1, -1};
    while (!q.empty()) {
        const auto [cx, cy] = q.front();
        q.pop();
        if (cx == goalX && cy == goalY) {
            reached = true;
            break;
        }
        for (int d = 0; d < 4; ++d) {
            const int nx = cx + kDx[d];
            const int ny = cy + kDy[d];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
            const size_t nIdx = static_cast<size_t>(ny) * static_cast<size_t>(w) + static_cast<size_t>(nx);
            if (visited[nIdx] != 0) continue;
            const auto tk = mapIn.terrain[nIdx];
            if (tk == colony::forest::TerrainKind::Water || tk == colony::forest::TerrainKind::Rock ||
                treeCell[nIdx] != 0) {
                continue;
            }
            visited[nIdx] = 1;
            q.push({nx, ny});
        }
    }
    PROCGEN_REQUIRE(reached);
}

TEST_CASE("Forest: Stand Ecology: mangrove, palm coast, cloud-forest, pine ridge, bamboo, gaps, and edges") {
    const auto rules = loadTestRules();

    // 1. Mangrove & Palm coast
    {
        const auto mapIn = colony::forest::makeScenarioMap("mangrove_coast", 128, 128, 11);
        const auto res = colony::forest::generateForest(mapIn, rules);
        size_t mangroves = 0, palmsCoast = 0;
        for (const auto& p : res.simPlants) {
            if (p.plantId == rules.plantMangrove) {
                PROCGEN_REQUIRE(p.stand == colony::forest::StandKind::MangroveSwamp);
                ++mangroves;
            }
            if (p.plantId == rules.plantPalm && p.stand == colony::forest::StandKind::PalmCoast) {
                ++palmsCoast;
            }
        }
        PROCGEN_REQUIRE(mangroves > 15);
        PROCGEN_REQUIRE(palmsCoast > 10);
        PROCGEN_REQUIRE(res.stats.propsByGroup[static_cast<size_t>(colony::forest::PropGroup::MangroveRoot)] > 40);
    }

    // 2. Cloud-forest & Range pine ridge
    {
        const auto mapIn = colony::forest::makeScenarioMap("cloud_forest_range", 128, 128, 22);
        const auto res = colony::forest::generateForest(mapIn, rules);
        size_t cloudLaurels = 0, ridgePines = 0, pineFloorCells = 0;
        for (const auto& p : res.simPlants) {
            if (p.plantId == rules.plantCloudLaurel && p.stand == colony::forest::StandKind::CloudForest) {
                ++cloudLaurels;
            }
            if (p.plantId == rules.plantPine && p.stand == colony::forest::StandKind::RangePineRidge) {
                ++ridgePines;
            }
        }
        for (auto f : res.floorGrid) {
            if (f == colony::forest::FloorSurface::PineNeedles) ++pineFloorCells;
        }
        PROCGEN_REQUIRE(cloudLaurels > 20);
        PROCGEN_REQUIRE(ridgePines > 10);
        PROCGEN_REQUIRE(pineFloorCells > 100);
        PROCGEN_REQUIRE(res.stats.propsByGroup[static_cast<size_t>(colony::forest::PropGroup::Epiphyte)] > 25);
        PROCGEN_REQUIRE(res.stats.propsByGroup[static_cast<size_t>(colony::forest::PropGroup::BracketFungi)] > 15);
    }

    // 3. Bamboo & River gallery
    {
        const auto mapIn = colony::forest::makeScenarioMap("bamboo_river", 160, 160, 33);
        const auto res = colony::forest::generateForest(mapIn, rules);
        size_t bambooInGrove = 0, willowRiver = 0;
        for (const auto& p : res.simPlants) {
            if (p.plantId == rules.plantBamboo && p.stand == colony::forest::StandKind::BambooGrove) {
                ++bambooInGrove;
            }
            if (rules.plantSpecs[p.plantId].defName == "Plant_TreeWillow" &&
                p.stand == colony::forest::StandKind::RiverGallery) {
                ++willowRiver;
            }
        }
        PROCGEN_REQUIRE(bambooInGrove > 20);
        PROCGEN_REQUIRE(willowRiver > 15);
        PROCGEN_REQUIRE(res.stats.propsByGroup[static_cast<size_t>(colony::forest::PropGroup::BambooDebris)] > 10);
    }

    // 4. Rainforest treefall gaps, emergent kapoks, buttresses, lianas, and edge thickets
    {
        const auto mapIn = colony::forest::makeScenarioMap("rainforest_gap", 192, 192, 42);
        const auto res = colony::forest::generateForest(mapIn, rules);
        PROCGEN_REQUIRE(res.stats.plantsByLayer[static_cast<size_t>(colony::forest::ForestLayer::Emergent)] > 5);
        PROCGEN_REQUIRE(res.stats.totalGaps > 2);
        PROCGEN_REQUIRE(res.stats.propsByGroup[static_cast<size_t>(colony::forest::PropGroup::ButtressRoot)] > 20);
        PROCGEN_REQUIRE(res.stats.propsByGroup[static_cast<size_t>(colony::forest::PropGroup::LianaVine)] > 20);

        // Forest edge understory density must exceed clearing understory density
        size_t edgeCells = res.stats.cellsByStand[static_cast<size_t>(colony::forest::StandKind::ForestEdge)];
        size_t clearCells = res.stats.cellsByStand[static_cast<size_t>(colony::forest::StandKind::Clearing)];
        size_t edgeUs = 0, clearUs = 0;
        for (const auto& p : res.simPlants) {
            if (p.layer == colony::forest::ForestLayer::Understory) {
                if (p.stand == colony::forest::StandKind::ForestEdge) ++edgeUs;
                if (p.stand == colony::forest::StandKind::Clearing) ++clearUs;
            }
        }
        PROCGEN_REQUIRE(edgeCells > 100);
        PROCGEN_REQUIRE(clearCells > 100);
        const double edgeRate = static_cast<double>(edgeUs) / static_cast<double>(edgeCells);
        const double clearRate = static_cast<double>(clearUs) / static_cast<double>(clearCells);
        PROCGEN_REQUIRE(edgeRate > clearRate * 1.5);
    }
}

TEST_CASE("Forest: Variety & 1 km Budget (< 400 ms): 1024x1024 dressed fast with no single variant > 25%") {
    const auto rules = loadTestRules();
    const auto map1km = colony::forest::makeScenarioMap("full_1km", 1024, 1024, 6650);
    const auto res = colony::forest::generateForest(map1km, rules);

    std::printf("\n=== 1 KM (1024x1024) BENCHMARK ===\n");
    std::printf("Total time: %.1f ms (budget < 400.0 ms)\n", res.stats.totalMs);
    std::printf("  Pass 1 (Site/Ecology):  %.1f ms\n", res.stats.passMs[0]);
    std::printf("  Pass 2 (Treefall Gaps): %.1f ms\n", res.stats.passMs[1]);
    std::printf("  Pass 3 (Canopy Trees):  %.1f ms\n", res.stats.passMs[2]);
    std::printf("  Pass 4 (Under/Ground):  %.1f ms\n", res.stats.passMs[3]);
    std::printf("  Pass 5 (Dressing):      %.1f ms\n", res.stats.passMs[4]);
    std::printf("  Pass 6 (Floor Surface): %.1f ms\n", res.stats.passMs[5]);
    std::printf("Sim plants: %zu (Emergent=%zu, Canopy=%zu, SubCanopy=%zu, Understory=%zu, Ground=%zu)\n",
                res.stats.totalPlants, res.stats.plantsByLayer[0], res.stats.plantsByLayer[1],
                res.stats.plantsByLayer[2], res.stats.plantsByLayer[3], res.stats.plantsByLayer[4]);
    std::printf("Trees: %zu (treeShare=%.3f <= %.3f) | Treefall gaps: %zu | Cosmetic props: %zu\n",
                res.stats.totalTrees, res.stats.treeShare, rules.maxMapTreeShare, res.stats.totalGaps,
                res.stats.totalProps);
    std::printf("Props by group:\n");
    for (size_t g = 0; g < colony::forest::kPropGroupCount; ++g) {
        std::printf("  %-18s: %zu\n", colony::forest::propGroupName(static_cast<colony::forest::PropGroup>(g)),
                    res.stats.propsByGroup[g]);
    }
    std::printf("Stands (cells):\n");
    for (size_t s = 0; s < colony::forest::kStandCount; ++s) {
        std::printf("  %-18s: %zu\n", colony::forest::standKindName(static_cast<colony::forest::StandKind>(s)),
                    res.stats.cellsByStand[s]);
    }

    // 1. Strict < 400 ms performance budget!
    PROCGEN_REQUIRE(res.stats.totalMs < 400.0);
    PROCGEN_REQUIRE(res.stats.totalPlants > 100000);
    PROCGEN_REQUIRE(res.stats.totalProps > 50000);
    PROCGEN_REQUIRE(res.stats.totalGaps > 50);

    // 2. Floor surface texture variety: sample 1024x1024 on stride 4 and verify no single variant > 25% per group
    std::array<std::array<size_t, colony::forest::kMaxSurfaceVariants>, colony::forest::kFloorSurfaceCount> surfDom{};
    std::array<size_t, colony::forest::kFloorSurfaceCount> surfTotals{};
    for (int y = 0; y < 1024; y += 4) {
        for (int x = 0; x < 1024; x += 4) {
            const size_t idx = static_cast<size_t>(y) * 1024 + static_cast<size_t>(x);
            const size_t fIdx = static_cast<size_t>(res.floorGrid[idx]);
            const auto blend = res.floorSurfaceBlend(rules, x, y);
            PROCGEN_REQUIRE(blend.count >= 6);
            ++surfDom[fIdx][blend.dominant()];
            ++surfTotals[fIdx];
        }
    }
    for (size_t f = 0; f < colony::forest::kFloorSurfaceCount; ++f) {
        if (surfTotals[f] < 400) continue;
        size_t maxV = 0;
        for (size_t v = 0; v < colony::forest::kMaxSurfaceVariants; ++v) {
            maxV = std::max(maxV, surfDom[f][v]);
        }
        const double maxShare = static_cast<double>(maxV) / static_cast<double>(surfTotals[f]);
        std::printf("  FloorSurface %-20s samples=%zu maxVariantShare=%.1f%%\n",
                    colony::forest::floorSurfaceName(static_cast<colony::forest::FloorSurface>(f)), surfTotals[f],
                    maxShare * 100.0);
        PROCGEN_REQUIRE(maxShare <= 0.25);
    }

    // 3. Prop kind variety: no single prop kind exceeds 25% of all emitted props
    std::vector<size_t> propCounts(rules.propCatalog.size(), 0);
    for (const auto& ch : res.chunks) {
        for (const auto& pr : ch.pieces) {
            ++propCounts[pr.kind];
        }
    }
    const size_t maxPropCount = *std::max_element(propCounts.begin(), propCounts.end());
    const double maxPropShare = static_cast<double>(maxPropCount) / static_cast<double>(res.stats.totalProps);
    std::printf("  Max single prop kind share: %.2f%%\n", maxPropShare * 100.0);
    PROCGEN_REQUIRE(maxPropShare <= 0.25);

    // 4. Plant def variety: no single plant def exceeds 25% of all emitted sim plants
    std::vector<size_t> plantCounts(rules.plantSpecs.size(), 0);
    for (const auto& p : res.simPlants) {
        ++plantCounts[p.plantId];
    }
    const size_t maxPlantCount = *std::max_element(plantCounts.begin(), plantCounts.end());
    const double maxPlantShare = static_cast<double>(maxPlantCount) / static_cast<double>(res.stats.totalPlants);
    std::printf("  Max single plant def share: %.2f%%\n", maxPlantShare * 100.0);
    PROCGEN_REQUIRE(maxPlantShare <= 0.25);
}

TEST_CASE("Forest: Mountain shape: trees get shorter with height, lean downwind and stop at the tree line") {
    const auto rules = loadTestRules();
    auto mapIn = colony::forest::makeScenarioMap("cloud_forest_range", 192, 192, 7);
    // A plain ramp, so height is the only thing that changes.
    for (int y = 0; y < mapIn.height; ++y) {
        for (int x = 0; x < mapIn.width; ++x) {
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(mapIn.width) + static_cast<size_t>(x);
            mapIn.elevation[i] = rules.cloudForestMinAltM +
                                 (rules.treeLineAltM + 4.0f - rules.cloudForestMinAltM) * static_cast<float>(x) / 191.0f;
        }
    }
    const auto res = colony::forest::generateForest(mapIn, rules);
    double low = 0.0, high = 0.0, downwind = 0.0;
    int nLow = 0, nHigh = 0, above = 0, leaning = 0;
    const float mid = (rules.cloudForestMinAltM + rules.treeLineAltM) * 0.5f;
    for (const auto& p : res.simPlants) {
        if (!p.isTree) continue;
        if (p.z > rules.treeLineAltM + 0.5f) ++above;
        if (p.stand != colony::forest::StandKind::CloudForest || p.growth < 0.6f) continue;
        (p.z < mid ? low : high) += p.trunkHeight + p.crownHeight;
        ++(p.z < mid ? nLow : nHigh);
        if (p.leanDeg > 3.0f) {
            const float yaw = p.yawDeg * 3.14159265f / 180.0f;
            downwind += std::sin(yaw) * rules.windDirX - std::cos(yaw) * rules.windDirY;
            ++leaning;
        }
    }
    std::printf("Cloud forest: %.1f m low, %.1f m high, %d leaning, %d trees above the tree line\n",
                low / std::max(1, nLow), high / std::max(1, nHigh), leaning, above);
    PROCGEN_REQUIRE(nLow > 20);
    PROCGEN_REQUIRE(nHigh > 20);
    CHECK(high / nHigh < 0.85 * low / nLow);
    CHECK(leaning > 20);
    CHECK(downwind / std::max(1, leaning) > 0.5);
    CHECK(above == 0);
}

TEST_CASE("Forest: Forests stay walkable: trunks block only a small share of every stand") {
    const auto rules = loadTestRules();
    std::printf("Trunk-blocked cells per stand (RimWorld plant density: rainforest 0.90, about 1 cell in 8 a tree):\n");
    for (const char* name : {"rainforest_gap", "mangrove_coast", "cloud_forest_range", "bamboo_river"}) {
        const auto res = colony::forest::generateForest(colony::forest::makeScenarioMap(name, 192, 192, 42), rules);
        for (size_t s = 0; s < colony::forest::kStandCount; ++s) {
            if (res.stats.cellsByStand[s] < 200) continue;
            const float share = res.stats.blockedShare(static_cast<colony::forest::StandKind>(s));
            std::printf("  %-20s stand %2zu  %.3f\n", name, s, static_cast<double>(share));
            CHECK(share < 0.35f);
        }
    }
}

TEST_CASE("Forest: Mangroves stand in roots and reeds, not in shade plants") {
    const auto rules = loadTestRules();
    const auto mapIn = colony::forest::makeScenarioMap("mangrove_coast", 160, 160, 42);
    const auto res = colony::forest::generateForest(mapIn, rules);
    for (const auto& c : res.chunks) {
        for (const auto& p : c.pieces) {
            if (p.group != colony::forest::PropGroup::UnderstoryAccent) continue;
            const size_t i = static_cast<size_t>(p.y) * 160 + static_cast<size_t>(p.x);
            CHECK(res.standGrid[i] != colony::forest::StandKind::MangroveSwamp);
        }
    }
}
