#include "RuinGen.h"

#include "ColonySim/Random.h"

#ifndef JSON_NOEXCEPTION
#define JSON_NOEXCEPTION 1
#endif
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <queue>
#include <set>
#include <sstream>
#include <utility>

namespace colony {
namespace ruins {

namespace {

using Json = nlohmann::json;

constexpr float kRuinGenPi = 3.14159265358979323846f;
constexpr float kRuinGenDegToRad = kRuinGenPi / 180.0f;
constexpr float kRuinGenRadToDeg = 180.0f / kRuinGenPi;

constexpr uint64_t kRuinGenStreamPlace = 0x52570001ULL;
constexpr uint64_t kRuinGenStreamLayout = 0x52570002ULL;
constexpr uint64_t kRuinGenStreamCollapse = 0x52570003ULL;
constexpr uint64_t kRuinGenStreamRubble = 0x52570004ULL;
constexpr uint64_t kRuinGenStreamWreck = 0x52570005ULL;
constexpr uint64_t kRuinGenStreamWeather = 0x52570006ULL;
constexpr uint64_t kRuinGenStreamScatter = 0x52570007ULL;

float ruinGenClamp(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

int ruinGenClampInt(int v, int lo, int hi) {
    return std::max(lo, std::min(hi, v));
}

float ruinGenReadFloat(const Json& obj, const char* key, float fallback) {
    if (obj.is_object() && obj.contains(key) && obj[key].is_number()) {
        return obj[key].get<float>();
    }
    return fallback;
}

int ruinGenReadInt(const Json& obj, const char* key, int fallback) {
    if (obj.is_object() && obj.contains(key) && obj[key].is_number()) {
        return obj[key].get<int>();
    }
    return fallback;
}

bool ruinGenReadBool(const Json& obj, const char* key, bool fallback) {
    if (obj.is_object() && obj.contains(key) && obj[key].is_boolean()) {
        return obj[key].get<bool>();
    }
    return fallback;
}

std::string ruinGenReadString(const Json& obj, const char* key, const std::string& fallback) {
    if (obj.is_object() && obj.contains(key) && obj[key].is_string()) {
        return obj[key].get<std::string>();
    }
    return fallback;
}

bool ruinGenReadJsonFile(const std::string& path, Json& out, std::string* outError) {
    std::ifstream ifs(path, std::ios::in | std::ios::binary);
    if (!ifs.is_open()) {
        if (outError != nullptr) {
            *outError = "Failed to open JSON file: " + path;
        }
        return false;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    out = Json::parse(oss.str(), nullptr, false);
    if (out.is_discarded()) {
        if (outError != nullptr) {
            *outError = "Failed to parse JSON file: " + path;
        }
        return false;
    }
    return true;
}

DamagedMaterialFlag ruinGenParseDamagedFlag(const std::string& s) {
    if (s == "burnt") {
        return DamagedMaterialFlag::Burnt;
    }
    if (s == "damaged") {
        return DamagedMaterialFlag::Damaged;
    }
    return DamagedMaterialFlag::None;
}

struct RuinGenSolidFootprint {
    float x = 0.0f;
    float y = 0.0f;
    float radius = 0.4f;
};

struct RuinGenEpicentre {
    float x = 0.0f;
    float y = 0.0f;
    float radius = 3.0f;
    bool isFire = false;
};

struct RuinGenSiteGrid {
    int originX = 0;
    int originY = 0;
    int width = 0;
    int height = 0;
    // Per local cell:
    // wallPlan: 0=none, 1=exterior, 2=interior partition, 3=sealed vault wall, 4=doorway gap
    std::vector<uint8_t> wallPlan;
    // roomId: -1=exterior, 0..N=room index
    std::vector<int8_t> roomId;
    // sealedRoom: 1 if inside sealed ancient danger vault
    std::vector<uint8_t> sealedCell;
    // standing wall height after collapse (0 = fallen)
    std::vector<float> wallHeight;
    // 1 if cell is blocked by a standing wall or blocking sim Thing
    std::vector<uint8_t> blocked;
    // 1 if cell has an intact roof
    std::vector<uint8_t> roofed;
    // 1 if cell has a floor
    std::vector<uint8_t> hasFloor;
    // 1 if cell is reserved for door approach / loot clearance
    std::vector<uint8_t> keepClear;
    // 1 if cell had a wall that collapsed
    std::vector<uint8_t> fallenWall;
    // solid prop footprints for collision avoidance
    std::vector<RuinGenSolidFootprint> solidProps;

    void init(int ox, int oy, int w, int h) {
        originX = ox;
        originY = oy;
        width = w;
        height = h;
        const size_t n = static_cast<size_t>(w * h);
        wallPlan.assign(n, 0);
        roomId.assign(n, -1);
        sealedCell.assign(n, 0);
        wallHeight.assign(n, 0.0f);
        blocked.assign(n, 0);
        roofed.assign(n, 0);
        hasFloor.assign(n, 0);
        keepClear.assign(n, 0);
        fallenWall.assign(n, 0);
        solidProps.clear();
    }

    bool inLocal(int lx, int ly) const { return lx >= 0 && lx < width && ly >= 0 && ly < height; }
    size_t lidx(int lx, int ly) const { return static_cast<size_t>(ly * width + lx); }

    bool canPlaceSolidProp(float wx, float wy, float radius) const {
        const int lx = static_cast<int>(std::floor(wx)) - originX;
        const int ly = static_cast<int>(std::floor(wy)) - originY;
        const int rCells = static_cast<int>(std::ceil(radius));
        for (int dy = -rCells; dy <= rCells; ++dy) {
            for (int dx = -rCells; dx <= rCells; ++dx) {
                const int cx = lx + dx;
                const int cy = ly + dy;
                if (!inLocal(cx, cy)) {
                    continue;
                }
                const float cellCx = static_cast<float>(originX + cx) + 0.5f;
                const float cellCy = static_cast<float>(originY + cy) + 0.5f;
                const float dist = std::hypot(wx - cellCx, wy - cellCy);
                if (dist < radius + 0.42f) {
                    if (blocked[lidx(cx, cy)] != 0 || keepClear[lidx(cx, cy)] != 0) {
                        return false;
                    }
                }
            }
        }
        for (const RuinGenSolidFootprint& fp : solidProps) {
            if (std::hypot(wx - fp.x, wy - fp.y) < radius + fp.radius) {
                return false;
            }
        }
        return true;
    }

    void registerSolidProp(float wx, float wy, float radius) {
        solidProps.push_back(RuinGenSolidFootprint{wx, wy, radius});
    }
};

const ArchetypeProfile* ruinGenFindArchetype(const RuinRules& rules, RuinKind kind) {
    for (const ArchetypeProfile& a : rules.archetypes_) {
        if (a.kind_ == kind) {
            return &a;
        }
    }
    return rules.archetypes_.empty() ? nullptr : &rules.archetypes_[0];
}

const MaterialProfile& ruinGenFindMaterial(const RuinRules& rules, const std::string& defName) {
    const auto it = rules.materials_.find(defName);
    if (it != rules.materials_.end()) {
        return it->second;
    }
    return rules.materials_.begin()->second;
}

const EraProfile& ruinGenFindEra(const RuinRules& rules, EraKind era) {
    const auto it = rules.eras_.find(era);
    if (it != rules.eras_.end()) {
        return it->second;
    }
    return rules.eras_.begin()->second;
}

int ruinGenPickPropFromGroup(const RuinRules& rules, const std::string& group, Rng& rng) {
    const auto it = rules.propsByGroup_.find(group);
    if (it == rules.propsByGroup_.end() || it->second.empty()) {
        return -1;
    }
    return it->second[static_cast<size_t>(rng.below(static_cast<uint32_t>(it->second.size())))];
}

int ruinGenFindPropByKind(const RuinRules& rules, const std::string& kind) {
    const auto it = rules.propByKind_.find(kind);
    if (it == rules.propByKind_.end()) {
        return -1;
    }
    return it->second;
}

bool ruinGenCellValidForPlacement(const TerrainGrid& grid, const RuinRules& rules, int x, int y) {
    if (!grid.inBounds(x, y)) {
        return false;
    }
    const size_t i = grid.idx(x, y);
    if (!grid.waterMask_.empty() && grid.waterMask_[i] != 0) {
        return false;
    }
    if (!grid.roadMask_.empty() && grid.roadMask_[i] != 0) {
        return false;
    }
    if (!grid.cliffMask_.empty() && grid.cliffMask_[i] != 0) {
        return false;
    }
    if (grid.slopeDegAtCell(x, y) > rules.maxSlopeDeg_) {
        return false;
    }
    return true;
}

bool ruinGenFootprintValid(const TerrainGrid& grid,
                           const RuinRules& rules,
                           int x0,
                           int y0,
                           int w,
                           int h,
                           float maxRiseM,
                           int marginPad) {
    float lo = 1.0e9f;
    float hi = -1.0e9f;
    for (int y = y0 - marginPad; y < y0 + h + marginPad; ++y) {
        for (int x = x0 - marginPad; x < x0 + w + marginPad; ++x) {
            if (!ruinGenCellValidForPlacement(grid, rules, x, y)) {
                return false;
            }
            if (x >= x0 && x < x0 + w && y >= y0 && y < y0 + h) {
                const float gz = grid.heightAtCell(x, y);
                lo = std::min(lo, gz);
                hi = std::max(hi, gz);
            }
        }
    }
    return (hi - lo) <= maxRiseM;
}

void ruinGenAddCarve(std::vector<TrenchCarve>& carves, int cx, int cy, float deltaZ, float scorch) {
    for (TrenchCarve& tc : carves) {
        if (tc.cellX_ == cx && tc.cellY_ == cy) {
            tc.deltaZ_ += deltaZ;
            tc.scorch_ = std::max(tc.scorch_, scorch);
            return;
        }
    }
    carves.push_back(TrenchCarve{cx, cy, deltaZ, scorch});
}

PlacedProp ruinGenMakeProp(const RuinRules& rules,
                           int propIdx,
                           float wx,
                           float wy,
                           float wz,
                           float yawDeg,
                           float pitchDeg,
                           float rollDeg,
                           float scale,
                           float sinkM,
                           float moss,
                           float wet,
                           float soot,
                           float rust,
                           DamagedMaterialFlag dmgFlag,
                           const std::string& surfaceGroup,
                           uint64_t seed,
                           bool isOverlay,
                           bool wallAttached,
                           bool blocksWalk) {
    PlacedProp p{};
    p.propIndex_ = propIdx;
    if (propIdx >= 0 && propIdx < static_cast<int>(rules.props_.size())) {
        const PropDef& def = rules.props_[static_cast<size_t>(propIdx)];
        p.propKind_ = def.kind_;
        p.group_ = def.group_;
        p.damagedMaterial_ = (dmgFlag != DamagedMaterialFlag::None) ? dmgFlag : def.damagedMaterial_;
    } else {
        p.damagedMaterial_ = dmgFlag;
    }
    p.x_ = wx;
    p.y_ = wy;
    p.z_ = wz - sinkM;
    p.yawDeg_ = yawDeg;
    p.pitchDeg_ = pitchDeg;
    p.rollDeg_ = rollDeg;
    p.sx_ = scale;
    p.sy_ = scale;
    p.sz_ = scale;
    p.sinkM_ = sinkM;
    p.moss_ = ruinGenClamp(moss, 0.0f, 1.0f);
    p.wet_ = ruinGenClamp(wet, 0.0f, 1.0f);
    p.soot_ = ruinGenClamp(soot, 0.0f, 1.0f);
    p.rust_ = ruinGenClamp(rust, 0.0f, 1.0f);
    if (!surfaceGroup.empty()) {
        p.surfaceVariant_ = pickSurfaceVariant(rules, surfaceGroup, wx, wy, seed);
    }
    p.isOverlay_ = isOverlay;
    p.wallAttached_ = wallAttached;
    p.blocksWalk_ = blocksWalk;
    return p;
}

void ruinGenPushPropSafe(const TerrainGrid& grid,
                         const RuinRules& rules,
                         RuinSite& site,
                         RuinGenSiteGrid& sg,
                         int propIdx,
                         float wx,
                         float wy,
                         float yawDeg,
                         float pitchDeg,
                         float rollDeg,
                         float scale,
                         float sinkM,
                         float moss,
                         float wet,
                         float soot,
                         float rust,
                         DamagedMaterialFlag dmgFlag,
                         const std::string& surfaceGroup,
                         bool isOverlay,
                         bool blocksWalk) {
    if (propIdx < 0 || propIdx >= static_cast<int>(rules.props_.size())) {
        return;
    }
    const int cx = static_cast<int>(std::floor(wx));
    const int cy = static_cast<int>(std::floor(wy));
    if (!ruinGenCellValidForPlacement(grid, rules, cx, cy)) {
        return;
    }
    const PropDef& def = rules.props_[static_cast<size_t>(propIdx)];
    const float radius = 0.42f * std::max(def.sizeX_, def.sizeY_) * scale;
    if (!isOverlay) {
        if (!sg.canPlaceSolidProp(wx, wy, radius)) {
            return;
        }
        sg.registerSolidProp(wx, wy, radius);
    }
    const float gz = effectiveGroundHeight(grid, site.carves_, wx, wy);
    const float zOff = isOverlay ? rules.decalLiftM_ : 0.0f;
    site.props_.push_back(ruinGenMakeProp(rules, propIdx, wx, wy, gz + zOff, yawDeg, pitchDeg, rollDeg, scale, sinkM,
                                          moss, wet, soot, rust, dmgFlag, surfaceGroup, site.seed_, isOverlay, false,
                                          blocksWalk));
}

bool ruinGenCanPlaceThing(const TerrainGrid& grid,
                          const RuinRules& rules,
                          const RuinGenSiteGrid& sg,
                          int cx,
                          int cy,
                          int sx,
                          int sy) {
    for (int dy = 0; dy < sy; ++dy) {
        for (int dx = 0; dx < sx; ++dx) {
            const int gx = cx + dx;
            const int gy = cy + dy;
            if (!ruinGenCellValidForPlacement(grid, rules, gx, gy)) {
                return false;
            }
            const int lx = gx - sg.originX;
            const int ly = gy - sg.originY;
            if (!sg.inLocal(lx, ly)) {
                return false;
            }
            if (sg.blocked[sg.lidx(lx, ly)] != 0 || sg.keepClear[sg.lidx(lx, ly)] != 0) {
                return false;
            }
        }
    }
    return true;
}

void ruinGenPlaceThing(const TerrainGrid& grid,
                       RuinSite& site,
                       RuinGenSiteGrid& sg,
                       const std::string& defName,
                       const std::string& stuffDef,
                       int cx,
                       int cy,
                       int sx,
                       int sy,
                       float yawDeg,
                       int maxHp,
                       float hpFrac,
                       bool blocksWalk,
                       DamagedMaterialFlag dmgFlag) {
    PlacedThing t{};
    t.defName_ = defName;
    t.stuffDef_ = stuffDef;
    t.cellX_ = cx;
    t.cellY_ = cy;
    t.sizeX_ = sx;
    t.sizeY_ = sy;
    t.x_ = static_cast<float>(cx) + static_cast<float>(sx) * 0.5f;
    t.y_ = static_cast<float>(cy) + static_cast<float>(sy) * 0.5f;
    t.z_ = effectiveGroundHeight(grid, site.carves_, t.x_, t.y_);
    t.yawDeg_ = yawDeg;
    t.maxHp_ = std::max(1, maxHp);
    t.hp_ = std::max(1, static_cast<int>(std::lround(static_cast<float>(t.maxHp_) * ruinGenClamp(hpFrac, 0.1f, 1.0f))));
    t.blocksWalk_ = blocksWalk;
    t.unowned_ = true;
    t.damagedMaterial_ = dmgFlag;
    site.things_.push_back(t);

    for (int dy = 0; dy < sy; ++dy) {
        for (int dx = 0; dx < sx; ++dx) {
            const int lx = cx + dx - sg.originX;
            const int ly = cy + dy - sg.originY;
            if (sg.inLocal(lx, ly) && blocksWalk) {
                sg.blocked[sg.lidx(lx, ly)] = 1;
            }
        }
    }
}

int ruinGenCountPlannedWallNeighbours(const RuinGenSiteGrid& sg, int lx, int ly, bool& hasHoriz, bool& hasVert) {
    hasHoriz = false;
    hasVert = false;
    int cnt = 0;
    auto isPlanned = [&](int x, int y) {
        if (!sg.inLocal(x, y)) {
            return false;
        }
        const uint8_t wp = sg.wallPlan[sg.lidx(x, y)];
        return wp == 1 || wp == 2 || wp == 3;
    };
    if (isPlanned(lx - 1, ly)) {
        hasHoriz = true;
        ++cnt;
    }
    if (isPlanned(lx + 1, ly)) {
        hasHoriz = true;
        ++cnt;
    }
    if (isPlanned(lx, ly - 1)) {
        hasVert = true;
        ++cnt;
    }
    if (isPlanned(lx, ly + 1)) {
        hasVert = true;
        ++cnt;
    }
    return cnt;
}

int ruinGenCountStandingNeighbours(const RuinGenSiteGrid& sg, int lx, int ly) {
    static constexpr int kDx[4] = {1, -1, 0, 0};
    static constexpr int kDy[4] = {0, 0, 1, -1};
    int cnt = 0;
    for (int d = 0; d < 4; ++d) {
        const int nx = lx + kDx[d];
        const int ny = ly + kDy[d];
        if (sg.inLocal(nx, ny) && sg.wallHeight[sg.lidx(nx, ny)] > 0.01f) {
            ++cnt;
        }
    }
    return cnt;
}

// Mark walkable exterior cells and run BFS to find all cells reachable from outside the site boundary.
std::vector<uint8_t> ruinGenComputeReachableFromExterior(const RuinGenSiteGrid& sg) {
    const int w = sg.width;
    const int h = sg.height;
    std::vector<uint8_t> vis(static_cast<size_t>(w * h), 0);
    std::queue<int> q;
    auto tryPush = [&](int lx, int ly) {
        if (!sg.inLocal(lx, ly)) {
            return;
        }
        const size_t i = sg.lidx(lx, ly);
        if (vis[i] == 0 && sg.blocked[i] == 0) {
            vis[i] = 1;
            q.push(ly * w + lx);
        }
    };
    for (int x = 0; x < w; ++x) {
        tryPush(x, 0);
        tryPush(x, h - 1);
    }
    for (int y = 0; y < h; ++y) {
        tryPush(0, y);
        tryPush(w - 1, y);
    }
    static constexpr int kDx[4] = {1, -1, 0, 0};
    static constexpr int kDy[4] = {0, 0, 1, -1};
    while (!q.empty()) {
        const int cur = q.front();
        q.pop();
        const int cx = cur % w;
        const int cy = cur / w;
        for (int d = 0; d < 4; ++d) {
            tryPush(cx + kDx[d], cy + kDy[d]);
        }
    }
    return vis;
}

// Pass 3 + 4 + 6 shared for architectural ruins (ColonyHouse, PreWarBunker, OvergrownTemple,
// IndustrialYard, DerelictOutpost): load-path wall collapse, rubble piles at fallen bases,
// rebar exposure, roof collapse, floor breakage, soot, wind drifts, puddles, and age-driven overgrowth.
void ruinGenApplyStructuralDecayAndWeathering(const TerrainGrid& grid,
                                              const RuinRules& rules,
                                              const MaterialProfile& mat,
                                              const EraProfile& era,
                                              const std::vector<RuinGenEpicentre>& epicentres,
                                              bool allowSealedVault,
                                              RuinSite& site,
                                              RuinGenSiteGrid& sg) {
    Rng rngCollapse(splitMix64(site.seed_ ^ kRuinGenStreamCollapse), 1);
    Rng rngRubble(splitMix64(site.seed_ ^ kRuinGenStreamRubble), 2);
    Rng rngWeather(splitMix64(site.seed_ ^ kRuinGenStreamWeather), 3);

    const float age = site.age01_;
    const int wallMaxHp = static_cast<int>(std::lround(static_cast<float>(rules.wallBaseHp_) * mat.hpFactor_));
    const float baseSurvival =
        ruinGenClamp(0.92f - age * (0.72f - 0.30f * mat.decayResistance_), 0.16f, 0.94f);

    // First pass: compute survival & stepped top-down wall heights using load paths.
    for (int ly = 0; ly < sg.height; ++ly) {
        for (int lx = 0; lx < sg.width; ++lx) {
            const size_t idx = sg.lidx(lx, ly);
            const uint8_t wp = sg.wallPlan[idx];
            if (wp != 1 && wp != 2 && wp != 3) {
                continue;
            }
            const float wx = static_cast<float>(sg.originX + lx) + 0.5f;
            const float wy = static_cast<float>(sg.originY + ly) + 0.5f;

            // Sealed ancient danger vault walls stay standing (weathered but intact) so the crypt stays sealed.
            if (allowSealedVault && wp == 3) {
                sg.wallHeight[idx] = rules.fullWallHeightM_;
                sg.blocked[idx] = 1;
                continue;
            }

            bool hasH = false;
            bool hasV = false;
            const int nCount = ruinGenCountPlannedWallNeighbours(sg, lx, ly, hasH, hasV);
            const bool isCorner = hasH && hasV && nCount == 2;
            const bool isJunction = hasH && hasV && nCount >= 3;

            float score = baseSurvival;
            if (isCorner) {
                score += rules.cornerStiffnessBonus_;
            } else if (isJunction) {
                score += rules.junctionStiffnessBonus_;
            } else if (nCount <= 1) {
                score -= rules.freeEndPenalty_;
            }

            // Distance to nearest damage epicentre: walls fall away from damage.
            float worstHit = 0.0f;
            for (const RuinGenEpicentre& ep : epicentres) {
                const float d = std::hypot(wx - ep.x, wy - ep.y);
                if (d < ep.radius) {
                    const float norm = 1.0f - (d / std::max(0.5f, ep.radius));
                    worstHit = std::max(worstHit, norm);
                }
            }
            score -= worstHit * 0.92f;
            score += rngCollapse.range(-0.18f, 0.18f);

            if (score >= 0.42f) {
                // Step down height from top based on remaining margin above collapse threshold.
                const float margin = ruinGenClamp((score - 0.42f) / 0.58f, 0.0f, 1.0f);
                const float hM =
                    rules.minStandingHeightM_ + margin * (rules.fullWallHeightM_ - rules.minStandingHeightM_);
                // Quantize slightly to masonry/course steps (~0.25 m) for believable stepped silhouettes.
                const float stepped = std::round(hM * 4.0f) * 0.25f;
                sg.wallHeight[idx] = ruinGenClamp(stepped, rules.minStandingHeightM_, rules.fullWallHeightM_);
                sg.blocked[idx] = 1;
            } else {
                sg.wallHeight[idx] = 0.0f;
                sg.fallenWall[idx] = 1;
            }
        }
    }

    // Second pass: load-path cantilever relaxation (isolated or free-standing stubs step down further or fall).
    std::vector<float> relaxed = sg.wallHeight;
    for (int ly = 0; ly < sg.height; ++ly) {
        for (int lx = 0; lx < sg.width; ++lx) {
            const size_t idx = sg.lidx(lx, ly);
            if (sg.wallHeight[idx] <= 0.01f || (allowSealedVault && sg.wallPlan[idx] == 3)) {
                continue;
            }
            const int standN = ruinGenCountStandingNeighbours(sg, lx, ly);
            if (standN == 0) {
                if (rngCollapse.unit() < rules.isolatedPenalty_ + age * 0.35f) {
                    relaxed[idx] = 0.0f;
                    sg.blocked[idx] = 0;
                    sg.fallenWall[idx] = 1;
                } else {
                    relaxed[idx] = std::min(relaxed[idx], 1.25f);
                }
            } else if (standN == 1) {
                // Free wall end steps down toward the break (walls collapse from top down).
                const float cap = std::min(relaxed[idx], rngCollapse.range(1.0f, 2.25f));
                relaxed[idx] = std::max(rules.minStandingHeightM_, std::round(cap * 4.0f) * 0.25f);
            }
        }
    }
    sg.wallHeight = relaxed;

    // Emit PlacedWall records for all surviving wall cells + rebar stubs on truncated concrete/lattice walls.
    const int rebarIdxA = ruinGenFindPropByKind(rules, "Ruin_RebarStub_A");
    const int rebarIdxB = ruinGenFindPropByKind(rules, "Ruin_RebarStub_B");
    for (int ly = 0; ly < sg.height; ++ly) {
        for (int lx = 0; lx < sg.width; ++lx) {
            const size_t idx = sg.lidx(lx, ly);
            if (sg.wallHeight[idx] <= 0.01f) {
                continue;
            }
            const int gx = sg.originX + lx;
            const int gy = sg.originY + ly;
            if (!ruinGenCellValidForPlacement(grid, rules, gx, gy)) {
                sg.wallHeight[idx] = 0.0f;
                sg.blocked[idx] = 0;
                continue;
            }
            bool hasH = false;
            bool hasV = false;
            const int nCount = ruinGenCountPlannedWallNeighbours(sg, lx, ly, hasH, hasV);
            const float wx = static_cast<float>(gx) + 0.5f;
            const float wy = static_cast<float>(gy) + 0.5f;
            const float wz = effectiveGroundHeight(grid, site.carves_, wx, wy);
            const float moist = grid.moistureAtCell(gx, gy);

            // Compute soot exposure from fire epicentres.
            float soot = 0.0f;
            for (const RuinGenEpicentre& ep : epicentres) {
                if (!ep.isFire) {
                    continue;
                }
                const float d = std::hypot(wx - ep.x, wy - ep.y);
                if (d < rules.sootPlumeLengthM_ + ep.radius) {
                    soot = std::max(soot, ruinGenClamp(1.0f - d / (rules.sootPlumeLengthM_ + ep.radius), 0.0f, 0.9f));
                }
            }

            PlacedWall pw{};
            pw.defName_ = mat.wallDef_;
            pw.stuffDef_ = mat.defName_;
            pw.cellX_ = gx;
            pw.cellY_ = gy;
            pw.x_ = wx;
            pw.y_ = wy;
            pw.z_ = wz;
            pw.heightM_ = sg.wallHeight[idx];
            pw.thicknessM_ = rules.wallThicknessM_;
            pw.maxHp_ = wallMaxHp;
            const float hRatio = pw.heightM_ / rules.fullWallHeightM_;
            const float hpFrac = ruinGenClamp(
                rules.minHpFraction_ + hRatio * (rules.maxHpFraction_ - rules.minHpFraction_) * (1.0f - 0.25f * age),
                rules.minHpFraction_, rules.maxHpFraction_);
            pw.hp_ = std::max(1, static_cast<int>(std::lround(static_cast<float>(wallMaxHp) * hpFrac)));
            pw.surfaceGroup_ = mat.surfaceGroup_;
            pw.surfaceVariant_ = pickSurfaceVariant(rules, mat.surfaceGroup_, wx, wy, site.seed_);
            pw.moss_ = ruinGenClamp((age - rules.mossMinAge_) * era.overgrowthMult_ * (0.45f + 0.55f * moist), 0.0f, 1.0f);
            pw.wet_ = ruinGenClamp(moist * 0.7f, 0.0f, 1.0f);
            pw.soot_ = soot;
            pw.isCorner_ = (hasH && hasV && nCount == 2);
            pw.isJunction_ = (hasH && hasV && nCount >= 3);
            pw.isSealedVault_ = (allowSealedVault && sg.wallPlan[idx] == 3);
            pw.unowned_ = true;

            // Exposed rebar on truncated reinforced concrete/lattice walls.
            const bool truncated =
                pw.heightM_ >= rules.rebarMinWallHeightM_ && pw.heightM_ <= rules.rebarMaxWallHeightM_;
            if (mat.hasRebar_ && truncated && rngRubble.unit() < era.rebarChance_) {
                pw.hasRebar_ = true;
                const int rIdx = (rngRubble.below(2) == 0) ? rebarIdxA : rebarIdxB;
                if (rIdx >= 0) {
                    const float yaw = hasH ? 0.0f : 90.0f;
                    site.props_.push_back(ruinGenMakeProp(rules, rIdx, wx, wy, wz + pw.heightM_ - 0.05f, yaw,
                                                          rngRubble.range(-12.0f, 12.0f), rngRubble.range(-10.0f, 10.0f),
                                                          rngRubble.range(0.85f, 1.15f), 0.0f, pw.moss_ * 0.3f, pw.wet_,
                                                          soot, 0.85f, DamagedMaterialFlag::Damaged, "rusted_metal",
                                                          site.seed_, true, true, false));
                }
            }

            site.walls_.push_back(pw);
        }
    }

    // Roof collapse pass: interior cells stay roofed only if within roofSupportSpanM of an intact tall wall
    // (or inside a sealed vault) and survive age + epicentre check.
    const int slabIdx = (mat.defName_ == "WoodLog") ? ruinGenFindPropByKind(rules, "Ruin_CollapsedTimberRoof_A")
                                                    : ruinGenFindPropByKind(rules, "Ruin_CollapsedRoofSlab_A");
    const int beamIdx = ruinGenFindPropByKind(rules, "Ruin_ConcreteBeam_A");

    for (int ly = 0; ly < sg.height; ++ly) {
        for (int lx = 0; lx < sg.width; ++lx) {
            const size_t idx = sg.lidx(lx, ly);
            if (sg.roomId[idx] < 0 || sg.wallHeight[idx] > 0.01f) {
                continue;
            }
            const int gx = sg.originX + lx;
            const int gy = sg.originY + ly;
            const float wx = static_cast<float>(gx) + 0.5f;
            const float wy = static_cast<float>(gy) + 0.5f;

            // Find nearest tall standing wall cell supporting this roof cell.
            float nearestSupport = 99.0f;
            int tallWallsNearby = 0;
            int adjacentTallWalls = 0;
            const int rSpan = static_cast<int>(std::ceil(rules.roofSupportSpanM_));
            for (int dy = -rSpan; dy <= rSpan; ++dy) {
                for (int dx = -rSpan; dx <= rSpan; ++dx) {
                    const int nx = lx + dx;
                    const int ny = ly + dy;
                    if (!sg.inLocal(nx, ny)) {
                        continue;
                    }
                    if (sg.wallHeight[sg.lidx(nx, ny)] >= rules.roofSupportMinWallHeightM_) {
                        const float d = std::hypot(static_cast<float>(dx), static_cast<float>(dy));
                        nearestSupport = std::min(nearestSupport, d);
                        if (d <= 2.5f) {
                            ++tallWallsNearby;
                        }
                        if (d <= 1.5f) {
                            ++adjacentTallWalls;
                        }
                    }
                }
            }

            bool epicentreCollapsed = false;
            for (const RuinGenEpicentre& ep : epicentres) {
                if (std::hypot(wx - ep.x, wy - ep.y) < ep.radius * 1.15f) {
                    epicentreCollapsed = true;
                }
            }

            const bool sealed = (allowSealedVault && sg.sealedCell[idx] != 0);
            const float roofKeepProb =
                ruinGenClamp(0.92f - age * 0.58f - (nearestSupport / rules.roofSupportSpanM_) * 0.30f +
                                 (tallWallsNearby >= 2 ? 0.25f : 0.0f),
                             0.0f, 0.94f);

            if (sealed || (!epicentreCollapsed && adjacentTallWalls >= 1 && tallWallsNearby >= 2 &&
                           rngRubble.unit() < roofKeepProb)) {
                sg.roofed[idx] = 1;
                PlacedRoof pr{};
                pr.cellX_ = gx;
                pr.cellY_ = gy;
                pr.x_ = wx;
                pr.y_ = wy;
                pr.z_ = effectiveGroundHeight(grid, site.carves_, wx, wy) + rules.storeyHeightM_;
                pr.sagDeg_ = sealed ? 0.0f : rngRubble.range(-4.5f, 4.5f) * age;
                pr.stuffDef_ = mat.defName_;
                pr.surfaceVariant_ = pickSurfaceVariant(rules, mat.surfaceGroup_, wx, wy, site.seed_ ^ 0x524F4F46ULL);
                pr.maxHp_ = rules.roofHp_;
                pr.hp_ = std::max(1, static_cast<int>(std::lround(static_cast<float>(pr.maxHp_) * (1.0f - 0.5f * age))));
                site.roofs_.push_back(pr);
            } else {
                // Collapsed roof drops fallen roof slab / beam onto unroofed interior floor (not blocking doorways).
                if (slabIdx >= 0 && rngRubble.unit() < rules.roofCollapsedSlabChance_ * (0.5f + 0.5f * age)) {
                    const int useIdx = (mat.hasRebar_ && beamIdx >= 0 && rngRubble.below(4) == 0) ? beamIdx : slabIdx;
                    ruinGenPushPropSafe(grid, rules, site, sg, useIdx, wx + rngRubble.range(-0.2f, 0.2f),
                                        wy + rngRubble.range(-0.2f, 0.2f), rngRubble.range(0.0f, 360.0f),
                                        rngRubble.range(-8.0f, 8.0f), rngRubble.range(-8.0f, 8.0f),
                                        rngRubble.range(0.65f, 0.95f), 0.02f, age * 0.45f,
                                        grid.moistureAtCell(gx, gy) * 0.5f, 0.2f, 0.4f,
                                        (mat.defName_ == "WoodLog") ? DamagedMaterialFlag::Burnt
                                                                    : DamagedMaterialFlag::Damaged,
                                        mat.surfaceGroup_, false, false);
                }
            }
        }
    }

    // Floor breakage pass: interior cells get RimWorld floor defs; cells near fallen walls break up.
    const int brokenTilesIdx = ruinGenFindPropByKind(rules, "Rubble_BrokenTiles_A");
    const int asphaltDebrisIdx = ruinGenFindPropByKind(rules, "Rubble_Asphalt_A");
    for (int ly = 0; ly < sg.height; ++ly) {
        for (int lx = 0; lx < sg.width; ++lx) {
            const size_t idx = sg.lidx(lx, ly);
            if (sg.hasFloor[idx] == 0) {
                continue;
            }
            const int gx = sg.originX + lx;
            const int gy = sg.originY + ly;
            if (!ruinGenCellValidForPlacement(grid, rules, gx, gy)) {
                continue;
            }
            const float wx = static_cast<float>(gx) + 0.5f;
            const float wy = static_cast<float>(gy) + 0.5f;
            const float wz = effectiveGroundHeight(grid, site.carves_, wx, wy);
            const float moist = grid.moistureAtCell(gx, gy);

            bool nearFallen = false;
            for (int dy = -1; dy <= 1 && !nearFallen; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    if (sg.inLocal(lx + dx, ly + dy) && sg.fallenWall[sg.lidx(lx + dx, ly + dy)] != 0) {
                        nearFallen = true;
                        break;
                    }
                }
            }
            const bool unroofed = (sg.roofed[idx] == 0);
            const float breakChance =
                (nearFallen ? rules.floorBreakNearFallenChance_ : rules.floorBreakBaseChance_) * (0.4f + 0.85f * age);
            const bool broken = unroofed && (rngRubble.unit() < breakChance);
            const bool cracked = !broken && (rngRubble.unit() < 0.35f + 0.45f * age);

            float soot = 0.0f;
            for (const RuinGenEpicentre& ep : epicentres) {
                if (ep.isFire) {
                    const float d = std::hypot(wx - ep.x, wy - ep.y);
                    if (d < ep.radius * 1.4f) {
                        soot = std::max(soot, ruinGenClamp(1.0f - d / (ep.radius * 1.4f), 0.0f, 0.95f));
                    }
                }
            }

            PlacedFloor pf{};
            pf.floorDef_ = broken ? "PackedDirt" : mat.floorDef_;
            pf.cellX_ = gx;
            pf.cellY_ = gy;
            pf.x_ = wx;
            pf.y_ = wy;
            pf.z_ = wz;
            pf.intact_ = !broken;
            pf.cracked_ = cracked;
            pf.roofed_ = !unroofed;
            pf.surfaceGroup_ = broken ? "rubble_ground" : "cracked_tiles";
            pf.surfaceVariant_ = pickSurfaceVariant(rules, pf.surfaceGroup_, wx, wy, site.seed_ ^ 0x464C4F52ULL);
            pf.moss_ = unroofed ? ruinGenClamp((age - rules.mossMinAge_) * era.overgrowthMult_ * moist, 0.0f, 1.0f) : 0.0f;
            pf.wet_ = unroofed ? ruinGenClamp(moist * 0.85f, 0.0f, 1.0f) : 0.1f;
            pf.soot_ = soot;
            site.floors_.push_back(pf);

            if (broken && sg.wallHeight[idx] <= 0.01f && rngRubble.unit() < 0.35f) {
                const int debIdx = (mat.floorDef_ == "BrokenAsphalt" && asphaltDebrisIdx >= 0) ? asphaltDebrisIdx
                                                                                                : brokenTilesIdx;
                if (debIdx >= 0) {
                    ruinGenPushPropSafe(grid, rules, site, sg, debIdx, wx + rngRubble.range(-0.18f, 0.18f),
                                        wy + rngRubble.range(-0.18f, 0.18f), rngRubble.range(0.0f, 360.0f), 0.0f, 0.0f,
                                        rngRubble.range(0.7f, 1.05f), 0.0f, pf.moss_, pf.wet_, soot, 0.0f,
                                        DamagedMaterialFlag::Damaged, "rubble_ground", true, false);
                }
            }
        }
    }

    // Rubble piles at the foot of fallen walls, biased away from the nearest damage epicentre.
    for (int ly = 0; ly < sg.height; ++ly) {
        for (int lx = 0; lx < sg.width; ++lx) {
            const size_t idx = sg.lidx(lx, ly);
            if (sg.fallenWall[idx] == 0) {
                continue;
            }
            if (rngRubble.unit() > rules.rubblePerFallenWallChance_) {
                continue;
            }
            const float wx = static_cast<float>(sg.originX + lx) + 0.5f;
            const float wy = static_cast<float>(sg.originY + ly) + 0.5f;

            // Direction away from nearest epicentre.
            float dirX = rngRubble.range(-1.0f, 1.0f);
            float dirY = rngRubble.range(-1.0f, 1.0f);
            float bestD = 1.0e9f;
            for (const RuinGenEpicentre& ep : epicentres) {
                const float d = std::hypot(wx - ep.x, wy - ep.y);
                if (d < bestD && d > 0.05f) {
                    bestD = d;
                    dirX = (wx - ep.x) / d;
                    dirY = (wy - ep.y) / d;
                }
            }
            const float normLen = std::hypot(dirX, dirY);
            if (normLen > 0.001f) {
                dirX /= normLen;
                dirY /= normLen;
            }
            const float rx = wx + dirX * rules.rubbleOutwardBiasM_ +
                             rngRubble.range(-rules.rubbleSpreadJitterM_, rules.rubbleSpreadJitterM_);
            const float ry = wy + dirY * rules.rubbleOutwardBiasM_ +
                             rngRubble.range(-rules.rubbleSpreadJitterM_, rules.rubbleSpreadJitterM_);
            const int pIdx = ruinGenPickPropFromGroup(rules, mat.rubbleGroup_, rngRubble);
            if (pIdx >= 0) {
                ruinGenPushPropSafe(grid, rules, site, sg, pIdx, rx, ry, rngRubble.range(0.0f, 360.0f),
                                    rngRubble.range(-4.0f, 4.0f), rngRubble.range(-4.0f, 4.0f),
                                    rngRubble.range(0.65f, 1.05f), 0.03f, age * 0.65f,
                                    grid.moistureAtCell(sg.originX + lx, sg.originY + ly) * 0.5f, 0.25f, 0.2f,
                                    DamagedMaterialFlag::Damaged, "rubble_ground", false, false);
            }
        }
    }

    // Weathering pass: soot decals at fire seats, windward sand/mud drifts against standing walls, puddles inside.
    const int sootIdx = ruinGenFindPropByKind(rules, "Ruin_SootPatch_A");
    const int driftIdx = ruinGenFindPropByKind(rules, "Ruin_WindDrift_SandMud");
    const int puddleIdx = ruinGenFindPropByKind(rules, "Ruin_Puddle_A");

    for (const RuinGenEpicentre& ep : epicentres) {
        if (ep.isFire && sootIdx >= 0) {
            ruinGenPushPropSafe(grid, rules, site, sg, sootIdx, ep.x, ep.y, rngWeather.range(0.0f, 360.0f), 0.0f, 0.0f,
                                rngWeather.range(0.9f, 1.5f), 0.0f, 0.0f, 0.1f, rules.maxSootOnBurntWreck_, 0.0f,
                                DamagedMaterialFlag::Burnt, "scorched_paint", true, false);
        }
    }

    const float windRad = site.windDirDeg_ * kRuinGenDegToRad;
    const float windX = std::cos(windRad);
    const float windY = std::sin(windRad);
    for (const PlacedWall& pw : site.walls_) {
        if (driftIdx < 0 || pw.heightM_ < 1.0f) {
            continue;
        }
        // Check if windward side of wall is open (not another wall).
        const int windCellX = pw.cellX_ + static_cast<int>(std::lround(windX));
        const int windCellY = pw.cellY_ + static_cast<int>(std::lround(windY));
        const int wlx = windCellX - sg.originX;
        const int wly = windCellY - sg.originY;
        const bool windSideOpen = !sg.inLocal(wlx, wly) || sg.wallHeight[sg.lidx(wlx, wly)] <= 0.01f;
        if (windSideOpen && rngWeather.unit() < rules.windDriftChance_ * (0.35f + 0.65f * age)) {
            const float dx = pw.x_ + windX * rules.windDriftOffsetM_;
            const float dy = pw.y_ + windY * rules.windDriftOffsetM_;
            ruinGenPushPropSafe(grid, rules, site, sg, driftIdx, dx, dy, site.windDirDeg_, 0.0f, 0.0f,
                                rngWeather.range(0.75f, 1.15f), 0.02f, age * 0.25f, pw.wet_, 0.0f, 0.0f,
                                DamagedMaterialFlag::None, "rubble_ground", true, false);
        }
    }

    // Puddles in unroofed interior cells when moisture is sufficient.
    if (puddleIdx >= 0) {
        for (const PlacedFloor& pf : site.floors_) {
            if (pf.roofed_) {
                continue;
            }
            const int lx = pf.cellX_ - sg.originX;
            const int ly = pf.cellY_ - sg.originY;
            if (!sg.inLocal(lx, ly) || sg.blocked[sg.lidx(lx, ly)] != 0) {
                continue;
            }
            const float moist = grid.moistureAtCell(pf.cellX_, pf.cellY_);
            if (moist >= rules.puddleMinMoisture_ && rngWeather.unit() < rules.puddleChanceUnroofed_) {
                const float wz = effectiveGroundHeight(grid, site.carves_, pf.x_, pf.y_);
                site.props_.push_back(ruinGenMakeProp(rules, puddleIdx, pf.x_ + rngWeather.range(-0.15f, 0.15f),
                                                      pf.y_ + rngWeather.range(-0.15f, 0.15f), wz + rules.puddleLiftM_,
                                                      rngWeather.range(0.0f, 360.0f), 0.0f, 0.0f,
                                                      rngWeather.range(0.6f, 1.05f), 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                                                      DamagedMaterialFlag::None, "cracked_tiles", site.seed_, true,
                                                      false, false));
            }
        }
    }

    // Forest-layer overgrowth pass by age: moss -> ferns -> wall vines -> roots -> trees growing through floors.
    const float effectiveAge = ruinGenClamp(age * era.overgrowthMult_, 0.0f, 1.25f);
    if (effectiveAge >= rules.mossMinAge_) {
        for (const PlacedWall& pw : site.walls_) {
            if (rngWeather.unit() < ruinGenClamp((effectiveAge - rules.mossMinAge_) * 0.75f, 0.0f, 0.65f)) {
                const int mIdx = ruinGenPickPropFromGroup(rules, "overgrowth_moss", rngWeather);
                const float ang = rngWeather.range(0.0f, 2.0f * kRuinGenPi);
                ruinGenPushPropSafe(grid, rules, site, sg, mIdx, pw.x_ + std::cos(ang) * 0.42f,
                                    pw.y_ + std::sin(ang) * 0.42f, rngWeather.range(0.0f, 360.0f), 0.0f, 0.0f,
                                    rngWeather.range(0.7f, 1.2f), 0.0f, 1.0f, pw.wet_, 0.0f, 0.0f,
                                    DamagedMaterialFlag::None, "mossy_stone", true, false);
            }
            // Climbing ivy flush on standing tall wall face (aligned to actual wall axis).
            if (effectiveAge >= rules.vineMinAge_ && pw.heightM_ >= 1.5f &&
                rngWeather.unit() < ruinGenClamp((effectiveAge - rules.vineMinAge_) * 0.6f, 0.0f, 0.45f)) {
                const int vIdx = ruinGenPickPropFromGroup(rules, "overgrowth_vine", rngWeather);
                if (vIdx >= 0) {
                    const int wlx = pw.cellX_ - sg.originX;
                    const int wly = pw.cellY_ - sg.originY;
                    bool hasH = false;
                    bool hasV = false;
                    ruinGenCountPlannedWallNeighbours(sg, wlx, wly, hasH, hasV);
                    const float faceSign = (rngWeather.below(2) == 0) ? 1.0f : -1.0f;
                    const bool runsY = hasV && !hasH;
                    const float vx = runsY ? (pw.x_ + faceSign * 0.17f) : pw.x_;
                    const float vy = runsY ? pw.y_ : (pw.y_ + faceSign * 0.17f);
                    const float yaw = runsY ? (faceSign > 0.0f ? 90.0f : 270.0f) : (faceSign > 0.0f ? 0.0f : 180.0f);
                    site.props_.push_back(ruinGenMakeProp(rules, vIdx, vx, vy, pw.z_ + 0.15f, yaw, 0.0f, 0.0f,
                                                          rngWeather.range(0.75f, 1.05f), 0.0f, 1.0f, pw.wet_, 0.0f,
                                                          0.0f, DamagedMaterialFlag::None, "mossy_stone", site.seed_,
                                                          true, true, false));
                }
            }
        }
    }

    if (effectiveAge >= rules.fernMinAge_) {
        for (const PlacedFloor& pf : site.floors_) {
            if (pf.roofed_) {
                continue;
            }
            const int lx = pf.cellX_ - sg.originX;
            const int ly = pf.cellY_ - sg.originY;
            if (!sg.inLocal(lx, ly) || sg.blocked[sg.lidx(lx, ly)] != 0 || sg.keepClear[sg.lidx(lx, ly)] != 0) {
                continue;
            }
            const float chance = (pf.intact_ ? 0.10f : 0.34f) * (effectiveAge - rules.fernMinAge_);
            if (rngWeather.unit() < chance) {
                const int fIdx = ruinGenPickPropFromGroup(rules, "overgrowth_fern", rngWeather);
                ruinGenPushPropSafe(grid, rules, site, sg, fIdx, pf.x_ + rngWeather.range(-0.22f, 0.22f),
                                    pf.y_ + rngWeather.range(-0.22f, 0.22f), rngWeather.range(0.0f, 360.0f), 0.0f, 0.0f,
                                    rngWeather.range(0.75f, 1.25f), 0.0f, 0.8f, pf.wet_, 0.0f, 0.0f,
                                    DamagedMaterialFlag::None, "mossy_stone", true, false);
            }
        }
    }

    if (effectiveAge >= rules.rootMinAge_) {
        const int rootTarget = 1 + static_cast<int>(std::floor((effectiveAge - rules.rootMinAge_) * 6.0f));
        for (int r = 0; r < rootTarget; ++r) {
            const float rx = static_cast<float>(sg.originX) + rngWeather.range(1.5f, static_cast<float>(sg.width) - 1.5f);
            const float ry = static_cast<float>(sg.originY) + rngWeather.range(1.5f, static_cast<float>(sg.height) - 1.5f);
            const int lx = static_cast<int>(std::floor(rx)) - sg.originX;
            const int ly = static_cast<int>(std::floor(ry)) - sg.originY;
            if (sg.inLocal(lx, ly) && sg.roofed[sg.lidx(lx, ly)] == 0 && sg.sealedCell[sg.lidx(lx, ly)] == 0) {
                const int rootIdx = ruinGenPickPropFromGroup(rules, "overgrowth_root", rngWeather);
                ruinGenPushPropSafe(grid, rules, site, sg, rootIdx, rx, ry, rngWeather.range(0.0f, 360.0f), 0.0f, 0.0f,
                                    rngWeather.range(0.75f, 1.1f), 0.05f, 0.9f, 0.6f, 0.0f, 0.0f,
                                    DamagedMaterialFlag::None, "mossy_stone", true, false);
            }
        }
    }

    // Wild trees growing straight up through unroofed broken floors on ancient ruins.
    if (effectiveAge >= rules.treeThroughFloorMinAge_) {
        static const char* kTreeDefs[3] = {"Plant_TreeCecropia", "Plant_TreeOak", "Plant_TreePalm"};
        int treesPlaced = 0;
        const int maxTrees = (site.kind_ == RuinKind::OvergrownTemple) ? 4 : 2;
        for (const PlacedFloor& pf : site.floors_) {
            if (treesPlaced >= maxTrees || pf.roofed_ || pf.intact_) {
                continue;
            }
            const int lx = pf.cellX_ - sg.originX;
            const int ly = pf.cellY_ - sg.originY;
            if (!sg.inLocal(lx, ly) || sg.blocked[sg.lidx(lx, ly)] != 0 || sg.keepClear[sg.lidx(lx, ly)] != 0 ||
                sg.sealedCell[sg.lidx(lx, ly)] != 0) {
                continue;
            }
            // Enforce tree clearance from standing walls.
            bool clearOfWalls = true;
            for (const PlacedWall& pw : site.walls_) {
                if (std::hypot(pf.x_ - pw.x_, pf.y_ - pw.y_) < rules.treeWallClearanceM_) {
                    clearOfWalls = false;
                    break;
                }
            }
            if (!clearOfWalls || rngWeather.unit() > 0.22f) {
                continue;
            }
            const char* treeDef = kTreeDefs[rngWeather.below(3)];
            ruinGenPlaceThing(grid, site, sg, treeDef, "", pf.cellX_, pf.cellY_, 1, 1, rngWeather.range(0.0f, 360.0f),
                              250, 1.0f, true, DamagedMaterialFlag::None);
            ++treesPlaced;
        }
    }
}

// Guarantee at least one open breach/doorway reaches every non-sealed interior cell and loot hook.
void ruinGenEnsureWalkability(const TerrainGrid& grid, const RuinRules& rules, RuinSite& site, RuinGenSiteGrid& sg) {
    auto reach = ruinGenComputeReachableFromExterior(sg);
    for (const LootHook& lh : site.lootHooks_) {
        if (lh.sealed_) {
            continue;
        }
        const int lx = lh.cellX_ - sg.originX;
        const int ly = lh.cellY_ - sg.originY;
        if (!sg.inLocal(lx, ly) || reach[sg.lidx(lx, ly)] != 0) {
            continue;
        }
        // Carve a direct walkable path from loot cell to nearest exterior side by removing any blocking wall/thing.
        const int distLeft = lx;
        const int distRight = (sg.width - 1) - lx;
        const int distDown = ly;
        const int distUp = (sg.height - 1) - ly;
        int dx = 0;
        int dy = -1;
        int best = distDown;
        if (distUp < best) {
            best = distUp;
            dx = 0;
            dy = 1;
        }
        if (distLeft < best) {
            best = distLeft;
            dx = -1;
            dy = 0;
        }
        if (distRight < best) {
            dx = 1;
            dy = 0;
        }
        int cx = lx;
        int cy = ly;
        while (sg.inLocal(cx, cy)) {
            const size_t i = sg.lidx(cx, cy);
            if (sg.blocked[i] != 0 && sg.sealedCell[i] == 0) {
                const int gx = sg.originX + cx;
                const int gy = sg.originY + cy;
                site.walls_.erase(std::remove_if(site.walls_.begin(), site.walls_.end(),
                                                 [gx, gy](const PlacedWall& w) { return w.cellX_ == gx && w.cellY_ == gy; }),
                                  site.walls_.end());
                site.things_.erase(std::remove_if(site.things_.begin(), site.things_.end(),
                                                  [gx, gy](const PlacedThing& t) {
                                                      return t.blocksWalk_ && gx >= t.cellX_ && gx < t.cellX_ + t.sizeX_ &&
                                                             gy >= t.cellY_ && gy < t.cellY_ + t.sizeY_;
                                                  }),
                                   site.things_.end());
                sg.blocked[i] = 0;
                sg.wallHeight[i] = 0.0f;
            }
            cx += dx;
            cy += dy;
        }
        (void)grid;
        (void)rules;
        reach = ruinGenComputeReachableFromExterior(sg);
    }
}

// ---------------------------------------------------------------------------
// Archetype Builders (all 10 types)
// ---------------------------------------------------------------------------

void ruinGenBuildLegacyRuin(const TerrainGrid& grid, const RuinRules& rules, RuinSite& site, RuinGenSiteGrid& sg) {
    // Exact MapFeatures.cpp compatibility style: rectangular AncientWall outline, 2 gaps of 2 cells,
    // optional interior partition, ~68% standing walls, Unowned, plus light ground rubble at fallen cells.
    Rng rng(splitMix64(site.seed_ ^ kRuinGenStreamLayout), 1);
    const int w = sg.width;
    const int h = sg.height;
    const bool gapOnX[2] = {rng.below(2) == 0, rng.below(2) == 0};
    const int gapAt[2] = {
        2 + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, (gapOnX[0] ? w : h) - 4)))),
        2 + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, (gapOnX[1] ? w : h) - 4))))};
    const bool gapLow[2] = {rng.below(2) == 0, rng.below(2) == 0};
    const bool partition = rng.unit() < rules.legacyPartitionChance_;
    const int partitionAt = 3 + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, w - 6))));

    for (int dy = 0; dy < h; ++dy) {
        for (int dx = 0; dx < w; ++dx) {
            const bool outline = (dx == 0 || dy == 0 || dx == w - 1 || dy == h - 1);
            const bool inner = partition && dx == partitionAt && !outline;
            const size_t idx = sg.lidx(dx, dy);
            if (!outline && !inner) {
                sg.roomId[idx] = 0;
                continue;
            }
            bool isGap = false;
            for (int g = 0; g < rules.legacyDoorGapCount_; ++g) {
                if (gapOnX[g]
                        ? ((gapLow[g] ? dy == 0 : dy == h - 1) && (dx >= gapAt[g] && dx < gapAt[g] + rules.legacyDoorGapWidth_))
                        : ((gapLow[g] ? dx == 0 : dx == w - 1) && (dy >= gapAt[g] && dy < gapAt[g] + rules.legacyDoorGapWidth_))) {
                    isGap = true;
                }
            }
            if (inner && dy == h / 2) {
                isGap = true;
            }
            const bool standing = !isGap && (static_cast<int>(rng.below(100)) < rules.legacyKeepPercent_);
            const int gx = sg.originX + dx;
            const int gy = sg.originY + dy;
            const float wx = static_cast<float>(gx) + 0.5f;
            const float wy = static_cast<float>(gy) + 0.5f;
            const float wz = effectiveGroundHeight(grid, site.carves_, wx, wy);
            if (standing && ruinGenCellValidForPlacement(grid, rules, gx, gy)) {
                PlacedWall pw{};
                pw.defName_ = rules.legacyWallDef_;
                pw.stuffDef_ = site.materialDef_;
                pw.cellX_ = gx;
                pw.cellY_ = gy;
                pw.x_ = wx;
                pw.y_ = wy;
                pw.z_ = wz;
                pw.heightM_ = rules.fullWallHeightM_;
                pw.thicknessM_ = rules.wallThicknessM_;
                pw.maxHp_ = rules.legacyWallMaxHp_;
                pw.hp_ = static_cast<int>(std::lround(static_cast<float>(pw.maxHp_) * rng.range(0.55f, 0.92f)));
                pw.surfaceGroup_ = "mossy_stone";
                pw.surfaceVariant_ = pickSurfaceVariant(rules, pw.surfaceGroup_, wx, wy, site.seed_);
                pw.moss_ = site.age01_ * 0.5f;
                pw.wet_ = grid.moistureAtCell(gx, gy) * 0.5f;
                pw.isCorner_ = ((dx == 0 || dx == w - 1) && (dy == 0 || dy == h - 1));
                pw.unowned_ = true;
                site.walls_.push_back(pw);
                sg.wallHeight[idx] = pw.heightM_;
                sg.blocked[idx] = 1;
            } else if (!isGap) {
                sg.fallenWall[idx] = 1;
                if (rng.unit() < 0.45f) {
                    const int pIdx = ruinGenPickPropFromGroup(rules, "rubble_masonry", rng);
                    ruinGenPushPropSafe(grid, rules, site, sg, pIdx, wx, wy, rng.range(0.0f, 360.0f), 0.0f, 0.0f,
                                        rng.range(0.6f, 0.9f), 0.02f, site.age01_ * 0.4f, 0.2f, 0.0f, 0.0f,
                                        DamagedMaterialFlag::Damaged, "rubble_ground", false, false);
                }
            } else {
                sg.keepClear[idx] = 1;
            }
        }
    }

    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, RuinKind::LegacyRuin);
    if (arch != nullptr && rng.unit() < arch->lootChance_) {
        const int lx = std::max(2, w / 2 - 1);
        const int ly = std::max(2, h / 2);
        const int gx = sg.originX + lx;
        const int gy = sg.originY + ly;
        const float wx = static_cast<float>(gx) + 0.5f;
        const float wy = static_cast<float>(gy) + 0.5f;
        site.lootHooks_.push_back(LootHook{arch->lootTable_, gx, gy, wx, wy,
                                           effectiveGroundHeight(grid, site.carves_, wx, wy), 140.0f, false});
    }
    ruinGenEnsureWalkability(grid, rules, site, sg);
}

