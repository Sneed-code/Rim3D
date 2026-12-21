#include "ColonySim/TerrainDress.h"

#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "TerrainField.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <vector>

namespace colony {

namespace {

// Roles in kit.names. All dimensions here are measured mesh bounds, including leaves.
enum class TerrainDressKind : uint16_t {
    kOneA,
    kOneB,
    kFourA,
    kFourB,
    kFourC,
    kEight,
    kOuter,
    kInner,
    kFootA,
    kFootB,
    kLipA,
    kLipB,
    kSmall,
    kMedium,
    kLarge,
    kFallLipA,
    kFallLipB,
    kFallFaceA,
    kFallFaceB,
    kRimA,
    kRimB,
    kRimC,
    kBed,
    kMossyBoulder,
    kLichenBoulder,
    kCliffFernA,
    kCliffFernB,
    kMossClump,
    kScreeStoneA,
    kScreeStoneB,
    kRidgeRock,
    kTreeRoot,
    kFallenLog,
    kRockCluster,
    kCount
};

struct TerrainDressBounds {
    float minX;
    float maxX;
    float minY;
    float maxY;
    float minZ;
    float maxZ;
};

constexpr std::array<TerrainDressBounds, static_cast<size_t>(TerrainDressKind::kCount)> kTerrainDressBounds = {{
    {-0.5f, 0.5f, -0.0212f, 0.9f, 0.0f, 1.0f},       // kOneA: Cliff_Face_1m_A
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 1.0f},           // kOneB: Cliff_Face_1m_B
    {-0.5f, 0.5f, -0.0205f, 0.9f, 0.0f, 4.0f},       // kFourA: Cliff_Face_4m_A
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 4.0f},           // kFourB: Cliff_Face_4m_B
    {-0.5f, 0.5f, -0.0389f, 0.9f, 0.0f, 4.0f},       // kFourC: Cliff_Face_4m_C
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 8.0f},           // kEight: Cliff_Face_8m
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 4.0f},           // kOuter: Cliff_Corner_Outer
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 4.0f},           // kInner: Cliff_Corner_Inner
    {-0.5f, 0.5f, -0.0462f, 0.9f, 0.0f, 1.2f},       // kFootA: Cliff_Foot_A
    {-0.5f, 0.5f, -0.0445f, 0.9f, 0.0f, 1.2f},       // kFootB: Cliff_Foot_B
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 0.8f},           // kLipA: Cliff_Lip_A
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 0.8f},           // kLipB: Cliff_Lip_B
    {-0.215f, 0.215f, -0.1745f, 0.1745f, 0.0f, 0.315f},   // kSmall: Rock_Boulder_S
    {-0.3725f, 0.3725f, -0.315f, 0.315f, 0.0f, 0.59f},    // kMedium: Rock_Boulder_M
    {-0.484f, 0.484f, -0.4135f, 0.4135f, 0.0f, 1.325f},   // kLarge: Rock_Boulder_L
    {-2.0f, 2.0f, 0.0f, 1.26f, -0.58f, 1.0251f},          // kFallLipA: Fall_Lip_A
    {-2.0f, 2.0f, 0.0f, 1.26f, -0.58f, 0.9247f},          // kFallLipB: Fall_Lip_B
    {-1.0f, 1.0f, 0.0f, 0.84f, 0.0f, 4.0f},               // kFallFaceA: Fall_Face_A
    {-1.0f, 1.0f, 0.0f, 0.84f, 0.0f, 4.0f},               // kFallFaceB: Fall_Face_B
    {-0.465f, 0.465f, -0.41f, 0.41f, -0.3446f, 0.4045f},  // kRimA: Pool_Rim_A
    {-0.485f, 0.485f, -0.38f, 0.38f, -0.2006f, 0.3379f},  // kRimB: Pool_Rim_B
    {-0.395f, 0.395f, -0.455f, 0.455f, -0.2931f, 0.4351f}, // kRimC: Pool_Rim_C
    {-5.0f, 5.0f, -5.0f, 5.0f, -2.2f, 0.0f},              // kBed: Pool_Bed
    {-0.603f, 0.603f, -0.492f, 0.492f, -0.011f, 0.518f},  // kMossyBoulder: rock_moss_set_02_rock08
    {-0.636f, 0.636f, -0.915f, 0.915f, -0.074f, 0.930f},  // kLichenBoulder: boulder_01
    {-0.275f, 0.275f, -0.275f, 0.275f, 0.0f, 0.38f},      // kCliffFernA: SM_BostonFern_01
    {-0.25f, 0.25f, -0.25f, 0.25f, 0.0f, 0.34f},          // kCliffFernB: SM_SilverLadyFern_01
    {-0.24f, 0.24f, -0.22f, 0.22f, 0.0f, 0.12f},          // kMossClump: SM_CustomMoss_01
    {-0.0725f, 0.0725f, -0.037f, 0.037f, 0.0f, 0.033f},   // kScreeStoneA: Scree_Stone_A (rock_09)
    {-0.0735f, 0.0735f, -0.0445f, 0.0445f, 0.0f, 0.072f}, // kScreeStoneB: Scree_Stone_B (stone_01)
    {-0.160f, 0.160f, -0.0845f, 0.0845f, 0.0f, 0.144f},   // kRidgeRock: Ridge_Rock_A (rock_07)
    {-0.2775f, 0.2775f, -0.918f, 0.918f, 0.0f, 0.178f},   // kTreeRoot: Tree_Root_A (single_root)
    {-1.5255f, 1.5255f, -0.139f, 0.139f, 0.0f, 0.290f},   // kFallenLog: Fallen_Log_A (dead_tree_trunk)
    {-2.0195f, 2.0195f, -1.874f, 1.874f, 0.0f, 1.331f}    // kRockCluster: Rock_Cluster_A (coast_rocks_05)
}};

constexpr CellPos kTerrainDressDirs[] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};

float terrainDressUnit(float v) {
    return std::clamp(v, 0.0f, 1.0f);
}

uint8_t terrainDressByte(float v) {
    return static_cast<uint8_t>(255 * terrainDressUnit(v));
}

bool terrainDressRock(const Map& map, CellPos c) {
    return map.onGround(c) && map.terrain(c) == Terrain::Rock;
}

// Match the four-cell mean used at each summit vertex, including where a ridge
// drops away on two sides. Only sample corners belonging to an existing rock.
float terrainDressCorner(const Map& map, int x, int y) {
    float total = 0;
    int count = 0;
    for (int v : {y - 1, y}) {
        for (int u : {x - 1, x}) {
            const CellPos cell{u, v};
            if (terrainDressRock(map, cell)) {
                total += map.groundHeight(cell) + map.rockHeight(cell);
                ++count;
            }
        }
    }
    return count > 0 ? total / static_cast<float>(count) : 0.0f;
}

// Lower and upper height bounds across both possible quad triangulations.
// Always brackets bilinear interpolation: lo <= bilerp <= hi.
void terrainDressQuadRange(float h00, float h10, float h01, float h11, float fx, float fy, float& lo, float& hi) {
    const float triA =
        fx >= fy ? h00 + (h10 - h00) * fx + (h11 - h10) * fy : h00 + (h11 - h01) * fx + (h01 - h00) * fy;
    const float triB = fx + fy <= 1.0f ? h00 + (h10 - h00) * fx + (h01 - h00) * fy
                                       : h11 + (h01 - h11) * (1.0f - fx) + (h10 - h11) * (1.0f - fy);
    lo = std::min(triA, triB);
    hi = std::max(triA, triB);
}

void terrainDressGroundRange(const Map& map, float x, float y, float& lo, float& hi) {
    const float cx = std::clamp(x, 0.0f, static_cast<float>(map.width() - 1));
    const float cy = std::clamp(y, 0.0f, static_cast<float>(map.height() - 1));
    const int x0 = static_cast<int>(cx);
    const int y0 = static_cast<int>(cy);
    const int x1 = std::min(x0 + 1, map.width() - 1);
    const int y1 = std::min(y0 + 1, map.height() - 1);
    terrainDressQuadRange(map.groundHeight(x0, y0), map.groundHeight(x1, y0), map.groundHeight(x0, y1), map.groundHeight(x1, y1),
                          cx - static_cast<float>(x0), cy - static_cast<float>(y0), lo, hi);
}

