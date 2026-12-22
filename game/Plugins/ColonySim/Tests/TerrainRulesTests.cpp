#include "ColonySim/Defs.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/TerrainDress.h"
#include "ColonySim/TerrainRules.h"

#include <doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <numbers>
#include <set>
#include <string>
#include <vector>

using namespace colony;

namespace {

constexpr size_t kTerrainRulesKindCount = 90;

struct TerrainRulesBounds {
    float minX;
    float maxX;
    float minY;
    float maxY;
    float minZ;
    float maxZ;
};

constexpr std::array<TerrainRulesBounds, kTerrainRulesKindCount> kTerrainRulesBounds = {{
    {-0.5f, 0.5f, -0.0212f, 0.9f, 0.0f, 1.0f},             // 0: Cliff_Face_1m_A
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 1.0f},                 // 1: Cliff_Face_1m_B
    {-0.5f, 0.5f, -0.0205f, 0.9f, 0.0f, 4.0f},             // 2: Cliff_Face_4m_A
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 4.0f},                 // 3: Cliff_Face_4m_B
    {-0.5f, 0.5f, -0.0389f, 0.9f, 0.0f, 4.0f},             // 4: Cliff_Face_4m_C
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 8.0f},                 // 5: Cliff_Face_8m
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 4.0f},                 // 6: Cliff_Corner_Outer
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 4.0f},                 // 7: Cliff_Corner_Inner
    {-0.5f, 0.5f, -0.0462f, 0.9f, 0.0f, 1.2f},             // 8: Cliff_Foot_A
    {-0.5f, 0.5f, -0.0445f, 0.9f, 0.0f, 1.2f},             // 9: Cliff_Foot_B
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 0.8f},                 // 10: Cliff_Lip_A
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 0.8f},                 // 11: Cliff_Lip_B
    {-0.215f, 0.215f, -0.1745f, 0.1745f, 0.0f, 0.315f},    // 12: Rock_Boulder_S
    {-0.3725f, 0.3725f, -0.315f, 0.315f, 0.0f, 0.59f},     // 13: Rock_Boulder_M
    {-0.484f, 0.484f, -0.4135f, 0.4135f, 0.0f, 1.325f},    // 14: Rock_Boulder_L
    {-2.0f, 2.0f, 0.0f, 1.26f, -0.58f, 1.0251f},           // 15: Fall_Lip_A
    {-2.0f, 2.0f, 0.0f, 1.26f, -0.58f, 0.9247f},           // 16: Fall_Lip_B
    {-1.0f, 1.0f, 0.0f, 0.84f, 0.0f, 4.0f},                // 17: Fall_Face_A
    {-1.0f, 1.0f, 0.0f, 0.84f, 0.0f, 4.0f},                // 18: Fall_Face_B
    {-0.465f, 0.465f, -0.41f, 0.41f, -0.3446f, 0.4045f},   // 19: Pool_Rim_A
    {-0.485f, 0.485f, -0.38f, 0.38f, -0.2006f, 0.3379f},   // 20: Pool_Rim_B
    {-0.395f, 0.395f, -0.455f, 0.455f, -0.2931f, 0.4351f}, // 21: Pool_Rim_C
    {-5.0f, 5.0f, -5.0f, 5.0f, -2.2f, 0.0f},               // 22: Pool_Bed
    {-0.603f, 0.603f, -0.492f, 0.492f, -0.011f, 0.518f},   // 23: rock_moss_set_02_rock08
    {-0.636f, 0.636f, -0.915f, 0.915f, -0.074f, 0.930f},   // 24: boulder_01
    {-0.275f, 0.275f, -0.275f, 0.275f, 0.0f, 0.38f},       // 25: SM_BostonFern_01
    {-0.25f, 0.25f, -0.25f, 0.25f, 0.0f, 0.34f},           // 26: SM_SilverLadyFern_01
    {-0.24f, 0.24f, -0.22f, 0.22f, 0.0f, 0.12f},           // 27: SM_CustomMoss_01
    {-0.0725f, 0.0725f, -0.037f, 0.037f, 0.0f, 0.033f},    // 28: Scree_Stone_A
    {-0.0735f, 0.0735f, -0.0445f, 0.0445f, 0.0f, 0.072f},  // 29: Scree_Stone_B
    {-0.160f, 0.160f, -0.0845f, 0.0845f, 0.0f, 0.144f},    // 30: Ridge_Rock_A
    {-0.2775f, 0.2775f, -0.918f, 0.918f, 0.0f, 0.178f},    // 31: Tree_Root_A
    {-1.5255f, 1.5255f, -0.139f, 0.139f, 0.0f, 0.290f},    // 32: Fallen_Log_A
    {-2.0195f, 2.0195f, -1.874f, 1.874f, 0.0f, 1.331f},    // 33: Rock_Cluster_A
    {-1.114f, 1.124f, -1.668f, 1.701f, -0.657f, 0.816f},   // 34: rock_moss_set_01_rock01
    {-1.273f, 1.382f, -1.619f, 1.644f, -0.466f, 0.796f},   // 35: rock_moss_set_01_rock02
    {-1.018f, 1.091f, -1.056f, 1.024f, -0.411f, 0.689f},   // 36: rock_moss_set_01_rock03
    {-0.950f, 1.177f, -1.077f, 0.887f, -0.661f, 1.107f},   // 37: rock_moss_set_01_rock04
    {-0.861f, 0.957f, -1.648f, 1.351f, -0.573f, 0.633f},   // 38: rock_moss_set_01_rock05
    {-1.201f, 0.925f, -1.277f, 1.480f, -0.528f, 0.734f},   // 39: rock_moss_set_01_rock06
    {-1.314f, 1.179f, -0.888f, 0.902f, -0.470f, 0.627f},   // 40: rock_moss_set_02_rock07
    {-0.778f, 0.851f, -0.485f, 0.526f, -0.038f, 0.572f},   // 41: rock_moss_set_02_rock09
    {-1.064f, 1.139f, -0.767f, 0.785f, -0.024f, 0.744f},   // 42: rock_moss_set_02_rock10
    {-0.986f, 0.968f, -0.575f, 0.954f, -0.257f, 1.053f},   // 43: rock_moss_set_02_rock11
    {-0.758f, 0.822f, -0.717f, 0.726f, -0.032f, 0.704f},   // 44: rock_moss_set_02_rock12
    {-1.085f, 1.007f, -0.004f, 1.134f, -0.659f, 0.597f},   // 45: rock_moss_set_02_rock13
    {-1.266f, 1.266f, -0.617f, 0.617f, -0.059f, 0.824f},   // 46: Boulder_Crag_A
    {-1.204f, 1.204f, -1.533f, 1.533f, -0.015f, 1.458f},   // 47: Boulder_Crag_B
    {-1.261f, 1.261f, -1.248f, 1.248f, -0.029f, 1.871f},   // 48: Boulder_Crag_C
    {-0.682f, 0.682f, -0.374f, 0.374f, -0.010f, 0.528f},   // 49: Boulder_Crag_D
    {-0.338f, 0.338f, -0.606f, 0.606f, -0.018f, 0.634f},   // 50: Boulder_Crag_E
    {-1.356f, 1.356f, -1.064f, 1.064f, -0.140f, 2.332f},   // 51: Rock_Cluster_B
    {-2.477f, 2.477f, -1.914f, 1.914f, -0.034f, 3.530f},   // 52: Rock_Cluster_C
    {-2.314f, 2.314f, -1.942f, 1.942f, -0.104f, 0.431f},   // 53: Flat_Slab_A
    {-4.982f, 4.982f, -5.751f, 5.751f, -0.064f, 0.782f},   // 54: Flat_Slab_B
    {-0.182f, 0.182f, -0.276f, 0.276f, -0.002f, 0.250f},   // 55: Flat_Slab_C
    {-0.056f, 0.056f, -0.043f, 0.043f, -0.002f, 0.056f},   // 56: Scree_Stone_C
    {-0.060f, 0.060f, -0.087f, 0.087f, -0.004f, 0.050f},   // 57: Scree_Stone_D
    {-0.036f, 0.036f, -0.041f, 0.041f, -0.002f, 0.071f},   // 58: Scree_Stone_E
    {-0.114f, 0.114f, -0.109f, 0.109f, -0.001f, 0.151f},   // 59: Scree_Pile_A
    {-0.123f, 0.123f, -0.126f, 0.126f, -0.006f, 0.196f},   // 60: Scree_Pile_B
    {-0.043f, 0.043f, -0.046f, 0.046f, -0.001f, 0.054f},   // 61: Pebble_Cluster_A
    {-0.049f, 0.049f, -0.037f, 0.037f, -0.012f, 0.048f},   // 62: Pebble_Cluster_B
    {-0.076f, 0.076f, -0.041f, 0.041f, -0.002f, 0.082f},   // 63: Pebble_Cluster_C
    {-0.106f, 0.106f, -0.056f, 0.056f, -0.003f, 0.072f},   // 64: Pebble_Cluster_D
    {-2.026f, 2.026f, -0.528f, 0.528f, -0.328f, 0.727f},   // 65: Fallen_Log_B
    {-0.713f, 0.713f, -0.795f, 0.795f, -0.193f, 0.380f},   // 66: Tree_Stump_A
    {-0.761f, 0.761f, -0.697f, 0.697f, -0.233f, 0.289f},   // 67: Tree_Stump_B
    {-0.870f, 0.870f, -0.413f, 0.413f, -0.022f, 0.122f},   // 68: Tree_Root_B
    {-0.165f, 0.165f, -0.625f, 0.625f, -0.026f, 0.113f},   // 69: Tree_Root_C
    {-0.076f, 0.076f, -0.520f, 0.520f, -0.063f, 0.079f},   // 70: Fallen_Branch_A
    {-0.074f, 0.074f, -0.286f, 0.286f, -0.041f, 0.057f},   // 71: Fallen_Branch_B
    {-0.153f, 0.153f, -0.134f, 0.134f, 0.012f, 2.006f},    // 72: Dead_Tree_Snag_A
    {-2.062f, 2.062f, -1.342f, 1.342f, -0.045f, 1.464f},   // 73: Dead_Tree_Snag_B
    {-0.128f, 0.128f, -0.114f, 0.114f, 0.001f, 0.440f},    // 74: Driftwood_A
    {-0.144f, 0.144f, -0.101f, 0.101f, 0.002f, 0.528f},    // 75: Driftwood_B
    {-0.23f, 0.23f, -0.21f, 0.21f, 0.0f, 0.11f},           // 76: SM_CustomMoss_02
    {-0.26f, 0.26f, -0.23f, 0.23f, 0.0f, 0.13f},           // 77: SM_CustomMoss_03
    {-0.009f, 0.009f, -0.007f, 0.007f, 0.0f, 0.028f},      // 78: Moss_Mound_A
    {-0.26f, 0.26f, -0.26f, 0.26f, 0.0f, 0.36f},           // 79: SM_BostonFern_02
    {-0.24f, 0.24f, -0.24f, 0.24f, 0.0f, 0.33f},           // 80: SM_SilverLadyFern_02
    {-0.27f, 0.27f, -0.25f, 0.25f, 0.0f, 0.36f},           // 81: SM_Fern_01
    {-0.276f, 0.276f, -0.307f, 0.307f, -0.029f, 0.258f},   // 82: Fern_Clump_A
    {-0.29f, 0.29f, -0.27f, 0.27f, 0.0f, 0.42f},           // 83: SM_Taro_01
    {-0.26f, 0.26f, -0.24f, 0.24f, 0.0f, 0.40f},           // 84: SM_JungleGinger_01
    {-0.22f, 0.22f, -0.22f, 0.22f, 0.0f, 0.14f},           // 85: SM_KikuyuGrass_01
    {-0.060f, 0.060f, -0.060f, 0.060f, -0.003f, 0.154f},   // 86: Grass_Clump_A
    {-0.093f, 0.093f, -0.081f, 0.081f, -0.002f, 0.138f},   // 87: Grass_Clump_B
    {-0.23f, 0.23f, -0.22f, 0.22f, 0.0f, 0.12f},           // 88: SM_GroundCover_01
    {-0.21f, 0.21f, -0.20f, 0.20f, 0.0f, 0.06f}            // 89: SM_DeadLeaves_01
}};