void ruinGenBuildColonyHouse(const TerrainGrid& grid,
                             const RuinRules& rules,
                             const MaterialProfile& mat,
                             const EraProfile& era,
                             RuinSite& site,
                             RuinGenSiteGrid& sg) {
    Rng rng(splitMix64(site.seed_ ^ kRuinGenStreamLayout), 1);
    const int w = sg.width;
    const int h = sg.height;

    // L-shaped or rectangular footprint with interior partition separating living room and bedroom.
    const bool lCut = (w >= 11 && h >= 10 && rng.below(2) == 0);
    const int cutW = lCut ? (w / 3) : 0;
    const int cutH = lCut ? (h / 3) : 0;
    const int splitX = ruinGenClampInt(w / 2, 3, w - 4);

    auto insideFootprint = [&](int lx, int ly) {
        if (lx < 1 || ly < 1 || lx >= w - 1 || ly >= h - 1) {
            return false;
        }
        if (lCut && lx >= (w - 1 - cutW) && ly < (1 + cutH)) {
            return false;
        }
        return true;
    };

    for (int ly = 0; ly < h; ++ly) {
        for (int lx = 0; lx < w; ++lx) {
            if (!insideFootprint(lx, ly)) {
                continue;
            }
            const bool border = !insideFootprint(lx - 1, ly) || !insideFootprint(lx + 1, ly) ||
                                !insideFootprint(lx, ly - 1) || !insideFootprint(lx, ly + 1);
            const size_t idx = sg.lidx(lx, ly);
            if (border) {
                sg.wallPlan[idx] = 1;
                sg.hasFloor[idx] = 1;
            } else if (lx == splitX) {
                sg.wallPlan[idx] = 2;
                sg.hasFloor[idx] = 1;
            } else {
                sg.roomId[idx] = (lx < splitX) ? 0 : 1;
                sg.hasFloor[idx] = 1;
            }
        }
    }

    // Carve front doorway, rear doorway, and interior doorway.
    const int frontDoorX = ruinGenClampInt(2 + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, splitX - 3)))), 2, splitX - 1);
    const int backDoorX = ruinGenClampInt(splitX + 2, 2, w - 3);
    const int innerDoorY = ruinGenClampInt(h / 2, 2, h - 3);
    auto carveDoor = [&](int lx, int ly) {
        if (!sg.inLocal(lx, ly)) {
            return;
        }
        sg.wallPlan[sg.lidx(lx, ly)] = 4;
        sg.keepClear[sg.lidx(lx, ly)] = 1;
        if (sg.inLocal(lx, ly - 1)) sg.keepClear[sg.lidx(lx, ly - 1)] = 1;
        if (sg.inLocal(lx, ly + 1)) sg.keepClear[sg.lidx(lx, ly + 1)] = 1;
    };
    carveDoor(frontDoorX, 1);
    carveDoor(backDoorX, h - 2);
    carveDoor(splitX, innerDoorY);

    // Damage epicentres (often an old hearth/kitchen fire or storm breach).
    std::vector<RuinGenEpicentre> epicentres;
    const int epCount = rules.epicentreMinCount_ +
                        static_cast<int>(rng.below(static_cast<uint32_t>(rules.epicentreMaxCount_ - rules.epicentreMinCount_ + 1)));
    for (int e = 0; e < epCount; ++e) {
        const float ex = static_cast<float>(sg.originX) + rng.range(1.5f, static_cast<float>(w) - 1.5f);
        const float ey = static_cast<float>(sg.originY) + rng.range(1.5f, static_cast<float>(h) - 1.5f);
        epicentres.push_back(RuinGenEpicentre{ex, ey, rng.range(rules.epicentreRadiusMinM_, rules.epicentreRadiusMaxM_),
                                              rng.unit() < era.fireChance_});
    }

    ruinGenApplyStructuralDecayAndWeathering(grid, rules, mat, era, epicentres, false, site, sg);

    // Interior salvageable furniture (RimWorld defs & HP): table, bed, shelf.
    Rng rngFurn(splitMix64(site.seed_ ^ kRuinGenStreamWreck), 1);
    const int bedX = sg.originX + ruinGenClampInt(splitX + 1, 2, w - 4);
    const int bedY = sg.originY + ruinGenClampInt(h - 4, 2, h - 4);
    if (ruinGenCanPlaceThing(grid, rules, sg, bedX, bedY, 1, 2)) {
        ruinGenPlaceThing(grid, site, sg, "Bed", "WoodLog", bedX, bedY, 1, 2, 0.0f, rules.bedHp_,
                          rngFurn.range(0.25f, 0.7f), true, DamagedMaterialFlag::Damaged);
    }
    const int tblX = sg.originX + 2;
    const int tblY = sg.originY + ruinGenClampInt(h / 2, 2, h - 4);
    if (ruinGenCanPlaceThing(grid, rules, sg, tblX, tblY, 1, 2)) {
        ruinGenPlaceThing(grid, site, sg, "Table1x2", "WoodLog", tblX, tblY, 1, 2, 90.0f, rules.table1x2Hp_,
                          rngFurn.range(0.3f, 0.75f), true, DamagedMaterialFlag::Damaged);
    }

    // Loot hook in interior room.
    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, RuinKind::ColonyHouse);
    if (arch != nullptr && rngFurn.unit() < arch->lootChance_) {
        const int gx = sg.originX + ruinGenClampInt(splitX - 1, 2, w - 3);
        const int gy = sg.originY + ruinGenClampInt(h - 3, 2, h - 3);
        const float wx = static_cast<float>(gx) + 0.5f;
        const float wy = static_cast<float>(gy) + 0.5f;
        site.lootHooks_.push_back(LootHook{arch->lootTable_, gx, gy, wx, wy,
                                           effectiveGroundHeight(grid, site.carves_, wx, wy), 180.0f, false});
    }
    ruinGenEnsureWalkability(grid, rules, site, sg);
}

