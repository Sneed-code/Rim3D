#include "ColonySim/ForestGen.h"

#include "ColonySim/Random.h"
#include "ProcgenJson.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <numbers>
#include <sstream>

namespace colony {
namespace forest {

namespace {

using ForestGenJson = nlohmann::json;

constexpr uint64_t kForestGenStreamSite = 101ULL;
constexpr uint64_t kForestGenStreamGaps = 202ULL;
constexpr uint64_t kForestGenStreamEmergent = 303ULL;
constexpr uint64_t kForestGenStreamCanopy = 404ULL;
constexpr uint64_t kForestGenStreamSubCanopy = 505ULL;
constexpr uint64_t kForestGenStreamUnderstory = 606ULL;
constexpr uint64_t kForestGenStreamTreeDress = 707ULL;
constexpr uint64_t kForestGenStreamFloorDress = 808ULL;

constexpr uint64_t kForestGenSaltClear = 0x434C454152494E47ULL;
constexpr uint64_t kForestGenSaltSucc = 0x5355434345535349ULL;
constexpr uint64_t kForestGenSaltBamboo = 0x42414D424F4F4752ULL;
constexpr uint64_t kForestGenSaltSurface = 0x464C4F4F52535552ULL;
constexpr uint64_t kForestGenSaltVariant = 0x56415249414E5431ULL;

constexpr float kForestGenDegToRad = static_cast<float>(std::numbers::pi) / 180.0f;
constexpr float kForestGenRadToDeg = 180.0f / static_cast<float>(std::numbers::pi);

inline float forestGenClamp(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline uint8_t forestGenToByte(float v) {
    const float c = forestGenClamp(v, 0.0f, 1.0f);
    return static_cast<uint8_t>(std::lround(c * 255.0f));
}

inline float forestGenLattice(uint64_t seed, int64_t gx, int64_t gy) {
    uint64_t h = splitMix64(seed);
    h = splitMix64(h ^ static_cast<uint64_t>(gx));
    h = splitMix64(h ^ static_cast<uint64_t>(gy));
    return static_cast<float>(h >> 40) * (1.0f / 16777216.0f);
}

float forestGenNoise(uint64_t seed, float x, float y, float span) {
    const float inv = span > 0.001f ? (1.0f / span) : 1.0f;
    const float gx = x * inv;
    const float gy = y * inv;
    const float x0f = std::floor(gx);
    const float y0f = std::floor(gy);
    const int64_t x0 = static_cast<int64_t>(x0f);
    const int64_t y0 = static_cast<int64_t>(y0f);
    const float fx = gx - x0f;
    const float fy = gy - y0f;
    const float tx = fx * fx * (3.0f - 2.0f * fx);
    const float ty = fy * fy * (3.0f - 2.0f * fy);
    const float a = forestGenLattice(seed, x0, y0);
    const float b = forestGenLattice(seed, x0 + 1, y0);
    const float c = forestGenLattice(seed, x0, y0 + 1);
    const float d = forestGenLattice(seed, x0 + 1, y0 + 1);
    const float top = a + (b - a) * tx;
    const float bot = c + (d - c) * tx;
    return top + (bot - top) * ty;
}

float forestGenFbm2(uint64_t seed, float x, float y, float spanLarge, float spanSmall) {
    const float n1 = forestGenNoise(seed, x, y, spanLarge);
    const float n2 = forestGenNoise(splitMix64(seed ^ 0x5A5A5AULL), x, y, spanSmall);
    return n1 * 0.72f + n2 * 0.28f;
}

// Fast 2-pass Chamfer 3-4 distance transform in cell units (scaled by 1/3 metres).
// Output is in tenths of a metre (0..255 => 0.0..25.5 m).
void forestGenDistanceField(int w, int h, const std::vector<uint8_t>& mask, std::vector<uint16_t>& outDistTenths) {
    const size_t total = static_cast<size_t>(w) * static_cast<size_t>(h);
    constexpr uint16_t kInf = 4000;
    outDistTenths.assign(total, kInf);
    for (size_t i = 0; i < total; ++i) {
        if (mask[i] != 0) {
            outDistTenths[i] = 0;
        }
    }
    // Forward pass (top-left to bottom-right)
    for (int y = 0; y < h; ++y) {
        const size_t row = static_cast<size_t>(y) * static_cast<size_t>(w);
        for (int x = 0; x < w; ++x) {
            uint16_t d = outDistTenths[row + static_cast<size_t>(x)];
            if (d == 0) {
                continue;
            }
            if (x > 0) {
                const uint16_t cand = static_cast<uint16_t>(outDistTenths[row + static_cast<size_t>(x - 1)] + 10);
                if (cand < d) d = cand;
            }
            if (y > 0) {
                const size_t prev = row - static_cast<size_t>(w);
                const uint16_t up = static_cast<uint16_t>(outDistTenths[prev + static_cast<size_t>(x)] + 10);
                if (up < d) d = up;
                if (x > 0) {
                    const uint16_t ul = static_cast<uint16_t>(outDistTenths[prev + static_cast<size_t>(x - 1)] + 14);
                    if (ul < d) d = ul;
                }
                if (x + 1 < w) {
                    const uint16_t ur = static_cast<uint16_t>(outDistTenths[prev + static_cast<size_t>(x + 1)] + 14);
                    if (ur < d) d = ur;
                }
            }
            outDistTenths[row + static_cast<size_t>(x)] = d;
        }
    }
    // Backward pass (bottom-right to top-left)
    for (int y = h - 1; y >= 0; --y) {
        const size_t row = static_cast<size_t>(y) * static_cast<size_t>(w);
        for (int x = w - 1; x >= 0; --x) {
            uint16_t d = outDistTenths[row + static_cast<size_t>(x)];
            if (d == 0) {
                continue;
            }
            if (x + 1 < w) {
                const uint16_t cand = static_cast<uint16_t>(outDistTenths[row + static_cast<size_t>(x + 1)] + 10);
                if (cand < d) d = cand;
            }
            if (y + 1 < h) {
                const size_t next = row + static_cast<size_t>(w);
                const uint16_t dn = static_cast<uint16_t>(outDistTenths[next + static_cast<size_t>(x)] + 10);
                if (dn < d) d = dn;
                if (x > 0) {
                    const uint16_t dl = static_cast<uint16_t>(outDistTenths[next + static_cast<size_t>(x - 1)] + 14);
                    if (dl < d) d = dl;
                }
                if (x + 1 < w) {
                    const uint16_t dr = static_cast<uint16_t>(outDistTenths[next + static_cast<size_t>(x + 1)] + 14);
                    if (dr < d) d = dr;
                }
            }
            outDistTenths[row + static_cast<size_t>(x)] = d;
        }
    }
}

inline float forestGenSampleHeight(const ForestMapInput& input, float wx, float wy) {
    const float cx = forestGenClamp(wx - 0.5f, 0.0f, static_cast<float>(input.width - 1));
    const float cy = forestGenClamp(wy - 0.5f, 0.0f, static_cast<float>(input.height - 1));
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
    const float top = h00 + (h10 - h00) * tx;
    const float bot = h01 + (h11 - h01) * tx;
    return top + (bot - top) * ty;
}

inline bool forestGenTerrainPlantable(TerrainKind t, bool allowMangroveShallow) {
    switch (t) {
        case TerrainKind::Soil:
        case TerrainKind::Sand:
        case TerrainKind::Marsh:
            return true;
        case TerrainKind::Mud:
        case TerrainKind::ShallowWater:
            return allowMangroveShallow;
        case TerrainKind::Water:
        case TerrainKind::Rock:
        case TerrainKind::RoughStone:
            return false;
    }
    return false;
}

inline bool forestGenTerrainSolid(TerrainKind t) {
    return t == TerrainKind::Water || t == TerrainKind::Rock;
}

bool forestGenParseStandKind(const std::string& name, StandKind& out) {
    for (size_t i = 0; i < kStandCount; ++i) {
        const StandKind s = static_cast<StandKind>(i);
        if (name == standKindName(s)) {
            out = s;
            return true;
        }
    }
    return false;
}

bool forestGenParseFloorSurface(const std::string& name, FloorSurface& out) {
    for (size_t i = 0; i < kFloorSurfaceCount; ++i) {
        const FloorSurface f = static_cast<FloorSurface>(i);
        if (name == floorSurfaceName(f)) {
            out = f;
            return true;
        }
    }
    return false;
}

bool forestGenParsePropGroup(const std::string& name, PropGroup& out) {
    for (size_t i = 0; i < kPropGroupCount; ++i) {
        const PropGroup g = static_cast<PropGroup>(i);
        if (name == propGroupName(g)) {
            out = g;
            return true;
        }
    }
    return false;
}

bool forestGenParseLayer(const std::string& name, ForestLayer& out) {
    if (name == "emergent" || name == "Emergent") {
        out = ForestLayer::Emergent;
        return true;
    }
    if (name == "canopy" || name == "Canopy") {
        out = ForestLayer::Canopy;
        return true;
    }
    if (name == "subCanopy" || name == "sub_canopy" || name == "SubCanopy") {
        out = ForestLayer::SubCanopy;
        return true;
    }
    if (name == "understory" || name == "Understory") {
        out = ForestLayer::Understory;
        return true;
    }
    if (name == "ground" || name == "Ground") {
        out = ForestLayer::Ground;
        return true;
    }
    return false;
}

float forestGenJsonFloat(const ForestGenJson& obj, const char* key, float fallback) {
    if (!obj.is_object()) {
        return fallback;
    }
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_number()) {
        return fallback;
    }
    return it->get<float>();
}

int forestGenJsonInt(const ForestGenJson& obj, const char* key, int fallback) {
    if (!obj.is_object()) {
        return fallback;
    }
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_number()) {
        return fallback;
    }
    return it->get<int>();
}

bool forestGenJsonBool(const ForestGenJson& obj, const char* key, bool fallback) {
    if (!obj.is_object()) {
        return fallback;
    }
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_boolean()) {
        return fallback;
    }
    return it->get<bool>();
}

std::string forestGenJsonString(const ForestGenJson& obj, const char* key, const std::string& fallback) {
    if (!obj.is_object()) {
        return fallback;
    }
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_string()) {
        return fallback;
    }
    return it->get<std::string>();
}

bool forestGenReadPropIdList(const ForestGenJson& obj, const char* key, const ForestRules& rules,
                             std::vector<uint16_t>& outIds, std::string& outError) {
    outIds.clear();
    if (!obj.is_object()) {
        return false;
    }
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_array()) {
        outError = std::string("Missing prop kind array: ") + key;
        return false;
    }
    for (const auto& item : *it) {
        if (!item.is_string()) {
            continue;
        }
        const std::string kindName = item.get<std::string>();
        const int pid = rules.findPropId(kindName);
        if (pid < 0) {
            outError = "Unknown prop kind in rules: " + kindName;
            return false;
        }
        outIds.push_back(static_cast<uint16_t>(pid));
    }
    if (outIds.empty()) {
        outError = std::string("Empty prop kind array: ") + key;
        return false;
    }
    return true;
}

bool forestGenReadWeightedPlants(const ForestGenJson& obj, const char* key, const ForestRules& rules,
                                 std::vector<WeightedChoice>& outList, std::string& outError) {
    outList.clear();
    if (!obj.is_object()) {
        return false;
    }
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_object()) {
        outError = std::string("Missing plant weights object: ") + key;
        return false;
    }
    for (auto wit = it->begin(); wit != it->end(); ++wit) {
        if (!wit.value().is_number()) {
            continue;
        }
        const float wVal = wit.value().get<float>();
        if (wVal <= 0.0f) {
            continue;
        }
        const int pid = rules.findPlantId(wit.key());
        if (pid < 0) {
            outError = "Unknown plant defName in stand weights: " + wit.key();
            return false;
        }
        outList.push_back(WeightedChoice{static_cast<uint16_t>(pid), wVal});
    }
    return true;
}

// Pick from a weighted plant list with optional fertility filter and per-plant modifier.
int forestGenPickPlant(const std::vector<WeightedChoice>& list, const ForestRules& rules,
                       float fertility, Rng& rng, float grassMult = 1.0f, float mossMult = 1.0f,
                       float fernMult = 1.0f) {
    float total = 0.0f;
    std::array<float, 16> adj{};
    const size_t n = std::min(list.size(), adj.size());
    for (size_t i = 0; i < n; ++i) {
        const uint16_t pid = list[i].id;
        const PlantSpec& sp = rules.plantSpecs[pid];
        if (fertility < sp.fertilityMin) {
            adj[i] = 0.0f;
            continue;
        }
        float w = list[i].weight;
        if (pid == rules.plantGrass) {
            w *= grassMult;
        } else if (pid == rules.plantMoss) {
            w *= mossMult;
        } else if (pid == rules.plantFern || pid == rules.plantAlocasia) {
            w *= fernMult;
        }
        adj[i] = w;
        total += w;
    }
    if (total <= 0.0f) {
        return -1;
    }
    float r = rng.unit() * total;
    for (size_t i = 0; i < n; ++i) {
        if (adj[i] <= 0.0f) {
            continue;
        }
        if (r <= adj[i] || i + 1 == n) {
            return static_cast<int>(list[i].id);
        }
        r -= adj[i];
    }
    return -1;
}

// Fast spatial bit-grid for O(1) occupancy / spacing queries on a coarse cell size.
struct ForestGenOccGrid {
    int gw = 0;
    int gh = 0;
    float cellM = 1.0f;
    float invCellM = 1.0f;
    std::vector<uint8_t> cells;

    void init(int mapW, int mapH, float stepM) {
        cellM = std::max(0.5f, stepM);
        invCellM = 1.0f / cellM;
        gw = static_cast<int>(std::ceil(static_cast<float>(mapW) * invCellM)) + 1;
        gh = static_cast<int>(std::ceil(static_cast<float>(mapH) * invCellM)) + 1;
        cells.assign(static_cast<size_t>(gw) * static_cast<size_t>(gh), 0);
    }

    bool anyWithin(float x, float y, float radiusM) const {
        const int r = static_cast<int>(std::ceil(radiusM * invCellM));
        const int cx = static_cast<int>(x * invCellM);
        const int cy = static_cast<int>(y * invCellM);
        const int y0 = std::max(0, cy - r);
        const int y1 = std::min(gh - 1, cy + r);
        const int x0 = std::max(0, cx - r);
        const int x1 = std::min(gw - 1, cx + r);
        const float rSq = (radiusM * invCellM) * (radiusM * invCellM);
        for (int gy = y0; gy <= y1; ++gy) {
            const float dy = static_cast<float>(gy - cy);
            const size_t row = static_cast<size_t>(gy) * static_cast<size_t>(gw);
            for (int gx = x0; gx <= x1; ++gx) {
                if (cells[row + static_cast<size_t>(gx)] != 0) {
                    const float dx = static_cast<float>(gx - cx);
                    if (dx * dx + dy * dy <= rSq) {
                        return true;
                    }
                }
            }
        }
        return false;
    }

    void markPoint(float x, float y) {
        const int cx = std::clamp(static_cast<int>(x * invCellM), 0, gw - 1);
        const int cy = std::clamp(static_cast<int>(y * invCellM), 0, gh - 1);
        cells[static_cast<size_t>(cy) * static_cast<size_t>(gw) + static_cast<size_t>(cx)] = 1;
    }

    void markDisc(float x, float y, float radiusM) {
        const int r = static_cast<int>(std::ceil(radiusM * invCellM));
        const int cx = static_cast<int>(x * invCellM);
        const int cy = static_cast<int>(y * invCellM);
        const int y0 = std::max(0, cy - r);
        const int y1 = std::min(gh - 1, cy + r);
        const int x0 = std::max(0, cx - r);
        const int x1 = std::min(gw - 1, cx + r);
        const float rSq = (radiusM * invCellM) * (radiusM * invCellM);
        for (int gy = y0; gy <= y1; ++gy) {
            const float dy = static_cast<float>(gy - cy);
            const size_t row = static_cast<size_t>(gy) * static_cast<size_t>(gw);
            for (int gx = x0; gx <= x1; ++gx) {
                const float dx = static_cast<float>(gx - cx);
                if (dx * dx + dy * dy <= rSq) {
                    cells[row + static_cast<size_t>(gx)] = 1;
                }
            }
        }
    }
};

// Stamp canopy shade onto a 2 m coarse shade grid.
void forestGenStampShade(std::vector<float>& shade2m, int sw, int sh, float wx, float wy,
                         float radiusM, float strength) {
    const float cx = wx * 0.5f;
    const float cy = wy * 0.5f;
    const float rad = radiusM * 0.5f;
    const int r = static_cast<int>(std::ceil(rad));
    const int x0 = std::max(0, static_cast<int>(std::floor(cx)) - r);
    const int x1 = std::min(sw - 1, static_cast<int>(std::floor(cx)) + r);
    const int y0 = std::max(0, static_cast<int>(std::floor(cy)) - r);
    const int y1 = std::min(sh - 1, static_cast<int>(std::floor(cy)) + r);
    const float invRad = rad > 0.01f ? (1.0f / rad) : 1.0f;
    for (int gy = y0; gy <= y1; ++gy) {
        const float dy = (static_cast<float>(gy) + 0.5f) - cy;
        const size_t row = static_cast<size_t>(gy) * static_cast<size_t>(sw);
        for (int gx = x0; gx <= x1; ++gx) {
            const float dx = (static_cast<float>(gx) + 0.5f) - cx;
            const float dist = std::sqrt(dx * dx + dy * dy) * invRad;
            if (dist < 1.0f) {
                const float falloff = 1.0f - dist * dist;
                float& dst = shade2m[row + static_cast<size_t>(gx)];
                dst = std::min(1.0f, dst + strength * falloff);
            }
        }
    }
}

void forestGenEmitPiece(ForestResult& res, const ForestRules& rules, const ForestPiece& piece) {
    const int cx = std::clamp(static_cast<int>(piece.x) / rules.chunkSizeM, 0, res.chunksX - 1);
    const int cy = std::clamp(static_cast<int>(piece.y) / rules.chunkSizeM, 0, res.chunksY - 1);
    res.chunks[static_cast<size_t>(cy * res.chunksX + cx)].pieces.push_back(piece);
    ++res.stats.totalProps;
    ++res.stats.propsByGroup[static_cast<size_t>(piece.group)];
}

// Compute safe grounded Z on a sloped terrain so a horizontal prop never floats on the downhill edge.
float forestGenGroundedZ(const ForestMapInput& input, float wx, float wy, float halfSpanX,
                         float halfSpanY, float yawDeg, float heightM, float sinkFrac) {
    const float hCenter = forestGenSampleHeight(input, wx, wy);
    const float rad = yawDeg * kForestGenDegToRad;
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    const float dx1 = c * halfSpanX;
    const float dy1 = s * halfSpanX;
    const float dx2 = -s * halfSpanY;
    const float dy2 = c * halfSpanY;
    float minH = hCenter;
    minH = std::min(minH, forestGenSampleHeight(input, wx + dx1, wy + dy1));
    minH = std::min(minH, forestGenSampleHeight(input, wx - dx1, wy - dy1));
    minH = std::min(minH, forestGenSampleHeight(input, wx + dx2, wy + dy2));
    minH = std::min(minH, forestGenSampleHeight(input, wx - dx2, wy - dy2));
    const float slopeDrop = std::min(0.35f * heightM, hCenter - minH);
    return hCenter - slopeDrop - heightM * sinkFrac;
}

uint16_t forestGenPickKind(const std::vector<uint16_t>& kinds, Rng& rng) {
    return kinds[static_cast<size_t>(rng.below(static_cast<uint32_t>(kinds.size())))];
}