const TerrainRules& terrainRulesTestData() {
    static const auto rules = [] {
        DefDatabase defs;
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, defs, errors);
        return TerrainRules::read(defs);
    }();
    return rules;
}

double terrainRulesFlat(const Map& m) {
    int dry = 0, flat = 0;
    for (int y = 0; y + 16 <= m.height(); y += 16) {
        for (int x = 0; x + 16 <= m.width(); x += 16) {
            float lo = m.groundHeight(x, y), hi = lo;
            bool water = false;
            for (int v = y; v < y + 16; ++v) {
                for (int u = x; u < x + 16; ++u) {
                    lo = std::min(lo, m.groundHeight(u, v));
                    hi = std::max(hi, m.groundHeight(u, v));
                    const auto t = m.terrain(u, v);
                    water |= t == Terrain::Water || t == Terrain::ShallowWater || t == Terrain::Marsh;
                }
            }
            if (!water) {
                ++dry;
                flat += hi - lo <= 1;
            }
        }
    }
    return 100.0 * flat / dry;
}

uint64_t terrainRulesHash(const TerrainDress& dress, const Map& map) {
    StateHasher h;
    for (int y = 0; y < dress.chunksY(); ++y) {
        for (int x = 0; x < dress.chunksX(); ++x) {
            for (const auto& p : dress.chunk(x, y)) {
                h.add(reinterpret_cast<const char*>(&p), sizeof(p));
            }
        }
    }
    for (int i = 0; i < map.width() * map.height(); ++i) {
        const auto v = dress.cover(map.cellAt(i));
        h.add(reinterpret_cast<const char*>(&v), sizeof(v));
        h.add(map.runoff(map.cellAt(i)));
    }
    return h.value();
}