void ruinGenBuildPreWarBunker(const TerrainGrid& grid,
                              const RuinRules& rules,
                              const MaterialProfile& mat,
                              const EraProfile& era,
                              RuinSite& site,
                              RuinGenSiteGrid& sg) {
    Rng rng(splitMix64(site.seed_ ^ kRuinGenStreamLayout), 1);
    const int w = sg.width;
    const int h = sg.height;
    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, RuinKind::PreWarBunker);
    const bool hasVault = (w >= 12 && h >= 10 && arch != nullptr && rng.unit() < arch->ancientDangerChance_);
    const int vaultSplitX = hasVault ? (w - 6) : (w / 2);

    // Outer thick bunker rectangle (margin 2 m for concrete barriers / blast approaches).
    for (int ly = 2; ly < h - 2; ++ly) {
        for (int lx = 2; lx < w - 2; ++lx) {
            const bool outer = (lx == 2 || ly == 2 || lx == w - 3 || ly == h - 3);
            const bool vaultWall = hasVault && (lx == vaultSplitX || ((lx >= vaultSplitX) && outer));
            const size_t idx = sg.lidx(lx, ly);
            if (vaultWall) {
                sg.wallPlan[idx] = 3;
                sg.hasFloor[idx] = 1;
            } else if (outer) {
                sg.wallPlan[idx] = 1;
                sg.hasFloor[idx] = 1;
            } else if (!hasVault && lx == vaultSplitX) {
                sg.wallPlan[idx] = 2;
                sg.hasFloor[idx] = 1;
            } else {
                sg.roomId[idx] = (lx < vaultSplitX) ? 0 : 1;
                sg.hasFloor[idx] = 1;
                if (hasVault && lx > vaultSplitX) {
                    sg.sealedCell[idx] = 1;
                }
            }
        }
    }

    // Blast door entrance on south bunker face + rear firing-slit breach.
    const int entryX = ruinGenClampInt(4, 3, vaultSplitX - 1);
    sg.wallPlan[sg.lidx(entryX, 2)] = 4;
    sg.wallPlan[sg.lidx(entryX + 1, 2)] = 4;
    sg.keepClear[sg.lidx(entryX, 2)] = 1;
    sg.keepClear[sg.lidx(entryX + 1, 2)] = 1;
    sg.keepClear[sg.lidx(entryX, 1)] = 1;
    sg.keepClear[sg.lidx(entryX, 3)] = 1;
    if (!hasVault) {
        sg.wallPlan[sg.lidx(vaultSplitX, h / 2)] = 4;
        sg.keepClear[sg.lidx(vaultSplitX, h / 2)] = 1;
    }

    // Blast epicentre near the unsealed front corner so the bunker looks shelled, not random.
    std::vector<RuinGenEpicentre> epicentres;
    epicentres.push_back(RuinGenEpicentre{static_cast<float>(sg.originX + 3),
                                          static_cast<float>(sg.originY + h - 3),
                                          rng.range(3.0f, 4.8f), rng.unit() < era.fireChance_});
    if (rng.below(2) == 0) {
        epicentres.push_back(RuinGenEpicentre{static_cast<float>(sg.originX + entryX),
                                              static_cast<float>(sg.originY + 2),
                                              rng.range(2.2f, 3.6f), false});
    }

    ruinGenApplyStructuralDecayAndWeathering(grid, rules, mat, era, epicentres, hasVault, site, sg);

    // Jammed blast door prop beside entrance + exterior concrete barriers.
    Rng rngW(splitMix64(site.seed_ ^ kRuinGenStreamWreck), 1);
    const int blastDoorIdx = ruinGenFindPropByKind(rules, "Ruin_BunkerBlastDoor_Jammed");
    if (blastDoorIdx >= 0) {
        ruinGenPushPropSafe(grid, rules, site, sg, blastDoorIdx, static_cast<float>(sg.originX + entryX) + 1.6f,
                            static_cast<float>(sg.originY + 2) + 0.5f, 18.0f, 6.0f, 0.0f, 0.95f, 0.02f,
                            site.age01_ * 0.35f, 0.4f, 0.2f, 0.7f, DamagedMaterialFlag::Damaged, "rusted_metal", false,
                            false);
    }

    const int barrierIdx = ruinGenPickPropFromGroup(rules, "barricade_prop", rngW);
    for (int b = 0; b < 2; ++b) {
        const float bx = static_cast<float>(sg.originX + 2 + b * 4) + 1.0f;
        const float by = static_cast<float>(sg.originY) + 0.9f;
        ruinGenPushPropSafe(grid, rules, site, sg, barrierIdx, bx, by, rngW.range(-12.0f, 12.0f), 0.0f, 0.0f, 0.9f,
                            0.02f, site.age01_ * 0.4f, 0.3f, 0.15f, 0.1f, DamagedMaterialFlag::Damaged,
                            "weathered_concrete", false, true);
    }

    // Sealed Ancient Danger vault contents: CryptosleepCaskets + DangerRoomHook + AncientDanger loot.
    if (hasVault) {
        int caskets = 0;
        for (int cy = 4; cy < h - 4 && caskets < 3; cy += 2) {
            const int gx = sg.originX + vaultSplitX + 2;
            const int gy = sg.originY + cy;
            if (ruinGenCanPlaceThing(grid, rules, sg, gx, gy, 1, 2)) {
                ruinGenPlaceThing(grid, site, sg, "CryptosleepCasket", "Steel", gx, gy, 1, 2, 0.0f,
                                  rules.cryptosleepCasketHp_, 0.92f, true, DamagedMaterialFlag::None);
                ++caskets;
            }
        }
        const int lx = sg.originX + vaultSplitX + 1;
        const int ly = sg.originY + h / 2;
        const float wx = static_cast<float>(lx) + 0.5f;
        const float wy = static_cast<float>(ly) + 0.5f;
        site.lootHooks_.push_back(LootHook{"AncientDanger", lx, ly, wx, wy,
                                           effectiveGroundHeight(grid, site.carves_, wx, wy), 450.0f, true});
        site.dangerHooks_.push_back(DangerRoomHook{"AncientDanger", sg.originX + vaultSplitX, sg.originY + 2,
                                                   (w - 2) - vaultSplitX, h - 4, caskets, sg.originX + vaultSplitX,
                                                   sg.originY + h / 2});
    } else if (arch != nullptr && rngW.unit() < arch->lootChance_) {
        const int gx = sg.originX + ruinGenClampInt(w - 5, 3, w - 4);
        const int gy = sg.originY + h / 2;
        const float wx = static_cast<float>(gx) + 0.5f;
        const float wy = static_cast<float>(gy) + 0.5f;
        site.lootHooks_.push_back(LootHook{arch->lootTable_, gx, gy, wx, wy,
                                           effectiveGroundHeight(grid, site.carves_, wx, wy), 260.0f, false});
    }
    ruinGenEnsureWalkability(grid, rules, site, sg);
}