bool terrainDressRockTopRange(const Map& map, float x, float y, float& lo, float& hi) {
    if (x < 0.0f || y < 0.0f || x >= static_cast<float>(map.width()) || y >= static_cast<float>(map.height())) {
        return false;
    }
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    if (!terrainDressRock(map, {x0, y0})) {
        return false;
    }
    const float fx = std::clamp(x - static_cast<float>(x0), 0.0f, 1.0f);
    const float fy = std::clamp(y - static_cast<float>(y0), 0.0f, 1.0f);
    terrainDressQuadRange(terrainDressCorner(map, x0, y0), terrainDressCorner(map, x0 + 1, y0), terrainDressCorner(map, x0, y0 + 1),
                          terrainDressCorner(map, x0 + 1, y0 + 1), fx, fy, lo, hi);
    return true;
}

// True when (wx, wy) sits on solid rock at least `margin` metres clear of every exposed
// cliff lip (rock/non-rock boundary) and every interior cliff face (drop >= faceGrade).
bool terrainDressLipClear(const Map& map, float wx, float wy, float margin, float faceGrade) {
    if (wx < 0.0f || wy < 0.0f || wx >= static_cast<float>(map.width()) || wy >= static_cast<float>(map.height())) {
        return false;
    }
    const int cx = static_cast<int>(std::floor(wx));
    const int cy = static_cast<int>(std::floor(wy));
    if (!terrainDressRock(map, {cx, cy})) {
        return false;
    }
    const float padMargin = margin + 0.02f;
    const float marginSq = padMargin * padMargin;
    const int reach = static_cast<int>(std::ceil(padMargin));
    for (int ny = cy - reach; ny <= cy + reach; ++ny) {
        for (int nx = cx - reach; nx <= cx + reach; ++nx) {
            const CellPos nc{nx, ny};
            if (!map.onGround(nc)) {
                continue;
            }
            if (!terrainDressRock(map, nc)) {
                const float dx = std::max({static_cast<float>(nx) - wx, 0.0f, wx - static_cast<float>(nx + 1)});
                const float dy = std::max({static_cast<float>(ny) - wy, 0.0f, wy - static_cast<float>(ny + 1)});
                if (dx * dx + dy * dy < marginSq) {
                    return false;
                }
                continue;
            }
            const float topA = map.groundHeight(nc) + map.rockHeight(nc);
            // Check east and north interior edges once per pair to detect interior faces.
            const CellPos east{nx + 1, ny};
            if (terrainDressRock(map, east)) {
                const float topB = map.groundHeight(east) + map.rockHeight(east);
                if (std::abs(topA - topB) >= faceGrade) {
                    const float ex = wx - static_cast<float>(nx + 1);
                    const float ey = std::max({static_cast<float>(ny) - wy, 0.0f, wy - static_cast<float>(ny + 1)});
                    if (ex * ex + ey * ey < marginSq) {
                        return false;
                    }
                }
            }
            const CellPos north{nx, ny + 1};
            if (terrainDressRock(map, north)) {
                const float topB = map.groundHeight(north) + map.rockHeight(north);
                if (std::abs(topA - topB) >= faceGrade) {
                    const float ex = std::max({static_cast<float>(nx) - wx, 0.0f, wx - static_cast<float>(nx + 1)});
                    const float ey = wy - static_cast<float>(ny + 1);
                    if (ex * ex + ey * ey < marginSq) {
                        return false;
                    }
                }
            }
        }
    }
    return true;
}

void terrainDressTransformPoint(float px, float py, float yawRad, float leanRad, float sx, float sy, float sz, bool mirror, float lx,
                                float ly, float lz, float& wx, float& wy, float& rz) {
    float ux = lx * sx;
    if (mirror) {
        ux = -ux;
    }
    const float uy = ly * sy;
    const float uz = lz * sz;
    const float csL = std::cos(leanRad);
    const float snL = std::sin(leanRad);
    const float ry = uy * csL - uz * snL;
    rz = uy * snL + uz * csL;
    const float csY = std::cos(yawRad);
    const float snY = std::sin(yawRad);
    wx = px + ux * csY - ry * snY;
    wy = py + ux * snY + ry * csY;
}

// Compute the lowest support height under a cliff column's base footprint (9 points),
// accounting for scale, mirror, yaw and lean.
float terrainDressColumnBase(const Map& map, TerrainDressKind kind, float px, float py, float yawDeg, float leanDeg, float sx, float sy,
                             float sz, bool mirror, bool interior, float fallback) {
    const auto& b = kTerrainDressBounds[static_cast<size_t>(kind)];
    constexpr float kRad = std::numbers::pi_v<float> / 180.0f;
    const float yawRad = yawDeg * kRad;
    const float leanRad = leanDeg * kRad;
    const float midX = 0.5f * (b.minX + b.maxX);
    const float midY = 0.5f * (b.minY + b.maxY);
    const float xs[] = {b.minX, midX, b.maxX};
    const float ys[] = {b.minY, midY, b.maxY};
    float best = fallback;
    for (float ly : ys) {
        for (float lx : xs) {
            float wx = 0.0f, wy = 0.0f, rz = 0.0f;
            terrainDressTransformPoint(px, py, yawRad, leanRad, sx, sy, sz, mirror, lx, ly, b.minZ, wx, wy, rz);
            float lo = 0.0f, hi = 0.0f;
            if (interior) {
                if (!terrainDressRockTopRange(map, wx, wy, lo, hi)) {
                    terrainDressGroundRange(map, wx, wy, lo, hi);
                }
            } else {
                terrainDressGroundRange(map, wx, wy, lo, hi);
            }
            best = std::min(best, lo - std::max(0.0f, rz - b.minZ * sz));
            best = std::min(best, lo);
        }
    }
    return best;
}

struct TerrainDressSeatArgs {
    TerrainDressKind kind;
    float px;
    float py;
    float yawDeg;
    float leanDeg;
    float sx;
    float sy;
    float sz;
    bool mirror;
    bool onRock;
    bool allowWater;
    float lipMarginM;
    float maxSpanM;
    float sinkFrac;
    float capZ;  // upper bound on z (e.g. pool water level), or +inf
};