float terrainRulesGrade(const Map& m, int x, int y) {
    return std::hypot(m.groundHeight(x + 1, y) - m.groundHeight(x - 1, y), m.groundHeight(x, y + 1) - m.groundHeight(x, y - 1)) / 2;
}

bool terrainRulesIsRock(const Map& m, int x, int y) {
    return m.onGround({x, y}) && m.terrain(x, y) == Terrain::Rock;
}

float terrainRulesRockCorner(const Map& m, int x, int y) {
    float total = 0.0f;
    int count = 0;
    for (int v : {y - 1, y}) {
        for (int u : {x - 1, x}) {
            if (terrainRulesIsRock(m, u, v)) {
                total += m.groundHeight(u, v) + m.rockHeight({u, v});
                ++count;
            }
        }
    }
    return count > 0 ? total / static_cast<float>(count) : 0.0f;
}

float terrainRulesQuadMin(float h00, float h10, float h01, float h11, float fx, float fy) {
    const float triA =
        fx >= fy ? h00 + (h10 - h00) * fx + (h11 - h10) * fy : h00 + (h11 - h01) * fx + (h01 - h00) * fy;
    const float triB = fx + fy <= 1.0f ? h00 + (h10 - h00) * fx + (h01 - h00) * fy
                                       : h11 + (h01 - h11) * (1.0f - fx) + (h10 - h11) * (1.0f - fy);
    return std::min(triA, triB);
}

float terrainRulesGroundMinAt(const Map& m, float x, float y) {
    const float cx = std::clamp(x, 0.0f, static_cast<float>(m.width() - 1));
    const float cy = std::clamp(y, 0.0f, static_cast<float>(m.height() - 1));
    const int x0 = static_cast<int>(cx);
    const int y0 = static_cast<int>(cy);
    const int x1 = std::min(x0 + 1, m.width() - 1);
    const int y1 = std::min(y0 + 1, m.height() - 1);
    return terrainRulesQuadMin(m.groundHeight(x0, y0), m.groundHeight(x1, y0), m.groundHeight(x0, y1), m.groundHeight(x1, y1),
                               cx - static_cast<float>(x0), cy - static_cast<float>(y0));
}

bool terrainRulesRockTopMinAt(const Map& m, float x, float y, float& outHeight) {
    if (x < 0.0f || y < 0.0f || x >= static_cast<float>(m.width()) || y >= static_cast<float>(m.height())) {
        return false;
    }
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    if (!terrainRulesIsRock(m, x0, y0)) {
        return false;
    }
    const float fx = std::clamp(x - static_cast<float>(x0), 0.0f, 1.0f);
    const float fy = std::clamp(y - static_cast<float>(y0), 0.0f, 1.0f);
    outHeight = terrainRulesQuadMin(terrainRulesRockCorner(m, x0, y0), terrainRulesRockCorner(m, x0 + 1, y0),
                                    terrainRulesRockCorner(m, x0, y0 + 1), terrainRulesRockCorner(m, x0 + 1, y0 + 1), fx, fy);
    return true;
}

void terrainRulesWorldPoint(const TerrainPiece& p, float lx, float ly, float lz, float& wx, float& wy, float& wz) {
    constexpr float kRad = std::numbers::pi_v<float> / 180.0f;
    float ux = lx * p.sx;
    if ((p.flags & 1u) != 0) {
        ux = -ux;
    }
    const float uy = ly * p.sy;
    const float uz = lz * p.sz;
    const float lr = p.leanDeg * kRad;
    const float csL = std::cos(lr);
    const float snL = std::sin(lr);
    const float ry = uy * csL - uz * snL;
    const float rz = uy * snL + uz * csL;
    const float yr = p.yawDeg * kRad;
    const float csY = std::cos(yr);
    const float snY = std::sin(yr);
    wx = p.x + ux * csY - ry * snY;
    wy = p.y + ux * snY + ry * csY;
    wz = p.z + rz;
}

float terrainRulesDistToFace(const Map& m, float wx, float wy, float maxSearchM, float faceGrade) {
    const int cx = static_cast<int>(std::floor(wx));
    const int cy = static_cast<int>(std::floor(wy));
    const int reach = static_cast<int>(std::ceil(maxSearchM)) + 1;
    float bestSq = (maxSearchM + 2.0f) * (maxSearchM + 2.0f);
    for (int ny = cy - reach; ny <= cy + reach; ++ny) {
        for (int nx = cx - reach; nx <= cx + reach; ++nx) {
            if (!m.onGround({nx, ny})) {
                continue;
            }
            if (!terrainRulesIsRock(m, nx, ny)) {
                const float dx = std::max({static_cast<float>(nx) - wx, 0.0f, wx - static_cast<float>(nx + 1)});
                const float dy = std::max({static_cast<float>(ny) - wy, 0.0f, wy - static_cast<float>(ny + 1)});
                bestSq = std::min(bestSq, dx * dx + dy * dy);
                continue;
            }
            const float topA = m.groundHeight(nx, ny) + m.rockHeight({nx, ny});
            if (terrainRulesIsRock(m, nx + 1, ny)) {
                const float topB = m.groundHeight(nx + 1, ny) + m.rockHeight({nx + 1, ny});
                if (std::abs(topA - topB) >= faceGrade) {
                    const float ex = wx - static_cast<float>(nx + 1);
                    const float ey = std::max({static_cast<float>(ny) - wy, 0.0f, wy - static_cast<float>(ny + 1)});
                    bestSq = std::min(bestSq, ex * ex + ey * ey);
                }
            }
            if (terrainRulesIsRock(m, nx, ny + 1)) {
                const float topB = m.groundHeight(nx, ny + 1) + m.rockHeight({nx, ny + 1});
                if (std::abs(topA - topB) >= faceGrade) {
                    const float ex = std::max({static_cast<float>(nx) - wx, 0.0f, wx - static_cast<float>(nx + 1)});
                    const float ey = wy - static_cast<float>(ny + 1);
                    bestSq = std::min(bestSq, ex * ex + ey * ey);
                }
            }
        }
    }
    return std::sqrt(bestSq);
}