void ruinGenBuildOvergrownTemple(const TerrainGrid& grid,
                                 const RuinRules& rules,
                                 const MaterialProfile& mat,
                                 const EraProfile& era,
                                 RuinSite& site,
                                 RuinGenSiteGrid& sg) {
    Rng rng(splitMix64(site.seed_ ^ kRuinGenStreamLayout), 1);
    const int w = sg.width;
    const int h = sg.height;

    // Courtyard colonnade on south half + inner stone sanctum on north half.
    const int sanctumY0 = h / 2 - 1;
    for (int ly = 1; ly < h - 1; ++ly) {
        for (int lx = 1; lx < w - 1; ++lx) {
            const size_t idx = sg.lidx(lx, ly);
            sg.hasFloor[idx] = 1;
            const bool outer = (lx == 1 || lx == w - 2 || ly == h - 2 || ly == 1);
            if (ly >= sanctumY0) {
                if (lx == 1 || lx == w - 2 || ly == h - 2 || ly == sanctumY0) {
                    sg.wallPlan[idx] = 1;
                } else {
                    sg.roomId[idx] = 1;
                }
            } else {
                if (!outer) {
                    sg.roomId[idx] = 0;
                }
            }
        }
    }

    // Wide grand portal into the sanctum.
    const int midX = w / 2;
    sg.wallPlan[sg.lidx(midX, sanctumY0)] = 4;
    sg.wallPlan[sg.lidx(midX - 1, sanctumY0)] = 4;
    sg.keepClear[sg.lidx(midX, sanctumY0)] = 1;
    sg.keepClear[sg.lidx(midX - 1, sanctumY0)] = 1;
    sg.keepClear[sg.lidx(midX, sanctumY0 - 1)] = 1;
    sg.keepClear[sg.lidx(midX, sanctumY0 + 1)] = 1;

    std::vector<RuinGenEpicentre> epicentres;
    epicentres.push_back(RuinGenEpicentre{static_cast<float>(sg.originX + 2),
                                          static_cast<float>(sg.originY + h - 3),
                                          rng.range(3.2f, 5.2f), false});
    epicentres.push_back(RuinGenEpicentre{static_cast<float>(sg.originX + w - 3),
                                          static_cast<float>(sg.originY + sanctumY0),
                                          rng.range(2.8f, 4.4f), false});

    ruinGenApplyStructuralDecayAndWeathering(grid, rules, mat, era, epicentres, false, site, sg);

    // Flanking stone columns along the courtyard colonnade + broken temple altar in the sanctum.
    Rng rngT(splitMix64(site.seed_ ^ kRuinGenStreamWreck), 1);
    const int pillarIdx = ruinGenFindPropByKind(rules, "Ruin_StainedPillar_A");
    for (int ly = 2; ly < sanctumY0; ly += 3) {
        const int colXs[2] = {2, w - 3};
        for (int cxOff : colXs) {
            const int gx = sg.originX + cxOff;
            const int gy = sg.originY + ly;
            if (rngT.unit() < 0.75f && ruinGenCanPlaceThing(grid, rules, sg, gx, gy, 1, 1)) {
                ruinGenPlaceThing(grid, site, sg, "Column", mat.defName_, gx, gy, 1, 1, 0.0f, rules.columnHp_,
                                  rngT.range(0.35f, 0.85f), true, DamagedMaterialFlag::Damaged);
            } else if (pillarIdx >= 0) {
                ruinGenPushPropSafe(grid, rules, site, sg, pillarIdx, static_cast<float>(gx) + 0.5f,
                                    static_cast<float>(gy) + 0.5f, rngT.range(0.0f, 360.0f),
                                    rngT.range(65.0f, 85.0f), 0.0f, 0.85f, 0.1f, 0.85f, 0.5f, 0.0f, 0.0f,
                                    DamagedMaterialFlag::Damaged, "mossy_stone", false, false);
            }
        }
    }

    const int altarIdx = ruinGenFindPropByKind(rules, "Ruin_TempleAltar_Broken");
    if (altarIdx >= 0) {
        ruinGenPushPropSafe(grid, rules, site, sg, altarIdx, static_cast<float>(sg.originX + midX),
                            static_cast<float>(sg.originY + h - 4) + 0.5f, 0.0f, 0.0f, rngT.range(-5.0f, 5.0f), 1.0f,
                            0.02f, 0.8f, 0.5f, 0.0f, 0.0f, DamagedMaterialFlag::Damaged, "mossy_stone", false, true);
    }

    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, RuinKind::OvergrownTemple);
    if (arch != nullptr && rngT.unit() < arch->lootChance_) {
        const int gx = sg.originX + midX;
        const int gy = sg.originY + sanctumY0 + 2;
        const float wx = static_cast<float>(gx) + 0.5f;
        const float wy = static_cast<float>(gy) + 0.5f;
        site.lootHooks_.push_back(LootHook{arch->lootTable_, gx, gy, wx, wy,
                                           effectiveGroundHeight(grid, site.carves_, wx, wy), 280.0f, false});
    }
    ruinGenEnsureWalkability(grid, rules, site, sg);
}

void ruinGenBuildIndustrialYard(const TerrainGrid& grid,
                                const RuinRules& rules,
                                const MaterialProfile& mat,
                                const EraProfile& era,
                                RuinSite& site,
                                RuinGenSiteGrid& sg) {
    Rng rng(splitMix64(site.seed_ ^ kRuinGenStreamLayout), 1);
    const int w = sg.width;
    const int h = sg.height;

    // Warehouse bay on west half + open fenced asphalt yard on east half.
    const int shedW = ruinGenClampInt(w / 2 + 1, 6, w - 5);
    for (int ly = 1; ly < h - 1; ++ly) {
        for (int lx = 1; lx < w - 1; ++lx) {
            const size_t idx = sg.lidx(lx, ly);
            sg.hasFloor[idx] = 1;
            if (lx < shedW && ly >= 1 && ly <= h - 2) {
                const bool wallCell = (lx == 1 || lx == shedW - 1 || ly == 1 || ly == h - 2);
                if (wallCell) {
                    sg.wallPlan[idx] = 1;
                } else {
                    sg.roomId[idx] = 0;
                }
            }
        }
    }

    // Wide loading bay door facing the yard + south exit.
    const int bayY = h / 2;
    sg.wallPlan[sg.lidx(shedW - 1, bayY)] = 4;
    sg.wallPlan[sg.lidx(shedW - 1, bayY - 1)] = 4;
    sg.keepClear[sg.lidx(shedW - 1, bayY)] = 1;
    sg.keepClear[sg.lidx(shedW - 1, bayY - 1)] = 1;
    sg.keepClear[sg.lidx(shedW, bayY)] = 1;
    sg.keepClear[sg.lidx(shedW - 2, bayY)] = 1;
    sg.wallPlan[sg.lidx(3, 1)] = 4;
    sg.keepClear[sg.lidx(3, 1)] = 1;

    std::vector<RuinGenEpicentre> epicentres;
    epicentres.push_back(RuinGenEpicentre{static_cast<float>(sg.originX + shedW - 1),
                                          static_cast<float>(sg.originY + h - 2),
                                          rng.range(3.0f, 4.6f), rng.unit() < era.fireChance_});

    ruinGenApplyStructuralDecayAndWeathering(grid, rules, mat, era, epicentres, false, site, sg);

    // Industrial hardware: dead ChemfuelGenerator, Battery, Shelf inside shed; barrels, pipes, scaffolding, pallets in yard.
    Rng rngI(splitMix64(site.seed_ ^ kRuinGenStreamWreck), 1);
    const int genX = sg.originX + 2;
    const int genY = sg.originY + h - 5;
    if (ruinGenCanPlaceThing(grid, rules, sg, genX, genY, 2, 2)) {
        ruinGenPlaceThing(grid, site, sg, "ChemfuelGenerator", "Steel", genX, genY, 2, 2, 0.0f, rules.generatorHp_,
                          rngI.range(0.2f, 0.6f), true, DamagedMaterialFlag::Burnt);
    }
    const int batX = sg.originX + 2;
    const int batY = sg.originY + 3;
    if (ruinGenCanPlaceThing(grid, rules, sg, batX, batY, 1, 2)) {
        ruinGenPlaceThing(grid, site, sg, "Battery", "Steel", batX, batY, 1, 2, 0.0f, rules.batteryHp_,
                          rngI.range(0.2f, 0.65f), true, DamagedMaterialFlag::Damaged);
    }

    // Yard props: rusted barrels, concrete pipes, scaffolding, pallet tarp, broken iron fence segments.
    const int barrelA = ruinGenFindPropByKind(rules, "Ind_RustyBarrel_A");
    const int barrelB = ruinGenFindPropByKind(rules, "Ind_RustyBarrel_B");
    const int pipeIdx = ruinGenFindPropByKind(rules, "Ind_ConcretePipe_A");
    const int scaffIdx = ruinGenFindPropByKind(rules, "Ind_Scaffolding_A");
    const int palletIdx = ruinGenFindPropByKind(rules, "Ind_PalletTarp_A");
    const int fenceIdx = ruinGenFindPropByKind(rules, "Ind_IronFence_A");

    for (int i = 0; i < 6; ++i) {
        const float px = static_cast<float>(sg.originX + shedW) + rngI.range(1.0f, static_cast<float>(w - shedW) - 1.5f);
        const float py = static_cast<float>(sg.originY) + rngI.range(1.5f, static_cast<float>(h) - 1.5f);
        const int pick = (i == 0 && pipeIdx >= 0) ? pipeIdx
                         : (i == 1 && scaffIdx >= 0) ? scaffIdx
                         : (i == 2 && palletIdx >= 0) ? palletIdx
                         : ((rngI.below(2) == 0) ? barrelA : barrelB);
        ruinGenPushPropSafe(grid, rules, site, sg, pick, px, py, rngI.range(0.0f, 360.0f), 0.0f, 0.0f,
                            rngI.range(0.85f, 1.1f), 0.01f, site.age01_ * 0.35f, 0.4f, 0.3f, 0.85f,
                            DamagedMaterialFlag::Damaged, "rusted_metal", false, true);
    }

    // Perimeter rusted fence along east edge with breach gaps.
    if (fenceIdx >= 0) {
        for (int ly = 2; ly < h - 2; ly += 3) {
            if (rngI.unit() < 0.65f) {
                ruinGenPushPropSafe(grid, rules, site, sg, fenceIdx, static_cast<float>(sg.originX + w - 1) - 0.3f,
                                    static_cast<float>(sg.originY + ly) + 0.5f, 90.0f + rngI.range(-6.0f, 6.0f),
                                    rngI.range(-5.0f, 5.0f), 0.0f, 1.0f, 0.0f, site.age01_ * 0.3f, 0.4f, 0.1f, 0.85f,
                                    DamagedMaterialFlag::Damaged, "rusted_metal", false, true);
            }
        }
    }

    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, RuinKind::IndustrialYard);
    if (arch != nullptr && rngI.unit() < arch->lootChance_) {
        const int gx = sg.originX + ruinGenClampInt(shedW - 3, 2, shedW - 2);
        const int gy = sg.originY + bayY;
        const float wx = static_cast<float>(gx) + 0.5f;
        const float wy = static_cast<float>(gy) + 0.5f;
        site.lootHooks_.push_back(LootHook{arch->lootTable_, gx, gy, wx, wy,
                                           effectiveGroundHeight(grid, site.carves_, wx, wy), 240.0f, false});
    }
    ruinGenEnsureWalkability(grid, rules, site, sg);
}

void ruinGenBuildDerelictOutpost(const TerrainGrid& grid,
                                 const RuinRules& rules,
                                 const MaterialProfile& mat,
                                 const EraProfile& era,
                                 RuinSite& site,
                                 RuinGenSiteGrid& sg) {
    Rng rng(splitMix64(site.seed_ ^ kRuinGenStreamLayout), 1);
    const int w = sg.width;
    const int h = sg.height;

    // Guardhouse centred inside a sandbag/barricade firing perimeter.
    const int gx0 = 3;
    const int gy0 = 3;
    const int gx1 = w - 4;
    const int gy1 = h - 4;
    for (int ly = gy0; ly <= gy1; ++ly) {
        for (int lx = gx0; lx <= gx1; ++lx) {
            const size_t idx = sg.lidx(lx, ly);
            sg.hasFloor[idx] = 1;
            if (lx == gx0 || lx == gx1 || ly == gy0 || ly == gy1) {
                sg.wallPlan[idx] = 1;
            } else {
                sg.roomId[idx] = 0;
            }
        }
    }
    const int doorX = (gx0 + gx1) / 2;
    sg.wallPlan[sg.lidx(doorX, gy0)] = 4;
    sg.wallPlan[sg.lidx(doorX, gy1)] = 4;
    sg.keepClear[sg.lidx(doorX, gy0)] = 1;
    sg.keepClear[sg.lidx(doorX, gy0 - 1)] = 1;
    sg.keepClear[sg.lidx(doorX, gy1)] = 1;
    sg.keepClear[sg.lidx(doorX, gy1 + 1)] = 1;

    std::vector<RuinGenEpicentre> epicentres;
    epicentres.push_back(RuinGenEpicentre{static_cast<float>(sg.originX + gx1),
                                          static_cast<float>(sg.originY + gy0 + 1),
                                          rng.range(2.6f, 4.2f), rng.unit() < era.fireChance_});

    ruinGenApplyStructuralDecayAndWeathering(grid, rules, mat, era, epicentres, false, site, sg);

    // Perimeter Sandbags + Barricades + dead MiniTurret + military crates.
    Rng rngO(splitMix64(site.seed_ ^ kRuinGenStreamWreck), 1);
    for (int lx = 1; lx < w - 1; ++lx) {
        if (std::abs(lx - doorX) <= 1) {
            continue;
        }
        if (rngO.unit() < 0.62f && ruinGenCanPlaceThing(grid, rules, sg, sg.originX + lx, sg.originY + 1, 1, 1)) {
            const bool isBag = (rngO.below(2) == 0);
            ruinGenPlaceThing(grid, site, sg, isBag ? "Sandbags" : "Barricade", isBag ? "" : "Steel",
                              sg.originX + lx, sg.originY + 1, 1, 1, 0.0f,
                              isBag ? rules.sandbagsHp_ : rules.barricadeHp_, rngO.range(0.25f, 0.75f), true,
                              DamagedMaterialFlag::Damaged);
        }
    }
    // Dead turret at corner firing point.
    if (ruinGenCanPlaceThing(grid, rules, sg, sg.originX + 1, sg.originY + h - 2, 1, 1)) {
        ruinGenPlaceThing(grid, site, sg, "Turret_Mini", "Steel", sg.originX + 1, sg.originY + h - 2, 1, 1, 45.0f,
                          rules.miniTurretHp_, rngO.range(0.15f, 0.45f), true, DamagedMaterialFlag::Burnt);
    }

    const int crateA = ruinGenFindPropByKind(rules, "Mil_WoodenCrate_A");
    const int crateB = ruinGenFindPropByKind(rules, "Mil_WoodenCrate_B");
    for (int c = 0; c < 3; ++c) {
        const float px = static_cast<float>(sg.originX + gx0 + 1) + rngO.range(0.5f, static_cast<float>(gx1 - gx0 - 2));
        const float py = static_cast<float>(sg.originY + gy0 + 1) + rngO.range(0.5f, static_cast<float>(gy1 - gy0 - 2));
        ruinGenPushPropSafe(grid, rules, site, sg, (c % 2 == 0) ? crateA : crateB, px, py,
                            rngO.range(0.0f, 360.0f), 0.0f, 0.0f, rngO.range(0.85f, 1.05f), 0.0f, site.age01_ * 0.3f,
                            0.35f, 0.25f, 0.3f, DamagedMaterialFlag::Damaged, "broken_plaster", false, false);
    }

    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, RuinKind::DerelictOutpost);
    if (arch != nullptr && rngO.unit() < arch->lootChance_) {
        const int gx = sg.originX + doorX;
        const int gy = sg.originY + (gy0 + gy1) / 2;
        const float wx = static_cast<float>(gx) + 0.5f;
        const float wy = static_cast<float>(gy) + 0.5f;
        site.lootHooks_.push_back(LootHook{arch->lootTable_, gx, gy, wx, wy,
                                           effectiveGroundHeight(grid, site.carves_, wx, wy), 250.0f, false});
    }
    ruinGenEnsureWalkability(grid, rules, site, sg);
}