// Validate a piece's full rotated footprint (9 base points + 8 3D bounding corners),
// enforce lip margin and support span, compute seated base z, and enforce the 0.15 m
// walkable no-clipping rule. Returns false if the placement must be rejected.
bool terrainDressSeat(const Map& map, const TerrainRules& r, const TerrainDressSeatArgs& a, float& outZ) {
    const auto& b = kTerrainDressBounds[static_cast<size_t>(a.kind)];
    constexpr float kRad = std::numbers::pi_v<float> / 180.0f;
    const float yawRad = a.yawDeg * kRad;
    const float leanRad = a.leanDeg * kRad;
    const float midX = 0.5f * (b.minX + b.maxX);
    const float midY = 0.5f * (b.minY + b.maxY);
    const float xs[] = {b.minX, midX, b.maxX};
    const float ys[] = {b.minY, midY, b.maxY};

    float minLo = std::numeric_limits<float>::infinity();
    float maxHi = -std::numeric_limits<float>::infinity();
    float minAdjusted = std::numeric_limits<float>::infinity();
    const float minZs = b.minZ * a.sz;

    for (float ly : ys) {
        for (float lx : xs) {
            float wx = 0.0f, wy = 0.0f, rz = 0.0f;
            terrainDressTransformPoint(a.px, a.py, yawRad, leanRad, a.sx, a.sy, a.sz, a.mirror, lx, ly, b.minZ, wx, wy, rz);
            if (wx < 0.0f || wy < 0.0f || wx >= static_cast<float>(map.width()) || wy >= static_cast<float>(map.height())) {
                return false;
            }
            const CellPos sc{static_cast<int>(std::floor(wx)), static_cast<int>(std::floor(wy))};
            if (!map.onGround(sc)) {
                return false;
            }
            float lo = 0.0f, hi = 0.0f;
            if (a.onRock) {
                if (!terrainDressLipClear(map, wx, wy, a.lipMarginM, r.faceGrade)) {
                    return false;
                }
                if (!terrainDressRockTopRange(map, wx, wy, lo, hi)) {
                    return false;
                }
            } else {
                const Terrain t = map.terrain(sc);
                if (t == Terrain::Rock) {
                    return false;
                }
                if (!a.allowWater && (t == Terrain::Water || t == Terrain::ShallowWater || t == Terrain::Marsh)) {
                    return false;
                }
                terrainDressGroundRange(map, wx, wy, lo, hi);
            }
            minLo = std::min(minLo, lo);
            maxHi = std::max(maxHi, hi);
            minAdjusted = std::min(minAdjusted, lo - rz);
        }
    }

    if (maxHi - minLo > a.maxSpanM) {
        return false;
    }

    // Check rotated 3D corners for overhanging a lip and for overlapping walkable cells.
    float xlo = a.px, xhi = a.px, ylo = a.py, yhi = a.py;
    float maxTopRz = b.maxZ * a.sz;
    for (float lz : {b.minZ, b.maxZ}) {
        for (float ly : {b.minY, b.maxY}) {
            for (float lx : {b.minX, b.maxX}) {
                float wx = 0.0f, wy = 0.0f, rz = 0.0f;
                terrainDressTransformPoint(a.px, a.py, yawRad, leanRad, a.sx, a.sy, a.sz, a.mirror, lx, ly, lz, wx, wy, rz);
                if (wx < 0.0f || wy < 0.0f || wx >= static_cast<float>(map.width()) || wy >= static_cast<float>(map.height())) {
                    return false;
                }
                if (a.onRock && lz == b.maxZ && !terrainDressLipClear(map, wx, wy, a.lipMarginM, r.faceGrade)) {
                    return false;
                }
                xlo = std::min(xlo, wx);
                xhi = std::max(xhi, wx);
                ylo = std::min(ylo, wy);
                yhi = std::max(yhi, wy);
                if (lz == b.maxZ) {
                    maxTopRz = std::max(maxTopRz, rz);
                }
            }
        }
    }

    const float pieceHeight = (b.maxZ - b.minZ) * a.sz;
    const float sinkM = a.sinkFrac * pieceHeight;
    float pz = std::min(minAdjusted, minLo - minZs) - sinkM;
    if (std::isfinite(a.capZ)) {
        pz = std::min(pz, a.capZ);
    }

    // Enforce solid/walkable cell consistency and the 0.15 m walkable no-clipping rule.
    const int gx0 = std::max(0, static_cast<int>(std::floor(xlo + 0.0001f)));
    const int gx1 = std::min(map.width(), static_cast<int>(std::ceil(xhi - 0.0001f)));
    const int gy0 = std::max(0, static_cast<int>(std::floor(ylo + 0.0001f)));
    const int gy1 = std::min(map.height(), static_cast<int>(std::ceil(yhi - 0.0001f)));
    for (int gy = gy0; gy < gy1; ++gy) {
        for (int gx = gx0; gx < gx1; ++gx) {
            const CellPos gc{gx, gy};
            if (!map.onGround(gc)) {
                return false;
            }
            const Terrain t = map.terrain(gc);
            if (a.onRock) {
                if (t != Terrain::Rock) {
                    return false;
                }
            } else {
                if (t == Terrain::Rock) {
                    return false;
                }
                if (!a.allowWater && (t == Terrain::Water || t == Terrain::ShallowWater || t == Terrain::Marsh)) {
                    return false;
                }
                if (map.groundWalkable(gc)) {
                    pz = std::min(pz, map.groundHeight(gc) + r.showM - maxTopRz);
                }
            }
        }
    }

    // Reject if walkable height clamping buried most of the piece below the surface.
    if (!a.onRock && (pz + b.maxZ * a.sz <= minLo + 0.25f * pieceHeight || pz + b.maxZ * a.sz <= 0.5f * (minLo + maxHi))) {
        return false;
    }

    outZ = pz;
    return true;
}

struct TerrainDressSite {
    float top;
    float rock;
    int wetDist;
    int rockDist;
    int openDist;
    float wall;
};

// Two box passes in each direction give a separable tent. Keep both
// passes in integer precision until the final normalization to bytes.
void terrainDressBlur(const std::vector<CellCover>& raw, int pitch, int radius, int w, int h, CellCover* dst, int dstStride) {
    using Channels = std::array<uint8_t, 6>;
    using Row = std::array<int, 6>;
    std::vector<Row> rows(static_cast<size_t>(w * (h + 2 * radius)));
    for (int y = 0; y < h + 2 * radius; ++y) {
        for (int x = 0; x < w; ++x) {
            Row& sum = rows[static_cast<size_t>(y * w + x)];
            for (int k = -radius; k <= radius; ++k) {
                const auto v = std::bit_cast<Channels>(raw[static_cast<size_t>(y * pitch + x + radius + k)]);
                for (size_t j = 0; j < sum.size(); ++j) {
                    sum[j] += v[j] * (radius + 1 - std::abs(k));
                }
            }
        }
    }
    const int weight = (radius + 1) * (radius + 1);
    const int divisor = weight * weight;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            Row sum{};
            for (int k = -radius; k <= radius; ++k) {
                const Row& v = rows[static_cast<size_t>((y + radius + k) * w + x)];
                for (size_t j = 0; j < sum.size(); ++j) {
                    sum[j] += v[j] * (radius + 1 - std::abs(k));
                }
            }
            Channels result{};
            for (size_t j = 0; j < sum.size(); ++j) {
                result[j] = static_cast<uint8_t>((sum[j] + divisor / 2) / divisor);
            }
            dst[static_cast<size_t>(y * dstStride + x)] = std::bit_cast<CellCover>(result);
        }
    }
}

// A column is owned by the solid cell. Local +Y points into that cell. The back corners of a
// yawed rectangle need lateral clearance too, even where the column stands alone.
struct TerrainDressWriter {
    using enum TerrainDressKind;
    const Map& map;
    const TerrainRules& r;
    std::vector<TerrainPiece>& out;
    Rng rng;
    float tint = 0, wet = 0, shade = 0;

    void put(TerrainDressKind kind, float x, float y, float z, float yaw, float sx, float sy, float sz, bool mirror, float lean = 0.0f) {
        const float height = std::isfinite(map.waterTable()) ? z - map.waterTable() : z;
        const float exposure = terrainDressUnit(height / r.weatherM) * (1 - r.exposure) + (1 - shade) * r.exposure;
        const float tintSample = tint + rng.range(-r.tintJitter, r.tintJitter);
        out.push_back({static_cast<uint16_t>(kind), static_cast<uint8_t>(mirror), terrainDressByte(shade * r.faceMoss + wet * r.faceWet),
                       terrainDressByte(wet), terrainDressByte(exposure), terrainDressByte(tintSample), 0, x, y, z, yaw, sx, sy, sz,
                       lean});
    }

    // The first moment of the local solid mask estimates the inward normal.
    // Limit each stair's two half faces to its own quadrant, including jitter.
    float normalAngle(CellPos c, CellPos d) const {
        int along = 0, into = 0;
        for (int v = -r.normalRadius; v <= r.normalRadius; ++v) {
            for (int u = -r.normalRadius; u <= r.normalRadius; ++u) {
                if (terrainDressRock(map, {c.x + u, c.y + v})) {
                    along += u * d.y - v * d.x;
                    into -= u * d.x + v * d.y;
                }
            }
        }
        return std::atan2(static_cast<float>(along), static_cast<float>(std::max(1, into)));
    }

