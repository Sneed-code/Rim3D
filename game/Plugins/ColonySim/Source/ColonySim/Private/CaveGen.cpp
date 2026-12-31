#include "ColonySim/CaveGen.h"

#include "ProcgenJson.h"

#include "ColonySim/Random.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <limits>
#include <queue>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace colony {
namespace caves {

namespace {

constexpr float kCaveGenPi = 3.14159265358979323846f;
constexpr float kCaveGenTwoPi = 2.0f * kCaveGenPi;
constexpr float kCaveGenRadToDeg = 180.0f / kCaveGenPi;
constexpr float kCaveGenDegToRad = kCaveGenPi / 180.0f;

constexpr uint64_t kCaveGenStreamSite = 101;
constexpr uint64_t kCaveGenStreamTunnels = 202;
constexpr uint64_t kCaveGenStreamKarst = 303;
constexpr uint64_t kCaveGenStreamMines = 404;
constexpr uint64_t kCaveGenStreamDress = 505;
constexpr uint64_t kCaveGenStreamLighting = 606;
constexpr uint64_t kCaveGenStreamPlayerMine = 707;

constexpr int kCaveGenDirX[4] = {1, -1, 0, 0};
constexpr int kCaveGenDirY[4] = {0, 0, 1, -1};
constexpr int kCaveGenDir8X[8] = {1, -1, 0, 0, 1, 1, -1, -1};
constexpr int kCaveGenDir8Y[8] = {0, 0, 1, -1, 1, -1, 1, -1};

inline size_t caveGenIdx(int x, int y, int width) {
    return static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x);
}

inline bool caveGenInBounds(int x, int y, int width, int height) {
    return x >= 0 && y >= 0 && x < width && y < height;
}

inline float caveGenClamp(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

inline float caveGenHash2(uint64_t seed, int64_t x, int64_t y) {
    uint64_t h = splitMix64(seed ^ 0x43415645ULL);
    h = splitMix64(h ^ static_cast<uint64_t>(x * 0x9E3779B185EBCA87ULL));
    h = splitMix64(h ^ static_cast<uint64_t>(y * 0xC2B2AE3D27D4EB4FULL));
    return static_cast<float>(h >> 40) * (1.0f / 16777216.0f);
}

float caveGenValueNoise(uint64_t seed, float x, float y, float span) {
    const float safeSpan = std::max(0.5f, span);
    const float gx = x / safeSpan;
    const float gy = y / safeSpan;
    const float x0f = std::floor(gx);
    const float y0f = std::floor(gy);
    const int64_t x0 = static_cast<int64_t>(x0f);
    const int64_t y0 = static_cast<int64_t>(y0f);
    const float fx = gx - x0f;
    const float fy = gy - y0f;
    const float tx = fx * fx * (3.0f - 2.0f * fx);
    const float ty = fy * fy * (3.0f - 2.0f * fy);
    const float a = caveGenHash2(seed, x0, y0);
    const float b = caveGenHash2(seed, x0 + 1, y0);
    const float c = caveGenHash2(seed, x0, y0 + 1);
    const float d = caveGenHash2(seed, x0 + 1, y0 + 1);
    const float top = a + (b - a) * tx;
    const float bot = c + (d - c) * tx;
    return top + (bot - top) * ty;
}

float caveGenFbm(uint64_t seed, float x, float y, float span) {
    const float n0 = caveGenValueNoise(seed, x, y, span);
    const float n1 = caveGenValueNoise(splitMix64(seed ^ 0x51A1ULL), x, y, span * 0.5f);
    return n0 * 0.67f + n1 * 0.33f;
}

bool caveGenTerrainWalkable(CellTerrain t) {
    return t != CellTerrain::Rock && t != CellTerrain::Water && t != CellTerrain::Air;
}

bool caveGenIsOpenExterior(const CaveMapInput& in, int x, int y) {
    if (!caveGenInBounds(x, y, in.width_, in.height_)) {
        return false;
    }
    const size_t i = caveGenIdx(x, y, in.width_);
    if (!in.riverMask_.empty() && in.riverMask_[i] != 0) {
        return false;
    }
    const CellTerrain t = in.terrain_[i];
    return t == CellTerrain::Soil || t == CellTerrain::Sand || t == CellTerrain::RoughStone;
}

float caveGenDirToYawDeg(float dx, float dy) {
    // Models face -Y at yaw 0; yaw is CCW degrees about +Z.
    // Facing (dx, dy) means rotating (0, -1) by yaw: (sin(yaw), -cos(yaw)) = (dx, dy)
    float deg = std::atan2(dx, -dy) * kCaveGenRadToDeg;
    while (deg < 0.0f) {
        deg += 360.0f;
    }
    while (deg >= 360.0f) {
        deg -= 360.0f;
    }
    return deg;
}

float caveGenJsonFloat(const nlohmann::json& j, const char* key, float fallback) {
    if (j.is_object() && j.contains(key) && j[key].is_number()) {
        return j[key].get<float>();
    }
    return fallback;
}

int caveGenJsonInt(const nlohmann::json& j, const char* key, int fallback) {
    if (j.is_object() && j.contains(key) && j[key].is_number()) {
        return j[key].get<int>();
    }
    return fallback;
}

std::array<float, 3> caveGenJsonRgb(const nlohmann::json& j, const char* key, std::array<float, 3> fallback) {
    if (j.is_object() && j.contains(key) && j[key].is_array() && j[key].size() == 3) {
        return {{j[key][0].get<float>(), j[key][1].get<float>(), j[key][2].get<float>()}};
    }
    return fallback;
}

PropAnchor caveGenParseAnchor(const std::string& s) {
    if (s == "ceiling") {
        return PropAnchor::Ceiling;
    }
    if (s == "wall") {
        return PropAnchor::Wall;
    }
    if (s == "rail") {
        return PropAnchor::Rail;
    }
    if (s == "decal") {
        return PropAnchor::Decal;
    }
    if (s == "rock_top") {
        return PropAnchor::RockTop;
    }
    return PropAnchor::Floor;
}

uint8_t caveGenOreTint(OreKind ore) {
    switch (ore) {
        case OreKind::Steel: return 140;
        case OreKind::Copper: return 210;
        case OreKind::Silver: return 235;
        case OreKind::Components: return 170;
        case OreKind::Gold: return 250;
        case OreKind::Jade: return 90;
        case OreKind::Plasteel: return 220;
        case OreKind::Uranium: return 60;
        case OreKind::None:
        default: return 128;
    }
}

struct CaveGenBox2D {
    float minX = 0.0f;
    float maxX = 0.0f;
    float minY = 0.0f;
    float maxY = 0.0f;
};

struct CaveGenChamber {
    float x = 0.0f;
    float y = 0.0f;
    float radius = 3.0f;
    bool hasSkylight = false;
    bool hasPool = false;
    bool hasGuano = false;
    bool hasHive = false;
};

struct CaveGenMineDrift {
    float startX = 0.0f;
    float startY = 0.0f;
    float dirX = 1.0f;
    float dirY = 0.0f;
    float lengthM = 20.0f;
    float floorZ = 15.0f;
    bool working = false;
    bool collapsed = false;
    float collapseAtM = 0.0f;
};

struct CaveGenWork {
    const CaveMapInput& in;
    const CaveRules& rules;
    CaveOutput out;
    std::vector<uint8_t> protectedMask;  // 1 = river/waterfall/edge buffer: never carve
    std::vector<uint8_t> corridorMask;   // 1 = central walkable lane: never place blocking props
    std::vector<uint8_t> supportMask;    // 1 = solid rock OR placed roof-support column/timber
    std::vector<int32_t> clusterId;      // >= 0 for rock clusters >= minRockClusterCells
    std::vector<int32_t> clusterSize;
    std::vector<CaveGenBox2D> solidBoxes;  // footprint AABBs of placed solid blocking props
    std::vector<CaveGenChamber> chambers;
    std::vector<CaveGenMineDrift> mineDrifts;
    std::vector<std::pair<float, float>> skylights;
    std::vector<std::pair<float, float>> ventShafts;

    CaveGenWork(const CaveMapInput& inputArg, const CaveRules& rulesArg) : in(inputArg), rules(rulesArg) {
        const int w = inputArg.width_;
        const int h = inputArg.height_;
        const size_t n = static_cast<size_t>(w) * static_cast<size_t>(h);
        out.width_ = w;
        out.height_ = h;
        out.chunksX_ = (w + kCaveChunkM - 1) / kCaveChunkM;
        out.chunksY_ = (h + kCaveChunkM - 1) / kCaveChunkM;
        out.seed_ = inputArg.seed_;
        out.waterTable_ = inputArg.waterTable_;
        out.terrain_ = inputArg.terrain_;
        out.roof_ = inputArg.roof_;
        out.groundHeight_ = inputArg.groundHeight_;
        out.rockHeight_ = inputArg.rockHeight_;
        out.cellZone_.assign(n, CaveZone::None);
        out.darkness_.assign(n, 0);
        out.distFromEntrance_.assign(n, 9999.0f);
        out.surfaceGroup_.assign(n, CaveSurface::WetLimestone);
        out.surfaceBlend_.resize(n);
        out.chunks_.resize(static_cast<size_t>(out.chunksX_) * static_cast<size_t>(out.chunksY_));

        protectedMask.assign(n, 0);
        corridorMask.assign(n, 0);
        supportMask.assign(n, 0);
        clusterId.assign(n, -1);
    }
};

CaveGenBox2D caveGenFootprintBox(float x, float y, float sx, float sy, float yawDeg) {
    const float rad = yawDeg * kCaveGenDegToRad;
    const float c = std::abs(std::cos(rad));
    const float s = std::abs(std::sin(rad));
    const float hx = 0.5f * (sx * c + sy * s);
    const float hy = 0.5f * (sx * s + sy * c);
    return CaveGenBox2D{x - hx, x + hx, y - hy, y + hy};
}

bool caveGenBoxesOverlap(const CaveGenBox2D& a, const CaveGenBox2D& b, float pad = 0.05f) {
    return !(a.maxX + pad <= b.minX || b.maxX + pad <= a.minX || a.maxY + pad <= b.minY || b.maxY + pad <= a.minY);
}

bool caveGenCanPlaceSolid(const CaveGenWork& w, float x, float y, float sx, float sy, float yawDeg,
                          bool allowCorridor = false) {
    const int gx = static_cast<int>(std::floor(x));
    const int gy = static_cast<int>(std::floor(y));
    if (!caveGenInBounds(gx, gy, w.out.width_, w.out.height_)) {
        return false;
    }
    const size_t ci = caveGenIdx(gx, gy, w.out.width_);
    if (!allowCorridor && w.corridorMask[ci] != 0) {
        return false;
    }
    const CaveGenBox2D box = caveGenFootprintBox(x, y, sx, sy, yawDeg);
    for (const CaveGenBox2D& existing : w.solidBoxes) {
        if (caveGenBoxesOverlap(box, existing, 0.04f)) {
            return false;
        }
    }
    return true;
}

bool caveGenTryAddPiece(CaveGenWork& w, int propIndex, float x, float y, float z, float yawDeg, float leanDeg,
                        float scaleX, float scaleY, float scaleZ, uint8_t moss, uint8_t wet, uint8_t weather,
                        uint8_t tint, bool allowCorridor = false, bool registerSolid = true,
                        size_t* outPieceIdx = nullptr) {
    if (propIndex < 0 || static_cast<size_t>(propIndex) >= w.rules.props_.size()) {
        return false;
    }
    const PropDef& def = w.rules.props_[static_cast<size_t>(propIndex)];
    const float sx = std::max(0.05f, def.sizeX_ * scaleX);
    const float sy = std::max(0.05f, def.sizeY_ * scaleY);
    const float sz = std::max(0.05f, def.sizeZ_ * scaleZ);
    const int gx = static_cast<int>(std::floor(x));
    const int gy = static_cast<int>(std::floor(y));
    if (!caveGenInBounds(gx, gy, w.out.width_, w.out.height_)) {
        return false;
    }
    if (def.blocksWalk_ && registerSolid) {
        if (!caveGenCanPlaceSolid(w, x, y, sx, sy, yawDeg, allowCorridor)) {
            return false;
        }
        w.solidBoxes.push_back(caveGenFootprintBox(x, y, sx, sy, yawDeg));
    }
    CavePiece piece;
    piece.kind_ = static_cast<uint16_t>(propIndex);
    piece.moss_ = moss;
    piece.wet_ = wet;
    piece.weather_ = weather;
    piece.tint_ = tint;
    piece.x_ = x;
    piece.y_ = y;
    piece.z_ = z;
    piece.yawDeg_ = yawDeg;
    piece.leanDeg_ = leanDeg;
    piece.sx_ = sx;
    piece.sy_ = sy;
    piece.sz_ = sz;
    piece.anchor_ = def.anchor_;
    piece.blocksWalk_ = def.blocksWalk_;
    piece.emitsLight_ = def.emitsLight_;
    if (outPieceIdx != nullptr) {
        *outPieceIdx = w.out.pieces_.size();
    }
    w.out.pieces_.push_back(piece);
    return true;
}

bool caveGenFindAdjacentRockDir(const CaveOutput& out, int x, int y, int& outDx, int& outDy) {
    for (int d = 0; d < 4; ++d) {
        const int nx = x + kCaveGenDirX[d];
        const int ny = y + kCaveGenDirY[d];
        if (caveGenInBounds(nx, ny, out.width_, out.height_) &&
            out.terrain_[caveGenIdx(nx, ny, out.width_)] == CellTerrain::Rock) {
            outDx = kCaveGenDirX[d];
            outDy = kCaveGenDirY[d];
            return true;
        }
    }
    return false;
}

// ---------- Pass 1: Site & Geology Analysis ----------
void caveGenAnalyzeSite(CaveGenWork& w) {
    const int width = w.in.width_;
    const int height = w.in.height_;
    const int margin = std::max(1, w.rules.mapEdgeMarginM_);
    const int riverBuf = static_cast<int>(std::ceil(w.rules.riverBufferM_));

    // Mark map edge margin
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const size_t i = caveGenIdx(x, y, width);
            if (x < margin || y < margin || x >= width - margin || y >= height - margin) {
                w.protectedMask[i] = 1;
            }
            if (w.in.terrain_[i] == CellTerrain::Rock) {
                w.supportMask[i] = 1;
            }
        }
    }

    // Protect river channels & banks
    if (w.in.riverMask_.size() == static_cast<size_t>(width) * static_cast<size_t>(height)) {
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                if (w.in.riverMask_[caveGenIdx(x, y, width)] == 0) {
                    continue;
                }
                const int y0 = std::max(0, y - riverBuf);
                const int y1 = std::min(height - 1, y + riverBuf);
                const int x0 = std::max(0, x - riverBuf);
                const int x1 = std::min(width - 1, x + riverBuf);
                for (int ny = y0; ny <= y1; ++ny) {
                    for (int nx = x0; nx <= x1; ++nx) {
                        const float d = std::hypot(static_cast<float>(nx - x), static_cast<float>(ny - y));
                        if (d <= w.rules.riverBufferM_) {
                            w.protectedMask[caveGenIdx(nx, ny, width)] = 1;
                        }
                    }
                }
            }
        }
    }

    // Protect waterfalls (lip and plunge pool)
    const float wfBuf = w.rules.waterfallBufferM_;
    for (const WaterfallZone& wf : w.in.waterfalls_) {
        const float poolGuard = wf.poolRadiusM_ + wfBuf;
        const int minX = std::max(0, static_cast<int>(std::floor(std::min(wf.lipX_ - wfBuf, wf.poolX_ - poolGuard))));
        const int maxX = std::min(width - 1, static_cast<int>(std::ceil(std::max(wf.lipX_ + wfBuf, wf.poolX_ + poolGuard))));
        const int minY = std::max(0, static_cast<int>(std::floor(std::min(wf.lipY_ - wfBuf, wf.poolY_ - poolGuard))));
        const int maxY = std::min(height - 1, static_cast<int>(std::ceil(std::max(wf.lipY_ + wfBuf, wf.poolY_ + poolGuard))));
        for (int y = minY; y <= maxY; ++y) {
            for (int x = minX; x <= maxX; ++x) {
                const float dl = std::hypot(static_cast<float>(x) + 0.5f - wf.lipX_, static_cast<float>(y) + 0.5f - wf.lipY_);
                const float dp = std::hypot(static_cast<float>(x) + 0.5f - wf.poolX_, static_cast<float>(y) + 0.5f - wf.poolY_);
                if (dl <= wfBuf || dp <= poolGuard) {
                    w.protectedMask[caveGenIdx(x, y, width)] = 1;
                }
            }
        }
    }

    // Connected components of Terrain::Rock (RimWorld GenStep_Caves cluster rule: >= 300 cells)
    std::vector<uint8_t> visited(static_cast<size_t>(width) * static_cast<size_t>(height), 0);
    std::vector<int> q;
    q.reserve(1024);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const size_t start = caveGenIdx(x, y, width);
            if (visited[start] != 0 || w.in.terrain_[start] != CellTerrain::Rock) {
                continue;
            }
            visited[start] = 1;
            q.clear();
            q.push_back(static_cast<int>(start));
            size_t head = 0;
            while (head < q.size()) {
                const int cur = q[head++];
                const int cx = cur % width;
                const int cy = cur / width;
                for (int d = 0; d < 4; ++d) {
                    const int nx = cx + kCaveGenDirX[d];
                    const int ny = cy + kCaveGenDirY[d];
                    if (!caveGenInBounds(nx, ny, width, height)) {
                        continue;
                    }
                    const size_t ni = caveGenIdx(nx, ny, width);
                    if (visited[ni] == 0 && w.in.terrain_[ni] == CellTerrain::Rock) {
                        visited[ni] = 1;
                        q.push_back(static_cast<int>(ni));
                    }
                }
            }
            if (static_cast<int>(q.size()) >= w.rules.minRockClusterCells_) {
                const int cid = static_cast<int>(w.clusterSize.size());
                w.clusterSize.push_back(static_cast<int>(q.size()));
                for (const int idx : q) {
                    w.clusterId[static_cast<size_t>(idx)] = cid;
                }
            }
        }
    }
}

// ---------- Pass 2: Natural Cave Tunnels (RimWorld GenStep_Caves) ----------
struct CaveGenTunnelJob {
    float x = 0.0f;
    float y = 0.0f;
    float dirRad = 0.0f;
    float widthM = 3.0f;
    float baseGroundZ = 15.0f;
    int depth = 0;
    int clusterId = 0;
    int maxSteps = 60;
    uint32_t tunnelTag = 1;
};

bool caveGenCarveCell(CaveGenWork& w, int x, int y, CaveZone zone, CellTerrain newTerrain, CellRoof newRoof,
                      float floorZ, bool markCorridor) {
    if (!caveGenInBounds(x, y, w.out.width_, w.out.height_)) {
        return false;
    }
    const size_t i = caveGenIdx(x, y, w.out.width_);
    if (w.protectedMask[i] != 0) {
        return false;
    }
    if (w.out.terrain_[i] == CellTerrain::Rock) {
        w.out.terrain_[i] = newTerrain;
        w.out.roof_[i] = newRoof;
        w.out.groundHeight_[i] = floorZ;
        w.out.cellZone_[i] = zone;
        w.supportMask[i] = 0;
        if (markCorridor) {
            w.corridorMask[i] = 1;
        }
        return true;
    }
    // Allow updating floor/zone of already-carved natural cave cells when widening a chamber or opening a skylight
    if (w.out.cellZone_[i] != CaveZone::None &&
        (zone == CaveZone::Chamber || zone == CaveZone::Skylight || zone == CaveZone::Cenote ||
         zone == CaveZone::MineAdit || zone == CaveZone::QuarryBench || zone == CaveZone::QuarryRamp)) {
        w.out.terrain_[i] = newTerrain;
        w.out.roof_[i] = newRoof;
        w.out.groundHeight_[i] = floorZ;
        w.out.cellZone_[i] = zone;
        if (markCorridor) {
            w.corridorMask[i] = 1;
        }
        return false;
    }
    return false;
}

void caveGenCarveNaturalTunnels(CaveGenWork& w) {
    if (w.clusterSize.empty() || w.rules.maxTotalTunnels_ <= 0) {
        return;
    }
    const int width = w.out.width_;
    const int height = w.out.height_;
    Rng rng(splitMix64(w.in.seed_ ^ 0x54554E4EULL), kCaveGenStreamTunnels);
    const uint64_t steerSeed = splitMix64(w.in.seed_ ^ 0x53544545ULL);
    const uint64_t widthSeed = splitMix64(w.in.seed_ ^ 0x57494454ULL);

    // Track which tunnel carved each cell so parallel tunnels keep minTunnelSeparationM apart
    std::vector<uint32_t> carvedBy(static_cast<size_t>(width) * static_cast<size_t>(height), 0);
    std::vector<std::pair<float, float>> usedStarts;
    int totalTunnels = 0;
    uint32_t nextTag = 1;

    struct MouthCandidate {
        int rx = 0;
        int ry = 0;
        int ex = 0;
        int ey = 0;
        float dirRad = 0.0f;
        float floorZ = 15.0f;
        float cliffH = 4.0f;
    };

    for (size_t cid = 0; cid < w.clusterSize.size() && totalTunnels < w.rules.maxTotalTunnels_; ++cid) {
        const float expected = static_cast<float>(w.clusterSize[cid]) / std::max(100.0f, w.rules.tunnelsPerRockCells_);
        const int wanted = std::clamp(static_cast<int>(std::round(expected)), 1, w.rules.maxTunnelsPerCluster_);

        // Gather valid cliff-foot mouth candidates adjacent to lowland open exterior ground (never flat tops)
        std::vector<MouthCandidate> candidates;
        std::vector<MouthCandidate> fallbackCandidates;
        for (int y = w.rules.mapEdgeMarginM_ + 1; y < height - w.rules.mapEdgeMarginM_ - 1; ++y) {
            for (int x = w.rules.mapEdgeMarginM_ + 1; x < width - w.rules.mapEdgeMarginM_ - 1; ++x) {
                const size_t i = caveGenIdx(x, y, width);
                if (w.clusterId[i] != static_cast<int32_t>(cid) || w.protectedMask[i] != 0) {
                    continue;
                }
                const float rockH = w.in.rockHeight_[i];
                for (int d = 0; d < 4; ++d) {
                    const int ex = x + kCaveGenDirX[d];
                    const int ey = y + kCaveGenDirY[d];
                    if (!caveGenIsOpenExterior(w.in, ex, ey)) {
                        continue;
                    }
                    const size_t ei = caveGenIdx(ex, ey, width);
                    if (w.protectedMask[ei] != 0) {
                        continue;
                    }
                    // Verify exterior apron is lowland (not perched atop a sharp drop/plateau)
                    bool flatApron = true;
                    const float exZ = w.in.groundHeight_[ei];
                    for (int ad = 0; ad < 4; ++ad) {
                        const int ax = ex + kCaveGenDirX[ad];
                        const int ay = ey + kCaveGenDirY[ad];
                        if (caveGenInBounds(ax, ay, width, height) && w.in.terrain_[caveGenIdx(ax, ay, width)] != CellTerrain::Rock) {
                            if (std::abs(w.in.groundHeight_[caveGenIdx(ax, ay, width)] - exZ) > w.rules.entranceMaxGroundStepM_) {
                                flatApron = false;
                                break;
                            }
                        }
                    }
                    if (!flatApron) {
                        continue;
                    }
                    // Verify rock continues inward at least 4 cells and rises behind the portal
                    const int inDx = -kCaveGenDirX[d];
                    const int inDy = -kCaveGenDirY[d];
                    bool deepEnough = true;
                    float peakBehind = rockH;
                    for (int step = 1; step <= 4; ++step) {
                        const int tx = x + inDx * step;
                        const int ty = y + inDy * step;
                        if (!caveGenInBounds(tx, ty, width, height) ||
                            w.in.terrain_[caveGenIdx(tx, ty, width)] != CellTerrain::Rock ||
                            w.protectedMask[caveGenIdx(tx, ty, width)] != 0) {
                            deepEnough = false;
                            break;
                        }
                        peakBehind = std::max(peakBehind, w.in.rockHeight_[caveGenIdx(tx, ty, width)]);
                    }
                    if (!deepEnough) {
                        continue;
                    }
                    MouthCandidate cand;
                    cand.rx = x;
                    cand.ry = y;
                    cand.ex = ex;
                    cand.ey = ey;
                    cand.dirRad = std::atan2(static_cast<float>(inDy), static_cast<float>(inDx));
                    cand.floorZ = exZ;
                    cand.cliffH = std::max(rockH, peakBehind * 0.65f);
                    if (rockH >= w.rules.naturalMinCliffHeightM_ || peakBehind >= w.rules.naturalMinCliffHeightM_ + 3.0f) {
                        candidates.push_back(cand);
                    } else {
                        fallbackCandidates.push_back(cand);
                    }
                    break;
                }
            }
        }
        if (candidates.empty()) {
            candidates = std::move(fallbackCandidates);
        }
        if (candidates.empty()) {
            continue;
        }
        // Deterministic shuffle then gently bias toward taller cliff feet so entrances hug dramatic cliff bases
        for (size_t i = candidates.size(); i > 1; --i) {
            std::swap(candidates[i - 1], candidates[rng.below(static_cast<uint32_t>(i))]);
        }
        std::stable_sort(candidates.begin(), candidates.end(), [](const MouthCandidate& a, const MouthCandidate& b) {
            return (a.cliffH >= 10.0f) > (b.cliffH >= 10.0f);
        });

        int startedInCluster = 0;
        for (const MouthCandidate& cand : candidates) {
            if (startedInCluster >= wanted || totalTunnels >= w.rules.maxTotalTunnels_) {
                break;
            }
            bool tooClose = false;
            for (const auto& s : usedStarts) {
                if (std::hypot(static_cast<float>(cand.rx) - s.first, static_cast<float>(cand.ry) - s.second) <
                    w.rules.minTunnelSeparationM_ * 2.2f) {
                    tooClose = true;
                    break;
                }
            }
            if (tooClose) {
                continue;
            }
            usedStarts.emplace_back(static_cast<float>(cand.rx), static_cast<float>(cand.ry));
            ++startedInCluster;
            ++totalTunnels;

            // Record entrance
            CaveEntrance ent;
            ent.featureKind_ = FeatureKind::NaturalCave;
            ent.exteriorX_ = cand.ex;
            ent.exteriorY_ = cand.ey;
            ent.portalX_ = cand.rx;
            ent.portalY_ = cand.ry;
            ent.yawDeg_ = caveGenDirToYawDeg(static_cast<float>(cand.ex - cand.rx), static_cast<float>(cand.ey - cand.ry));
            w.out.entrances_.push_back(ent);

            // Queue root tunnel & any branches it spawns
            std::queue<CaveGenTunnelJob> jobs;
            CaveGenTunnelJob root;
            root.x = static_cast<float>(cand.rx) + 0.5f;
            root.y = static_cast<float>(cand.ry) + 0.5f;
            root.dirRad = cand.dirRad;
            root.widthM = rng.range(w.rules.initialWidthMinM_, w.rules.initialWidthMaxM_);
            root.baseGroundZ = cand.floorZ;
            root.depth = 0;
            root.clusterId = static_cast<int>(cid);
            root.maxSteps = w.rules.maxTunnelSteps_;
            root.tunnelTag = nextTag++;
            jobs.push(root);

            int cellsCarvedTotal = 0;
            double sumX = 0.0;
            double sumY = 0.0;
            int branchesSpawned = 0;

            while (!jobs.empty()) {
                CaveGenTunnelJob job = jobs.front();
                jobs.pop();

                float curX = job.x;
                float curY = job.y;
                float curDir = job.dirRad;
                float curWidth = job.widthM;
                float distTraveled = 0.0f;
                int stepsSinceBranch = 0;

                for (int step = 0; step < job.maxSteps; ++step) {
                    const float noiseW = (caveGenValueNoise(widthSeed, curX, curY, w.rules.widthNoiseSpanM_) - 0.5f) *
                                         2.0f * w.rules.widthNoiseAmpM_;
                    const float effWidth = caveGenClamp(curWidth + noiseW, w.rules.minTunnelWidthM_, w.rules.maxTunnelWidthM_);
                    const float radius = effWidth * 0.5f;

                    const int minX = static_cast<int>(std::floor(curX - radius - 0.5f));
                    const int maxX = static_cast<int>(std::ceil(curX + radius + 0.5f));
                    const int minY = static_cast<int>(std::floor(curY - radius - 0.5f));
                    const int maxY = static_cast<int>(std::ceil(curY + radius + 0.5f));

                    // Check if we hit protected area or another unrelated tunnel too closely
                    bool hitProtected = false;
                    bool hitOtherTunnel = false;
                    const int cxCell = static_cast<int>(std::floor(curX));
                    const int cyCell = static_cast<int>(std::floor(curY));
                    if (!caveGenInBounds(cxCell, cyCell, width, height) ||
                        w.protectedMask[caveGenIdx(cxCell, cyCell, width)] != 0) {
                        hitProtected = true;
                    }
                    if (!hitProtected && step > 4) {
                        const int sepR = static_cast<int>(std::ceil(w.rules.minTunnelSeparationM_ * 0.5f));
                        for (int sy = std::max(0, cyCell - sepR); sy <= std::min(height - 1, cyCell + sepR); ++sy) {
                            for (int sx = std::max(0, cxCell - sepR); sx <= std::min(width - 1, cxCell + sepR); ++sx) {
                                const uint32_t tag = carvedBy[caveGenIdx(sx, sy, width)];
                                if (tag != 0 && tag != job.tunnelTag) {
                                    hitOtherTunnel = true;
                                    break;
                                }
                            }
                            if (hitOtherTunnel) {
                                break;
                            }
                        }
                    }
                    if (hitProtected || (hitOtherTunnel && step > 8)) {
                        break;
                    }

                    // Carve tunnel cross-section
                    int carvedThisStep = 0;
                    for (int y = minY; y <= maxY; ++y) {
                        for (int x = minX; x <= maxX; ++x) {
                            if (!caveGenInBounds(x, y, width, height)) {
                                continue;
                            }
                            const float d = std::hypot(static_cast<float>(x) + 0.5f - curX,
                                                       static_cast<float>(y) + 0.5f - curY);
                            if (d <= radius) {
                                const size_t ci = caveGenIdx(x, y, width);
                                if (w.in.terrain_[ci] == CellTerrain::Rock && w.protectedMask[ci] == 0) {
                                    const bool onSpine = (d <= std::max(0.85f, radius * 0.45f));
                                    const float floorZ = job.baseGroundZ + 0.08f * (caveGenFbm(steerSeed, static_cast<float>(x), static_cast<float>(y), 12.0f) - 0.5f);
                                    if (caveGenCarveCell(w, x, y, CaveZone::NaturalTunnel, CellTerrain::RoughStone,
                                                         CellRoof::Thick, floorZ, onSpine)) {
                                        carvedBy[ci] = job.tunnelTag;
                                        ++carvedThisStep;
                                        ++cellsCarvedTotal;
                                        sumX += static_cast<double>(x) + 0.5;
                                        sumY += static_cast<double>(y) + 0.5;
                                    }
                                }
                            }
                        }
                    }
                    // Ensure portal cell and first step always carve open
                    if (step == 0) {
                        caveGenCarveCell(w, cand.rx, cand.ry, CaveZone::NaturalTunnel, CellTerrain::RoughStone,
                                         CellRoof::Thick, job.baseGroundZ, true);
                        carvedBy[caveGenIdx(cand.rx, cand.ry, width)] = job.tunnelTag;
                    }

                    // Occasional chamber widening deep inside the mountain
                    if (distTraveled >= w.rules.chamberMinDistFromEntranceM_ && step >= 10 && (step % 10 == 0) &&
                        rng.unit() < w.rules.chamberChance_) {
                        const float chR = rng.range(w.rules.chamberRadiusMinM_, w.rules.chamberRadiusMaxM_);
                        bool chamberFits = true;
                        const int cMinX = static_cast<int>(std::floor(curX - chR - 1.0f));
                        const int cMaxX = static_cast<int>(std::ceil(curX + chR + 1.0f));
                        const int cMinY = static_cast<int>(std::floor(curY - chR - 1.0f));
                        const int cMaxY = static_cast<int>(std::ceil(curY + chR + 1.0f));
                        for (int y = cMinY; y <= cMaxY && chamberFits; ++y) {
                            for (int x = cMinX; x <= cMaxX; ++x) {
                                if (!caveGenInBounds(x, y, width, height) ||
                                    w.protectedMask[caveGenIdx(x, y, width)] != 0) {
                                    chamberFits = false;
                                    break;
                                }
                            }
                        }
                        if (chamberFits) {
                            int chCells = 0;
                            for (int y = cMinY; y <= cMaxY; ++y) {
                                for (int x = cMinX; x <= cMaxX; ++x) {
                                    const float d = std::hypot(static_cast<float>(x) + 0.5f - curX,
                                                               static_cast<float>(y) + 0.5f - curY);
                                    const float edgeN = 0.85f + 0.30f * caveGenValueNoise(widthSeed ^ 0xCC11ULL, static_cast<float>(x), static_cast<float>(y), 5.0f);
                                    if (d <= chR * edgeN) {
                                        const size_t ci = caveGenIdx(x, y, width);
                                        if (w.in.terrain_[ci] == CellTerrain::Rock && w.protectedMask[ci] == 0) {
                                            const bool onSpine = (d <= 1.2f);
                                            const float floorZ = job.baseGroundZ - 0.12f * (1.0f - d / std::max(1.0f, chR));
                                            if (caveGenCarveCell(w, x, y, CaveZone::Chamber, CellTerrain::RoughStone,
                                                                 CellRoof::Thick, floorZ, onSpine)) {
                                                carvedBy[ci] = job.tunnelTag;
                                                ++cellsCarvedTotal;
                                                ++chCells;
                                                sumX += static_cast<double>(x) + 0.5;
                                                sumY += static_cast<double>(y) + 0.5;
                                            }
                                        }
                                    }
                                }
                            }
                            if (chCells >= 12) {
                                CaveGenChamber ch;
                                ch.x = curX;
                                ch.y = curY;
                                ch.radius = chR;
                                w.chambers.push_back(ch);
                            }
                        }
                    }

                    // Branching (RimWorld GenStep_Caves: 10% per step after minDistBeforeBranchM)
                    if (distTraveled >= w.rules.minDistBeforeBranchM_ && stepsSinceBranch >= 5 &&
                        job.depth < w.rules.maxBranchDepth_ && branchesSpawned < w.rules.maxBranchesPerTunnel_ &&
                        curWidth * w.rules.branchWidthFactor_ >= w.rules.minTunnelWidthM_ &&
                        rng.unit() < w.rules.branchChancePerStep_) {
                        CaveGenTunnelJob br;
                        br.x = curX;
                        br.y = curY;
                        const float turnSign = (rng.below(2) == 0) ? 1.0f : -1.0f;
                        br.dirRad = curDir + turnSign * rng.range(0.65f, 1.35f);
                        br.widthM = curWidth * w.rules.branchWidthFactor_;
                        br.baseGroundZ = job.baseGroundZ;
                        br.depth = job.depth + 1;
                        br.clusterId = job.clusterId;
                        br.maxSteps = std::max(12, job.maxSteps - step);
                        br.tunnelTag = job.tunnelTag;  // share tag with parent so branch joins cleanly
                        jobs.push(br);
                        ++branchesSpawned;
                        stepsSinceBranch = 0;
                    }

                    // Advance worm
                    const float steerN = (caveGenValueNoise(steerSeed + static_cast<uint64_t>(job.tunnelTag * 31u),
                                                            curX, curY, w.rules.directionNoiseSpanM_) - 0.5f) * 2.0f;
                    curDir += steerN * w.rules.directionChangeSpeedRad_ * 3.0f;
                    curX += std::cos(curDir) * w.rules.stepLengthM_;
                    curY += std::sin(curDir) * w.rules.stepLengthM_;
                    curWidth -= w.rules.widthDecayPerStepM_;
                    distTraveled += w.rules.stepLengthM_;
                    ++stepsSinceBranch;

                    if (curWidth < w.rules.minTunnelWidthM_) {
                        break;
                    }
                    // If we broke out of the mountain back into exterior open ground after travelling inside, stop cleanly
                    const int nxCell = static_cast<int>(std::floor(curX));
                    const int nyCell = static_cast<int>(std::floor(curY));
                    if (step > 6 && caveGenIsOpenExterior(w.in, nxCell, nyCell) && carvedThisStep == 0) {
                        CaveEntrance exitEnt;
                        exitEnt.featureKind_ = FeatureKind::NaturalCave;
                        exitEnt.exteriorX_ = nxCell;
                        exitEnt.exteriorY_ = nyCell;
                        exitEnt.portalX_ = cxCell;
                        exitEnt.portalY_ = cyCell;
                        exitEnt.yawDeg_ = caveGenDirToYawDeg(static_cast<float>(nxCell - cxCell),
                                                             static_cast<float>(nyCell - cyCell));
                        w.out.entrances_.push_back(exitEnt);
                        break;
                    }
                }
            }

            if (cellsCarvedTotal > 0) {
                CaveFeatureSummary feat;
                feat.kind_ = FeatureKind::NaturalCave;
                feat.centerX_ = static_cast<float>(sumX / static_cast<double>(cellsCarvedTotal));
                feat.centerY_ = static_cast<float>(sumY / static_cast<double>(cellsCarvedTotal));
                feat.radiusM_ = std::sqrt(static_cast<float>(cellsCarvedTotal) / kCaveGenPi);
                feat.cellsCarved_ = cellsCarvedTotal;
                w.out.features_.push_back(feat);
            }
        }
    }
}