void ruinGenBuildCrashSite(const TerrainGrid& grid,
                           const RuinRules& rules,
                           const EraProfile& era,
                           RuinSite& site,
                           RuinGenSiteGrid& sg) {
    Rng rng(splitMix64(site.seed_ ^ kRuinGenStreamWreck), 1);
    Rng rngW(splitMix64(site.seed_ ^ kRuinGenStreamWeather), 2);

    // Approach direction along the site's long axis (small seeded jitter so footprint fits cleanly).
    const float approachDeg = rng.range(-14.0f, 14.0f) + (rng.below(2) == 0 ? 0.0f : 180.0f);
    site.approachYawDeg_ = approachDeg;
    const float rad = approachDeg * kRuinGenDegToRad;
    const float fwdX = std::cos(rad);
    const float fwdY = std::sin(rad);
    const float rightX = -fwdY;
    const float rightY = fwdX;

    const float maxLen = static_cast<float>(sg.width) * 0.72f;
    const float trenchLen = std::min(maxLen, rng.range(rules.trenchLengthMinM_, rules.trenchLengthMaxM_));
    const float halfW = 0.5f * rng.range(rules.trenchWidthMinM_, rules.trenchWidthMaxM_);
    const float maxDepth = rng.range(rules.trenchDepthMinM_, rules.trenchDepthMaxM_);
    const float bermH = rng.range(rules.bermHeightMinM_, rules.bermHeightMaxM_);

    // Resting hull sits near the forward head of the trench; approach trails behind (-fwd).
    const float hullX = site.centerX_ + fwdX * (trenchLen * 0.24f);
    const float hullY = site.centerY_ + fwdY * (trenchLen * 0.24f);

    // Pass 1: Carve gouge trench + raised displaced-earth berms along approach vector.
    for (int ly = 0; ly < sg.height; ++ly) {
        for (int lx = 0; lx < sg.width; ++lx) {
            const int gx = sg.originX + lx;
            const int gy = sg.originY + ly;
            if (!ruinGenCellValidForPlacement(grid, rules, gx, gy)) {
                continue;
            }
            const float wx = static_cast<float>(gx) + 0.5f;
            const float wy = static_cast<float>(gy) + 0.5f;
            const float relX = wx - hullX;
            const float relY = wy - hullY;
            // s <= 0 is behind hull along approach; s in [-trenchLen, +2.5]
            const float s = relX * fwdX + relY * fwdY;
            const float t = relX * rightX + relY * rightY;
            if (s < -trenchLen || s > 3.0f) {
                continue;
            }
            // Longitudinal profile: deepens as the hull plows in, peaks near hull, steep dirt wall in front.
            const float u = ruinGenClamp((s + trenchLen) / trenchLen, 0.0f, 1.0f);
            const float longFactor = (s <= 0.0f) ? std::pow(u, 0.75f) : std::max(0.0f, 1.0f - (s / 3.0f));
            const float curHalfW = halfW * (0.55f + 0.45f * u);
            const float absT = std::abs(t);
            if (absT < curHalfW) {
                const float cross = 1.0f - (absT / curHalfW) * (absT / curHalfW);
                const float dz = -maxDepth * longFactor * cross;
                const float scorch = ruinGenClamp(0.85f * longFactor * cross, 0.0f, 1.0f);
                ruinGenAddCarve(site.carves_, gx, gy, dz, scorch);
            } else if (absT < curHalfW + 1.8f) {
                const float bermU = 1.0f - (absT - curHalfW) / 1.8f;
                const float dz = bermH * longFactor * std::sin(bermU * kRuinGenPi);
                ruinGenAddCarve(site.carves_, gx, gy, dz, 0.25f * longFactor * bermU);
            }
        }
    }

    // Pass 2: Place primary wrecked spacecraft / shuttle / gunship at head of trench (reusing existing models!).
    const uint32_t craftChoice = rng.below(3);
    int primaryIdx = -1;
    if (craftChoice == 0) {
        primaryIdx = ruinGenFindPropByKind(rules, "Wreck_Shuttle_VTOL");
    } else if (craftChoice == 1) {
        primaryIdx = ruinGenFindPropByKind(rules, "Wreck_Gunship_Kestrel");
    } else {
        primaryIdx = ruinGenFindPropByKind(rules, "Wreck_ShipHull_Section");
    }
    const float hullPitch = rng.range(rules.hullPitchMinDeg_, rules.hullPitchMaxDeg_);
    const float hullRoll = rng.range(rules.hullRollMinDeg_, rules.hullRollMaxDeg_) * (rng.below(2) == 0 ? 1.0f : -1.0f);
    const float hullSink = rng.range(rules.hullSinkMinM_, rules.hullSinkMaxM_);
    if (primaryIdx >= 0) {
        const float gz = effectiveGroundHeight(grid, site.carves_, hullX, hullY);
        site.props_.push_back(ruinGenMakeProp(rules, primaryIdx, hullX, hullY, gz, approachDeg, hullPitch, hullRoll,
                                              1.0f, hullSink, site.age01_ * 0.45f * era.overgrowthMult_, 0.35f,
                                              rules.maxSootOnBurntWreck_, 0.65f, DamagedMaterialFlag::Burnt,
                                              "scorched_paint", site.seed_, false, false, true));
        sg.registerSolidProp(hullX, hullY, 3.2f);
    }

    // If ship hull section, also place detached ship engine section + structural beam nearby.
    if (craftChoice == 2) {
        const int engIdx = ruinGenFindPropByKind(rules, "Wreck_ShipEngine_Section");
        const float ex = hullX - fwdX * 6.5f + rightX * rng.range(-2.5f, 2.5f);
        const float ey = hullY - fwdY * 6.5f + rightY * rng.range(-2.5f, 2.5f);
        ruinGenPushPropSafe(grid, rules, site, sg, engIdx, ex, ey, approachDeg + rng.range(-35.0f, 35.0f),
                            rng.range(-12.0f, 12.0f), rng.range(-22.0f, 22.0f), 1.0f, 0.22f, site.age01_ * 0.4f, 0.3f,
                            0.88f, 0.7f, DamagedMaterialFlag::Burnt, "scorched_paint", false, true);
    }

    // Pass 3: Fan-shaped debris field trailing along the approach corridor (ship chunks, hull ribs, slag, cargo pod).
    const int debrisCount =
        rules.debrisCountMin_ +
        static_cast<int>(rng.below(static_cast<uint32_t>(rules.debrisCountMax_ - rules.debrisCountMin_ + 1)));
    const int sootIdx = ruinGenFindPropByKind(rules, "Ruin_SootPatch_A");
    for (int d = 0; d < debrisCount; ++d) {
        const float along = rng.range(3.2f, trenchLen * 0.95f);
        const float fanSpan = std::tan(rules.debrisSpreadAngleDeg_ * kRuinGenDegToRad) * along;
        const float lateral = rng.range(-std::min(fanSpan, static_cast<float>(sg.height) * 0.42f),
                                        std::min(fanSpan, static_cast<float>(sg.height) * 0.42f));
        const float dx = hullX - fwdX * along + rightX * lateral;
        const float dy = hullY - fwdY * along + rightY * lateral;
        const int gx = static_cast<int>(std::floor(dx));
        const int gy = static_cast<int>(std::floor(dy));

        if (d < 3 && ruinGenCanPlaceThing(grid, rules, sg, gx, gy, 2, 2)) {
            ruinGenPlaceThing(grid, site, sg, "ShipChunk", "Steel", gx, gy, 2, 2, rng.range(0.0f, 360.0f),
                              rules.shipChunkHp_, rng.range(0.35f, 0.8f), true, DamagedMaterialFlag::Burnt);
            continue;
        }
        const int pIdx = (rng.below(3) == 0) ? ruinGenPickPropFromGroup(rules, "rubble_metal", rng)
                                             : ruinGenPickPropFromGroup(rules, "wreck_ship_debris", rng);
        ruinGenPushPropSafe(grid, rules, site, sg, pIdx, dx, dy, approachDeg + rng.range(-75.0f, 75.0f),
                            rng.range(-15.0f, 15.0f), rng.range(-20.0f, 20.0f), rng.range(0.65f, 1.05f), 0.08f,
                            site.age01_ * 0.4f, 0.3f, 0.85f, 0.72f, DamagedMaterialFlag::Burnt, "scorched_paint", false,
                            false);
    }

    // Scorch trail decals along trench.
    if (sootIdx >= 0) {
        for (int s = 0; s < 4; ++s) {
            const float along = 1.5f + static_cast<float>(s) * (trenchLen * 0.22f);
            const float sx = hullX - fwdX * along;
            const float sy = hullY - fwdY * along;
            ruinGenPushPropSafe(grid, rules, site, sg, sootIdx, sx, sy, approachDeg, 0.0f, 0.0f,
                                rngW.range(1.1f, 1.8f), 0.0f, 0.0f, 0.2f, 0.9f, 0.0f, DamagedMaterialFlag::Burnt,
                                "scorched_paint", true, false);
        }
    }

    // CargoPod / SupplyCache loot hook in the debris trail.
    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, RuinKind::CrashSite);
    if (arch != nullptr && rng.unit() < arch->lootChance_) {
        const float lx = hullX - fwdX * 5.0f + rightX * 3.0f;
        const float ly = hullY - fwdY * 5.0f + rightY * 3.0f;
        const int gx = static_cast<int>(std::floor(lx));
        const int gy = static_cast<int>(std::floor(ly));
        if (ruinGenCellValidForPlacement(grid, rules, gx, gy)) {
            site.lootHooks_.push_back(LootHook{arch->lootTable_, gx, gy, lx, ly,
                                               effectiveGroundHeight(grid, site.carves_, lx, ly), 320.0f, false});
        }
    }
}

void ruinGenBuildVehicleWreck(const TerrainGrid& grid,
                              const RuinRules& rules,
                              const EraProfile& era,
                              RuinSite& site,
                              RuinGenSiteGrid& sg) {
    Rng rng(splitMix64(site.seed_ ^ kRuinGenStreamWreck), 1);
    Rng rngW(splitMix64(site.seed_ ^ kRuinGenStreamWeather), 2);

    const float yawDeg = rng.range(0.0f, 360.0f);
    site.approachYawDeg_ = yawDeg;
    const int vehIdx = ruinGenPickPropFromGroup(rules, "wreck_vehicle", rng);
    const float pitch = rng.range(rules.vehPitchMinDeg_, rules.vehPitchMaxDeg_);
    const float roll = rng.range(rules.vehRollMinDeg_, rules.vehRollMaxDeg_) * (rng.below(2) == 0 ? 1.0f : -1.0f);
    const float sink = rng.range(rules.vehSinkMinM_, rules.vehSinkMaxM_);

    if (vehIdx >= 0) {
        const float gz = effectiveGroundHeight(grid, site.carves_, site.centerX_, site.centerY_);
        site.props_.push_back(ruinGenMakeProp(rules, vehIdx, site.centerX_, site.centerY_, gz, yawDeg, pitch, roll,
                                              1.0f, sink, site.age01_ * 0.5f * era.overgrowthMult_, 0.3f,
                                              rules.maxSootOnBurntWreck_, 0.85f, DamagedMaterialFlag::Burnt,
                                              "scorched_paint", site.seed_, false, false, true));
        sg.registerSolidProp(site.centerX_, site.centerY_, 2.2f);
    }

    // Scorch patch under chassis + detached weathered tires + slag steel chunks + wind drift banked on windward side.
    const int sootIdx = ruinGenFindPropByKind(rules, "Ruin_SootPatch_A");
    if (sootIdx >= 0) {
        ruinGenPushPropSafe(grid, rules, site, sg, sootIdx, site.centerX_, site.centerY_, yawDeg, 0.0f, 0.0f, 1.6f,
                            0.0f, 0.0f, 0.2f, 0.92f, 0.0f, DamagedMaterialFlag::Burnt, "scorched_paint", true, false);
    }

    const int tireIdx = ruinGenFindPropByKind(rules, "Ind_WeatheredTire_A");
    for (int t = 0; t < 2; ++t) {
        if (tireIdx >= 0 && rng.unit() < rules.vehDetachedTireChance_) {
            const float ang = rng.range(0.0f, 2.0f * kRuinGenPi);
            const float dist = rng.range(2.4f, 4.2f);
            ruinGenPushPropSafe(grid, rules, site, sg, tireIdx, site.centerX_ + std::cos(ang) * dist,
                                site.centerY_ + std::sin(ang) * dist, rng.range(0.0f, 360.0f), 0.0f, 0.0f, 1.0f, 0.03f,
                                site.age01_ * 0.4f, 0.3f, 0.7f, 0.0f, DamagedMaterialFlag::Burnt, "scorched_paint",
                                false, false);
        }
    }

    const int slagCount =
        rules.vehSlagCountMin_ +
        static_cast<int>(rng.below(static_cast<uint32_t>(rules.vehSlagCountMax_ - rules.vehSlagCountMin_ + 1)));
    const int slagIdx = ruinGenFindPropByKind(rules, "Rubble_ChunkSlagSteel");
    for (int s = 0; s < slagCount; ++s) {
        const float ang = rng.range(0.0f, 2.0f * kRuinGenPi);
        const float dist = rng.range(2.2f, 4.4f);
        ruinGenPushPropSafe(grid, rules, site, sg, slagIdx, site.centerX_ + std::cos(ang) * dist,
                            site.centerY_ + std::sin(ang) * dist, rng.range(0.0f, 360.0f), 0.0f, 0.0f,
                            rng.range(0.8f, 1.2f), 0.02f, site.age01_ * 0.4f, 0.3f, 0.8f, 0.9f,
                            DamagedMaterialFlag::Burnt, "rusted_metal", false, false);
    }

    // Windward sand/mud drift banked against vehicle chassis.
    const int driftIdx = ruinGenFindPropByKind(rules, "Ruin_WindDrift_SandMud");
    if (driftIdx >= 0) {
        const float wr = site.windDirDeg_ * kRuinGenDegToRad;
        ruinGenPushPropSafe(grid, rules, site, sg, driftIdx, site.centerX_ + std::cos(wr) * 1.9f,
                            site.centerY_ + std::sin(wr) * 1.9f, site.windDirDeg_, 0.0f, 0.0f, 1.25f, 0.02f,
                            site.age01_ * 0.3f, 0.4f, 0.0f, 0.0f, DamagedMaterialFlag::None, "rubble_ground", true,
                            false);
    }

    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, RuinKind::VehicleWreck);
    if (arch != nullptr && rngW.unit() < arch->lootChance_) {
        const float lx = site.centerX_ + 2.6f;
        const float ly = site.centerY_ - 1.5f;
        const int gx = static_cast<int>(std::floor(lx));
        const int gy = static_cast<int>(std::floor(ly));
        if (ruinGenCellValidForPlacement(grid, rules, gx, gy)) {
            site.lootHooks_.push_back(LootHook{arch->lootTable_, gx, gy, lx, ly,
                                               effectiveGroundHeight(grid, site.carves_, lx, ly), 150.0f, false});
        }
    }
}

void ruinGenBuildMechWreck(const TerrainGrid& grid,
                           const RuinRules& rules,
                           const EraProfile& era,
                           RuinSite& site,
                           RuinGenSiteGrid& sg) {
    Rng rng(splitMix64(site.seed_ ^ kRuinGenStreamWreck), 1);

    // Impact hollow beneath the downed Remnant war machine.
    const float hRad = rules.mechHollowRadiusM_;
    const float hDepth = rules.mechHollowDepthM_;
    for (int ly = 0; ly < sg.height; ++ly) {
        for (int lx = 0; lx < sg.width; ++lx) {
            const int gx = sg.originX + lx;
            const int gy = sg.originY + ly;
            const float wx = static_cast<float>(gx) + 0.5f;
            const float wy = static_cast<float>(gy) + 0.5f;
            const float d = std::hypot(wx - site.centerX_, wy - site.centerY_);
            if (d < hRad) {
                const float u = 1.0f - (d / hRad) * (d / hRad);
                ruinGenAddCarve(site.carves_, gx, gy, -hDepth * u, 0.8f * u);
            } else if (d < hRad + 1.2f) {
                const float u = 1.0f - (d - hRad) / 1.2f;
                ruinGenAddCarve(site.carves_, gx, gy, 0.16f * std::sin(u * kRuinGenPi), 0.2f * u);
            }
        }
    }

    // Pick a heavy or light Remnant mech model, half-buried via sink fraction + tilted posture.
    const bool heavy = (rng.below(2) == 0);
    const int mechIdx = ruinGenPickPropFromGroup(rules, heavy ? "wreck_mech_heavy" : "wreck_mech_light", rng);
    const float yawDeg = rng.range(0.0f, 360.0f);
    site.approachYawDeg_ = yawDeg;
    if (mechIdx >= 0) {
        const PropDef& def = rules.props_[static_cast<size_t>(mechIdx)];
        const float sinkFrac = rng.range(rules.mechSinkFracMin_, rules.mechSinkFracMax_);
        const float sinkM = def.sizeZ_ * sinkFrac;
        const float pitch = rng.range(rules.mechPitchMinDeg_, rules.mechPitchMaxDeg_);
        const float roll = rng.range(rules.mechRollMinDeg_, rules.mechRollMaxDeg_) * (rng.below(2) == 0 ? 1.0f : -1.0f);
        const float gz = effectiveGroundHeight(grid, site.carves_, site.centerX_, site.centerY_);
        site.props_.push_back(ruinGenMakeProp(rules, mechIdx, site.centerX_, site.centerY_, gz, yawDeg, pitch, roll,
                                              1.0f, sinkM, site.age01_ * 0.65f * era.overgrowthMult_, 0.45f, 0.85f,
                                              0.75f, DamagedMaterialFlag::Burnt, "rusted_metal", site.seed_, false,
                                              false, true));
        sg.registerSolidProp(site.centerX_, site.centerY_, 2.0f);
    }

    // Optional second smaller downed escort Remnant nearby.
    if (heavy && rng.unit() < 0.45f) {
        const int escortIdx = ruinGenPickPropFromGroup(rules, "wreck_mech_light", rng);
        const float ang = rng.range(0.0f, 2.0f * kRuinGenPi);
        const float ex = site.centerX_ + std::cos(ang) * 3.8f;
        const float ey = site.centerY_ + std::sin(ang) * 3.8f;
        ruinGenPushPropSafe(grid, rules, site, sg, escortIdx, ex, ey, rng.range(0.0f, 360.0f),
                            rng.range(18.0f, 40.0f), rng.range(-45.0f, 45.0f), 1.0f, 0.35f, site.age01_ * 0.6f, 0.4f,
                            0.8f, 0.7f, DamagedMaterialFlag::Burnt, "rusted_metal", false, true);
    }

    // Scorch patch + slag chunks + moss/ferns reclaiming the chassis.
    const int sootIdx = ruinGenFindPropByKind(rules, "Ruin_SootPatch_A");
    if (sootIdx >= 0) {
        ruinGenPushPropSafe(grid, rules, site, sg, sootIdx, site.centerX_, site.centerY_, yawDeg, 0.0f, 0.0f, 1.7f,
                            0.0f, 0.0f, 0.3f, 0.9f, 0.0f, DamagedMaterialFlag::Burnt, "scorched_paint", true, false);
    }
    const int slagCount =
        rules.mechSlagCountMin_ +
        static_cast<int>(rng.below(static_cast<uint32_t>(rules.mechSlagCountMax_ - rules.mechSlagCountMin_ + 1)));
    const int slagIdx = ruinGenFindPropByKind(rules, "Rubble_ChunkSlagSteel");
    for (int s = 0; s < slagCount; ++s) {
        const float ang = rng.range(0.0f, 2.0f * kRuinGenPi);
        const float dist = rng.range(2.3f, 4.8f);
        ruinGenPushPropSafe(grid, rules, site, sg, slagIdx, site.centerX_ + std::cos(ang) * dist,
                            site.centerY_ + std::sin(ang) * dist, rng.range(0.0f, 360.0f), 0.0f, 0.0f,
                            rng.range(0.75f, 1.15f), 0.04f, site.age01_ * 0.6f, 0.4f, 0.75f, 0.85f,
                            DamagedMaterialFlag::Burnt, "rusted_metal", false, false);
    }
    for (int f = 0; f < 4; ++f) {
        const float ang = rng.range(0.0f, 2.0f * kRuinGenPi);
        const float dist = rng.range(1.8f, 3.6f);
        const int fIdx = ruinGenPickPropFromGroup(rules, (f % 2 == 0) ? "overgrowth_moss" : "overgrowth_fern", rng);
        ruinGenPushPropSafe(grid, rules, site, sg, fIdx, site.centerX_ + std::cos(ang) * dist,
                            site.centerY_ + std::sin(ang) * dist, rng.range(0.0f, 360.0f), 0.0f, 0.0f,
                            rng.range(0.8f, 1.25f), 0.0f, 0.9f, 0.5f, 0.0f, 0.0f, DamagedMaterialFlag::None,
                            "mossy_stone", true, false);
    }

    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, RuinKind::MechWreck);
    if (arch != nullptr && rng.unit() < arch->lootChance_) {
        const float lx = site.centerX_ + 2.8f;
        const float ly = site.centerY_ + 1.8f;
        const int gx = static_cast<int>(std::floor(lx));
        const int gy = static_cast<int>(std::floor(ly));
        if (ruinGenCellValidForPlacement(grid, rules, gx, gy)) {
            site.lootHooks_.push_back(LootHook{arch->lootTable_, gx, gy, lx, ly,
                                               effectiveGroundHeight(grid, site.carves_, lx, ly), 280.0f, false});
        }
    }
}