// The rock kit alone, as on a map with no scanned cliffs: every wall gets kit columns.
const TerrainRules& terrainRulesKitOnly() {
    static const TerrainRules kit = [] {
        TerrainRules r = terrainRulesTestData();
        r.cliffs.on = false;
        r.names.resize(kTerrainRulesKindCount + 8);
        return r;
    }();
    return kit;
}

float terrainRulesFaceTop(const TerrainPiece& p) {
    const bool sill = p.kind == 15 || p.kind == 16;
    const float spanH = sill ? 0.58f : kTerrainRulesBounds[static_cast<size_t>(p.kind)].maxZ;
    const float height = spanH * p.sz * std::cos(p.leanDeg * std::numbers::pi_v<float> / 180.0f);
    return sill ? p.z : p.z + height;
}

bool terrainRulesSameFaceTransform(const TerrainPiece& a, const TerrainPiece& b) {
    return a.kind == b.kind && std::abs(a.yawDeg - b.yawDeg) < 0.01f && std::abs(a.sx - b.sx) < 0.005f;
}

} // namespace

TEST_CASE("Terrain rules: dry plots, unchanged plain and hill grades at 1 km") {
    using Clock = std::chrono::steady_clock;
    const auto& r = terrainRulesTestData();
    // Then 8 shore props (coast.props), and the scanned cliffs with their plants (CliffScans.json).
    CHECK(r.names.size() == kTerrainRulesKindCount + 8 + r.cliffs.scans.size() + r.cliffs.plants.size());
    for (uint64_t seed : {42, 7, 1}) {
        CAPTURE(seed);
        MapSettings settings{1024, 1024, seed};
        settings.mountains = mapMountainShare(0);
        const auto t0 = Clock::now();
        const Map before(settings);
        const auto t1 = Clock::now();
        settings.terrainRules = &r;
        const Map after(settings);
        const auto t2 = Clock::now();
        TerrainDress dress;
        dress.build(after, r, seed);
        const auto t3 = Clock::now();
        const auto ms = [](auto elapsed) { return std::chrono::duration<double, std::milli>(elapsed).count(); };
        const double a = terrainRulesFlat(before), b = terrainRulesFlat(after);
        MESSAGE(seed << " flat " << a << " -> " << b << " generation ms " << ms(t1 - t0) << " -> " << ms(t2 - t1) << " dressing ms "
                     << ms(t3 - t2));
        CHECK(b >= a - 1);
        CHECK(ms(t2 - t1) - ms(t1 - t0) < 4500);
        double dressing = ms(t3 - t2);
        // 1.6 s, or on a slow machine about three times what that machine takes for the plain map.
        const double limit = std::max(1600.0, 3.2 * ms(t1 - t0));
        if (dressing >= limit) {  // a busy machine: the time that counts is the undisturbed one
            const auto again = Clock::now();
            TerrainDress second;
            second.build(after, r, seed);
            dressing = std::min(dressing, ms(Clock::now() - again));
        }
        CHECK(dressing < limit);
        CHECK(before.waterfalls().size() == after.waterfalls().size());
        int changed = 0, plain = 0, ranges = 0;
        float steepBefore = 0, steepAfter = 0;
        double bareFlat = 0, bareSteep = 0;
        int flats = 0, slopes = 0;
        for (int y = 1; y < 1023; ++y) {
            for (int x = 1; x < 1023; ++x) {
                const CellPos c{x, y};
                if (before.groundHeight(c) != after.groundHeight(c)) {
                    ++changed;
                    plain += !before.hillGround(c);
                }
                ranges += before.rockHeight(c) != after.rockHeight(c);
                if (before.hillGround(c) && before.groundWalkable(c)) {
                    steepBefore = std::max(steepBefore, terrainRulesGrade(before, x, y));
                    steepAfter = std::max(steepAfter, terrainRulesGrade(after, x, y));
                }
                if (!after.groundWalkable(c)) {
                    continue;
                }
                const float grade = terrainRulesGrade(after, x, y);
                if (grade < 0.1f) {
                    bareFlat += dress.cover(c).bareRock;
                    ++flats;
                }
                if (grade > 0.45f) {
                    bareSteep += dress.cover(c).bareRock;
                    ++slopes;
                }
            }
        }
        CHECK(changed > 1000);
        CHECK(plain == 0);
        CHECK(ranges > 1000);
        CHECK(steepAfter <= steepBefore + 0.0001f);
        CHECK(bareSteep / slopes > bareFlat / flats);
    }
}

TEST_CASE("Terrain rules: small maps bypass shaping, cover and plant bias") {
    const auto& r = terrainRulesTestData();
    MapSettings s{191, 191, 42};
    const Map before(s);
    s.terrainRules = &r;
    const Map after(s);
    CHECK(before.contentHash() == after.contentHash());
    TerrainDress dress;
    dress.build(after, r, s.seed);
    CHECK(dress.habitat("Plant_Grass") == -1);
    CHECK(dress.chunk(0, 0).empty());
    CHECK(dress.cover({1, 1}) == CellCover{});
}

TEST_CASE("Terrain rules: generation, mining at a chunk seam, and a full rebuild agree") {
    const auto& r = terrainRulesTestData();
    MapSettings s{512, 512, 42};
    s.mountains = mapMountainShare(3);
    s.terrainRules = &r;
    Map m(s);
    const Map same(s);
    CHECK(m.contentHash() == same.contentHash());
    TerrainDress a, b;
    a.build(m, r, s.seed);
    b.build(same, r, s.seed);
    CHECK(terrainRulesHash(a, m) == terrainRulesHash(b, same));
    CellPos cut{};
    for (int x = 32; x < 512; x += 32) {
        for (int y = 1; y < 511; ++y) {
            if (m.terrain(x, y) == Terrain::Rock) {
                cut = {x, y};
            }
        }
    }
    CHECK(cut.x > 0);
    if (!cut.x) {
        return;
    }
    m.setTerrain(cut, Terrain::RoughStone);
    const auto start = std::chrono::steady_clock::now();
    a.refresh(m);
    const auto elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    a.refresh(m);
    const auto fullStart = std::chrono::steady_clock::now();
    b.build(m, r, s.seed);
    const auto full = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - fullStart).count();
    int rebuilt = 0;
    for (int y = 0; y < a.chunksY(); ++y) {
        for (int x = 0; x < a.chunksX(); ++x) {
            CHECK(a.chunk(x, y) == b.chunk(x, y));
            if (a.chunkVersion(x, y) > 1) {
                CHECK(a.chunkVersion(x, y) == 2);
                CHECK(std::abs(x - cut.x / 32) <= 1);
                CHECK(std::abs(y - cut.y / 32) <= 1);
                ++rebuilt;
            }
        }
    }
    CHECK(rebuilt >= 2);
    // 8 ms a chunk, or on a slow or busy machine a small part of what the whole map takes there.
    CHECK(elapsed < std::max(8.0 * rebuilt, full / 5));
    CHECK(terrainRulesHash(a, m) == terrainRulesHash(b, m));
}