// Emit a fallen log + optional log-top fungi and moss pads.
void forestGenEmitLogWithToppers(ForestResult& res, const ForestMapInput& input, const ForestRules& rules,
                                 float cx, float cy, float yawDeg, float scale, float targetLenM,
                                 uint16_t logKind, uint8_t mossByte, uint8_t wetByte, uint8_t weatherByte,
                                 Rng& rng) {
    const PropMeta& meta = rules.propCatalog[logKind];
    const float baseLen = std::max(meta.sizeX, meta.sizeY);
    const float baseDiam = std::max(0.15f, std::min(meta.sizeX, meta.sizeY));
    const float lenScale = targetLenM > 0.0f ? (targetLenM / std::max(0.5f, baseLen)) : scale;
    // Giant treefall gap trunks keep realistic emergent-tree girth (~0.75-1.15 m diameter).
    const float minGapDiam = targetLenM > 0.0f ? 0.82f : 0.0f;
    const float radScale = std::max(scale, minGapDiam / baseDiam);
    const float sx = (meta.sizeX >= meta.sizeY) ? lenScale : radScale;
    const float sy = (meta.sizeX >= meta.sizeY) ? radScale : lenScale;
    const float sz = std::min(radScale, (targetLenM > 0.0f ? 1.15f : 1.05f) / std::max(0.15f, meta.sizeZ));
    const float actualLen = baseLen * lenScale;
    const float actualH = meta.sizeZ * sz;

    // Align pitch/lean to terrain slope along the log's long axis.
    const float rad = yawDeg * kForestGenDegToRad;
    const float ax = std::cos(rad) * (actualLen * 0.42f);
    const float ay = std::sin(rad) * (actualLen * 0.42f);
    const float hPos = forestGenSampleHeight(input, cx + ax, cy + ay);
    const float hNeg = forestGenSampleHeight(input, cx - ax, cy - ay);
    const float slopePitchDeg = std::atan2(hPos - hNeg, std::max(0.5f, actualLen * 0.84f)) * kForestGenRadToDeg;
    const float clampedPitch = forestGenClamp(slopePitchDeg, -18.0f, 18.0f);

    const float z = forestGenGroundedZ(input, cx, cy, meta.sizeX * sx * 0.42f, meta.sizeY * sy * 0.42f,
                                       yawDeg, actualH, rules.fallenLogSinkFrac);
    ForestPiece logPiece{};
    logPiece.kind = logKind;
    logPiece.group = PropGroup::FallenLog;
    logPiece.attach = AttachMode::Ground;
    logPiece.parentTree = -1;
    logPiece.flags = static_cast<uint8_t>(rng.below(2));
    logPiece.moss = mossByte;
    logPiece.wet = wetByte;
    logPiece.weather = weatherByte;
    logPiece.tint = static_cast<uint8_t>(100 + rng.below(56));
    logPiece.x = cx;
    logPiece.y = cy;
    logPiece.z = z;
    logPiece.yawDeg = yawDeg;
    logPiece.leanDeg = clampedPitch;
    logPiece.sx = sx;
    logPiece.sy = sy;
    logPiece.sz = sz;
    forestGenEmitPiece(res, rules, logPiece);

    // Log-top bracket fungi / saprophytic mushrooms & moss pads (only on horizontal fallen logs, not tall standing snags).
    const bool isHorizontalLog = (meta.sizeZ <= 1.25f);
    const float moisture = static_cast<float>(wetByte) * (1.0f / 255.0f);
    if (isHorizontalLog && moisture >= rules.fungiMinMoisture * 0.7f && rng.unit() < rules.fungiLogChance &&
        !rules.fungiKinds.empty()) {
        const int fCount = 1 + static_cast<int>(rng.below(3));
        for (int k = 0; k < fCount; ++k) {
            const float along = rng.range(-0.34f, 0.34f) * actualLen;
            const float fx = forestGenClamp(cx + std::cos(rad) * along, 1.0f, static_cast<float>(input.width - 2));
            const float fy = forestGenClamp(cy + std::sin(rad) * along, 1.0f, static_cast<float>(input.height - 2));
            const size_t fIdx = static_cast<size_t>(static_cast<int>(fy)) * static_cast<size_t>(input.width) +
                                static_cast<size_t>(static_cast<int>(fx));
            if ((!input.pathMask.empty() && input.pathMask[fIdx] != 0) ||
                (!input.footprintMask.empty() && input.footprintMask[fIdx] != 0)) {
                continue;
            }
            const float topOff = std::min(1.35f, actualH * (1.0f - rules.fallenLogSinkFrac) * 0.78f);
            const float fz = forestGenSampleHeight(input, fx, fy) + topOff;
            ForestPiece fp{};
            fp.kind = forestGenPickKind(rules.fungiKinds, rng);
            fp.group = PropGroup::BracketFungi;
            fp.attach = AttachMode::LogTop;
            fp.parentTree = -1;
            fp.flags = static_cast<uint8_t>(rng.below(2));
            fp.moss = mossByte;
            fp.wet = wetByte;
            fp.weather = weatherByte;
            fp.tint = static_cast<uint8_t>(110 + rng.below(50));
            fp.x = fx;
            fp.y = fy;
            fp.z = fz;
            fp.yawDeg = yawDeg + rng.range(-75.0f, 75.0f);
            fp.leanDeg = clampedPitch * 0.5f;
            const float sc = rng.range(rules.fungiScaleMin, rules.fungiScaleMax);
            fp.sx = sc;
            fp.sy = sc;
            fp.sz = sc;
            forestGenEmitPiece(res, rules, fp);
        }
    }
    if (isHorizontalLog && mossByte > 90 && !rules.trunkMossKinds.empty()) {
        const int mCount = 1 + static_cast<int>(rng.below(2));
        for (int k = 0; k < mCount; ++k) {
            const float along = rng.range(-0.32f, 0.32f) * actualLen;
            const float mx = forestGenClamp(cx + std::cos(rad) * along, 1.0f, static_cast<float>(input.width - 2));
            const float my = forestGenClamp(cy + std::sin(rad) * along, 1.0f, static_cast<float>(input.height - 2));
            const size_t mIdx = static_cast<size_t>(static_cast<int>(my)) * static_cast<size_t>(input.width) +
                                static_cast<size_t>(static_cast<int>(mx));
            if ((!input.pathMask.empty() && input.pathMask[mIdx] != 0) ||
                (!input.footprintMask.empty() && input.footprintMask[mIdx] != 0)) {
                continue;
            }
            const float topOff = std::min(1.25f, actualH * (1.0f - rules.fallenLogSinkFrac) * 0.72f);
            const float mz = forestGenSampleHeight(input, mx, my) + topOff;
            ForestPiece mp{};
            mp.kind = forestGenPickKind(rules.trunkMossKinds, rng);
            mp.group = PropGroup::TrunkMoss;
            mp.attach = AttachMode::LogTop;
            mp.parentTree = -1;
            mp.flags = static_cast<uint8_t>(rng.below(2));
            mp.moss = 230;
            mp.wet = wetByte;
            mp.weather = weatherByte;
            mp.tint = static_cast<uint8_t>(105 + rng.below(45));
            mp.x = mx;
            mp.y = my;
            mp.z = mz;
            mp.yawDeg = rng.range(0.0f, 360.0f);
            mp.leanDeg = clampedPitch * 0.5f;
            const float sc = rng.range(rules.trunkMossScaleMin, rules.trunkMossScaleMax);
            mp.sx = sc;
            mp.sy = sc;
            mp.sz = sc * 0.85f;
            forestGenEmitPiece(res, rules, mp);
        }
    }
}

}  // namespace

const char* standKindName(StandKind stand) {
    switch (stand) {
        case StandKind::Clearing: return "Clearing";
        case StandKind::ForestEdge: return "ForestEdge";
        case StandKind::PrimaryRainforest: return "PrimaryRainforest";
        case StandKind::SecondaryRegrowth: return "SecondaryRegrowth";
        case StandKind::OldGrowthEmergent: return "OldGrowthEmergent";
        case StandKind::BambooGrove: return "BambooGrove";
        case StandKind::PalmCoast: return "PalmCoast";
        case StandKind::MangroveSwamp: return "MangroveSwamp";
        case StandKind::RiverGallery: return "RiverGallery";
        case StandKind::CloudForest: return "CloudForest";
        case StandKind::RangePineRidge: return "RangePineRidge";
        case StandKind::Count: break;
    }
    return "Clearing";
}

const char* forestLayerName(ForestLayer layer) {
    switch (layer) {
        case ForestLayer::Emergent: return "Emergent";
        case ForestLayer::Canopy: return "Canopy";
        case ForestLayer::SubCanopy: return "SubCanopy";
        case ForestLayer::Understory: return "Understory";
        case ForestLayer::Ground: return "Ground";
        case ForestLayer::Count: break;
    }
    return "Ground";
}

const char* floorSurfaceName(FloorSurface surface) {
    switch (surface) {
        case FloorSurface::LitterDry: return "forest_litter_dry";
        case FloorSurface::LitterWet: return "forest_litter_wet";
        case FloorSurface::MudSwamp: return "forest_mud_swamp";
        case FloorSurface::MossFloor: return "forest_moss_floor";
        case FloorSurface::RootsFloor: return "forest_roots_floor";
        case FloorSurface::PineNeedles: return "forest_pine_needles";
        case FloorSurface::Count: break;
    }
    return "forest_litter_dry";
}

const char* propGroupName(PropGroup group) {
    switch (group) {
        case PropGroup::ButtressRoot: return "buttress_root";
        case PropGroup::MangroveRoot: return "mangrove_root";
        case PropGroup::FallenLog: return "fallen_log";
        case PropGroup::TreeStump: return "tree_stump";
        case PropGroup::DeadfallBranch: return "deadfall_branch";
        case PropGroup::LianaVine: return "liana_vine";
        case PropGroup::Epiphyte: return "epiphyte";
        case PropGroup::BracketFungi: return "bracket_fungi";
        case PropGroup::TrunkMoss: return "trunk_moss";
        case PropGroup::LeafLitterDecal: return "leaf_litter_decal";
        case PropGroup::UnderstoryAccent: return "understory_accent";
        case PropGroup::CanopyRock: return "canopy_rock";
        case PropGroup::BambooDebris: return "bamboo_debris";
        case PropGroup::CoastalDrift: return "coastal_drift";
        case PropGroup::Count: break;
    }
    return "deadfall_branch";
}

const char* attachModeName(AttachMode mode) {
    switch (mode) {
        case AttachMode::Ground: return "Ground";
        case AttachMode::TrunkBase: return "TrunkBase";
        case AttachMode::TrunkSide: return "TrunkSide";
        case AttachMode::CanopyHang: return "CanopyHang";
        case AttachMode::LogTop: return "LogTop";
    }
    return "Ground";
}