// Guarantees every Roof::Thick carved cell has a rock wall or natural flowstone support column within 6.9 m.
void caveGenEnforceRoofSupport(CaveGenWork& w) {
    const int width = w.out.width_;
    const int height = w.out.height_;
    const int colKind = w.rules.findPropIndex("Cave_Flowstone_Column");
    const float maxSafeDist = std::min(w.rules.safeSpanMaxRadiusM_, w.rules.roofSupportRadiusM_ - 0.6f);
    const int searchR = static_cast<int>(std::ceil(w.rules.roofSupportRadiusM_)) + 1;

    for (int iter = 0; iter < 64; ++iter) {
        int worstX = -1;
        int worstY = -1;
        float worstDist = 0.0f;

        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const size_t i = caveGenIdx(x, y, width);
                if (w.out.roof_[i] != CellRoof::Thick || w.out.terrain_[i] == CellTerrain::Rock || w.supportMask[i] != 0) {
                    continue;
                }
                float minD = 999.0f;
                const int y0 = std::max(0, y - searchR);
                const int y1 = std::min(height - 1, y + searchR);
                const int x0 = std::max(0, x - searchR);
                const int x1 = std::min(width - 1, x + searchR);
                for (int ny = y0; ny <= y1; ++ny) {
                    for (int nx = x0; nx <= x1; ++nx) {
                        if (w.supportMask[caveGenIdx(nx, ny, width)] != 0) {
                            const float d = std::hypot(static_cast<float>(nx - x), static_cast<float>(ny - y));
                            if (d < minD) {
                                minD = d;
                            }
                        }
                    }
                }
                if (minD > maxSafeDist && minD > worstDist) {
                    worstDist = minD;
                    worstX = x;
                    worstY = y;
                }
            }
        }
        if (worstX < 0) {
            break;
        }
        // Try to pick a non-corridor cell within 1 cell of worst, else use worst itself
        int placeX = worstX;
        int placeY = worstY;
        if (w.corridorMask[caveGenIdx(placeX, placeY, width)] != 0) {
            for (int d = 0; d < 8; ++d) {
                const int nx = worstX + kCaveGenDir8X[d];
                const int ny = worstY + kCaveGenDir8Y[d];
                if (caveGenInBounds(nx, ny, width, height)) {
                    const size_t ni = caveGenIdx(nx, ny, width);
                    if (w.out.terrain_[ni] != CellTerrain::Rock && w.out.roof_[ni] == CellRoof::Thick &&
                        w.corridorMask[ni] == 0 && w.supportMask[ni] == 0) {
                        placeX = nx;
                        placeY = ny;
                        break;
                    }
                }
            }
        }
        const size_t pi = caveGenIdx(placeX, placeY, width);
        w.supportMask[pi] = 1;
        const float px = static_cast<float>(placeX) + 0.5f;
        const float py = static_cast<float>(placeY) + 0.5f;
        const float pz = w.out.groundHeight_[pi];
        const float colScaleZ = w.rules.ceilingHeightM_ / 4.0f;
        caveGenTryAddPiece(w, colKind, px, py, pz, 0.0f, 0.0f, 1.0f, 1.0f, colScaleZ, 20, 180, 90, 140, true, true);
    }
}

// ---------- Pass 3: Tropical Karst (Cenotes, River Caves, Sea Caves, Skylights, Collapsed Entrances) ----------
void caveGenCarveCenotes(CaveGenWork& w, Rng& rng) {
    if (!w.in.enableKarst_ || w.rules.cenoteMaxCount_ <= 0) {
        return;
    }
    const int width = w.out.width_;
    const int height = w.out.height_;
    int placed = 0;
    std::vector<std::pair<float, float>> cenoteCenters;

    const int fernA = w.rules.findPropIndex("SM_BostonFern_01");
    const int fernB = w.rules.findPropIndex("SM_SilverLadyFern_01");
    const int mossA = w.rules.findPropIndex("SM_CustomMoss_01");
    const int rimA = w.rules.findPropIndex("Pool_Rim_A");
    const int rimB = w.rules.findPropIndex("Pool_Rim_B");

    for (int attempt = 0; attempt < 90 && placed < w.rules.cenoteMaxCount_; ++attempt) {
        const float radius = rng.range(w.rules.cenoteRadiusMinM_, w.rules.cenoteRadiusMaxM_);
        const int pad = static_cast<int>(std::ceil(radius + w.rules.cenoteMinRockMarginM_));
        if (width <= 2 * pad + 2 || height <= 2 * pad + 2) {
            break;
        }
        const int cx = pad + static_cast<int>(rng.below(static_cast<uint32_t>(width - 2 * pad)));
        const int cy = pad + static_cast<int>(rng.below(static_cast<uint32_t>(height - 2 * pad)));
        const size_t ci = caveGenIdx(cx, cy, width);
        if (w.in.terrain_[ci] != CellTerrain::Rock || w.protectedMask[ci] != 0) {
            continue;
        }
        bool spaced = true;
        for (const auto& c : cenoteCenters) {
            if (std::hypot(static_cast<float>(cx) - c.first, static_cast<float>(cy) - c.second) < radius * 3.0f) {
                spaced = false;
                break;
            }
        }
        if (!spaced) {
            continue;
        }

        // Require mostly solid rock footprint and zero protected cells
        int rockCount = 0;
        int totalCount = 0;
        bool clean = true;
        const int rCheck = static_cast<int>(std::ceil(radius + 2.0f));
        for (int y = cy - rCheck; y <= cy + rCheck && clean; ++y) {
            for (int x = cx - rCheck; x <= cx + rCheck; ++x) {
                if (!caveGenInBounds(x, y, width, height)) {
                    clean = false;
                    break;
                }
                const float d = std::hypot(static_cast<float>(x - cx), static_cast<float>(y - cy));
                if (d > radius + 2.0f) {
                    continue;
                }
                const size_t idx = caveGenIdx(x, y, width);
                if (w.protectedMask[idx] != 0) {
                    clean = false;
                    break;
                }
                ++totalCount;
                if (w.out.terrain_[idx] == CellTerrain::Rock) {
                    ++rockCount;
                }
            }
        }
        if (!clean || totalCount == 0 || static_cast<float>(rockCount) / static_cast<float>(totalCount) < 0.78f) {
            continue;
        }

        // Find nearest walkable exterior or existing cave cell to link a passage so the cenote is reachable
        int bestTargetX = -1;
        int bestTargetY = -1;
        float bestTargetDist = 28.0f;
        for (int y = w.rules.mapEdgeMarginM_; y < height - w.rules.mapEdgeMarginM_; ++y) {
            for (int x = w.rules.mapEdgeMarginM_; x < width - w.rules.mapEdgeMarginM_; ++x) {
                const size_t idx = caveGenIdx(x, y, width);
                if (w.protectedMask[idx] != 0) {
                    continue;
                }
                const bool isWalkTarget = caveGenIsOpenExterior(w.in, x, y) ||
                                          (w.out.cellZone_[idx] == CaveZone::NaturalTunnel || w.out.cellZone_[idx] == CaveZone::Chamber);
                if (!isWalkTarget) {
                    continue;
                }
                const float d = std::hypot(static_cast<float>(x - cx), static_cast<float>(y - cy));
                if (d > radius + 2.0f && d < bestTargetDist) {
                    bestTargetDist = d;
                    bestTargetX = x;
                    bestTargetY = y;
                }
            }
        }
        if (bestTargetX < 0) {
            continue;
        }

        // Verify the connecting corridor does not cross any protected cell
        bool corridorSafe = true;
        const int linkSteps = static_cast<int>(std::ceil(bestTargetDist));
        for (int s = 0; s <= linkSteps; ++s) {
            const float t = static_cast<float>(s) / static_cast<float>(std::max(1, linkSteps));
            const int lx = static_cast<int>(std::round(static_cast<float>(cx) + t * static_cast<float>(bestTargetX - cx)));
            const int ly = static_cast<int>(std::round(static_cast<float>(cy) + t * static_cast<float>(bestTargetY - cy)));
            if (!caveGenInBounds(lx, ly, width, height) || w.protectedMask[caveGenIdx(lx, ly, width)] != 0) {
                corridorSafe = false;
                break;
            }
        }
        if (!corridorSafe) {
            continue;
        }

        // Carve cenote sinkhole: open sky (Roof::None), deep water core, shallow rim, walkable shelf
        const float walkR = radius;
        const float shallowR = std::max(1.8f, radius - w.rules.cenoteWalkRimWidthM_);
        const float deepR = std::max(0.8f, shallowR - w.rules.cenoteShallowRimWidthM_);
        const float rimFloorZ = w.in.waterTable_ + 0.35f;
        int carved = 0;

        for (int y = cy - rCheck; y <= cy + rCheck; ++y) {
            for (int x = cx - rCheck; x <= cx + rCheck; ++x) {
                const float d = std::hypot(static_cast<float>(x) + 0.5f - (static_cast<float>(cx) + 0.5f),
                                           static_cast<float>(y) + 0.5f - (static_cast<float>(cy) + 0.5f));
                const float wobble = 0.90f + 0.18f * caveGenValueNoise(w.in.seed_ ^ 0xCE07ULL, static_cast<float>(x), static_cast<float>(y), 4.5f);
                const float rEff = d / wobble;
                if (rEff > walkR) {
                    continue;
                }
                const size_t idx = caveGenIdx(x, y, width);
                if (w.protectedMask[idx] != 0) {
                    continue;
                }
                CellTerrain ter = CellTerrain::RoughStone;
                float z = rimFloorZ;
                if (rEff < deepR) {
                    ter = CellTerrain::Water;
                    z = w.in.waterTable_ - w.rules.cenotePoolDepthBelowTableM_;
                } else if (rEff < shallowR) {
                    ter = CellTerrain::ShallowWater;
                    z = w.in.waterTable_ - 0.35f;
                } else {
                    ter = (rng.unit() < 0.45f) ? CellTerrain::Mud : CellTerrain::RoughStone;
                    z = rimFloorZ;
                }
                const bool onWalkRim = (rEff >= shallowR && rEff <= walkR);
                w.out.terrain_[idx] = ter;
                w.out.roof_[idx] = CellRoof::None;  // open collapsed limestone sinkhole
                w.out.groundHeight_[idx] = z;
                w.out.cellZone_[idx] = CaveZone::Cenote;
                w.supportMask[idx] = 0;
                if (onWalkRim) {
                    w.corridorMask[idx] = 1;
                }
                ++carved;

                // Dress rim with ferns, moss, and wet pool boulders
                if (rEff >= shallowR + 0.3f && rEff <= walkR - 0.15f && rng.unit() < w.rules.cenoteFloraDensity_) {
                    const float px = static_cast<float>(x) + rng.range(0.25f, 0.75f);
                    const float py = static_cast<float>(y) + rng.range(0.25f, 0.75f);
                    const float yaw = rng.range(0.0f, 359.0f);
                    const uint32_t pick = rng.below(4);
                    if (pick == 0) {
                        caveGenTryAddPiece(w, fernA, px, py, z, yaw, 0.0f, 1.0f, 1.0f, 1.0f, 200, 180, 50, 128);
                    } else if (pick == 1) {
                        caveGenTryAddPiece(w, fernB, px, py, z, yaw, 0.0f, 1.0f, 1.0f, 1.0f, 200, 180, 50, 128);
                    } else if (pick == 2) {
                        caveGenTryAddPiece(w, mossA, px, py, z, yaw, 0.0f, 1.1f, 1.1f, 1.0f, 220, 200, 40, 128);
                    } else {
                        const int rimKind = (rng.below(2) == 0) ? rimA : rimB;
                        caveGenTryAddPiece(w, rimKind, px, py, z - 0.04f, yaw, 0.0f, 0.55f, 0.55f, 0.55f, 160, 210, 80, 128);
                    }
                }
            }
        }

        // Carve connecting cave tunnel from cenote rim to bestTargetX/Y so cenote is reachable
        const float targetZ = w.out.groundHeight_[caveGenIdx(bestTargetX, bestTargetY, width)];
        int portalX = -1;
        int portalY = -1;
        for (int s = 0; s <= linkSteps; ++s) {
            const float t = static_cast<float>(s) / static_cast<float>(std::max(1, linkSteps));
            const float fx = static_cast<float>(cx) + 0.5f + t * static_cast<float>(bestTargetX - cx);
            const float fy = static_cast<float>(cy) + 0.5f + t * static_cast<float>(bestTargetY - cy);
            const float distFromCenter = std::hypot(fx - (static_cast<float>(cx) + 0.5f),
                                                    fy - (static_cast<float>(cy) + 0.5f));
            if (distFromCenter < shallowR + 0.4f) {
                continue;
            }
            const float z = rimFloorZ + (targetZ - rimFloorZ) * t;
            const int bx = static_cast<int>(std::floor(fx));
            const int by = static_cast<int>(std::floor(fy));
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    if (std::abs(dx) + std::abs(dy) > 1) {
                        continue;
                    }
                    const int tx = bx + dx;
                    const int ty = by + dy;
                    if (!caveGenInBounds(tx, ty, width, height)) {
                        continue;
                    }
                    const size_t ti = caveGenIdx(tx, ty, width);
                    if (w.out.terrain_[ti] == CellTerrain::Rock && w.protectedMask[ti] == 0) {
                        caveGenCarveCell(w, tx, ty, CaveZone::NaturalTunnel, CellTerrain::RoughStone,
                                         CellRoof::Thick, z, (dx == 0 && dy == 0));
                        ++carved;
                        portalX = tx;
                        portalY = ty;
                    }
                }
            }
        }

        if (caveGenIsOpenExterior(w.in, bestTargetX, bestTargetY) && portalX >= 0) {
            CaveEntrance ent;
            ent.featureKind_ = FeatureKind::Cenote;
            ent.exteriorX_ = bestTargetX;
            ent.exteriorY_ = bestTargetY;
            ent.portalX_ = portalX;
            ent.portalY_ = portalY;
            ent.yawDeg_ = caveGenDirToYawDeg(static_cast<float>(bestTargetX - portalX),
                                             static_cast<float>(bestTargetY - portalY));
            w.out.entrances_.push_back(ent);
        }

        cenoteCenters.emplace_back(static_cast<float>(cx) + 0.5f, static_cast<float>(cy) + 0.5f);
        CaveFeatureSummary feat;
        feat.kind_ = FeatureKind::Cenote;
        feat.centerX_ = static_cast<float>(cx) + 0.5f;
        feat.centerY_ = static_cast<float>(cy) + 0.5f;
        feat.radiusM_ = radius;
        feat.cellsCarved_ = carved;
        w.out.features_.push_back(feat);
        ++placed;
    }
}

void caveGenCarveRiverCaves(CaveGenWork& w, Rng& rng) {
    if (!w.in.enableKarst_ || w.rules.riverCaveMaxCount_ <= 0 || w.in.riverMask_.empty()) {
        return;
    }
    const int width = w.out.width_;
    const int height = w.out.height_;

    struct RiverMouth {
        int rx = 0;
        int ry = 0;
        int extX = 0;
        int extY = 0;
        float dirX = 0.0f;
        float dirY = 0.0f;
    };
    std::vector<RiverMouth> mouths;

    for (int y = w.rules.mapEdgeMarginM_ + 2; y < height - w.rules.mapEdgeMarginM_ - 2; ++y) {
        for (int x = w.rules.mapEdgeMarginM_ + 2; x < width - w.rules.mapEdgeMarginM_ - 2; ++x) {
            const size_t i = caveGenIdx(x, y, width);
            if (w.out.terrain_[i] != CellTerrain::Rock || w.in.riverMask_[i] != 0) {
                continue;
            }
            // Must stay strictly clear of waterfalls
            bool nearWaterfall = false;
            for (const WaterfallZone& wf : w.in.waterfalls_) {
                if (std::hypot(static_cast<float>(x) - wf.lipX_, static_cast<float>(y) - wf.lipY_) <
                        w.rules.riverCaveWaterfallExclusionM_ ||
                    std::hypot(static_cast<float>(x) - wf.poolX_, static_cast<float>(y) - wf.poolY_) <
                        wf.poolRadiusM_ + w.rules.riverCaveWaterfallExclusionM_) {
                    nearWaterfall = true;
                    break;
                }
            }
            if (nearWaterfall) {
                continue;
            }
            // Look for river water or river bank adjacent, with solid rock behind
            for (int d = 0; d < 4; ++d) {
                const int nx = x + kCaveGenDirX[d];
                const int ny = y + kCaveGenDirY[d];
                if (!caveGenInBounds(nx, ny, width, height)) {
                    continue;
                }
                const size_t ni = caveGenIdx(nx, ny, width);
                if (w.in.riverMask_[ni] == 0) {
                    continue;
                }
                if (!caveGenTerrainWalkable(w.in.terrain_[ni])) {
                    continue;
                }
                const int inDx = -kCaveGenDirX[d];
                const int inDy = -kCaveGenDirY[d];
                bool deepRock = true;
                for (int s = 1; s <= static_cast<int>(w.rules.riverCaveMinRockDepthM_); ++s) {
                    const int tx = x + inDx * s;
                    const int ty = y + inDy * s;
                    if (!caveGenInBounds(tx, ty, width, height) ||
                        w.out.terrain_[caveGenIdx(tx, ty, width)] != CellTerrain::Rock ||
                        w.in.riverMask_[caveGenIdx(tx, ty, width)] != 0) {
                        deepRock = false;
                        break;
                    }
                }
                if (deepRock) {
                    mouths.push_back(RiverMouth{x, y, nx, ny, static_cast<float>(inDx), static_cast<float>(inDy)});
                    break;
                }
            }
        }
    }

    for (size_t i = mouths.size(); i > 1; --i) {
        std::swap(mouths[i - 1], mouths[rng.below(static_cast<uint32_t>(i))]);
    }

    int placed = 0;
    std::vector<std::pair<float, float>> used;
    for (const RiverMouth& m : mouths) {
        if (placed >= w.rules.riverCaveMaxCount_) {
            break;
        }
        bool tooClose = false;
        for (const auto& u : used) {
            if (std::hypot(static_cast<float>(m.rx) - u.first, static_cast<float>(m.ry) - u.second) < 18.0f) {
                tooClose = true;
                break;
            }
        }
        if (tooClose) {
            continue;
        }
        const float len = rng.range(w.rules.riverCaveLengthMinM_, w.rules.riverCaveLengthMaxM_);
        const float halfW = 0.5f * rng.range(w.rules.riverCaveWidthMinM_, w.rules.riverCaveWidthMaxM_);
        float curX = static_cast<float>(m.rx) + 0.5f;
        float curY = static_cast<float>(m.ry) + 0.5f;
        float curAngle = std::atan2(m.dirY, m.dirX);
        int carved = 0;
        double sumX = 0.0;
        double sumY = 0.0;

        for (int step = 0; step < static_cast<int>(len); ++step) {
            const int rInt = static_cast<int>(std::ceil(halfW + 0.5f));
            for (int dy = -rInt; dy <= rInt; ++dy) {
                for (int dx = -rInt; dx <= rInt; ++dx) {
                    const int tx = static_cast<int>(std::floor(curX)) + dx;
                    const int ty = static_cast<int>(std::floor(curY)) + dy;
                    if (!caveGenInBounds(tx, ty, width, height)) {
                        continue;
                    }
                    const size_t ti = caveGenIdx(tx, ty, width);
                    // NEVER modify original river cells or waterfall buffer!
                    if (w.in.riverMask_[ti] != 0) {
                        continue;
                    }
                    if (tx < w.rules.mapEdgeMarginM_ || ty < w.rules.mapEdgeMarginM_ ||
                        tx >= width - w.rules.mapEdgeMarginM_ || ty >= height - w.rules.mapEdgeMarginM_) {
                        continue;
                    }
                    if (w.out.terrain_[ti] != CellTerrain::Rock) {
                        continue;
                    }
                    const float d = std::hypot(static_cast<float>(tx) + 0.5f - curX,
                                               static_cast<float>(ty) + 0.5f - curY);
                    if (d <= halfW) {
                        const bool streamCenter = (d <= std::max(0.6f, halfW - w.rules.riverCaveBankWidthM_));
                        w.out.terrain_[ti] = streamCenter ? CellTerrain::ShallowWater : CellTerrain::Mud;
                        w.out.roof_[ti] = CellRoof::Thick;
                        w.out.groundHeight_[ti] = streamCenter ? (w.in.waterTable_ - w.rules.riverCaveWaterDepthM_)
                                                               : (w.in.waterTable_ + 0.15f);
                        w.out.cellZone_[ti] = CaveZone::RiverCave;
                        w.supportMask[ti] = 0;
                        if (d <= 0.9f) {
                            w.corridorMask[ti] = 1;
                        }
                        ++carved;
                        sumX += static_cast<double>(tx) + 0.5;
                        sumY += static_cast<double>(ty) + 0.5;
                    }
                }
            }
            const float n = (caveGenValueNoise(w.in.seed_ ^ 0x52495643ULL, curX, curY, 14.0f) - 0.5f) * 2.0f;
            curAngle += n * 0.14f;
            curX += std::cos(curAngle);
            curY += std::sin(curAngle);
            const int nx = static_cast<int>(std::floor(curX));
            const int ny = static_cast<int>(std::floor(curY));
            if (!caveGenInBounds(nx, ny, width, height) || w.in.riverMask_[caveGenIdx(nx, ny, width)] != 0) {
                break;
            }
        }
        if (carved >= 12) {
            used.emplace_back(static_cast<float>(m.rx), static_cast<float>(m.ry));
            CaveEntrance ent;
            ent.featureKind_ = FeatureKind::RiverCave;
            ent.exteriorX_ = m.extX;
            ent.exteriorY_ = m.extY;
            ent.portalX_ = m.rx;
            ent.portalY_ = m.ry;
            ent.yawDeg_ = caveGenDirToYawDeg(static_cast<float>(m.extX - m.rx), static_cast<float>(m.extY - m.ry));
            w.out.entrances_.push_back(ent);

            CaveFeatureSummary feat;
            feat.kind_ = FeatureKind::RiverCave;
            feat.centerX_ = static_cast<float>(sumX / static_cast<double>(carved));
            feat.centerY_ = static_cast<float>(sumY / static_cast<double>(carved));
            feat.radiusM_ = std::sqrt(static_cast<float>(carved) / kCaveGenPi);
            feat.cellsCarved_ = carved;
            w.out.features_.push_back(feat);
            ++placed;
        }
    }
}