    void column(CellPos c, int side, float bottom, float top, float grade, const Waterfall* fall) {
        const auto d = kTerrainDressDirs[side];
        const float dx = static_cast<float>(d.x), dy = static_cast<float>(d.y);
        const float yaw = static_cast<float>(side * 90);
        const float x = static_cast<float>(c.x) + 0.5f + dx * 0.5f;
        const float y = static_cast<float>(c.y) + 0.5f + dy * 0.5f;
        const bool odd = (c.x + c.y) % 2 != 0;
        const CellPos left{c.x + d.y, c.y - d.x};
        const CellPos right{c.x - d.y, c.y + d.x};
        const bool interior = terrainDressRock(map, {c.x + d.x, c.y + d.y});
        bool outer = !interior && !terrainDressRock(map, left);
        bool inner = !interior && terrainDressRock(map, right) && terrainDressRock(map, {right.x + d.x, right.y + d.y});
        const bool mirror = !outer && !inner && rng.below(2) != 0;
        const float origBottom = bottom;
        if (fall && top > bottom + 0.58f) {
            // Replace the centre strip, never lay a second wall on top of it.
            wet = 1;
            const float sillX = x - dx * r.faceInsetM;
            const float sillY = y - dy * r.faceInsetM;
            const float baseSupport =
                terrainDressColumnBase(map, kFallFaceA, sillX, sillY, yaw, 0.0f, 0.5f, 1.0f, 1.0f, mirror, false, bottom);
            float z = baseSupport - r.faceSinkM;
            const int count = static_cast<int>(std::ceil((top - 0.58f - z) / 4.0f));
            for (int n = count; n > 0; --n) {
                const float h = (top - 0.58f - z) / static_cast<float>(n);
                put(n % 2 ? kFallFaceA : kFallFaceB, sillX, sillY, z, yaw, 0.5f, 1.0f, h / 4.0f, mirror);
                z += h;
            }
            const bool wide = terrainDressRock(map, left) && terrainDressRock(map, right);
            put(odd ? kFallLipB : kFallLipA, sillX, sillY, top, yaw, (wide ? 3.0f : 1.0f) / 4.0f, (1.0f - r.faceInsetM) / 1.26f, 1.0f,
                mirror);
            return;
        }

        constexpr float kRad = std::numbers::pi_v<float> / 180.0f;
        const float yawRand = rng.range(-r.yawJitter, r.yawJitter);
        const float angle = std::clamp((interior ? 0.0f : normalAngle(c, d) / kRad) + yawRand, -45.0f + r.yawJitter, 45.0f - r.yawJitter);
        const float sn = std::sin(angle * kRad), cs = std::cos(angle * kRad);
        const float skew = std::abs(sn);
        // Fit the full swept box (including leaves) in a rectangle of solid cells.
        // A diagonal has two edges per step. Offset their centres toward opposite
        // ends of the diagonal and give them a small shared strip.
        const bool deep = terrainDressRock(map, {c.x - d.x, c.y - d.y});
        const auto room = [&](CellPos n) {
            return terrainDressRock(map, n) && (!deep || terrainDressRock(map, {n.x - d.x, n.y - d.y})) ? 1.5f : 0.5f;
        };
        const float shift = (sn < 0 ? room(right) : room(left)) > 0.5f ? -sn / 2.0f : 0.0f;
        const float lo = room(left) + shift;
        const float hi = room(right) - shift;
        const float back = deep ? 2.0f : 1.0f;
        constexpr float kKitDepth = 0.9f;
        const float widthRand = rng.range(-r.widthJitter, r.widthJitter);
        const float span = (1.0f + r.overlapM + widthRand) / (cs + skew);
        const float width = std::min({span, 2.0f * ((sn > 0 ? lo : hi) - skew * kKitDepth / 2.0f) / cs,
                                      2.0f * (std::min(lo, hi) - skew * r.faceInsetM) / cs,
                                      (back - 2.0f * r.faceInsetM) / std::max(skew, 0.5f)});
        const float recess = rng.unit() * r.insetRangeM * (cs - skew);
        const float front = r.faceInsetM + skew * width / 2.0f + recess;
        float clearance = (back - front - skew * width / 2.0f) / cs;
        if (skew > 0) {
            clearance = std::min(clearance, ((sn > 0 ? lo : hi) - cs * width / 2.0f) / skew);
        }
        const float leanRoll = !interior ? rng.unit() : 1.0f;
        const float leanPitch = (!interior && leanRoll < r.leanChance) ? rng.range(r.leanMinDeg, r.leanMaxDeg) : 0.0f;
        const float depth = std::min(1.0f - rng.unit() * r.depthJitter, clearance / kKitDepth);

        // Seat the lowest course below the full rotated base footprint (including lean corner lift).
        const TerrainDressKind baseKind = interior ? (odd ? kFourB : kFourC) : (odd ? kFootB : kFootA);
        const float footPx = x - dx * front - dy * shift;
        const float footPy = y - dy * front + dx * shift;
        float seatedBottom =
            terrainDressColumnBase(map, baseKind, footPx, footPy, yaw + angle, 0.0f, width, depth, 1.0f, mirror, interior, origBottom);
        if (interior && !odd) {
            seatedBottom = std::min(
                seatedBottom,
                terrainDressColumnBase(map, kFourA, footPx, footPy, yaw + angle, 0.0f, width, depth, 1.0f, mirror, true, origBottom));
        }
        seatedBottom -= r.faceSinkM;

        float lean = 0.0f;
        if (leanPitch > 0.0f) {
            const float leanBottom = terrainDressColumnBase(map, baseKind, footPx, footPy, yaw + angle, -leanPitch, width, depth, 1.0f,
                                                            mirror, interior, origBottom) -
                                     r.faceSinkM;
            const float drift = (top - leanBottom) * std::tan(leanPitch * kRad);
            if (std::abs(shift) + drift * skew < 0.5f && drift <= r.insetRangeM && drift + kKitDepth <= clearance) {
                lean = leanPitch;
                seatedBottom = leanBottom;
            }
        }

        float z = seatedBottom;
        const float baseOrigin = z;
        const auto course = [&](TerrainDressKind kind, float nominal, float end) {
            const float drift = (z - baseOrigin) * std::tan(lean * kRad);
            float along = shift - drift * sn;
            float into = front + drift * cs;
            float spanM = width;
            // At alternating heights let the stone run past one joint. Limit
            // the extension by both bounding planes and the lateral rock
            // available, including the far end of the rotated back edge.
            if (kind == kLipA || kind == kLipB) {
                into -= recess;
            } else if (!interior && lean == 0.0f && kind <= kEight) {
                const float sign = rng.below(2) ? -1.0f : 1.0f;
                const float extRand = rng.unit();
                const float freeSide =
                    (sign > 0 ? hi : lo) - cs * width / 2.0f - skew * (sn * sign > 0 ? r.faceInsetM : kKitDepth * depth);
                const float freeBack = back - front - width * skew / 2.0f - kKitDepth * depth * cs;
                const float extension = std::max(0.0f, std::min({extRand * r.courseShiftM, 0.5f - r.faceInsetM - sign * shift,
                                                                 freeSide / (2.0f * cs), freeBack / (2.0f * std::max(skew, r.faceInsetM))}));
                along += sign * extension * cs;
                into += skew * extension;
                spanM += 2.0f * extension;
            }
            put(kind, x - dx * into - dy * along, y - dy * into + dx * along, z, yaw + angle, spanM, depth,
                (end - z) / nominal / std::cos(lean * kRad), mirror, -lean);
            z = end;
        };

        if (!interior) {
            const float footTop = std::min(top, std::min(origBottom + 1.2f, z + 1.6f));
            course(odd ? kFootB : kFootA, 1.2f, footTop);
        }
        const bool lip = !interior && grade <= r.lipGrade && top - z > 0.8f;
        const float end = lip ? top - 0.8f : top;
        // Even columns use limestone or flowstone in broad patches. Odd
        // neighbours have their own palette, also across chunk boundaries.
        const float patch = terrainNoise(map.seed(), c.x, c.y, r.patchSpanM);
        const auto four = odd ? kFourB : patch < 0.5f ? kFourA : kFourC;
        const auto one = odd ? kOneB : kOneA;
        TerrainDressKind last = kCount;
        while (end > z) {
            const float leftM = end - z;
            TerrainDressKind kind = four;
            float nominal = 4.0f;
            if (last == kCount && leftM > 4.0f && rng.unit() < r.stagger) {
                kind = one;
                nominal = 1.0f;
            } else if (outer || inner) {
                kind = outer ? kOuter : kInner;
                if (outer) {
                    outer = false;
                } else {
                    inner = false;
                }
            } else if (odd && last != kEight && leftM > 4.0f && (last == four || leftM >= 8.0f)) {
                kind = kEight;
                nominal = 8.0f;
            } else if (last == four && !odd && leftM > 2.0f) {
                kind = patch < 0.5f ? kFourC : kFourA;
            } else if (last == four || (leftM <= 2.0f && last != one)) {
                kind = one;
                nominal = 1.0f;
            }
            const float h = nominal * rng.range(1.0f - r.courseJitter, 1.0f + r.courseJitter);
            float next = leftM <= h + 1.0f ? end : z + h;
            if (inner && kind == kOuter) {
                next = std::min(next, z + leftM / 2.0f);
            }
            course(kind, nominal, next);
            last = kind;
        }
        if (lip) {
            course(odd ? kLipB : kLipA, 0.8f, top);
        }
    }