TEST_CASE("Terrain rules: kit bounds, continuous courses, seam covers, and no identical adjacent faces") {
    const auto& r = terrainRulesKitOnly();
    MapSettings settings{512, 512, 7};
    settings.mountains = mapMountainShare(3);
    settings.terrainRules = &r;
    const Map m(settings);
    TerrainDress dress;
    dress.build(m, r, settings.seed);
    const CellPos dirs[] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
    std::map<int, std::vector<TerrainPiece>> columns;
    int clipping = 0, behind = 0, unsupported = 0;
    double shaded = 0, sunny = 0;
    int south = 0, north = 0;
    int diagonal = 0, tilted = 0, corners = 0, lips = 0, eight = 0, seamCovers = 0;
    for (int cy = 0; cy < dress.chunksY(); ++cy) {
        for (int cx = 0; cx < dress.chunksX(); ++cx) {
            for (const auto& p : dress.chunk(cx, cy)) {
                const int k = p.kind;
                CHECK(k >= 0);
                if (!(k >= 0)) {
                    continue;
                }
                CHECK(static_cast<size_t>(k) < kTerrainRulesKindCount);
                if (!(static_cast<size_t>(k) < kTerrainRulesKindCount)) {
                    continue;
                }
                const auto& b = kTerrainRulesBounds[static_cast<size_t>(k)];
                const int side = ((static_cast<int>(std::round(p.yawDeg / 90.0f)) % 4) + 4) % 4;
                const CellPos d = dirs[side];
                const float dx = static_cast<float>(d.x), dy = static_cast<float>(d.y);
                const CellPos c{static_cast<int>(p.x - dx * 0.25f), static_cast<int>(p.y - dy * 0.25f)};
                const bool face = k < 12 || (k >= 15 && k < 19);
                const bool seamCover = face && p.pad == 1;
                if (seamCover) {
                    ++seamCovers;
                } else if (face) {
                    columns[m.index(c) * 4 + side].push_back(p);
                    diagonal += std::abs(p.yawDeg - static_cast<float>(side * 90)) > 15;
                    tilted += std::abs(p.leanDeg) >= 1 && std::abs(p.leanDeg) <= 3;
                    corners += k == 6 || k == 7;
                    lips += k == 10 || k == 11;
                    eight += k == 5;
                    if (!side) {
                        shaded += p.moss;
                        ++south;
                    }
                    if (side == 2) {
                        sunny += p.moss;
                        ++north;
                    }
                }
                if (k == 13 || k == 14) {
                    const int x = static_cast<int>(p.x), y = static_cast<int>(p.y);
                    for (auto offset : dirs) {
                        const CellPos adjacent{x + offset.x, y + offset.y};
                        unsupported += m.onGround(adjacent) && m.terrain(adjacent) != Terrain::Rock;
                    }
                }
                float xlo = p.x, xhi = p.x, ylo = p.y, yhi = p.y;
                float topZ = p.z + p.sz * b.maxZ;
                for (float lz : {b.minZ, b.maxZ}) {
                    for (float ly : {b.minY, b.maxY}) {
                        for (float lx : {b.minX, b.maxX}) {
                            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                            terrainRulesWorldPoint(p, lx, ly, lz, wx, wy, wz);
                            xlo = std::min(xlo, wx);
                            xhi = std::max(xhi, wx);
                            ylo = std::min(ylo, wy);
                            yhi = std::max(yhi, wy);
                            if (lz == b.maxZ) {
                                topZ = std::max(topZ, wz);
                            }
                            if (face) {
                                behind += (wx - static_cast<float>(c.x) - 0.5f) * dx + (wy - static_cast<float>(c.y) - 0.5f) * dy > 0.5001f;
                            }
                        }
                    }
                }
                for (int y = static_cast<int>(std::floor(ylo + 0.0001f)); y < static_cast<int>(std::ceil(yhi - 0.0001f)); ++y) {
                    for (int x = static_cast<int>(std::floor(xlo + 0.0001f)); x < static_cast<int>(std::ceil(xhi - 0.0001f)); ++x) {
                        if (m.onGround({x, y}) && m.groundWalkable({x, y})) {
                            clipping += topZ > m.groundHeight(x, y) + 0.1501f;
                        }
                    }
                }
            }
        }
    }
    CHECK(diagonal > 0);
    CHECK(tilted > 0);
    CHECK(lips > 0);
    CHECK(corners > 0);
    CHECK(eight > 0);
    CHECK(seamCovers > 100);
    CHECK(behind == 0);
    CHECK(clipping == 0);
    CHECK(unsupported == 0);
    CHECK(shaded / south > sunny / north);
    int gaps = 0, repeats = 0, mixed = 0, identicalAdjacent = 0;
    for (int i = 0; i < m.width() * m.height(); ++i) {
        const auto c = m.cellAt(i);
        if (m.terrain(c) != Terrain::Rock) {
            continue;
        }
        for (int side = 0; side < 4; ++side) {
            const auto d = dirs[side];
            const CellPos n{c.x + d.x, c.y + d.y};
            if (!m.onGround(n) || m.terrain(n) == Terrain::Rock) {
                continue;
            }
            const auto& column = columns[4 * i + side];
            if (column.empty()) {
                ++gaps;
                continue;
            }
            const float groundN = m.groundHeight(n);
            const float top = m.groundHeight(c) + m.rockHeight(c);
            gaps += column.front().z > groundN + 0.0001f;
            float z = column.front().z;
            int last = -1;
            for (size_t idx = 0; idx < column.size(); ++idx) {
                const auto& p = column[idx];
                const bool sill = p.kind == 15 || p.kind == 16;
                const float spanH = sill ? 0.58f : kTerrainRulesBounds[static_cast<size_t>(p.kind)].maxZ;
                const float height = spanH * p.sz * std::cos(p.leanDeg * std::numbers::pi_v<float> / 180.0f);
                mixed += p.leanDeg != column.front().leanDeg;
                gaps += std::abs(p.z - (sill ? height : 0.0f) - z) > 0.0001f;
                z = p.z + (sill ? 0.0f : height);
                repeats += last == p.kind;
                if (idx > 0 && terrainRulesSameFaceTransform(column[idx - 1], p)) {
                    ++identicalAdjacent;
                }
                last = p.kind;
                mixed += p.flags != column.front().flags;
            }
            gaps += std::abs(z - top) > 0.0001f;

            // No two horizontally adjacent face pieces may share the same kit + yaw + scale.
            const CellPos right{c.x - d.y, c.y + d.x};
            if (m.onGround(right) && m.terrain(right) == Terrain::Rock) {
                const auto it = columns.find(4 * m.index(right) + side);
                if (it != columns.end()) {
                    for (const auto& a : column) {
                        const float aTop = terrainRulesFaceTop(a);
                        for (const auto& b : it->second) {
                            const float bTop = terrainRulesFaceTop(b);
                            if (a.z < bTop - 0.05f && b.z < aTop - 0.05f && terrainRulesSameFaceTransform(a, b)) {
                                ++identicalAdjacent;
                            }
                        }
                    }
                }
            }
        }
    }
    CHECK(gaps == 0);
    CHECK(repeats == 0);
    CHECK(mixed == 0);
    CHECK(identicalAdjacent == 0);
}