int ForestRules::findPlantId(const std::string& defName) const {
    for (size_t i = 0; i < plantSpecs.size(); ++i) {
        if (plantSpecs[i].defName == defName) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int ForestRules::findPropId(const std::string& kind) const {
    for (size_t i = 0; i < propCatalog.size(); ++i) {
        if (propCatalog[i].kind == kind) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool loadForestRules(const std::string& rulesPath, const std::string& propsPath,
                     ForestRules& outRules, std::string& outError) {
    std::string rulesText;
    std::string propsText;
    if (!procgen::readFile(rulesPath, rulesText) || !procgen::readFile(propsPath, propsText)) {
        outError = "Cannot open forest rules: " + rulesPath + " or " + propsPath;
        return false;
    }
    return loadForestRulesFromText(rulesText, propsText, outRules, outError);
}

bool loadForestRulesFromText(const std::string& rulesText, const std::string& propsText,
                             ForestRules& outRules, std::string& outError) {
    outRules = ForestRules{};
    outError.clear();

    // 1. The props
    {
        const ForestGenJson pj = procgen::parseDef(propsText, "ForestProps");
        if (pj.is_discarded() || !pj.is_object() || !pj.contains("props") || !pj["props"].is_array()) {
            outError = "Invalid ForestProps";
            return false;
        }
        for (const auto& entry : pj["props"]) {
            if (!entry.is_object()) {
                continue;
            }
            PropMeta meta{};
            meta.kind = forestGenJsonString(entry, "kind", "");
            if (meta.kind.empty()) {
                continue;
            }
            const std::string grpStr = forestGenJsonString(entry, "group", "deadfall_branch");
            if (!forestGenParsePropGroup(grpStr, meta.group)) {
                outError = "Unknown prop group: " + grpStr;
                return false;
            }
            if (entry.contains("sizeM") && entry["sizeM"].is_array() && entry["sizeM"].size() >= 3) {
                meta.sizeX = entry["sizeM"][0].get<float>();
                meta.sizeY = entry["sizeM"][1].get<float>();
                meta.sizeZ = entry["sizeM"][2].get<float>();
            }
            meta.meshPath = forestGenJsonString(entry, "meshPath", "");
            outRules.propCatalog.push_back(std::move(meta));
        }
    }

    // 2. The rules
    const ForestGenJson rj = procgen::parseDef(rulesText, "ForestRules");
    if (rj.is_discarded() || !rj.is_object()) {
        outError = "Invalid ForestRules";
        return false;
    }

    outRules.version = forestGenJsonInt(rj, "version", 1);

    // plantSpecs first so stands can resolve plant IDs
    if (!rj.contains("plantSpecs") || !rj["plantSpecs"].is_object()) {
        outError = "Missing plantSpecs in ForestRules.json";
        return false;
    }
    for (auto it = rj["plantSpecs"].begin(); it != rj["plantSpecs"].end(); ++it) {
        if (it.key() == "about" || !it.value().is_object()) {
            continue;
        }
        const ForestGenJson& ps = it.value();
        PlantSpec spec{};
        spec.defName = it.key();
        spec.isTree = forestGenJsonBool(ps, "isTree", false);
        const std::string lStr = forestGenJsonString(ps, "layer", "ground");
        forestGenParseLayer(lStr, spec.layer);
        spec.trunkRadius = forestGenJsonFloat(ps, "trunkRadius", 0.0f);
        spec.trunkHeight = forestGenJsonFloat(ps, "trunkHeight", 0.0f);
        spec.crownRadius = forestGenJsonFloat(ps, "crownRadius", 0.4f);
        spec.crownHeight = forestGenJsonFloat(ps, "crownHeight", 0.5f);
        spec.heightFactor = forestGenJsonFloat(ps, "heightFactor", 1.0f);
        spec.fertilityMin = forestGenJsonFloat(ps, "fertilityMin", 0.0f);
        spec.growDays = forestGenJsonFloat(ps, "growDays", 3.0f);
        outRules.plantSpecs.push_back(std::move(spec));
    }

    auto resolveRequiredPlant = [&](const char* name, uint16_t& dst) -> bool {
        const int id = outRules.findPlantId(name);
        if (id < 0) {
            outError = std::string("Missing required plantSpec: ") + name;
            return false;
        }
        dst = static_cast<uint16_t>(id);
        return true;
    };
    if (!resolveRequiredPlant("Plant_TreeKapok", outRules.plantKapok) ||
        !resolveRequiredPlant("Plant_TreeCecropia", outRules.plantCecropia) ||
        !resolveRequiredPlant("Plant_TreeTeak", outRules.plantTeak) ||
        !resolveRequiredPlant("Plant_TreeMangrove", outRules.plantMangrove) ||
        !resolveRequiredPlant("Plant_Bamboo", outRules.plantBamboo) ||
        !resolveRequiredPlant("Plant_TreePalm", outRules.plantPalm) ||
        !resolveRequiredPlant("Plant_TreePine", outRules.plantPine) ||
        !resolveRequiredPlant("Plant_TreeCloudLaurel", outRules.plantCloudLaurel) ||
        !resolveRequiredPlant("Plant_Grass", outRules.plantGrass) ||
        !resolveRequiredPlant("Plant_Moss", outRules.plantMoss) ||
        !resolveRequiredPlant("Plant_Fern", outRules.plantFern) ||
        !resolveRequiredPlant("Plant_Alocasia", outRules.plantAlocasia) ||
        !resolveRequiredPlant("Plant_Bush", outRules.plantBush)) {
        return false;
    }

    // climate
    if (rj.contains("climate")) {
        const ForestGenJson& cl = rj["climate"];
        outRules.sunnyDirX = forestGenJsonFloat(cl, "sunnyDirX", 0.0f);
        outRules.sunnyDirY = forestGenJsonFloat(cl, "sunnyDirY", 1.0f);
        outRules.aspectWarmthGain = forestGenJsonFloat(cl, "aspectWarmthGain", 0.28f);
        outRules.aspectMoistureGain = forestGenJsonFloat(cl, "aspectMoistureGain", 0.24f);
        outRules.coastMaxAltM = forestGenJsonFloat(cl, "coastMaxAltM", 3.5f);
        outRules.coastMaxWaterDistM = forestGenJsonFloat(cl, "coastMaxWaterDistM", 14.0f);
        outRules.mangroveMaxAltM = forestGenJsonFloat(cl, "mangroveMaxAltM", 1.8f);
        outRules.mangroveMaxBrackishDistM = forestGenJsonFloat(cl, "mangroveMaxBrackishDistM", 10.0f);
        outRules.riverMaxFreshDistM = forestGenJsonFloat(cl, "riverMaxFreshDistM", 8.0f);
        outRules.cloudForestMinAltM = forestGenJsonFloat(cl, "cloudForestMinAltM", 16.0f);
        outRules.pineRidgeMinAltM = forestGenJsonFloat(cl, "pineRidgeMinAltM", 21.0f);
        outRules.pineRidgeMinGrade = forestGenJsonFloat(cl, "pineRidgeMinGrade", 0.18f);
        outRules.pineRidgeMinAspectWarmth = forestGenJsonFloat(cl, "pineRidgeMinAspectWarmth", -0.05f);
        outRules.maxTreeGrade = forestGenJsonFloat(cl, "maxTreeGrade", 0.62f);
        outRules.maxShrubGrade = forestGenJsonFloat(cl, "maxShrubGrade", 0.78f);
        outRules.maxPropGrade = forestGenJsonFloat(cl, "maxPropGrade", 0.68f);
        outRules.waterTableMoistureM = forestGenJsonFloat(cl, "waterTableMoistureM", 5.5f);
        outRules.windDirX = forestGenJsonFloat(cl, "windDirX", outRules.windDirX);
        outRules.windDirY = forestGenJsonFloat(cl, "windDirY", outRules.windDirY);
        outRules.treeLineAltM = forestGenJsonFloat(cl, "treeLineAltM", outRules.treeLineAltM);
        outRules.treeLineFadeM = forestGenJsonFloat(cl, "treeLineFadeM", outRules.treeLineFadeM);
        outRules.cloudStuntAtLine = forestGenJsonFloat(cl, "cloudStuntAtLine", outRules.cloudStuntAtLine);
        outRules.cloudWindLeanDeg = forestGenJsonFloat(cl, "cloudWindLeanDeg", outRules.cloudWindLeanDeg);
    }

    // patches
    if (rj.contains("patches")) {
        const ForestGenJson& pa = rj["patches"];
        outRules.clearingSpanM = forestGenJsonFloat(pa, "clearingSpanM", 64.0f);
        outRules.clearingDetailSpanM = forestGenJsonFloat(pa, "clearingDetailSpanM", 22.0f);
        outRules.clearingOpenShare = forestGenJsonFloat(pa, "clearingOpenShare", 0.32f);
        outRules.edgeWidthM = forestGenJsonFloat(pa, "edgeWidthM", 7.5f);
        outRules.successionSpanM = forestGenJsonFloat(pa, "successionSpanM", 78.0f);
        outRules.successionDetailSpanM = forestGenJsonFloat(pa, "successionDetailSpanM", 26.0f);
        outRules.oldGrowthThreshold = forestGenJsonFloat(pa, "oldGrowthThreshold", 0.70f);
        outRules.matureThreshold = forestGenJsonFloat(pa, "matureThreshold", 0.42f);
        outRules.secondaryThreshold = forestGenJsonFloat(pa, "secondaryThreshold", 0.18f);
        outRules.bambooSpanM = forestGenJsonFloat(pa, "bambooSpanM", 34.0f);
        outRules.bambooThreshold = forestGenJsonFloat(pa, "bambooThreshold", 0.74f);
        outRules.bambooMinMoisture = forestGenJsonFloat(pa, "bambooMinMoisture", 0.46f);
        outRules.bambooMinFertility = forestGenJsonFloat(pa, "bambooMinFertility", 0.70f);
        outRules.bambooMaxAltM = forestGenJsonFloat(pa, "bambooMaxAltM", 15.0f);
        outRules.bambooMaxGrade = forestGenJsonFloat(pa, "bambooMaxGrade", 0.38f);
    }

    // treefallGaps
    if (rj.contains("treefallGaps")) {
        const ForestGenJson& tg = rj["treefallGaps"];
        outRules.gapGridStepM = std::max(12, forestGenJsonInt(tg, "gridStepM", 28));
        outRules.gapChanceMature = forestGenJsonFloat(tg, "chanceMature", 0.18f);
        outRules.gapChanceOldGrowth = forestGenJsonFloat(tg, "chanceOldGrowth", 0.34f);
        outRules.gapChanceCloudForest = forestGenJsonFloat(tg, "chanceCloudForest", 0.14f);
        outRules.gapMinRadiusM = forestGenJsonFloat(tg, "minGapRadiusM", 5.0f);
        outRules.gapMaxRadiusM = forestGenJsonFloat(tg, "maxGapRadiusM", 9.5f);
        outRules.gapLogLengthMinM = forestGenJsonFloat(tg, "logLengthMinM", 7.5f);
        outRules.gapLogLengthMaxM = forestGenJsonFloat(tg, "logLengthMaxM", 14.0f);
        outRules.gapLogScaleMin = forestGenJsonFloat(tg, "logScaleMin", 1.15f);
        outRules.gapLogScaleMax = forestGenJsonFloat(tg, "logScaleMax", 1.65f);
        outRules.gapSaplingFlushDensity = forestGenJsonFloat(tg, "saplingFlushDensity", 0.58f);
        outRules.gapSaplingGrowthMin = forestGenJsonFloat(tg, "saplingGrowthMin", 0.12f);
        outRules.gapSaplingGrowthMax = forestGenJsonFloat(tg, "saplingGrowthMax", 0.48f);
        outRules.gapDeadfallMin = forestGenJsonInt(tg, "deadfallBranchesMin", 4);
        outRules.gapDeadfallMax = forestGenJsonInt(tg, "deadfallBranchesMax", 8);
        outRules.gapMinPathClearanceM = forestGenJsonFloat(tg, "minPathClearanceM", 4.0f);
        outRules.gapMinWaterClearanceM = forestGenJsonFloat(tg, "minWaterClearanceM", 3.0f);
    }

    // walkability
    if (rj.contains("walkability")) {
        const ForestGenJson& wk = rj["walkability"];
        outRules.pathTreeClearanceM = forestGenJsonFloat(wk, "pathTreeClearanceM", 1.6f);
        outRules.pathPropClearanceM = forestGenJsonFloat(wk, "pathPropClearanceM", 0.8f);
        outRules.footprintTreeClearanceM = forestGenJsonFloat(wk, "footprintTreeClearanceM", 1.8f);
        outRules.footprintPropClearanceM = forestGenJsonFloat(wk, "footprintPropClearanceM", 0.9f);
        outRules.maxMapTreeShare = forestGenJsonFloat(wk, "maxMapTreeShare", 0.22f);
        outRules.maxClearingPropHeightM = forestGenJsonFloat(wk, "maxClearingPropHeightM", 0.15f);
        outRules.minLogSpacingM = forestGenJsonFloat(wk, "minLogSpacingM", 5.5f);
        outRules.minBoulderSpacingM = forestGenJsonFloat(wk, "minBoulderSpacingM", 4.5f);
        outRules.minStumpSpacingM = forestGenJsonFloat(wk, "minStumpSpacingM", 5.0f);
        outRules.minFloorPropSpacingM = forestGenJsonFloat(wk, "minFloorPropSpacingM", 0.75f);
    }

    // layers
    if (rj.contains("layers")) {
        const ForestGenJson& ly = rj["layers"];
        if (ly.contains("emergent")) {
            const ForestGenJson& em = ly["emergent"];
            outRules.emergentMinSpacingM = forestGenJsonFloat(em, "minSpacingM", 11.5f);
            outRules.emergentShadeRadiusM = forestGenJsonFloat(em, "shadeRadiusM", 6.5f);
            outRules.emergentShadeStrength = forestGenJsonFloat(em, "shadeStrength", 0.62f);
            outRules.emergentMinFertility = forestGenJsonFloat(em, "minFertility", 0.85f);
            outRules.emergentMaxGrade = forestGenJsonFloat(em, "maxGrade", 0.40f);
            outRules.emergentBaseChance = forestGenJsonFloat(em, "baseChance", 0.14f);
            outRules.emergentOldGrowthBoost = forestGenJsonFloat(em, "oldGrowthBoost", 2.1f);
            outRules.emergentMoistureBoost = forestGenJsonFloat(em, "moistureBoost", 0.45f);
            outRules.emergentHeightMinM = forestGenJsonFloat(em, "heightMinM", 15.0f);
            outRules.emergentHeightMaxM = forestGenJsonFloat(em, "heightMaxM", 21.0f);
            outRules.emergentCrownMinM = forestGenJsonFloat(em, "crownRadiusMinM", 4.4f);
            outRules.emergentCrownMaxM = forestGenJsonFloat(em, "crownRadiusMaxM", 6.2f);
            outRules.trunkScaleMax = forestGenJsonFloat(em, "trunkScaleMax", outRules.trunkScaleMax);
            outRules.crownAspectMin = forestGenJsonFloat(em, "crownAspectMin", outRules.crownAspectMin);
            outRules.crownAspectMax = forestGenJsonFloat(em, "crownAspectMax", outRules.crownAspectMax);
        }
        if (ly.contains("canopy")) {
            const ForestGenJson& ca = ly["canopy"];
            outRules.canopyMinSpacingM = forestGenJsonFloat(ca, "minSpacingM", 3.2f);
            outRules.canopyShadeRadiusM = forestGenJsonFloat(ca, "shadeRadiusM", 3.8f);
            outRules.canopyShadeStrength = forestGenJsonFloat(ca, "shadeStrength", 0.52f);
            outRules.canopyMaxGrade = forestGenJsonFloat(ca, "maxGrade", 0.58f);
            outRules.canopyHeightMinM = forestGenJsonFloat(ca, "heightMinM", 6.5f);
            outRules.canopyHeightMaxM = forestGenJsonFloat(ca, "heightMaxM", 12.5f);
            outRules.canopyCrownMinM = forestGenJsonFloat(ca, "crownRadiusMinM", 2.0f);
            outRules.canopyCrownMaxM = forestGenJsonFloat(ca, "crownRadiusMaxM", 3.8f);
        }
        if (ly.contains("subCanopy")) {
            const ForestGenJson& sc = ly["subCanopy"];
            outRules.subCanopyMinSpacingM = forestGenJsonFloat(sc, "minSpacingM", 1.8f);
            outRules.bambooMinSpacingM = forestGenJsonFloat(sc, "bambooMinSpacingM", 1.25f);
            outRules.subCanopyShadeRadiusM = forestGenJsonFloat(sc, "shadeRadiusM", 2.0f);
            outRules.subCanopyShadeStrength = forestGenJsonFloat(sc, "shadeStrength", 0.30f);
            outRules.subCanopyMaxGrade = forestGenJsonFloat(sc, "maxGrade", 0.62f);
            outRules.subCanopyHeightMinM = forestGenJsonFloat(sc, "heightMinM", 2.8f);
            outRules.subCanopyHeightMaxM = forestGenJsonFloat(sc, "heightMaxM", 6.0f);
            outRules.subCanopyCrownMinM = forestGenJsonFloat(sc, "crownRadiusMinM", 0.9f);
            outRules.subCanopyCrownMaxM = forestGenJsonFloat(sc, "crownRadiusMaxM", 1.9f);
        }
        if (ly.contains("understory")) {
            const ForestGenJson& us = ly["understory"];
            outRules.understoryBaseDensity = forestGenJsonFloat(us, "baseDensity", 0.34f);
            outRules.understoryEdgeBoost = forestGenJsonFloat(us, "edgeDensityBoost", 1.85f);
            outRules.understoryGapBoost = forestGenJsonFloat(us, "gapDensityBoost", 1.55f);
            outRules.understoryDeepShadeFactor = forestGenJsonFloat(us, "deepShadeFactor", 0.78f);
            outRules.deepShadeStart = forestGenJsonFloat(us, "deepShadeStart", outRules.deepShadeStart);
        }
        if (ly.contains("ground")) {
            const ForestGenJson& gr = ly["ground"];
            outRules.groundBaseDensity = forestGenJsonFloat(gr, "baseDensity", 0.44f);
            outRules.groundGrassShadeSuppression = forestGenJsonFloat(gr, "grassShadeSuppression", 0.88f);
            outRules.groundMossShadeBoost = forestGenJsonFloat(gr, "mossShadeBoost", 1.95f);
            outRules.groundFernShadeBoost = forestGenJsonFloat(gr, "fernShadeBoost", 1.50f);
        }
    }

    // stands
    if (!rj.contains("stands") || !rj["stands"].is_object()) {
        outError = "Missing stands in ForestRules.json";
        return false;
    }
    for (auto it = rj["stands"].begin(); it != rj["stands"].end(); ++it) {
        StandKind sk = StandKind::Clearing;
        if (!forestGenParseStandKind(it.key(), sk)) {
            outError = "Unknown stand kind: " + it.key();
            return false;
        }
        const ForestGenJson& sj = it.value();
        StandRule& sr = outRules.stands[static_cast<size_t>(sk)];
        sr.canopyChance = forestGenJsonFloat(sj, "canopyChance", 0.05f);
        sr.subCanopyChance = forestGenJsonFloat(sj, "subCanopyChance", 0.05f);
        sr.understoryChance = forestGenJsonFloat(sj, "understoryChance", 0.25f);
        sr.groundChance = forestGenJsonFloat(sj, "groundChance", 0.40f);
        sr.emergentFactor = forestGenJsonFloat(sj, "emergentFactor", 0.0f);
        const std::string fsName = forestGenJsonString(sj, "floorSurface", "forest_litter_dry");
        if (!forestGenParseFloorSurface(fsName, sr.floorSurface)) {
            outError = "Unknown floorSurface in stand: " + fsName;
            return false;
        }
        if (!forestGenReadWeightedPlants(sj, "canopyWeights", outRules, sr.canopyWeights, outError) ||
            !forestGenReadWeightedPlants(sj, "subCanopyWeights", outRules, sr.subCanopyWeights, outError) ||
            !forestGenReadWeightedPlants(sj, "understoryWeights", outRules, sr.understoryWeights, outError) ||
            !forestGenReadWeightedPlants(sj, "groundWeights", outRules, sr.groundWeights, outError)) {
            return false;
        }
    }

    // dressing
    if (!rj.contains("dressing") || !rj["dressing"].is_object()) {
        outError = "Missing dressing in ForestRules.json";
        return false;
    }
    const ForestGenJson& dr = rj["dressing"];
    outRules.chunkSizeM = std::max(16, forestGenJsonInt(dr, "chunkSizeM", kForestChunkSize));

    if (dr.contains("buttressRoot")) {
        const auto& o = dr["buttressRoot"];
        outRules.buttressEmergentMin = forestGenJsonInt(o, "emergentCountMin", 4);
        outRules.buttressEmergentMax = forestGenJsonInt(o, "emergentCountMax", 6);
        outRules.buttressCanopyChance = forestGenJsonFloat(o, "canopyChance", 0.42f);
        outRules.buttressCanopyMin = forestGenJsonInt(o, "canopyCountMin", 2);
        outRules.buttressCanopyMax = forestGenJsonInt(o, "canopyCountMax", 4);
        outRules.buttressScaleMin = forestGenJsonFloat(o, "scaleMin", 0.85f);
        outRules.buttressScaleMax = forestGenJsonFloat(o, "scaleMax", 1.35f);
        outRules.buttressSinkFrac = forestGenJsonFloat(o, "sinkFrac", 0.16f);
        if (!forestGenReadPropIdList(o, "kinds", outRules, outRules.buttressKinds, outError)) return false;
    }
    if (dr.contains("mangroveRoot")) {
        const auto& o = dr["mangroveRoot"];
        outRules.mangroveArchMin = forestGenJsonInt(o, "archCountMin", 4);
        outRules.mangroveArchMax = forestGenJsonInt(o, "archCountMax", 6);
        outRules.mangrovePneumMin = forestGenJsonInt(o, "pneumatophoreCountMin", 2);
        outRules.mangrovePneumMax = forestGenJsonInt(o, "pneumatophoreCountMax", 4);
        outRules.mangroveScaleMin = forestGenJsonFloat(o, "scaleMin", 0.80f);
        outRules.mangroveScaleMax = forestGenJsonFloat(o, "scaleMax", 1.25f);
        outRules.mangroveSinkFrac = forestGenJsonFloat(o, "sinkFrac", 0.20f);
        if (!forestGenReadPropIdList(o, "kinds", outRules, outRules.mangroveKinds, outError)) return false;
    }
    if (dr.contains("lianaVine")) {
        const auto& o = dr["lianaVine"];
        outRules.lianaEmergentMin = forestGenJsonInt(o, "emergentHangMin", 2);
        outRules.lianaEmergentMax = forestGenJsonInt(o, "emergentHangMax", 5);
        outRules.lianaCanopyClimbChance = forestGenJsonFloat(o, "canopyClimbChance", 0.36f);
        outRules.lianaCanopyHangChance = forestGenJsonFloat(o, "canopyHangChance", 0.26f);
        outRules.lianaEdgeChance = forestGenJsonFloat(o, "edgeVineChance", 0.48f);
        outRules.lianaMinMoisture = forestGenJsonFloat(o, "minMoisture", 0.30f);
        outRules.lianaScaleMin = forestGenJsonFloat(o, "scaleMin", 0.75f);
        outRules.lianaScaleMax = forestGenJsonFloat(o, "scaleMax", 1.30f);
        if (!forestGenReadPropIdList(o, "kinds", outRules, outRules.lianaKinds, outError)) return false;
    }
    if (dr.contains("epiphyte")) {
        const auto& o = dr["epiphyte"];
        outRules.epiphyteEmergentMin = forestGenJsonInt(o, "emergentCountMin", 3);
        outRules.epiphyteEmergentMax = forestGenJsonInt(o, "emergentCountMax", 6);
        outRules.epiphyteCanopyChance = forestGenJsonFloat(o, "canopyChance", 0.38f);
        outRules.epiphyteCloudBoost = forestGenJsonFloat(o, "cloudForestBoost", 1.85f);
        outRules.epiphyteMinMoisture = forestGenJsonFloat(o, "minMoisture", 0.35f);
        outRules.epiphyteHeightFracMin = forestGenJsonFloat(o, "heightFracMin", 0.35f);
        outRules.epiphyteHeightFracMax = forestGenJsonFloat(o, "heightFracMax", 0.85f);
        outRules.epiphyteScaleMin = forestGenJsonFloat(o, "scaleMin", 0.70f);
        outRules.epiphyteScaleMax = forestGenJsonFloat(o, "scaleMax", 1.25f);
        if (!forestGenReadPropIdList(o, "kinds", outRules, outRules.epiphyteKinds, outError)) return false;
    }
    if (dr.contains("bracketFungi")) {
        const auto& o = dr["bracketFungi"];
        outRules.fungiTrunkChance = forestGenJsonFloat(o, "trunkChance", 0.28f);
        outRules.fungiLogChance = forestGenJsonFloat(o, "logChance", 0.65f);
        outRules.fungiCloudLichenBoost = forestGenJsonFloat(o, "cloudForestLichenBoost", 1.75f);
        outRules.fungiMinMoisture = forestGenJsonFloat(o, "minMoisture", 0.38f);
        outRules.fungiHeightFracMin = forestGenJsonFloat(o, "heightFracMin", 0.12f);
        outRules.fungiHeightFracMax = forestGenJsonFloat(o, "heightFracMax", 0.55f);
        outRules.fungiScaleMin = forestGenJsonFloat(o, "scaleMin", 0.70f);
        outRules.fungiScaleMax = forestGenJsonFloat(o, "scaleMax", 1.30f);
        if (!forestGenReadPropIdList(o, "kinds", outRules, outRules.fungiKinds, outError)) return false;
    }
    if (dr.contains("trunkMoss")) {
        const auto& o = dr["trunkMoss"];
        outRules.trunkMossBaseChance = forestGenJsonFloat(o, "trunkBaseChance", 0.52f);
        outRules.trunkMossFloorChance = forestGenJsonFloat(o, "floorChance", 0.042f);
        outRules.trunkMossCloudBoost = forestGenJsonFloat(o, "cloudForestBoost", 2.2f);
        outRules.trunkMossMinShade = forestGenJsonFloat(o, "minShade", 0.22f);
        outRules.trunkMossScaleMin = forestGenJsonFloat(o, "scaleMin", 0.75f);
        outRules.trunkMossScaleMax = forestGenJsonFloat(o, "scaleMax", 1.35f);
        outRules.trunkMossSinkFrac = forestGenJsonFloat(o, "sinkFrac", 0.18f);
        if (!forestGenReadPropIdList(o, "kinds", outRules, outRules.trunkMossKinds, outError)) return false;
    }
    if (dr.contains("fallenLog")) {
        const auto& o = dr["fallenLog"];
        outRules.fallenLogChance = forestGenJsonFloat(o, "floorChance", 0.0085f);
        outRules.fallenLogOldGrowthBoost = forestGenJsonFloat(o, "oldGrowthBoost", 2.0f);
        outRules.fallenLogMaxGrade = forestGenJsonFloat(o, "maxGrade", 0.26f);
        outRules.fallenLogScaleMin = forestGenJsonFloat(o, "scaleMin", 0.70f);
        outRules.fallenLogScaleMax = forestGenJsonFloat(o, "scaleMax", 1.25f);
        outRules.fallenLogSinkFrac = forestGenJsonFloat(o, "sinkFrac", 0.24f);
        if (!forestGenReadPropIdList(o, "kinds", outRules, outRules.fallenLogKinds, outError)) return false;
    }
    if (dr.contains("treeStump")) {
        const auto& o = dr["treeStump"];
        outRules.stumpChance = forestGenJsonFloat(o, "floorChance", 0.0075f);
        outRules.stumpOldGrowthBoost = forestGenJsonFloat(o, "oldGrowthBoost", 1.8f);
        outRules.stumpMaxGrade = forestGenJsonFloat(o, "maxGrade", 0.32f);
        outRules.stumpScaleMin = forestGenJsonFloat(o, "scaleMin", 0.65f);
        outRules.stumpScaleMax = forestGenJsonFloat(o, "scaleMax", 1.15f);
        outRules.stumpSinkFrac = forestGenJsonFloat(o, "sinkFrac", 0.22f);
        if (!forestGenReadPropIdList(o, "kinds", outRules, outRules.stumpKinds, outError)) return false;
    }
    if (dr.contains("deadfallBranch")) {
        const auto& o = dr["deadfallBranch"];
        outRules.branchChance = forestGenJsonFloat(o, "floorChance", 0.036f);
        outRules.branchMaxGrade = forestGenJsonFloat(o, "maxGrade", 0.42f);
        outRules.branchScaleMin = forestGenJsonFloat(o, "scaleMin", 0.70f);
        outRules.branchScaleMax = forestGenJsonFloat(o, "scaleMax", 1.30f);
        outRules.branchSinkFrac = forestGenJsonFloat(o, "sinkFrac", 0.18f);
        if (!forestGenReadPropIdList(o, "kinds", outRules, outRules.branchKinds, outError)) return false;
    }
    if (dr.contains("leafLitterDecal")) {
        const auto& o = dr["leafLitterDecal"];
        outRules.litterChance = forestGenJsonFloat(o, "floorChance", 0.075f);
        outRules.litterMaxGrade = forestGenJsonFloat(o, "maxGrade", 0.48f);
        outRules.litterScaleMin = forestGenJsonFloat(o, "scaleMin", 0.80f);
        outRules.litterScaleMax = forestGenJsonFloat(o, "scaleMax", 1.35f);
        outRules.litterSinkFrac = forestGenJsonFloat(o, "sinkFrac", 0.05f);
        if (!forestGenReadPropIdList(o, "kinds", outRules, outRules.litterKinds, outError)) return false;
    }
    if (dr.contains("understoryAccent")) {
        const auto& o = dr["understoryAccent"];
        outRules.accentChance = forestGenJsonFloat(o, "floorChance", 0.052f);
        outRules.accentEdgeBoost = forestGenJsonFloat(o, "edgeBoost", 1.8f);
        outRules.accentMaxGrade = forestGenJsonFloat(o, "maxGrade", 0.48f);
        outRules.accentScaleMin = forestGenJsonFloat(o, "scaleMin", 0.70f);
        outRules.accentScaleMax = forestGenJsonFloat(o, "scaleMax", 1.20f);
        outRules.accentSinkFrac = forestGenJsonFloat(o, "sinkFrac", 0.14f);
        if (!forestGenReadPropIdList(o, "kinds", outRules, outRules.accentKinds, outError)) return false;
    }
    if (dr.contains("canopyRock")) {
        const auto& o = dr["canopyRock"];
        outRules.rockChance = forestGenJsonFloat(o, "floorChance", 0.011f);
        outRules.rockSlopeBoost = forestGenJsonFloat(o, "slopeBoost", 1.8f);
        outRules.rockMaxGrade = forestGenJsonFloat(o, "maxGrade", 0.56f);
        outRules.rockScaleMin = forestGenJsonFloat(o, "scaleMin", 0.55f);
        outRules.rockScaleMax = forestGenJsonFloat(o, "scaleMax", 1.10f);
        outRules.rockSinkFrac = forestGenJsonFloat(o, "sinkFrac", 0.26f);
        if (!forestGenReadPropIdList(o, "kinds", outRules, outRules.rockKinds, outError)) return false;
    }
    if (dr.contains("bambooDebris")) {
        const auto& o = dr["bambooDebris"];
        outRules.bambooDebrisChance = forestGenJsonFloat(o, "floorChance", 0.068f);
        outRules.bambooDebrisMaxGrade = forestGenJsonFloat(o, "maxGrade", 0.36f);
        outRules.bambooDebrisScaleMin = forestGenJsonFloat(o, "scaleMin", 0.75f);
        outRules.bambooDebrisScaleMax = forestGenJsonFloat(o, "scaleMax", 1.25f);
        outRules.bambooDebrisSinkFrac = forestGenJsonFloat(o, "sinkFrac", 0.16f);
        if (!forestGenReadPropIdList(o, "kinds", outRules, outRules.bambooDebrisKinds, outError)) return false;
    }
    if (dr.contains("coastalDrift")) {
        const auto& o = dr["coastalDrift"];
        outRules.coastalDriftChance = forestGenJsonFloat(o, "floorChance", 0.032f);
        outRules.coastalDriftMaxGrade = forestGenJsonFloat(o, "maxGrade", 0.30f);
        outRules.coastalDriftScaleMin = forestGenJsonFloat(o, "scaleMin", 0.75f);
        outRules.coastalDriftScaleMax = forestGenJsonFloat(o, "scaleMax", 1.25f);
        outRules.coastalDriftSinkFrac = forestGenJsonFloat(o, "sinkFrac", 0.22f);
        if (!forestGenReadPropIdList(o, "kinds", outRules, outRules.coastalDriftKinds, outError)) return false;
    }

    // floorSurfaces
    if (rj.contains("floorSurfaces")) {
        const ForestGenJson& fs = rj["floorSurfaces"];
        outRules.surfaceBlendSharpness = forestGenJsonFloat(fs, "blendSharpness", 6.5f);
        outRules.surfaceSlopeWeight = forestGenJsonFloat(fs, "slopeWeight", 0.09f);
        outRules.surfaceWetWeight = forestGenJsonFloat(fs, "wetWeight", 0.10f);
        outRules.surfaceShadeWeight = forestGenJsonFloat(fs, "shadeWeight", 0.09f);
        if (fs.contains("groups") && fs["groups"].is_object()) {
            for (auto git = fs["groups"].begin(); git != fs["groups"].end(); ++git) {
                FloorSurface surf = FloorSurface::LitterDry;
                if (!forestGenParseFloorSurface(git.key(), surf)) {
                    outError = "Unknown floor surface group: " + git.key();
                    return false;
                }
                FloorSurfaceGroupRule& gr = outRules.floorGroups[static_cast<size_t>(surf)];
                gr.patchSpanM = forestGenJsonFloat(git.value(), "patchSpanM", 24.0f);
                gr.detailSpanM = forestGenJsonFloat(git.value(), "detailSpanM", 10.0f);
                gr.layers.clear();
                if (git.value().contains("layers") && git.value()["layers"].is_array()) {
                    for (const auto& ly : git.value()["layers"]) {
                        if (ly.is_string()) {
                            gr.layers.push_back(ly.get<std::string>());
                        }
                    }
                }
            }
        }
    }

    return true;
}

SurfaceBlend ForestResult::floorSurfaceBlend(const ForestRules& rules, int x, int y) const {
    SurfaceBlend out{};
    if (width <= 0 || height <= 0 || floorGrid.empty()) {
        return out;
    }
    const int cx = std::clamp(x, 0, width - 1);
    const int cy = std::clamp(y, 0, height - 1);
    const size_t idx = static_cast<size_t>(cy) * static_cast<size_t>(width) + static_cast<size_t>(cx);
    const FloorSurface surf = floorGrid[idx];
    const FloorSurfaceGroupRule& grp = rules.floorGroups[static_cast<size_t>(surf)];
    const size_t n = std::min(grp.layers.size(), kMaxSurfaceVariants);
    if (n == 0) {
        return out;
    }
    out.count = static_cast<uint8_t>(n);

    const float slope = forestGenClamp(slopeGrid[idx], 0.0f, 1.0f);
    const float wet = static_cast<float>(moistureGrid[idx]) * (1.0f / 255.0f);
    const float shade = static_cast<float>(shadeGrid[idx]) * (1.0f / 255.0f);
    const float sharp = std::max(1.0f, rules.surfaceBlendSharpness);

    std::array<float, kMaxSurfaceVariants> scores{};
    float maxScore = -1e9f;
    const uint64_t baseSeed = splitMix64(seed ^ kForestGenSaltSurface ^ (static_cast<uint64_t>(surf) << 16));
    for (size_t i = 0; i < n; ++i) {
        const uint64_t sI = splitMix64(baseSeed ^ (static_cast<uint64_t>(i + 1) * 0x9E3779B97F4A7C15ULL));
        const float nPatch = forestGenNoise(sI, static_cast<float>(cx), static_cast<float>(cy), grp.patchSpanM);
        const float nDetail = forestGenNoise(splitMix64(sI ^ kForestGenSaltVariant), static_cast<float>(cx),
                                             static_cast<float>(cy), grp.detailSpanM);
        const float phase = static_cast<float>(i) / static_cast<float>(std::max<size_t>(1, n - 1)) - 0.5f;
        const float envBias = phase * (slope * rules.surfaceSlopeWeight + wet * rules.surfaceWetWeight +
                                       shade * rules.surfaceShadeWeight);
        const float sc = nPatch * 0.72f + nDetail * 0.28f + envBias;
        scores[i] = sc;
        if (sc > maxScore) {
            maxScore = sc;
        }
    }

    float sumExp = 0.0f;
    std::array<float, kMaxSurfaceVariants> exps{};
    for (size_t i = 0; i < n; ++i) {
        exps[i] = std::exp((scores[i] - maxScore) * sharp);
        sumExp += exps[i];
    }
    int rem = 255;
    size_t bestIdx = 0;
    for (size_t i = 0; i < n; ++i) {
        const int wByte = static_cast<int>(std::lround((exps[i] / sumExp) * 255.0f));
        out.weights[i] = static_cast<uint8_t>(std::clamp(wByte, 0, 255));
        rem -= static_cast<int>(out.weights[i]);
        if (out.weights[i] > out.weights[bestIdx]) {
            bestIdx = i;
        }
    }
    const int fixed = std::clamp(static_cast<int>(out.weights[bestIdx]) + rem, 0, 255);
    out.weights[bestIdx] = static_cast<uint8_t>(fixed);
    return out;
}

ForestResult generateForest(const ForestMapInput& input, const ForestRules& rules) {
    using Clock = std::chrono::steady_clock;
    const auto tStart = Clock::now();

    ForestResult res{};
    res.width = input.width;
    res.height = input.height;
    res.seed = input.seed;
    const int w = input.width;
    const int h = input.height;
    if (w <= 0 || h <= 0) {
        return res;
    }

    const int chunkSize = std::max(16, rules.chunkSizeM);
    res.chunksX = (w + chunkSize - 1) / chunkSize;
    res.chunksY = (h + chunkSize - 1) / chunkSize;
    res.chunks.resize(static_cast<size_t>(res.chunksX) * static_cast<size_t>(res.chunksY));
    for (int cy = 0; cy < res.chunksY; ++cy) {
        for (int cx = 0; cx < res.chunksX; ++cx) {
            ForestChunk& ch = res.chunks[static_cast<size_t>(cy * res.chunksX + cx)];
            ch.cx = cx;
            ch.cy = cy;
            ch.version = 1;
        }
    }

    const size_t totalCells = static_cast<size_t>(w) * static_cast<size_t>(h);
    res.standGrid.assign(totalCells, StandKind::Clearing);
    res.floorGrid.assign(totalCells, FloorSurface::LitterDry);
    res.shadeGrid.assign(totalCells, 0);
    res.successionGrid.assign(totalCells, 128);
    res.moistureGrid.assign(totalCells, 128);
    res.slopeGrid.assign(totalCells, 0.0f);

    // =========================================================================
    // PASS 1: Site & Ecology Analysis (2 m distance fields + 4 m noise fields for < 50 ms on 1 km)
    // =========================================================================
    const auto tP1 = Clock::now();
    std::vector<uint8_t> pathClearMask(totalCells, 0);
    std::vector<uint8_t> footClearMask(totalCells, 0);

    const int dw = (w + 1) / 2;
    const int dh = (h + 1) / 2;
    const size_t dTotal = static_cast<size_t>(dw) * static_cast<size_t>(dh);
    std::vector<uint8_t> fresh2m(dTotal, 0);
    std::vector<uint8_t> brack2m(dTotal, 0);
    std::vector<uint8_t> path2m(dTotal, 0);
    std::vector<uint8_t> foot2m(dTotal, 0);

    const bool hasBrack = !input.brackishMask.empty();
    const bool hasPath = !input.pathMask.empty();
    const bool hasFoot = !input.footprintMask.empty();

    for (int y = 0; y < h; ++y) {
        const size_t row = static_cast<size_t>(y) * static_cast<size_t>(w);
        const size_t dRow = static_cast<size_t>(y / 2) * static_cast<size_t>(dw);
        for (int x = 0; x < w; ++x) {
            const size_t i = row + static_cast<size_t>(x);
            const size_t di = dRow + static_cast<size_t>(x / 2);
            const TerrainKind tk = input.terrain[i];
            const bool isWater = (tk == TerrainKind::Water || tk == TerrainKind::ShallowWater);
            const bool isBrackish = (hasBrack && input.brackishMask[i] != 0);
            if (isWater) {
                if (isBrackish) {
                    brack2m[di] = 1;
                } else {
                    fresh2m[di] = 1;
                }
            } else if (isBrackish && (tk == TerrainKind::Marsh || tk == TerrainKind::Mud)) {
                brack2m[di] = 1;
            }
            if (hasPath && input.pathMask[i] != 0) {
                pathClearMask[i] = 1;
                path2m[di] = 1;
            }
            if (hasFoot && input.footprintMask[i] != 0) {
                footClearMask[i] = 1;
                foot2m[di] = 1;
            }
        }
    }

    // Distance fields on 2 m grid: each unit = 0.2 m (so tenths of metre = 2 * val).
    std::vector<uint16_t> distFresh2m, distBrack2m, distPath2m, distFoot2m;
    forestGenDistanceField(dw, dh, fresh2m, distFresh2m);
    forestGenDistanceField(dw, dh, brack2m, distBrack2m);
    forestGenDistanceField(dw, dh, path2m, distPath2m);
    forestGenDistanceField(dw, dh, foot2m, distFoot2m);

    auto distFreshM = [&](int x, int y) -> float {
        return static_cast<float>(distFresh2m[static_cast<size_t>(y / 2) * static_cast<size_t>(dw) +
                                              static_cast<size_t>(x / 2)]) * 0.2f;
    };
    auto distBrackM = [&](int x, int y) -> float {
        return static_cast<float>(distBrack2m[static_cast<size_t>(y / 2) * static_cast<size_t>(dw) +
                                              static_cast<size_t>(x / 2)]) * 0.2f;
    };
    auto distAnyWaterM = [&](int x, int y) -> float {
        const size_t di = static_cast<size_t>(y / 2) * static_cast<size_t>(dw) + static_cast<size_t>(x / 2);
        return static_cast<float>(std::min(distFresh2m[di], distBrack2m[di])) * 0.2f;
    };
    auto distPathM = [&](int x, int y) -> float {
        const size_t i = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
        if (pathClearMask[i] != 0) return 0.0f;
        const size_t di = static_cast<size_t>(y / 2) * static_cast<size_t>(dw) + static_cast<size_t>(x / 2);
        return std::max(0.5f, static_cast<float>(distPath2m[di]) * 0.2f);
    };
    auto distFootM = [&](int x, int y) -> float {
        const size_t i = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
        if (footClearMask[i] != 0) return 0.0f;
        const size_t di = static_cast<size_t>(y / 2) * static_cast<size_t>(dw) + static_cast<size_t>(x / 2);
        return std::max(0.5f, static_cast<float>(distFoot2m[di]) * 0.2f);
    };

    // Precompute low-frequency noise fields (wavelengths 22..78 m) on a 4 m grid (16x faster, smooth bilinear).
    const uint64_t clearSeed = splitMix64(input.seed ^ kForestGenSaltClear);
    const uint64_t succSeed = splitMix64(input.seed ^ kForestGenSaltSucc);
    const uint64_t bambooSeed = splitMix64(input.seed ^ kForestGenSaltBamboo);
    const int nw = (w + 3) / 4 + 1;
    const int nh = (h + 3) / 4 + 1;
    const size_t nTotal = static_cast<size_t>(nw) * static_cast<size_t>(nh);
    std::vector<float> clear4m(nTotal, 0.0f);
    std::vector<float> succ4m(nTotal, 0.0f);
    std::vector<float> bamboo4m(nTotal, 0.0f);
    for (int ny = 0; ny < nh; ++ny) {
        const float fy = static_cast<float>(ny * 4);
        const size_t nRow = static_cast<size_t>(ny) * static_cast<size_t>(nw);
        for (int nx = 0; nx < nw; ++nx) {
            const float fx = static_cast<float>(nx * 4);
            const size_t ni = nRow + static_cast<size_t>(nx);
            clear4m[ni] = forestGenFbm2(clearSeed, fx, fy, rules.clearingSpanM, rules.clearingDetailSpanM);
            succ4m[ni] = forestGenFbm2(succSeed, fx, fy, rules.successionSpanM, rules.successionDetailSpanM);
            bamboo4m[ni] = forestGenNoise(bambooSeed, fx, fy, rules.bambooSpanM);
        }
    }

    auto sample4m = [&](const std::vector<float>& grid, int x, int y) -> float {
        const int gx = x >> 2;
        const int gy = y >> 2;
        const float tx = static_cast<float>(x & 3) * 0.25f;
        const float ty = static_cast<float>(y & 3) * 0.25f;
        const size_t r0 = static_cast<size_t>(gy) * static_cast<size_t>(nw) + static_cast<size_t>(gx);
        const size_t r1 = r0 + static_cast<size_t>(nw);
        const float top = grid[r0] + (grid[r0 + 1] - grid[r0]) * tx;
        const float bot = grid[r1] + (grid[r1 + 1] - grid[r1]) * tx;
        return top + (bot - top) * ty;
    };

    // Calibrate clearing openShare directly from clear4m.
    std::vector<float> clearSamples = clear4m;
    float clearCutoff = rules.clearingOpenShare;
    if (!clearSamples.empty()) {
        const size_t kth = static_cast<size_t>(forestGenClamp(rules.clearingOpenShare, 0.02f, 0.95f) *
                                               static_cast<float>(clearSamples.size() - 1));
        std::nth_element(clearSamples.begin(), clearSamples.begin() + static_cast<std::ptrdiff_t>(kth),
                         clearSamples.end());
        clearCutoff = clearSamples[kth];
    }
    const float edgeBand = (rules.edgeWidthM / std::max(12.0f, rules.clearingSpanM)) * 0.48f;

    std::vector<float> aspectWarmthGrid(totalCells, 0.0f);
    std::vector<uint8_t> edgeStrengthGrid(totalCells, 0);
    const bool hasRunoff = !input.runoff.empty();
    const bool hasCover = !input.cover.empty();
    const bool hasFert = !input.fertility.empty();
    const float invCoastDist = 1.0f / std::max(2.0f, rules.coastMaxWaterDistM);
    const float invTableDepth = 1.0f / std::max(1.0f, rules.waterTableMoistureM);
    const float invEdgeBand = 1.0f / std::max(0.001f, edgeBand);

    for (int y = 0; y < h; ++y) {
        const int ym = (y > 0) ? (y - 1) : 0;
        const int yp = (y + 1 < h) ? (y + 1) : (h - 1);
        const float invDy = 1.0f / static_cast<float>(std::max(1, yp - ym));
        const size_t row = static_cast<size_t>(y) * static_cast<size_t>(w);
        const size_t rowM = static_cast<size_t>(ym) * static_cast<size_t>(w);
        const size_t rowP = static_cast<size_t>(yp) * static_cast<size_t>(w);
        for (int x = 0; x < w; ++x) {
            const int xm = (x > 0) ? (x - 1) : 0;
            const int xp = (x + 1 < w) ? (x + 1) : (w - 1);
            const float invDx = 1.0f / static_cast<float>(std::max(1, xp - xm));
            const size_t idx = row + static_cast<size_t>(x);

            const float dzdx = (input.elevation[row + static_cast<size_t>(xp)] -
                                input.elevation[row + static_cast<size_t>(xm)]) * invDx;
            const float dzdy = (input.elevation[rowP + static_cast<size_t>(x)] -
                                input.elevation[rowM + static_cast<size_t>(x)]) * invDy;
            const float grade = std::sqrt(dzdx * dzdx + dzdy * dzdy);
            res.slopeGrid[idx] = grade;

            float warmth = 0.0f;
            if (grade > 0.01f) {
                const float invG = 1.0f / grade;
                const float dotSun = (-dzdx * invG) * rules.sunnyDirX + (-dzdy * invG) * rules.sunnyDirY;
                warmth = dotSun * std::min(1.0f, grade * 2.2f);
            }
            aspectWarmthGrid[idx] = warmth;

            const float alt = input.elevation[idx];
            const float runoffF = hasRunoff ? (static_cast<float>(input.runoff[idx]) * (1.0f / 255.0f)) : 0.45f;
            const float coverWet = hasCover ? (static_cast<float>(input.cover[idx].wet) * (1.0f / 255.0f)) : 0.35f;
            const float dWaterM = distAnyWaterM(x, y);
            const float waterProx = std::max(0.0f, 1.0f - dWaterM * invCoastDist);
            const float tableProx = std::max(0.0f, 1.0f - std::max(0.0f, alt) * invTableDepth);
            const float moisture = forestGenClamp(0.35f * runoffF + 0.30f * coverWet + 0.20f * waterProx +
                                                      0.15f * tableProx - warmth * rules.aspectMoistureGain,
                                                  0.0f, 1.0f);
            res.moistureGrid[idx] = forestGenToByte(moisture);

            const float succ = sample4m(succ4m, x, y);
            res.successionGrid[idx] = forestGenToByte(succ);

            const float dBrackM = distBrackM(x, y);
            const float dFreshM = distFreshM(x, y);
            const TerrainKind tk = input.terrain[idx];
            const float fert = hasFert ? input.fertility[idx] : 1.0f;
            // A planned clearing leans the field down until it is open all over; planned jungle leans it up.
            const float clearVal = sample4m(clear4m, x, y) - (input.open.empty() ? 0.0f : 0.01f * static_cast<float>(input.open[idx]));
            const float bambooVal = sample4m(bamboo4m, x, y);

            StandKind sk = StandKind::PrimaryRainforest;
            float edgeVal = 0.0f;

            if (dBrackM <= rules.mangroveMaxBrackishDistM && alt <= rules.mangroveMaxAltM &&
                (tk == TerrainKind::Marsh || tk == TerrainKind::Mud || tk == TerrainKind::ShallowWater ||
                 (tk == TerrainKind::Sand && dBrackM <= 4.0f) ||
                 (tk == TerrainKind::Soil && dBrackM <= 3.0f && moisture >= 0.55f))) {
                sk = StandKind::MangroveSwamp;
            } else if (alt >= rules.pineRidgeMinAltM &&
                       (grade >= rules.pineRidgeMinGrade || (hasCover && input.cover[idx].bareRock > 95)) &&
                       warmth >= rules.pineRidgeMinAspectWarmth) {
                sk = StandKind::RangePineRidge;
            } else if (alt >= rules.cloudForestMinAltM) {
                sk = StandKind::CloudForest;
            } else if (tk == TerrainKind::Sand && alt <= rules.coastMaxAltM &&
                       dWaterM <= rules.coastMaxWaterDistM) {
                sk = StandKind::PalmCoast;
            } else if ((dFreshM <= rules.riverMaxFreshDistM && alt <= rules.cloudForestMinAltM) ||
                       tk == TerrainKind::Marsh || tk == TerrainKind::Mud) {
                sk = StandKind::RiverGallery;
                if (dFreshM <= 4.0f) {
                    edgeVal = 0.7f;
                }
            } else if (clearVal < clearCutoff) {
                sk = StandKind::Clearing;
            } else if (clearVal < clearCutoff + edgeBand) {
                sk = StandKind::ForestEdge;
                edgeVal = 1.0f - (clearVal - clearCutoff) * invEdgeBand;
            } else if (bambooVal >= rules.bambooThreshold && moisture >= rules.bambooMinMoisture &&
                       fert >= rules.bambooMinFertility && alt <= rules.bambooMaxAltM &&
                       grade <= rules.bambooMaxGrade) {
                sk = StandKind::BambooGrove;
            } else if (succ >= rules.oldGrowthThreshold) {
                sk = StandKind::OldGrowthEmergent;
            } else if (succ >= rules.matureThreshold) {
                sk = StandKind::PrimaryRainforest;
            } else {
                sk = StandKind::SecondaryRegrowth;
            }

            const float dPathM = distPathM(x, y);
            if (dPathM > rules.pathTreeClearanceM && dPathM < rules.pathTreeClearanceM + 4.0f &&
                (sk == StandKind::PrimaryRainforest || sk == StandKind::OldGrowthEmergent)) {
                edgeVal = std::max(edgeVal, 0.75f);
            }

            res.standGrid[idx] = sk;
            edgeStrengthGrid[idx] = forestGenToByte(edgeVal);
            ++res.stats.cellsByStand[static_cast<size_t>(sk)];
        }
    }
    const auto tP2 = Clock::now();
    res.stats.passMs[0] = std::chrono::duration<double, std::milli>(tP2 - tP1).count();

    // =========================================================================
    // PASS 2: Treefall Gaps (Stump + Giant Fallen Trunk + Deadfall + Gap Mask)
    // =========================================================================
    Rng rngGaps(splitMix64(input.seed ^ kForestGenStreamGaps), kForestGenStreamGaps);
    std::vector<uint8_t> gapMask(totalCells, 0);
    std::vector<uint8_t> gapLogMask(totalCells, 0);
    ForestGenOccGrid logOcc;
    logOcc.init(w, h, 2.0f);
    ForestGenOccGrid stumpOcc;
    stumpOcc.init(w, h, 2.0f);

    const int stepM = rules.gapGridStepM;
    for (int gy = stepM / 2; gy < h - stepM / 2; gy += stepM) {
        for (int gx = stepM / 2; gx < w - stepM / 2; gx += stepM) {
            const int cx = std::clamp(gx + static_cast<int>(rngGaps.range(-stepM * 0.35f, stepM * 0.35f)), 4, w - 5);
            const int cy = std::clamp(gy + static_cast<int>(rngGaps.range(-stepM * 0.35f, stepM * 0.35f)), 4, h - 5);
            const size_t idx = static_cast<size_t>(cy) * static_cast<size_t>(w) + static_cast<size_t>(cx);
            const StandKind sk = res.standGrid[idx];

            float chance = 0.0f;
            if (sk == StandKind::OldGrowthEmergent) {
                chance = rules.gapChanceOldGrowth;
            } else if (sk == StandKind::PrimaryRainforest) {
                chance = rules.gapChanceMature;
            } else if (sk == StandKind::CloudForest) {
                chance = rules.gapChanceCloudForest;
            } else {
                continue;
            }
            if (rngGaps.unit() >= chance) {
                continue;
            }

            if (forestGenTerrainSolid(input.terrain[idx]) || res.slopeGrid[idx] > rules.fallenLogMaxGrade) {
                continue;
            }
            const float dPathM = distPathM(cx, cy);
            const float dFootM = distFootM(cx, cy);
            const float dWaterM = distAnyWaterM(cx, cy);
            if (dPathM < rules.gapMinPathClearanceM || dFootM < rules.gapMinPathClearanceM ||
                dWaterM < rules.gapMinWaterClearanceM) {
                continue;
            }

            const float radiusM = rngGaps.range(rules.gapMinRadiusM, rules.gapMaxRadiusM);
            const float fallYawDeg = rngGaps.range(0.0f, 360.0f);
            const float logLen = rngGaps.range(rules.gapLogLengthMinM, rules.gapLogLengthMaxM);
            const float rad = fallYawDeg * kForestGenDegToRad;
            const float dirX = std::cos(rad);
            const float dirY = std::sin(rad);

            // Check that the entire fallen trunk stays off paths, footprints, water, and rock.
            bool trunkClear = true;
            const float stumpX = static_cast<float>(cx) + 0.5f - dirX * (logLen * 0.36f);
            const float stumpY = static_cast<float>(cy) + 0.5f - dirY * (logLen * 0.36f);
            const float logMidX = stumpX + dirX * (logLen * 0.52f);
            const float logMidY = stumpY + dirY * (logLen * 0.52f);
            for (int s = 0; s <= 8; ++s) {
                const float frac = static_cast<float>(s) / 8.0f;
                const int sx = static_cast<int>(stumpX + dirX * (logLen * frac));
                const int sy = static_cast<int>(stumpY + dirY * (logLen * frac));
                if (sx < 2 || sy < 2 || sx >= w - 2 || sy >= h - 2) {
                    trunkClear = false;
                    break;
                }
                const size_t sIdx = static_cast<size_t>(sy) * static_cast<size_t>(w) + static_cast<size_t>(sx);
                if (forestGenTerrainSolid(input.terrain[sIdx]) ||
                    distPathM(sx, sy) < rules.pathPropClearanceM + 1.0f ||
                    distFootM(sx, sy) < rules.footprintPropClearanceM + 1.0f) {
                    trunkClear = false;
                    break;
                }
            }
            if (!trunkClear) {
                continue;
            }

            TreefallGap gap{};
            gap.x = static_cast<float>(cx) + 0.5f;
            gap.y = static_cast<float>(cy) + 0.5f;
            gap.z = forestGenSampleHeight(input, gap.x, gap.y);
            gap.radiusM = radiusM;
            gap.fallYawDeg = fallYawDeg;
            gap.logLengthM = logLen;
            gap.stand = sk;
            res.gaps.push_back(gap);

            // Stamp light flush disc into gapMask.
            const int rInt = static_cast<int>(std::ceil(radiusM));
            const int y0 = std::max(0, cy - rInt);
            const int y1 = std::min(h - 1, cy + rInt);
            const int x0 = std::max(0, cx - rInt);
            const int x1 = std::min(w - 1, cx + rInt);
            for (int yy = y0; yy <= y1; ++yy) {
                const float dy = (static_cast<float>(yy) + 0.5f) - gap.y;
                const size_t rRow = static_cast<size_t>(yy) * static_cast<size_t>(w);
                for (int xx = x0; xx <= x1; ++xx) {
                    const float dx = (static_cast<float>(xx) + 0.5f) - gap.x;
                    const float d = std::sqrt(dx * dx + dy * dy);
                    if (d < radiusM) {
                        const uint8_t flush = forestGenToByte(1.0f - d / radiusM);
                        uint8_t& dst = gapMask[rRow + static_cast<size_t>(xx)];
                        if (flush > dst) {
                            dst = flush;
                        }
                    }
                }
            }

            // Stamp fallen trunk corridor into gapLogMask & occupancy grids so no trees sprout inside the log.
            const int samples = static_cast<int>(std::ceil(logLen)) + 2;
            for (int s = 0; s <= samples; ++s) {
                const float dist = (static_cast<float>(s) / static_cast<float>(samples)) * logLen;
                const float px = stumpX + dirX * dist;
                const float py = stumpY + dirY * dist;
                logOcc.markDisc(px, py, 2.2f);
                const int ix = std::clamp(static_cast<int>(px), 0, w - 1);
                const int iy = std::clamp(static_cast<int>(py), 0, h - 1);
                for (int oy = -1; oy <= 1; ++oy) {
                    for (int ox = -1; ox <= 1; ++ox) {
                        const int nx = std::clamp(ix + ox, 0, w - 1);
                        const int ny = std::clamp(iy + oy, 0, h - 1);
                        gapLogMask[static_cast<size_t>(ny) * static_cast<size_t>(w) + static_cast<size_t>(nx)] = 1;
                    }
                }
            }

            const uint8_t wetByte = res.moistureGrid[idx];
            const uint8_t mossByte = static_cast<uint8_t>(std::min<int>(255, static_cast<int>(wetByte) + 45));
            const uint8_t weatherByte = static_cast<uint8_t>(145 + rngGaps.below(90));

            // 1. Uprooted stump at base of treefall
            if (!rules.stumpKinds.empty()) {
                const uint16_t stKind = rules.stumpKinds.back();  // Forest_HollowStump_A or stump variant
                const PropMeta& sm = rules.propCatalog[stKind];
                const float stScale = rngGaps.range(0.95f, 1.30f);
                ForestPiece st{};
                st.kind = stKind;
                st.group = PropGroup::TreeStump;
                st.attach = AttachMode::Ground;
                st.parentTree = -1;
                st.flags = static_cast<uint8_t>(rngGaps.below(2));
                st.moss = mossByte;
                st.wet = wetByte;
                st.weather = weatherByte;
                st.tint = static_cast<uint8_t>(105 + rngGaps.below(45));
                st.x = stumpX;
                st.y = stumpY;
                st.z = forestGenGroundedZ(input, stumpX, stumpY, sm.sizeX * stScale * 0.45f,
                                          sm.sizeY * stScale * 0.45f, fallYawDeg, sm.sizeZ * stScale,
                                          rules.stumpSinkFrac);
                st.yawDeg = fallYawDeg;
                st.leanDeg = rngGaps.range(4.0f, 14.0f);
                st.sx = stScale;
                st.sy = stScale;
                st.sz = stScale;
                forestGenEmitPiece(res, rules, st);
                stumpOcc.markDisc(stumpX, stumpY, 2.0f);
            }

            // 2. Giant fallen trunk + log-top fungi/moss
            if (!rules.fallenLogKinds.empty()) {
                const uint16_t lgKind = rules.fallenLogKinds[static_cast<size_t>(rngGaps.below(
                    static_cast<uint32_t>(std::min<size_t>(2, rules.fallenLogKinds.size()))))];
                const float lgScale = rngGaps.range(rules.gapLogScaleMin, rules.gapLogScaleMax);
                forestGenEmitLogWithToppers(res, input, rules, logMidX, logMidY, fallYawDeg, lgScale, logLen,
                                            lgKind, mossByte, wetByte, weatherByte, rngGaps);
            }

            // 3. Shattered deadfall branches around crown impact zone
            if (!rules.branchKinds.empty()) {
                const int bCount = rules.gapDeadfallMin +
                                   static_cast<int>(rngGaps.below(
                                       static_cast<uint32_t>(std::max(1, rules.gapDeadfallMax - rules.gapDeadfallMin + 1))));
                const float impactX = stumpX + dirX * (logLen * 0.88f);
                const float impactY = stumpY + dirY * (logLen * 0.88f);
                for (int b = 0; b < bCount; ++b) {
                    const float ang = rngGaps.range(0.0f, 360.0f) * kForestGenDegToRad;
                    const float radOff = rngGaps.range(0.8f, 3.4f);
                    const float bx = forestGenClamp(impactX + std::cos(ang) * radOff, 1.0f, static_cast<float>(w - 2));
                    const float by = forestGenClamp(impactY + std::sin(ang) * radOff, 1.0f, static_cast<float>(h - 2));
                    const size_t bIdx = static_cast<size_t>(static_cast<int>(by)) * static_cast<size_t>(w) +
                                        static_cast<size_t>(static_cast<int>(bx));
                    if (forestGenTerrainSolid(input.terrain[bIdx]) ||
                        distPathM(static_cast<int>(bx), static_cast<int>(by)) < rules.pathPropClearanceM ||
                        distFootM(static_cast<int>(bx), static_cast<int>(by)) < rules.footprintPropClearanceM) {
                        continue;
                    }
                    const uint16_t bk = forestGenPickKind(rules.branchKinds, rngGaps);
                    const PropMeta& bm = rules.propCatalog[bk];
                    const float sc = rngGaps.range(rules.branchScaleMin, rules.branchScaleMax);
                    const float byaw = rngGaps.range(0.0f, 360.0f);
                    ForestPiece bp{};
                    bp.kind = bk;
                    bp.group = PropGroup::DeadfallBranch;
                    bp.attach = AttachMode::Ground;
                    bp.parentTree = -1;
                    bp.flags = static_cast<uint8_t>(rngGaps.below(2));
                    bp.moss = mossByte;
                    bp.wet = wetByte;
                    bp.weather = weatherByte;
                    bp.tint = static_cast<uint8_t>(100 + rngGaps.below(56));
                    bp.x = bx;
                    bp.y = by;
                    bp.z = forestGenGroundedZ(input, bx, by, bm.sizeX * sc * 0.4f, bm.sizeY * sc * 0.4f,
                                              byaw, bm.sizeZ * sc, rules.branchSinkFrac);
                    bp.yawDeg = byaw;
                    bp.leanDeg = rngGaps.range(-4.0f, 4.0f);
                    bp.sx = sc;
                    bp.sy = sc;
                    bp.sz = sc;
                    forestGenEmitPiece(res, rules, bp);
                }
            }
        }
    }
    res.stats.totalGaps = res.gaps.size();
    const auto tP3 = Clock::now();
    res.stats.passMs[1] = std::chrono::duration<double, std::milli>(tP3 - tP2).count();

    // =========================================================================
    // PASS 3: Stratified Trees (Emergent -> Canopy -> SubCanopy) + Shade Grid
    // =========================================================================
    const int sw = (w + 1) / 2;
    const int sh = (h + 1) / 2;
    std::vector<float> shade2m(static_cast<size_t>(sw) * static_cast<size_t>(sh), 0.0f);
    std::vector<uint8_t> cellOccupied(totalCells, 0);
    std::vector<uint8_t> nearBigTree(totalCells, 0);

    ForestGenOccGrid emergentOcc;
    emergentOcc.init(w, h, 2.0f);
    ForestGenOccGrid treeOcc;
    treeOcc.init(w, h, 1.0f);

    // Count walkable plantable cells for maxMapTreeShare cap.
    size_t plantableCells = 0;
    for (size_t i = 0; i < totalCells; ++i) {
        if (forestGenTerrainPlantable(input.terrain[i], true)) {
            ++plantableCells;
        }
    }
    const size_t maxAllowedTrees = static_cast<size_t>(
        std::max(1.0, static_cast<double>(plantableCells) * static_cast<double>(rules.maxMapTreeShare)));
    res.simPlants.reserve((plantableCells * 3) / 4);
    for (auto& ch : res.chunks) {
        ch.pieces.reserve(256);
    }

    auto canPlaceTreeAt = [&](int x, int y, bool allowMangrove) -> bool {
        const size_t idx = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
        if (cellOccupied[idx] != 0 || gapLogMask[idx] != 0 || pathClearMask[idx] != 0 || footClearMask[idx] != 0) {
            return false;
        }
        if (!forestGenTerrainPlantable(input.terrain[idx], allowMangrove)) {
            return false;
        }
        const float dPathM = distPathM(x, y);
        const float dFootM = distFootM(x, y);
        if (dPathM < rules.pathTreeClearanceM || dFootM < rules.footprintTreeClearanceM) {
            return false;
        }
        // Exact 1 m ring clearance so 2 m distance quantization never lets a tree touch a path/footprint edge.
        if (dPathM < 4.0f || dFootM < 4.0f) {
            for (int oy = -1; oy <= 1; ++oy) {
                const int ny = std::clamp(y + oy, 0, h - 1);
                const size_t nRow = static_cast<size_t>(ny) * static_cast<size_t>(w);
                for (int ox = -1; ox <= 1; ++ox) {
                    const int nx = std::clamp(x + ox, 0, w - 1);
                    if (pathClearMask[nRow + static_cast<size_t>(nx)] != 0 ||
                        footClearMask[nRow + static_cast<size_t>(nx)] != 0) {
                        return false;
                    }
                }
            }
        }
        return true;
    };

    auto addPlantInstance = [&](int cx, int cy, uint16_t plantId, ForestLayer layer, StandKind sk,
                                float growth, float leanDeg, float scaleMul, Rng& rng, float crownMul = 1.0f,
                                float fixedYawDeg = -1.0f) -> int32_t {
        const size_t idx = static_cast<size_t>(cy) * static_cast<size_t>(w) + static_cast<size_t>(cx);
        const PlantSpec& sp = rules.plantSpecs[plantId];
        const float jx = rng.range(0.22f, 0.78f);
        const float jy = rng.range(0.22f, 0.78f);
        const float wx = static_cast<float>(cx) + jx;
        const float wy = static_cast<float>(cy) + jy;
        // Fast exact bilinear elevation without floor/clamp overhead on interior cells.
        float wz = input.elevation[idx];
        if (cx > 0 && cx + 1 < w && cy > 0 && cy + 1 < h) {
            const float fx = wx - 0.5f;
            const float fy = wy - 0.5f;
            const int x0 = (fx < static_cast<float>(cx)) ? (cx - 1) : cx;
            const int y0 = (fy < static_cast<float>(cy)) ? (cy - 1) : cy;
            const float tx = fx - static_cast<float>(x0);
            const float ty = fy - static_cast<float>(y0);
            const size_t r0 = static_cast<size_t>(y0) * static_cast<size_t>(w) + static_cast<size_t>(x0);
            const size_t r1 = r0 + static_cast<size_t>(w);
            const float top = input.elevation[r0] + (input.elevation[r0 + 1] - input.elevation[r0]) * tx;
            const float bot = input.elevation[r1] + (input.elevation[r1 + 1] - input.elevation[r1]) * tx;
            wz = top + (bot - top) * ty;
        } else {
            wz = forestGenSampleHeight(input, wx, wy);
        }

        SimPlantInstance inst{};
        inst.cellX = cx;
        inst.cellY = cy;
        inst.x = wx;
        inst.y = wy;
        inst.z = wz;
        inst.plantId = plantId;
        inst.layer = layer;
        inst.stand = sk;
        inst.growth = forestGenClamp(growth, 0.08f, 1.0f);
        const float grownFactor = 0.2f + 0.8f * inst.growth;
        inst.ageHours = static_cast<uint32_t>(sp.growDays * 24.0f * (0.4f + 1.6f * inst.growth));
        const float freeYaw = rng.range(0.0f, 360.0f);
        inst.yawDeg = fixedYawDeg >= 0.0f ? fixedYawDeg : freeYaw;
        inst.leanDeg = leanDeg;
        inst.scale = grownFactor * scaleMul;
        // Height grows freely, girth only up to trunkScaleMax: a 45 m giant still leaves its neighbour cells walkable.
        inst.trunkRadius = sp.trunkRadius * grownFactor * std::min(scaleMul, rules.trunkScaleMax);
        inst.trunkHeight = sp.trunkHeight * inst.scale;
        inst.crownRadius = sp.crownRadius * inst.scale * crownMul;
        inst.crownHeight = sp.crownHeight * inst.scale;
        inst.isTree = sp.isTree;

        const int32_t outIdx = static_cast<int32_t>(res.simPlants.size());
        res.simPlants.push_back(inst);
        cellOccupied[idx] = 1;
        ++res.stats.totalPlants;
        ++res.stats.plantsByLayer[static_cast<size_t>(layer)];
        if (sp.isTree) {
            ++res.stats.totalTrees;
            ++res.stats.treesByStand[static_cast<size_t>(sk)];
            treeOcc.markPoint(wx, wy);
        }
        return outIdx;
    };

    // 0 below the cloud belt, 1 at the tree line.
    auto mountainStunt = [&](float altM) -> float {
        return forestGenClamp((altM - rules.cloudForestMinAltM) /
                                  std::max(1.0f, rules.treeLineAltM - rules.cloudForestMinAltM), 0.0f, 1.0f);
    };
    // Trees thin out over the last metres below the tree line and stop above it.
    auto treeLineKeep = [&](float altM) -> float {
        return forestGenClamp((rules.treeLineAltM - altM) / std::max(0.5f, rules.treeLineFadeM), 0.0f, 1.0f);
    };

    // 3a. Emergent giants (Kapok) — coarse 4 m stride with jitter
    {
        Rng rngEm(splitMix64(input.seed ^ kForestGenStreamEmergent), kForestGenStreamEmergent);
        const int stride = 4;
        for (int by = 2; by < h - 2; by += stride) {
            for (int bx = 2; bx < w - 2; bx += stride) {
                if (res.stats.totalTrees >= maxAllowedTrees) {
                    break;
                }
                const int cx = std::min(w - 2, bx + static_cast<int>(rngEm.below(static_cast<uint32_t>(stride))));
                const int cy = std::min(h - 2, by + static_cast<int>(rngEm.below(static_cast<uint32_t>(stride))));
                if (!canPlaceTreeAt(cx, cy, false)) {
                    continue;
                }
                const size_t idx = static_cast<size_t>(cy) * static_cast<size_t>(w) + static_cast<size_t>(cx);
                if (gapMask[idx] > 40) {
                    continue;  // Keep treefall light gaps open above
                }
                const StandKind sk = res.standGrid[idx];
                const StandRule& sr = rules.stands[static_cast<size_t>(sk)];
                if (sr.emergentFactor <= 0.0f) {
                    continue;
                }
                const float fert = input.fertility.empty() ? 1.0f : input.fertility[idx];
                if (input.elevation[idx] > rules.treeLineAltM - rules.treeLineFadeM || fert < rules.emergentMinFertility || res.slopeGrid[idx] > rules.emergentMaxGrade) {
                    continue;
                }
                const float moist = static_cast<float>(res.moistureGrid[idx]) * (1.0f / 255.0f);
                const float chance = rules.emergentBaseChance * sr.emergentFactor *
                                     (1.0f + moist * rules.emergentMoistureBoost);
                if (rngEm.unit() >= chance) {
                    continue;
                }
                const float wx = static_cast<float>(cx) + 0.5f;
                const float wy = static_cast<float>(cy) + 0.5f;
                if (emergentOcc.anyWithin(wx, wy, rules.emergentMinSpacingM)) {
                    continue;
                }

                const float targetH = rngEm.range(rules.emergentHeightMinM, rules.emergentHeightMaxM);
                const PlantSpec& kSpec = rules.plantSpecs[rules.plantKapok];
                const float baseTotalH = std::max(1.0f, kSpec.trunkHeight + kSpec.crownHeight);
                const float scaleMul = targetH / baseTotalH;
                const float growth = rngEm.range(0.86f, 1.0f);
                const float lean = rngEm.range(-2.5f, 2.5f);
                addPlantInstance(cx, cy, rules.plantKapok, ForestLayer::Emergent, sk, growth, lean, scaleMul, rngEm,
                                 rngEm.range(rules.crownAspectMin, rules.crownAspectMax));
                emergentOcc.markPoint(wx, wy);
                forestGenStampShade(shade2m, sw, sh, wx, wy, rules.emergentShadeRadiusM, rules.emergentShadeStrength);

                // Mark root-zone cells around emergent giants for forest_roots_floor surface bias.
                for (int oy = -3; oy <= 3; ++oy) {
                    for (int ox = -3; ox <= 3; ++ox) {
                        if (ox * ox + oy * oy <= 10) {
                            const int nx = std::clamp(cx + ox, 0, w - 1);
                            const int ny = std::clamp(cy + oy, 0, h - 1);
                            nearBigTree[static_cast<size_t>(ny) * static_cast<size_t>(w) + static_cast<size_t>(nx)] = 1;
                        }
                    }
                }
            }
        }
    }

    // 3b. Main Canopy Trees
    {
        Rng rngCa(splitMix64(input.seed ^ kForestGenStreamCanopy), kForestGenStreamCanopy);
        for (int y = 1; y < h - 1; ++y) {
            for (int x = 1; x < w - 1; ++x) {
                if (res.stats.totalTrees >= maxAllowedTrees) {
                    break;
                }
                const size_t idx = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                const StandKind sk = res.standGrid[idx];
                const bool isMangroveStand = (sk == StandKind::MangroveSwamp);
                if (!canPlaceTreeAt(x, y, isMangroveStand)) {
                    continue;
                }
                if (gapMask[idx] > 70) {
                    continue;  // Canopy open in treefall gap
                }
                if (res.slopeGrid[idx] > rules.canopyMaxGrade) {
                    continue;
                }
                const StandRule& sr = rules.stands[static_cast<size_t>(sk)];
                const float moist = static_cast<float>(res.moistureGrid[idx]) * (1.0f / 255.0f);
                const float warmth = aspectWarmthGrid[idx];
                const float envMod = forestGenClamp(0.80f + 0.35f * moist + 0.15f * warmth * rules.aspectWarmthGain,
                                                    0.45f, 1.35f);
                if (rngCa.unit() >= sr.canopyChance * envMod * treeLineKeep(input.elevation[idx])) {
                    continue;
                }
                const float wx = static_cast<float>(x) + 0.5f;
                const float wy = static_cast<float>(y) + 0.5f;
                const float spacing = isMangroveStand ? (rules.canopyMinSpacingM * 0.78f) : rules.canopyMinSpacingM;
                if (treeOcc.anyWithin(wx, wy, spacing)) {
                    continue;
                }
                const float fert = input.fertility.empty() ? 1.0f : input.fertility[idx];
                const int pid = forestGenPickPlant(sr.canopyWeights, rules, fert, rngCa);
                if (pid < 0) {
                    continue;
                }
                const float succF = static_cast<float>(res.successionGrid[idx]) * (1.0f / 255.0f);
                const float growth = forestGenClamp(0.55f + 0.35f * succF + rngCa.range(-0.15f, 0.25f), 0.35f, 1.0f);
                float lean = rngCa.range(-3.5f, 3.5f);
                if (static_cast<uint16_t>(pid) == rules.plantPalm && sk == StandKind::PalmCoast) {
                    lean = rngCa.range(4.0f, 11.5f);  // Coastal palms lean characteristically
                } else if (static_cast<uint16_t>(pid) == rules.plantCloudLaurel) {
                    lean = rngCa.range(-8.0f, 8.0f);  // Gnarled wind-swept montane cloud laurel
                }
                // Real canopy heights: old stands grow taller, every species has its own share of the range, and
                // mountain trees get shorter and lean with the trade wind toward the tree line.
                const PlantSpec& cSpec = rules.plantSpecs[static_cast<size_t>(pid)];
                const float heightRoll = forestGenClamp(0.55f * succF + 0.45f * rngCa.unit(), 0.0f, 1.0f);
                float targetH = (rules.canopyHeightMinM + (rules.canopyHeightMaxM - rules.canopyHeightMinM) * heightRoll) *
                                cSpec.heightFactor;
                float yawFixed = -1.0f;
                const float stunt = mountainStunt(input.elevation[idx]);
                if (stunt > 0.0f) {
                    targetH *= 1.0f + (rules.cloudStuntAtLine - 1.0f) * stunt;
                    lean = rules.cloudWindLeanDeg * stunt * rngCa.range(0.6f, 1.3f);
                    // leanDeg tips the top toward (sin yaw, -cos yaw): aim that downwind, give or take.
                    yawFixed = std::atan2(rules.windDirX, -rules.windDirY) * kForestGenRadToDeg + rngCa.range(-16.0f, 16.0f);
                    yawFixed = yawFixed < 0.0f ? yawFixed + 360.0f : yawFixed;
                }
                const float scaleMul = targetH / std::max(1.0f, cSpec.trunkHeight + cSpec.crownHeight);
                addPlantInstance(x, y, static_cast<uint16_t>(pid), ForestLayer::Canopy, sk, growth, lean, scaleMul,
                                 rngCa, rngCa.range(rules.crownAspectMin, rules.crownAspectMax), yawFixed);
                forestGenStampShade(shade2m, sw, sh, wx, wy, rules.canopyShadeRadiusM, rules.canopyShadeStrength);

                if (static_cast<uint16_t>(pid) == rules.plantTeak && growth > 0.80f) {
                    for (int oy = -2; oy <= 2; ++oy) {
                        for (int ox = -2; ox <= 2; ++ox) {
                            if (ox * ox + oy * oy <= 5) {
                                const int nx = std::clamp(x + ox, 0, w - 1);
                                const int ny = std::clamp(y + oy, 0, h - 1);
                                nearBigTree[static_cast<size_t>(ny) * static_cast<size_t>(w) +
                                            static_cast<size_t>(nx)] = 1;
                            }
                        }
                    }
                }
            }
        }
    }

    // 3c. Sub-Canopy (Tree ferns, Bamboo groves, Young gap saplings)
    {
        Rng rngSub(splitMix64(input.seed ^ kForestGenStreamSubCanopy), kForestGenStreamSubCanopy);
        for (int y = 1; y < h - 1; ++y) {
            for (int x = 1; x < w - 1; ++x) {
                const size_t idx = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                const StandKind sk = res.standGrid[idx];
                const bool isMangroveStand = (sk == StandKind::MangroveSwamp);
                if (!canPlaceTreeAt(x, y, isMangroveStand)) {
                    continue;
                }
                if (res.slopeGrid[idx] > rules.subCanopyMaxGrade) {
                    continue;
                }
                const float fert = input.fertility.empty() ? 1.0f : input.fertility[idx];
                const float wx = static_cast<float>(x) + 0.5f;
                const float wy = static_cast<float>(y) + 0.5f;

                // Treefall gap sapling flush: young pioneer Cecropia sprouting in sunlight!
                if (gapMask[idx] > 90 && res.stats.totalTrees < maxAllowedTrees) {
                    const float flushChance = rules.gapSaplingFlushDensity * 0.24f *
                                              (static_cast<float>(gapMask[idx]) * (1.0f / 255.0f));
                    if (fert >= rules.plantSpecs[rules.plantCecropia].fertilityMin && rngSub.unit() < flushChance &&
                        !treeOcc.anyWithin(wx, wy, 1.8f)) {
                        const float g = rngSub.range(rules.gapSaplingGrowthMin, rules.gapSaplingGrowthMax);
                        addPlantInstance(x, y, rules.plantCecropia, ForestLayer::SubCanopy, sk, g,
                                         rngSub.range(-4.0f, 4.0f), rngSub.range(0.80f, 1.15f), rngSub);
                        continue;
                    }
                }

                const StandRule& sr = rules.stands[static_cast<size_t>(sk)];
                if (rngSub.unit() >= sr.subCanopyChance * treeLineKeep(input.elevation[idx])) {
                    continue;
                }
                const int pid = forestGenPickPlant(sr.subCanopyWeights, rules, fert, rngSub);
                if (pid < 0) {
                    continue;
                }
                const PlantSpec& sp = rules.plantSpecs[static_cast<size_t>(pid)];
                if (sp.isTree && res.stats.totalTrees >= maxAllowedTrees) {
                    continue;
                }
                const float spacing =
                    (sk == StandKind::BambooGrove && static_cast<uint16_t>(pid) == rules.plantBamboo)
                        ? rules.bambooMinSpacingM
                        : rules.subCanopyMinSpacingM;
                if (treeOcc.anyWithin(wx, wy, spacing)) {
                    continue;
                }
                const float growth = rngSub.range(0.45f, 1.0f);
                const float lean = (static_cast<uint16_t>(pid) == rules.plantBamboo) ? rngSub.range(-6.5f, 6.5f)
                                                                                     : rngSub.range(-4.0f, 4.0f);
                const float subTargetH = rngSub.range(rules.subCanopyHeightMinM, rules.subCanopyHeightMaxM) * sp.heightFactor *
                                         (1.0f + (rules.cloudStuntAtLine - 1.0f) * mountainStunt(input.elevation[idx]));
                addPlantInstance(x, y, static_cast<uint16_t>(pid), ForestLayer::SubCanopy, sk, growth, lean,
                                 subTargetH / std::max(1.0f, sp.trunkHeight + sp.crownHeight), rngSub,
                                 rngSub.range(rules.crownAspectMin, rules.crownAspectMax));
                forestGenStampShade(shade2m, sw, sh, wx, wy, rules.subCanopyShadeRadiusM, rules.subCanopyShadeStrength);
            }
        }
    }

    // Copy 2 m shade grid to 1 m res.shadeGrid (with light boost inside treefall gaps).
    for (int y = 0; y < h; ++y) {
        const int sy = std::min(sh - 1, y / 2);
        const size_t sRow = static_cast<size_t>(sy) * static_cast<size_t>(sw);
        const size_t row = static_cast<size_t>(y) * static_cast<size_t>(w);
        for (int x = 0; x < w; ++x) {
            const int sx = std::min(sw - 1, x / 2);
            const size_t idx = row + static_cast<size_t>(x);
            float shVal = shade2m[sRow + static_cast<size_t>(sx)];
            if (gapMask[idx] > 0) {
                shVal *= (1.0f - 0.85f * static_cast<float>(gapMask[idx]) * (1.0f / 255.0f));
            }
            res.shadeGrid[idx] = forestGenToByte(shVal);
        }
    }

    const auto tP4 = Clock::now();
    res.stats.passMs[2] = std::chrono::duration<double, std::milli>(tP4 - tP3).count();

    // =========================================================================
    // PASS 4: Understory & Ground Sim Plants
    // =========================================================================
    {
        Rng rngUs(splitMix64(input.seed ^ kForestGenStreamUnderstory), kForestGenStreamUnderstory);
        for (int y = 0; y < h; ++y) {
            const size_t row = static_cast<size_t>(y) * static_cast<size_t>(w);
            for (int x = 0; x < w; ++x) {
                const size_t idx = row + static_cast<size_t>(x);
                if (cellOccupied[idx] != 0 || gapLogMask[idx] != 0) {
                    continue;
                }
                // Keep roads/paths and building footprints strictly clear.
                if (pathClearMask[idx] != 0 || footClearMask[idx] != 0) {
                    continue;
                }
                const StandKind sk = res.standGrid[idx];
                const bool isWetStand = (sk == StandKind::MangroveSwamp || sk == StandKind::RiverGallery);
                if (!forestGenTerrainPlantable(input.terrain[idx], isWetStand)) {
                    continue;
                }
                if (res.slopeGrid[idx] > rules.maxShrubGrade) {
                    continue;
                }
                const float fert = input.fertility.empty() ? 1.0f : input.fertility[idx];
                const float shade = static_cast<float>(res.shadeGrid[idx]) * (1.0f / 255.0f);
                const float edgeF = static_cast<float>(edgeStrengthGrid[idx]) * (1.0f / 255.0f);
                const float gapF = static_cast<float>(gapMask[idx]) * (1.0f / 255.0f);
                const StandRule& sr = rules.stands[static_cast<size_t>(sk)];

                // Understory roll
                float usChance = sr.understoryChance;
                usChance *= (1.0f + edgeF * (rules.understoryEdgeBoost - 1.0f));
                usChance *= (1.0f + gapF * (rules.understoryGapBoost - 1.0f));
                if (shade > rules.deepShadeStart && gapF < 0.2f && edgeF < 0.35f) {
                    usChance *= rules.understoryDeepShadeFactor;
                }
                usChance *= std::min(1.0f, 0.35f + fert * 0.75f);
                if (rngUs.unit() < usChance) {
                    const float fernBoost = 1.0f + shade * (rules.groundFernShadeBoost - 1.0f);
                    const int pid = forestGenPickPlant(sr.understoryWeights, rules, fert, rngUs, 1.0f, 1.0f, fernBoost);
                    if (pid >= 0) {
                        const float g = gapF > 0.35f ? rngUs.range(0.25f, 0.75f) : rngUs.range(0.35f, 1.0f);
                        addPlantInstance(x, y, static_cast<uint16_t>(pid), ForestLayer::Understory, sk, g,
                                         rngUs.range(-5.0f, 5.0f), rngUs.range(0.80f, 1.22f), rngUs);
                        continue;
                    }
                }

                // Ground layer roll
                float grChance = sr.groundChance * std::min(1.0f, 0.40f + fert * 0.65f);
                if (rngUs.unit() < grChance) {
                    const float grassMult = std::max(0.08f, 1.0f - shade * rules.groundGrassShadeSuppression);
                    const float mossMult = 1.0f + shade * (rules.groundMossShadeBoost - 1.0f);
                    const float fernMult = 1.0f + shade * (rules.groundFernShadeBoost - 1.0f);
                    const int pid =
                        forestGenPickPlant(sr.groundWeights, rules, fert, rngUs, grassMult, mossMult, fernMult);
                    if (pid >= 0) {
                        addPlantInstance(x, y, static_cast<uint16_t>(pid), ForestLayer::Ground, sk,
                                         rngUs.range(0.35f, 1.0f), rngUs.range(-4.0f, 4.0f),
                                         rngUs.range(0.80f, 1.25f), rngUs);
                    }
                }
            }
        }
    }
    const auto tP5 = Clock::now();
    res.stats.passMs[3] = std::chrono::duration<double, std::milli>(tP5 - tP4).count();

    // =========================================================================
    // PASS 5: Cosmetic Dressing (5a: Tree-Anchored, 5b: Chunked Forest Floor)
    // =========================================================================
    // 5a. Tree-anchored props (buttress roots, mangrove stilts, epiphytes, bracket fungi, lianas, trunk moss)
    {
        Rng rngTd(splitMix64(input.seed ^ kForestGenStreamTreeDress), kForestGenStreamTreeDress);
        const size_t plantCount = res.simPlants.size();
        for (size_t pi = 0; pi < plantCount; ++pi) {
            const SimPlantInstance& tr = res.simPlants[pi];
            if (!tr.isTree || tr.growth < 0.45f) {
                continue;
            }
            const size_t idx = static_cast<size_t>(tr.cellY) * static_cast<size_t>(w) + static_cast<size_t>(tr.cellX);
            const float moist = static_cast<float>(res.moistureGrid[idx]) * (1.0f / 255.0f);
            const float succ = static_cast<float>(res.successionGrid[idx]) * (1.0f / 255.0f);
            const uint8_t wetB = res.moistureGrid[idx];
            const uint8_t mossB = forestGenToByte(
                forestGenClamp(moist * 0.75f + succ * 0.35f + (tr.stand == StandKind::CloudForest ? 0.30f : 0.0f),
                               0.0f, 1.0f));
            const uint8_t weatherB = static_cast<uint8_t>(90 + rngTd.below(120));
            const int32_t treeIdx = static_cast<int32_t>(pi);

            auto propSpotClear = [&](float wx, float wy) -> bool {
                const int ix = std::clamp(static_cast<int>(wx), 0, w - 1);
                const int iy = std::clamp(static_cast<int>(wy), 0, h - 1);
                const size_t pIdx = static_cast<size_t>(iy) * static_cast<size_t>(w) + static_cast<size_t>(ix);
                if (pathClearMask[pIdx] != 0 || footClearMask[pIdx] != 0) return false;
                return distPathM(ix, iy) >= rules.pathPropClearanceM &&
                       distFootM(ix, iy) >= rules.footprintPropClearanceM;
            };

            // Mangrove stilt arches + pneumatophores
            if (tr.plantId == rules.plantMangrove && !rules.mangroveKinds.empty()) {
                const int archN = rules.mangroveArchMin +
                                  static_cast<int>(rngTd.below(static_cast<uint32_t>(
                                      std::max(1, rules.mangroveArchMax - rules.mangroveArchMin + 1))));
                const float baseYaw = rngTd.range(0.0f, 360.0f);
                for (int k = 0; k < archN; ++k) {
                    const float yaw = baseYaw + (360.0f / static_cast<float>(archN)) * static_cast<float>(k) +
                                      rngTd.range(-18.0f, 18.0f);
                    const float rad = yaw * kForestGenDegToRad;
                    const float rx = forestGenClamp(tr.x + std::cos(rad) * (tr.trunkRadius * 1.45f), 1.0f,
                                                    static_cast<float>(w - 2));
                    const float ry = forestGenClamp(tr.y + std::sin(rad) * (tr.trunkRadius * 1.45f), 1.0f,
                                                    static_cast<float>(h - 2));
                    if (!propSpotClear(rx, ry)) continue;
                    const uint16_t mk = rules.mangroveKinds[static_cast<size_t>(rngTd.below(
                        static_cast<uint32_t>(std::max<size_t>(1, rules.mangroveKinds.size() - 1))))];
                    const PropMeta& mm = rules.propCatalog[mk];
                    const float sc = rngTd.range(rules.mangroveScaleMin, rules.mangroveScaleMax);
                    ForestPiece fp{};
                    fp.kind = mk;
                    fp.group = PropGroup::MangroveRoot;
                    fp.attach = AttachMode::TrunkBase;
                    fp.parentTree = treeIdx;
                    fp.flags = static_cast<uint8_t>(rngTd.below(2));
                    fp.moss = mossB;
                    fp.wet = wetB;
                    fp.weather = weatherB;
                    fp.tint = static_cast<uint8_t>(105 + rngTd.below(45));
                    fp.x = rx;
                    fp.y = ry;
                    fp.z = forestGenGroundedZ(input, rx, ry, mm.sizeX * sc * 0.35f, mm.sizeY * sc * 0.35f, yaw,
                                              mm.sizeZ * sc, rules.mangroveSinkFrac);
                    fp.yawDeg = yaw;
                    fp.leanDeg = rngTd.range(-6.0f, 6.0f);
                    fp.sx = sc;
                    fp.sy = sc;
                    fp.sz = sc;
                    forestGenEmitPiece(res, rules, fp);
                }
                const int pnN = rules.mangrovePneumMin +
                                static_cast<int>(rngTd.below(static_cast<uint32_t>(
                                    std::max(1, rules.mangrovePneumMax - rules.mangrovePneumMin + 1))));
                const uint16_t pnKind = rules.mangroveKinds.back();
                const PropMeta& pm = rules.propCatalog[pnKind];
                for (int k = 0; k < pnN; ++k) {
                    const float ang = rngTd.range(0.0f, 360.0f) * kForestGenDegToRad;
                    const float dist = rngTd.range(0.8f, 1.9f);
                    const float px = forestGenClamp(tr.x + std::cos(ang) * dist, 1.0f, static_cast<float>(w - 2));
                    const float py = forestGenClamp(tr.y + std::sin(ang) * dist, 1.0f, static_cast<float>(h - 2));
                    if (!propSpotClear(px, py)) continue;
                    const float sc = rngTd.range(0.75f, 1.25f);
                    ForestPiece fp{};
                    fp.kind = pnKind;
                    fp.group = PropGroup::MangroveRoot;
                    fp.attach = AttachMode::TrunkBase;
                    fp.parentTree = treeIdx;
                    fp.flags = static_cast<uint8_t>(rngTd.below(2));
                    fp.moss = mossB;
                    fp.wet = wetB;
                    fp.weather = weatherB;
                    fp.tint = static_cast<uint8_t>(110 + rngTd.below(40));
                    fp.x = px;
                    fp.y = py;
                    fp.z = forestGenSampleHeight(input, px, py) - pm.sizeZ * sc * rules.mangroveSinkFrac;
                    fp.yawDeg = rngTd.range(0.0f, 360.0f);
                    fp.sx = sc;
                    fp.sy = sc;
                    fp.sz = sc;
                    forestGenEmitPiece(res, rules, fp);
                }
            }

            // Buttress roots on Emergent Kapok and mature Teak/Oak/CloudLaurel
            if ((tr.layer == ForestLayer::Emergent ||
                 ((tr.plantId == rules.plantTeak || tr.plantId == rules.plantCloudLaurel) && tr.growth > 0.72f &&
                  rngTd.unit() < rules.buttressCanopyChance)) &&
                !rules.buttressKinds.empty()) {
                const bool isEm = (tr.layer == ForestLayer::Emergent);
                const int bMin = isEm ? rules.buttressEmergentMin : rules.buttressCanopyMin;
                const int bMax = isEm ? rules.buttressEmergentMax : rules.buttressCanopyMax;
                const int bN = bMin + static_cast<int>(rngTd.below(static_cast<uint32_t>(std::max(1, bMax - bMin + 1))));
                const float baseYaw = rngTd.range(0.0f, 360.0f);
                for (int k = 0; k < bN; ++k) {
                    const float yaw = baseYaw + (360.0f / static_cast<float>(bN)) * static_cast<float>(k) +
                                      rngTd.range(-16.0f, 16.0f);
                    const float rad = yaw * kForestGenDegToRad;
                    const float rx = forestGenClamp(tr.x + std::cos(rad) * (tr.trunkRadius * 1.15f), 1.0f,
                                                    static_cast<float>(w - 2));
                    const float ry = forestGenClamp(tr.y + std::sin(rad) * (tr.trunkRadius * 1.15f), 1.0f,
                                                    static_cast<float>(h - 2));
                    if (!propSpotClear(rx, ry)) {
                        continue;
                    }
                    const uint16_t bk = isEm && (k % 2 == 0)
                                            ? rules.buttressKinds.back()  // Forest_ButtressFlange_A
                                            : forestGenPickKind(rules.buttressKinds, rngTd);
                    const PropMeta& bm = rules.propCatalog[bk];
                    const float sc = rngTd.range(rules.buttressScaleMin, rules.buttressScaleMax) * (isEm ? 1.15f : 0.85f);
                    ForestPiece fp{};
                    fp.kind = bk;
                    fp.group = PropGroup::ButtressRoot;
                    fp.attach = AttachMode::TrunkBase;
                    fp.parentTree = treeIdx;
                    fp.flags = static_cast<uint8_t>(rngTd.below(2));
                    fp.moss = mossB;
                    fp.wet = wetB;
                    fp.weather = weatherB;
                    fp.tint = static_cast<uint8_t>(105 + rngTd.below(45));
                    fp.x = rx;
                    fp.y = ry;
                    fp.z = forestGenGroundedZ(input, rx, ry, bm.sizeX * sc * 0.35f, bm.sizeY * sc * 0.35f, yaw,
                                              bm.sizeZ * sc, rules.buttressSinkFrac);
                    fp.yawDeg = yaw;
                    fp.leanDeg = 0.0f;
                    fp.sx = sc;
                    fp.sy = sc;
                    fp.sz = sc;
                    forestGenEmitPiece(res, rules, fp);
                }
            }

            // Skip bark attachments on thin bamboo culms and palms
            if (tr.plantId == rules.plantBamboo || tr.plantId == rules.plantPalm) {
                continue;
            }

            // Trunk moss at damp trunk bases
            if (moist >= 0.30f && !rules.trunkMossKinds.empty()) {
                const float tmChance =
                    rules.trunkMossBaseChance * (tr.stand == StandKind::CloudForest ? rules.trunkMossCloudBoost : 1.0f);
                if (rngTd.unit() < tmChance) {
                    const float ang = rngTd.range(0.0f, 360.0f) * kForestGenDegToRad;
                    const float mx = tr.x + std::cos(ang) * (tr.trunkRadius * 0.95f);
                    const float my = tr.y + std::sin(ang) * (tr.trunkRadius * 0.95f);
                    const uint16_t mk = forestGenPickKind(rules.trunkMossKinds, rngTd);
                    const PropMeta& mm = rules.propCatalog[mk];
                    const float sc = rngTd.range(rules.trunkMossScaleMin, rules.trunkMossScaleMax);
                    ForestPiece fp{};
                    fp.kind = mk;
                    fp.group = PropGroup::TrunkMoss;
                    fp.attach = AttachMode::TrunkBase;
                    fp.parentTree = treeIdx;
                    fp.flags = static_cast<uint8_t>(rngTd.below(2));
                    fp.moss = 235;
                    fp.wet = wetB;
                    fp.weather = weatherB;
                    fp.tint = static_cast<uint8_t>(110 + rngTd.below(40));
                    fp.x = mx;
                    fp.y = my;
                    fp.z = forestGenSampleHeight(input, mx, my) - mm.sizeZ * sc * rules.trunkMossSinkFrac;
                    fp.yawDeg = ang * kForestGenRadToDeg;
                    fp.sx = sc;
                    fp.sy = sc;
                    fp.sz = sc;
                    forestGenEmitPiece(res, rules, fp);
                }
            }

            // Epiphytes (bromeliads, bird's-nest ferns, orchids, money plant) on trunk upper half
            if (moist >= rules.epiphyteMinMoisture && tr.trunkHeight >= 1.8f && !rules.epiphyteKinds.empty()) {
                int epiCount = 0;
                if (tr.layer == ForestLayer::Emergent) {
                    epiCount = rules.epiphyteEmergentMin +
                               static_cast<int>(rngTd.below(static_cast<uint32_t>(
                                   std::max(1, rules.epiphyteEmergentMax - rules.epiphyteEmergentMin + 1))));
                } else {
                    const float c = rules.epiphyteCanopyChance *
                                    (tr.stand == StandKind::CloudForest ? rules.epiphyteCloudBoost : 1.0f) *
                                    (0.65f + 0.65f * succ);
                    if (rngTd.unit() < c) {
                        epiCount = 1 + (tr.stand == StandKind::CloudForest ? static_cast<int>(rngTd.below(2)) : 0);
                    }
                }
                for (int e = 0; e < epiCount; ++e) {
                    const float angDeg = rngTd.range(0.0f, 360.0f);
                    const float ang = angDeg * kForestGenDegToRad;
                    const float hFrac = rngTd.range(rules.epiphyteHeightFracMin, rules.epiphyteHeightFracMax);
                    const float ez = tr.z + tr.trunkHeight * hFrac;
                    const float sc = rngTd.range(rules.epiphyteScaleMin, rules.epiphyteScaleMax);
                    ForestPiece fp{};
                    fp.kind = forestGenPickKind(rules.epiphyteKinds, rngTd);
                    fp.group = PropGroup::Epiphyte;
                    fp.attach = AttachMode::TrunkSide;
                    fp.parentTree = treeIdx;
                    fp.flags = static_cast<uint8_t>(rngTd.below(2));
                    fp.moss = mossB;
                    fp.wet = wetB;
                    fp.weather = weatherB;
                    fp.tint = static_cast<uint8_t>(105 + rngTd.below(50));
                    fp.x = tr.x + std::cos(ang) * (tr.trunkRadius * 0.90f);
                    fp.y = tr.y + std::sin(ang) * (tr.trunkRadius * 0.90f);
                    fp.z = ez;
                    fp.yawDeg = angDeg;
                    fp.leanDeg = rngTd.range(8.0f, 22.0f);
                    fp.sx = sc;
                    fp.sy = sc;
                    fp.sz = sc;
                    forestGenEmitPiece(res, rules, fp);
                }
            }

            // Bracket fungi & cloud-forest lichen on damp trunks
            if (moist >= rules.fungiMinMoisture && tr.trunkHeight >= 1.5f && !rules.fungiKinds.empty()) {
                const float fc = rules.fungiTrunkChance *
                                 (tr.stand == StandKind::CloudForest ? rules.fungiCloudLichenBoost : 1.0f) *
                                 (0.65f + 0.65f * succ);
                if (rngTd.unit() < fc) {
                    const float angDeg = rngTd.range(0.0f, 360.0f);
                    const float ang = angDeg * kForestGenDegToRad;
                    const float hFrac = rngTd.range(rules.fungiHeightFracMin, rules.fungiHeightFracMax);
                    const uint16_t fk = (tr.stand == StandKind::CloudForest && rngTd.below(2) == 0)
                                            ? rules.fungiKinds.back()  // Forest_LichenCrust_A
                                            : forestGenPickKind(rules.fungiKinds, rngTd);
                    const float sc = rngTd.range(rules.fungiScaleMin, rules.fungiScaleMax);
                    ForestPiece fp{};
                    fp.kind = fk;
                    fp.group = PropGroup::BracketFungi;
                    fp.attach = AttachMode::TrunkSide;
                    fp.parentTree = treeIdx;
                    fp.flags = static_cast<uint8_t>(rngTd.below(2));
                    fp.moss = mossB;
                    fp.wet = wetB;
                    fp.weather = weatherB;
                    fp.tint = static_cast<uint8_t>(110 + rngTd.below(45));
                    fp.x = tr.x + std::cos(ang) * (tr.trunkRadius * 0.92f);
                    fp.y = tr.y + std::sin(ang) * (tr.trunkRadius * 0.92f);
                    fp.z = tr.z + tr.trunkHeight * hFrac;
                    fp.yawDeg = angDeg;
                    fp.leanDeg = 0.0f;
                    fp.sx = sc;
                    fp.sy = sc;
                    fp.sz = sc;
                    forestGenEmitPiece(res, rules, fp);
                }
            }

            // Lianas & climbing/hanging vines (not on dry pine ridges)
            if (moist >= rules.lianaMinMoisture && tr.stand != StandKind::RangePineRidge &&
                tr.trunkHeight >= 2.2f && !rules.lianaKinds.empty()) {
                const bool isEdge = (tr.stand == StandKind::ForestEdge || edgeStrengthGrid[idx] > 120);
                // Climbing vine up trunk
                const float climbC = isEdge ? rules.lianaEdgeChance : rules.lianaCanopyClimbChance;
                if (rngTd.unit() < climbC) {
                    const float angDeg = rngTd.range(0.0f, 360.0f);
                    const float ang = angDeg * kForestGenDegToRad;
                    const size_t climbPool = std::min<size_t>(4, rules.lianaKinds.size());
                    const uint16_t vk = rules.lianaKinds[static_cast<size_t>(rngTd.below(static_cast<uint32_t>(climbPool)))];
                    const float sc = rngTd.range(rules.lianaScaleMin, rules.lianaScaleMax);
                    ForestPiece fp{};
                    fp.kind = vk;
                    fp.group = PropGroup::LianaVine;
                    fp.attach = AttachMode::TrunkSide;
                    fp.parentTree = treeIdx;
                    fp.flags = static_cast<uint8_t>(rngTd.below(2));
                    fp.moss = mossB;
                    fp.wet = wetB;
                    fp.weather = weatherB;
                    fp.tint = static_cast<uint8_t>(100 + rngTd.below(50));
                    fp.x = tr.x + std::cos(ang) * (tr.trunkRadius * 0.95f);
                    fp.y = tr.y + std::sin(ang) * (tr.trunkRadius * 0.95f);
                    fp.z = tr.z + tr.trunkHeight * rngTd.range(0.18f, 0.55f);
                    fp.yawDeg = angDeg;
                    fp.sx = sc;
                    fp.sy = sc;
                    fp.sz = sc;
                    forestGenEmitPiece(res, rules, fp);
                }
                // Hanging lianas from emergent & big canopy crowns
                int hangCount = 0;
                if (tr.layer == ForestLayer::Emergent) {
                    hangCount = rules.lianaEmergentMin +
                                static_cast<int>(rngTd.below(static_cast<uint32_t>(
                                    std::max(1, rules.lianaEmergentMax - rules.lianaEmergentMin + 1))));
                } else if (rngTd.unit() < rules.lianaCanopyHangChance * (0.7f + 0.6f * succ)) {
                    hangCount = 1;
                }
                for (int hIdx = 0; hIdx < hangCount; ++hIdx) {
                    const float angDeg = rngTd.range(0.0f, 360.0f);
                    const float ang = angDeg * kForestGenDegToRad;
                    const float dist = tr.crownRadius * rngTd.range(0.32f, 0.68f);
                    const float hx = forestGenClamp(tr.x + std::cos(ang) * dist, 1.0f, static_cast<float>(w - 2));
                    const float hy = forestGenClamp(tr.y + std::sin(ang) * dist, 1.0f, static_cast<float>(h - 2));
                    if (!propSpotClear(hx, hy)) {
                        continue;
                    }
                    const uint16_t hk = (rules.lianaKinds.size() >= 6 && rngTd.below(3) == 0)
                                            ? rules.lianaKinds[5]  // Forest_LianaLoop_A
                                            : rules.lianaKinds[std::min<size_t>(4, rules.lianaKinds.size() - 1)];
                    const PropMeta& hm = rules.propCatalog[hk];
                    const float canopyZ = tr.z + tr.trunkHeight + tr.crownHeight * 0.12f;
                    const float groundAtH = forestGenSampleHeight(input, hx, hy);
                    const float clearance = canopyZ - groundAtH;
                    if (clearance < 1.8f) {
                        continue;
                    }
                    const float desiredLen = std::min(clearance - 0.35f, hm.sizeZ * rngTd.range(0.75f, 1.35f));
                    const float zScale = desiredLen / std::max(0.5f, hm.sizeZ);
                    ForestPiece fp{};
                    fp.kind = hk;
                    fp.group = PropGroup::LianaVine;
                    fp.attach = AttachMode::CanopyHang;
                    fp.parentTree = treeIdx;
                    fp.flags = static_cast<uint8_t>(rngTd.below(2));
                    fp.moss = mossB;
                    fp.wet = wetB;
                    fp.weather = weatherB;
                    fp.tint = static_cast<uint8_t>(95 + rngTd.below(55));
                    fp.x = hx;
                    fp.y = hy;
                    fp.z = canopyZ - desiredLen;  // bottom of hanging vine sits cleanly above ground, top inside crown
                    fp.yawDeg = angDeg;
                    fp.sx = rngTd.range(0.85f, 1.25f);
                    fp.sy = fp.sx;
                    fp.sz = zScale;
                    forestGenEmitPiece(res, rules, fp);
                }
            }
        }
    }

    // 5b. Chunked floor dressing (own RNG stream per 32 m chunk, matching TerrainDress)
    {
        ForestGenOccGrid boulderOcc;
        boulderOcc.init(w, h, 2.0f);
        std::vector<uint8_t> smallPropCell(totalCells, 0);

        for (int cy = 0; cy < res.chunksY; ++cy) {
            const int y0 = cy * chunkSize;
            const int y1 = std::min(h, y0 + chunkSize);
            for (int cx = 0; cx < res.chunksX; ++cx) {
                const int x0 = cx * chunkSize;
                const int x1 = std::min(w, x0 + chunkSize);
                const uint64_t chunkKey = (static_cast<uint64_t>(cy) << 16) ^ static_cast<uint64_t>(cx);
                Rng rngC(splitMix64(input.seed ^ kForestGenStreamFloorDress ^ splitMix64(chunkKey)),
                         kForestGenStreamFloorDress);

                for (int y = y0; y < y1; ++y) {
                    const size_t row = static_cast<size_t>(y) * static_cast<size_t>(w);
                    for (int x = x0; x < x1; ++x) {
                        const size_t idx = row + static_cast<size_t>(x);
                        if (forestGenTerrainSolid(input.terrain[idx]) || input.terrain[idx] == TerrainKind::ShallowWater) {
                            continue;
                        }
                        if (gapLogMask[idx] != 0) {
                            continue;
                        }
                        const float dPathM = distPathM(x, y);
                        const float dFootM = distFootM(x, y);
                        if (dPathM < rules.pathPropClearanceM || dFootM < rules.footprintPropClearanceM) {
                            continue;
                        }
                        const float grade = res.slopeGrid[idx];
                        if (grade > rules.maxPropGrade) {
                            continue;
                        }

                        const StandKind sk = res.standGrid[idx];
                        const float shade = static_cast<float>(res.shadeGrid[idx]) * (1.0f / 255.0f);
                        const float moist = static_cast<float>(res.moistureGrid[idx]) * (1.0f / 255.0f);
                        const float succ = static_cast<float>(res.successionGrid[idx]) * (1.0f / 255.0f);
                        const float edgeF = static_cast<float>(edgeStrengthGrid[idx]) * (1.0f / 255.0f);
                        const uint8_t wetB = res.moistureGrid[idx];
                        const uint8_t mossB = forestGenToByte(forestGenClamp(moist * 0.65f + shade * 0.45f, 0.0f, 1.0f));
                        const uint8_t weatherB = static_cast<uint8_t>(100 + rngC.below(110));

                        const float px = static_cast<float>(x) + rngC.range(0.18f, 0.82f);
                        const float py = static_cast<float>(y) + rngC.range(0.18f, 0.82f);
                        const bool inForest = (sk != StandKind::Clearing && sk != StandKind::PalmCoast);
                        const bool isOldGrowth = (sk == StandKind::OldGrowthEmergent);

                        // 1. Fallen log (interior forest only, off paths, spaced cleanly)
                        if (inForest && sk != StandKind::MangroveSwamp && grade <= rules.fallenLogMaxGrade &&
                            dPathM >= rules.pathPropClearanceM + 1.5f && dFootM >= rules.footprintPropClearanceM + 1.5f &&
                            !rules.fallenLogKinds.empty()) {
                            const float lc =
                                rules.fallenLogChance * (isOldGrowth ? rules.fallenLogOldGrowthBoost : 1.0f);
                            if (rngC.unit() < lc && !treeOcc.anyWithin(px, py, 2.0f) &&
                                !logOcc.anyWithin(px, py, rules.minLogSpacingM)) {
                                const uint16_t lk = forestGenPickKind(rules.fallenLogKinds, rngC);
                                const float sc = rngC.range(rules.fallenLogScaleMin, rules.fallenLogScaleMax);
                                const float yaw = rngC.range(0.0f, 360.0f);
                                forestGenEmitLogWithToppers(res, input, rules, px, py, yaw, sc, 0.0f, lk, mossB, wetB,
                                                            weatherB, rngC);
                                logOcc.markDisc(px, py, 2.5f);
                                continue;
                            }
                        }

                        // 2. Tree stump
                        if (inForest && sk != StandKind::MangroveSwamp && grade <= rules.stumpMaxGrade &&
                            dPathM >= rules.pathPropClearanceM + 1.0f && dFootM >= rules.footprintPropClearanceM + 1.0f &&
                            !rules.stumpKinds.empty()) {
                            const float scChance =
                                rules.stumpChance * (isOldGrowth ? rules.stumpOldGrowthBoost : 1.0f);
                            if (rngC.unit() < scChance && !treeOcc.anyWithin(px, py, 1.6f) &&
                                !stumpOcc.anyWithin(px, py, rules.minStumpSpacingM)) {
                                const uint16_t stk = forestGenPickKind(rules.stumpKinds, rngC);
                                const PropMeta& sm = rules.propCatalog[stk];
                                const float sc = rngC.range(rules.stumpScaleMin, rules.stumpScaleMax);
                                const float yaw = rngC.range(0.0f, 360.0f);
                                ForestPiece fp{};
                                fp.kind = stk;
                                fp.group = PropGroup::TreeStump;
                                fp.attach = AttachMode::Ground;
                                fp.parentTree = -1;
                                fp.flags = static_cast<uint8_t>(rngC.below(2));
                                fp.moss = mossB;
                                fp.wet = wetB;
                                fp.weather = weatherB;
                                fp.tint = static_cast<uint8_t>(105 + rngC.below(45));
                                fp.x = px;
                                fp.y = py;
                                fp.z = forestGenGroundedZ(input, px, py, sm.sizeX * sc * 0.42f, sm.sizeY * sc * 0.42f,
                                                          yaw, sm.sizeZ * sc, rules.stumpSinkFrac);
                                fp.yawDeg = yaw;
                                fp.sx = sc;
                                fp.sy = sc;
                                fp.sz = sc;
                                forestGenEmitPiece(res, rules, fp);
                                stumpOcc.markPoint(px, py);
                                continue;
                            }
                        }

                        // 3. Canopy rock (mossy boulders tucked under forest shade or on range slopes)
                        if (inForest && grade <= rules.rockMaxGrade &&
                            dPathM >= rules.pathPropClearanceM + 1.0f && dFootM >= rules.footprintPropClearanceM + 1.0f &&
                            !rules.rockKinds.empty()) {
                            const float rc = rules.rockChance * (grade > 0.20f ? rules.rockSlopeBoost : 1.0f) *
                                             (sk == StandKind::RangePineRidge || sk == StandKind::CloudForest ? 1.6f : 1.0f);
                            if (rngC.unit() < rc && !treeOcc.anyWithin(px, py, 1.5f) &&
                                !boulderOcc.anyWithin(px, py, rules.minBoulderSpacingM)) {
                                const uint16_t rk = forestGenPickKind(rules.rockKinds, rngC);
                                const PropMeta& rm = rules.propCatalog[rk];
                                const float sc = rngC.range(rules.rockScaleMin, rules.rockScaleMax);
                                const float yaw = rngC.range(0.0f, 360.0f);
                                ForestPiece fp{};
                                fp.kind = rk;
                                fp.group = PropGroup::CanopyRock;
                                fp.attach = AttachMode::Ground;
                                fp.parentTree = -1;
                                fp.flags = static_cast<uint8_t>(rngC.below(2));
                                fp.moss = mossB;
                                fp.wet = wetB;
                                fp.weather = weatherB;
                                fp.tint = static_cast<uint8_t>(95 + rngC.below(60));
                                fp.x = px;
                                fp.y = py;
                                fp.z = forestGenGroundedZ(input, px, py, rm.sizeX * sc * 0.45f, rm.sizeY * sc * 0.45f,
                                                          yaw, rm.sizeZ * sc, rules.rockSinkFrac);
                                fp.yawDeg = yaw;
                                fp.leanDeg = rngC.range(-3.0f, 3.0f);
                                fp.sx = sc;
                                fp.sy = sc;
                                fp.sz = sc;
                                forestGenEmitPiece(res, rules, fp);
                                boulderOcc.markPoint(px, py);
                                continue;
                            }
                        }

                        // Avoid stacking small floor props on top of each other (O(1) cell check)
                        if (smallPropCell[idx] != 0) {
                            continue;
                        }

                        // 4. Bamboo culm deadfall inside bamboo groves
                        if (sk == StandKind::BambooGrove && grade <= rules.bambooDebrisMaxGrade &&
                            !rules.bambooDebrisKinds.empty() && rngC.unit() < rules.bambooDebrisChance) {
                            const uint16_t bk = forestGenPickKind(rules.bambooDebrisKinds, rngC);
                            const PropMeta& bm = rules.propCatalog[bk];
                            const float sc = rngC.range(rules.bambooDebrisScaleMin, rules.bambooDebrisScaleMax);
                            const float yaw = rngC.range(0.0f, 360.0f);
                            ForestPiece fp{};
                            fp.kind = bk;
                            fp.group = PropGroup::BambooDebris;
                            fp.attach = AttachMode::Ground;
                            fp.parentTree = -1;
                            fp.flags = static_cast<uint8_t>(rngC.below(2));
                            fp.moss = mossB;
                            fp.wet = wetB;
                            fp.weather = weatherB;
                            fp.tint = static_cast<uint8_t>(110 + rngC.below(40));
                            fp.x = px;
                            fp.y = py;
                            fp.z = forestGenGroundedZ(input, px, py, bm.sizeX * sc * 0.4f, bm.sizeY * sc * 0.4f, yaw,
                                                      bm.sizeZ * sc, rules.bambooDebrisSinkFrac);
                            fp.yawDeg = yaw;
                            fp.sx = sc;
                            fp.sy = sc;
                            fp.sz = sc;
                            forestGenEmitPiece(res, rules, fp);
                            smallPropCell[idx] = 1;
                            continue;
                        }

                        // 5. Coastal driftwood & beach roots (PalmCoast & RiverGallery)
                        if ((sk == StandKind::PalmCoast || sk == StandKind::RiverGallery) &&
                            grade <= rules.coastalDriftMaxGrade && !rules.coastalDriftKinds.empty() &&
                            rngC.unit() < rules.coastalDriftChance) {
                            const uint16_t dk = forestGenPickKind(rules.coastalDriftKinds, rngC);
                            const PropMeta& dm = rules.propCatalog[dk];
                            const float sc = rngC.range(rules.coastalDriftScaleMin, rules.coastalDriftScaleMax);
                            const float yaw = rngC.range(0.0f, 360.0f);
                            ForestPiece fp{};
                            fp.kind = dk;
                            fp.group = PropGroup::CoastalDrift;
                            fp.attach = AttachMode::Ground;
                            fp.parentTree = -1;
                            fp.flags = static_cast<uint8_t>(rngC.below(2));
                            fp.moss = mossB;
                            fp.wet = wetB;
                            fp.weather = weatherB;
                            fp.tint = static_cast<uint8_t>(115 + rngC.below(45));
                            fp.x = px;
                            fp.y = py;
                            fp.z = forestGenGroundedZ(input, px, py, dm.sizeX * sc * 0.4f, dm.sizeY * sc * 0.4f, yaw,
                                                      dm.sizeZ * sc, rules.coastalDriftSinkFrac);
                            fp.yawDeg = yaw;
                            fp.sx = sc;
                            fp.sy = sc;
                            fp.sz = sc;
                            forestGenEmitPiece(res, rules, fp);
                            smallPropCell[idx] = 1;
                            continue;
                        }

                        // 6. Leaf litter decals & 3D leaf piles (walkable, low profile <= 0.15 m)
                        if ((inForest || edgeF > 0.25f) && grade <= rules.litterMaxGrade &&
                            !rules.litterKinds.empty() && rngC.unit() < rules.litterChance * (0.65f + 0.70f * shade)) {
                            const uint16_t lk = forestGenPickKind(rules.litterKinds, rngC);
                            const PropMeta& lm = rules.propCatalog[lk];
                            const float sc = rngC.range(rules.litterScaleMin, rules.litterScaleMax);
                            const float yaw = rngC.range(0.0f, 360.0f);
                            ForestPiece fp{};
                            fp.kind = lk;
                            fp.group = PropGroup::LeafLitterDecal;
                            fp.attach = AttachMode::Ground;
                            fp.parentTree = -1;
                            fp.flags = static_cast<uint8_t>(rngC.below(2));
                            fp.moss = mossB;
                            fp.wet = wetB;
                            fp.weather = weatherB;
                            fp.tint = static_cast<uint8_t>(100 + rngC.below(56));
                            fp.x = px;
                            fp.y = py;
                            fp.z = forestGenSampleHeight(input, px, py) - lm.sizeZ * sc * rules.litterSinkFrac;
                            fp.yawDeg = yaw;
                            fp.sx = sc;
                            fp.sy = sc;
                            fp.sz = std::min(sc, rules.maxClearingPropHeightM / std::max(0.02f, lm.sizeZ));
                            forestGenEmitPiece(res, rules, fp);
                            smallPropCell[idx] = 1;
                            continue;
                        }

                        // 7. Floor moss pillows under shade / cloud-forest
                        if (inForest && shade >= rules.trunkMossMinShade && !rules.trunkMossKinds.empty()) {
                            const float mc = rules.trunkMossFloorChance *
                                             (sk == StandKind::CloudForest ? rules.trunkMossCloudBoost : 1.0f);
                            if (rngC.unit() < mc) {
                                const uint16_t mk = forestGenPickKind(rules.trunkMossKinds, rngC);
                                const PropMeta& mm = rules.propCatalog[mk];
                                const float sc = rngC.range(rules.trunkMossScaleMin, rules.trunkMossScaleMax);
                                const float yaw = rngC.range(0.0f, 360.0f);
                                ForestPiece fp{};
                                fp.kind = mk;
                                fp.group = PropGroup::TrunkMoss;
                                fp.attach = AttachMode::Ground;
                                fp.parentTree = -1;
                                fp.flags = static_cast<uint8_t>(rngC.below(2));
                                fp.moss = 230;
                                fp.wet = wetB;
                                fp.weather = weatherB;
                                fp.tint = static_cast<uint8_t>(105 + rngC.below(45));
                                fp.x = px;
                                fp.y = py;
                                fp.z = forestGenSampleHeight(input, px, py) - mm.sizeZ * sc * rules.trunkMossSinkFrac;
                                fp.yawDeg = yaw;
                                fp.sx = sc;
                                fp.sy = sc;
                                fp.sz = sc;
                                forestGenEmitPiece(res, rules, fp);
                                smallPropCell[idx] = 1;
                                continue;
                            }
                        }

                        // 8. Deadfall branches & twigs
                        if (inForest && grade <= rules.branchMaxGrade && !rules.branchKinds.empty() &&
                            rngC.unit() < rules.branchChance * (0.65f + 0.70f * succ)) {
                            const uint16_t bk = forestGenPickKind(rules.branchKinds, rngC);
                            const PropMeta& bm = rules.propCatalog[bk];
                            const float sc = rngC.range(rules.branchScaleMin, rules.branchScaleMax);
                            const float yaw = rngC.range(0.0f, 360.0f);
                            ForestPiece fp{};
                            fp.kind = bk;
                            fp.group = PropGroup::DeadfallBranch;
                            fp.attach = AttachMode::Ground;
                            fp.parentTree = -1;
                            fp.flags = static_cast<uint8_t>(rngC.below(2));
                            fp.moss = mossB;
                            fp.wet = wetB;
                            fp.weather = weatherB;
                            fp.tint = static_cast<uint8_t>(100 + rngC.below(56));
                            fp.x = px;
                            fp.y = py;
                            fp.z = forestGenGroundedZ(input, px, py, bm.sizeX * sc * 0.4f, bm.sizeY * sc * 0.4f, yaw,
                                                      bm.sizeZ * sc, rules.branchSinkFrac);
                            fp.yawDeg = yaw;
                            fp.sx = sc;
                            fp.sy = sc;
                            fp.sz = sc;
                            forestGenEmitPiece(res, rules, fp);
                            smallPropCell[idx] = 1;
                            continue;
                        }

                        // 9. Cosmetic understory fern/ginger/taro accents (denser on forest edges & shade)
                        if (inForest && sk != StandKind::RangePineRidge && sk != StandKind::MangroveSwamp && grade <= rules.accentMaxGrade &&
                            !rules.accentKinds.empty()) {
                            const float ac =
                                rules.accentChance * (1.0f + edgeF * (rules.accentEdgeBoost - 1.0f)) *
                                (0.6f + 0.6f * moist);
                            if (rngC.unit() < ac) {
                                const uint16_t ak = forestGenPickKind(rules.accentKinds, rngC);
                                const PropMeta& am = rules.propCatalog[ak];
                                const float sc = rngC.range(rules.accentScaleMin, rules.accentScaleMax);
                                const float yaw = rngC.range(0.0f, 360.0f);
                                ForestPiece fp{};
                                fp.kind = ak;
                                fp.group = PropGroup::UnderstoryAccent;
                                fp.attach = AttachMode::Ground;
                                fp.parentTree = -1;
                                fp.flags = static_cast<uint8_t>(rngC.below(2));
                                fp.moss = mossB;
                                fp.wet = wetB;
                                fp.weather = weatherB;
                                fp.tint = static_cast<uint8_t>(105 + rngC.below(45));
                                fp.x = px;
                                fp.y = py;
                                fp.z = forestGenSampleHeight(input, px, py) - am.sizeZ * sc * rules.accentSinkFrac;
                                fp.yawDeg = yaw;
                                fp.sx = sc;
                                fp.sy = sc;
                                fp.sz = sc;
                                forestGenEmitPiece(res, rules, fp);
                                smallPropCell[idx] = 1;
                            }
                        }
                    }
                }
            }
        }
    }
    const auto tP6 = Clock::now();
    res.stats.passMs[4] = std::chrono::duration<double, std::milli>(tP6 - tP5).count();

    // =========================================================================
    // PASS 6: Forest Floor Surface Classification
    // =========================================================================
    for (size_t i = 0; i < totalCells; ++i) {
        const StandKind sk = res.standGrid[i];
        FloorSurface fs = rules.stands[static_cast<size_t>(sk)].floorSurface;
        const float moist = static_cast<float>(res.moistureGrid[i]) * (1.0f / 255.0f);
        const float shade = static_cast<float>(res.shadeGrid[i]) * (1.0f / 255.0f);
        if (sk == StandKind::RangePineRidge) {
            fs = FloorSurface::PineNeedles;
        } else if (sk == StandKind::MangroveSwamp || input.terrain[i] == TerrainKind::Mud ||
                   input.terrain[i] == TerrainKind::Marsh) {
            fs = FloorSurface::MudSwamp;
        } else if (nearBigTree[i] != 0 && sk != StandKind::Clearing && sk != StandKind::PalmCoast) {
            fs = FloorSurface::RootsFloor;
        } else if (sk == StandKind::CloudForest || (moist > 0.68f && shade > 0.50f)) {
            fs = FloorSurface::MossFloor;
        } else if (shade > 0.35f && moist > 0.48f) {
            fs = FloorSurface::LitterWet;
        } else if (sk == StandKind::PrimaryRainforest || sk == StandKind::OldGrowthEmergent ||
                   sk == StandKind::SecondaryRegrowth || sk == StandKind::ForestEdge ||
                   sk == StandKind::BambooGrove) {
            fs = moist > 0.54f ? FloorSurface::LitterWet : FloorSurface::LitterDry;
        }
        res.floorGrid[i] = fs;
    }

    const auto tEnd = Clock::now();
    res.stats.passMs[5] = std::chrono::duration<double, std::milli>(tEnd - tP6).count();
    res.stats.totalMs = std::chrono::duration<double, std::milli>(tEnd - tStart).count();
    res.stats.treeShare = plantableCells > 0
                              ? static_cast<float>(res.stats.totalTrees) / static_cast<float>(plantableCells)
                              : 0.0f;

    return res;
}

ForestMapInput makeScenarioMap(const std::string& scenario, int width, int height, uint64_t seed) {
    ForestMapInput m{};
    m.width = width;
    m.height = height;
    m.seed = seed;
    m.biome = "TropicalRainforest";
    const size_t total = static_cast<size_t>(width) * static_cast<size_t>(height);
    m.terrain.assign(total, TerrainKind::Soil);
    m.elevation.assign(total, 4.0f);
    m.runoff.assign(total, 120);
    m.fertility.assign(total, 1.0f);
    m.cover.assign(total, ForestCover{0, 0, 90, 120, 100, 110});
    m.brackishMask.assign(total, 0);
    m.pathMask.assign(total, 0);
    m.footprintMask.assign(total, 0);

    const uint64_t s1 = splitMix64(seed ^ 0x11112222ULL);
    const uint64_t s2 = splitMix64(seed ^ 0x33334444ULL);
    const uint64_t sSoil = splitMix64(seed ^ 0x736F696CULL);

    for (int y = 0; y < height; ++y) {
        const float fy = static_cast<float>(y) / static_cast<float>(std::max(1, height - 1));
        for (int x = 0; x < width; ++x) {
            const float fx = static_cast<float>(x) / static_cast<float>(std::max(1, width - 1));
            const size_t idx = static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x);
            const float nHill = forestGenFbm2(s1, static_cast<float>(x), static_cast<float>(y), 48.0f, 16.0f);
            const float nWet = forestGenNoise(s2, static_cast<float>(x), static_cast<float>(y), 32.0f);
            const float nSoil = forestGenNoise(sSoil, static_cast<float>(x), static_cast<float>(y), 40.0f);
            float fert = nSoil < 0.22f ? 0.7f : (nSoil > 0.62f ? 1.4f : 1.0f);

            if (scenario == "mangrove_coast") {
                // Smooth continuous rise from shoreline (0 m) across mangrove mudflat / palm beach into inland jungle.
                const float coastLine = 0.24f + 0.07f * std::sin(fx * 6.28f) + (nHill - 0.5f) * 0.10f;
                const float dCoast = fy - coastLine;
                const float inlandBlend = forestGenClamp((dCoast - 0.16f) / 0.18f, 0.0f, 1.0f);
                const float smoothInland = inlandBlend * inlandBlend * (3.0f - 2.0f * inlandBlend);
                if (dCoast < 0.0f) {
                    m.elevation[idx] = dCoast * 5.0f;
                    m.terrain[idx] = (dCoast > -0.09f) ? TerrainKind::ShallowWater : TerrainKind::Water;
                    m.brackishMask[idx] = 1;
                    m.fertility[idx] = 0.0f;
                    m.runoff[idx] = 255;
                } else if (fx < 0.52f && dCoast < 0.22f) {
                    m.elevation[idx] = dCoast * 7.0f;
                    m.terrain[idx] = (dCoast < 0.11f) ? TerrainKind::Marsh : TerrainKind::Mud;
                    m.brackishMask[idx] = 1;
                    m.fertility[idx] = (m.terrain[idx] == TerrainKind::Marsh) ? 1.0f : 0.0f;
                    m.runoff[idx] = 230;
                    m.cover[idx] = ForestCover{0, 0, 140, 130, 40, 230};
                } else if (fx >= 0.48f && dCoast < 0.19f) {
                    m.elevation[idx] = dCoast * 8.5f;
                    m.terrain[idx] = TerrainKind::Sand;
                    m.fertility[idx] = 0.15f;
                    m.runoff[idx] = 75;
                    m.cover[idx] = ForestCover{0, 0, 20, 40, 110, 80};
                } else {
                    m.elevation[idx] = dCoast * 8.5f + smoothInland * (2.0f + nHill * 4.5f);
                    m.terrain[idx] = TerrainKind::Soil;
                    m.fertility[idx] = fert;
                    m.runoff[idx] = forestGenToByte(0.45f + 0.40f * nWet);
                    m.cover[idx] = ForestCover{0, 0, 120, 150, 90, 130};
                }
            } else if (scenario == "cloud_forest_range") {
                // High mountain ridge peaking around 26 m: misty south slope cloud-forest,
                // warm sunny north-facing (+Y) upper slope with pines & pine-needle carpet.
                const float ridgeCenterY = 0.46f + 0.08f * std::sin(fx * 5.0f);
                const float distRidge = std::abs(fy - ridgeCenterY);
                const float ridgeH = std::max(0.0f, 1.0f - distRidge * 1.95f);
                const float smoothRidge = ridgeH * ridgeH * (3.0f - 2.0f * ridgeH);
                const float elev = 9.0f + smoothRidge * 16.5f + nHill * 3.5f;
                m.elevation[idx] = elev;
                m.terrain[idx] = (elev > 27.6f) ? TerrainKind::Rock : TerrainKind::Soil;
                m.fertility[idx] = (m.terrain[idx] == TerrainKind::Rock) ? 0.0f : (elev > 21.0f ? 0.78f : fert);
                m.runoff[idx] = forestGenToByte(0.55f + 0.38f * nWet);
                m.cover[idx] = ForestCover{forestGenToByte(std::max(0.0f, (elev - 20.0f) * 0.09f)), 35,
                                           forestGenToByte(0.55f + 0.35f * ridgeH), 160, 60, 175};
            } else if (scenario == "bamboo_river") {
                // Winding freshwater river from SW to NE with gallery willows/reeds and moist bamboo grove on banks.
                const float riverY = 0.46f + 0.14f * std::sin(fx * 6.283f + 0.3f);
                const float dRiv = std::abs(fy - riverY) * static_cast<float>(height);
                if (dRiv < 4.8f) {
                    m.elevation[idx] = -0.5f;
                    m.terrain[idx] = (dRiv < 2.4f) ? TerrainKind::Water : TerrainKind::ShallowWater;
                    m.fertility[idx] = 0.0f;
                    m.runoff[idx] = 255;
                } else if (dRiv < 8.5f) {
                    m.elevation[idx] = 0.5f + (dRiv - 4.8f) * 0.32f;
                    m.terrain[idx] = (nWet > 0.62f) ? TerrainKind::Marsh : TerrainKind::Soil;
                    m.fertility[idx] = 1.3f;
                    m.runoff[idx] = 225;
                    m.cover[idx] = ForestCover{0, 0, 150, 180, 70, 210};
                } else {
                    m.elevation[idx] = 1.8f + (dRiv - 8.5f) * 0.11f + nHill * 2.8f;
                    m.terrain[idx] = TerrainKind::Soil;
                    m.fertility[idx] = std::max(1.1f, fert);
                    m.runoff[idx] = forestGenToByte(0.68f + 0.28f * nWet);
                    m.cover[idx] = ForestCover{0, 0, 120, 170, 80, 175};
                }
            } else if (scenario == "full_1km") {
                // Full 1 km mixed tropical map: south coast (west mangrove estuary, east palm beach), winding river,
                // lowland rainforest with clearings & bamboo, northern mountain range with cloud-forest & pine crest,
                // plus a walkable road network and a 32x32 colony footprint.
                const float coastY = 0.11f + 0.03f * std::sin(fx * 12.0f);
                const float rivX = 0.42f + 0.08f * std::sin(fy * 9.0f);
                const float dRiv = std::abs(fx - rivX) * static_cast<float>(width);
                const float mtnDist = std::abs(fy - 0.86f);
                const float mtnRidge = std::max(0.0f, 1.0f - mtnDist * 6.2f);
                const float mtnElev = mtnRidge * 27.5f + nHill * 5.0f;

                if (fy < coastY) {
                    m.elevation[idx] = -1.0f;
                    m.terrain[idx] = (fy > coastY - 0.025f) ? TerrainKind::ShallowWater : TerrainKind::Water;
                    m.brackishMask[idx] = 1;
                    m.fertility[idx] = 0.0f;
                    m.runoff[idx] = 255;
                } else if (fy < coastY + 0.06f && fx < 0.46f) {
                    m.elevation[idx] = 0.6f + (fy - coastY) * 14.0f;
                    m.terrain[idx] = (nWet > 0.45f) ? TerrainKind::Marsh : TerrainKind::Mud;
                    m.brackishMask[idx] = 1;
                    m.fertility[idx] = (m.terrain[idx] == TerrainKind::Marsh) ? 1.0f : 0.0f;
                    m.runoff[idx] = 235;
                } else if (fy < coastY + 0.05f && fx >= 0.46f) {
                    m.elevation[idx] = 0.8f + (fy - coastY) * 20.0f;
                    m.terrain[idx] = TerrainKind::Sand;
                    m.fertility[idx] = 0.15f;
                    m.runoff[idx] = 80;
                } else if (dRiv < 5.0f && fy < 0.80f) {
                    m.elevation[idx] = 0.0f;
                    m.terrain[idx] = (dRiv < 2.8f) ? TerrainKind::Water : TerrainKind::ShallowWater;
                    m.fertility[idx] = 0.0f;
                    m.runoff[idx] = 255;
                } else {
                    const float elev = 3.2f + mtnElev;
                    m.elevation[idx] = elev;
                    m.terrain[idx] = (elev > 29.5f) ? TerrainKind::Rock : TerrainKind::Soil;
                    m.fertility[idx] = (m.terrain[idx] == TerrainKind::Rock) ? 0.0f : fert;
                    m.runoff[idx] = forestGenToByte(0.48f + 0.42f * nWet);
                    m.cover[idx] = ForestCover{forestGenToByte(std::max(0.0f, (elev - 20.0f) * 0.07f)), 30,
                                               forestGenToByte(0.45f + 0.35f * nWet), 150, 90, 145};
                }

                // Walkable winding east-west road at fy ~= 0.45 and north-south branch
                const float roadY = 0.45f + 0.04f * std::sin(fx * 10.0f);
                if (std::abs(fy - roadY) * static_cast<float>(height) < 2.2f &&
                    m.terrain[idx] == TerrainKind::Soil) {
                    m.pathMask[idx] = 1;
                }
                // Colony building footprint 32x32 near (0.65, 0.45)
                const int cx0 = static_cast<int>(width * 0.62f);
                const int cy0 = static_cast<int>(height * 0.42f);
                if (x >= cx0 && x < cx0 + 32 && y >= cy0 && y < cy0 + 32 && m.terrain[idx] == TerrainKind::Soil) {
                    m.footprintMask[idx] = 1;
                }
            } else {
                // Default: "rainforest_gap" — layered lowland tropical rainforest with gentle hills, a creek,
                // clearing edge, old-growth core, and a walkable dirt trail crossing east-west.
                const float creekX = 0.80f + 0.06f * std::sin(fy * 6.283f);
                const float dCreek = std::abs(fx - creekX) * static_cast<float>(width);
                if (dCreek < 2.8f) {
                    m.elevation[idx] = 0.2f;
                    m.terrain[idx] = (dCreek < 1.3f) ? TerrainKind::Water : TerrainKind::ShallowWater;
                    m.fertility[idx] = 0.0f;
                    m.runoff[idx] = 255;
                } else {
                    m.elevation[idx] = 2.5f + nHill * 6.5f + (fy > 0.78f ? (fy - 0.78f) * 18.0f : 0.0f);
                    m.terrain[idx] = TerrainKind::Soil;
                    m.fertility[idx] = std::max(0.95f, fert);
                    m.runoff[idx] = forestGenToByte(0.52f + 0.40f * nWet);
                    m.cover[idx] = ForestCover{0, 0, 125, 165, 95, 155};
                }
                // Walkable dirt trail weaving across the southern third
                const float trailY = 0.28f + 0.05f * std::sin(fx * 7.5f);
                if (std::abs(fy - trailY) * static_cast<float>(height) < 1.8f && m.terrain[idx] == TerrainKind::Soil) {
                    m.pathMask[idx] = 1;
                }
            }
        }
    }
    return m;
}

std::string exportForestJson(const ForestMapInput& input, const ForestResult& result,
                             const ForestRules& rules, int rx, int ry, int rw, int rh) {
    const int x0 = std::clamp(rx, 0, std::max(0, input.width - 1));
    const int y0 = std::clamp(ry, 0, std::max(0, input.height - 1));
    const int x1 = (rw > 0) ? std::min(input.width, x0 + rw) : input.width;
    const int y1 = (rh > 0) ? std::min(input.height, y0 + rh) : input.height;
    const int outW = x1 - x0;
    const int outH = y1 - y0;

    std::ostringstream oss;
    oss.setf(std::ios::fixed);
    oss.precision(3);

    oss << "{\n";
    oss << "  \"seed\": " << result.seed << ",\n";
    oss << "  \"biome\": \"" << input.biome << "\",\n";
    oss << "  \"region\": {\"x\": " << x0 << ", \"y\": " << y0 << ", \"w\": " << outW << ", \"h\": " << outH << "},\n";
    oss << "  \"stats\": {\"totalMs\": " << result.stats.totalMs
        << ", \"totalPlants\": " << result.stats.totalPlants
        << ", \"totalTrees\": " << result.stats.totalTrees
        << ", \"totalProps\": " << result.stats.totalProps
        << ", \"totalGaps\": " << result.stats.totalGaps
        << ", \"treeShare\": " << result.stats.treeShare << "},\n";

    // Terrain elevation, terrain kind, stand kind, floor surface, path mask (row-major over region)
    oss << "  \"elevation\": [";
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            if (y != y0 || x != x0) oss << ",";
            oss << input.elevation[static_cast<size_t>(y) * static_cast<size_t>(input.width) + static_cast<size_t>(x)];
        }
    }
    oss << "],\n";

    oss << "  \"terrain\": [";
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            if (y != y0 || x != x0) oss << ",";
            oss << static_cast<int>(
                input.terrain[static_cast<size_t>(y) * static_cast<size_t>(input.width) + static_cast<size_t>(x)]);
        }
    }
    oss << "],\n";

    oss << "  \"stand\": [";
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            if (y != y0 || x != x0) oss << ",";
            oss << static_cast<int>(
                result.standGrid[static_cast<size_t>(y) * static_cast<size_t>(input.width) + static_cast<size_t>(x)]);
        }
    }
    oss << "],\n";

    oss << "  \"floor\": [";
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            if (y != y0 || x != x0) oss << ",";
            oss << static_cast<int>(
                result.floorGrid[static_cast<size_t>(y) * static_cast<size_t>(input.width) + static_cast<size_t>(x)]);
        }
    }
    oss << "],\n";

    oss << "  \"path\": [";
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            if (y != y0 || x != x0) oss << ",";
            const int pv = input.pathMask.empty()
                               ? 0
                               : static_cast<int>(input.pathMask[static_cast<size_t>(y) * static_cast<size_t>(input.width) +
                                                                 static_cast<size_t>(x)]);
            oss << pv;
        }
    }
    oss << "],\n";

    // Treefall gaps inside region
    oss << "  \"gaps\": [\n";
    bool firstGap = true;
    for (const TreefallGap& g : result.gaps) {
        if (g.x < static_cast<float>(x0) || g.x >= static_cast<float>(x1) || g.y < static_cast<float>(y0) ||
            g.y >= static_cast<float>(y1)) {
            continue;
        }
        if (!firstGap) oss << ",\n";
        firstGap = false;
        oss << "    {\"x\": " << (g.x - static_cast<float>(x0)) << ", \"y\": " << (g.y - static_cast<float>(y0))
            << ", \"z\": " << g.z << ", \"r\": " << g.radiusM << ", \"yaw\": " << g.fallYawDeg
            << ", \"len\": " << g.logLengthM << "}";
    }
    oss << "\n  ],\n";

    // Sim plants inside region
    oss << "  \"plants\": [\n";
    bool firstPlant = true;
    for (const SimPlantInstance& p : result.simPlants) {
        if (p.cellX < x0 || p.cellX >= x1 || p.cellY < y0 || p.cellY >= y1) {
            continue;
        }
        if (!firstPlant) oss << ",\n";
        firstPlant = false;
        oss << "    {\"def\": \"" << rules.plantSpecs[p.plantId].defName << "\", \"layer\": \""
            << forestLayerName(p.layer) << "\", \"stand\": \"" << standKindName(p.stand) << "\", \"x\": "
            << (p.x - static_cast<float>(x0)) << ", \"y\": " << (p.y - static_cast<float>(y0)) << ", \"z\": " << p.z
            << ", \"yaw\": " << p.yawDeg << ", \"lean\": " << p.leanDeg << ", \"tr\": " << p.trunkRadius
            << ", \"th\": " << p.trunkHeight << ", \"cr\": " << p.crownRadius << ", \"ch\": " << p.crownHeight
            << ", \"g\": " << p.growth << ", \"tree\": " << (p.isTree ? 1 : 0) << "}";
    }
    oss << "\n  ],\n";

    // Cosmetic dressing props inside region
    oss << "  \"props\": [\n";
    bool firstProp = true;
    for (const ForestChunk& ch : result.chunks) {
        for (const ForestPiece& p : ch.pieces) {
            if (p.x < static_cast<float>(x0) || p.x >= static_cast<float>(x1) || p.y < static_cast<float>(y0) ||
                p.y >= static_cast<float>(y1)) {
                continue;
            }
            const PropMeta& pm = rules.propCatalog[p.kind];
            if (!firstProp) oss << ",\n";
            firstProp = false;
            oss << "    {\"kind\": \"" << pm.kind << "\", \"group\": \"" << propGroupName(p.group)
                << "\", \"attach\": \"" << attachModeName(p.attach) << "\", \"x\": "
                << (p.x - static_cast<float>(x0)) << ", \"y\": " << (p.y - static_cast<float>(y0)) << ", \"z\": " << p.z
                << ", \"yaw\": " << p.yawDeg << ", \"lean\": " << p.leanDeg << ", \"sx\": " << (pm.sizeX * p.sx)
                << ", \"sy\": " << (pm.sizeY * p.sy) << ", \"sz\": " << (pm.sizeZ * p.sz)
                << ", \"moss\": " << static_cast<int>(p.moss) << ", \"wet\": " << static_cast<int>(p.wet) << "}";
        }
    }
    oss << "\n  ]\n";
    oss << "}\n";
    return oss.str();
}

}  // namespace forest
}  // namespace colony