void ruinGenBuildBattlefieldRemnant(const TerrainGrid& grid,
                                    const RuinRules& rules,
                                    RuinSite& site,
                                    RuinGenSiteGrid& sg) {
    Rng rng(splitMix64(site.seed_ ^ kRuinGenStreamWreck), 1);

    const float axisDeg = rng.range(-20.0f, 20.0f);
    site.approachYawDeg_ = axisDeg;

    // Pass 1: Shell craters carved into ground + crater rim props + puddles in wet crater bottoms.
    const int craterCount =
        rules.bfCraterCountMin_ +
        static_cast<int>(rng.below(static_cast<uint32_t>(rules.bfCraterCountMax_ - rules.bfCraterCountMin_ + 1)));
    const int craterRimIdx = ruinGenFindPropByKind(rules, "Ruin_CraterRim_A");
    const int puddleIdx = ruinGenFindPropByKind(rules, "Ruin_Puddle_A");
    const int sootIdx = ruinGenFindPropByKind(rules, "Ruin_SootPatch_A");

    std::vector<std::pair<std::pair<float, float>, float>> craterCircles;
    for (int c = 0; c < craterCount; ++c) {
        const float cx = static_cast<float>(sg.originX) + rng.range(3.0f, static_cast<float>(sg.width) - 3.0f);
        const float cy = static_cast<float>(sg.originY) + rng.range(3.0f, static_cast<float>(sg.height) - 3.0f);
        bool tooClose = false;
        for (const auto& prev : craterCircles) {
            if (std::hypot(cx - prev.first.first, cy - prev.first.second) < 4.8f) {
                tooClose = true;
                break;
            }
        }
        if (tooClose) {
            continue;
        }
        const float rad = rng.range(rules.bfCraterRadiusMinM_, rules.bfCraterRadiusMaxM_);
        craterCircles.push_back({{cx, cy}, rad});
        const float depth = rng.range(rules.bfCraterDepthMinM_, rules.bfCraterDepthMaxM_);
        const int rInt = static_cast<int>(std::ceil(rad + 1.5f));
        const int cxI = static_cast<int>(std::floor(cx));
        const int cyI = static_cast<int>(std::floor(cy));
        for (int dy = -rInt; dy <= rInt; ++dy) {
            for (int dx = -rInt; dx <= rInt; ++dx) {
                const int gx = cxI + dx;
                const int gy = cyI + dy;
                if (!ruinGenCellValidForPlacement(grid, rules, gx, gy)) {
                    continue;
                }
                const float d = std::hypot(static_cast<float>(gx) + 0.5f - cx, static_cast<float>(gy) + 0.5f - cy);
                if (d < rad) {
                    const float u = 1.0f - (d / rad) * (d / rad);
                    ruinGenAddCarve(site.carves_, gx, gy, -depth * u, 0.9f * u);
                } else if (d < rad + 1.2f) {
                    const float u = 1.0f - (d - rad) / 1.2f;
                    ruinGenAddCarve(site.carves_, gx, gy, 0.22f * std::sin(u * kRuinGenPi), 0.3f * u);
                }
            }
        }
        if (craterRimIdx >= 0) {
            const float gz = effectiveGroundHeight(grid, site.carves_, cx, cy);
            site.props_.push_back(ruinGenMakeProp(rules, craterRimIdx, cx, cy, gz, rng.range(0.0f, 360.0f), 0.0f, 0.0f,
                                                  rad / 2.1f, 0.0f, 0.1f, 0.5f, 0.85f, 0.0f,
                                                  DamagedMaterialFlag::Burnt, "rubble_ground", site.seed_, true, false,
                                                  false));
        }
        if (sootIdx >= 0) {
            ruinGenPushPropSafe(grid, rules, site, sg, sootIdx, cx, cy, rng.range(0.0f, 360.0f), 0.0f, 0.0f,
                                rad * 0.7f, 0.0f, 0.0f, 0.4f, 0.9f, 0.0f, DamagedMaterialFlag::Burnt, "scorched_paint",
                                true, false);
        }
        if (puddleIdx >= 0 && grid.moistureAtCell(cxI, cyI) >= rules.puddleMinMoisture_) {
            const float gz = effectiveGroundHeight(grid, site.carves_, cx, cy);
            site.props_.push_back(ruinGenMakeProp(rules, puddleIdx, cx, cy, gz + rules.puddleLiftM_,
                                                  rng.range(0.0f, 360.0f), 0.0f, 0.0f, rad * 0.45f, 0.0f, 0.0f, 1.0f,
                                                  0.0f, 0.0f, DamagedMaterialFlag::None, "cracked_tiles", site.seed_,
                                                  true, false, false));
        }
    }

    // Pass 2: Broken barricade & sandbag firing lines facing north/south with shell breaches.
    const int lineY = sg.originY + sg.height / 2;
    const int segs =
        rules.bfBarricadeSegMin_ +
        static_cast<int>(rng.below(static_cast<uint32_t>(rules.bfBarricadeSegMax_ - rules.bfBarricadeSegMin_ + 1)));
    const int startX = sg.originX + std::max(2, (sg.width - segs) / 2);
    for (int s = 0; s < segs; ++s) {
        const int gx = startX + s;
        // Skip cells blasted out by a crater.
        bool inCrater = false;
        for (const auto& c : craterCircles) {
            if (std::hypot(static_cast<float>(gx) + 0.5f - c.first.first,
                           static_cast<float>(lineY) + 0.5f - c.first.second) < c.second + 0.6f) {
                inCrater = true;
                break;
            }
        }
        if (inCrater || rng.unit() < 0.22f) {
            continue;
        }
        if (ruinGenCanPlaceThing(grid, rules, sg, gx, lineY, 1, 1)) {
            const bool isBag = (rng.below(2) == 0);
            ruinGenPlaceThing(grid, site, sg, isBag ? "Sandbags" : "Barricade", isBag ? "" : "Steel", gx, lineY, 1, 1,
                              0.0f, isBag ? rules.sandbagsHp_ : rules.barricadeHp_, rng.range(0.2f, 0.7f), true,
                              DamagedMaterialFlag::Damaged);
        }
    }

    // Ruined turret emplacement behind firing line + military trench props & sandbag piles.
    if (rng.unit() < rules.bfTurretChance_) {
        const int tx = sg.originX + sg.width / 2;
        const int ty = lineY - 2;
        const bool bigTurret = (rng.below(3) == 0);
        if (ruinGenCanPlaceThing(grid, rules, sg, tx, ty, bigTurret ? 2 : 1, bigTurret ? 2 : 1)) {
            ruinGenPlaceThing(grid, site, sg, bigTurret ? "Turret_Autocannon" : "Turret_Mini", "Steel", tx, ty,
                              bigTurret ? 2 : 1, bigTurret ? 2 : 1, 0.0f,
                              bigTurret ? rules.autocannonTurretHp_ : rules.miniTurretHp_, rng.range(0.15f, 0.4f), true,
                              DamagedMaterialFlag::Burnt);
        }
    }

    const int sandbagPile = ruinGenFindPropByKind(rules, "Mil_SandbagPile_A");
    const int crateA = ruinGenFindPropByKind(rules, "Mil_WoodenCrate_A");
    const int barrierIdx = ruinGenFindPropByKind(rules, "Ruin_BrokenBarrier_A");
    for (int p = 0; p < 5; ++p) {
        const float px = static_cast<float>(sg.originX) + rng.range(2.0f, static_cast<float>(sg.width) - 2.0f);
        const float py = static_cast<float>(lineY) + rng.range(-3.0f, 3.0f);
        bool onCrater = false;
        for (const auto& c : craterCircles) {
            if (std::hypot(px - c.first.first, py - c.first.second) < c.second + 1.0f) {
                onCrater = true;
                break;
            }
        }
        if (onCrater) {
            continue;
        }
        const int idx = (p == 0 && barrierIdx >= 0) ? barrierIdx : ((p % 2 == 0) ? sandbagPile : crateA);
        ruinGenPushPropSafe(grid, rules, site, sg, idx, px, py, rng.range(0.0f, 360.0f), 0.0f, 0.0f,
                            rng.range(0.85f, 1.1f), 0.02f, site.age01_ * 0.35f, 0.4f, 0.4f, 0.3f,
                            DamagedMaterialFlag::Damaged, "rubble_ground", false, false);
    }

    // Optional knocked-out light mech or vehicle on the forward side of the battlefield.
    if (rng.unit() < rules.bfDownedUnitChance_) {
        const int unitIdx = (rng.below(2) == 0) ? ruinGenPickPropFromGroup(rules, "wreck_mech_light", rng)
                                                : ruinGenPickPropFromGroup(rules, "wreck_vehicle", rng);
        ruinGenPushPropSafe(grid, rules, site, sg, unitIdx, site.centerX_ + rng.range(-3.0f, 3.0f),
                            static_cast<float>(lineY) + 3.5f, rng.range(0.0f, 360.0f), rng.range(10.0f, 28.0f),
                            rng.range(-40.0f, 40.0f), 1.0f, 0.18f, site.age01_ * 0.4f, 0.35f, 0.85f, 0.75f,
                            DamagedMaterialFlag::Burnt, "scorched_paint", false, true);
    }

    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, RuinKind::BattlefieldRemnant);
    if (arch != nullptr && rng.unit() < arch->lootChance_) {
        const int gx = sg.originX + sg.width / 2 - 2;
        const int gy = lineY - 2;
        if (ruinGenCellValidForPlacement(grid, rules, gx, gy)) {
            const float wx = static_cast<float>(gx) + 0.5f;
            const float wy = static_cast<float>(gy) + 0.5f;
            site.lootHooks_.push_back(LootHook{arch->lootTable_, gx, gy, wx, wy,
                                               effectiveGroundHeight(grid, site.carves_, wx, wy), 220.0f, false});
        }
    }
}