TEST_CASE("Terrain rules: every piece seated, boulders clear of cliff lips, no clipping, variety and budget at 1 km") {
    const auto& r = terrainRulesKitOnly();
    const CellPos dirs[] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
    constexpr float kMaxFloatM = 0.02f;
    CHECK(r.names.size() >= 83); // 23 rock kit + 60+ standalone prop kinds
    for (uint64_t seed : {42, 7, 1}) {
        CAPTURE(seed);
        MapSettings settings{1024, 1024, seed};
        settings.mountains = mapMountainShare(0);
        settings.terrainRules = &r;
        const Map m(settings);
        TerrainDress dress;
        dress.build(m, r, seed);

        std::map<int, std::vector<TerrainPiece>> columns;
        std::map<int, std::vector<TerrainPiece>> seamColumns;
        std::array<size_t, kTerrainRulesKindCount> kindCounts{};
        size_t totalPieces = 0;
        int floating = 0;
        int crossedEdge = 0;
        int tooCloseToLip = 0;
        int clipping = 0;
        int stackGaps = 0;

        for (int cy = 0; cy < dress.chunksY(); ++cy) {
            for (int cx = 0; cx < dress.chunksX(); ++cx) {
                for (const auto& p : dress.chunk(cx, cy)) {
                    ++totalPieces;
                    CHECK(p.kind < kTerrainRulesKindCount);
                    if (!(p.kind < kTerrainRulesKindCount)) {
                        continue;
                    }
                    ++kindCounts[static_cast<size_t>(p.kind)];
                    const int k = p.kind;
                    const auto& b = kTerrainRulesBounds[static_cast<size_t>(k)];
                    const bool face = k < 12 || (k >= 15 && k < 19);

                    // Walkable no-clipping rule for EVERY piece.
                    float xlo = p.x, xhi = p.x, ylo = p.y, yhi = p.y;
                    float topZ = p.z + p.sz * b.maxZ;
                    for (float lz : {b.minZ, b.maxZ}) {
                        for (float ly : {b.minY, b.maxY}) {
                            for (float lx : {b.minX, b.maxX}) {
                                float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                                terrainRulesWorldPoint(p, lx, ly, lz, wx, wy, wz);
                                xlo = std::min(xlo, wx);
                                xhi = std::max(xhi, wx);
                                ylo = std::min(ylo, wy);
                                yhi = std::max(yhi, wy);
                                if (lz == b.maxZ) {
                                    topZ = std::max(topZ, wz);
                                }
                            }
                        }
                    }
                    for (int y = static_cast<int>(std::floor(ylo + 0.0001f)); y < static_cast<int>(std::ceil(yhi - 0.0001f)); ++y) {
                        for (int x = static_cast<int>(std::floor(xlo + 0.0001f)); x < static_cast<int>(std::ceil(xhi - 0.0001f)); ++x) {
                            if (m.onGround({x, y}) && m.groundWalkable({x, y})) {
                                clipping += topZ > m.groundHeight(x, y) + 0.1501f;
                            }
                        }
                    }

                    if (face) {
                        const int side = ((static_cast<int>(std::round(p.yawDeg / 90.0f)) % 4) + 4) % 4;
                        const CellPos d = dirs[side];
                        const CellPos c{static_cast<int>(p.x - static_cast<float>(d.x) * 0.25f),
                                        static_cast<int>(p.y - static_cast<float>(d.y) * 0.25f)};
                        if (p.pad == 1) {
                            seamColumns[m.index(c) * 4 + side].push_back(p);
                        } else {
                            columns[m.index(c) * 4 + side].push_back(p);
                        }
                        continue;
                    }

                    const float midX = 0.5f * (b.minX + b.maxX);
                    const float midY = 0.5f * (b.minY + b.maxY);
                    const float xs[] = {b.minX, midX, b.maxX};
                    const float ys[] = {b.minY, midY, b.maxY};

                    if (k == 22) {
                        for (float ly : ys) {
                            for (float lx : xs) {
                                float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                                terrainRulesWorldPoint(p, lx, ly, b.minZ, wx, wy, wz);
                                const float surface = terrainRulesGroundMinAt(m, wx, wy);
                                floating += (wz - surface > kMaxFloatM) ? 1 : 0;
                            }
                        }
                        continue;
                    }

                    // Boulders, pool rims, and all 67 ground/rock prop kinds.
                    const int centerX = static_cast<int>(std::floor(p.x));
                    const int centerY = static_cast<int>(std::floor(p.y));
                    const bool onRock = terrainRulesIsRock(m, centerX, centerY);
                    for (float ly : ys) {
                        for (float lx : xs) {
                            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                            terrainRulesWorldPoint(p, lx, ly, b.minZ, wx, wy, wz);
                            const int sxCell = static_cast<int>(std::floor(wx));
                            const int syCell = static_cast<int>(std::floor(wy));
                            const bool sampleRock = terrainRulesIsRock(m, sxCell, syCell);
                            if (sampleRock != onRock) {
                                ++crossedEdge;
                                continue;
                            }
                            float surface = 0.0f;
                            if (onRock) {
                                if (!terrainRulesRockTopMinAt(m, wx, wy, surface)) {
                                    ++crossedEdge;
                                    continue;
                                }
                                const float faceDist = terrainRulesDistToFace(m, wx, wy, r.lipMarginM + 0.5f, r.faceGrade);
                                tooCloseToLip += (faceDist < r.lipMarginM - 0.001f) ? 1 : 0;
                            } else {
                                surface = terrainRulesGroundMinAt(m, wx, wy);
                            }
                            const float nominalBase = p.z + b.minZ * p.sz;
                            floating += (wz - surface > kMaxFloatM || nominalBase - surface > kMaxFloatM) ? 1 : 0;
                        }
                    }
                }
            }
        }

        // Verify every column base piece is seated on its support surface and every stacked course is continuous.
        for (const auto& [key, column] : columns) {
            const int cellIndex = key / 4;
            const int side = key % 4;
            const CellPos c = m.cellAt(cellIndex);
            const CellPos d = dirs[side];
            const CellPos n{c.x + d.x, c.y + d.y};
            const bool interior = m.onGround(n) && m.terrain(n) == Terrain::Rock;
            const auto& base = column.front();
            const auto& b = kTerrainRulesBounds[static_cast<size_t>(base.kind)];
            const float midX = 0.5f * (b.minX + b.maxX);
            const float midY = 0.5f * (b.minY + b.maxY);
            const float xs[] = {b.minX, midX, b.maxX};
            const float ys[] = {b.minY, midY, b.maxY};
            for (float ly : ys) {
                for (float lx : xs) {
                    float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                    terrainRulesWorldPoint(base, lx, ly, b.minZ, wx, wy, wz);
                    float surface = 0.0f;
                    if (interior) {
                        if (!terrainRulesRockTopMinAt(m, wx, wy, surface)) {
                            surface = terrainRulesGroundMinAt(m, wx, wy);
                        }
                    } else {
                        surface = terrainRulesGroundMinAt(m, wx, wy);
                    }
                    floating += (wz - surface > kMaxFloatM || base.z - surface > kMaxFloatM) ? 1 : 0;
                }
            }
            float z = base.z;
            for (const auto& p : column) {
                const bool sill = p.kind == 15 || p.kind == 16;
                const float spanH = sill ? 0.58f : kTerrainRulesBounds[static_cast<size_t>(p.kind)].maxZ;
                const float height = spanH * p.sz * std::cos(p.leanDeg * std::numbers::pi_v<float> / 180.0f);
                stackGaps += std::abs(p.z - (sill ? height : 0.0f) - z) > 0.001f;
                z = p.z + (sill ? 0.0f : height);
            }
        }

        // Verify seam-cover ribs are seated at their base and stacked cleanly when split into two.
        for (auto& entry : seamColumns) {
            auto& ribs = entry.second;
            std::sort(ribs.begin(), ribs.end(), [](const TerrainPiece& a, const TerrainPiece& b) { return a.z < b.z; });
            const auto& base = ribs.front();
            const auto& b = kTerrainRulesBounds[static_cast<size_t>(base.kind)];
            const float midX = 0.5f * (b.minX + b.maxX);
            const float midY = 0.5f * (b.minY + b.maxY);
            for (float ly : {b.minY, midY, b.maxY}) {
                for (float lx : {b.minX, midX, b.maxX}) {
                    float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                    terrainRulesWorldPoint(base, lx, ly, b.minZ, wx, wy, wz);
                    const float surface = terrainRulesGroundMinAt(m, wx, wy);
                    floating += (wz - surface > kMaxFloatM || base.z - surface > kMaxFloatM) ? 1 : 0;
                }
            }
        }

        size_t propTotal = 0;
        int distinctPropKinds = 0;
        for (size_t k = 23; k < kTerrainRulesKindCount; ++k) {
            propTotal += kindCounts[k];
            if (kindCounts[k] > 0) {
                ++distinctPropKinds;
            }
        }
        MESSAGE(seed << " totalPieces=" << totalPieces << " props=" << propTotal << " distinctPropKinds=" << distinctPropKinds);
        CHECK(totalPieces <= 90000);
        CHECK(floating == 0);
        CHECK(crossedEdge == 0);
        CHECK(tooCloseToLip == 0);
        CHECK(clipping == 0);
        CHECK(stackGaps == 0);
        CHECK(propTotal > 1000);
        CHECK(distinctPropKinds >= 35);
        // Key prop habitat groups must actually spawn on a 1 km tropical map.
        CHECK(kindCounts[28] + kindCounts[29] + kindCounts[56] + kindCounts[57] + kindCounts[58] > 100); // scree stones
        CHECK(kindCounts[61] + kindCounts[62] + kindCounts[63] + kindCounts[64] > 50);                   // bank pebbles
        CHECK(kindCounts[25] + kindCounts[26] + kindCounts[79] + kindCounts[80] + kindCounts[81] + kindCounts[82] > 50); // ferns
        CHECK(kindCounts[27] + kindCounts[76] + kindCounts[77] + kindCounts[78] > 50);                   // moss mounds
        CHECK(kindCounts[85] + kindCounts[86] + kindCounts[87] + kindCounts[88] + kindCounts[89] > 100); // grass & ground cover
    }
}