void caveGenCarveSeaCaves(CaveGenWork& w, Rng& rng) {
    if (!w.in.enableKarst_ || w.rules.seaCaveMaxCount_ <= 0 || w.in.coastalMask_.empty()) {
        return;
    }
    const int width = w.out.width_;
    const int height = w.out.height_;

    struct SeaMouth {
        int rx = 0;
        int ry = 0;
        int extX = 0;
        int extY = 0;
        int inDx = 0;
        int inDy = 0;
    };
    std::vector<SeaMouth> mouths;

    for (int y = w.rules.mapEdgeMarginM_ + 1; y < height - w.rules.mapEdgeMarginM_ - 1; ++y) {
        for (int x = w.rules.mapEdgeMarginM_ + 1; x < width - w.rules.mapEdgeMarginM_ - 1; ++x) {
            const size_t i = caveGenIdx(x, y, width);
            if (w.out.terrain_[i] != CellTerrain::Rock || w.protectedMask[i] != 0 ||
                w.in.rockHeight_[i] < w.rules.seaCaveMinCliffHeightM_) {
                continue;
            }
            for (int d = 0; d < 4; ++d) {
                const int nx = x + kCaveGenDirX[d];
                const int ny = y + kCaveGenDirY[d];
                if (!caveGenInBounds(nx, ny, width, height)) {
                    continue;
                }
                const size_t ni = caveGenIdx(nx, ny, width);
                if (w.in.coastalMask_[ni] != 0 && caveGenTerrainWalkable(w.in.terrain_[ni])) {
                    const int inDx = -kCaveGenDirX[d];
                    const int inDy = -kCaveGenDirY[d];
                    bool hasDepth = true;
                    for (int s = 1; s <= 6; ++s) {
                        const int tx = x + inDx * s;
                        const int ty = y + inDy * s;
                        if (!caveGenInBounds(tx, ty, width, height) ||
                            w.out.terrain_[caveGenIdx(tx, ty, width)] != CellTerrain::Rock ||
                            w.protectedMask[caveGenIdx(tx, ty, width)] != 0) {
                            hasDepth = false;
                            break;
                        }
                    }
                    if (hasDepth) {
                        mouths.push_back(SeaMouth{x, y, nx, ny, inDx, inDy});
                        break;
                    }
                }
            }
        }
    }

    for (size_t i = mouths.size(); i > 1; --i) {
        std::swap(mouths[i - 1], mouths[rng.below(static_cast<uint32_t>(i))]);
    }

    int placed = 0;
    std::vector<std::pair<float, float>> used;
    for (const SeaMouth& m : mouths) {
        if (placed >= w.rules.seaCaveMaxCount_) {
            break;
        }
        bool tooClose = false;
        for (const auto& u : used) {
            if (std::hypot(static_cast<float>(m.rx) - u.first, static_cast<float>(m.ry) - u.second) < 16.0f) {
                tooClose = true;
                break;
            }
        }
        if (tooClose) {
            continue;
        }
        const float depth = rng.range(w.rules.seaCaveDepthMinM_, w.rules.seaCaveDepthMaxM_);
        const float mouthHalfW = 0.5f * rng.range(w.rules.seaCaveWidthMinM_, w.rules.seaCaveWidthMaxM_);
        const int perpX = -m.inDy;
        const int perpY = m.inDx;
        int carved = 0;
        double sumX = 0.0;
        double sumY = 0.0;

        for (int s = 0; s < static_cast<int>(depth); ++s) {
            const float frac = static_cast<float>(s) / std::max(1.0f, depth);
            // Taper gracefully towards the rear of the sea cave
            const float halfW = mouthHalfW * (1.0f - 0.55f * frac * frac);
            const int hwInt = static_cast<int>(std::ceil(halfW));
            for (int wOff = -hwInt; wOff <= hwInt; ++wOff) {
                if (static_cast<float>(std::abs(wOff)) > halfW + 0.1f) {
                    continue;
                }
                const int tx = m.rx + m.inDx * s + perpX * wOff;
                const int ty = m.ry + m.inDy * s + perpY * wOff;
                if (!caveGenInBounds(tx, ty, width, height)) {
                    continue;
                }
                const size_t ti = caveGenIdx(tx, ty, width);
                if (w.out.terrain_[ti] != CellTerrain::Rock || w.protectedMask[ti] != 0) {
                    continue;
                }
                const bool tidal = (frac < w.rules.seaCaveTidalWaterShare_);
                const CellTerrain ter = tidal ? CellTerrain::ShallowWater : CellTerrain::Sand;
                const float z = tidal ? (w.in.waterTable_ - 0.30f) : (w.in.waterTable_ + 0.20f + 0.35f * (frac - w.rules.seaCaveTidalWaterShare_));
                caveGenCarveCell(w, tx, ty, CaveZone::SeaCave, ter, CellRoof::Thick, z, std::abs(wOff) <= 1);
                ++carved;
                sumX += static_cast<double>(tx) + 0.5;
                sumY += static_cast<double>(ty) + 0.5;
            }
        }
        if (carved >= 10) {
            used.emplace_back(static_cast<float>(m.rx), static_cast<float>(m.ry));
            CaveEntrance ent;
            ent.featureKind_ = FeatureKind::SeaCave;
            ent.exteriorX_ = m.extX;
            ent.exteriorY_ = m.extY;
            ent.portalX_ = m.rx;
            ent.portalY_ = m.ry;
            ent.yawDeg_ = caveGenDirToYawDeg(static_cast<float>(m.extX - m.rx), static_cast<float>(m.extY - m.ry));
            w.out.entrances_.push_back(ent);

            CaveFeatureSummary feat;
            feat.kind_ = FeatureKind::SeaCave;
            feat.centerX_ = static_cast<float>(sumX / static_cast<double>(carved));
            feat.centerY_ = static_cast<float>(sumY / static_cast<double>(carved));
            feat.radiusM_ = std::sqrt(static_cast<float>(carved) / kCaveGenPi);
            feat.cellsCarved_ = carved;
            w.out.features_.push_back(feat);
            ++placed;
        }
    }
}

void caveGenCarveSkylightsAndCollapsedEntrances(CaveGenWork& w, Rng& rng) {
    if (!w.in.enableKarst_) {
        return;
    }
    const int width = w.out.width_;
    const int height = w.out.height_;

    // 1. Skylights where mountain roof is thin over natural tunnels/chambers
    const int fernA = w.rules.findPropIndex("SM_BostonFern_01");
    const int fernB = w.rules.findPropIndex("SM_SilverLadyFern_01");
    const int mossA = w.rules.findPropIndex("SM_CustomMoss_01");
    const int rootA = w.rules.findPropIndex("Tree_Root_A");
    const int screeA = w.rules.findPropIndex("Scree_Pile_A");

    std::vector<std::pair<int, int>> skyCands;
    for (int y = w.rules.mapEdgeMarginM_; y < height - w.rules.mapEdgeMarginM_; ++y) {
        for (int x = w.rules.mapEdgeMarginM_; x < width - w.rules.mapEdgeMarginM_; ++x) {
            const size_t i = caveGenIdx(x, y, width);
            if (w.out.roof_[i] != CellRoof::Thick) {
                continue;
            }
            if (w.out.cellZone_[i] != CaveZone::NaturalTunnel && w.out.cellZone_[i] != CaveZone::Chamber) {
                continue;
            }
            if (w.in.rockHeight_[i] > w.rules.skylightMaxRockHeightM_) {
                continue;
            }
            bool farFromEnt = true;
            for (const CaveEntrance& ent : w.out.entrances_) {
                if (std::hypot(static_cast<float>(x - ent.portalX_), static_cast<float>(y - ent.portalY_)) <
                    w.rules.skylightMinDistFromEntranceM_) {
                    farFromEnt = false;
                    break;
                }
            }
            if (farFromEnt) {
                skyCands.emplace_back(x, y);
            }
        }
    }
    for (size_t i = skyCands.size(); i > 1; --i) {
        std::swap(skyCands[i - 1], skyCands[rng.below(static_cast<uint32_t>(i))]);
    }

    int placedSkylights = 0;
    for (const auto& sc : skyCands) {
        if (placedSkylights >= w.rules.skylightMaxCount_) {
            break;
        }
        bool tooClose = false;
        for (const auto& existing : w.skylights) {
            if (std::hypot(static_cast<float>(sc.first) - existing.first,
                           static_cast<float>(sc.second) - existing.second) < w.rules.skylightMinSeparationM_) {
                tooClose = true;
                break;
            }
        }
        if (tooClose) {
            continue;
        }
        const float r = rng.range(w.rules.skylightRadiusMinM_, w.rules.skylightRadiusMaxM_);
        const int rInt = static_cast<int>(std::ceil(r));
        int opened = 0;
        for (int dy = -rInt; dy <= rInt; ++dy) {
            for (int dx = -rInt; dx <= rInt; ++dx) {
                const int tx = sc.first + dx;
                const int ty = sc.second + dy;
                if (!caveGenInBounds(tx, ty, width, height)) {
                    continue;
                }
                const size_t ti = caveGenIdx(tx, ty, width);
                if (w.out.terrain_[ti] == CellTerrain::Rock) {
                    continue;
                }
                if (std::hypot(static_cast<float>(dx), static_cast<float>(dy)) <= r) {
                    w.out.roof_[ti] = CellRoof::None;
                    w.out.cellZone_[ti] = CaveZone::Skylight;
                    ++opened;
                }
            }
        }
        if (opened == 0) {
            continue;
        }
        w.skylights.emplace_back(static_cast<float>(sc.first) + 0.5f, static_cast<float>(sc.second) + 0.5f);
        const int floraCount = w.rules.skylightFloraMin_ +
                               static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, w.rules.skylightFloraMax_ - w.rules.skylightFloraMin_ + 1))));
        for (int f = 0; f < floraCount; ++f) {
            const float ang = rng.range(0.0f, kCaveGenTwoPi);
            const float dist = rng.range(0.15f, r * 0.95f);
            const float px = static_cast<float>(sc.first) + 0.5f + std::cos(ang) * dist;
            const float py = static_cast<float>(sc.second) + 0.5f + std::sin(ang) * dist;
            const int gx = static_cast<int>(std::floor(px));
            const int gy = static_cast<int>(std::floor(py));
            if (!caveGenInBounds(gx, gy, width, height) || w.out.terrain_[caveGenIdx(gx, gy, width)] == CellTerrain::Rock) {
                continue;
            }
            const float pz = w.out.groundHeight_[caveGenIdx(gx, gy, width)];
            const float yaw = rng.range(0.0f, 359.0f);
            const uint32_t pick = rng.below(5);
            int kind = fernA;
            if (pick == 1) kind = fernB;
            else if (pick == 2) kind = mossA;
            else if (pick == 3) kind = rootA;
            else if (pick == 4) kind = screeA;
            caveGenTryAddPiece(w, kind, px, py, pz, yaw, 0.0f, rng.range(0.8f, 1.2f), rng.range(0.8f, 1.2f),
                               rng.range(0.8f, 1.2f), 220, 140, 40, 128);
        }
        CaveFeatureSummary feat;
        feat.kind_ = FeatureKind::Skylight;
        feat.centerX_ = static_cast<float>(sc.first) + 0.5f;
        feat.centerY_ = static_cast<float>(sc.second) + 0.5f;
        feat.radiusM_ = r;
        feat.cellsCarved_ = opened;
        w.out.features_.push_back(feat);
        ++placedSkylights;
    }

    // 2. Collapsed entrances (rubble flanking the mouth, preserving passable gap)
    const int boulderS = w.rules.findPropIndex("Rock_Boulder_S");
    const int rubbleA = w.rules.findPropIndex("MS_Limestone_Rubble_A");
    const int screeB = w.rules.findPropIndex("Scree_Pile_B");
    for (CaveEntrance& ent : w.out.entrances_) {
        if (ent.featureKind_ != FeatureKind::NaturalCave) {
            continue;
        }
        if (rng.unit() >= w.rules.collapsedEntranceChance_) {
            continue;
        }
        ent.collapsed_ = true;
        const float dirX = static_cast<float>(ent.exteriorX_ - ent.portalX_);
        const float dirY = static_cast<float>(ent.exteriorY_ - ent.portalY_);
        const float perpX = -dirY;
        const float perpY = dirX;
        const int count = w.rules.collapsedRubbleMin_ +
                          static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, w.rules.collapsedRubbleMax_ - w.rules.collapsedRubbleMin_ + 1))));
        for (int k = 0; k < count; ++k) {
            const float side = (k % 2 == 0) ? 1.0f : -1.0f;
            // Offset clear of central passable gap
            const float lateral = side * rng.range(0.5f * w.rules.collapsedPassableGapM_ + 0.35f,
                                                   0.5f * w.rules.collapsedPassableGapM_ + 1.25f);
            const float fwd = rng.range(-0.6f, 1.3f);
            const float px = static_cast<float>(ent.portalX_) + 0.5f + dirX * fwd + perpX * lateral;
            const float py = static_cast<float>(ent.portalY_) + 0.5f + dirY * fwd + perpY * lateral;
            const int gx = static_cast<int>(std::floor(px));
            const int gy = static_cast<int>(std::floor(py));
            if (!caveGenInBounds(gx, gy, width, height) || w.out.terrain_[caveGenIdx(gx, gy, width)] == CellTerrain::Rock) {
                continue;
            }
            const float pz = w.out.groundHeight_[caveGenIdx(gx, gy, width)] - 0.03f;
            const int pick = (k % 3 == 0) ? boulderS : ((k % 3 == 1) ? rubbleA : screeB);
            caveGenTryAddPiece(w, pick, px, py, pz, rng.range(0.0f, 359.0f), rng.range(-4.0f, 4.0f),
                               rng.range(0.75f, 1.15f), rng.range(0.75f, 1.15f), rng.range(0.75f, 1.15f),
                               90, 80, 140, 128);
        }
    }
}