    bool boulder(CellPos c, float strength, bool solid) {
        const bool large = solid && rng.unit() < strength * r.largeChance;
        const TerrainDressKind kind = large ? kLarge : solid ? kMedium : kSmall;
        const float radius = large ? 0.637f : solid ? 0.488f : 0.277f;
        float room = 0.5f;
        if (large) {
            bool surrounded = true;
            for (int y = c.y - 1; y <= c.y + 1; ++y) {
                for (int x = c.x - 1; x <= c.x + 1; ++x) {
                    surrounded &= terrainDressRock(map, {x, y});
                }
            }
            if (surrounded) {
                room = 1.5f;
            }
        }
        const float scale = room > 0.5f ? r.clusterScale : 1.0f;
        const float sizeRand = rng.range(r.scaleMin, r.scaleMax);
        const float size = std::min(room / radius, scale * sizeRand * std::lerp(r.scaleMin, 1.0f, strength));
        // Sequence PCG draws explicitly (argument evaluation order differs on MSVC).
        const bool mirrored = rng.below(2) != 0;
        const float yaw = rng.unit() * 360.0f;
        const float px = static_cast<float>(c.x) + 0.5f;
        const float py = static_cast<float>(c.y) + 0.5f;

        float seatedZ = 0.0f;
        const TerrainDressSeatArgs args{kind,
                                        px,
                                        py,
                                        yaw,
                                        0.0f,
                                        size,
                                        size,
                                        size,
                                        mirrored,
                                        solid,
                                        false,
                                        r.lipMarginM,
                                        r.boulderMaxSpanM,
                                        r.boulderSinkFrac,
                                        std::numeric_limits<float>::infinity()};
        if (!terrainDressSeat(map, r, args, seatedZ)) {
            return false;
        }
        put(kind, px, py, seatedZ, yaw, size, size, size, mirrored);
        return true;
    }

    bool placeProp(TerrainDressKind kind, CellPos c, bool onRock, float scaleMin, float scaleMax, float sinkFrac, float lipMargin,
                   float maxSpan, bool allowLean) {
        const float px = static_cast<float>(c.x) + rng.range(0.2f, 0.8f);
        const float py = static_cast<float>(c.y) + rng.range(0.2f, 0.8f);
        const float scale = rng.range(scaleMin, scaleMax);
        const bool mirrored = rng.below(2) != 0;
        const float yaw = rng.unit() * 360.0f;
        const float lean = allowLean && r.propLeanMaxDeg > 0.0f ? rng.range(-r.propLeanMaxDeg, r.propLeanMaxDeg) : 0.0f;
        float seatedZ = 0.0f;
        const TerrainDressSeatArgs args{kind,      px,      py,       yaw,      lean,
                                        scale,     scale,   scale,    mirrored, onRock,
                                        false,     lipMargin, maxSpan, sinkFrac, std::numeric_limits<float>::infinity()};
        if (!terrainDressSeat(map, r, args, seatedZ)) {
            return false;
        }
        put(kind, px, py, seatedZ, yaw, scale, scale, scale, mirrored, lean);
        return true;
    }

    void pool(const Waterfall& f) {
        wet = 1;
        shade = 0;
        const int n = static_cast<int>(std::ceil(2.0f * std::numbers::pi_v<float> * f.poolRadiusM / r.rimSpacingM));
        for (int i = 0; i < n; ++i) {
            const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(n);
            const CellPos c{static_cast<int>(f.poolX + std::cos(angle) * f.poolRadiusM),
                            static_cast<int>(f.poolY + std::sin(angle) * f.poolRadiusM)};
            if (!map.onGround(c) || terrainDressRock(map, c)) {
                continue;
            }
            const float px = static_cast<float>(c.x) + 0.5f;
            const float py = static_cast<float>(c.y) + 0.5f;
            // Largest rim corner is sqrt(0.465^2 + 0.410^2) m from the pivot.
            const float scale = std::min(0.5f / 0.621f, rng.range(r.scaleMin, r.scaleMax));
            const float yaw = rng.unit() * 360.0f;
            const TerrainDressKind rimKind = static_cast<TerrainDressKind>(static_cast<int>(kRimA) + i % 3);
            float seatedZ = 0.0f;
            const TerrainDressSeatArgs args{rimKind, px,          py,           yaw,
                                            0.0f,    scale,       scale,        scale,
                                            false,   false,       true,         0.0f,
                                            r.rimMaxSpanM, r.rimSinkFrac, f.bottomM};
            if (terrainDressSeat(map, r, args, seatedZ)) {
                put(rimKind, px, py, seatedZ, yaw, scale, scale, scale, false);
            }
        }
        // Lower the whole bed if a hand-dried cell or bridge would expose it,
        // and stretch downward if the plunge pool floor dips below -2.2 m.
        float z = f.bottomM;
        float minPoolGround = f.bottomM;
        const int bedX0 = static_cast<int>(std::floor(f.poolX - f.poolRadiusM));
        const int bedX1 = static_cast<int>(std::ceil(f.poolX + f.poolRadiusM));
        const int bedY0 = static_cast<int>(std::floor(f.poolY - f.poolRadiusM));
        const int bedY1 = static_cast<int>(std::ceil(f.poolY + f.poolRadiusM));
        for (int y = bedY0; y <= bedY1; ++y) {
            for (int x = bedX0; x <= bedX1; ++x) {
                if (map.onGround({x, y})) {
                    const float gh = map.groundHeight(x, y);
                    minPoolGround = std::min(minPoolGround, gh);
                    if (map.groundWalkable({x, y})) {
                        z = std::min(z, gh + r.showM);
                    }
                }
            }
        }
        const float bedSz = std::max(1.0f, (z - (minPoolGround - r.faceSinkM)) / 2.2f);
        put(kBed, f.poolX, f.poolY, z, 0.0f, f.poolRadiusM / 5.0f, f.poolRadiusM / 5.0f, bedSz, false);
    }
};

float terrainDressCluster(uint64_t seed, uint64_t salt, int x, int y, float span, float threshold) {
    const float n = terrainNoise(seed ^ salt, x, y, span);
    return terrainRamp((n - threshold) / (1.0f - threshold));
}

} // namespace