TEST_CASE("Terrain rules: 1 km map uses at least 3 blended texture variants of every surface it contains") {
    const auto& r = terrainRulesTestData();
    std::set<std::string> allLayers;
    for (size_t s = 0; s < TerrainRules::kSurfaceCount; ++s) {
        CHECK(r.surfaces[s].layers.size() >= 4);
        for (const auto& layer : r.surfaces[s].layers) {
            allLayers.insert(layer);
        }
    }
    CHECK(allLayers.size() >= 40);

    for (uint64_t seed : {42, 7, 1}) {
        CAPTURE(seed);
        MapSettings settings{1024, 1024, seed};
        settings.mountains = mapMountainShare(0);
        settings.terrainRules = &r;
        const Map m(settings);
        TerrainDress dress;
        dress.build(m, r, seed);

        std::array<int, TerrainRules::kSurfaceCount> cellCounts{};
        std::array<uint32_t, TerrainRules::kSurfaceCount> dominantMasks{};
        int blendedCells = 0;
        int sampledCells = 0;
        int weightSumErrors = 0;
        int neighbourPatchDiffs = 0;

        for (int y = 0; y < m.height(); y += 4) {
            for (int x = 0; x < m.width(); x += 4) {
                const CellPos c{x, y};
                const TerrainSurface surf = dress.cellSurface(m, c);
                const size_t sIdx = static_cast<size_t>(surf);
                const SurfaceBlend blend = dress.surfaceBlend(surf, c);
                ++sampledCells;
                ++cellCounts[sIdx];
                int sum = 0;
                for (uint8_t v = 0; v < blend.count; ++v) {
                    sum += blend.weights[v];
                }
                weightSumErrors += (sum != 255) ? 1 : 0;
                if (blend.activeCount(16) >= 2) {
                    ++blendedCells;
                }
                dominantMasks[sIdx] |= (1u << blend.dominant());
                if (x + 40 < m.width()) {
                    const SurfaceBlend farBlend = dress.surfaceBlend(surf, {x + 40, y});
                    if (farBlend.dominant() != blend.dominant()) {
                        ++neighbourPatchDiffs;
                    }
                }
            }
        }

        CHECK(weightSumErrors == 0);
        CHECK(blendedCells > sampledCells / 2);
        CHECK(neighbourPatchDiffs > sampledCells / 3);

        int surfacesPresent = 0;
        for (size_t s = 0; s < TerrainRules::kSurfaceCount; ++s) {
            if (cellCounts[s] >= 16) {
                ++surfacesPresent;
                const int variantCount = std::popcount(dominantMasks[s]);
                CAPTURE(s);
                CAPTURE(cellCounts[s]);
                CAPTURE(variantCount);
                CHECK(variantCount >= 3);
            }
        }
        CHECK(surfacesPresent >= 5);
    }
}