// ---------- Pass 4: Abandoned/Working Mines & Quarry Pits ----------
void caveGenCarveMines(CaveGenWork& w, Rng& rng) {
    if (!w.in.enableMines_ || w.rules.aditMaxCount_ <= 0) {
        return;
    }
    const int width = w.out.width_;
    const int height = w.out.height_;

    const int timberIntact = w.rules.findPropIndex("Mine_TimberSet_Intact");
    const int timberDamaged = w.rules.findPropIndex("Mine_TimberSet_Damaged");
    const int railStraight = w.rules.findPropIndex("Mine_Rail_Straight");
    const int railCurve = w.rules.findPropIndex("Mine_Rail_Curve");
    const int railSwitch = w.rules.findPropIndex("Mine_Rail_Switch");
    const int railEnd = w.rules.findPropIndex("Mine_Rail_End");
    const int cartIntact = w.rules.findPropIndex("Mine_Cart_Intact");
    const int cartDerailed = w.rules.findPropIndex("Mine_Cart_Derailed");
    const int headframe = w.rules.findPropIndex("Mine_Headframe");
    const int collapseCone = w.rules.findPropIndex("Mine_Collapse_RubbleCone");
    const int ventCollar = w.rules.findPropIndex("Mine_VentShaft_Collar");
    const int woodLadder = w.rules.findPropIndex("WoodenLadder");
    const int wallLamp = w.rules.findPropIndex("WallLamp");
    const int hangingLantern = w.rules.findPropIndex("Mine_Lantern_Hanging");
    const int rubblePile = w.rules.findPropIndex("MS_Rubble_Pile_A");
    const int boulderS = w.rules.findPropIndex("Rock_Boulder_S");
    const int boulderM = w.rules.findPropIndex("Rock_Boulder_M");
    const int barrelRusty = w.rules.findPropIndex("MS_Rusty_Barrel_A");
    const int barrelWood = w.rules.findPropIndex("MS_Wooden_Barrel_A");
    const int crateA = w.rules.findPropIndex("MS_Wooden_Crate_A");
    const int palletA = w.rules.findPropIndex("MS_Wooden_Pallet_A");
    const int cableReel = w.rules.findPropIndex("MS_Cable_Reel_A");
    const int pickaxe = w.rules.findPropIndex("Mineaxe_Steel");
    const int shovel = w.rules.findPropIndex("Tool_Shovel");
    const int chunkKinds[5] = {
        w.rules.findPropIndex("ChunkGranite"),
        w.rules.findPropIndex("ChunkLimestone"),
        w.rules.findPropIndex("ChunkSandstone"),
        w.rules.findPropIndex("ChunkSlate"),
        w.rules.findPropIndex("ChunkMarble")
    };

    struct AditCandidate {
        int rx = 0;
        int ry = 0;
        int ex = 0;
        int ey = 0;
        int inDx = 0;
        int inDy = 0;
        int oreScore = 0;
        float floorZ = 15.0f;
    };
    std::vector<AditCandidate> cands;
    const int minLen = static_cast<int>(std::ceil(w.rules.aditLengthMinM_));
    const int extRun = static_cast<int>(std::ceil(w.rules.aditExteriorRailRunM_));

    for (int y = w.rules.mapEdgeMarginM_ + 4; y < height - w.rules.mapEdgeMarginM_ - 4; ++y) {
        for (int x = w.rules.mapEdgeMarginM_ + 4; x < width - w.rules.mapEdgeMarginM_ - 4; ++x) {
            const size_t i = caveGenIdx(x, y, width);
            if (w.out.terrain_[i] != CellTerrain::Rock || w.protectedMask[i] != 0 ||
                w.in.rockHeight_[i] < w.rules.aditMinCliffHeightM_) {
                continue;
            }
            for (int d = 0; d < 4; ++d) {
                const int ex = x + kCaveGenDirX[d];
                const int ey = y + kCaveGenDirY[d];
                if (!caveGenIsOpenExterior(w.in, ex, ey)) {
                    continue;
                }
                const int inDx = -kCaveGenDirX[d];
                const int inDy = -kCaveGenDirY[d];
                const int perpX = -inDy;
                const int perpY = inDx;

                // Check exterior apron is open & dry for rail runout
                bool apronClear = true;
                for (int s = 1; s <= extRun + 2 && apronClear; ++s) {
                    for (int p = -2; p <= 2; ++p) {
                        const int ax = x - inDx * s + perpX * p;
                        const int ay = y - inDy * s + perpY * p;
                        if (!caveGenIsOpenExterior(w.in, ax, ay) || w.protectedMask[caveGenIdx(ax, ay, width)] != 0) {
                            apronClear = false;
                            break;
                        }
                    }
                }
                if (!apronClear) {
                    continue;
                }

                // Check solid mountain rock behind cliff face for at least minLen
                bool rockDeep = true;
                int oreScore = 0;
                for (int s = 0; s < minLen && rockDeep; ++s) {
                    for (int p = -2; p <= 2; ++p) {
                        const int tx = x + inDx * s + perpX * p;
                        const int ty = y + inDy * s + perpY * p;
                        if (!caveGenInBounds(tx, ty, width, height)) {
                            rockDeep = false;
                            break;
                        }
                        const size_t ti = caveGenIdx(tx, ty, width);
                        if (w.out.terrain_[ti] != CellTerrain::Rock || w.protectedMask[ti] != 0) {
                            rockDeep = false;
                            break;
                        }
                        if (!w.in.oreKind_.empty() && w.in.oreKind_[ti] != OreKind::None) {
                            ++oreScore;
                        }
                    }
                }
                if (!rockDeep) {
                    continue;
                }
                cands.push_back(AditCandidate{x, y, ex, ey, inDx, inDy, oreScore, w.in.groundHeight_[caveGenIdx(ex, ey, width)]});
                break;
            }
        }
    }

    // Deterministically shuffle then stable-sort by oreScore descending so mines prefer ore veins
    for (size_t i = cands.size(); i > 1; --i) {
        std::swap(cands[i - 1], cands[rng.below(static_cast<uint32_t>(i))]);
    }
    std::stable_sort(cands.begin(), cands.end(), [](const AditCandidate& a, const AditCandidate& b) {
        return a.oreScore > b.oreScore;
    });

    int placed = 0;
    for (const AditCandidate& cand : cands) {
        if (placed >= w.rules.aditMaxCount_) {
            break;
        }
        bool tooClose = false;
        for (const CaveEntrance& ent : w.out.entrances_) {
            if (std::hypot(static_cast<float>(cand.rx - ent.portalX_), static_cast<float>(cand.ry - ent.portalY_)) < 22.0f) {
                tooClose = true;
                break;
            }
        }
        if (tooClose) {
            continue;
        }

        // Measure max safe drift length inside rock
        const int perpX = -cand.inDy;
        const int perpY = cand.inDx;
        int maxSafeLen = 0;
        const int targetLen = static_cast<int>(std::round(rng.range(w.rules.aditLengthMinM_, w.rules.aditLengthMaxM_)));
        for (int s = 0; s < targetLen; ++s) {
            bool ok = true;
            for (int p = -2; p <= 2; ++p) {
                const int tx = cand.rx + cand.inDx * s + perpX * p;
                const int ty = cand.ry + cand.inDy * s + perpY * p;
                if (!caveGenInBounds(tx, ty, width, height)) {
                    ok = false;
                    break;
                }
                const size_t ti = caveGenIdx(tx, ty, width);
                if (w.out.terrain_[ti] != CellTerrain::Rock || w.protectedMask[ti] != 0) {
                    ok = false;
                    break;
                }
            }
            if (!ok) {
                break;
            }
            maxSafeLen = s + 1;
        }
        if (maxSafeLen < minLen) {
            continue;
        }

        bool isWorking = (rng.unit() < w.rules.aditWorkingChance_);
        if (w.in.forceWorkingMine_ && placed == 0) {
            isWorking = true;
        } else if (w.in.forceAbandonedMine_ && placed == 0) {
            isWorking = false;
        }

        const bool hasCollapse = !isWorking && (rng.unit() < w.rules.aditCollapseChanceAbandoned_);
        const float collapseAtM = hasCollapse ? std::max(8.0f, static_cast<float>(maxSafeLen) - w.rules.aditCollapseDistFromEndM_)
                                              : static_cast<float>(maxSafeLen + 10);

        const float driftYaw = caveGenDirToYawDeg(static_cast<float>(cand.inDx), static_cast<float>(cand.inDy));
        const float floorZ = cand.floorZ;
        int carved = 0;

        // Carve 3 m wide main drift
        for (int s = 0; s < maxSafeLen; ++s) {
            const bool inCollapse = hasCollapse && (static_cast<float>(s) >= collapseAtM);
            for (int p = -1; p <= 1; ++p) {
                const int tx = cand.rx + cand.inDx * s + perpX * p;
                const int ty = cand.ry + cand.inDy * s + perpY * p;
                caveGenCarveCell(w, tx, ty, inCollapse ? CaveZone::MineCollapse : CaveZone::MineAdit,
                                 CellTerrain::RoughStone, CellRoof::Thick, floorZ, p == 0 && !inCollapse);
                ++carved;
            }
        }

        // Flatten exterior rail runout
        for (int s = 1; s <= extRun; ++s) {
            for (int p = -1; p <= 1; ++p) {
                const int ax = cand.rx - cand.inDx * s + perpX * p;
                const int ay = cand.ry - cand.inDy * s + perpY * p;
                if (caveGenInBounds(ax, ay, width, height)) {
                    const size_t ai = caveGenIdx(ax, ay, width);
                    w.out.groundHeight_[ai] = floorZ;
                    w.corridorMask[ai] = 1;
                }
            }
        }

        // Timber sets every 1.5 m along drift
        const float timberStep = std::max(1.0f, w.rules.aditTimberSpacingM_);
        for (float d = 0.5f; d < static_cast<float>(maxSafeLen) - 1.0f; d += timberStep) {
            const float px = static_cast<float>(cand.rx) + 0.5f + static_cast<float>(cand.inDx) * d;
            const float py = static_cast<float>(cand.ry) + 0.5f + static_cast<float>(cand.inDy) * d;
            const bool inCollapse = hasCollapse && (d >= collapseAtM - 0.5f);
            const float dmgChance = isWorking ? w.rules.aditDamagedTimberWorking_ : w.rules.aditDamagedTimberAbandoned_;
            const bool damaged = inCollapse || (rng.unit() < dmgChance);
            const float lean = damaged ? rng.range(-7.5f, 7.5f) : rng.range(-1.2f, 1.2f);
            caveGenTryAddPiece(w, damaged ? timberDamaged : timberIntact, px, py, floorZ, driftYaw, lean,
                               1.0f, 1.0f, w.rules.aditDriftHeightM_ / 3.6f, isWorking ? 15 : 85, 95, isWorking ? 45 : 165, 128);
            // Timber set holds up the drift roof
            const int gx = static_cast<int>(std::floor(px));
            const int gy = static_cast<int>(std::floor(py));
            if (caveGenInBounds(gx, gy, width, height) && !damaged) {
                w.supportMask[caveGenIdx(gx, gy, width)] = 1;
            }
        }

        // Narrow-gauge rails every 1.5 m from exterior apron into the drift
        const float railStep = std::max(1.0f, w.rules.aditRailSpacingM_);
        const float railLimit = hasCollapse ? (collapseAtM - 1.5f) : (static_cast<float>(maxSafeLen) - 2.0f);
        float lastRailD = 0.0f;
        for (float d = -w.rules.aditExteriorRailRunM_ + 0.75f; d <= railLimit; d += railStep) {
            const float px = static_cast<float>(cand.rx) + 0.5f + static_cast<float>(cand.inDx) * d;
            const float py = static_cast<float>(cand.ry) + 0.5f + static_cast<float>(cand.inDy) * d;
            caveGenTryAddPiece(w, railStraight, px, py, floorZ, driftYaw, 0.0f, 1.0f, 1.0f, 1.0f,
                               0, 60, isWorking ? 60 : 190, 128);
            lastRailD = d;
        }
        // End buffer at exterior end and interior end (if not collapsed)
        if (!hasCollapse) {
            const float endX = static_cast<float>(cand.rx) + 0.5f + static_cast<float>(cand.inDx) * (lastRailD + 1.0f);
            const float endY = static_cast<float>(cand.ry) + 0.5f + static_cast<float>(cand.inDy) * (lastRailD + 1.0f);
            caveGenTryAddPiece(w, railEnd, endX, endY, floorZ, driftYaw, 0.0f, 1.0f, 1.0f, 1.0f,
                               0, 50, isWorking ? 70 : 180, 128, true, true);
        }

        // Optional perpendicular cross-cut branch (interior rail spur with switch)
        bool hasRailSpur = false;
        if (rng.unit() < w.rules.aditCrossCutChance_ && maxSafeLen >= 16) {
            const int branchS = 8 + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, maxSafeLen - 12))));
            if (!hasCollapse || static_cast<float>(branchS) < collapseAtM - 3.0f) {
                const int sideSign = (rng.below(2) == 0) ? 1 : -1;
                const int bDx = perpX * sideSign;
                const int bDy = perpY * sideSign;
                const int bPerpX = -bDy;
                const int bPerpY = bDx;
                const int bLenTarget = static_cast<int>(std::round(rng.range(w.rules.aditCrossCutLengthMinM_, w.rules.aditCrossCutLengthMaxM_)));
                int bLen = 0;
                for (int s = 2; s < bLenTarget + 2; ++s) {
                    bool ok = true;
                    for (int p = -1; p <= 1; ++p) {
                        const int tx = cand.rx + cand.inDx * branchS + bDx * s + bPerpX * p;
                        const int ty = cand.ry + cand.inDy * branchS + bDy * s + bPerpY * p;
                        if (!caveGenInBounds(tx, ty, width, height) ||
                            w.out.terrain_[caveGenIdx(tx, ty, width)] != CellTerrain::Rock ||
                            w.protectedMask[caveGenIdx(tx, ty, width)] != 0) {
                            ok = false;
                            break;
                        }
                    }
                    if (!ok) break;
                    bLen = s;
                }
                if (bLen >= 6) {
                    hasRailSpur = true;
                    const float bYaw = caveGenDirToYawDeg(static_cast<float>(bDx), static_cast<float>(bDy));
                    for (int s = 2; s <= bLen; ++s) {
                        for (int p = -1; p <= 1; ++p) {
                            const int tx = cand.rx + cand.inDx * branchS + bDx * s + bPerpX * p;
                            const int ty = cand.ry + cand.inDy * branchS + bDy * s + bPerpY * p;
                            caveGenCarveCell(w, tx, ty, CaveZone::MineAdit, CellTerrain::RoughStone,
                                             CellRoof::Thick, floorZ, p == 0);
                            ++carved;
                        }
                    }
                    // Turnout switch at junction + curved lead + straight spur rails + timber sets + end bumper
                    const float jx = static_cast<float>(cand.rx + cand.inDx * branchS) + 0.5f;
                    const float jy = static_cast<float>(cand.ry + cand.inDy * branchS) + 0.5f;
                    caveGenTryAddPiece(w, railSwitch >= 0 ? railSwitch : railCurve, jx, jy, floorZ, driftYaw, 0.0f, 1.0f, 1.0f, 1.0f,
                                       0, 50, isWorking ? 65 : 175, 128);
                    caveGenTryAddPiece(w, railCurve, jx + static_cast<float>(bDx) * 1.2f, jy + static_cast<float>(bDy) * 1.2f,
                                       floorZ, bYaw, 0.0f, 1.0f, 1.0f, 1.0f, 0, 50, isWorking ? 65 : 175, 128);
                    float lastSpurD = 2.0f;
                    for (float bd = 2.2f; bd <= static_cast<float>(bLen) - 1.4f; bd += timberStep) {
                        const float px = jx + static_cast<float>(bDx) * bd;
                        const float py = jy + static_cast<float>(bDy) * bd;
                        caveGenTryAddPiece(w, isWorking ? timberIntact : timberDamaged, px, py, floorZ, bYaw,
                                           isWorking ? 0.0f : rng.range(-4.0f, 4.0f), 1.0f, 1.0f,
                                           w.rules.aditDriftHeightM_ / 3.6f, 20, 90, isWorking ? 50 : 150, 128);
                        caveGenTryAddPiece(w, railStraight, px, py, floorZ, bYaw, 0.0f, 1.0f, 1.0f, 1.0f, 0, 60, isWorking ? 65 : 180, 128);
                        lastSpurD = bd;
                    }
                    caveGenTryAddPiece(w, railEnd, jx + static_cast<float>(bDx) * (lastSpurD + 0.9f),
                                       jy + static_cast<float>(bDy) * (lastSpurD + 0.9f),
                                       floorZ, bYaw, 0.0f, 1.0f, 1.0f, 1.0f, 0, 50, isWorking ? 70 : 185, 128, true, true);
                    // Hanging lamp inside the spur so the cross-cut reads dramatically in interior shots
                    if (hangingLantern >= 0) {
                        const float lx = jx + static_cast<float>(bDx) * 3.5f;
                        const float ly = jy + static_cast<float>(bDy) * 3.5f;
                        const float lh = w.rules.props_[static_cast<size_t>(hangingLantern)].sizeZ_;
                        size_t lpidx = 0;
                        if (caveGenTryAddPiece(w, hangingLantern, lx, ly, floorZ + w.rules.aditDriftHeightM_ - lh, bYaw, 0.0f,
                                               1.0f, 1.0f, 1.0f, 0, 30, 80, 128, true, false, &lpidx)) {
                            w.out.pieces_[lpidx].emitsLight_ = isWorking || (rng.unit() < 0.35f);
                        }
                    }
                }
            }
        }

        // Ore cart (intact on rails or derailed off-axis in abandoned drift)
        if (rng.unit() < w.rules.aditCartChance_) {
            const bool derailed = !isWorking && (rng.unit() < w.rules.aditDerailedChanceAbandoned_);
            const float cartD = derailed ? rng.range(4.0f, std::max(5.0f, railLimit - 2.0f))
                                         : rng.range(-w.rules.aditExteriorRailRunM_ + 2.5f, std::max(4.0f, railLimit - 3.0f));
            const float latOff = derailed ? ((rng.below(2) == 0 ? 1.0f : -1.0f) * 0.55f) : 0.0f;
            const float cx = static_cast<float>(cand.rx) + 0.5f + static_cast<float>(cand.inDx) * cartD +
                             static_cast<float>(perpX) * latOff;
            const float cy = static_cast<float>(cand.ry) + 0.5f + static_cast<float>(cand.inDy) * cartD +
                             static_cast<float>(perpY) * latOff;
            caveGenTryAddPiece(w, derailed ? cartDerailed : cartIntact, cx, cy, floorZ + (derailed ? 0.0f : 0.08f),
                               driftYaw + (derailed ? rng.range(-28.0f, 28.0f) : 0.0f),
                               derailed ? rng.range(-12.0f, 12.0f) : 0.0f, 1.0f, 1.0f, 1.0f,
                               0, 40, isWorking ? 70 : 200, 128, true, true);
        }

        // Vertical ventilation shaft punching from deep drift up to eroded mountain crest
        // (carved BEFORE placing hanging ceiling lanterns so no lantern hangs in open shaft air)
        bool hasVentShaft = false;
        float ventX = 0.0f;
        float ventY = 0.0f;
        if (static_cast<float>(maxSafeLen) >= w.rules.aditVentShaftMinDriftLenM_ &&
            rng.unit() < w.rules.aditVentShaftChance_) {
            const float ventLimit = hasCollapse ? (collapseAtM - 3.5f) : (static_cast<float>(maxSafeLen) - 3.5f);
            if (ventLimit >= 9.0f) {
                const float ventD = rng.range(std::max(8.0f, ventLimit * 0.58f), ventLimit);
                const int vx = cand.rx + static_cast<int>(std::round(static_cast<float>(cand.inDx) * ventD));
                const int vy = cand.ry + static_cast<int>(std::round(static_cast<float>(cand.inDy) * ventD));
                if (caveGenInBounds(vx, vy, width, height) && w.protectedMask[caveGenIdx(vx, vy, width)] == 0) {
                    const float vr = w.rules.aditVentShaftRadiusM_;
                    const int vri = static_cast<int>(std::ceil(vr));
                    int opened = 0;
                    for (int dy = -vri; dy <= vri; ++dy) {
                        for (int dx = -vri; dx <= vri; ++dx) {
                            const int tx = vx + dx;
                            const int ty = vy + dy;
                            if (!caveGenInBounds(tx, ty, width, height)) continue;
                            const size_t ti = caveGenIdx(tx, ty, width);
                            if (w.out.terrain_[ti] != CellTerrain::Rock &&
                                std::hypot(static_cast<float>(dx), static_cast<float>(dy)) <= vr) {
                                w.out.roof_[ti] = CellRoof::None;
                                w.out.cellZone_[ti] = CaveZone::MineVentShaft;
                                ++opened;
                            }
                        }
                    }
                    if (opened > 0) {
                        hasVentShaft = true;
                        ventX = static_cast<float>(vx) + 0.5f;
                        ventY = static_cast<float>(vy) + 0.5f;
                        w.ventShafts.emplace_back(ventX, ventY);
                        const size_t vi = caveGenIdx(vx, vy, width);
                        const float topZ = w.in.groundHeight_[vi] + w.in.rockHeight_[vi];
                        if (ventCollar >= 0) {
                            caveGenTryAddPiece(w, ventCollar, ventX, ventY, topZ, driftYaw, 0.0f,
                                               1.0f, 1.0f, 1.0f, 40, 80, isWorking ? 65 : 175, 128, true, false);
                        }
                        if (woodLadder >= 0) {
                            const float lx = ventX + static_cast<float>(perpX) * 1.28f;
                            const float ly = ventY + static_cast<float>(perpY) * 1.28f;
                            const float lyaw = caveGenDirToYawDeg(-static_cast<float>(perpX), -static_cast<float>(perpY));
                            caveGenTryAddPiece(w, woodLadder, lx, ly, floorZ, lyaw, 0.0f, 1.0f, 1.0f, 1.25f,
                                               15, 70, isWorking ? 50 : 165, 128, true, false);
                        }
                    }
                }
            }
        }

        // Mine lamps along the drift
        const float lampStep = isWorking ? w.rules.aditLampSpacingWorkingM_ : w.rules.aditLampSpacingAbandonedM_;
        const float litChance = isWorking ? w.rules.aditLampLitChanceWorking_ : w.rules.aditLampLitChanceAbandoned_;
        for (float d = 2.0f; d < railLimit; d += lampStep) {
            const bool isLit = (rng.unit() < litChance);
            const float px = static_cast<float>(cand.rx) + 0.5f + static_cast<float>(cand.inDx) * d;
            const float py = static_cast<float>(cand.ry) + 0.5f + static_cast<float>(cand.inDy) * d;
            const int lgx = std::clamp(static_cast<int>(std::floor(px)), 0, width - 1);
            const int lgy = std::clamp(static_cast<int>(std::floor(py)), 0, height - 1);
            const bool hasRoofHere = (w.out.roof_[caveGenIdx(lgx, lgy, width)] == CellRoof::Thick);
            const bool useWall = !hasRoofHere || (rng.below(2) == 0);
            if (useWall) {
                const float side = (static_cast<int>(d) % 2 == 0) ? 1.0f : -1.0f;
                const float wx = px + static_cast<float>(perpX) * side * 1.32f;
                const float wy = py + static_cast<float>(perpY) * side * 1.32f;
                const float wyaw = caveGenDirToYawDeg(-static_cast<float>(perpX) * side, -static_cast<float>(perpY) * side);
                size_t pidx = 0;
                if (caveGenTryAddPiece(w, wallLamp, wx, wy, floorZ + 2.1f, wyaw, 0.0f, 1.0f, 1.0f, 1.0f, 0, 30, 80, 128, true, false, &pidx)) {
                    w.out.pieces_[pidx].emitsLight_ = isLit;
                }
            } else {
                const float ceilZ = floorZ + w.rules.aditDriftHeightM_;
                const float lampH = (hangingLantern >= 0) ? w.rules.props_[static_cast<size_t>(hangingLantern)].sizeZ_ : 0.42f;
                size_t pidx = 0;
                if (caveGenTryAddPiece(w, hangingLantern, px, py, ceilZ - lampH, driftYaw, 0.0f, 1.0f, 1.0f, 1.0f, 0, 30, 80, 128, true, false, &pidx)) {
                    w.out.pieces_[pidx].emitsLight_ = isLit;
                }
            }
        }

        // Collapse rubble cone & snapped timbers at cave-in point
        if (hasCollapse) {
            const float coneX = static_cast<float>(cand.rx) + 0.5f + static_cast<float>(cand.inDx) * (collapseAtM + 0.8f);
            const float coneY = static_cast<float>(cand.ry) + 0.5f + static_cast<float>(cand.inDy) * (collapseAtM + 0.8f);
            const float coneH = rng.range(w.rules.aditCollapseConeHeightMinM_, w.rules.aditCollapseConeHeightMaxM_);
            const float coneScaleZ = (collapseCone >= 0) ? (coneH / std::max(0.1f, w.rules.props_[static_cast<size_t>(collapseCone)].sizeZ_)) : 1.0f;
            caveGenTryAddPiece(w, collapseCone >= 0 ? collapseCone : boulderM, coneX, coneY, floorZ - 0.05f,
                               driftYaw + rng.range(-18.0f, 18.0f), 0.0f, 1.05f, 1.05f, coneScaleZ,
                               35, 95, 160, 128, true, true);
            // Flanking rubble apron stones & snapped leaning timber in front of the cone
            for (int r = 0; r < 6; ++r) {
                const float side = (r % 2 == 0) ? 1.0f : -1.0f;
                const float rd = collapseAtM - 1.1f + rng.range(0.0f, 3.0f);
                const float rl = side * rng.range(0.65f, 1.25f);
                const float rx = static_cast<float>(cand.rx) + 0.5f + static_cast<float>(cand.inDx) * rd + static_cast<float>(perpX) * rl;
                const float ry = static_cast<float>(cand.ry) + 0.5f + static_cast<float>(cand.inDy) * rd + static_cast<float>(perpY) * rl;
                caveGenTryAddPiece(w, boulderS >= 0 ? boulderS : boulderM, rx, ry, floorZ - 0.04f,
                                   rng.range(0.0f, 359.0f), rng.range(-10.0f, 10.0f),
                                   rng.range(0.85f, 1.35f), rng.range(0.85f, 1.35f), rng.range(0.75f, 1.25f),
                                   30, 80, 150, 128, true, false);
            }
            caveGenTryAddPiece(w, timberDamaged, coneX - static_cast<float>(cand.inDx) * 1.1f,
                               coneY - static_cast<float>(cand.inDy) * 1.1f, floorZ,
                               driftYaw + rng.range(-14.0f, 14.0f), rng.range(12.0f, 22.0f),
                               1.0f, 1.0f, 0.92f, 65, 110, 185, 128, true, false);
        }

        // Spoil heap parameters sized directly by excavated tunnel rock volume (swell factor + angle of repose cone)
        const float excavatedVolM3 = static_cast<float>(carved) * w.rules.aditDriftHeightM_;
        const float spoilVolM3 = excavatedVolM3 * w.rules.aditSpoilSwellFactor_ * w.rules.aditSpoilRetainedShare_;
        const float slopeRad = w.rules.aditSpoilSlopeAngleDeg_ * 3.14159265358979323846f / 180.0f;
        const float tanSlope = std::max(0.25f, std::tan(slopeRad));
        const float rawSpoilR = std::cbrt((3.0f * spoilVolM3) / (3.14159265358979323846f * tanSlope));
        const float spoilR = caveGenClamp(rawSpoilR, w.rules.aditSpoilRadiusMinM_, w.rules.aditSpoilRadiusMaxM_);
        const float spoilH = std::min(3.4f, spoilR * tanSlope);

        const float spoilSide = (rng.below(2) == 0) ? 1.0f : -1.0f;
        const float spoilOffset = std::max(w.rules.aditSpoilHeapOffsetM_, spoilR + 2.6f);
        const float spoilX = static_cast<float>(cand.rx) + 0.5f - static_cast<float>(cand.inDx) * (w.rules.aditExteriorRailRunM_ - 1.2f) +
                             static_cast<float>(perpX) * spoilSide * spoilOffset;
        const float spoilY = static_cast<float>(cand.ry) + 0.5f - static_cast<float>(cand.inDy) * (w.rules.aditExteriorRailRunM_ - 1.2f) +
                             static_cast<float>(perpY) * spoilSide * spoilOffset;

        // Exterior dump rail spur laid FIRST (marks corridorMask so the spoil mound never buries the track)
        if (rng.unit() < w.rules.aditExteriorSpurChance_) {
            const float spurStartD = -std::max(3.5f, w.rules.aditExteriorRailRunM_ * 0.55f);
            const float sx0 = static_cast<float>(cand.rx) + 0.5f + static_cast<float>(cand.inDx) * spurStartD;
            const float sy0 = static_cast<float>(cand.ry) + 0.5f + static_cast<float>(cand.inDy) * spurStartD;
            const float sDirX = static_cast<float>(perpX) * spoilSide;
            const float sDirY = static_cast<float>(perpY) * spoilSide;
            const float spurYaw = caveGenDirToYawDeg(sDirX, sDirY);
            const float spurLen = std::min(std::max(w.rules.aditExteriorSpurLengthMinM_, spoilOffset - spoilR * 0.65f),
                                           w.rules.aditExteriorSpurLengthMaxM_);
            bool spurClear = true;
            for (float sd = 1.0f; sd <= spurLen + 1.5f; sd += 1.0f) {
                const int gx = static_cast<int>(std::floor(sx0 + sDirX * sd));
                const int gy = static_cast<int>(std::floor(sy0 + sDirY * sd));
                if (!caveGenIsOpenExterior(w.in, gx, gy) || w.protectedMask[caveGenIdx(gx, gy, width)] != 0) {
                    spurClear = false;
                    break;
                }
            }
            if (spurClear && spurLen >= 3.0f) {
                hasRailSpur = true;
                for (float sd = 0.0f; sd <= spurLen + 1.5f; sd += 0.5f) {
                    const int gx = static_cast<int>(std::floor(sx0 + sDirX * sd));
                    const int gy = static_cast<int>(std::floor(sy0 + sDirY * sd));
                    if (caveGenInBounds(gx, gy, width, height)) {
                        w.out.groundHeight_[caveGenIdx(gx, gy, width)] = floorZ;
                        w.corridorMask[caveGenIdx(gx, gy, width)] = 1;
                    }
                }
                caveGenTryAddPiece(w, railSwitch >= 0 ? railSwitch : railCurve, sx0, sy0, floorZ, driftYaw, 0.0f,
                                   1.0f, 1.0f, 1.0f, 0, 50, isWorking ? 65 : 185, 128);
                float lastSd = 1.5f;
                for (float sd = 1.5f; sd <= spurLen; sd += railStep) {
                    const float px = sx0 + sDirX * sd;
                    const float py = sy0 + sDirY * sd;
                    caveGenTryAddPiece(w, sd < 2.2f ? railCurve : railStraight, px, py, floorZ, spurYaw, 0.0f,
                                       1.0f, 1.0f, 1.0f, 0, 55, isWorking ? 65 : 190, 128);
                    lastSd = sd;
                }
                const float endX = sx0 + sDirX * (lastSd + 0.9f);
                const float endY = sy0 + sDirY * (lastSd + 0.9f);
                const int egx = std::clamp(static_cast<int>(std::floor(endX)), 0, width - 1);
                const int egy = std::clamp(static_cast<int>(std::floor(endY)), 0, height - 1);
                w.out.groundHeight_[caveGenIdx(egx, egy, width)] = floorZ;
                w.corridorMask[caveGenIdx(egx, egy, width)] = 1;
                caveGenTryAddPiece(w, railEnd, endX, endY, floorZ, spurYaw, 0.0f, 1.0f, 1.0f, 1.0f, 0, 50,
                                   isWorking ? 70 : 190, 128, true, true);
                if (isWorking && cartIntact >= 0 && lastSd >= 2.5f) {
                    caveGenTryAddPiece(w, cartIntact, sx0 + sDirX * (lastSd - 0.6f), sy0 + sDirY * (lastSd - 0.6f),
                                       floorZ + 0.08f, spurYaw, 0.0f, 1.0f, 1.0f, 1.0f, 0, 40, 75, 128, true, true);
                }
            }
        }

        // Raise exterior spoil heap mound (strictly skipping corridorMask cells!)
        const int sgx = static_cast<int>(std::floor(spoilX));
        const int sgy = static_cast<int>(std::floor(spoilY));
        if (caveGenIsOpenExterior(w.in, sgx, sgy) && w.protectedMask[caveGenIdx(sgx, sgy, width)] == 0) {
            const int srInt = static_cast<int>(std::ceil(spoilR));
            for (int dy = -srInt; dy <= srInt; ++dy) {
                for (int dx = -srInt; dx <= srInt; ++dx) {
                    const int tx = sgx + dx;
                    const int ty = sgy + dy;
                    if (!caveGenIsOpenExterior(w.in, tx, ty)) continue;
                    const size_t ti = caveGenIdx(tx, ty, width);
                    if (w.protectedMask[ti] != 0 || w.corridorMask[ti] != 0) continue;
                    const float dist = std::hypot(static_cast<float>(tx) + 0.5f - spoilX, static_cast<float>(ty) + 0.5f - spoilY);
                    if (dist <= spoilR) {
                        const float t = 1.0f - (dist / spoilR);
                        const float moundH = spoilH * (t * t * (3.0f - 2.0f * t));
                        w.out.groundHeight_[ti] = std::max(w.out.groundHeight_[ti], floorZ + moundH);
                        w.out.terrain_[ti] = CellTerrain::RoughStone;
                        w.out.surfaceGroup_[ti] = CaveSurface::CaveRubble;
                    }
                }
            }
            const float crestZ = w.out.groundHeight_[caveGenIdx(sgx, sgy, width)];
            const float pileScaleXY = caveGenClamp(spoilR / 3.1f, 0.70f, 1.85f);
            const float pileScaleZ = caveGenClamp(spoilH / 1.8f, 0.70f, 1.55f);
            caveGenTryAddPiece(w, rubblePile, spoilX, spoilY, crestZ - 0.12f, rng.range(0.0f, 359.0f), 0.0f,
                               pileScaleXY, pileScaleXY, pileScaleZ, 30, 40, 140, 128, false, true);
            const int volChunks = static_cast<int>(std::round((excavatedVolM3 / 100.0f) * w.rules.aditSpoilChunksPer100M3_));
            const int chunks = std::clamp(volChunks, w.rules.aditSpoilChunkMin_, w.rules.aditSpoilChunkMax_);
            const RockKind rk = (!w.in.rockKind_.empty()) ? w.in.rockKind_[caveGenIdx(cand.rx, cand.ry, width)] : RockKind::Limestone;
            const int chunkKind = chunkKinds[static_cast<size_t>(rk) % 5];
            for (int c = 0; c < chunks; ++c) {
                const float ang = rng.range(0.0f, kCaveGenTwoPi);
                const float rad = rng.range(spoilR * 0.45f, spoilR + 1.2f);
                const float cx = spoilX + std::cos(ang) * rad;
                const float cy = spoilY + std::sin(ang) * rad;
                const int cgx = static_cast<int>(std::floor(cx));
                const int cgy = static_cast<int>(std::floor(cy));
                if (caveGenIsOpenExterior(w.in, cgx, cgy) && w.corridorMask[caveGenIdx(cgx, cgy, width)] == 0) {
                    caveGenTryAddPiece(w, chunkKind, cx, cy, w.out.groundHeight_[caveGenIdx(cgx, cgy, width)] - 0.02f,
                                       rng.range(0.0f, 359.0f), 0.0f, rng.range(0.8f, 1.3f), rng.range(0.8f, 1.3f),
                                       rng.range(0.8f, 1.3f), 20, 30, 100, 128);
                }
            }
        }

        // Optional vertical shaft headframe beside exterior apron (flatten pad BEFORE exterior work props)
        const float propSide = -spoilSide;
        bool hasHeadframe = false;
        if (rng.unit() < w.rules.aditHeadframeChance_) {
            const float hx = static_cast<float>(cand.rx) + 0.5f - static_cast<float>(cand.inDx) * (w.rules.aditExteriorRailRunM_ + 1.0f) +
                             static_cast<float>(perpX) * propSide * w.rules.aditHeadframeOffsetM_;
            const float hy = static_cast<float>(cand.ry) + 0.5f - static_cast<float>(cand.inDy) * (w.rules.aditExteriorRailRunM_ + 1.0f) +
                             static_cast<float>(perpY) * propSide * w.rules.aditHeadframeOffsetM_;
            const int hgx = static_cast<int>(std::floor(hx));
            const int hgy = static_cast<int>(std::floor(hy));
            bool flatEnough = true;
            for (int dy = -2; dy <= 2 && flatEnough; ++dy) {
                for (int dx = -2; dx <= 2; ++dx) {
                    if (!caveGenIsOpenExterior(w.in, hgx + dx, hgy + dy) ||
                        w.protectedMask[caveGenIdx(hgx + dx, hgy + dy, width)] != 0 ||
                        w.corridorMask[caveGenIdx(hgx + dx, hgy + dy, width)] != 0) {
                        flatEnough = false;
                        break;
                    }
                }
            }
            if (flatEnough) {
                const float hz = w.out.groundHeight_[caveGenIdx(hgx, hgy, width)];
                for (int dy = -2; dy <= 2; ++dy) {
                    for (int dx = -2; dx <= 2; ++dx) {
                        w.out.groundHeight_[caveGenIdx(hgx + dx, hgy + dy, width)] = hz;
                    }
                }
                if (caveGenTryAddPiece(w, headframe, hx, hy, hz, driftYaw, 0.0f, 1.0f, 1.0f, 1.0f,
                                       10, 40, isWorking ? 60 : 180, 128, false, true)) {
                    hasHeadframe = true;
                }
            }
        }

        // Exterior work props opposite spoil heap (barrels, crates, cable reel, pallet, tools)
        const float basePropX = static_cast<float>(cand.rx) + 0.5f - static_cast<float>(cand.inDx) * 3.5f +
                                static_cast<float>(perpX) * propSide * 3.0f;
        const float basePropY = static_cast<float>(cand.ry) + 0.5f - static_cast<float>(cand.inDy) * 3.5f +
                                static_cast<float>(perpY) * propSide * 3.0f;
        const int workProps[6] = {barrelRusty, barrelWood, crateA, cableReel, palletA, (rng.below(2) == 0 ? pickaxe : shovel)};
        for (int p = 0; p < 6; ++p) {
            const float px = basePropX + static_cast<float>(cand.inDx) * static_cast<float>(p % 3) * -1.3f +
                             static_cast<float>(perpX) * propSide * static_cast<float>(p / 3) * 1.2f;
            const float py = basePropY + static_cast<float>(cand.inDy) * static_cast<float>(p % 3) * -1.3f +
                             static_cast<float>(perpY) * propSide * static_cast<float>(p / 3) * 1.2f;
            const int pgx = static_cast<int>(std::floor(px));
            const int pgy = static_cast<int>(std::floor(py));
            if (caveGenIsOpenExterior(w.in, pgx, pgy) && w.protectedMask[caveGenIdx(pgx, pgy, width)] == 0) {
                caveGenTryAddPiece(w, workProps[p], px, py, w.out.groundHeight_[caveGenIdx(pgx, pgy, width)],
                                   driftYaw + rng.range(-25.0f, 25.0f), 0.0f, 1.0f, 1.0f, 1.0f,
                                   10, 40, isWorking ? 50 : 170, 128);
            }
        }

        CaveEntrance ent;
        ent.featureKind_ = isWorking ? FeatureKind::MineWorking : FeatureKind::MineAbandoned;
        ent.exteriorX_ = cand.ex;
        ent.exteriorY_ = cand.ey;
        ent.portalX_ = cand.rx;
        ent.portalY_ = cand.ry;
        ent.yawDeg_ = caveGenDirToYawDeg(static_cast<float>(cand.ex - cand.rx), static_cast<float>(cand.ey - cand.ry));
        w.out.entrances_.push_back(ent);

        CaveGenMineDrift md;
        md.startX = static_cast<float>(cand.rx) + 0.5f;
        md.startY = static_cast<float>(cand.ry) + 0.5f;
        md.dirX = static_cast<float>(cand.inDx);
        md.dirY = static_cast<float>(cand.inDy);
        md.lengthM = static_cast<float>(maxSafeLen);
        md.floorZ = floorZ;
        md.working = isWorking;
        md.collapsed = hasCollapse;
        md.collapseAtM = collapseAtM;
        w.mineDrifts.push_back(md);

        CaveFeatureSummary feat;
        feat.kind_ = isWorking ? FeatureKind::MineWorking : FeatureKind::MineAbandoned;
        feat.centerX_ = md.startX + md.dirX * (md.lengthM * 0.5f);
        feat.centerY_ = md.startY + md.dirY * (md.lengthM * 0.5f);
        feat.radiusM_ = md.lengthM * 0.5f;
        feat.cellsCarved_ = carved;
        feat.working_ = isWorking;
        feat.hasHeadframe_ = hasHeadframe;
        feat.hasCollapse_ = hasCollapse;
        feat.hasVentShaft_ = hasVentShaft;
        feat.hasRailSpur_ = hasRailSpur;
        feat.excavatedVolumeM3_ = excavatedVolM3;
        feat.spoilVolumeM3_ = spoilVolM3;
        feat.spoilRadiusM_ = spoilR;
        feat.ventShaftX_ = ventX;
        feat.ventShaftY_ = ventY;
        w.out.features_.push_back(feat);
        ++placed;
    }
}