void ruinGenAccumulateTotals(RuinPlan& plan) {
    plan.totalWalls_ = 0;
    plan.totalFloors_ = 0;
    plan.totalRoofs_ = 0;
    plan.totalThings_ = 0;
    plan.totalProps_ = 0;
    plan.totalCarves_ = 0;
    plan.totalLootHooks_ = 0;
    plan.totalDangerHooks_ = 0;
    for (const RuinSite& s : plan.sites_) {
        plan.totalWalls_ += static_cast<int>(s.walls_.size());
        plan.totalFloors_ += static_cast<int>(s.floors_.size());
        plan.totalRoofs_ += static_cast<int>(s.roofs_.size());
        plan.totalThings_ += static_cast<int>(s.things_.size());
        plan.totalProps_ += static_cast<int>(s.props_.size());
        plan.totalCarves_ += static_cast<int>(s.carves_.size());
        plan.totalLootHooks_ += static_cast<int>(s.lootHooks_.size());
        plan.totalDangerHooks_ += static_cast<int>(s.dangerHooks_.size());
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// Public TerrainGrid helpers
// ---------------------------------------------------------------------------

float TerrainGrid::heightAtCell(int x, int y) const {
    if (heights_.empty() || width_ <= 0 || height_ <= 0) {
        return 0.0f;
    }
    const int cx = ruinGenClampInt(x, 0, width_ - 1);
    const int cy = ruinGenClampInt(y, 0, height_ - 1);
    return heights_[idx(cx, cy)];
}

float TerrainGrid::heightAtWorld(float wx, float wy) const {
    if (heights_.empty() || width_ <= 0 || height_ <= 0) {
        return 0.0f;
    }
    const float fx = ruinGenClamp(wx / std::max(0.01f, cellSizeM_) - 0.5f, 0.0f, static_cast<float>(width_ - 1));
    const float fy = ruinGenClamp(wy / std::max(0.01f, cellSizeM_) - 0.5f, 0.0f, static_cast<float>(height_ - 1));
    const int x0 = static_cast<int>(std::floor(fx));
    const int y0 = static_cast<int>(std::floor(fy));
    const int x1 = std::min(x0 + 1, width_ - 1);
    const int y1 = std::min(y0 + 1, height_ - 1);
    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);
    const float h00 = heightAtCell(x0, y0);
    const float h10 = heightAtCell(x1, y0);
    const float h01 = heightAtCell(x0, y1);
    const float h11 = heightAtCell(x1, y1);
    const float h0 = h00 + (h10 - h00) * tx;
    const float h1 = h01 + (h11 - h01) * tx;
    return h0 + (h1 - h0) * ty;
}

float TerrainGrid::moistureAtCell(int x, int y) const {
    if (moisture_.empty() || width_ <= 0 || height_ <= 0) {
        return 0.5f;
    }
    const int cx = ruinGenClampInt(x, 0, width_ - 1);
    const int cy = ruinGenClampInt(y, 0, height_ - 1);
    return moisture_[idx(cx, cy)];
}

float TerrainGrid::slopeDegAtCell(int x, int y) const {
    if (heights_.empty() || width_ <= 2 || height_ <= 2) {
        return 0.0f;
    }
    const float cs = std::max(0.01f, cellSizeM_);
    const float hL = heightAtCell(x - 1, y);
    const float hR = heightAtCell(x + 1, y);
    const float hD = heightAtCell(x, y - 1);
    const float hU = heightAtCell(x, y + 1);
    const float dx = (hR - hL) / (2.0f * cs);
    const float dy = (hU - hD) / (2.0f * cs);
    return std::atan(std::hypot(dx, dy)) * kRuinGenRadToDeg;
}

// ---------------------------------------------------------------------------
// Metadata helpers
// ---------------------------------------------------------------------------

const char* ruinKindName(RuinKind kind) {
    switch (kind) {
        case RuinKind::LegacyRuin: return "legacy_ruin";
        case RuinKind::ColonyHouse: return "colony_house";
        case RuinKind::PreWarBunker: return "prewar_bunker";
        case RuinKind::OvergrownTemple: return "overgrown_temple";
        case RuinKind::IndustrialYard: return "industrial_yard";
        case RuinKind::DerelictOutpost: return "derelict_outpost";
        case RuinKind::CrashSite: return "crash_site";
        case RuinKind::VehicleWreck: return "vehicle_wreck";
        case RuinKind::MechWreck: return "mech_wreck";
        case RuinKind::BattlefieldRemnant: return "battlefield_remnant";
        case RuinKind::Count:
        default: return "legacy_ruin";
    }
}

bool parseRuinKind(const std::string& name, RuinKind& out) {
    for (int i = 0; i < static_cast<int>(RuinKind::Count); ++i) {
        const RuinKind k = static_cast<RuinKind>(i);
        if (name == ruinKindName(k)) {
            out = k;
            return true;
        }
    }
    return false;
}

const char* eraKindName(EraKind era) {
    switch (era) {
        case EraKind::PreLattice: return "pre_lattice";
        case EraKind::Lattice: return "lattice";
        case EraKind::EarlyFray: return "early_fray";
        case EraKind::RecentReach: return "recent_reach";
        case EraKind::Count:
        default: return "early_fray";
    }
}

bool parseEraKind(const std::string& name, EraKind& out) {
    for (int i = 0; i < static_cast<int>(EraKind::Count); ++i) {
        const EraKind e = static_cast<EraKind>(i);
        if (name == eraKindName(e)) {
            out = e;
            return true;
        }
    }
    return false;
}

const char* damagedMaterialName(DamagedMaterialFlag flag) {
    switch (flag) {
        case DamagedMaterialFlag::Damaged: return "damaged";
        case DamagedMaterialFlag::Burnt: return "burnt";
        case DamagedMaterialFlag::None:
        default: return "none";
    }
}

// ---------------------------------------------------------------------------
// JSON Loader
// ---------------------------------------------------------------------------

bool loadRules(const std::string& rulesPath,
               const std::string& texturesPath,
               const std::string& propsPath,
               RuinRules& outRules,
               std::string* outError) {
    outRules = RuinRules{};
    Json rJson;
    Json tJson;
    Json pJson;
    if (!ruinGenReadJsonFile(rulesPath, rJson, outError)) {
        return false;
    }
    if (!ruinGenReadJsonFile(texturesPath, tJson, outError)) {
        return false;
    }
    if (!ruinGenReadJsonFile(propsPath, pJson, outError)) {
        return false;
    }

    outRules.version_ = ruinGenReadInt(rJson, "version", 1);

    if (rJson.contains("placement") && rJson["placement"].is_object()) {
        const Json& pl = rJson["placement"];
        outRules.minMapSize_ = ruinGenReadInt(pl, "minMapSize", outRules.minMapSize_);
        outRules.edgeMarginM_ = ruinGenReadInt(pl, "edgeMarginM", outRules.edgeMarginM_);
        outRules.centreClearRadiusM_ = ruinGenReadFloat(pl, "centreClearRadiusM", outRules.centreClearRadiusM_);
        outRules.minSiteSpacingM_ = ruinGenReadFloat(pl, "minSiteSpacingM", outRules.minSiteSpacingM_);
        outRules.maxSlopeDeg_ = ruinGenReadFloat(pl, "maxSlopeDeg", outRules.maxSlopeDeg_);
        outRules.ruinSitesPerCells_ = ruinGenReadInt(pl, "ruinSitesPerCells", outRules.ruinSitesPerCells_);
        outRules.maxSitesPerMap_ = ruinGenReadInt(pl, "maxSitesPerMap", outRules.maxSitesPerMap_);
        outRules.minSitesPerMap_ = ruinGenReadInt(pl, "minSitesPerMap", outRules.minSitesPerMap_);
        outRules.placementAttempts_ = ruinGenReadInt(pl, "placementAttempts", outRules.placementAttempts_);
        outRules.cellSizeM_ = ruinGenReadFloat(pl, "cellSizeM", outRules.cellSizeM_);
        outRules.storeyHeightM_ = ruinGenReadFloat(pl, "storeyHeightM", outRules.storeyHeightM_);
        outRules.wallThicknessM_ = ruinGenReadFloat(pl, "wallThicknessM", outRules.wallThicknessM_);
        outRules.defaultWindDirDeg_ = ruinGenReadFloat(pl, "defaultWindDirDeg", outRules.defaultWindDirDeg_);
    }

    if (rJson.contains("legacyMapFeatures") && rJson["legacyMapFeatures"].is_object()) {
        const Json& lg = rJson["legacyMapFeatures"];
        outRules.legacyWallDef_ = ruinGenReadString(lg, "wallDef", outRules.legacyWallDef_);
        outRules.legacyWallMaxHp_ = ruinGenReadInt(lg, "wallMaxHp", outRules.legacyWallMaxHp_);
        outRules.legacyKeepPercent_ = ruinGenReadInt(lg, "keepPercent", outRules.legacyKeepPercent_);
        outRules.legacyMinW_ = ruinGenReadInt(lg, "minWidth", outRules.legacyMinW_);
        outRules.legacyMaxW_ = ruinGenReadInt(lg, "maxWidth", outRules.legacyMaxW_);
        outRules.legacyMinH_ = ruinGenReadInt(lg, "minHeight", outRules.legacyMinH_);
        outRules.legacyMaxH_ = ruinGenReadInt(lg, "maxHeight", outRules.legacyMaxH_);
        outRules.legacyMaxRiseM_ = ruinGenReadFloat(lg, "maxRiseM", outRules.legacyMaxRiseM_);
        outRules.legacyDoorGapWidth_ = ruinGenReadInt(lg, "doorGapWidth", outRules.legacyDoorGapWidth_);
        outRules.legacyDoorGapCount_ = ruinGenReadInt(lg, "doorGapCount", outRules.legacyDoorGapCount_);
        outRules.legacyPartitionChance_ = ruinGenReadFloat(lg, "partitionChance", outRules.legacyPartitionChance_);
    }

    std::map<std::string, float> stuffHpFactors;
    if (rJson.contains("rimworldStats") && rJson["rimworldStats"].is_object()) {
        const Json& rw = rJson["rimworldStats"];
        outRules.wallBaseHp_ = ruinGenReadInt(rw, "wallBaseHp", outRules.wallBaseHp_);
        outRules.ancientWallHp_ = ruinGenReadInt(rw, "ancientWallHp", outRules.ancientWallHp_);
        outRules.doorBaseHp_ = ruinGenReadInt(rw, "doorBaseHp", outRules.doorBaseHp_);
        outRules.autodoorHp_ = ruinGenReadInt(rw, "autodoorHp", outRules.autodoorHp_);
        outRules.columnHp_ = ruinGenReadInt(rw, "columnHp", outRules.columnHp_);
        outRules.barricadeHp_ = ruinGenReadInt(rw, "barricadeHp", outRules.barricadeHp_);
        outRules.sandbagsHp_ = ruinGenReadInt(rw, "sandbagsHp", outRules.sandbagsHp_);
        outRules.roofHp_ = ruinGenReadInt(rw, "roofHp", outRules.roofHp_);
        outRules.cryptosleepCasketHp_ = ruinGenReadInt(rw, "cryptosleepCasketHp", outRules.cryptosleepCasketHp_);
        outRules.table1x2Hp_ = ruinGenReadInt(rw, "table1x2Hp", outRules.table1x2Hp_);
        outRules.table2x2Hp_ = ruinGenReadInt(rw, "table2x2Hp", outRules.table2x2Hp_);
        outRules.bedHp_ = ruinGenReadInt(rw, "bedHp", outRules.bedHp_);
        outRules.shelfHp_ = ruinGenReadInt(rw, "shelfHp", outRules.shelfHp_);
        outRules.batteryHp_ = ruinGenReadInt(rw, "batteryHp", outRules.batteryHp_);
        outRules.generatorHp_ = ruinGenReadInt(rw, "generatorHp", outRules.generatorHp_);
        outRules.miniTurretHp_ = ruinGenReadInt(rw, "miniTurretHp", outRules.miniTurretHp_);
        outRules.autocannonTurretHp_ = ruinGenReadInt(rw, "autocannonTurretHp", outRules.autocannonTurretHp_);
        outRules.shipChunkHp_ = ruinGenReadInt(rw, "shipChunkHp", outRules.shipChunkHp_);
        outRules.roofSupportSpanM_ = ruinGenReadFloat(rw, "roofSupportSpanM", outRules.roofSupportSpanM_);
        if (rw.contains("stuffHpFactors") && rw["stuffHpFactors"].is_object()) {
            for (auto it = rw["stuffHpFactors"].begin(); it != rw["stuffHpFactors"].end(); ++it) {
                if (it.value().is_number()) {
                    stuffHpFactors[it.key()] = it.value().get<float>();
                }
            }
        }
    }

    if (rJson.contains("collapse") && rJson["collapse"].is_object()) {
        const Json& c = rJson["collapse"];
        outRules.cornerStiffnessBonus_ = ruinGenReadFloat(c, "cornerStiffnessBonus", outRules.cornerStiffnessBonus_);
        outRules.junctionStiffnessBonus_ = ruinGenReadFloat(c, "junctionStiffnessBonus", outRules.junctionStiffnessBonus_);
        outRules.columnSupportBonus_ = ruinGenReadFloat(c, "columnSupportBonus", outRules.columnSupportBonus_);
        outRules.freeEndPenalty_ = ruinGenReadFloat(c, "freeEndPenalty", outRules.freeEndPenalty_);
        outRules.isolatedPenalty_ = ruinGenReadFloat(c, "isolatedPenalty", outRules.isolatedPenalty_);
        outRules.epicentreMinCount_ = ruinGenReadInt(c, "epicentreMinCount", outRules.epicentreMinCount_);
        outRules.epicentreMaxCount_ = ruinGenReadInt(c, "epicentreMaxCount", outRules.epicentreMaxCount_);
        outRules.epicentreRadiusMinM_ = ruinGenReadFloat(c, "epicentreRadiusMinM", outRules.epicentreRadiusMinM_);
        outRules.epicentreRadiusMaxM_ = ruinGenReadFloat(c, "epicentreRadiusMaxM", outRules.epicentreRadiusMaxM_);
        outRules.minStandingHeightM_ = ruinGenReadFloat(c, "minStandingHeightM", outRules.minStandingHeightM_);
        outRules.fullWallHeightM_ = ruinGenReadFloat(c, "fullWallHeightM", outRules.fullWallHeightM_);
        outRules.roofSupportMinWallHeightM_ =
            ruinGenReadFloat(c, "roofSupportMinWallHeightM", outRules.roofSupportMinWallHeightM_);
        outRules.minHpFraction_ = ruinGenReadFloat(c, "minHpFraction", outRules.minHpFraction_);
        outRules.maxHpFraction_ = ruinGenReadFloat(c, "maxHpFraction", outRules.maxHpFraction_);
        outRules.rubbleOutwardBiasM_ = ruinGenReadFloat(c, "rubbleOutwardBiasM", outRules.rubbleOutwardBiasM_);
        outRules.rubbleSpreadJitterM_ = ruinGenReadFloat(c, "rubbleSpreadJitterM", outRules.rubbleSpreadJitterM_);
        outRules.rubblePerFallenWallChance_ =
            ruinGenReadFloat(c, "rubblePerFallenWallChance", outRules.rubblePerFallenWallChance_);
        outRules.rebarMinWallHeightM_ = ruinGenReadFloat(c, "rebarMinWallHeightM", outRules.rebarMinWallHeightM_);
        outRules.rebarMaxWallHeightM_ = ruinGenReadFloat(c, "rebarMaxWallHeightM", outRules.rebarMaxWallHeightM_);
        outRules.floorBreakNearFallenChance_ =
            ruinGenReadFloat(c, "floorBreakNearFallenChance", outRules.floorBreakNearFallenChance_);
        outRules.floorBreakBaseChance_ = ruinGenReadFloat(c, "floorBreakBaseChance", outRules.floorBreakBaseChance_);
        outRules.roofCollapsedSlabChance_ =
            ruinGenReadFloat(c, "roofCollapsedSlabChance", outRules.roofCollapsedSlabChance_);
    }

    if (rJson.contains("weathering") && rJson["weathering"].is_object()) {
        const Json& w = rJson["weathering"];
        outRules.mossMinAge_ = ruinGenReadFloat(w, "mossMinAge", outRules.mossMinAge_);
        outRules.fernMinAge_ = ruinGenReadFloat(w, "fernMinAge", outRules.fernMinAge_);
        outRules.vineMinAge_ = ruinGenReadFloat(w, "vineMinAge", outRules.vineMinAge_);
        outRules.rootMinAge_ = ruinGenReadFloat(w, "rootMinAge", outRules.rootMinAge_);
        outRules.treeThroughFloorMinAge_ =
            ruinGenReadFloat(w, "treeThroughFloorMinAge", outRules.treeThroughFloorMinAge_);
        outRules.treeWallClearanceM_ = ruinGenReadFloat(w, "treeWallClearanceM", outRules.treeWallClearanceM_);
        outRules.sootPlumeLengthM_ = ruinGenReadFloat(w, "sootPlumeLengthM", outRules.sootPlumeLengthM_);
        outRules.sootPlumeWidthM_ = ruinGenReadFloat(w, "sootPlumeWidthM", outRules.sootPlumeWidthM_);
        outRules.windDriftChance_ = ruinGenReadFloat(w, "windDriftChance", outRules.windDriftChance_);
        outRules.windDriftOffsetM_ = ruinGenReadFloat(w, "windDriftOffsetM", outRules.windDriftOffsetM_);
        outRules.puddleMinMoisture_ = ruinGenReadFloat(w, "puddleMinMoisture", outRules.puddleMinMoisture_);
        outRules.puddleChanceUnroofed_ = ruinGenReadFloat(w, "puddleChanceUnroofed", outRules.puddleChanceUnroofed_);
        outRules.puddleLiftM_ = ruinGenReadFloat(w, "puddleLiftM", outRules.puddleLiftM_);
        outRules.decalLiftM_ = ruinGenReadFloat(w, "decalLiftM", outRules.decalLiftM_);
        outRules.maxSootOnBurntWreck_ = ruinGenReadFloat(w, "maxSootOnBurntWreck", outRules.maxSootOnBurntWreck_);
    }

    if (rJson.contains("crashSite") && rJson["crashSite"].is_object()) {
        const Json& cs = rJson["crashSite"];
        outRules.trenchLengthMinM_ = ruinGenReadFloat(cs, "trenchLengthMinM", outRules.trenchLengthMinM_);
        outRules.trenchLengthMaxM_ = ruinGenReadFloat(cs, "trenchLengthMaxM", outRules.trenchLengthMaxM_);
        outRules.trenchWidthMinM_ = ruinGenReadFloat(cs, "trenchWidthMinM", outRules.trenchWidthMinM_);
        outRules.trenchWidthMaxM_ = ruinGenReadFloat(cs, "trenchWidthMaxM", outRules.trenchWidthMaxM_);
        outRules.trenchDepthMinM_ = ruinGenReadFloat(cs, "trenchDepthMinM", outRules.trenchDepthMinM_);
        outRules.trenchDepthMaxM_ = ruinGenReadFloat(cs, "trenchDepthMaxM", outRules.trenchDepthMaxM_);
        outRules.bermHeightMinM_ = ruinGenReadFloat(cs, "bermHeightMinM", outRules.bermHeightMinM_);
        outRules.bermHeightMaxM_ = ruinGenReadFloat(cs, "bermHeightMaxM", outRules.bermHeightMaxM_);
        outRules.debrisCountMin_ = ruinGenReadInt(cs, "debrisCountMin", outRules.debrisCountMin_);
        outRules.debrisCountMax_ = ruinGenReadInt(cs, "debrisCountMax", outRules.debrisCountMax_);
        outRules.debrisSpreadAngleDeg_ = ruinGenReadFloat(cs, "debrisSpreadAngleDeg", outRules.debrisSpreadAngleDeg_);
        outRules.hullPitchMinDeg_ = ruinGenReadFloat(cs, "hullPitchMinDeg", outRules.hullPitchMinDeg_);
        outRules.hullPitchMaxDeg_ = ruinGenReadFloat(cs, "hullPitchMaxDeg", outRules.hullPitchMaxDeg_);
        outRules.hullRollMinDeg_ = ruinGenReadFloat(cs, "hullRollMinDeg", outRules.hullRollMinDeg_);
        outRules.hullRollMaxDeg_ = ruinGenReadFloat(cs, "hullRollMaxDeg", outRules.hullRollMaxDeg_);
        outRules.hullSinkMinM_ = ruinGenReadFloat(cs, "hullSinkMinM", outRules.hullSinkMinM_);
        outRules.hullSinkMaxM_ = ruinGenReadFloat(cs, "hullSinkMaxM", outRules.hullSinkMaxM_);
    }

    if (rJson.contains("vehicleWreck") && rJson["vehicleWreck"].is_object()) {
        const Json& vw = rJson["vehicleWreck"];
        outRules.vehRollMinDeg_ = ruinGenReadFloat(vw, "rollMinDeg", outRules.vehRollMinDeg_);
        outRules.vehRollMaxDeg_ = ruinGenReadFloat(vw, "rollMaxDeg", outRules.vehRollMaxDeg_);
        outRules.vehPitchMinDeg_ = ruinGenReadFloat(vw, "pitchMinDeg", outRules.vehPitchMinDeg_);
        outRules.vehPitchMaxDeg_ = ruinGenReadFloat(vw, "pitchMaxDeg", outRules.vehPitchMaxDeg_);
        outRules.vehSinkMinM_ = ruinGenReadFloat(vw, "sinkMinM", outRules.vehSinkMinM_);
        outRules.vehSinkMaxM_ = ruinGenReadFloat(vw, "sinkMaxM", outRules.vehSinkMaxM_);
        outRules.vehScorchRadiusM_ = ruinGenReadFloat(vw, "scorchRadiusM", outRules.vehScorchRadiusM_);
        outRules.vehDetachedTireChance_ = ruinGenReadFloat(vw, "detachedTireChance", outRules.vehDetachedTireChance_);
        outRules.vehSlagCountMin_ = ruinGenReadInt(vw, "slagCountMin", outRules.vehSlagCountMin_);
        outRules.vehSlagCountMax_ = ruinGenReadInt(vw, "slagCountMax", outRules.vehSlagCountMax_);
    }

    if (rJson.contains("mechWreck") && rJson["mechWreck"].is_object()) {
        const Json& mw = rJson["mechWreck"];
        outRules.mechSinkFracMin_ = ruinGenReadFloat(mw, "sinkFractionMin", outRules.mechSinkFracMin_);
        outRules.mechSinkFracMax_ = ruinGenReadFloat(mw, "sinkFractionMax", outRules.mechSinkFracMax_);
        outRules.mechPitchMinDeg_ = ruinGenReadFloat(mw, "pitchMinDeg", outRules.mechPitchMinDeg_);
        outRules.mechPitchMaxDeg_ = ruinGenReadFloat(mw, "pitchMaxDeg", outRules.mechPitchMaxDeg_);
        outRules.mechRollMinDeg_ = ruinGenReadFloat(mw, "rollMinDeg", outRules.mechRollMinDeg_);
        outRules.mechRollMaxDeg_ = ruinGenReadFloat(mw, "rollMaxDeg", outRules.mechRollMaxDeg_);
        outRules.mechHollowDepthM_ = ruinGenReadFloat(mw, "impactHollowDepthM", outRules.mechHollowDepthM_);
        outRules.mechHollowRadiusM_ = ruinGenReadFloat(mw, "impactHollowRadiusM", outRules.mechHollowRadiusM_);
        outRules.mechScorchRadiusM_ = ruinGenReadFloat(mw, "scorchRadiusM", outRules.mechScorchRadiusM_);
        outRules.mechSlagCountMin_ = ruinGenReadInt(mw, "slagCountMin", outRules.mechSlagCountMin_);
        outRules.mechSlagCountMax_ = ruinGenReadInt(mw, "slagCountMax", outRules.mechSlagCountMax_);
    }

    if (rJson.contains("battlefield") && rJson["battlefield"].is_object()) {
        const Json& bf = rJson["battlefield"];
        outRules.bfCraterCountMin_ = ruinGenReadInt(bf, "craterCountMin", outRules.bfCraterCountMin_);
        outRules.bfCraterCountMax_ = ruinGenReadInt(bf, "craterCountMax", outRules.bfCraterCountMax_);
        outRules.bfCraterRadiusMinM_ = ruinGenReadFloat(bf, "craterRadiusMinM", outRules.bfCraterRadiusMinM_);
        outRules.bfCraterRadiusMaxM_ = ruinGenReadFloat(bf, "craterRadiusMaxM", outRules.bfCraterRadiusMaxM_);
        outRules.bfCraterDepthMinM_ = ruinGenReadFloat(bf, "craterDepthMinM", outRules.bfCraterDepthMinM_);
        outRules.bfCraterDepthMaxM_ = ruinGenReadFloat(bf, "craterDepthMaxM", outRules.bfCraterDepthMaxM_);
        outRules.bfBarricadeSegMin_ = ruinGenReadInt(bf, "barricadeSegmentsMin", outRules.bfBarricadeSegMin_);
        outRules.bfBarricadeSegMax_ = ruinGenReadInt(bf, "barricadeSegmentsMax", outRules.bfBarricadeSegMax_);
        outRules.bfTurretChance_ = ruinGenReadFloat(bf, "turretChance", outRules.bfTurretChance_);
        outRules.bfDownedUnitChance_ = ruinGenReadFloat(bf, "downedUnitChance", outRules.bfDownedUnitChance_);
    }

    if (rJson.contains("eras") && rJson["eras"].is_object()) {
        for (auto it = rJson["eras"].begin(); it != rJson["eras"].end(); ++it) {
            EraKind ek = EraKind::EarlyFray;
            if (!parseEraKind(it.key(), ek) || !it.value().is_object()) {
                continue;
            }
            const Json& eo = it.value();
            EraProfile ep{};
            ep.kind_ = ek;
            ep.id_ = it.key();
            ep.label_ = ruinGenReadString(eo, "label", it.key());
            if (eo.contains("yearRange") && eo["yearRange"].is_array() && eo["yearRange"].size() == 2) {
                ep.yearMin_ = eo["yearRange"][0].get<int>();
                ep.yearMax_ = eo["yearRange"][1].get<int>();
            }
            if (eo.contains("ageRange") && eo["ageRange"].is_array() && eo["ageRange"].size() == 2) {
                ep.ageMin_ = eo["ageRange"][0].get<float>();
                ep.ageMax_ = eo["ageRange"][1].get<float>();
            }
            if (eo.contains("defaultMaterials") && eo["defaultMaterials"].is_array()) {
                for (const Json& m : eo["defaultMaterials"]) {
                    if (m.is_string()) {
                        ep.defaultMaterials_.push_back(m.get<std::string>());
                    }
                }
            }
            ep.surfacePool_ = ruinGenReadString(eo, "surfacePool", "");
            ep.floorSurface_ = ruinGenReadString(eo, "floorSurface", "cracked_tiles");
            ep.overgrowthMult_ = ruinGenReadFloat(eo, "overgrowthMult", 1.0f);
            ep.rebarChance_ = ruinGenReadFloat(eo, "rebarChance", 0.2f);
            ep.fireChance_ = ruinGenReadFloat(eo, "fireChance", 0.4f);
            outRules.eras_[ek] = ep;
        }
    }

    if (rJson.contains("materials") && rJson["materials"].is_object()) {
        for (auto it = rJson["materials"].begin(); it != rJson["materials"].end(); ++it) {
            if (!it.value().is_object()) {
                continue;
            }
            const Json& mo = it.value();
            MaterialProfile mp{};
            mp.defName_ = it.key();
            mp.wallDef_ = ruinGenReadString(mo, "wallDef", "Wall");
            mp.floorDef_ = ruinGenReadString(mo, "floorDef", "StoneTile");
            mp.surfaceGroup_ = ruinGenReadString(mo, "surfaceGroup", "weathered_concrete");
            mp.rubbleGroup_ = ruinGenReadString(mo, "rubbleGroup", "rubble_concrete");
            mp.decayResistance_ = ruinGenReadFloat(mo, "decayResistance", 0.75f);
            mp.flammability_ = ruinGenReadFloat(mo, "flammability", 0.0f);
            mp.hasRebar_ = ruinGenReadBool(mo, "hasRebar", false);
            const auto fit = stuffHpFactors.find(mp.defName_);
            mp.hpFactor_ = (fit != stuffHpFactors.end()) ? fit->second : 1.0f;
            outRules.materials_[mp.defName_] = mp;
        }
    }

    if (rJson.contains("archetypes") && rJson["archetypes"].is_array()) {
        for (const Json& ao : rJson["archetypes"]) {
            if (!ao.is_object()) {
                continue;
            }
            ArchetypeProfile ap{};
            ap.id_ = ruinGenReadString(ao, "id", "");
            if (!parseRuinKind(ap.id_, ap.kind_)) {
                continue;
            }
            ap.label_ = ruinGenReadString(ao, "label", ap.id_);
            ap.weight_ = ruinGenReadInt(ao, "weight", 10);
            EraKind ek = EraKind::EarlyFray;
            parseEraKind(ruinGenReadString(ao, "era", "early_fray"), ek);
            ap.era_ = ek;
            if (ao.contains("materials") && ao["materials"].is_array()) {
                for (const Json& m : ao["materials"]) {
                    if (m.is_string()) {
                        ap.materials_.push_back(m.get<std::string>());
                    }
                }
            }
            if (ao.contains("footprintMin") && ao["footprintMin"].is_array() && ao["footprintMin"].size() == 2) {
                ap.footprintMinW_ = ao["footprintMin"][0].get<int>();
                ap.footprintMinH_ = ao["footprintMin"][1].get<int>();
            }
            if (ao.contains("footprintMax") && ao["footprintMax"].is_array() && ao["footprintMax"].size() == 2) {
                ap.footprintMaxW_ = ao["footprintMax"][0].get<int>();
                ap.footprintMaxH_ = ao["footprintMax"][1].get<int>();
            }
            ap.maxRiseM_ = ruinGenReadFloat(ao, "maxRiseM", 1.5f);
            ap.lootTable_ = ruinGenReadString(ao, "lootTable", "RuinStash");
            ap.lootChance_ = ruinGenReadFloat(ao, "lootChance", 0.5f);
            ap.ancientDangerChance_ = ruinGenReadFloat(ao, "ancientDangerChance", 0.0f);
            outRules.archetypes_.push_back(ap);
        }
    }

    // Load textures manifest
    outRules.texturePatchMetres_ = ruinGenReadFloat(tJson, "patchMetres", 18.0f);
    if (tJson.contains("layers") && tJson["layers"].is_object()) {
        for (auto it = tJson["layers"].begin(); it != tJson["layers"].end(); ++it) {
            outRules.allTextureLayers_.push_back(it.key());
        }
    }
    if (tJson.contains("variantGroups") && tJson["variantGroups"].is_object()) {
        for (auto it = tJson["variantGroups"].begin(); it != tJson["variantGroups"].end(); ++it) {
            if (!it.value().is_object()) {
                continue;
            }
            TextureGroupDef tg{};
            tg.name_ = it.key();
            tg.patchSpanM_ = ruinGenReadFloat(it.value(), "patchSpanM", outRules.texturePatchMetres_);
            tg.detailSpanM_ = ruinGenReadFloat(it.value(), "detailSpanM", 7.0f);
            if (it.value().contains("layers") && it.value()["layers"].is_array()) {
                for (const Json& l : it.value()["layers"]) {
                    if (l.is_string()) {
                        tg.layers_.push_back(l.get<std::string>());
                    }
                }
            }
            outRules.textureGroups_[tg.name_] = tg;
        }
    }
    if (tJson.contains("overlayDecals") && tJson["overlayDecals"].is_object()) {
        for (auto it = tJson["overlayDecals"].begin(); it != tJson["overlayDecals"].end(); ++it) {
            if (!it.value().is_array()) {
                continue;
            }
            std::vector<std::string> ids;
            for (const Json& d : it.value()) {
                if (d.is_string()) {
                    ids.push_back(d.get<std::string>());
                }
            }
            outRules.overlayDecals_[it.key()] = ids;
        }
    }

    // Load props manifest
    if (pJson.contains("props") && pJson["props"].is_array()) {
        for (const Json& po : pJson["props"]) {
            if (!po.is_object()) {
                continue;
            }
            PropDef pd{};
            pd.kind_ = ruinGenReadString(po, "kind", "");
            pd.index_ = ruinGenReadInt(po, "index", static_cast<int>(outRules.props_.size()));
            pd.group_ = ruinGenReadString(po, "group", "");
            pd.source_ = ruinGenReadString(po, "source", "");
            pd.meshPath_ = ruinGenReadString(po, "meshPath", "");
            if (po.contains("sizeM") && po["sizeM"].is_array() && po["sizeM"].size() == 3) {
                pd.sizeX_ = po["sizeM"][0].get<float>();
                pd.sizeY_ = po["sizeM"][1].get<float>();
                pd.sizeZ_ = po["sizeM"][2].get<float>();
            }
            pd.damagedMaterial_ = ruinGenParseDamagedFlag(ruinGenReadString(po, "damagedMaterial", "none"));
            const int vecIdx = static_cast<int>(outRules.props_.size());
            outRules.props_.push_back(pd);
            outRules.propByKind_[pd.kind_] = vecIdx;
            outRules.propsByGroup_[pd.group_].push_back(vecIdx);
        }
    }

    outRules.valid_ = !outRules.archetypes_.empty() && !outRules.materials_.empty() && !outRules.eras_.empty() &&
                      !outRules.props_.empty() && !outRules.textureGroups_.empty();
    if (!outRules.valid_ && outError != nullptr) {
        *outError = "Loaded ruin rules/textures/props JSON is incomplete.";
    }
    return outRules.valid_;
}

// ---------------------------------------------------------------------------
// Surface Variant & Effective Height Queries
// ---------------------------------------------------------------------------

std::string pickSurfaceVariant(const RuinRules& rules,
                               const std::string& groupName,
                               float wx,
                               float wy,
                               uint64_t seed) {
    const auto it = rules.textureGroups_.find(groupName);
    if (it == rules.textureGroups_.end() || it->second.layers_.empty()) {
        return "";
    }
    const TextureGroupDef& grp = it->second;
    const float span = std::max(1.0f, grp.patchSpanM_);
    const float detail = std::max(1.0f, grp.detailSpanM_);
    const int64_t px = static_cast<int64_t>(std::floor(wx / span));
    const int64_t py = static_cast<int64_t>(std::floor(wy / span));
    const int64_t dx = static_cast<int64_t>(std::floor(wx / detail));
    const int64_t dy = static_cast<int64_t>(std::floor(wy / detail));

    // Blend macro ~18 m patch hash with micro detail hash so patches stay coherent yet evenly varied across maps.
    const uint64_t macroH = splitMix64(seed ^ (static_cast<uint64_t>(px) * 0x9E3779B97F4A7C15ULL) ^
                                       (static_cast<uint64_t>(py) * 0xBF58476D1CE4E5B9ULL));
    const uint64_t detailH = splitMix64(macroH ^ (static_cast<uint64_t>(dx) * 0x94D049BB133111EBULL) ^
                                        (static_cast<uint64_t>(dy) * 0x517CC1B727220A95ULL));
    const size_t baseIdx = static_cast<size_t>(macroH % grp.layers_.size());
    const bool useDetailShift = ((detailH & 3ULL) == 0ULL);
    const size_t finalIdx = useDetailShift ? ((baseIdx + 1 + static_cast<size_t>((detailH >> 8) % (grp.layers_.size() - 1))) %
                                              grp.layers_.size())
                                           : baseIdx;
    return grp.layers_[finalIdx];
}

float effectiveGroundHeight(const TerrainGrid& grid,
                            const std::vector<TrenchCarve>& carves,
                            float wx,
                            float wy) {
    float z = grid.heightAtWorld(wx, wy);
    if (carves.empty()) {
        return z;
    }
    // Bilinear-style weighted blend over nearby cell carve deltas within 1.5 m.
    float wSum = 0.0f;
    float dSum = 0.0f;
    for (const TrenchCarve& tc : carves) {
        const float cx = static_cast<float>(tc.cellX_) + 0.5f;
        const float cy = static_cast<float>(tc.cellY_) + 0.5f;
        const float dx = std::abs(wx - cx);
        const float dy = std::abs(wy - cy);
        if (dx < 1.0f && dy < 1.0f) {
            const float wt = (1.0f - dx) * (1.0f - dy);
            wSum += wt;
            dSum += tc.deltaZ_ * wt;
        }
    }
    if (wSum > 0.0001f) {
        z += dSum / wSum;
    }
    return z;
}

// ---------------------------------------------------------------------------
// Core Site & Map Generation
// ---------------------------------------------------------------------------

bool generateSite(const TerrainGrid& grid,
                  const RuinRules& rules,
                  uint64_t seed,
                  const SiteRequest& request,
                  RuinSite& outSite) {
    if (!rules.valid_ || grid.width_ <= 0 || grid.height_ <= 0) {
        return false;
    }
    const int shortSide = std::min(grid.width_, grid.height_);
    if (!request.allowSmallMap_ && shortSide < rules.minMapSize_) {
        return false;
    }

    Rng rngPlace(splitMix64(seed ^ kRuinGenStreamPlace), 1);

    // Choose archetype
    RuinKind kind = request.kind_;
    if (!request.forceKind_) {
        int totalWeight = 0;
        for (const ArchetypeProfile& ap : rules.archetypes_) {
            totalWeight += std::max(1, ap.weight_);
        }
        int pick = static_cast<int>(rngPlace.below(static_cast<uint32_t>(std::max(1, totalWeight))));
        for (const ArchetypeProfile& ap : rules.archetypes_) {
            pick -= std::max(1, ap.weight_);
            if (pick < 0) {
                kind = ap.kind_;
                break;
            }
        }
    }

    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, kind);
    if (arch == nullptr) {
        return false;
    }

    const EraKind eraKind = request.forceEra_ ? request.era_ : arch->era_;
    const EraProfile& era = ruinGenFindEra(rules, eraKind);

    std::string matDef = request.forceMaterial_ ? request.materialDef_ : "";
    if (matDef.empty()) {
        if (!arch->materials_.empty()) {
            matDef = arch->materials_[static_cast<size_t>(rngPlace.below(static_cast<uint32_t>(arch->materials_.size())))];
        } else if (!era.defaultMaterials_.empty()) {
            matDef = era.defaultMaterials_[static_cast<size_t>(rngPlace.below(static_cast<uint32_t>(era.defaultMaterials_.size())))];
        } else {
            matDef = rules.materials_.begin()->first;
        }
    }
    const MaterialProfile& mat = ruinGenFindMaterial(rules, matDef);

    const float age01 = request.forceAge_ ? ruinGenClamp(request.age01_, 0.0f, 1.0f)
                                          : rngPlace.range(era.ageMin_, era.ageMax_);

    const int w = arch->footprintMinW_ +
                  static_cast<int>(rngPlace.below(static_cast<uint32_t>(std::max(1, arch->footprintMaxW_ - arch->footprintMinW_ + 1))));
    const int h = arch->footprintMinH_ +
                  static_cast<int>(rngPlace.below(static_cast<uint32_t>(std::max(1, arch->footprintMaxH_ - arch->footprintMinH_ + 1))));

    const int edge = request.allowSmallMap_ ? std::min(2, rules.edgeMarginM_) : rules.edgeMarginM_;
    if (grid.width_ < w + 2 * edge + 2 || grid.height_ < h + 2 * edge + 2) {
        return false;
    }

    int ox = request.originX_;
    int oy = request.originY_;
    bool found = false;
    if (request.forceOrigin_) {
        found = ruinGenFootprintValid(grid, rules, ox, oy, w, h, arch->maxRiseM_, 1);
    } else {
        for (int attempt = 0; attempt < rules.placementAttempts_; ++attempt) {
            const int candX = edge + static_cast<int>(rngPlace.below(static_cast<uint32_t>(grid.width_ - w - 2 * edge)));
            const int candY = edge + static_cast<int>(rngPlace.below(static_cast<uint32_t>(grid.height_ - h - 2 * edge)));
            if (!request.allowSmallMap_) {
                const float cx = static_cast<float>(candX) + static_cast<float>(w) * 0.5f;
                const float cy = static_cast<float>(candY) + static_cast<float>(h) * 0.5f;
                const float midX = static_cast<float>(grid.width_) * 0.5f;
                const float midY = static_cast<float>(grid.height_) * 0.5f;
                if (std::hypot(cx - midX, cy - midY) < rules.centreClearRadiusM_) {
                    continue;
                }
            }
            if (ruinGenFootprintValid(grid, rules, candX, candY, w, h, arch->maxRiseM_, 1)) {
                ox = candX;
                oy = candY;
                found = true;
                break;
            }
        }
    }
    if (!found) {
        return false;
    }

    outSite = RuinSite{};
    outSite.seed_ = seed;
    outSite.kind_ = kind;
    outSite.era_ = eraKind;
    outSite.materialDef_ = mat.defName_;
    outSite.age01_ = age01;
    outSite.originX_ = ox;
    outSite.originY_ = oy;
    outSite.width_ = w;
    outSite.height_ = h;
    outSite.centerX_ = static_cast<float>(ox) + static_cast<float>(w) * 0.5f;
    outSite.centerY_ = static_cast<float>(oy) + static_cast<float>(h) * 0.5f;
    outSite.baseElevation_ = grid.heightAtWorld(outSite.centerX_, outSite.centerY_);
    outSite.windDirDeg_ = grid.windDirDeg_;
    outSite.primarySurfaceGroup_ = mat.surfaceGroup_;

    RuinGenSiteGrid sg{};
    sg.init(ox, oy, w, h);

    switch (kind) {
        case RuinKind::LegacyRuin:
            ruinGenBuildLegacyRuin(grid, rules, outSite, sg);
            break;
        case RuinKind::ColonyHouse:
            ruinGenBuildColonyHouse(grid, rules, mat, era, outSite, sg);
            break;
        case RuinKind::PreWarBunker:
            ruinGenBuildPreWarBunker(grid, rules, mat, era, outSite, sg);
            break;
        case RuinKind::OvergrownTemple:
            ruinGenBuildOvergrownTemple(grid, rules, mat, era, outSite, sg);
            break;
        case RuinKind::IndustrialYard:
            ruinGenBuildIndustrialYard(grid, rules, mat, era, outSite, sg);
            break;
        case RuinKind::DerelictOutpost:
            ruinGenBuildDerelictOutpost(grid, rules, mat, era, outSite, sg);
            break;
        case RuinKind::CrashSite:
            ruinGenBuildCrashSite(grid, rules, era, outSite, sg);
            break;
        case RuinKind::VehicleWreck:
            ruinGenBuildVehicleWreck(grid, rules, era, outSite, sg);
            break;
        case RuinKind::MechWreck:
            ruinGenBuildMechWreck(grid, rules, era, outSite, sg);
            break;
        case RuinKind::BattlefieldRemnant:
            ruinGenBuildBattlefieldRemnant(grid, rules, outSite, sg);
            break;
        case RuinKind::Count:
        default:
            ruinGenBuildLegacyRuin(grid, rules, outSite, sg);
            break;
    }

    ruinGenEnsureWalkability(grid, rules, outSite, sg);
    return true;
}