TEST_CASE("Terrain rules: rainforest plant choices change without changing soil or density") {
    DefDatabase defs;
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(COLONY_DATA_DIR, defs, errors);
    const auto& r = terrainRulesTestData();
    MapSettings settings{256, 256, 7};
    settings.terrainRules = &r;
    const Map m(settings);
    TerrainDress dress;
    dress.build(m, r, settings.seed);
    const Plants original(m, defs, settings.seed, "TropicalRainforest");
    const Plants biased(m, defs, settings.seed, "TropicalRainforest", &dress);
    int changed = 0, soil = 0, occupied = 0;
    int palmsBefore = 0, palmsAfter = 0;
    const auto palm = defs.idOf("Things", "Plant_TreePalm");
    for (int i = 0; i < m.width() * m.height(); ++i) {
        const auto c = m.cellAt(i);
        soil += original.fertility(c) != biased.fertility(c);
        occupied += original.has(c) != biased.has(c);
        if (original.has(c) && biased.has(c)) {
            changed += original.defAt(c) != biased.defAt(c);
            if (dress.cover(c).bareRock < 32) {
                palmsBefore += original.defAt(c) == palm;
                palmsAfter += biased.defAt(c) == palm;
            }
        }
    }
    CHECK(changed > 0);
    CHECK(soil == 0);
    CHECK(occupied == 0);
    CHECK(palmsAfter > palmsBefore);
}

TEST_CASE("Terrain cover matches a whole-map tent filter including chunk seams") {
    const auto& rules = terrainRulesTestData();
    MapSettings s{199, 203, 42};
    s.terrainRules = &rules;
    Map m(s);
    m.setTerrain({32, 32}, Terrain::Rock);
    m.setTerrain({31, 31}, Terrain::ShallowWater);
    auto unfiltered = rules;
    unfiltered.blurRadius = 0;
    TerrainDress raw, smooth;
    raw.build(m, unfiltered, s.seed);
    smooth.build(m, rules, s.seed);
    using Channels = std::array<uint8_t, 6>;
    int errors = 0;
    const int radius = rules.blurRadius;
    CHECK(radius >= 1);
    for (int y = radius; y < m.height() - radius; ++y) {
        for (int x = radius; x < m.width() - radius; ++x) {
            std::array<int, 6> sum{};
            int weight = 0;
            for (int v = -radius; v <= radius; ++v) {
                for (int u = -radius; u <= radius; ++u) {
                    const int k = (radius + 1 - std::abs(u)) * (radius + 1 - std::abs(v));
                    const auto value = std::bit_cast<Channels>(raw.cover({x + u, y + v}));
                    weight += k;
                    for (size_t j = 0; j < sum.size(); ++j) {
                        sum[j] += k * value[j];
                    }
                }
            }
            const auto value = std::bit_cast<Channels>(smooth.cover({x, y}));
            for (size_t j = 0; j < sum.size(); ++j) {
                errors += (sum[j] + weight / 2) / weight != value[j];
            }
        }
    }
    CHECK(errors == 0);
}

TEST_CASE("Terrain dress reads are passive and pregame, step and save restore publish edits") {
    auto defs = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(COLONY_DATA_DIR, *defs, errors);
    SimSettings settings;
    settings.mapSize = 256;
    settings.seed = 42;
    Sim sim(settings, defs);
    const Sim& view = sim;
    const auto rocks = sim.mineables().records();
    CHECK(rocks.size() >= 2);
    if (rocks.size() < 2) {
        return;
    }
    for (int n = 0; n < 2; ++n) {
        const auto c = sim.map().cellAt(rocks[n].cell);
        const int x = c.x / TerrainDress::kChunk, y = c.y / TerrainDress::kChunk;
        const auto version = view.terrainDress().chunkVersion(x, y);
        CHECK(sim.mineables().hit(c, rocks[n].hitPoints));
        CHECK(view.terrainDress().chunkVersion(x, y) == version);
        if (!n) {
            CHECK(sim.applyPregameCommands());
        } else {
            sim.step();
        }
        CHECK(view.terrainDress().chunkVersion(x, y) == version + 1);
    }
    const auto saved = saveSim(sim);
    const auto restored = loadSim(saved, defs);
    INFO(restored.error);
    CHECK(restored.sim != nullptr);
    if (restored.sim) {
        CHECK(terrainRulesHash(view.terrainDress(), view.map()) == terrainRulesHash(restored.sim->terrainDress(), restored.sim->map()));
    }
}

TEST_CASE("Terrain diagonal wall spans chunk seams with both returns and staggered courses") {
    const auto& rules = terrainRulesKitOnly();
    Map m({192, 192, 7, true});
    // Sawtooth footprint. One left return and one right crease per stair,
    // plus the three remaining outer corners of the triangle.
    constexpr int side = 32;
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x <= y; ++x) {
            const CellPos cell{48 + x, 48 + y};
            m.setTerrain(cell, Terrain::Rock);
            m.setRockHeight(cell, 24);
        }
    }
    TerrainDress dress;
    dress.build(m, rules, m.seed());
    int convex = 0, concave = 0, lips = 0, diagonals = 0;
    std::vector<float> seams;
    for (int cy = 0; cy < dress.chunksY(); ++cy) {
        for (int cx = 0; cx < dress.chunksX(); ++cx) {
            for (const auto& piece : dress.chunk(cx, cy)) {
                if (piece.pad == 1) {
                    continue;
                }
                convex += piece.kind == 6;
                concave += piece.kind == 7;
                lips += piece.kind == 10 || piece.kind == 11;
                if (piece.kind == 8 || piece.kind == 9) {
                    diagonals += std::abs(piece.yawDeg - 45) < 1;
                }
                if (piece.kind < 6 && piece.z > 1.2f && piece.z < 12) {
                    seams.push_back(piece.z);
                }
            }
        }
    }
    CHECK(convex == side + 3);
    CHECK(concave == side - 1);
    CHECK(lips == side * 4);
    CHECK(diagonals >= (side - 4) * 2);
    std::sort(seams.begin(), seams.end());
    CHECK(std::unique(seams.begin(), seams.end()) - seams.begin() > side);
}