void caveGenCarveQuarries(CaveGenWork& w, Rng& rng) {
    if (!w.in.enableQuarry_ || w.rules.quarryMaxCount_ <= 0) {
        return;
    }
    const int width = w.out.width_;
    const int height = w.out.height_;
    const int qCliffA = w.rules.findPropIndex("MS_Quarry_Cliff_A");
    const int qCliffB = w.rules.findPropIndex("MS_Quarry_Cliff_B");
    const int qCliffC = w.rules.findPropIndex("MS_Quarry_Cliff_C");
    const int chunkLime = w.rules.findPropIndex("ChunkLimestone");
    const int chunkGran = w.rules.findPropIndex("ChunkGranite");
    const int crateB = w.rules.findPropIndex("MS_Wooden_Crate_B");
    const int barrelR = w.rules.findPropIndex("MS_Rusty_Barrel_B");
    const int shovel = w.rules.findPropIndex("Tool_Shovel");

    // Gather mountain-flank boundary cells so quarries reliably find a suitable amphitheatre site
    std::vector<std::pair<int, int>> flankCands;
    const int minPad = static_cast<int>(std::ceil(w.rules.quarryRadiusMaxM_)) + w.rules.mapEdgeMarginM_ + 1;
    for (int y = minPad; y < height - minPad; y += 2) {
        for (int x = minPad; x < width - minPad; x += 2) {
            const size_t i = caveGenIdx(x, y, width);
            if (w.out.terrain_[i] != CellTerrain::Rock || w.protectedMask[i] != 0) {
                continue;
            }
            for (int d = 0; d < 4; ++d) {
                if (caveGenIsOpenExterior(w.in, x + kCaveGenDirX[d] * 2, y + kCaveGenDirY[d] * 2)) {
                    // Offset slightly into the rock flank so the amphitheatre bites into the mountain
                    flankCands.emplace_back(x - kCaveGenDirX[d] * 3, y - kCaveGenDirY[d] * 3);
                    break;
                }
            }
        }
    }
    for (size_t i = flankCands.size(); i > 1; --i) {
        std::swap(flankCands[i - 1], flankCands[rng.below(static_cast<uint32_t>(i))]);
    }

    int placed = 0;
    for (const auto& fc : flankCands) {
        if (placed >= w.rules.quarryMaxCount_) {
            break;
        }
        const float radius = rng.range(w.rules.quarryRadiusMinM_, w.rules.quarryRadiusMaxM_);
        const int rPad = static_cast<int>(std::ceil(radius)) + w.rules.mapEdgeMarginM_ + 1;
        const int cx = fc.first;
        const int cy = fc.second;
        if (cx < rPad || cy < rPad || cx >= width - rPad || cy >= height - rPad) {
            continue;
        }

        // Keep clear of existing mine/cave exterior aprons and spoil heaps
        bool tooCloseEnt = false;
        for (const CaveEntrance& ent : w.out.entrances_) {
            if (std::hypot(static_cast<float>(cx - ent.portalX_), static_cast<float>(cy - ent.portalY_)) < radius + 5.0f) {
                tooCloseEnt = true;
                break;
            }
        }
        if (tooCloseEnt) {
            continue;
        }

        // Quarry sits on a mountain flank: 38..86% solid rock, rest open exterior ground (for haul road entry)
        int rockCells = 0;
        int openCells = 0;
        int totalCells = 0;
        bool clean = true;
        int entryX = -1;
        int entryY = -1;
        float sumOpenX = 0.0f;
        float sumOpenY = 0.0f;

        const int rInt = static_cast<int>(std::ceil(radius));
        for (int y = cy - rInt; y <= cy + rInt && clean; ++y) {
            for (int x = cx - rInt; x <= cx + rInt; ++x) {
                const float d = std::hypot(static_cast<float>(x - cx), static_cast<float>(y - cy));
                if (d > radius) {
                    continue;
                }
                const size_t i = caveGenIdx(x, y, width);
                if (w.protectedMask[i] != 0 || w.out.cellZone_[i] != CaveZone::None ||
                    w.corridorMask[i] != 0 || w.out.terrain_[i] == CellTerrain::RoughStone) {
                    clean = false;
                    break;
                }
                ++totalCells;
                if (w.out.terrain_[i] == CellTerrain::Rock) {
                    ++rockCells;
                } else if (caveGenIsOpenExterior(w.in, x, y)) {
                    ++openCells;
                    sumOpenX += static_cast<float>(x);
                    sumOpenY += static_cast<float>(y);
                    entryX = x;
                    entryY = y;
                }
            }
        }
        if (!clean || totalCells == 0 || openCells < 10) {
            continue;
        }
        const float rockShare = static_cast<float>(rockCells) / static_cast<float>(totalCells);
        if (rockShare < 0.38f || rockShare > 0.86f) {
            continue;
        }
        // Keep away from other cave/mine entrances
        bool tooClose = false;
        for (const CaveEntrance& ent : w.out.entrances_) {
            if (std::hypot(static_cast<float>(cx - ent.portalX_), static_cast<float>(cy - ent.portalY_)) < radius + 8.0f) {
                tooClose = true;
                break;
            }
        }
        if (tooClose) {
            continue;
        }

        const float openDirX = sumOpenX / static_cast<float>(openCells) - static_cast<float>(cx);
        const float openDirY = sumOpenY / static_cast<float>(openCells) - static_cast<float>(cy);
        const float entryAngle = std::atan2(openDirY, openDirX);
        const int benchCount = w.rules.quarryBenchMin_ +
                               static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, w.rules.quarryBenchMax_ - w.rules.quarryBenchMin_ + 1))));
        const float baseZ = w.in.groundHeight_[caveGenIdx(entryX, entryY, width)];
        const float floorZ = std::max(w.in.waterTable_ + 0.6f, baseZ - static_cast<float>(benchCount - 1) * 0.75f);

        int carved = 0;
        int portalX = cx;
        int portalY = cy;
        for (int y = cy - rInt; y <= cy + rInt; ++y) {
            for (int x = cx - rInt; x <= cx + rInt; ++x) {
                const float dx = static_cast<float>(x - cx);
                const float dy = static_cast<float>(y - cy);
                const float d = std::hypot(dx, dy);
                if (d > radius) {
                    continue;
                }
                const size_t i = caveGenIdx(x, y, width);
                if (w.protectedMask[i] != 0) {
                    continue;
                }
                // Check if cell lies on the sloped haul ramp connecting exterior entry to inner benches
                const float ang = std::atan2(dy, dx);
                float dAng = std::abs(ang - entryAngle);
                if (dAng > kCaveGenPi) {
                    dAng = kCaveGenTwoPi - dAng;
                }
                const float arcDist = d * dAng;
                const bool onRamp = (arcDist <= w.rules.quarryRampWidthM_ * 0.55f);

                // Stepped concentric benches
                const float fromEdge = radius - d;
                const int benchIdx = std::min(benchCount - 1, static_cast<int>(fromEdge / std::max(2.0f, w.rules.quarryBenchWidthM_)));
                const float benchZ = baseZ - static_cast<float>(benchIdx) * 0.75f;
                const float rampZ = baseZ - (baseZ - floorZ) * caveGenClamp(1.0f - d / std::max(1.0f, radius), 0.0f, 1.0f);
                const float targetZ = std::max(w.in.waterTable_ + 0.5f, onRamp ? rampZ : benchZ);

                if (w.out.terrain_[i] == CellTerrain::Rock) {
                    ++carved;
                    portalX = x;
                    portalY = y;
                }
                w.out.terrain_[i] = CellTerrain::RoughStone;
                w.out.roof_[i] = CellRoof::None;  // Open-cast quarry pit
                w.out.groundHeight_[i] = targetZ;
                w.out.cellZone_[i] = onRamp ? CaveZone::QuarryRamp : CaveZone::QuarryBench;
                w.supportMask[i] = 0;
                if (onRamp) {
                    w.corridorMask[i] = 1;
                }
            }
        }

        // Dress quarry outer rock wall with Megascans Quarry Cliff pieces
        const float stepAng = w.rules.quarryCliffPropSpacingM_ / std::max(4.0f, radius);
        for (float a = 0.0f; a < kCaveGenTwoPi; a += stepAng) {
            const float rx = static_cast<float>(cx) + std::cos(a) * (radius - 0.6f);
            const float ry = static_cast<float>(cy) + std::sin(a) * (radius - 0.6f);
            const int gx = static_cast<int>(std::floor(rx));
            const int gy = static_cast<int>(std::floor(ry));
            if (!caveGenInBounds(gx, gy, width, height)) {
                continue;
            }
            const size_t gi = caveGenIdx(gx, gy, width);
            if (w.out.cellZone_[gi] != CaveZone::QuarryBench) {
                continue;
            }
            int rockDx = 0;
            int rockDy = 0;
            if (!caveGenFindAdjacentRockDir(w.out, gx, gy, rockDx, rockDy)) {
                continue;
            }
            const float yaw = caveGenDirToYawDeg(static_cast<float>(-rockDx), static_cast<float>(-rockDy));
            const int pick = (rng.below(3) == 0) ? qCliffA : ((rng.below(2) == 0) ? qCliffB : qCliffC);
            caveGenTryAddPiece(w, pick, rx, ry, w.out.groundHeight_[gi] - 0.08f, yaw, 0.0f,
                               0.75f, 0.75f, 1.15f, 15, 35, 110, 128);
        }

        // Scatter cut stone chunks and quarry gear on benches (outside haul ramp)
        const int chunks = w.rules.quarryChunkMin_ +
                           static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, w.rules.quarryChunkMax_ - w.rules.quarryChunkMin_ + 1))));
        for (int k = 0; k < chunks; ++k) {
            const float a = rng.range(0.0f, kCaveGenTwoPi);
            const float d = rng.range(1.5f, radius - 1.8f);
            const float px = static_cast<float>(cx) + std::cos(a) * d;
            const float py = static_cast<float>(cy) + std::sin(a) * d;
            const int gx = static_cast<int>(std::floor(px));
            const int gy = static_cast<int>(std::floor(py));
            if (!caveGenInBounds(gx, gy, width, height)) {
                continue;
            }
            const size_t gi = caveGenIdx(gx, gy, width);
            if (w.out.cellZone_[gi] != CaveZone::QuarryBench || w.corridorMask[gi] != 0) {
                continue;
            }
            const int kind = (k < 2) ? crateB : ((k == 2) ? barrelR : ((k == 3) ? shovel : ((k % 2 == 0) ? chunkLime : chunkGran)));
            caveGenTryAddPiece(w, kind, px, py, w.out.groundHeight_[gi], rng.range(0.0f, 359.0f), 0.0f,
                               1.0f, 1.0f, 1.0f, 10, 20, 90, 128);
        }

        CaveEntrance ent;
        ent.featureKind_ = FeatureKind::Quarry;
        ent.exteriorX_ = entryX;
        ent.exteriorY_ = entryY;
        ent.portalX_ = portalX;
        ent.portalY_ = portalY;
        ent.yawDeg_ = caveGenDirToYawDeg(openDirX, openDirY);
        w.out.entrances_.push_back(ent);

        CaveFeatureSummary feat;
        feat.kind_ = FeatureKind::Quarry;
        feat.centerX_ = static_cast<float>(cx) + 0.5f;
        feat.centerY_ = static_cast<float>(cy) + 0.5f;
        feat.radiusM_ = radius;
        feat.cellsCarved_ = carved;
        w.out.features_.push_back(feat);
        ++placed;
    }
}

// ---------- Pass 5: Distance Field, Cave Dressing, Hives & Texture Blends ----------
void caveGenComputeEntranceDistances(CaveGenWork& w) {
    const int width = w.out.width_;
    const int height = w.out.height_;
    std::queue<int> q;

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const size_t i = caveGenIdx(x, y, width);
            if (w.out.cellZone_[i] == CaveZone::None && caveGenTerrainWalkable(w.out.terrain_[i])) {
                w.out.distFromEntrance_[i] = 0.0f;
                q.push(static_cast<int>(i));
            }
        }
    }

    while (!q.empty()) {
        const int cur = q.front();
        q.pop();
        const int cx = cur % width;
        const int cy = cur / width;
        const float cd = w.out.distFromEntrance_[static_cast<size_t>(cur)];
        for (int d = 0; d < 4; ++d) {
            const int nx = cx + kCaveGenDirX[d];
            const int ny = cy + kCaveGenDirY[d];
            if (!caveGenInBounds(nx, ny, width, height)) {
                continue;
            }
            const size_t ni = caveGenIdx(nx, ny, width);
            if (!caveGenTerrainWalkable(w.out.terrain_[ni])) {
                continue;
            }
            if (cd + 1.0f < w.out.distFromEntrance_[ni]) {
                w.out.distFromEntrance_[ni] = cd + 1.0f;
                q.push(static_cast<int>(ni));
            }
        }
    }
}

void caveGenDressInterior(CaveGenWork& w) {
    const int width = w.out.width_;
    const int height = w.out.height_;
    Rng rng(splitMix64(w.in.seed_ ^ 0x44524553ULL), kCaveGenStreamDress);

    const int stalacS = w.rules.findPropIndex("Cave_Stalactite_S");
    const int stalacM = w.rules.findPropIndex("Cave_Stalactite_M");
    const int stalacL = w.rules.findPropIndex("Cave_Stalactite_L");
    const int stalagS = w.rules.findPropIndex("Cave_Stalagmite_S");
    const int stalagM = w.rules.findPropIndex("Cave_Stalagmite_M");
    const int stalagL = w.rules.findPropIndex("Cave_Stalagmite_L");
    const int flowDrapery = w.rules.findPropIndex("Cave_Flowstone_Drapery");
    const int wetFaceA = w.rules.findPropIndex("Fall_Face_A");
    const int wetFaceB = w.rules.findPropIndex("Fall_Face_B");
    const int leakDecal = w.rules.findPropIndex("MS_Leakage_Decal_A");
    const int mudStain = w.rules.findPropIndex("MS_Mud_Stain_A");
    const int poolBed = w.rules.findPropIndex("Pool_Bed");
    const int guanoKind = w.rules.findPropIndex("Cave_Guano_Mound");
    const int oreGlint = w.rules.findPropIndex("Cave_Ore_Glint");
    const int crystalKind = w.rules.findPropIndex("Cave_Crystal_Cluster");
    const int screeA = w.rules.findPropIndex("Scree_Stone_A");
    const int screeB = w.rules.findPropIndex("Scree_Stone_B");
    const int pebbleA = w.rules.findPropIndex("Pebble_Cluster_A");
    const int limRubble = w.rules.findPropIndex("MS_Limestone_Rocks_A");
    const int hiveKind = w.rules.findPropIndex("Hive");

    // Rock-kit wall lining & corner breaking pieces (assets/rock_kit.json)
    std::vector<int> footIdx;
    for (const std::string& nm : w.rules.footPieceKinds_) {
        const int idx = w.rules.findPropIndex(nm);
        if (idx >= 0) footIdx.push_back(idx);
    }
    std::vector<int> lipIdx;
    for (const std::string& nm : w.rules.lipPieceKinds_) {
        const int idx = w.rules.findPropIndex(nm);
        if (idx >= 0) lipIdx.push_back(idx);
    }
    std::vector<int> hivePropIndices;
    for (const std::string& name : w.rules.hivePropKinds_) {
        const int idx = w.rules.findPropIndex(name);
        if (idx >= 0) {
            hivePropIndices.push_back(idx);
        }
    }

    // 1. Per-cell speleothems, wet walls, ore glints, rubble toe & crystals
    for (int y = 1; y < height - 1; ++y) {
        for (int x = 1; x < width - 1; ++x) {
            const size_t i = caveGenIdx(x, y, width);
            const CaveZone z = w.out.cellZone_[i];
            if (z == CaveZone::None || w.out.terrain_[i] == CellTerrain::Rock) {
                continue;
            }
            const float floorZ = w.out.groundHeight_[i];
            const float ceilZ = floorZ + w.rules.ceilingHeightM_;
            const bool isNatural = (z == CaveZone::NaturalTunnel || z == CaveZone::Chamber ||
                                    z == CaveZone::RiverCave || z == CaveZone::SeaCave);
            const bool isMine = (z == CaveZone::MineAdit || z == CaveZone::MineCollapse || z == CaveZone::MineVentShaft);
            const bool hasThickRoof = (w.out.roof_[i] == CellRoof::Thick);

            // Adjacent rock walls, rock-kit lining (breaks voxel staircase look) & ore exposure
            int adjRockDir = -1;
            for (int d = 0; d < 4; ++d) {
                const int nx = x + kCaveGenDirX[d];
                const int ny = y + kCaveGenDirY[d];
                const size_t ni = caveGenIdx(nx, ny, width);
                if (w.out.terrain_[ni] != CellTerrain::Rock) {
                    continue;
                }
                if (adjRockDir < 0) {
                    adjRockDir = d;
                }
                const float faceYaw = caveGenDirToYawDeg(static_cast<float>(-kCaveGenDirX[d]),
                                                         static_cast<float>(-kCaveGenDirY[d]));

                // Wall-to-floor toe rock kit piece to break 90-degree floor crease
                if (isNatural && w.corridorMask[i] == 0 && !footIdx.empty() && rng.unit() < w.rules.footChance_) {
                    const int fPick = footIdx[rng.below(static_cast<uint32_t>(footIdx.size()))];
                    const float fx = static_cast<float>(x) + 0.5f + static_cast<float>(kCaveGenDirX[d]) * 0.34f;
                    const float fy = static_cast<float>(y) + 0.5f + static_cast<float>(kCaveGenDirY[d]) * 0.34f;
                    caveGenTryAddPiece(w, fPick, fx, fy, floorZ - 0.04f, faceYaw + rng.range(-12.0f, 12.0f), 0.0f,
                                       rng.range(0.85f, 1.2f), rng.range(0.80f, 1.15f), rng.range(0.75f, 1.15f),
                                       55, 175, 80, 128, true, false);
                }

                // Cenote & skylight rim lips overhanging the opening
                if ((z == CaveZone::Cenote || z == CaveZone::Skylight) && !lipIdx.empty() && rng.unit() < w.rules.lipChance_) {
                    const int lPick = lipIdx[rng.below(static_cast<uint32_t>(lipIdx.size()))];
                    const float lx = static_cast<float>(x) + 0.5f + static_cast<float>(kCaveGenDirX[d]) * 0.42f;
                    const float ly = static_cast<float>(y) + 0.5f + static_cast<float>(kCaveGenDirY[d]) * 0.42f;
                    const float lipZ = std::min(floorZ + w.rules.ceilingHeightM_ - 0.85f,
                                                floorZ + std::max(1.8f, w.in.rockHeight_[ni] * 0.35f));
                    caveGenTryAddPiece(w, lPick, lx, ly, lipZ, faceYaw + rng.range(-10.0f, 10.0f), rng.range(-4.0f, 4.0f),
                                       rng.range(0.9f, 1.2f), rng.range(0.85f, 1.15f), rng.range(0.85f, 1.15f),
                                       195, 165, 65, 128, true, false);
                }

                // Exposed ore vein glint on rock wall (both natural caves and mines!)
                if (!w.in.oreKind_.empty() && w.in.oreKind_[ni] != OreKind::None && (isNatural || isMine) &&
                    rng.unit() < w.rules.oreGlintChance_) {
                    const float wx = static_cast<float>(x) + 0.5f + static_cast<float>(kCaveGenDirX[d]) * 0.42f;
                    const float wy = static_cast<float>(y) + 0.5f + static_cast<float>(kCaveGenDirY[d]) * 0.42f;
                    const float wz = floorZ + rng.range(1.2f, 2.3f);
                    caveGenTryAddPiece(w, oreGlint, wx, wy, wz, faceYaw, 0.0f, rng.range(0.85f, 1.25f), 1.0f,
                                       rng.range(0.85f, 1.25f), 0, 140, 20, caveGenOreTint(w.in.oreKind_[ni]),
                                       true, false);
                }
            }

            const bool nearWall = (adjRockDir >= 0);

            if (isNatural && hasThickRoof) {
                // Stalactites strictly under Thick roof (top flush at ceilZ, bottom >= stalactiteClearanceFloorM above floor)
                const float prob = w.rules.stalactiteDensity_ * (nearWall ? (1.0f + w.rules.stalactiteWallBias_) : 0.7f);
                if (rng.unit() < prob) {
                    const uint32_t roll = rng.below(10);
                    int sKind = stalacS;
                    if (z == CaveZone::Chamber && roll >= 8) {
                        sKind = stalacL;
                    } else if (roll >= 4) {
                        sKind = stalacM;
                    }
                    if (sKind >= 0) {
                        const PropDef& sDef = w.rules.props_[static_cast<size_t>(sKind)];
                        const float maxAllowedH = std::max(0.35f, w.rules.ceilingHeightM_ - w.rules.stalactiteClearanceFloorM_);
                        const float desiredScaleZ = rng.range(0.78f, 1.12f);
                        const float actualH = std::min(maxAllowedH, sDef.sizeZ_ * desiredScaleZ);
                        const float scaleZ = actualH / std::max(0.05f, sDef.sizeZ_);
                        const float px = static_cast<float>(x) + rng.range(0.25f, 0.75f);
                        const float py = static_cast<float>(y) + rng.range(0.25f, 0.75f);
                        caveGenTryAddPiece(w, sKind, px, py, ceilZ - actualH, rng.range(0.0f, 359.0f),
                                           rng.range(-2.0f, 2.0f), rng.range(0.8f, 1.15f), rng.range(0.8f, 1.15f),
                                           scaleZ, 10, 210, 60, 132, true, false);
                    }
                }

                // Stalagmites on floor near walls (never in central walkable corridor!)
                if (nearWall && w.corridorMask[i] == 0 && caveGenTerrainWalkable(w.out.terrain_[i]) &&
                    rng.unit() < w.rules.stalagmiteDensity_) {
                    const uint32_t roll = rng.below(10);
                    const int gKind = (z == CaveZone::Chamber && roll >= 8) ? stalagL : ((roll >= 5) ? stalagM : stalagS);
                    const float px = static_cast<float>(x) + 0.5f + static_cast<float>(kCaveGenDirX[adjRockDir]) * 0.20f;
                    const float py = static_cast<float>(y) + 0.5f + static_cast<float>(kCaveGenDirY[adjRockDir]) * 0.20f;
                    caveGenTryAddPiece(w, gKind, px, py, floorZ, rng.range(0.0f, 359.0f), rng.range(-2.5f, 2.5f),
                                       rng.range(0.8f, 1.12f), rng.range(0.8f, 1.12f), rng.range(0.75f, 1.15f),
                                       15, 195, 70, 134, false, true);
                }

                // Flowstone drapery & wet wall overlays
                if (nearWall) {
                    const float wx = static_cast<float>(x) + 0.5f + static_cast<float>(kCaveGenDirX[adjRockDir]) * 0.36f;
                    const float wy = static_cast<float>(y) + 0.5f + static_cast<float>(kCaveGenDirY[adjRockDir]) * 0.36f;
                    const float wyaw = caveGenDirToYawDeg(static_cast<float>(-kCaveGenDirX[adjRockDir]),
                                                          static_cast<float>(-kCaveGenDirY[adjRockDir]));
                    if (rng.unit() < w.rules.flowstoneWallChance_) {
                        caveGenTryAddPiece(w, flowDrapery, wx, wy, floorZ, wyaw, 0.0f, rng.range(0.85f, 1.15f), 1.0f,
                                           rng.range(0.85f, 1.05f), 20, 220, 50, 140, true, false);
                    } else if (rng.unit() < w.rules.wetWallChance_) {
                        const int wfKind = (rng.below(2) == 0) ? wetFaceA : wetFaceB;
                        caveGenTryAddPiece(w, wfKind, wx, wy, floorZ, wyaw, 0.0f, 0.85f, 0.85f,
                                           w.rules.ceilingHeightM_ / 4.0f, 40, 240, 80, 110, true, false);
                    } else if (rng.unit() < w.rules.wetDecalChance_) {
                        caveGenTryAddPiece(w, leakDecal, wx, wy, floorZ + 0.4f, wyaw, 0.0f, 0.9f, 1.0f, 0.9f,
                                           20, 230, 90, 128, true, false);
                    }
                }

                // Rubble toe & crystals
                if (nearWall && w.corridorMask[i] == 0 && rng.unit() < w.rules.rubbleToeChance_) {
                    const int rPick = (rng.below(4) == 0) ? limRubble : ((rng.below(3) == 0) ? pebbleA : ((rng.below(2) == 0) ? screeA : screeB));
                    caveGenTryAddPiece(w, rPick, static_cast<float>(x) + rng.range(0.25f, 0.75f),
                                       static_cast<float>(y) + rng.range(0.25f, 0.75f), floorZ,
                                       rng.range(0.0f, 359.0f), 0.0f, rng.range(0.9f, 1.3f), rng.range(0.9f, 1.3f),
                                       rng.range(0.9f, 1.3f), 30, 120, 110, 128, true, false);
                }
                if (nearWall && w.corridorMask[i] == 0 && w.out.distFromEntrance_[i] >= 8.0f &&
                    rng.unit() < w.rules.crystalClusterChance_) {
                    caveGenTryAddPiece(w, crystalKind, static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f,
                                       floorZ, rng.range(0.0f, 359.0f), 0.0f, rng.range(0.75f, 1.15f),
                                       rng.range(0.75f, 1.15f), rng.range(0.75f, 1.15f), 0, 180, 10, 190, true, false);
                }
            }
        }
    }

    // 2. Chamber features: pools, guano mounds, and Chitinid brood mound (Hive) spots
    int hivesPlaced = 0;
    for (CaveGenChamber& ch : w.chambers) {
        const int gx = static_cast<int>(std::floor(ch.x));
        const int gy = static_cast<int>(std::floor(ch.y));
        if (!caveGenInBounds(gx, gy, width, height)) {
            continue;
        }
        const size_t ci = caveGenIdx(gx, gy, width);
        const float entDist = w.out.distFromEntrance_[ci];
        const bool isDark = (w.out.roof_[ci] == CellRoof::Thick && entDist >= w.rules.guanoMinEntranceDistM_);

        // Shallow cave pool in damp chamber corner
        if (rng.unit() < w.rules.poolChancePerChamber_) {
            const float pr = rng.range(w.rules.poolRadiusMinM_, w.rules.poolRadiusMaxM_);
            const float px = ch.x + rng.range(-1.2f, 1.2f);
            const float py = ch.y + rng.range(-1.2f, 1.2f);
            const int pgx = static_cast<int>(std::floor(px));
            const int pgy = static_cast<int>(std::floor(py));
            if (caveGenInBounds(pgx, pgy, width, height) && w.out.terrain_[caveGenIdx(pgx, pgy, width)] != CellTerrain::Rock) {
                ch.hasPool = true;
                for (int dy = -2; dy <= 2; ++dy) {
                    for (int dx = -2; dx <= 2; ++dx) {
                        const int tx = pgx + dx;
                        const int ty = pgy + dy;
                        if (!caveGenInBounds(tx, ty, width, height)) continue;
                        const size_t ti = caveGenIdx(tx, ty, width);
                        if (w.out.terrain_[ti] != CellTerrain::Rock && w.out.cellZone_[ti] == CaveZone::Chamber &&
                            std::hypot(static_cast<float>(dx), static_cast<float>(dy)) <= pr) {
                            w.out.terrain_[ti] = CellTerrain::ShallowWater;
                            w.out.groundHeight_[ti] -= 0.12f;
                        }
                    }
                }
                caveGenTryAddPiece(w, poolBed, px, py, w.out.groundHeight_[caveGenIdx(pgx, pgy, width)],
                                   rng.range(0.0f, 359.0f), 0.0f, pr * 0.7f, pr * 0.7f, 1.0f, 30, 255, 40, 128, true, false);
                caveGenTryAddPiece(w, mudStain, px + 0.5f, py - 0.4f, w.out.groundHeight_[caveGenIdx(pgx, pgy, width)] + 0.02f,
                                   rng.range(0.0f, 359.0f), 0.0f, 1.2f, 1.2f, 1.0f, 10, 240, 80, 128, true, false);
            }
        }

        // Guano mound under dark chamber ceiling (no bats modelled)
        if (isDark && rng.unit() < w.rules.guanoChancePerDarkChamber_) {
            const float gxPos = ch.x + rng.range(-1.5f, 1.5f);
            const float gyPos = ch.y + rng.range(-1.5f, 1.5f);
            const int ggx = static_cast<int>(std::floor(gxPos));
            const int ggy = static_cast<int>(std::floor(gyPos));
            if (caveGenInBounds(ggx, ggy, width, height)) {
                const size_t gi = caveGenIdx(ggx, ggy, width);
                if (w.out.terrain_[gi] == CellTerrain::RoughStone && w.out.roof_[gi] == CellRoof::Thick) {
                    ch.hasGuano = true;
                    caveGenTryAddPiece(w, guanoKind, gxPos, gyPos, w.out.groundHeight_[gi], rng.range(0.0f, 359.0f),
                                       0.0f, rng.range(0.85f, 1.35f), rng.range(0.85f, 1.35f), rng.range(0.8f, 1.2f),
                                       0, 120, 140, 128, true, false);
                }
            }
        }

        // Chitinid brood mound spot (existing Hives.json defs)
        if (hivesPlaced < w.rules.hiveMaxSpotsPerMap_ && w.out.roof_[ci] == CellRoof::Thick &&
            entDist >= w.rules.hiveMinEntranceDistM_ && rng.unit() < w.rules.hiveSpotChancePerDeepChamber_) {
            // Find an open non-corridor floor cell inside the chamber
            int hx = -1;
            int hy = -1;
            for (int tryIdx = 0; tryIdx < 24; ++tryIdx) {
                const float ang = rng.range(0.0f, kCaveGenTwoPi);
                const float rad = rng.range(1.1f, std::max(1.4f, ch.radius - 0.9f));
                const int tx = static_cast<int>(std::floor(ch.x + std::cos(ang) * rad));
                const int ty = static_cast<int>(std::floor(ch.y + std::sin(ang) * rad));
                if (!caveGenInBounds(tx, ty, width, height)) continue;
                const size_t ti = caveGenIdx(tx, ty, width);
                if (w.out.terrain_[ti] == CellTerrain::RoughStone && w.out.roof_[ti] == CellRoof::Thick &&
                    w.corridorMask[ti] == 0) {
                    hx = tx;
                    hy = ty;
                    break;
                }
            }
            if (hx >= 0) {
                const float hpx = static_cast<float>(hx) + 0.5f;
                const float hpy = static_cast<float>(hy) + 0.5f;
                const float hpz = w.out.groundHeight_[caveGenIdx(hx, hy, width)];
                size_t hivePieceIdx = 0;
                if (caveGenTryAddPiece(w, hiveKind, hpx, hpy, hpz, rng.range(0.0f, 359.0f), 0.0f,
                                       1.0f, 1.0f, 1.0f, 0, 140, 60, 128, false, true, &hivePieceIdx)) {
                    HiveSpot spot;
                    spot.defName_ = "Hive";
                    spot.cellX_ = hx;
                    spot.cellY_ = hy;
                    spot.x_ = hpx;
                    spot.y_ = hpy;
                    spot.z_ = hpz;
                    spot.propPieceIndices_.push_back(hivePieceIdx);

                    // Scatter Hives.json props around the brood mound (guaranteed 1 glow pod for readability)
                    const int glowPodKind = w.rules.findPropIndex("HiveGlowPodCluster");
                    for (int p = 0; p < w.rules.hivePropsPerSpot_ && !hivePropIndices.empty(); ++p) {
                        const int pKind = (p == 0 && glowPodKind >= 0)
                                              ? glowPodKind
                                              : hivePropIndices[rng.below(static_cast<uint32_t>(hivePropIndices.size()))];
                        for (int pt = 0; pt < 10; ++pt) {
                            const float ang = rng.range(0.0f, kCaveGenTwoPi);
                            const float rad = rng.range(1.1f, w.rules.hivePropRadiusM_);
                            const float px = hpx + std::cos(ang) * rad;
                            const float py = hpy + std::sin(ang) * rad;
                            const int pgx = static_cast<int>(std::floor(px));
                            const int pgy = static_cast<int>(std::floor(py));
                            if (!caveGenInBounds(pgx, pgy, width, height)) continue;
                            const size_t pgi = caveGenIdx(pgx, pgy, width);
                            if (w.out.terrain_[pgi] == CellTerrain::Rock || w.corridorMask[pgi] != 0) continue;
                            size_t pidx = 0;
                            if (caveGenTryAddPiece(w, pKind, px, py, w.out.groundHeight_[pgi], rng.range(0.0f, 359.0f),
                                                   0.0f, 1.0f, 1.0f, 1.0f, 0, 160, 40, 128, false, true, &pidx)) {
                                spot.propPieceIndices_.push_back(pidx);
                                break;
                            }
                        }
                    }
                    w.out.hiveSpots_.push_back(spot);
                    ch.hasHive = true;
                    ++hivesPlaced;
                }
            }
        }
    }
}