RuinPlan generateMapRuins(const TerrainGrid& grid,
                          const RuinRules& rules,
                          uint64_t seed,
                          int requestedSiteCount) {
    RuinPlan plan{};
    plan.seed_ = seed;
    plan.mapWidth_ = grid.width_;
    plan.mapHeight_ = grid.height_;
    plan.windDirDeg_ = grid.windDirDeg_;

    const int shortSide = std::min(grid.width_, grid.height_);
    if (!rules.valid_ || shortSide < rules.minMapSize_) {
        return plan;
    }

    const int area = grid.width_ * grid.height_;
    const int autoCount =
        ruinGenClampInt((area + rules.ruinSitesPerCells_ / 2) / std::max(1, rules.ruinSitesPerCells_),
                        rules.minSitesPerMap_, rules.maxSitesPerMap_);
    const int targetCount = (requestedSiteCount > 0) ? requestedSiteCount : autoCount;

    Rng rngScatter(splitMix64(seed ^ kRuinGenStreamScatter), 1);

    // Guarantee variety: first include a LegacyRuin (preserving MapFeatures style), then weighted shuffle across archetypes.
    for (int s = 0; s < targetCount; ++s) {
        const uint64_t siteSeed = splitMix64(seed ^ (static_cast<uint64_t>(s + 1) * 0x9E3779B97F4A7C15ULL));
        SiteRequest req{};
        if (s == 0) {
            req.forceKind_ = true;
            req.kind_ = RuinKind::LegacyRuin;
        } else if (s < static_cast<int>(RuinKind::Count)) {
            req.forceKind_ = true;
            req.kind_ = static_cast<RuinKind>(s);
        }

        const ArchetypeProfile* arch = ruinGenFindArchetype(rules, req.forceKind_ ? req.kind_ : RuinKind::ColonyHouse);
        if (!req.forceKind_) {
            int totalW = 0;
            for (const ArchetypeProfile& a : rules.archetypes_) totalW += std::max(1, a.weight_);
            int roll = static_cast<int>(rngScatter.below(static_cast<uint32_t>(std::max(1, totalW))));
            for (const ArchetypeProfile& a : rules.archetypes_) {
                roll -= std::max(1, a.weight_);
                if (roll < 0) {
                    req.forceKind_ = true;
                    req.kind_ = a.kind_;
                    arch = &a;
                    break;
                }
            }
        }
        if (arch == nullptr) {
            continue;
        }

        const int wMax = arch->footprintMaxW_;
        const int hMax = arch->footprintMaxH_;
        const int edge = rules.edgeMarginM_;
        if (grid.width_ <= wMax + 2 * edge + 2 || grid.height_ <= hMax + 2 * edge + 2) {
            continue;
        }

        for (int attempt = 0; attempt < rules.placementAttempts_; ++attempt) {
            const int candX = edge + static_cast<int>(rngScatter.below(static_cast<uint32_t>(grid.width_ - wMax - 2 * edge)));
            const int candY = edge + static_cast<int>(rngScatter.below(static_cast<uint32_t>(grid.height_ - hMax - 2 * edge)));
            const float cx = static_cast<float>(candX) + static_cast<float>(wMax) * 0.5f;
            const float cy = static_cast<float>(candY) + static_cast<float>(hMax) * 0.5f;
            const float midX = static_cast<float>(grid.width_) * 0.5f;
            const float midY = static_cast<float>(grid.height_) * 0.5f;
            if (std::hypot(cx - midX, cy - midY) < rules.centreClearRadiusM_) {
                continue;
            }
            bool farEnough = true;
            const float myRadius = 0.5f * std::hypot(static_cast<float>(wMax), static_cast<float>(hMax));
            for (const RuinSite& prev : plan.sites_) {
                const float prevRadius = 0.5f * std::hypot(static_cast<float>(prev.width_), static_cast<float>(prev.height_));
                if (std::hypot(cx - prev.centerX_, cy - prev.centerY_) < rules.minSiteSpacingM_ + myRadius + prevRadius) {
                    farEnough = false;
                    break;
                }
            }
            if (!farEnough) {
                continue;
            }
            req.forceOrigin_ = true;
            req.originX_ = candX;
            req.originY_ = candY;
            RuinSite built{};
            if (generateSite(grid, rules, siteSeed, req, built)) {
                built.id_ = static_cast<int>(plan.sites_.size());
                plan.sites_.push_back(std::move(built));
                break;
            }
        }
    }

    ruinGenAccumulateTotals(plan);
    return plan;
}

// ---------------------------------------------------------------------------
// Deterministic JSON Serialization
// ---------------------------------------------------------------------------

std::string toJson(const RuinPlan& plan, const TerrainGrid* optionalGrid) {
    Json root = Json::object();
    root["seed"] = plan.seed_;
    root["mapWidth"] = plan.mapWidth_;
    root["mapHeight"] = plan.mapHeight_;
    root["windDirDeg"] = plan.windDirDeg_;
    root["totals"] = {
        {"sites", static_cast<int>(plan.sites_.size())},
        {"walls", plan.totalWalls_},
        {"floors", plan.totalFloors_},
        {"roofs", plan.totalRoofs_},
        {"things", plan.totalThings_},
        {"props", plan.totalProps_},
        {"carves", plan.totalCarves_},
        {"lootHooks", plan.totalLootHooks_},
        {"dangerHooks", plan.totalDangerHooks_},
    };

    Json sitesArr = Json::array();
    for (const RuinSite& s : plan.sites_) {
        Json sj = Json::object();
        sj["id"] = s.id_;
        sj["seed"] = s.seed_;
        sj["kind"] = ruinKindName(s.kind_);
        sj["era"] = eraKindName(s.era_);
        sj["material"] = s.materialDef_;
        sj["age01"] = s.age01_;
        sj["originX"] = s.originX_;
        sj["originY"] = s.originY_;
        sj["width"] = s.width_;
        sj["height"] = s.height_;
        sj["centerX"] = s.centerX_;
        sj["centerY"] = s.centerY_;
        sj["baseElevation"] = s.baseElevation_;
        sj["approachYawDeg"] = s.approachYawDeg_;
        sj["windDirDeg"] = s.windDirDeg_;
        sj["primarySurfaceGroup"] = s.primarySurfaceGroup_;

        Json walls = Json::array();
        for (const PlacedWall& w : s.walls_) {
            walls.push_back({{"def", w.defName_},
                             {"stuff", w.stuffDef_},
                             {"cx", w.cellX_},
                             {"cy", w.cellY_},
                             {"x", w.x_},
                             {"y", w.y_},
                             {"z", w.z_},
                             {"heightM", w.heightM_},
                             {"thicknessM", w.thicknessM_},
                             {"hp", w.hp_},
                             {"maxHp", w.maxHp_},
                             {"surfaceGroup", w.surfaceGroup_},
                             {"surfaceVariant", w.surfaceVariant_},
                             {"moss", w.moss_},
                             {"wet", w.wet_},
                             {"soot", w.soot_},
                             {"isCorner", w.isCorner_},
                             {"isSealedVault", w.isSealedVault_},
                             {"hasRebar", w.hasRebar_},
                             {"unowned", w.unowned_}});
        }
        sj["walls"] = std::move(walls);

        Json floors = Json::array();
        for (const PlacedFloor& f : s.floors_) {
            floors.push_back({{"def", f.floorDef_},
                              {"cx", f.cellX_},
                              {"cy", f.cellY_},
                              {"x", f.x_},
                              {"y", f.y_},
                              {"z", f.z_},
                              {"intact", f.intact_},
                              {"cracked", f.cracked_},
                              {"roofed", f.roofed_},
                              {"surfaceGroup", f.surfaceGroup_},
                              {"surfaceVariant", f.surfaceVariant_},
                              {"moss", f.moss_},
                              {"wet", f.wet_},
                              {"soot", f.soot_}});
        }
        sj["floors"] = std::move(floors);

        Json roofs = Json::array();
        for (const PlacedRoof& r : s.roofs_) {
            roofs.push_back({{"cx", r.cellX_},
                             {"cy", r.cellY_},
                             {"x", r.x_},
                             {"y", r.y_},
                             {"z", r.z_},
                             {"sagDeg", r.sagDeg_},
                             {"stuff", r.stuffDef_},
                             {"surfaceVariant", r.surfaceVariant_},
                             {"hp", r.hp_},
                             {"maxHp", r.maxHp_}});
        }
        sj["roofs"] = std::move(roofs);

        Json things = Json::array();
        for (const PlacedThing& t : s.things_) {
            things.push_back({{"def", t.defName_},
                              {"stuff", t.stuffDef_},
                              {"cx", t.cellX_},
                              {"cy", t.cellY_},
                              {"size", {t.sizeX_, t.sizeY_}},
                              {"x", t.x_},
                              {"y", t.y_},
                              {"z", t.z_},
                              {"yawDeg", t.yawDeg_},
                              {"hp", t.hp_},
                              {"maxHp", t.maxHp_},
                              {"blocksWalk", t.blocksWalk_},
                              {"damagedMaterial", damagedMaterialName(t.damagedMaterial_)}});
        }
        sj["things"] = std::move(things);

        Json props = Json::array();
        for (const PlacedProp& p : s.props_) {
            props.push_back({{"propIndex", p.propIndex_},
                             {"kind", p.propKind_},
                             {"group", p.group_},
                             {"x", p.x_},
                             {"y", p.y_},
                             {"z", p.z_},
                             {"yawDeg", p.yawDeg_},
                             {"pitchDeg", p.pitchDeg_},
                             {"rollDeg", p.rollDeg_},
                             {"scale", {p.sx_, p.sy_, p.sz_}},
                             {"sinkM", p.sinkM_},
                             {"moss", p.moss_},
                             {"wet", p.wet_},
                             {"soot", p.soot_},
                             {"rust", p.rust_},
                             {"damagedMaterial", damagedMaterialName(p.damagedMaterial_)},
                             {"surfaceVariant", p.surfaceVariant_},
                             {"isOverlay", p.isOverlay_},
                             {"wallAttached", p.wallAttached_},
                             {"blocksWalk", p.blocksWalk_}});
        }
        sj["props"] = std::move(props);

        Json carves = Json::array();
        for (const TrenchCarve& tc : s.carves_) {
            carves.push_back({{"cx", tc.cellX_}, {"cy", tc.cellY_}, {"deltaZ", tc.deltaZ_}, {"scorch", tc.scorch_}});
        }
        sj["carves"] = std::move(carves);

        Json loots = Json::array();
        for (const LootHook& lh : s.lootHooks_) {
            loots.push_back({{"lootTable", lh.lootTable_},
                             {"cx", lh.cellX_},
                             {"cy", lh.cellY_},
                             {"x", lh.x_},
                             {"y", lh.y_},
                             {"z", lh.z_},
                             {"pointsHint", lh.pointsHint_},
                             {"sealed", lh.sealed_}});
        }
        sj["lootHooks"] = std::move(loots);

        Json dangers = Json::array();
        for (const DangerRoomHook& dh : s.dangerHooks_) {
            dangers.push_back({{"lootTable", dh.lootTable_},
                               {"originX", dh.originX_},
                               {"originY", dh.originY_},
                               {"width", dh.width_},
                               {"height", dh.height_},
                               {"casketCount", dh.casketCount_},
                               {"breachCellX", dh.breachCellX_},
                               {"breachCellY", dh.breachCellY_}});
        }
        sj["dangerHooks"] = std::move(dangers);

        sitesArr.push_back(std::move(sj));
    }
    root["sites"] = std::move(sitesArr);

    // Optional terrain height snapshot for Blender previewer when inspecting a showcase patch.
    if (optionalGrid != nullptr && optionalGrid->width_ <= 128 && optionalGrid->height_ <= 128 &&
        !optionalGrid->heights_.empty()) {
        Json tg = Json::object();
        tg["width"] = optionalGrid->width_;
        tg["height"] = optionalGrid->height_;
        tg["heights"] = optionalGrid->heights_;
        root["terrain"] = std::move(tg);
    }

    return root.dump(2);
}

}  // namespace ruins
}  // namespace colony