void TerrainDress::build(const Map& map, const TerrainRules& rules, uint64_t seed) {
    rules_ = rules;
    seed_ = seed;
    width_ = map.width();
    height_ = map.height();
    nx_ = (width_ + kChunk - 1) / kChunk;
    ny_ = (height_ + kChunk - 1) / kChunk;
    revision_ = map.terrainRevision();
    chunks_.assign(static_cast<size_t>(nx_ * ny_), {});
    cover_.clear();
    if (std::min(width_, height_) < 192 || rules.names.size() != static_cast<size_t>(TerrainDressKind::kCount)) {
        return;
    }
    cover_.resize(static_cast<size_t>(width_ * height_));
    for (int cy = 0; cy < ny_; ++cy) {
        for (int cx = 0; cx < nx_; ++cx) {
            rebuild(map, cx, cy);
        }
    }
}

void TerrainDress::refresh(const Map& map) {
    if (revision_ == map.terrainRevision() || cover_.empty()) {
        return;
    }
    std::vector<uint8_t> dirty(chunks_.size());
    constexpr int kBlock = Map::kUpperChunk;
    const int pitch = (width_ + kBlock - 1) / kBlock;
    const auto& revisions = map.terrainBlocks();
    for (size_t i = 0; i < revisions.size(); ++i) {
        if (revisions[i] <= revision_) {
            continue;
        }
        const int x = static_cast<int>(i) % pitch * kBlock;
        const int y = static_cast<int>(i) / pitch * kBlock;
        // One extra 16 m block covers the halo, lip margins, props and all pool pieces.
        constexpr int kReach = kBlock;
        for (int cy = std::max(0, y - kReach) / kChunk; cy <= std::min(height_ - 1, y + kBlock - 1 + kReach) / kChunk; ++cy) {
            for (int cx = std::max(0, x - kReach) / kChunk; cx <= std::min(width_ - 1, x + kBlock - 1 + kReach) / kChunk; ++cx) {
                dirty[slot(cx, cy)] = 1;
            }
        }
    }
    for (size_t i = 0; i < dirty.size(); ++i) {
        if (dirty[i]) {
            rebuild(map, static_cast<int>(i) % nx_, static_cast<int>(i) / nx_);
        }
    }
    revision_ = map.terrainRevision();
}

CellCover TerrainDress::cover(CellPos c) const {
    if (cover_.empty() || c.level || c.x < 0 || c.y < 0 || c.x >= width_ || c.y >= height_) {
        return {};
    }
    return cover_[static_cast<size_t>(c.y * width_ + c.x)];
}

int TerrainDress::habitat(const std::string& plant) const {
    if (!cover_.empty()) {
        for (size_t i = 0; i < rules_.affinities.size(); ++i) {
            if (rules_.affinities[i].plant == plant) {
                return static_cast<int>(i);
            }
        }
    }
    return -1;
}

float TerrainDress::commonality(int habitatIndex, CellCover weights) const {
    const auto& a = rules_.affinities[static_cast<size_t>(habitatIndex)];
    const int channels[] = {weights.fern, weights.moss, weights.grass, 255 - std::max(weights.bareRock, weights.scree)};
    return 1.0f + a.boost * static_cast<float>(channels[a.channel]) / 255.0f;
}