// How much of what is round a place is rock, 0 to 1, smooth over about two metres.
float caveGenRockShare(const CaveOutput& out, float x, float y) {
    constexpr float kReach = 2.0f;
    float rock = 0.0f;
    float all = 0.0f;
    const int cx = static_cast<int>(std::floor(x));
    const int cy = static_cast<int>(std::floor(y));
    for (int ny = cy - 2; ny <= cy + 2; ++ny) {
        for (int nx = cx - 2; nx <= cx + 2; ++nx) {
            const float dx = static_cast<float>(nx) + 0.5f - x;
            const float dy = static_cast<float>(ny) + 0.5f - y;
            const float near = 1.0f - (dx * dx + dy * dy) / (kReach * kReach);
            if (near <= 0.0f || !caveGenInBounds(nx, ny, out.width_, out.height_)) {
                continue;
            }
            all += near * near;
            if (out.terrain_[caveGenIdx(nx, ny, out.width_)] == CellTerrain::Rock) {
                rock += near * near;
            }
        }
    }
    return all > 0.0f ? rock / all : 1.0f;
}

// Rock faces along the walls. They follow the wall's smooth line, not the steps of the cells: each stands where half of what
// is round it is rock, square to that line, and is only as wide as it can be without a side sticking out into the cave.
void caveGenLineWalls(CaveGenWork& w, Rng& rng, const std::vector<int>& faces, const std::vector<int>& feet) {
    if (faces.empty()) {
        return;
    }
    struct Face {
        float x, y, nx, ny, wide;
    };
    const int width = w.out.width_;
    const int height = w.out.height_;
    std::vector<std::vector<Face>> done(w.out.terrain_.size() == 0 ? 0 : static_cast<size_t>((width / 4 + 1) * (height / 4 + 1)));
    const auto bucket = [width](int bx, int by) { return static_cast<size_t>(by * (width / 4 + 1) + bx); };
    const uint64_t patchSeed = splitMix64(w.in.seed_ ^ 0x57414C4CULL);
    const int corner = w.rules.findPropIndex(w.rules.wallCornerKind_);
    for (int y = 1; y < height - 1; ++y) {
        for (int x = 1; x < width - 1; ++x) {
            const size_t i = caveGenIdx(x, y, width);
            const CaveZone z = w.out.cellZone_[i];
            const bool mine = z == CaveZone::MineAdit || z == CaveZone::MineCollapse || z == CaveZone::MineVentShaft;
            const bool natural = z == CaveZone::NaturalTunnel || z == CaveZone::Chamber || z == CaveZone::RiverCave || z == CaveZone::SeaCave ||
                                 z == CaveZone::Cenote || z == CaveZone::Skylight;
            if (w.out.terrain_[i] == CellTerrain::Rock || (!mine && !natural)) {
                continue;
            }
            for (int d = 0; d < 4; ++d) {
                if (w.out.terrain_[caveGenIdx(x + kCaveGenDirX[d], y + kCaveGenDirY[d], width)] != CellTerrain::Rock) {
                    continue;
                }
                const float sx = static_cast<float>(x) + 0.5f + 0.5f * static_cast<float>(kCaveGenDirX[d]);
                const float sy = static_cast<float>(y) + 0.5f + 0.5f * static_cast<float>(kCaveGenDirY[d]);
                float px = sx;
                float py = sy;
                float nx = static_cast<float>(kCaveGenDirX[d]);  // into the rock
                float ny = static_cast<float>(kCaveGenDirY[d]);
                for (int turn = 0; turn < 4; ++turn) {
                    constexpr float kStep = 0.25f;
                    const float gx = (caveGenRockShare(w.out, px + kStep, py) - caveGenRockShare(w.out, px - kStep, py)) / (2.0f * kStep);
                    const float gy = (caveGenRockShare(w.out, px, py + kStep) - caveGenRockShare(w.out, px, py - kStep)) / (2.0f * kStep);
                    const float steep = std::sqrt(gx * gx + gy * gy);
                    if (steep < 0.05f) {
                        break;
                    }
                    nx = gx / steep;
                    ny = gy / steep;
                    const float move = caveGenClamp((0.5f - caveGenRockShare(w.out, px, py)) / steep, -0.3f, 0.3f);
                    px = caveGenClamp(px + nx * move, sx - 0.6f, sx + 0.6f);
                    py = caveGenClamp(py + ny * move, sy - 0.6f, sy + 0.6f);
                }
                const int kind = faces[std::min(faces.size() - 1, static_cast<size_t>(caveGenValueNoise(patchSeed, px, py, 7.0f) * static_cast<float>(faces.size())))];
                const PropDef& def = w.rules.props_[static_cast<size_t>(kind)];
                float half = 0.5f * def.sizeX_;
                while (half > 0.55f && std::min(caveGenRockShare(w.out, px - ny * half, py + nx * half), caveGenRockShare(w.out, px + ny * half, py - nx * half)) < 0.44f) {
                    half -= 0.15f;
                }
                const Face face{px, py, nx, ny, 2.0f * half};
                const int bx = std::clamp(static_cast<int>(px) / 4, 0, width / 4);
                const int by = std::clamp(static_cast<int>(py) / 4, 0, height / 4);
                bool taken = false;
                for (int qy = std::max(0, by - 1); qy <= std::min(height / 4, by + 1) && !taken; ++qy) {
                    for (int qx = std::max(0, bx - 1); qx <= std::min(width / 4, bx + 1) && !taken; ++qx) {
                        for (const Face& other : done[bucket(qx, qy)]) {
                            const float apart = std::hypot(other.x - px, other.y - py);
                            if (apart < 0.36f * std::min(face.wide, other.wide) && other.nx * nx + other.ny * ny > 0.8f) {
                                taken = true;
                                break;
                            }
                        }
                    }
                }
                if (taken) {
                    continue;
                }
                done[bucket(bx, by)].push_back(face);
                if (rng.unit() >= (mine ? w.rules.mineWallCoverage_ : w.rules.naturalWallCoverage_)) {
                    continue;
                }
                // Out from the smooth line far enough to hide the cells' corners, but in the open cell it belongs to.
                const float ox = caveGenClamp(px - nx * 0.24f, static_cast<float>(x) + 0.02f, static_cast<float>(x) + 0.98f);
                const float oy = caveGenClamp(py - ny * 0.24f, static_cast<float>(y) + 0.02f, static_cast<float>(y) + 0.98f);
                caveGenTryAddPiece(w, kind, ox, oy, w.out.groundHeight_[i], caveGenDirToYawDeg(-nx, -ny) + rng.range(-1.0f, 1.0f) * w.rules.wallYawJitterDeg_,
                                   rng.range(-1.0f, 1.0f) * w.rules.wallLeanMaxDeg_, face.wide / std::max(0.1f, def.sizeX_) * rng.range(1.0f, w.rules.wallScaleMax_),
                                   rng.range(w.rules.wallScaleMin_, w.rules.wallScaleMax_), w.rules.ceilingHeightM_ / std::max(0.1f, def.sizeZ_),
                                   z == CaveZone::Cenote || z == CaveZone::Skylight ? 150 : 35, mine ? 85 : 195, 70, 128, true, false);
                // What has crumbled off the rock lies along its foot.
                if (!feet.empty() && caveGenTerrainWalkable(w.out.terrain_[i]) && w.out.terrain_[i] != CellTerrain::ShallowWater &&
                    rng.unit() < w.rules.wallFootChance_) {
                    const int foot = feet[rng.below(static_cast<uint32_t>(feet.size()))];
                    caveGenTryAddPiece(w, foot, caveGenClamp(ox - nx * 0.10f, static_cast<float>(x) + 0.02f, static_cast<float>(x) + 0.98f),
                                       caveGenClamp(oy - ny * 0.10f, static_cast<float>(y) + 0.02f, static_cast<float>(y) + 0.98f), w.out.groundHeight_[i],
                                       caveGenDirToYawDeg(-nx, -ny) + rng.range(-6.0f, 6.0f), 0.0f,
                                       face.wide / std::max(0.1f, w.rules.props_[static_cast<size_t>(foot)].sizeX_) * rng.range(0.9f, 1.15f), rng.range(0.75f, 1.05f),
                                       rng.range(0.75f, 1.2f), 25, 140, 85, 128, true, false);
                }
            }
            // A corner of rock that sticks out into the cave gets a rough half column over its edge.
            for (int d = 0; d < 4; ++d) {
                const int dx = (d & 1) != 0 ? 1 : -1;
                const int dy = (d & 2) != 0 ? 1 : -1;
                if (corner < 0 || w.out.terrain_[caveGenIdx(x + dx, y + dy, width)] != CellTerrain::Rock ||
                    w.out.terrain_[caveGenIdx(x + dx, y, width)] == CellTerrain::Rock || w.out.terrain_[caveGenIdx(x, y + dy, width)] == CellTerrain::Rock) {
                    continue;
                }
                const float fx = static_cast<float>(dx);
                const float fy = static_cast<float>(dy);
                caveGenTryAddPiece(w, corner, static_cast<float>(x) + 0.5f + 0.48f * fx, static_cast<float>(y) + 0.5f + 0.48f * fy, w.out.groundHeight_[i],
                                   caveGenDirToYawDeg(-fx, -fy) + rng.range(-1.0f, 1.0f) * w.rules.wallYawJitterDeg_, 0.0f,
                                   rng.range(1.0f, w.rules.wallScaleMax_), rng.range(1.0f, w.rules.wallScaleMax_),
                                   w.rules.ceilingHeightM_ / std::max(0.1f, w.rules.props_[static_cast<size_t>(corner)].sizeZ_), 35, mine ? 85 : 195, 70, 128, true,
                                   false);
            }
        }
    }
}

// Rough rock over the flat ceilings and floors, and what falls or drips from them. Its own stream of chance, after everything
// else: the caves themselves don't change with it.
void caveGenRoughen(CaveGenWork& w) {
    const int width = w.out.width_;
    const int height = w.out.height_;
    Rng rng(splitMix64(w.in.seed_ ^ 0x524F554748ULL), kCaveGenStreamDress);
    const auto kinds = [&w](const std::vector<std::string>& names) {
        std::vector<int> found;
        for (const std::string& name : names) {
            const int idx = w.rules.findPropIndex(name);
            if (idx >= 0) {
                found.push_back(idx);
            }
        }
        return found;
    };
    const std::vector<int> ceilings = kinds(w.rules.ceilingKinds_);
    const std::vector<int> floors = kinds(w.rules.floorKinds_);
    const int straws = w.rules.findPropIndex("Cave_Straws");
    const int bigFall = w.rules.findPropIndex("Cave_Breakdown_A");
    const int smallFall = w.rules.findPropIndex("Cave_Breakdown_B");
    const int rimstone = w.rules.findPropIndex("Cave_Rimstone");
    const std::vector<int> pebbles = kinds(w.rules.pebbleKinds_);
    const uint64_t patchSeed = splitMix64(w.in.seed_ ^ 0x5041544348ULL);
    const uint64_t pebbleSeed = splitMix64(w.in.seed_ ^ 0x50454242ULL);
    caveGenLineWalls(w, rng, kinds(w.rules.wallFaceKinds_), kinds(w.rules.wallFootKinds_));
    const int step = std::max(1, static_cast<int>(std::lround(w.rules.skinSpacingM_)));

    const auto natural = [&w](size_t i) {
        const CaveZone z = w.out.cellZone_[i];
        return w.out.terrain_[i] != CellTerrain::Rock &&
               (z == CaveZone::NaturalTunnel || z == CaveZone::Chamber || z == CaveZone::RiverCave || z == CaveZone::SeaCave);
    };
    for (int y = 1; y < height - 1; ++y) {
        for (int x = 1; x < width - 1; ++x) {
            const size_t i = caveGenIdx(x, y, width);
            if (!natural(i)) {
                continue;
            }
            const bool covered = w.out.roof_[i] == CellRoof::Thick;
            const bool dry = caveGenTerrainWalkable(w.out.terrain_[i]) && w.out.terrain_[i] != CellTerrain::ShallowWater;
            const float floorZ = w.out.groundHeight_[i];
            const float ceilZ = floorZ + w.rules.ceilingHeightM_;
            const float px = static_cast<float>(x) + 0.5f;
            const float py = static_cast<float>(y) + 0.5f;
            const float patch = caveGenValueNoise(patchSeed, px, py, 9.0f);
            if (x % step == 0 && y % step == 0) {
                if (covered && !ceilings.empty() && rng.unit() < w.rules.ceilingCoverage_) {
                    // The same sort of rock over a stretch of cave, another now and then.
                    const size_t main = std::min(ceilings.size() - 1, static_cast<size_t>(patch * static_cast<float>(ceilings.size())));
                    const int kind = rng.unit() < 0.7f ? ceilings[main] : ceilings[rng.below(static_cast<uint32_t>(ceilings.size()))];
                    const float deep = rng.range(0.8f, 1.2f);
                    caveGenTryAddPiece(w, kind, px + rng.range(-0.25f, 0.25f), py + rng.range(-0.25f, 0.25f),
                                       ceilZ - w.rules.ceilingDropM_ * deep, rng.range(0.0f, 359.0f), 0.0f, rng.range(0.92f, 1.12f),
                                       rng.range(0.92f, 1.12f), deep, 5, 190, 60, 128, true, false);
                }
                if (dry && !floors.empty() && rng.unit() < w.rules.floorCoverage_) {
                    const size_t pick = std::min(floors.size() - 1, static_cast<size_t>(patch * static_cast<float>(floors.size())));
                    caveGenTryAddPiece(w, floors[pick], px + rng.range(-0.3f, 0.3f), py + rng.range(-0.3f, 0.3f), floorZ - 0.015f,
                                       rng.range(0.0f, 359.0f), 0.0f, rng.range(0.9f, 1.15f), rng.range(0.9f, 1.15f), 1.0f, 15, 150, 80,
                                       128, true, false);
                }
            }
            // Loose stones: thick in some stretches of cave, almost none in others.
            if (dry && !pebbles.empty() && rng.unit() < w.rules.pebbleChance_ * 2.0f * caveGenValueNoise(pebbleSeed, px, py, 5.0f)) {
                caveGenTryAddPiece(w, pebbles[rng.below(static_cast<uint32_t>(pebbles.size()))], px + rng.range(-0.4f, 0.4f), py + rng.range(-0.4f, 0.4f),
                                   floorZ, rng.range(0.0f, 359.0f), 0.0f, rng.range(0.8f, 1.25f), rng.range(0.8f, 1.25f), rng.range(0.8f, 1.2f), 10,
                                   150, 80, 128, true, false);
            }
            if (covered && rng.unit() < w.rules.strawChance_) {
                const float size = rng.range(0.8f, 1.2f);
                caveGenTryAddPiece(w, straws, px, py, ceilZ - 0.18f - 0.47f * size, rng.range(0.0f, 359.0f), 0.0f, 1.0f, 1.0f, size, 0, 230,
                                   30, 134, true, false);
            }
            int dx = 0;
            int dy = 0;
            if (dry && w.corridorMask[i] == 0 && caveGenFindAdjacentRockDir(w.out, x, y, dx, dy) && rng.unit() < w.rules.breakdownChance_) {
                caveGenTryAddPiece(w, smallFall, px + static_cast<float>(dx) * 0.25f, py + static_cast<float>(dy) * 0.25f, floorZ - 0.02f,
                                   rng.range(0.0f, 359.0f), 0.0f, rng.range(0.8f, 1.15f), rng.range(0.8f, 1.15f), rng.range(0.8f, 1.2f), 25,
                                   130, 90, 128, true, false);
            }
        }
    }
    for (const CaveGenChamber& ch : w.chambers) {
        if (rng.unit() < w.rules.bigBreakdownChancePerChamber_) {
            for (int tries = 0; tries < 16; ++tries) {
                const float ang = rng.range(0.0f, kCaveGenTwoPi);
                const float rad = rng.range(0.45f, 0.95f) * ch.radius;
                const float px = ch.x + std::cos(ang) * rad;
                const float py = ch.y + std::sin(ang) * rad;
                const int gx = static_cast<int>(std::floor(px));
                const int gy = static_cast<int>(std::floor(py));
                if (!caveGenInBounds(gx, gy, width, height)) {
                    continue;
                }
                const size_t i = caveGenIdx(gx, gy, width);
                if (!natural(i) || w.corridorMask[i] != 0 || w.out.terrain_[i] != CellTerrain::RoughStone) {
                    continue;
                }
                if (caveGenTryAddPiece(w, bigFall, px, py, w.out.groundHeight_[i] - 0.05f, rng.range(0.0f, 359.0f), 0.0f, rng.range(0.85f, 1.1f),
                                       rng.range(0.85f, 1.1f), rng.range(0.85f, 1.15f), 30, 120, 90, 128)) {
                    break;
                }
            }
        }
        if (ch.hasPool && rng.unit() < w.rules.rimstoneChancePerPool_) {
            // Beside the pool on the dry side, its lowest step to the water.
            for (int tries = 0; tries < 12; ++tries) {
                const float ang = rng.range(0.0f, kCaveGenTwoPi);
                const float px = ch.x + std::cos(ang) * (w.rules.poolRadiusMaxM_ + 0.4f);
                const float py = ch.y + std::sin(ang) * (w.rules.poolRadiusMaxM_ + 0.4f);
                const int gx = static_cast<int>(std::floor(px));
                const int gy = static_cast<int>(std::floor(py));
                if (!caveGenInBounds(gx, gy, width, height)) {
                    continue;
                }
                const size_t i = caveGenIdx(gx, gy, width);
                if (!natural(i) || w.corridorMask[i] != 0 || w.out.terrain_[i] != CellTerrain::RoughStone) {
                    continue;
                }
                caveGenTryAddPiece(w, rimstone, px, py, w.out.groundHeight_[i] - 0.02f, caveGenDirToYawDeg(-std::cos(ang), -std::sin(ang)), 0.0f,
                                   rng.range(0.8f, 1.1f), rng.range(0.8f, 1.1f), rng.range(0.8f, 1.1f), 0, 255, 20, 134, true, false);
                break;
            }
        }
    }
}

void caveGenComputeSurfaces(CaveGenWork& w) {
    const int width = w.out.width_;
    const int height = w.out.height_;
    const float sharp = std::max(0.5f, w.rules.surfaceBlendSharpness_);

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const size_t i = caveGenIdx(x, y, width);
            const CaveZone z = w.out.cellZone_[i];
            if (z == CaveZone::None) {
                continue;
            }
            // Pick primary surface group by geology & feature zone
            CaveSurface surf = CaveSurface::WetLimestone;
            if (z == CaveZone::MineAdit || z == CaveZone::MineVentShaft) {
                surf = (w.corridorMask[i] != 0) ? CaveSurface::RustyRails : CaveSurface::MineTimber;
            } else if (z == CaveZone::MineCollapse || z == CaveZone::QuarryBench || z == CaveZone::QuarryRamp) {
                surf = CaveSurface::CaveRubble;
            } else if (z == CaveZone::RiverCave || z == CaveZone::SeaCave) {
                surf = (w.out.terrain_[i] == CellTerrain::Mud) ? CaveSurface::CaveMud : CaveSurface::CaveBasalt;
            } else if (z == CaveZone::Cenote) {
                surf = (w.out.terrain_[i] == CellTerrain::Mud) ? CaveSurface::CaveMud : CaveSurface::Flowstone;
            } else if (z == CaveZone::Chamber) {
                const float gNoise = caveGenFbm(w.in.seed_ ^ 0x6775616EULL, static_cast<float>(x), static_cast<float>(y), 9.0f);
                if (w.out.distFromEntrance_[i] >= w.rules.guanoMinEntranceDistM_ && gNoise > 0.62f) {
                    surf = CaveSurface::Guano;
                } else if (gNoise < 0.35f) {
                    surf = CaveSurface::Flowstone;
                } else {
                    surf = CaveSurface::CaveMud;
                }
            } else {
                const RockKind rk = (!w.in.rockKind_.empty()) ? w.in.rockKind_[i] : RockKind::Limestone;
                if (rk == RockKind::Slate || rk == RockKind::Granite) {
                    surf = CaveSurface::CaveBasalt;
                } else if (w.out.terrain_[i] == CellTerrain::Mud) {
                    surf = CaveSurface::CaveMud;
                } else {
                    surf = CaveSurface::WetLimestone;
                }
            }
            w.out.surfaceGroup_[i] = surf;

            // Compute smooth multi-variant weights so no single scan exceeds 25% of a large area
            const SurfaceGroupDef& grp = w.rules.surfaces_[static_cast<size_t>(surf)];
            const size_t count = std::min(grp.layers_.size(), CaveSurfaceBlend::kMaxVariants);
            CaveSurfaceBlend blend;
            blend.count_ = static_cast<uint8_t>(count);
            if (count > 0) {
                std::array<float, CaveSurfaceBlend::kMaxVariants> scores{};
                float maxScore = -1e9f;
                const float wetBias = (w.out.terrain_[i] == CellTerrain::ShallowWater || w.out.terrain_[i] == CellTerrain::Mud) ? 0.5f : -0.5f;
                const float depthBias = caveGenClamp(w.out.distFromEntrance_[i] / 25.0f, 0.0f, 1.0f) - 0.5f;

                for (size_t v = 0; v < count; ++v) {
                    const uint64_t vSeed = splitMix64(w.in.seed_ ^ (static_cast<uint64_t>(surf) << 16) ^ (static_cast<uint64_t>(v) * 0x9E3779B9ULL));
                    const float macro = caveGenValueNoise(vSeed, static_cast<float>(x), static_cast<float>(y), grp.patchSpanM_);
                    const float micro = caveGenValueNoise(splitMix64(vSeed ^ 0xA55AULL), static_cast<float>(x), static_cast<float>(y), grp.detailSpanM_);
                    const float phase = static_cast<float>(v) * (kCaveGenTwoPi / static_cast<float>(std::max<size_t>(1, count)));
                    // Zero-mean environmental modulation across variants so every scan shares the area evenly
                    const float envBias = std::cos(phase) * (wetBias * w.rules.surfaceWetWeight_) +
                                          std::sin(phase) * (depthBias * w.rules.surfaceDepthWeight_);
                    scores[v] = macro * 0.52f + micro * 0.48f + envBias;
                    if (scores[v] > maxScore) {
                        maxScore = scores[v];
                    }
                }
                float sumExp = 0.0f;
                std::array<float, CaveSurfaceBlend::kMaxVariants> exps{};
                for (size_t v = 0; v < count; ++v) {
                    exps[v] = std::exp((scores[v] - maxScore) * sharp);
                    sumExp += exps[v];
                }
                int sumU8 = 0;
                size_t bestV = 0;
                for (size_t v = 0; v < count; ++v) {
                    const int val = static_cast<int>(std::round(255.0f * exps[v] / std::max(1e-5f, sumExp)));
                    blend.weights_[v] = static_cast<uint8_t>(std::clamp(val, 0, 255));
                    sumU8 += blend.weights_[v];
                    if (blend.weights_[v] > blend.weights_[bestV]) {
                        bestV = v;
                    }
                }
                if (sumU8 != 255) {
                    const int adj = static_cast<int>(blend.weights_[bestV]) + (255 - sumU8);
                    blend.weights_[bestV] = static_cast<uint8_t>(std::clamp(adj, 0, 255));
                }
            }
            w.out.surfaceBlend_[i] = blend;
        }
    }
}

// ---------- Pass 6: Unreal Lighting, Fog Volumes & 32 m Chunks ----------
void caveGenBuildLightingAndFog(CaveGenWork& w) {
    const int width = w.out.width_;
    const int height = w.out.height_;
    const float falloff = std::max(1.0f, w.rules.entranceDarknessFalloffM_);

    // 1. Per-cell darkness (0 = daylight, 255 = pitch-black deep cave)
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const size_t i = caveGenIdx(x, y, width);
            if (w.out.roof_[i] != CellRoof::Thick || w.out.cellZone_[i] == CaveZone::None) {
                w.out.darkness_[i] = 0;
                continue;
            }
            float d = w.out.distFromEntrance_[i];
            for (const auto& sk : w.skylights) {
                const float sd = std::hypot(static_cast<float>(x) + 0.5f - sk.first,
                                            static_cast<float>(y) + 0.5f - sk.second);
                if (sd < d) {
                    d = sd;
                }
            }
            for (const auto& vs : w.ventShafts) {
                const float vd = std::hypot(static_cast<float>(x) + 0.5f - vs.first,
                                            static_cast<float>(y) + 0.5f - vs.second) * 1.4f;
                if (vd < d) {
                    d = vd;
                }
            }
            const float frac = caveGenClamp(d / falloff, 0.0f, 1.0f);
            w.out.darkness_[i] = static_cast<uint8_t>(std::round(frac * 255.0f));
        }
    }

    // 2. Point/spot light emitters from lit pieces
    for (const CavePiece& p : w.out.pieces_) {
        if (!p.emitsLight_) {
            continue;
        }
        const PropDef& def = w.rules.props_[p.kind_];
        CaveLight light;
        light.x_ = p.x_;
        light.y_ = p.y_;
        light.z_ = p.z_ + p.sz_ * 0.5f;
        if (def.group_ == "mine_lamp") {
            if (def.kind_ == "TorchLamp") {
                light.kind_ = CaveLightKind::Torch;
                light.radiusM_ = w.rules.torchRadiusM_;
                light.intensity_ = w.rules.torchIntensity_;
                light.color_ = w.rules.torchColor_;
                light.tempK_ = 2000;
            } else {
                light.kind_ = CaveLightKind::MineLamp;
                light.radiusM_ = w.rules.mineLampRadiusM_;
                light.intensity_ = w.rules.mineLampIntensity_;
                light.color_ = w.rules.mineLampColor_;
                light.tempK_ = w.rules.mineLampTempK_;
            }
            light.castsShadows_ = true;
            w.out.lights_.push_back(light);
        } else if (def.group_ == "hive_light") {
            light.kind_ = CaveLightKind::HiveGlow;
            light.radiusM_ = w.rules.hiveGlowRadiusM_;
            light.intensity_ = w.rules.hiveGlowIntensity_;
            light.color_ = w.rules.hiveGlowColor_;
            light.tempK_ = 5200;
            light.castsShadows_ = false;
            w.out.lights_.push_back(light);
        } else if (def.group_ == "crystal") {
            light.kind_ = CaveLightKind::CrystalGlint;
            light.radiusM_ = w.rules.crystalGlintRadiusM_;
            light.intensity_ = w.rules.crystalGlintIntensity_;
            light.color_ = w.rules.crystalGlintColor_;
            light.tempK_ = 7500;
            light.castsShadows_ = false;
            w.out.lights_.push_back(light);
        }
    }

    // 3. Skylight & mine ventilation shaft directional sun-shaft lights
    for (const auto& sk : w.skylights) {
        const int gx = static_cast<int>(std::floor(sk.first));
        const int gy = static_cast<int>(std::floor(sk.second));
        if (!caveGenInBounds(gx, gy, width, height)) continue;
        CaveLight shaft;
        shaft.kind_ = CaveLightKind::SkylightShaft;
        shaft.x_ = sk.first;
        shaft.y_ = sk.second;
        shaft.z_ = w.out.groundHeight_[caveGenIdx(gx, gy, width)] + w.rules.ceilingHeightM_;
        shaft.radiusM_ = w.rules.skylightRadiusM_;
        shaft.intensity_ = w.rules.skylightIntensity_;
        shaft.color_ = w.rules.skylightColor_;
        shaft.tempK_ = 6200;
        shaft.castsShadows_ = true;
        w.out.lights_.push_back(shaft);
    }
    for (const auto& vs : w.ventShafts) {
        const int gx = static_cast<int>(std::floor(vs.first));
        const int gy = static_cast<int>(std::floor(vs.second));
        if (!caveGenInBounds(gx, gy, width, height)) continue;
        CaveLight shaft;
        shaft.kind_ = CaveLightKind::SkylightShaft;
        shaft.x_ = vs.first;
        shaft.y_ = vs.second;
        shaft.z_ = w.out.groundHeight_[caveGenIdx(gx, gy, width)] + w.rules.ceilingHeightM_;
        shaft.radiusM_ = w.rules.skylightRadiusM_ * 0.75f;
        shaft.intensity_ = w.rules.skylightIntensity_ * 0.65f;
        shaft.color_ = w.rules.skylightColor_;
        shaft.tempK_ = 6500;
        shaft.castsShadows_ = true;
        w.out.lights_.push_back(shaft);
    }

    // 4. Fog volumes per feature
    for (const CaveFeatureSummary& feat : w.out.features_) {
        if (feat.kind_ == FeatureKind::Quarry || feat.kind_ == FeatureKind::Skylight) {
            continue;
        }
        const int gx = std::clamp(static_cast<int>(std::floor(feat.centerX_)), 0, width - 1);
        const int gy = std::clamp(static_cast<int>(std::floor(feat.centerY_)), 0, height - 1);
        const float z = w.out.groundHeight_[caveGenIdx(gx, gy, width)];
        CaveFogVolume fog;
        fog.cx_ = feat.centerX_;
        fog.cy_ = feat.centerY_;
        fog.cz_ = z + w.rules.ceilingHeightM_ * 0.5f;
        fog.hx_ = std::max(3.5f, feat.radiusM_);
        fog.hy_ = std::max(3.5f, feat.radiusM_);
        fog.hz_ = w.rules.ceilingHeightM_ * 0.55f;
        if (feat.kind_ == FeatureKind::Cenote) {
            fog.kind_ = CaveFogKind::CenoteMist;
            fog.density_ = w.rules.fogCenoteDensity_;
            fog.color_ = w.rules.fogCenoteColor_;
        } else if (feat.kind_ == FeatureKind::RiverCave || feat.kind_ == FeatureKind::SeaCave) {
            fog.kind_ = CaveFogKind::WetMist;
            fog.density_ = w.rules.fogWetDensity_;
            fog.color_ = w.rules.fogWetColor_;
        } else if (feat.kind_ == FeatureKind::MineWorking || feat.kind_ == FeatureKind::MineAbandoned) {
            fog.kind_ = CaveFogKind::MineDust;
            fog.density_ = w.rules.fogMineDensity_;
            fog.color_ = w.rules.fogMineColor_;
        } else {
            fog.kind_ = CaveFogKind::DeepCave;
            fog.density_ = w.rules.fogDeepDensity_;
            fog.color_ = w.rules.fogDeepColor_;
        }
        w.out.fogVolumes_.push_back(fog);
    }

    // 5. Partition pieces into 32 m chunks (matching TerrainDress)
    for (const CavePiece& p : w.out.pieces_) {
        const int cx = std::clamp(static_cast<int>(std::floor(p.x_)) / kCaveChunkM, 0, w.out.chunksX_ - 1);
        const int cy = std::clamp(static_cast<int>(std::floor(p.y_)) / kCaveChunkM, 0, w.out.chunksY_ - 1);
        CaveChunk& ch = w.out.chunks_[static_cast<size_t>(cy * w.out.chunksX_ + cx)];
        ch.pieces_.push_back(p);
        if (ch.version_ == 0) {
            ch.version_ = 1;
        }
    }
}

}  // namespace

int CaveRules::findPropIndex(const std::string& kind) const {
    for (size_t i = 0; i < props_.size(); ++i) {
        if (props_[i].kind_ == kind) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool loadCaveRules(const std::string& rulesPath, const std::string& propsPath,
                   CaveRules& outRules, std::string* outError) {
    std::string rulesText;
    std::string propsText;
    if (!procgen::readFile(rulesPath, rulesText) || !procgen::readFile(propsPath, propsText)) {
        if (outError != nullptr) {
            *outError = "Cannot open cave rules: " + rulesPath + " or " + propsPath;
        }
        return false;
    }
    return loadCaveRulesFromText(rulesText, propsText, outRules, outError);
}

bool loadCaveRulesFromText(const std::string& rulesText, const std::string& propsText,
                           CaveRules& outRules, std::string* outError) {
    auto fail = [&](const std::string& msg) {
        if (outError != nullptr) {
            *outError = msg;
        }
        return false;
    };

    const nlohmann::json doc = procgen::parseDef(rulesText, "CaveRules");
    if (doc.is_discarded() || !doc.is_object()) {
        return fail("Invalid CaveRules");
    }
    CaveRules r{};

    if (!doc.contains("rimworldBaseline") || !doc.contains("karst") || !doc.contains("mines") ||
        !doc.contains("dressing") || !doc.contains("lighting") || !doc.contains("surfaces")) {
        return fail("Missing required top-level section in CaveRules.json");
    }

    const auto& rw = doc["rimworldBaseline"];
    r.minRockClusterCells_ = caveGenJsonInt(rw, "minRockClusterCells", 300);
    r.tunnelsPerRockCells_ = caveGenJsonFloat(rw, "tunnelsPerRockCells", 3000.0f);
    r.maxTunnelsPerCluster_ = caveGenJsonInt(rw, "maxTunnelsPerCluster", 3);
    r.maxTotalTunnels_ = caveGenJsonInt(rw, "maxTotalTunnels", 6);
    r.maxBranchesPerTunnel_ = caveGenJsonInt(rw, "maxBranchesPerTunnel", 3);
    r.maxBranchDepth_ = caveGenJsonInt(rw, "maxBranchDepth", 3);
    r.branchChancePerStep_ = caveGenJsonFloat(rw, "branchChancePerStep", 0.10f);
    r.minDistBeforeBranchM_ = caveGenJsonFloat(rw, "minDistBeforeBranchM", 6.0f);
    r.initialWidthMinM_ = caveGenJsonFloat(rw, "initialWidthMinM", 2.6f);
    r.initialWidthMaxM_ = caveGenJsonFloat(rw, "initialWidthMaxM", 4.0f);
    r.branchWidthFactor_ = caveGenJsonFloat(rw, "branchWidthFactor", 0.78f);
    r.minTunnelWidthM_ = caveGenJsonFloat(rw, "minTunnelWidthM", 1.4f);
    r.maxTunnelWidthM_ = caveGenJsonFloat(rw, "maxTunnelWidthM", 4.0f);
    r.widthDecayPerStepM_ = caveGenJsonFloat(rw, "widthDecayPerStepM", 0.025f);
    r.widthNoiseAmpM_ = caveGenJsonFloat(rw, "widthNoiseAmpM", 0.45f);
    r.widthNoiseSpanM_ = caveGenJsonFloat(rw, "widthNoiseSpanM", 14.0f);
    r.directionChangeSpeedRad_ = caveGenJsonFloat(rw, "directionChangeSpeedRad", 0.08f);
    r.directionNoiseSpanM_ = caveGenJsonFloat(rw, "directionNoiseSpanM", 22.0f);
    r.stepLengthM_ = caveGenJsonFloat(rw, "stepLengthM", 1.0f);
    r.maxTunnelSteps_ = caveGenJsonInt(rw, "maxTunnelSteps", 75);
    r.minTunnelSeparationM_ = caveGenJsonFloat(rw, "minTunnelSeparationM", 6.0f);
    r.chamberChance_ = caveGenJsonFloat(rw, "chamberChance", 0.22f);
    r.chamberRadiusMinM_ = caveGenJsonFloat(rw, "chamberRadiusMinM", 3.0f);
    r.chamberRadiusMaxM_ = caveGenJsonFloat(rw, "chamberRadiusMaxM", 4.8f);
    r.chamberMinDistFromEntranceM_ = caveGenJsonFloat(rw, "chamberMinDistFromEntranceM", 10.0f);
    r.roofSupportRadiusM_ = caveGenJsonFloat(rw, "roofSupportRadiusM", 6.9f);
    r.safeSpanMaxRadiusM_ = caveGenJsonFloat(rw, "safeSpanMaxRadiusM", 5.2f);
    r.ceilingHeightM_ = caveGenJsonFloat(rw, "ceilingHeightM", 4.0f);
    r.riverBufferM_ = caveGenJsonFloat(rw, "riverBufferM", 4.0f);
    r.waterfallBufferM_ = caveGenJsonFloat(rw, "waterfallBufferM", 10.0f);
    r.mapEdgeMarginM_ = caveGenJsonInt(rw, "mapEdgeMarginM", 4);
    r.naturalMinCliffHeightM_ = caveGenJsonFloat(rw, "naturalMinCliffHeightM", 5.5f);
    r.entranceMaxGroundStepM_ = caveGenJsonFloat(rw, "entranceMaxGroundStepM", 2.2f);

    if (doc.contains("wallDressing") && doc["wallDressing"].is_object()) {
        const auto& wd = doc["wallDressing"];
        r.wallYawJitterDeg_ = caveGenJsonFloat(wd, "wallYawJitterDeg", 11.0f);
        r.wallLeanMaxDeg_ = caveGenJsonFloat(wd, "wallLeanMaxDeg", 5.0f);
        r.wallScaleMin_ = caveGenJsonFloat(wd, "wallScaleMin", 0.88f);
        r.wallScaleMax_ = caveGenJsonFloat(wd, "wallScaleMax", 1.18f);
        r.naturalWallCoverage_ = caveGenJsonFloat(wd, "naturalWallCoverage", 0.94f);
        r.mineWallCoverage_ = caveGenJsonFloat(wd, "mineWallCoverage", 0.60f);
        r.footChance_ = caveGenJsonFloat(wd, "footChance", 0.58f);
        r.lipChance_ = caveGenJsonFloat(wd, "lipChance", 0.78f);
        auto readStrVec = [&](const char* key, std::vector<std::string>& outVec) {
            if (wd.contains(key) && wd[key].is_array()) {
                for (const auto& s : wd[key]) {
                    if (s.is_string()) outVec.push_back(s.get<std::string>());
                }
            }
        };
        readStrVec("wallFaces", r.wallFaceKinds_);
        readStrVec("footPieces", r.footPieceKinds_);
        r.wallCornerKind_ = wd.value("wallCorner", std::string());
        readStrVec("lipPieces", r.lipPieceKinds_);
    }

    const auto& k = doc["karst"];
    if (k.contains("cenote")) {
        const auto& c = k["cenote"];
        r.cenoteMaxCount_ = caveGenJsonInt(c, "maxCount", 2);
        r.cenoteMinRockMarginM_ = caveGenJsonFloat(c, "minRockMarginM", 4.0f);
        r.cenoteRadiusMinM_ = caveGenJsonFloat(c, "radiusMinM", 4.5f);
        r.cenoteRadiusMaxM_ = caveGenJsonFloat(c, "radiusMaxM", 7.5f);
        r.cenoteShallowRimWidthM_ = caveGenJsonFloat(c, "shallowRimWidthM", 1.6f);
        r.cenoteWalkRimWidthM_ = caveGenJsonFloat(c, "walkRimWidthM", 1.8f);
        r.cenotePoolDepthBelowTableM_ = caveGenJsonFloat(c, "poolDepthBelowTableM", 2.2f);
        r.cenoteConnectTunnelChance_ = caveGenJsonFloat(c, "connectTunnelChance", 0.85f);
        r.cenoteFloraDensity_ = caveGenJsonFloat(c, "floraDensity", 0.55f);
    }
    if (k.contains("riverCave")) {
        const auto& rc = k["riverCave"];
        r.riverCaveMaxCount_ = caveGenJsonInt(rc, "maxCount", 2);
        r.riverCaveMinRockDepthM_ = caveGenJsonFloat(rc, "minRockDepthM", 10.0f);
        r.riverCaveWidthMinM_ = caveGenJsonFloat(rc, "widthMinM", 2.4f);
        r.riverCaveWidthMaxM_ = caveGenJsonFloat(rc, "widthMaxM", 3.6f);
        r.riverCaveLengthMinM_ = caveGenJsonFloat(rc, "lengthMinM", 16.0f);
        r.riverCaveLengthMaxM_ = caveGenJsonFloat(rc, "lengthMaxM", 34.0f);
        r.riverCaveWaterDepthM_ = caveGenJsonFloat(rc, "waterDepthM", 0.45f);
        r.riverCaveBankWidthM_ = caveGenJsonFloat(rc, "bankWidthM", 1.0f);
        r.riverCaveWaterfallExclusionM_ = caveGenJsonFloat(rc, "waterfallExclusionM", 14.0f);
    }
    if (k.contains("seaCave")) {
        const auto& sc = k["seaCave"];
        r.seaCaveMaxCount_ = caveGenJsonInt(sc, "maxCount", 2);
        r.seaCaveMinCliffHeightM_ = caveGenJsonFloat(sc, "minCliffHeightM", 8.0f);
        r.seaCaveWidthMinM_ = caveGenJsonFloat(sc, "widthMinM", 3.0f);
        r.seaCaveWidthMaxM_ = caveGenJsonFloat(sc, "widthMaxM", 5.2f);
        r.seaCaveDepthMinM_ = caveGenJsonFloat(sc, "depthMinM", 9.0f);
        r.seaCaveDepthMaxM_ = caveGenJsonFloat(sc, "depthMaxM", 18.0f);
        r.seaCaveTidalWaterShare_ = caveGenJsonFloat(sc, "tidalWaterShare", 0.65f);
    }
    if (k.contains("collapsedEntrance")) {
        const auto& ce = k["collapsedEntrance"];
        r.collapsedEntranceChance_ = caveGenJsonFloat(ce, "chance", 0.30f);
        r.collapsedRubbleMin_ = caveGenJsonInt(ce, "rubbleCountMin", 3);
        r.collapsedRubbleMax_ = caveGenJsonInt(ce, "rubbleCountMax", 6);
        r.collapsedPassableGapM_ = caveGenJsonFloat(ce, "keepPassableGapM", 1.5f);
    }
    if (k.contains("skylight")) {
        const auto& sk = k["skylight"];
        r.skylightMaxCount_ = caveGenJsonInt(sk, "maxCount", 4);
        r.skylightMaxRockHeightM_ = caveGenJsonFloat(sk, "maxRockHeightM", 14.0f);
        r.skylightMinDistFromEntranceM_ = caveGenJsonFloat(sk, "minDistFromEntranceM", 7.0f);
        r.skylightMinSeparationM_ = caveGenJsonFloat(sk, "minSeparationM", 12.0f);
        r.skylightRadiusMinM_ = caveGenJsonFloat(sk, "radiusMinM", 1.4f);
        r.skylightRadiusMaxM_ = caveGenJsonFloat(sk, "radiusMaxM", 2.4f);
        r.skylightFloraMin_ = caveGenJsonInt(sk, "floraCountMin", 4);
        r.skylightFloraMax_ = caveGenJsonInt(sk, "floraCountMax", 9);
        r.skylightSunShaftRadiusM_ = caveGenJsonFloat(sk, "sunShaftRadiusM", 2.8f);
        r.skylightSunShaftIntensity_ = caveGenJsonFloat(sk, "sunShaftIntensity", 3.4f);
    }

    const auto& m = doc["mines"];
    if (m.contains("adit")) {
        const auto& a = m["adit"];
        r.aditMaxCount_ = caveGenJsonInt(a, "maxCount", 2);
        r.aditWorkingChance_ = caveGenJsonFloat(a, "workingChance", 0.35f);
        r.aditDriftWidthM_ = caveGenJsonFloat(a, "driftWidthM", 3.0f);
        r.aditDriftHeightM_ = caveGenJsonFloat(a, "driftHeightM", 4.0f);
        r.aditLengthMinM_ = caveGenJsonFloat(a, "lengthMinM", 18.0f);
        r.aditLengthMaxM_ = caveGenJsonFloat(a, "lengthMaxM", 42.0f);
        r.aditCrossCutChance_ = caveGenJsonFloat(a, "crossCutChance", 0.65f);
        r.aditCrossCutLengthMinM_ = caveGenJsonFloat(a, "crossCutLengthMinM", 8.0f);
        r.aditCrossCutLengthMaxM_ = caveGenJsonFloat(a, "crossCutLengthMaxM", 16.0f);
        r.aditTimberSpacingM_ = caveGenJsonFloat(a, "timberSpacingM", 1.5f);
        r.aditRailSpacingM_ = caveGenJsonFloat(a, "railSpacingM", 1.5f);
        r.aditLampSpacingWorkingM_ = caveGenJsonFloat(a, "lampSpacingWorkingM", 6.0f);
        r.aditLampSpacingAbandonedM_ = caveGenJsonFloat(a, "lampSpacingAbandonedM", 13.5f);
        r.aditLampLitChanceWorking_ = caveGenJsonFloat(a, "lampLitChanceWorking", 0.90f);
        r.aditLampLitChanceAbandoned_ = caveGenJsonFloat(a, "lampLitChanceAbandoned", 0.20f);
        r.aditDamagedTimberWorking_ = caveGenJsonFloat(a, "damagedTimberChanceWorking", 0.08f);
        r.aditDamagedTimberAbandoned_ = caveGenJsonFloat(a, "damagedTimberChanceAbandoned", 0.48f);
        r.aditCollapseChanceAbandoned_ = caveGenJsonFloat(a, "collapseChanceAbandoned", 0.70f);
        r.aditCollapseDistFromEndM_ = caveGenJsonFloat(a, "collapseDistanceFromEndM", 5.0f);
        r.aditCartChance_ = caveGenJsonFloat(a, "cartChance", 0.85f);
        r.aditDerailedChanceAbandoned_ = caveGenJsonFloat(a, "derailedChanceAbandoned", 0.55f);
        r.aditExteriorRailRunM_ = caveGenJsonFloat(a, "exteriorRailRunM", 7.5f);
        r.aditSpoilHeapOffsetM_ = caveGenJsonFloat(a, "spoilHeapOffsetM", 5.0f);
        r.aditSpoilChunkMin_ = caveGenJsonInt(a, "spoilChunkCountMin", 6);
        r.aditSpoilChunkMax_ = caveGenJsonInt(a, "spoilChunkCountMax", 22);
        r.aditSpoilSwellFactor_ = caveGenJsonFloat(a, "spoilSwellFactor", 1.35f);
        r.aditSpoilRetainedShare_ = caveGenJsonFloat(a, "spoilRetainedShare", 0.30f);
        r.aditSpoilSlopeAngleDeg_ = caveGenJsonFloat(a, "spoilSlopeAngleDeg", 32.0f);
        r.aditSpoilRadiusMinM_ = caveGenJsonFloat(a, "spoilRadiusMinM", 2.2f);
        r.aditSpoilRadiusMaxM_ = caveGenJsonFloat(a, "spoilRadiusMaxM", 6.2f);
        r.aditSpoilChunksPer100M3_ = caveGenJsonFloat(a, "spoilChunksPer100M3", 5.0f);
        r.aditCollapseConeHeightMinM_ = caveGenJsonFloat(a, "collapseConeHeightMinM", 2.4f);
        r.aditCollapseConeHeightMaxM_ = caveGenJsonFloat(a, "collapseConeHeightMaxM", 3.3f);
        r.aditExteriorSpurChance_ = caveGenJsonFloat(a, "exteriorSpurChance", 0.85f);
        r.aditExteriorSpurLengthMinM_ = caveGenJsonFloat(a, "exteriorSpurLengthMinM", 4.5f);
        r.aditExteriorSpurLengthMaxM_ = caveGenJsonFloat(a, "exteriorSpurLengthMaxM", 8.5f);
        r.aditVentShaftChance_ = caveGenJsonFloat(a, "ventShaftChance", 0.85f);
        r.aditVentShaftMinDriftLenM_ = caveGenJsonFloat(a, "ventShaftMinDriftLenM", 16.0f);
        r.aditVentShaftRadiusM_ = caveGenJsonFloat(a, "ventShaftRadiusM", 1.15f);
        r.aditHeadframeChance_ = caveGenJsonFloat(a, "headframeChance", 0.55f);
        r.aditHeadframeOffsetM_ = caveGenJsonFloat(a, "headframeOffsetM", 6.5f);
        r.aditMinCliffHeightM_ = caveGenJsonFloat(a, "minCliffHeightM", 6.0f);
    }
    if (m.contains("quarry")) {
        const auto& q = m["quarry"];
        r.quarryMaxCount_ = caveGenJsonInt(q, "maxCount", 1);
        r.quarryRadiusMinM_ = caveGenJsonFloat(q, "radiusMinM", 10.0f);
        r.quarryRadiusMaxM_ = caveGenJsonFloat(q, "radiusMaxM", 15.0f);
        r.quarryBenchMin_ = caveGenJsonInt(q, "benchCountMin", 2);
        r.quarryBenchMax_ = caveGenJsonInt(q, "benchCountMax", 3);
        r.quarryBenchStepHeightM_ = caveGenJsonFloat(q, "benchStepHeightM", 3.0f);
        r.quarryBenchWidthM_ = caveGenJsonFloat(q, "benchWidthM", 3.5f);
        r.quarryRampWidthM_ = caveGenJsonFloat(q, "rampWidthM", 3.0f);
        r.quarryCliffPropSpacingM_ = caveGenJsonFloat(q, "cliffPropSpacingM", 3.2f);
        r.quarryChunkMin_ = caveGenJsonInt(q, "chunkCountMin", 8);
        r.quarryChunkMax_ = caveGenJsonInt(q, "chunkCountMax", 16);
    }

    const auto& dr = doc["dressing"];
    r.stalactiteDensity_ = caveGenJsonFloat(dr, "stalactiteDensity", 0.24f);
    r.stalactiteWallBias_ = caveGenJsonFloat(dr, "stalactiteWallBias", 0.55f);
    r.stalactiteClearanceFloorM_ = caveGenJsonFloat(dr, "stalactiteClearanceFloorM", 1.85f);
    r.stalagmiteDensity_ = caveGenJsonFloat(dr, "stalagmiteDensity", 0.16f);
    r.stalagmiteMinCorridorClearanceM_ = caveGenJsonFloat(dr, "stalagmiteMinCorridorClearanceM", 1.4f);
    r.flowstoneWallChance_ = caveGenJsonFloat(dr, "flowstoneWallChance", 0.14f);
    r.flowstoneColumnSpanThresholdM_ = caveGenJsonFloat(dr, "flowstoneColumnSpanThresholdM", 4.4f);
    r.wetWallChance_ = caveGenJsonFloat(dr, "wetWallChance", 0.22f);
    r.wetDecalChance_ = caveGenJsonFloat(dr, "wetDecalChance", 0.18f);
    r.poolChancePerChamber_ = caveGenJsonFloat(dr, "poolChancePerChamber", 0.55f);
    r.poolRadiusMinM_ = caveGenJsonFloat(dr, "poolRadiusMinM", 1.2f);
    r.poolRadiusMaxM_ = caveGenJsonFloat(dr, "poolRadiusMaxM", 2.4f);
    r.guanoChancePerDarkChamber_ = caveGenJsonFloat(dr, "guanoChancePerDarkChamber", 0.60f);
    r.guanoMinEntranceDistM_ = caveGenJsonFloat(dr, "guanoMinEntranceDistM", 10.0f);
    r.rubbleToeChance_ = caveGenJsonFloat(dr, "rubbleToeChance", 0.18f);
    r.oreGlintChance_ = caveGenJsonFloat(dr, "oreGlintChance", 0.55f);
    r.crystalClusterChance_ = caveGenJsonFloat(dr, "crystalClusterChance", 0.06f);
    if (doc.contains("roughing") && doc["roughing"].is_object()) {
        const auto& ro = doc["roughing"];
        const auto names = [&ro](const char* key, std::vector<std::string>& to) {
            if (ro.contains(key) && ro[key].is_array()) {
                for (const auto& name : ro[key]) {
                    if (name.is_string()) {
                        to.push_back(name.get<std::string>());
                    }
                }
            }
        };
        names("ceilings", r.ceilingKinds_);
        names("floors", r.floorKinds_);
        names("pebbles", r.pebbleKinds_);
        names("feet", r.wallFootKinds_);
        r.pebbleChance_ = caveGenJsonFloat(ro, "pebbleChance", 0.0f);
        r.wallFootChance_ = caveGenJsonFloat(ro, "footChance", 0.0f);
        r.skinSpacingM_ = caveGenJsonFloat(ro, "spacingM", 2.0f);
        r.ceilingCoverage_ = caveGenJsonFloat(ro, "ceilingCoverage", 0.0f);
        r.ceilingDropM_ = caveGenJsonFloat(ro, "ceilingDropM", 0.0f);
        r.floorCoverage_ = caveGenJsonFloat(ro, "floorCoverage", 0.0f);
        r.strawChance_ = caveGenJsonFloat(ro, "strawChance", 0.0f);
        r.breakdownChance_ = caveGenJsonFloat(ro, "breakdownChance", 0.0f);
        r.bigBreakdownChancePerChamber_ = caveGenJsonFloat(ro, "bigBreakdownChancePerChamber", 0.0f);
        r.rimstoneChancePerPool_ = caveGenJsonFloat(ro, "rimstoneChancePerPool", 0.0f);
    }
    r.hiveSpotChancePerDeepChamber_ = caveGenJsonFloat(dr, "hiveSpotChancePerDeepChamber", 0.50f);
    r.hiveMinEntranceDistM_ = caveGenJsonFloat(dr, "hiveMinEntranceDistM", 12.0f);
    r.hivePropsPerSpot_ = caveGenJsonInt(dr, "hivePropsPerSpot", 4);
    r.hivePropRadiusM_ = caveGenJsonFloat(dr, "hivePropRadiusM", 4.5f);
    r.hiveMaxSpotsPerMap_ = caveGenJsonInt(dr, "hiveMaxSpotsPerMap", 3);
    if (dr.contains("hivePropKinds") && dr["hivePropKinds"].is_array()) {
        for (const auto& item : dr["hivePropKinds"]) {
            if (item.is_string()) {
                r.hivePropKinds_.push_back(item.get<std::string>());
            }
        }
    }
    if (dr.contains("playerMining")) {
        const auto& pm = dr["playerMining"];
        r.playerMineOreGlintChance_ = caveGenJsonFloat(pm, "oreGlintChance", 0.65f);
        r.playerMineRubbleToeChance_ = caveGenJsonFloat(pm, "rubbleToeChance", 0.25f);
        r.playerMineWetDecalChance_ = caveGenJsonFloat(pm, "wetDecalChance", 0.15f);
        r.playerMineTimberHintSpacingM_ = caveGenJsonFloat(pm, "timberHintSpacingM", 1.5f);
    }

    const auto& lt = doc["lighting"];
    r.entranceDarknessFalloffM_ = caveGenJsonFloat(lt, "entranceDarknessFalloffM", 8.0f);
    r.deepAmbientIntensity_ = caveGenJsonFloat(lt, "deepAmbientIntensity", 0.0f);
    r.mineLampRadiusM_ = caveGenJsonFloat(lt, "mineLampRadiusM", 8.5f);
    r.mineLampIntensity_ = caveGenJsonFloat(lt, "mineLampIntensity", 2.6f);
    r.mineLampColor_ = caveGenJsonRgb(lt, "mineLampColorRgb", r.mineLampColor_);
    r.mineLampTempK_ = caveGenJsonInt(lt, "mineLampTempK", 2400);
    r.torchRadiusM_ = caveGenJsonFloat(lt, "torchRadiusM", 7.0f);
    r.torchIntensity_ = caveGenJsonFloat(lt, "torchIntensity", 2.2f);
    r.torchColor_ = caveGenJsonRgb(lt, "torchColorRgb", r.torchColor_);
    r.hiveGlowRadiusM_ = caveGenJsonFloat(lt, "hiveGlowRadiusM", 5.5f);
    r.hiveGlowIntensity_ = caveGenJsonFloat(lt, "hiveGlowIntensity", 1.35f);
    r.hiveGlowColor_ = caveGenJsonRgb(lt, "hiveGlowColorRgb", r.hiveGlowColor_);
    r.crystalGlintRadiusM_ = caveGenJsonFloat(lt, "crystalGlintRadiusM", 2.2f);
    r.crystalGlintIntensity_ = caveGenJsonFloat(lt, "crystalGlintIntensity", 0.35f);
    r.crystalGlintColor_ = caveGenJsonRgb(lt, "crystalGlintColorRgb", r.crystalGlintColor_);
    r.skylightRadiusM_ = caveGenJsonFloat(lt, "skylightRadiusM", 5.5f);
    r.skylightIntensity_ = caveGenJsonFloat(lt, "skylightIntensity", 3.4f);
    r.skylightColor_ = caveGenJsonRgb(lt, "skylightColorRgb", r.skylightColor_);
    if (lt.contains("fog")) {
        const auto& fg = lt["fog"];
        r.fogDeepDensity_ = caveGenJsonFloat(fg, "deepCaveDensity", 0.032f);
        r.fogDeepColor_ = caveGenJsonRgb(fg, "deepCaveColorRgb", r.fogDeepColor_);
        r.fogWetDensity_ = caveGenJsonFloat(fg, "wetMistDensity", 0.048f);
        r.fogWetColor_ = caveGenJsonRgb(fg, "wetMistColorRgb", r.fogWetColor_);
        r.fogMineDensity_ = caveGenJsonFloat(fg, "mineDustDensity", 0.026f);
        r.fogMineColor_ = caveGenJsonRgb(fg, "mineDustColorRgb", r.fogMineColor_);
        r.fogCenoteDensity_ = caveGenJsonFloat(fg, "cenoteMistDensity", 0.038f);
        r.fogCenoteColor_ = caveGenJsonRgb(fg, "cenoteMistColorRgb", r.fogCenoteColor_);
    }

    const auto& sf = doc["surfaces"];
    r.surfaceBlendSharpness_ = caveGenJsonFloat(sf, "blendSharpness", 4.2f);
    r.surfaceWetWeight_ = caveGenJsonFloat(sf, "wetWeight", 0.12f);
    r.surfaceDepthWeight_ = caveGenJsonFloat(sf, "depthWeight", 0.10f);
    if (sf.contains("groups") && sf["groups"].is_object()) {
        const auto& grps = sf["groups"];
        for (size_t si = 0; si < kCaveSurfaceCount; ++si) {
            const char* name = caveSurfaceName(static_cast<CaveSurface>(si));
            if (grps.contains(name) && grps[name].is_object()) {
                const auto& g = grps[name];
                r.surfaces_[si].patchSpanM_ = caveGenJsonFloat(g, "patchSpanM", 16.0f);
                r.surfaces_[si].detailSpanM_ = caveGenJsonFloat(g, "detailSpanM", 6.0f);
                if (g.contains("layers") && g["layers"].is_array()) {
                    for (const auto& lyr : g["layers"]) {
                        if (lyr.is_string()) {
                            r.surfaces_[si].layers_.push_back(lyr.get<std::string>());
                        }
                    }
                }
            }
        }
    }

    // Load props registry
    const nlohmann::json pRoot = procgen::parseDef(propsText, "CaveProps");
    if (pRoot.is_discarded() || !pRoot.is_object() || !pRoot.contains("props") || !pRoot["props"].is_array()) {
        return fail("Invalid cave_props.json format");
    }
    for (const auto& item : pRoot["props"]) {
        if (!item.is_object() || !item.contains("kind")) {
            continue;
        }
        PropDef pd;
        pd.kind_ = item["kind"].get<std::string>();
        pd.group_ = item.value("group", "");
        pd.source_ = item.value("source", "");
        pd.meshPath_ = item.value("meshPath", "");
        pd.shape_ = item.value("shape", "box");
        pd.anchor_ = caveGenParseAnchor(item.value("anchor", "floor"));
        pd.blocksWalk_ = item.value("blocksWalk", false);
        pd.emitsLight_ = item.value("emitsLight", false);
        pd.reused_ = item.value("reused", false);
        if (item.contains("sizeM") && item["sizeM"].is_array() && item["sizeM"].size() == 3) {
            pd.sizeX_ = item["sizeM"][0].get<float>();
            pd.sizeY_ = item["sizeM"][1].get<float>();
            pd.sizeZ_ = item["sizeM"][2].get<float>();
        }
        pd.color_ = caveGenJsonRgb(item, "color", pd.color_);
        r.props_.push_back(pd);
    }
    if (r.props_.empty()) {
        return fail("No props loaded");
    }

    outRules = std::move(r);
    return true;
}

bool loadDressJson(const std::string& dressJsonPath, uint64_t seed,
                   CaveMapInput& outInput, std::string* outError) {
    auto fail = [&](const std::string& msg) {
        if (outError != nullptr) {
            *outError = msg;
        }
        return false;
    };

    std::ifstream df(dressJsonPath);
    if (!df.is_open()) {
        return fail("Cannot open simrun --dress-json file: " + dressJsonPath);
    }
    const nlohmann::json root = nlohmann::json::parse(df, nullptr, false);
    if (root.is_discarded() || !root.is_object() || !root.contains("w") || !root.contains("h") || !root.contains("cells")) {
        return fail("Invalid simrun --dress-json format in: " + dressJsonPath);
    }

    const int w = root["w"].get<int>();
    const int h = root["h"].get<int>();
    if (w <= 0 || h <= 0 || !root["cells"].is_array() ||
        root["cells"].size() != static_cast<size_t>(w) * static_cast<size_t>(h)) {
        return fail("Mismatched cell count in simrun --dress-json: " + dressJsonPath);
    }

    const int ox = root.value("x", 0);
    const int oy = root.value("y", 0);
    CaveMapInput in;
    in.width_ = w;
    in.height_ = h;
    in.seed_ = seed;
    in.waterTable_ = root.value("table", 13.2f);
    const size_t n = static_cast<size_t>(w) * static_cast<size_t>(h);
    in.terrain_.assign(n, CellTerrain::Soil);
    in.roof_.assign(n, CellRoof::None);
    in.groundHeight_.assign(n, 15.0f);
    in.rockHeight_.assign(n, 4.0f);
    in.riverMask_.assign(n, 0);
    in.coastalMask_.assign(n, 0);
    in.oreKind_.assign(n, OreKind::None);
    in.rockKind_.assign(n, RockKind::Limestone);

    const auto& cells = root["cells"];
    for (size_t i = 0; i < n; ++i) {
        const auto& c = cells[i];
        if (!c.is_array() || c.size() < 3) continue;
        const float gz = c[0].get<float>();
        const float rockTop = c[1].get<float>();
        const int tInt = std::clamp(c[2].get<int>(), 0, 9);
        const CellTerrain t = static_cast<CellTerrain>(tInt);
        in.groundHeight_[i] = gz;
        in.terrain_[i] = t;
        if (t == CellTerrain::Rock) {
            in.roof_[i] = CellRoof::Thick;
            in.rockHeight_[i] = std::max(4.0f, rockTop - gz);
        }
        const int x = static_cast<int>(i % static_cast<size_t>(w));
        const int y = static_cast<int>(i / static_cast<size_t>(w));
        const float rkN = caveGenValueNoise(splitMix64(seed ^ 0x6B696E64ULL), static_cast<float>(x), static_cast<float>(y), 38.0f);
        if (rkN < 0.48f) in.rockKind_[i] = RockKind::Limestone;
        else if (rkN < 0.78f) in.rockKind_[i] = RockKind::Granite;
        else in.rockKind_[i] = RockKind::Slate;
    }

    // Mark water cells as protected river or coastal water (coastal if touching an outer map border)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = caveGenIdx(x, y, w);
            if (in.terrain_[i] == CellTerrain::Water || in.terrain_[i] == CellTerrain::ShallowWater) {
                if (x < 6 || y < 6 || x >= w - 6 || y >= h - 6) {
                    in.coastalMask_[i] = 1;
                } else {
                    in.riverMask_[i] = 1;
                }
            }
        }
    }

    // Import waterfalls if present: [x, y, nx, ny, topM, bottomM, widthM]
    if (root.contains("falls") && root["falls"].is_array()) {
        for (const auto& f : root["falls"]) {
            if (!f.is_array() || f.size() < 7) continue;
            WaterfallZone wf;
            wf.lipX_ = f[0].get<float>() - static_cast<float>(ox);
            wf.lipY_ = f[1].get<float>() - static_cast<float>(oy);
            const float nx = f[2].get<float>();
            const float ny = f[3].get<float>();
            wf.poolX_ = wf.lipX_ + nx * 4.5f;
            wf.poolY_ = wf.lipY_ + ny * 4.5f;
            wf.poolRadiusM_ = std::max(4.0f, f[6].get<float>() * 1.4f);
            in.waterfalls_.push_back(wf);
        }
    }

    // Seed deterministic ore pockets inside solid rock so dress-json ranges have realistic mineable veins
    Rng oreRng(splitMix64(seed ^ 0x4F524553ULL), 23);
    const OreKind ores[5] = {OreKind::Steel, OreKind::Copper, OreKind::Silver, OreKind::Gold, OreKind::Jade};
    for (int lump = 0; lump < 24; ++lump) {
        const int sx = std::clamp(6 + static_cast<int>(oreRng.below(static_cast<uint32_t>(std::max(1, w - 12)))), 0, w - 1);
        const int sy = std::clamp(6 + static_cast<int>(oreRng.below(static_cast<uint32_t>(std::max(1, h - 12)))), 0, h - 1);
        const int rad = 2 + static_cast<int>(oreRng.below(3));
        for (int dy = -rad; dy <= rad; ++dy) {
            for (int dx = -rad; dx <= rad; ++dx) {
                if (dx * dx + dy * dy <= rad * rad && caveGenInBounds(sx + dx, sy + dy, w, h)) {
                    const size_t ti = caveGenIdx(sx + dx, sy + dy, w);
                    if (in.terrain_[ti] == CellTerrain::Rock) {
                        in.oreKind_[ti] = ores[lump % 5];
                    }
                }
            }
        }
    }

    outInput = std::move(in);
    return true;
}