void TerrainDress::rebuild(const Map& map, int cx, int cy) {
    auto& block = chunks_[slot(cx, cy)];
    block.pieces.clear();
    ++block.version;
    const auto& r = rules_;
    TerrainDressWriter writer{map, r, block.pieces, Rng(terrainSeed(seed_, cx, cy))};
    const int x0 = cx * kChunk, y0 = cy * kChunk;
    const int x1 = std::min(width_, x0 + kChunk), y1 = std::min(height_, y0 + kChunk);
    const int blur = r.blurRadius;
    const int pitch = kChunk + 2 * blur;
    std::vector<CellCover> raw(static_cast<size_t>(pitch * pitch));
    const int border = r.radius + blur;
    const int stride = kChunk + 2 * border;
    const float reach = static_cast<float>(r.radius);
    // Local distance transforms with a halo. No dependency on neighbour build order.
    std::vector<TerrainDressSite> sites(static_cast<size_t>(stride * stride));
    for (int v = 0; v < stride; ++v) {
        for (int u = 0; u < stride; ++u) {
            const size_t idx = static_cast<size_t>(v * stride + u);
            const CellPos c{std::clamp(x0 + u - border, 0, width_ - 1), std::clamp(y0 + v - border, 0, height_ - 1)};
            const Terrain t = map.terrain(c);
            const bool water = t == Terrain::Water || t == Terrain::ShallowWater || t == Terrain::Marsh;
            const float rock = t == Terrain::Rock ? map.rockHeight(c) : 0.0f;
            sites[idx] = {map.groundHeight(c) + rock, rock, water ? 0 : r.radius, rock > 0.0f ? 0 : r.radius,
                          rock > 0.0f ? r.radius : 0, rock};
        }
    }
    const auto relax = [&](int i, int j) {
        auto& a = sites[static_cast<size_t>(i)];
        const auto& b = sites[static_cast<size_t>(j)];
        a.wetDist = std::min(a.wetDist, b.wetDist + 1);
        a.openDist = std::min(a.openDist, b.openDist + 1);
        if (b.rockDist + 1 < a.rockDist) {
            a.rockDist = b.rockDist + 1;
            a.wall = b.wall;
        }
    };
    for (int i = 0; i < stride * stride; ++i) {
        if (i >= stride) {
            relax(i, i - stride);
        }
        if (i % stride) {
            relax(i, i - 1);
        }
    }
    for (int i = stride * stride - 1; i >= 0; --i) {
        if (i + stride < stride * stride) {
            relax(i, i + stride);
        }
        if ((i + 1) % stride) {
            relax(i, i + 1);
        }
    }
    const float table = map.waterTable();
    for (int y = y0 - blur; y < y1 + blur; ++y) {
        for (int x = x0 - blur; x < x1 + blur; ++x) {
            const CellPos c{std::clamp(x, 0, width_ - 1), std::clamp(y, 0, height_ - 1)};
            const int i = (y - y0 + border) * stride + x - x0 + border;
            const auto& site = sites[static_cast<size_t>(i)];
            const bool solid = site.rock > 0.0f;
            const float dx = (sites[static_cast<size_t>(i + 1)].top - sites[static_cast<size_t>(i - 1)].top) / 2.0f;
            const float dy = (sites[static_cast<size_t>(i + stride)].top - sites[static_cast<size_t>(i - stride)].top) / 2.0f;
            const float grade = std::sqrt(dx * dx + dy * dy);
            const float steep = terrainDressUnit(grade / r.steepGrade);
            const float foot = solid ? 0.0f : 1.0f - static_cast<float>(site.rockDist) / reach;
            const float wall = terrainDressUnit(site.wall / r.fanHeightM);
            const float flow = static_cast<float>(map.runoff(c)) / 255.0f;
            const bool hill = map.hillGround(c);
            // Read the cross section beyond a single rill. A valley holds
            // moisture even on bare stone, while convex ribs dry quickly.
            const bool range = site.rock > Map::kRockBlockM;
            float hollow = 0.0f;
            if (range || hill) {
                const int k = std::min(r.radius, r.crestRadius);
                for (int step : {-1, 1, -stride, stride}) {
                    const auto& other = sites[static_cast<size_t>(i + k * step)];
                    if ((other.rock > 0.0f) == solid) {
                        hollow += (other.top - site.top) / 4.0f;
                    }
                }
                hollow /= range ? r.ravineDepthM : r.gullyDepthM;
            }
            const float channel = hill || range ? terrainDressUnit(flow * r.gullyWet + hollow * r.ridgeDry) : 0.0f;
            const float apron = hill && !solid ? channel * r.apronScree * (1.0f - terrainRamp(grade / r.talusGrade)) : 0.0f;
            const float fan = std::max(terrainDressUnit(apron), foot * std::lerp(r.fanBase, 1.0f, wall));
            float sky = 0.0f;
            if (site.rockDist < r.radius) {
                for (int step : {-1, 1, -stride, stride}) {
                    float horizon = 0.0f;
                    for (int k = 1; k <= r.radius; ++k) {
                        const auto& nearSite = sites[static_cast<size_t>(i + step * k)];
                        horizon = std::max(horizon, (nearSite.top - site.top) / static_cast<float>(k));
                    }
                    sky += terrainDressUnit(horizon / r.skyGrade);
                }
            }
            const float shade = terrainDressUnit(r.shadeGain * sky + r.aspectGain * dy / (1.0f + grade));
            const float depth = std::isfinite(table) ? site.top - table : r.highM;
            const float wet = terrainDressUnit(
                std::max(1.0f - static_cast<float>(site.wetDist) / reach, r.tableWet * terrainDressUnit(1.0f - depth / r.tableDepthM)) +
                std::max(flow * r.flowWet, channel));
            const float bare =
                terrainDressUnit(std::max(solid ? r.rockBase : 0.0f, steep) + r.highBare * terrainDressUnit(depth / r.highM));
            const float shelf = solid ? 1.0f - terrainRamp(grade / r.shelfGrade) : 1.0f;
            const float moss = shelf * terrainDressUnit(shade + wet * r.wetMoss + foot * r.footMoss + channel * r.gullyMoss);
            const float fern = shelf * wet * std::lerp(1.0f - r.fernShade, 1.0f, shade);
            const float grass = shelf * (1.0f - bare) * (1.0f - r.grassShade * shade);
            const float scree = terrainDressUnit(fan + steep * r.slopeScree);
            raw[static_cast<size_t>((y - y0 + blur) * pitch + x - x0 + blur)] = {terrainDressByte(bare),  terrainDressByte(scree),
                                                                                terrainDressByte(moss),  terrainDressByte(fern),
                                                                                terrainDressByte(grass), terrainDressByte(wet)};
            if (x < x0 || x >= x1 || y < y0 || y >= y1) {
                continue;
            }
            if (!solid) {
                if (!site.wetDist) {
                    continue;
                }
                const bool tryFan = fan > 0.0f;
                const bool nearCliff = site.rockDist <= std::max({r.screeStoneMaxRockDist, r.cliffFernMaxRockDist, r.mossClumpMaxRockDist,
                                                                  r.treeRootMaxRockDist});
                const bool tryGroundProp =
                    scree >= r.screeStoneMinScree || (hill && bare >= r.ridgeRockMinBare) || grade >= r.ridgeRockMinGrade ||
                    (nearCliff && (fern >= r.cliffFernMinFern || moss >= r.mossClumpMinMoss || moss >= r.treeRootMinMoss)) ||
                    (flow >= r.cliffFernMinRunoff && (fern >= r.cliffFernMinFern || moss >= r.mossClumpMinMoss));
                if (!tryFan && !tryGroundProp) {
                    continue;
                }
                writer.tint = 0.5f + (terrainNoise(seed_, x, y, r.tintSpanM) - 0.5f) * r.tintContrast;
                writer.shade = shade;
                writer.wet = wet;
                bool placed = false;
                if (tryFan && writer.rng.unit() < fan * r.fanChance) {
                    placed = writer.boulder(c, fan, false);
                }
                if (!placed && tryGroundProp) {
                    using enum TerrainDressKind;
                    // Ground props: at most one prop per walkable cell, clustered in noise patches.
                    if (scree >= r.screeStoneMinScree && (site.rockDist <= r.screeStoneMaxRockDist || grade >= r.screeStoneMinGrade)) {
                        const float cl = terrainDressCluster(seed_, 0x73637265ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (cl > 0.0f) {
                            const float roll = writer.rng.unit();
                            const float pA = cl * scree * r.screeStoneChanceA;
                            const float pB = cl * scree * r.screeStoneChanceB;
                            if (roll < pA) {
                                placed = writer.placeProp(kScreeStoneA, c, false, r.screeStoneScaleMinA, r.screeStoneScaleMaxA,
                                                          r.screeStoneSinkFrac, 0.0f, r.propMaxSpanM, true);
                            } else if (roll < pA + pB) {
                                placed = writer.placeProp(kScreeStoneB, c, false, r.screeStoneScaleMinB, r.screeStoneScaleMaxB,
                                                          r.screeStoneSinkFrac, 0.0f, r.propMaxSpanM, true);
                            }
                        }
                    }
                    if (!placed && (hill || grade >= r.ridgeRockMinGrade) && bare >= r.ridgeRockMinBare && wet <= r.ridgeRockMaxWet) {
                        const float cl = terrainDressCluster(seed_, 0x72696467ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (cl > 0.0f && writer.rng.unit() < cl * bare * r.ridgeRockChance) {
                            placed = writer.placeProp(kRidgeRock, c, false, r.ridgeRockScaleMin, r.ridgeRockScaleMax, r.ridgeRockSinkFrac,
                                                      0.0f, r.propMaxSpanM, true);
                        }
                    }
                    const bool dampPocket = site.rockDist <= r.cliffFernMaxRockDist || (flow >= r.cliffFernMinRunoff && wet >= r.cliffFernMinWet);
                    if (!placed && dampPocket && fern >= r.cliffFernMinFern && shade >= r.cliffFernMinShade && grade <= r.cliffFernMaxGrade) {
                        const float cl = terrainDressCluster(seed_, 0x6665726eULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (cl > 0.0f) {
                            const float roll = writer.rng.unit();
                            const float pA = cl * fern * r.cliffFernChanceA;
                            const float pB = cl * fern * r.cliffFernChanceB;
                            if (roll < pA) {
                                placed = writer.placeProp(kCliffFernA, c, false, r.cliffFernWalkScaleMin, r.cliffFernWalkScaleMax,
                                                          r.cliffFernSinkFrac, 0.0f, r.propMaxSpanM, false);
                            } else if (roll < pA + pB) {
                                placed = writer.placeProp(kCliffFernB, c, false, r.cliffFernWalkScaleMin, r.cliffFernWalkScaleMax,
                                                          r.cliffFernSinkFrac, 0.0f, r.propMaxSpanM, false);
                            }
                        }
                    }
                    const bool mossPocket = site.rockDist <= r.mossClumpMaxRockDist || (wet >= r.mossClumpMinWet && flow >= r.cliffFernMinRunoff);
                    if (!placed && mossPocket && moss >= r.mossClumpMinMoss && grade <= r.mossClumpMaxGrade) {
                        const float cl = terrainDressCluster(seed_, 0x6d6f7373ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (cl > 0.0f && writer.rng.unit() < cl * moss * r.mossClumpChance) {
                            placed = writer.placeProp(kMossClump, c, false, r.mossClumpScaleMin, r.mossClumpScaleMax, r.mossClumpSinkFrac,
                                                      0.0f, r.propMaxSpanM, false);
                        }
                    }
                    if (!placed && (hill || site.rockDist <= r.treeRootMaxRockDist) && moss >= r.treeRootMinMoss &&
                        bare <= r.treeRootMaxBare && grade <= r.treeRootMaxGrade) {
                        const float cl = terrainDressCluster(seed_, 0x726f6f74ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (cl > 0.0f && writer.rng.unit() < cl * moss * r.treeRootChance) {
                            placed = writer.placeProp(kTreeRoot, c, false, r.treeRootScaleMin, r.treeRootScaleMax, r.treeRootSinkFrac, 0.0f,
                                                      r.propLargeMaxSpanM, false);
                        }
                    }
                    if (!placed && (hill || site.rockDist <= r.treeRootMaxRockDist) && moss >= r.fallenLogMinMoss &&
                        wet >= r.fallenLogMinWet && grade <= r.fallenLogMaxGrade) {
                        const float cl = terrainDressCluster(seed_, 0x6c6f6773ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (cl > 0.0f && writer.rng.unit() < cl * moss * r.fallenLogChance) {
                            writer.placeProp(kFallenLog, c, false, r.fallenLogWalkScaleMin, r.fallenLogWalkScaleMax,
                                             r.fallenLogWalkSinkFrac, 0.0f, r.propLargeMaxSpanM, false);
                        }
                    }
                }
                continue;
            }

            writer.tint = 0.5f + (terrainNoise(seed_, x, y, r.tintSpanM) - 0.5f) * r.tintContrast;
            writer.shade = shade;
            writer.wet = wet;
            for (int side = 0; side < 4; ++side) {
                const auto d = kTerrainDressDirs[side];
                const CellPos next{x + d.x, y + d.y};
                if (!map.onGround(next)) {
                    continue;
                }
                const auto& neighbour = sites[static_cast<size_t>(i + d.x + d.y * stride)];
                const float drop = site.top - neighbour.top;
                if (drop <= 0.0f || (neighbour.rock > 0.0f && drop < r.faceGrade)) {
                    continue;
                }
                float crown = site.top;
                if (neighbour.rock > 0.0f) {
                    // The exposed strip starts at the interpolated edge. Full-height
                    // feet and lips here would form rows of teeth up the slope.
                    const int u = x + (d.x > 0);
                    const int v = y + (d.y > 0);
                    const float edge =
                        (terrainDressCorner(map, u, v) + terrainDressCorner(map, u + std::abs(d.y), v + std::abs(d.x))) / 2.0f;
                    crown = std::min(crown, edge + r.slopeReliefM);
                    if (crown <= neighbour.top) {
                        continue;
                    }
                }
                const auto& back = sites[static_cast<size_t>(i - d.x - d.y * stride)];
                const float summit = back.rock > 0.0f ? std::abs(site.top - back.top) : 0.0f;
                const Waterfall* spill = nullptr;
                for (const auto& f : map.waterfalls()) {
                    if (static_cast<int>(f.x - f.nx * 0.5f) == x && static_cast<int>(f.y - f.ny * 0.5f) == y &&
                        static_cast<float>(d.x) == f.nx && static_cast<float>(d.y) == f.ny) {
                        spill = &f;
                    }
                }
                writer.shade = terrainDressUnit(shade + (1.0f - static_cast<float>(d.y)) * r.aspectGain);
                writer.wet = std::max(wet, 1.0f - static_cast<float>(neighbour.wetDist) / reach);
                writer.column(c, side, neighbour.top, crown, summit, spill);
            }

            // Summit boulders and rock-top props stay strictly clear of every cliff lip.
            if (site.openDist < 2) {
                continue;
            }
            writer.shade = shade;
            writer.wet = wet;
            const float patch = terrainNoise(seed_ ^ 0x63726167ULL, x, y, r.patchSpanM);
            const float cluster = terrainRamp((patch - r.clusterThreshold) / (1.0f - r.clusterThreshold));
            const float subRimChance = site.openDist == 2 ? r.crownChance * cluster : 0.0f;
            const float slopeChance = grade > r.outcropGrade ? r.outcropChance * cluster : 0.0f;
            const float chance = std::max(subRimChance, slopeChance);
            bool rockPlaced = false;
            if (chance > 0.0f && writer.rng.unit() < chance) {
                rockPlaced = writer.boulder(c, wall, true);
            }
            if (!rockPlaced) {
                using enum TerrainDressKind;
                if (site.openDist >= 3 && bare >= r.rockClusterMinBare && grade <= r.rockClusterMaxGrade) {
                    const float cl = terrainDressCluster(seed_, 0x636c7573ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                    if (cl > 0.0f && writer.rng.unit() < cl * bare * r.rockClusterChance) {
                        rockPlaced = writer.placeProp(kRockCluster, c, true, r.rockClusterScaleMin, r.rockClusterScaleMax,
                                                      r.rockClusterSinkFrac, r.propLipMarginM, r.propLargeMaxSpanM, true);
                    }
                }
                if (!rockPlaced && moss >= r.mossyBoulderMinMoss && shade >= r.mossyBoulderMinShade && grade <= r.mossyBoulderMaxGrade) {
                    const float cl = terrainDressCluster(seed_, 0x6d626c64ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                    if (cl > 0.0f && writer.rng.unit() < cl * moss * r.mossyBoulderChance) {
                        rockPlaced = writer.placeProp(kMossyBoulder, c, true, r.mossyBoulderScaleMin, r.mossyBoulderScaleMax,
                                                      r.mossyBoulderSinkFrac, r.propLipMarginM, r.propLargeMaxSpanM, true);
                    }
                }
                if (!rockPlaced && bare >= r.lichenBoulderMinBare && grade <= r.lichenBoulderMaxGrade) {
                    const float cl = terrainDressCluster(seed_, 0x6c696368ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                    if (cl > 0.0f && writer.rng.unit() < cl * bare * r.lichenBoulderChance) {
                        rockPlaced = writer.placeProp(kLichenBoulder, c, true, r.lichenBoulderScaleMin, r.lichenBoulderScaleMax,
                                                      r.lichenBoulderSinkFrac, r.propLipMarginM, r.propLargeMaxSpanM, true);
                    }
                }
                if (!rockPlaced && bare >= r.ridgeRockMinBare && wet <= r.ridgeRockMaxWet) {
                    const float cl = terrainDressCluster(seed_, 0x72696467ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                    if (cl > 0.0f && writer.rng.unit() < cl * bare * r.ridgeRockChance) {
                        rockPlaced = writer.placeProp(kRidgeRock, c, true, r.ridgeRockRockScaleMin, r.ridgeRockRockScaleMax,
                                                      r.ridgeRockSinkFrac, r.lipMarginM, r.propMaxSpanM, true);
                    }
                }
                if (!rockPlaced && fern >= r.cliffFernMinFern && shade >= r.cliffFernMinShade && grade <= r.cliffFernMaxGrade) {
                    const float cl = terrainDressCluster(seed_, 0x6665726eULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                    if (cl > 0.0f) {
                        const float roll = writer.rng.unit();
                        const float pA = cl * fern * r.cliffFernChanceA;
                        const float pB = cl * fern * r.cliffFernChanceB;
                        if (roll < pA) {
                            rockPlaced = writer.placeProp(kCliffFernA, c, true, r.cliffFernRockScaleMin, r.cliffFernRockScaleMax,
                                                          r.cliffFernSinkFrac, r.lipMarginM, r.propMaxSpanM, false);
                        } else if (roll < pA + pB) {
                            rockPlaced = writer.placeProp(kCliffFernB, c, true, r.cliffFernRockScaleMin, r.cliffFernRockScaleMax,
                                                          r.cliffFernSinkFrac, r.lipMarginM, r.propMaxSpanM, false);
                        }
                    }
                }
                if (!rockPlaced && moss >= r.mossClumpMinMoss && wet >= r.mossClumpMinWet && grade <= r.mossClumpMaxGrade) {
                    const float cl = terrainDressCluster(seed_, 0x6d6f7373ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                    if (cl > 0.0f && writer.rng.unit() < cl * moss * r.mossClumpChance) {
                        rockPlaced = writer.placeProp(kMossClump, c, true, r.mossClumpScaleMin, r.mossClumpScaleMax, r.mossClumpSinkFrac,
                                                      r.lipMarginM, r.propMaxSpanM, false);
                    }
                }
                if (!rockPlaced && site.openDist >= 3 && moss >= r.fallenLogMinMoss && wet >= r.fallenLogMinWet &&
                    grade <= r.fallenLogMaxGrade) {
                    const float cl = terrainDressCluster(seed_, 0x6c6f6773ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                    if (cl > 0.0f && writer.rng.unit() < cl * moss * r.fallenLogChance) {
                        writer.placeProp(kFallenLog, c, true, r.fallenLogRockScaleMin, r.fallenLogRockScaleMax, r.fallenLogRockSinkFrac,
                                         r.propLipMarginM, r.propLargeMaxSpanM, false);
                    }
                }
            }
        }
    }
    terrainDressBlur(raw, pitch, blur, x1 - x0, y1 - y0, cover_.data() + static_cast<size_t>(y0 * width_ + x0), width_);
    for (const auto& f : map.waterfalls()) {
        if (static_cast<int>(f.poolX) / kChunk == cx && static_cast<int>(f.poolY) / kChunk == cy) {
            writer.tint = terrainNoise(seed_, static_cast<int>(f.x), static_cast<int>(f.y), r.tintSpanM);
            writer.pool(f);
        }
    }
}

} // namespace colony