CaveOutput generate(const CaveMapInput& input, const CaveRules& rules) {
    CaveGenWork work(input, rules);
    if (input.width_ <= 0 || input.height_ <= 0) {
        return work.out;
    }
    const size_t n = static_cast<size_t>(input.width_) * static_cast<size_t>(input.height_);
    if (input.terrain_.size() != n || input.roof_.size() != n ||
        input.groundHeight_.size() != n || input.rockHeight_.size() != n) {
        return work.out;
    }

    // Pass 1: Site & geology analysis
    caveGenAnalyzeSite(work);

    // Pass 2: Natural caves (RimWorld GenStep_Caves)
    caveGenCarveNaturalTunnels(work);

    // Pass 3: Tropical karst (cenotes, river caves, sea caves, skylights, collapsed entrances)
    Rng karstRng(splitMix64(input.seed_ ^ 0x4B415253ULL), kCaveGenStreamKarst);
    caveGenCarveCenotes(work, karstRng);
    caveGenCarveRiverCaves(work, karstRng);
    caveGenCarveSeaCaves(work, karstRng);
    caveGenCarveSkylightsAndCollapsedEntrances(work, karstRng);

    // Pass 4: Abandoned/working mines & quarry pits
    Rng mineRng(splitMix64(input.seed_ ^ 0x4D494E45ULL), kCaveGenStreamMines);
    caveGenCarveMines(work, mineRng);
    caveGenCarveQuarries(work, mineRng);

    // Guarantee roof support after all carving (every Thick roof cell within 6.9 m of rock or support column)
    caveGenEnforceRoofSupport(work);

    // Pass 5: Entrance distances, interior dressing, Chitinid hive spots & surface blends
    caveGenComputeEntranceDistances(work);
    caveGenDressInterior(work);
    caveGenRoughen(work);
    caveGenComputeSurfaces(work);

    // Pass 6: Unreal lighting, fog volumes & 32 m chunks
    caveGenBuildLightingAndFog(work);

    return std::move(work.out);
}

std::vector<CavePiece> dressMinedCell(const CaveMapInput& originalInput,
                                      CaveOutput& liveOutput,
                                      const CaveRules& rules,
                                      int x, int y, uint64_t seed) {
    std::vector<CavePiece> added;
    if (!caveGenInBounds(x, y, liveOutput.width_, liveOutput.height_)) {
        return added;
    }
    const size_t i = caveGenIdx(x, y, liveOutput.width_);
    if (liveOutput.terrain_[i] == CellTerrain::Rock) {
        liveOutput.terrain_[i] = CellTerrain::RoughStone;
        liveOutput.cellZone_[i] = CaveZone::MineAdit;
    }
    const float floorZ = liveOutput.groundHeight_[i];
    Rng rng(splitMix64(seed ^ static_cast<uint64_t>(x * 73856093) ^ static_cast<uint64_t>(y * 19349663)),
            kCaveGenStreamPlayerMine);

    const int oreGlint = rules.findPropIndex("Cave_Ore_Glint");
    const int screeA = rules.findPropIndex("Scree_Stone_A");
    const int leakDecal = rules.findPropIndex("MS_Leakage_Decal_A");

    auto pushPiece = [&](int kindIdx, float px, float py, float pz, float yaw, uint8_t wet, uint8_t tint) {
        if (kindIdx < 0 || static_cast<size_t>(kindIdx) >= rules.props_.size()) return;
        const PropDef& def = rules.props_[static_cast<size_t>(kindIdx)];
        CavePiece p;
        p.kind_ = static_cast<uint16_t>(kindIdx);
        p.x_ = px;
        p.y_ = py;
        p.z_ = pz;
        p.yawDeg_ = yaw;
        p.sx_ = def.sizeX_;
        p.sy_ = def.sizeY_;
        p.sz_ = def.sizeZ_;
        p.wet_ = wet;
        p.tint_ = tint;
        p.anchor_ = def.anchor_;
        p.blocksWalk_ = def.blocksWalk_;
        p.emitsLight_ = def.emitsLight_;
        added.push_back(p);
        liveOutput.pieces_.push_back(p);
        const int cx = std::clamp(x / kCaveChunkM, 0, liveOutput.chunksX_ - 1);
        const int cy = std::clamp(y / kCaveChunkM, 0, liveOutput.chunksY_ - 1);
        CaveChunk& ch = liveOutput.chunks_[static_cast<size_t>(cy * liveOutput.chunksX_ + cx)];
        ch.pieces_.push_back(p);
        ++ch.version_;
    };

    for (int d = 0; d < 4; ++d) {
        const int nx = x + kCaveGenDirX[d];
        const int ny = y + kCaveGenDirY[d];
        if (!caveGenInBounds(nx, ny, liveOutput.width_, liveOutput.height_)) continue;
        const size_t ni = caveGenIdx(nx, ny, liveOutput.width_);
        if (liveOutput.terrain_[ni] != CellTerrain::Rock) continue;

        const float wx = static_cast<float>(x) + 0.5f + static_cast<float>(kCaveGenDirX[d]) * 0.42f;
        const float wy = static_cast<float>(y) + 0.5f + static_cast<float>(kCaveGenDirY[d]) * 0.42f;
        const float wyaw = caveGenDirToYawDeg(static_cast<float>(-kCaveGenDirX[d]), static_cast<float>(-kCaveGenDirY[d]));

        if (!originalInput.oreKind_.empty() && originalInput.oreKind_[ni] != OreKind::None &&
            rng.unit() < rules.playerMineOreGlintChance_) {
            pushPiece(oreGlint, wx, wy, floorZ + rng.range(1.2f, 2.2f), wyaw, 120, caveGenOreTint(originalInput.oreKind_[ni]));
        } else if (rng.unit() < rules.playerMineWetDecalChance_) {
            pushPiece(leakDecal, wx, wy, floorZ + 0.35f, wyaw, 210, 128);
        }
    }

    if (rng.unit() < rules.playerMineRubbleToeChance_) {
        pushPiece(screeA, static_cast<float>(x) + rng.range(0.25f, 0.75f),
                  static_cast<float>(y) + rng.range(0.25f, 0.75f), floorZ, rng.range(0.0f, 359.0f), 80, 128);
    }

    return added;
}

const char* caveZoneName(CaveZone zone) {
    switch (zone) {
        case CaveZone::None: return "None";
        case CaveZone::NaturalTunnel: return "NaturalTunnel";
        case CaveZone::Chamber: return "Chamber";
        case CaveZone::Cenote: return "Cenote";
        case CaveZone::RiverCave: return "RiverCave";
        case CaveZone::SeaCave: return "SeaCave";
        case CaveZone::Skylight: return "Skylight";
        case CaveZone::MineAdit: return "MineAdit";
        case CaveZone::MineCollapse: return "MineCollapse";
        case CaveZone::MineVentShaft: return "MineVentShaft";
        case CaveZone::QuarryBench: return "QuarryBench";
        case CaveZone::QuarryRamp: return "QuarryRamp";
    }
    return "None";
}

const char* caveSurfaceName(CaveSurface surface) {
    switch (surface) {
        case CaveSurface::CaveMud: return "cave_mud";
        case CaveSurface::WetLimestone: return "wet_limestone";
        case CaveSurface::Flowstone: return "flowstone";
        case CaveSurface::CaveBasalt: return "cave_basalt";
        case CaveSurface::Guano: return "guano";
        case CaveSurface::MineTimber: return "mine_timber";
        case CaveSurface::RustyRails: return "rusty_rails";
        case CaveSurface::CaveRubble: return "cave_rubble";
        case CaveSurface::Count: break;
    }
    return "wet_limestone";
}

const char* featureKindName(FeatureKind kind) {
    switch (kind) {
        case FeatureKind::NaturalCave: return "NaturalCave";
        case FeatureKind::Cenote: return "Cenote";
        case FeatureKind::RiverCave: return "RiverCave";
        case FeatureKind::SeaCave: return "SeaCave";
        case FeatureKind::Skylight: return "Skylight";
        case FeatureKind::MineWorking: return "MineWorking";
        case FeatureKind::MineAbandoned: return "MineAbandoned";
        case FeatureKind::Quarry: return "Quarry";
    }
    return "NaturalCave";
}

const char* lightKindName(CaveLightKind kind) {
    switch (kind) {
        case CaveLightKind::MineLamp: return "MineLamp";
        case CaveLightKind::Torch: return "Torch";
        case CaveLightKind::HiveGlow: return "HiveGlow";
        case CaveLightKind::CrystalGlint: return "CrystalGlint";
        case CaveLightKind::SkylightShaft: return "SkylightShaft";
    }
    return "MineLamp";
}

const char* fogKindName(CaveFogKind kind) {
    switch (kind) {
        case CaveFogKind::DeepCave: return "DeepCave";
        case CaveFogKind::WetMist: return "WetMist";
        case CaveFogKind::MineDust: return "MineDust";
        case CaveFogKind::CenoteMist: return "CenoteMist";
    }
    return "DeepCave";
}

const char* propAnchorName(PropAnchor anchor) {
    switch (anchor) {
        case PropAnchor::Floor: return "floor";
        case PropAnchor::Ceiling: return "ceiling";
        case PropAnchor::Wall: return "wall";
        case PropAnchor::Rail: return "rail";
        case PropAnchor::Decal: return "decal";
        case PropAnchor::RockTop: return "rock_top";
    }
    return "floor";
}

const char* terrainName(CellTerrain terrain) {
    switch (terrain) {
        case CellTerrain::Water: return "Water";
        case CellTerrain::Sand: return "Sand";
        case CellTerrain::Soil: return "Soil";
        case CellTerrain::Rock: return "Rock";
        case CellTerrain::RoughStone: return "RoughStone";
        case CellTerrain::Air: return "Air";
        case CellTerrain::UpperFloor: return "UpperFloor";
        case CellTerrain::ShallowWater: return "ShallowWater";
        case CellTerrain::Marsh: return "Marsh";
        case CellTerrain::Mud: return "Mud";
    }
    return "Soil";
}

const char* roofName(CellRoof roof) {
    switch (roof) {
        case CellRoof::None: return "None";
        case CellRoof::Thin: return "Thin";
        case CellRoof::Thick: return "Thick";
    }
    return "None";
}

std::string toJson(const CaveOutput& output, const CaveRules& rules, const CaveMapInput* originalInput) {
    auto r3 = [](float v) { return std::round(static_cast<double>(v) * 1000.0) / 1000.0; };
    nlohmann::json j;
    j["width"] = output.width_;
    j["height"] = output.height_;
    j["seed"] = output.seed_;
    j["waterTable"] = r3(output.waterTable_);
    j["ceilingHeightM"] = r3(rules.ceilingHeightM_);

    // Compact row-major grids for Blender preview & analysis
    nlohmann::json terrainArr = nlohmann::json::array();
    nlohmann::json roofArr = nlohmann::json::array();
    nlohmann::json zoneArr = nlohmann::json::array();
    nlohmann::json groundArr = nlohmann::json::array();
    nlohmann::json rockArr = nlohmann::json::array();
    nlohmann::json darkArr = nlohmann::json::array();
    nlohmann::json surfArr = nlohmann::json::array();

    const size_t n = static_cast<size_t>(output.width_) * static_cast<size_t>(output.height_);
    for (size_t i = 0; i < n; ++i) {
        terrainArr.push_back(static_cast<int>(output.terrain_[i]));
        roofArr.push_back(static_cast<int>(output.roof_[i]));
        zoneArr.push_back(static_cast<int>(output.cellZone_[i]));
        groundArr.push_back(r3(output.groundHeight_[i]));
        rockArr.push_back(r3(output.rockHeight_[i]));
        darkArr.push_back(static_cast<int>(output.darkness_[i]));
        surfArr.push_back(static_cast<int>(output.surfaceGroup_[i]));
    }
    j["terrain"] = std::move(terrainArr);
    j["roof"] = std::move(roofArr);
    j["zone"] = std::move(zoneArr);
    j["groundHeight"] = std::move(groundArr);
    j["rockHeight"] = std::move(rockArr);
    j["darkness"] = std::move(darkArr);
    j["surface"] = std::move(surfArr);

    if (originalInput != nullptr && !originalInput->waterfalls_.empty()) {
        nlohmann::json wfs = nlohmann::json::array();
        for (const WaterfallZone& wf : originalInput->waterfalls_) {
            wfs.push_back({{"lipX", r3(wf.lipX_)}, {"lipY", r3(wf.lipY_)},
                           {"poolX", r3(wf.poolX_)}, {"poolY", r3(wf.poolY_)},
                           {"poolRadiusM", r3(wf.poolRadiusM_)}});
        }
        j["waterfalls"] = std::move(wfs);
    }

    nlohmann::json piecesJson = nlohmann::json::array();
    for (const CavePiece& p : output.pieces_) {
        const PropDef& def = rules.props_[p.kind_];
        piecesJson.push_back({
            {"kind", def.kind_},
            {"kindIdx", p.kind_},
            {"group", def.group_},
            {"shape", def.shape_},
            {"anchor", propAnchorName(p.anchor_)},
            {"blocksWalk", p.blocksWalk_},
            {"emitsLight", p.emitsLight_},
            {"x", r3(p.x_)}, {"y", r3(p.y_)}, {"z", r3(p.z_)},
            {"yaw", r3(p.yawDeg_)}, {"lean", r3(p.leanDeg_)},
            {"size", {r3(p.sx_), r3(p.sy_), r3(p.sz_)}},
            {"color", {r3(def.color_[0]), r3(def.color_[1]), r3(def.color_[2])}},
            {"moss", p.moss_}, {"wet", p.wet_}, {"weather", p.weather_}, {"tint", p.tint_}
        });
    }
    j["pieces"] = std::move(piecesJson);

    nlohmann::json lightsJson = nlohmann::json::array();
    for (const CaveLight& l : output.lights_) {
        lightsJson.push_back({
            {"kind", lightKindName(l.kind_)},
            {"x", r3(l.x_)}, {"y", r3(l.y_)}, {"z", r3(l.z_)},
            {"radiusM", r3(l.radiusM_)}, {"intensity", r3(l.intensity_)},
            {"color", {r3(l.color_[0]), r3(l.color_[1]), r3(l.color_[2])}},
            {"tempK", l.tempK_}, {"castsShadows", l.castsShadows_}
        });
    }
    j["lights"] = std::move(lightsJson);

    nlohmann::json fogJson = nlohmann::json::array();
    for (const CaveFogVolume& f : output.fogVolumes_) {
        fogJson.push_back({
            {"kind", fogKindName(f.kind_)},
            {"center", {r3(f.cx_), r3(f.cy_), r3(f.cz_)}},
            {"halfExtents", {r3(f.hx_), r3(f.hy_), r3(f.hz_)}},
            {"density", r3(f.density_)},
            {"color", {r3(f.color_[0]), r3(f.color_[1]), r3(f.color_[2])}}
        });
    }
    j["fogVolumes"] = std::move(fogJson);

    nlohmann::json hivesJson = nlohmann::json::array();
    for (const HiveSpot& h : output.hiveSpots_) {
        hivesJson.push_back({
            {"defName", h.defName_},
            {"cellX", h.cellX_}, {"cellY", h.cellY_},
            {"x", r3(h.x_)}, {"y", r3(h.y_)}, {"z", r3(h.z_)},
            {"propCount", h.propPieceIndices_.size()}
        });
    }
    j["hiveSpots"] = std::move(hivesJson);

    nlohmann::json entJson = nlohmann::json::array();
    for (const CaveEntrance& e : output.entrances_) {
        entJson.push_back({
            {"kind", featureKindName(e.featureKind_)},
            {"exteriorX", e.exteriorX_}, {"exteriorY", e.exteriorY_},
            {"portalX", e.portalX_}, {"portalY", e.portalY_},
            {"yaw", r3(e.yawDeg_)}, {"collapsed", e.collapsed_}
        });
    }
    j["entrances"] = std::move(entJson);

    nlohmann::json featJson = nlohmann::json::array();
    for (const CaveFeatureSummary& f : output.features_) {
        featJson.push_back({
            {"kind", featureKindName(f.kind_)},
            {"centerX", r3(f.centerX_)}, {"centerY", r3(f.centerY_)},
            {"radiusM", r3(f.radiusM_)}, {"cellsCarved", f.cellsCarved_},
            {"working", f.working_}, {"hasHeadframe", f.hasHeadframe_}, {"hasCollapse", f.hasCollapse_},
            {"hasVentShaft", f.hasVentShaft_}, {"hasRailSpur", f.hasRailSpur_},
            {"excavatedVolumeM3", r3(f.excavatedVolumeM3_)},
            {"spoilVolumeM3", r3(f.spoilVolumeM3_)},
            {"spoilRadiusM", r3(f.spoilRadiusM_)},
            {"ventShaftX", r3(f.ventShaftX_)}, {"ventShaftY", r3(f.ventShaftY_)}
        });
    }
    j["features"] = std::move(featJson);

    return j.dump(1);
}

}  // namespace caves
}  // namespace colony
