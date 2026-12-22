#include "ColonySim/RuinGen.h"

#include "ColonySim/Random.h"

#include "ProcgenJson.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <queue>
#include <set>
#include <sstream>
#include <tuple>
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
constexpr uint64_t kRuinGenStreamUpper = 0x52570008ULL;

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
    // wallPlan: 0=none, 1=exterior, 2=interior partition, 3=sealed vault wall, 4=doorway gap, 5=window wall
    std::vector<uint8_t> wallPlan;
    // roomId: -1=exterior, 0..N=room index
    std::vector<int8_t> roomId;
    // sealedCell: 1 if inside sealed ancient danger vault
    std::vector<uint8_t> sealedCell;
    // standing wall height after collapse on ground storey (0 = fallen)
    std::vector<float> wallHeight;
    // accumulated missing wall height across all storeys at this column (for volumetric rubble cones)
    std::vector<float> missingWallH;
    // 1 if cell is blocked by a standing wall or blocking sim Thing on storey 0
    std::vector<uint8_t> blocked;
    // 1 if cell has an intact roof / upper slab directly above storey 0
    std::vector<uint8_t> roofed;
    // 1 if cell has a floor on storey 0
    std::vector<uint8_t> hasFloor;
    // 1 if cell is reserved for door approach / loot clearance / stairs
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
        missingWallH.assign(n, 0.0f);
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
                if (dist < radius + 0.38f) {
                    if (blocked[lidx(cx, cy)] != 0 || keepClear[lidx(cx, cy)] != 0) {
                        return false;
                    }
                }
            }
        }
        for (const RuinGenSolidFootprint& fp : solidProps) {
            if (std::hypot(wx - fp.x, wy - fp.y) < std::max(0.45f, radius + fp.radius)) {
                return false;
            }
        }
        return true;
    }

    // Allows rubble cones / fallen roof timbers to bank snugly right at the foot of broken walls
    // while never encroaching on doorways/keepClear or stacking on another solid prop.
    bool canPlaceWallFootProp(float wx, float wy, float minSolidSep) const {
        const int lx = static_cast<int>(std::floor(wx)) - originX;
        const int ly = static_cast<int>(std::floor(wy)) - originY;
        if (inLocal(lx, ly)) {
            if (blocked[lidx(lx, ly)] != 0 || keepClear[lidx(lx, ly)] != 0) {
                return false;
            }
        }
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (inLocal(lx + dx, ly + dy) && keepClear[lidx(lx + dx, ly + dy)] != 0) {
                    const float cx = static_cast<float>(originX + lx + dx) + 0.5f;
                    const float cy = static_cast<float>(originY + ly + dy) + 0.5f;
                    if (std::hypot(wx - cx, wy - cy) < 0.85f) {
                        return false;
                    }
                }
            }
        }
        for (const RuinGenSolidFootprint& fp : solidProps) {
            if (std::hypot(wx - fp.x, wy - fp.y) < std::max(0.48f, minSolidSep)) {
                return false;
            }
        }
        return true;
    }

    void registerSolidProp(float wx, float wy, float radius) {
        solidProps.push_back(RuinGenSolidFootprint{wx, wy, radius});
    }
};

// Rotates a canonical (u, v) coordinate in [0..pw) x [0..ph) into local grid [0..sg.width) x [0..sg.height).
void ruinGenMapRotCoord(int u, int v, int pw, int ph, int rot90, int& outLx, int& outLy) {
    switch (rot90 & 3) {
        case 1:
            outLx = ph - 1 - v;
            outLy = u;
            break;
        case 2:
            outLx = pw - 1 - u;
            outLy = ph - 1 - v;
            break;
        case 3:
            outLx = v;
            outLy = pw - 1 - u;
            break;
        case 0:
        default:
            outLx = u;
            outLy = v;
            break;
    }
}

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
            // Keep deepest carve or strongest berm rather than double-summing overlapping craters wildly
            if (deltaZ < 0.0f && tc.deltaZ_ < 0.0f) {
                tc.deltaZ_ = std::min(tc.deltaZ_, deltaZ) - 0.12f * std::min(std::abs(tc.deltaZ_), std::abs(deltaZ));
            } else if (deltaZ < 0.0f) {
                tc.deltaZ_ = std::min(tc.deltaZ_ + deltaZ, deltaZ);
            } else if (tc.deltaZ_ >= 0.0f) {
                tc.deltaZ_ = std::max(tc.deltaZ_, deltaZ);
            } else {
                tc.deltaZ_ = tc.deltaZ_ + deltaZ * 0.25f;
            }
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
                           float sx,
                           float sy,
                           float sz,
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
    p.sx_ = sx;
    p.sy_ = sy;
    p.sz_ = sz;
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

bool ruinGenPushPropSafe(const TerrainGrid& grid,
                         const RuinRules& rules,
                         RuinSite& site,
                         RuinGenSiteGrid& sg,
                         int propIdx,
                         float wx,
                         float wy,
                         float yawDeg,
                         float pitchDeg,
                         float rollDeg,
                         float sx,
                         float sy,
                         float sz,
                         float sinkM,
                         float moss,
                         float wet,
                         float soot,
                         float rust,
                         DamagedMaterialFlag dmgFlag,
                         const std::string& surfaceGroup,
                         bool isOverlay,
                         bool blocksWalk,
                         bool allowWallFoot = false) {
    if (propIdx < 0 || propIdx >= static_cast<int>(rules.props_.size())) {
        return false;
    }
    const int cx = static_cast<int>(std::floor(wx));
    const int cy = static_cast<int>(std::floor(wy));
    if (!ruinGenCellValidForPlacement(grid, rules, cx, cy)) {
        return false;
    }
    const PropDef& def = rules.props_[static_cast<size_t>(propIdx)];
    const float radius = 0.36f * std::max(def.sizeX_ * sx, def.sizeY_ * sy);
    if (!isOverlay) {
        if (allowWallFoot) {
            if (!sg.canPlaceWallFootProp(wx, wy, std::min(radius, 0.65f))) {
                return false;
            }
        } else {
            if (!sg.canPlaceSolidProp(wx, wy, radius)) {
                return false;
            }
        }
        sg.registerSolidProp(wx, wy, std::min(radius, 1.25f));
    }
    const float gz = effectiveGroundHeight(grid, site.carves_, wx, wy);
    const float zOff = isOverlay ? rules.decalLiftM_ : 0.0f;
    site.props_.push_back(ruinGenMakeProp(rules, propIdx, wx, wy, gz + zOff, yawDeg, pitchDeg, rollDeg, sx, sy, sz,
                                          sinkM, moss, wet, soot, rust, dmgFlag, surfaceGroup, site.seed_, isOverlay,
                                          false, blocksWalk));
    return true;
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
                       const RuinRules& rules,
                       RuinSite& site,
                       RuinGenSiteGrid& sg,
                       const std::string& defName,
                       const std::string& stuffDef,
                       int cx,
                       int cy,
                       int storey,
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
    t.storey_ = storey;
    t.sizeX_ = sx;
    t.sizeY_ = sy;
    t.x_ = static_cast<float>(cx) + static_cast<float>(sx) * 0.5f;
    t.y_ = static_cast<float>(cy) + static_cast<float>(sy) * 0.5f;
    t.z_ = effectiveGroundHeight(grid, site.carves_, t.x_, t.y_) + static_cast<float>(storey) * rules.storeyHeightM_;
    t.yawDeg_ = yawDeg;
    t.maxHp_ = std::max(1, maxHp);
    t.hp_ = std::max(1, static_cast<int>(std::lround(static_cast<float>(t.maxHp_) * ruinGenClamp(hpFrac, 0.1f, 1.0f))));
    t.blocksWalk_ = blocksWalk;
    t.unowned_ = true;
    t.damagedMaterial_ = dmgFlag;
    site.things_.push_back(t);

    if (storey == 0) {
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
}

bool ruinGenIsPlannedWall(uint8_t wp) {
    return wp == 1 || wp == 2 || wp == 3 || wp == 5;
}

int ruinGenCountPlannedWallNeighbours(const RuinGenSiteGrid& sg, int lx, int ly, bool& hasHoriz, bool& hasVert) {
    hasHoriz = false;
    hasVert = false;
    int cnt = 0;
    auto isPlanned = [&](int x, int y) {
        return sg.inLocal(x, y) && ruinGenIsPlannedWall(sg.wallPlan[sg.lidx(x, y)]);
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

int ruinGenCountStandingNeighbours(const std::vector<float>& heights, int w, int h, int lx, int ly) {
    static constexpr int kDx[4] = {1, -1, 0, 0};
    static constexpr int kDy[4] = {0, 0, 1, -1};
    int cnt = 0;
    for (int d = 0; d < 4; ++d) {
        const int nx = lx + kDx[d];
        const int ny = ly + kDy[d];
        if (nx >= 0 && nx < w && ny >= 0 && ny < h && heights[static_cast<size_t>(ny * w + nx)] > 0.01f) {
            ++cnt;
        }
    }
    return cnt;
}

// Seed BuildingHoles hits along the fractured top/edge of any truncated wall so Unreal's
// UWallHoleSubsystem renders jagged masonry & rebar immediately on map load.
void ruinGenSeedWallHoles(const RuinRules& rules,
                          const std::vector<RuinGenEpicentre>& epicentres,
                          PlacedWall& pw,
                          Rng& rng) {
    if (pw.isSealedVault_ || pw.heightM_ >= rules.holeSeedThresholdM_) {
        return;
    }
    const int missingHp = std::max(0, pw.maxHp_ - pw.hp_);
    if (missingHp <= 0) {
        return;
    }
    bool nearBlast = false;
    for (const RuinGenEpicentre& ep : epicentres) {
        if (std::hypot(pw.x_ - ep.x, pw.y_ - ep.y) < ep.radius * 1.35f) {
            nearBlast = true;
            break;
        }
    }
    const int hitCount = (pw.heightM_ < 1.6f) ? 3 : ((pw.heightM_ < 2.3f) ? 2 : 1);
    int curHp = pw.maxHp_;
    for (int h = 0; h < hitCount; ++h) {
        const int remaining = curHp - pw.hp_;
        if (remaining <= 0) {
            break;
        }
        const int dmg = (h == hitCount - 1) ? remaining : std::max(1, remaining / (hitCount - h));
        WallHoleSeed hs{};
        hs.x_ = pw.x_ + rng.range(-0.32f, 0.32f);
        hs.y_ = pw.y_ + rng.range(-0.32f, 0.32f);
        hs.z_ = pw.z_ + ruinGenClamp(pw.heightM_ - rng.range(0.08f, 0.38f), 0.25f, pw.heightM_);
        hs.hpBefore_ = curHp;
        hs.damage_ = dmg;
        hs.kind_ = nearBlast ? HoleSeedKind::Blast : ((h == 0) ? HoleSeedKind::Blow : HoleSeedKind::Shot);
        pw.holeSeeds_.push_back(hs);
        curHp -= dmg;
    }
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

// Add rhythmic window openings on exterior wall cells that are not corners, junctions, or next to doors.
void ruinGenMarkExteriorWindows(const RuinRules& rules,
                                RuinGenSiteGrid& sg,
                                Rng& rng,
                                float windowChance,
                                int minStride = 2) {
    int lastWinRun = 0;
    for (int ly = 0; ly < sg.height; ++ly) {
        for (int lx = 0; lx < sg.width; ++lx) {
            const size_t idx = sg.lidx(lx, ly);
            if (sg.wallPlan[idx] != 1) {
                continue;
            }
            bool hasH = false;
            bool hasV = false;
            const int nCount = ruinGenCountPlannedWallNeighbours(sg, lx, ly, hasH, hasV);
            if (nCount != 2 || (hasH && hasV)) {
                continue;  // never put a window in a corner or T-junction
            }
            // Don't place a window immediately adjacent to a doorway or another window
            bool nearSpecial = false;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    if (std::abs(dx) + std::abs(dy) != 1) {
                        continue;
                    }
                    if (sg.inLocal(lx + dx, ly + dy)) {
                        const uint8_t nwp = sg.wallPlan[sg.lidx(lx + dx, ly + dy)];
                        if (nwp == 4 || nwp == 5 || nwp == 3) {
                            nearSpecial = true;
                        }
                    }
                }
            }
            if (nearSpecial) {
                continue;
            }
            if (lastWinRun > 0) {
                --lastWinRun;
                continue;
            }
            if (rng.unit() < windowChance) {
                sg.wallPlan[idx] = 5;
                lastWinRun = std::max(0, minStride - 1);
            }
        }
    }
    (void)rules;
}

// Compute smooth, coherent wall heights along wall runs (eliminating spiky isolated pillars).
void ruinGenSolveCoherentWallHeights(const RuinRules& rules,
                                     const MaterialProfile& mat,
                                     const std::vector<RuinGenEpicentre>& epicentres,
                                     const RuinGenSiteGrid& sg,
                                     const std::vector<float>* belowHeights,
                                     float age,
                                     float survivalScale,
                                     bool allowSealedVault,
                                     Rng& rngCollapse,
                                     std::vector<float>& outHeights,
                                     std::vector<uint8_t>& outFallen) {
    const int w = sg.width;
    const int h = sg.height;
    const size_t n = static_cast<size_t>(w * h);
    outHeights.assign(n, 0.0f);
    outFallen.assign(n, 0);

    const float phaseA = rngCollapse.range(0.0f, 2.0f * kRuinGenPi);
    const float phaseB = rngCollapse.range(0.0f, 2.0f * kRuinGenPi);
    const float baseSurvival =
        ruinGenClamp((0.95f - age * (0.62f - 0.28f * mat.decayResistance_)) * survivalScale, 0.20f, 0.96f);

    // 1. Initial smooth survival field: coherent along runs, depressed at epicentres.
    for (int ly = 0; ly < h; ++ly) {
        for (int lx = 0; lx < w; ++lx) {
            const size_t idx = sg.lidx(lx, ly);
            const uint8_t wp = sg.wallPlan[idx];
            if (!ruinGenIsPlannedWall(wp)) {
                continue;
            }
            // Upper storey walls require a solid load-bearing wall directly underneath.
            if (belowHeights != nullptr && (*belowHeights)[idx] < rules.fullWallHeightM_ - 0.55f) {
                outFallen[idx] = 1;
                continue;
            }
            if (allowSealedVault && wp == 3) {
                outHeights[idx] = rules.fullWallHeightM_;
                continue;
            }
            const float wx = static_cast<float>(sg.originX + lx) + 0.5f;
            const float wy = static_cast<float>(sg.originY + ly) + 0.5f;

            bool hasH = false;
            bool hasV = false;
            const int nCount = ruinGenCountPlannedWallNeighbours(sg, lx, ly, hasH, hasV);
            const bool isCorner = hasH && hasV && nCount == 2;
            const bool isJunction = hasH && hasV && nCount >= 3;

            // Smooth low-frequency wave so long runs survive or step down coherently instead of noisy spikes.
            const float smoothWave = 0.14f * std::sin(static_cast<float>(lx) * 0.48f + phaseA) +
                                     0.12f * std::cos(static_cast<float>(ly) * 0.45f + phaseB);

            float score = baseSurvival + smoothWave;
            if (isCorner) {
                score += rules.cornerStiffnessBonus_;
            } else if (isJunction) {
                score += rules.junctionStiffnessBonus_;
            } else if (nCount <= 1) {
                score -= rules.freeEndPenalty_;
            }

            float worstHit = 0.0f;
            for (const RuinGenEpicentre& ep : epicentres) {
                const float d = std::hypot(wx - ep.x, wy - ep.y);
                if (d < ep.radius) {
                    const float norm = 1.0f - (d / std::max(0.5f, ep.radius));
                    worstHit = std::max(worstHit, norm * norm * 0.65f + norm * 0.35f);
                }
            }
            score -= worstHit * 1.05f;
            score += rngCollapse.range(-0.06f, 0.06f);

            if (score >= 0.40f) {
                const float margin = ruinGenClamp((score - 0.40f) / 0.42f, 0.0f, 1.0f);
                const float hM =
                    rules.minStandingHeightM_ + margin * (rules.fullWallHeightM_ - rules.minStandingHeightM_);
                outHeights[idx] = ruinGenClamp(hM, rules.minStandingHeightM_, rules.fullWallHeightM_);
            } else {
                outHeights[idx] = 0.0f;
                outFallen[idx] = 1;
            }
        }
    }

    // 2. Wall-run smoothing passes: adjacent cells in a wall run step gradually instead of jagged toothpicks.
    static constexpr int kDx[4] = {1, -1, 0, 0};
    static constexpr int kDy[4] = {0, 0, 1, -1};
    for (int pass = 0; pass < std::max(1, rules.wallRunSmoothPasses_); ++pass) {
        std::vector<float> nextH = outHeights;
        for (int ly = 0; ly < h; ++ly) {
            for (int lx = 0; lx < w; ++lx) {
                const size_t idx = sg.lidx(lx, ly);
                if (outHeights[idx] <= 0.01f || (allowSealedVault && sg.wallPlan[idx] == 3)) {
                    continue;
                }
                float sumH = outHeights[idx] * 1.2f;
                float sumW = 1.2f;
                float minNeigh = rules.fullWallHeightM_;
                int plannedN = 0;
                int fallenN = 0;
                for (int d = 0; d < 4; ++d) {
                    const int nx = lx + kDx[d];
                    const int ny = ly + kDy[d];
                    if (!sg.inLocal(nx, ny)) {
                        continue;
                    }
                    const size_t nIdx = sg.lidx(nx, ny);
                    if (!ruinGenIsPlannedWall(sg.wallPlan[nIdx])) {
                        continue;
                    }
                    ++plannedN;
                    if (outHeights[nIdx] > 0.01f) {
                        sumH += outHeights[nIdx];
                        sumW += 1.0f;
                        minNeigh = std::min(minNeigh, outHeights[nIdx]);
                    } else {
                        ++fallenN;
                        sumW += 0.65f;  // fallen neighbour pulls broken edge down gradually
                        minNeigh = 0.0f;
                    }
                }
                if (plannedN > 0) {
                    float blended = sumH / sumW;
                    // Cap sudden drops next to a breach so wall tops step down cleanly toward breaks.
                    if (fallenN > 0) {
                        blended = std::min(blended, rules.fullWallHeightM_ - 0.50f);
                    } else if (minNeigh < outHeights[idx] - rules.wallStepMaxDeltaM_) {
                        blended = std::min(blended, minNeigh + rules.wallStepMaxDeltaM_);
                    }
                    nextH[idx] = ruinGenClamp(blended, rules.minStandingHeightM_, rules.fullWallHeightM_);
                }
            }
        }
        outHeights = std::move(nextH);
    }

    // 3. Eliminate isolated 1-cell spiky pillars & quantize to clean 0.25 m masonry courses.
    std::vector<float> finalH = outHeights;
    for (int ly = 0; ly < h; ++ly) {
        for (int lx = 0; lx < w; ++lx) {
            const size_t idx = sg.lidx(lx, ly);
            if (outHeights[idx] <= 0.01f || (allowSealedVault && sg.wallPlan[idx] == 3)) {
                continue;
            }
            const int standN = ruinGenCountStandingNeighbours(outHeights, w, h, lx, ly);
            if (standN == 0) {
                if (rngCollapse.unit() < rules.isolatedPenalty_) {
                    finalH[idx] = 0.0f;
                    outFallen[idx] = 1;
                } else {
                    finalH[idx] = rngCollapse.range(rules.minStandingHeightM_, 0.90f);
                }
            } else if (standN == 1) {
                // Broken wall end tapers down naturally
                finalH[idx] = std::min(finalH[idx], rngCollapse.range(1.25f, 2.50f));
            }
            if (finalH[idx] > 0.01f) {
                const float stepped = std::round(finalH[idx] * 4.0f) * 0.25f;
                finalH[idx] = ruinGenClamp(stepped, rules.minStandingHeightM_, rules.fullWallHeightM_);
            }
        }
    }
    outHeights = std::move(finalH);
}

// Add standing triangular gable ends on intact short-axis end walls of colony houses.
void ruinGenPlaceGableEnds(const TerrainGrid& grid,
                           const RuinRules& rules,
                           const MaterialProfile& mat,
                           RuinSite& site,
                           const RuinGenSiteGrid& sg,
                           Rng& rng) {
    const int gableIdx = ruinGenFindPropByKind(rules, "Ruin_GableTriangle_A");
    if (gableIdx < 0 || rng.unit() > rules.gableEndChance_) {
        return;
    }

    // Inspect all 4 bounding sides of the actual planned exterior wall box; pick the shorter axis as gable ends.
    int minX = sg.width;
    int maxX = -1;
    int minY = sg.height;
    int maxY = -1;
    for (int ly = 0; ly < sg.height; ++ly) {
        for (int lx = 0; lx < sg.width; ++lx) {
            if (ruinGenIsPlannedWall(sg.wallPlan[sg.lidx(lx, ly)])) {
                minX = std::min(minX, lx);
                maxX = std::max(maxX, lx);
                minY = std::min(minY, ly);
                maxY = std::max(maxY, ly);
            }
        }
    }
    if (maxX <= minX + 2 || maxY <= minY + 2) {
        return;
    }
    const int spanX = maxX - minX + 1;
    const int spanY = maxY - minY + 1;
    const bool gablesOnXEnds = (spanY <= spanX);  // gables cap the shorter ends!

    int gablesPlaced = 0;
    if (gablesOnXEnds) {
        const int endXs[2] = {minX, maxX};
        for (int endX : endXs) {
            int tallCount = 0;
            int totalCount = 0;
            int firstY = sg.height;
            int lastY = -1;
            for (int ly = minY; ly <= maxY; ++ly) {
                const size_t idx = sg.lidx(endX, ly);
                if (ruinGenIsPlannedWall(sg.wallPlan[idx])) {
                    ++totalCount;
                    if (sg.wallHeight[idx] >= rules.fullWallHeightM_ - 1.05f) {
                        ++tallCount;
                        firstY = std::min(firstY, ly);
                        lastY = std::max(lastY, ly);
                    }
                }
            }
            if (totalCount >= 4 && tallCount >= std::max(3, totalCount / 2) && lastY - firstY >= 3) {
                const float spanM = static_cast<float>(lastY - firstY + 1);
                const float wx = static_cast<float>(sg.originX + endX) + 0.5f;
                const float wy = static_cast<float>(sg.originY) + 0.5f * static_cast<float>(firstY + lastY + 1);
                const float gz = effectiveGroundHeight(grid, site.carves_, wx, wy);
                for (PlacedWall& pw : site.walls_) {
                    if (pw.storey_ == 0 && pw.cellX_ == sg.originX + endX &&
                        pw.cellY_ >= sg.originY + firstY && pw.cellY_ <= sg.originY + lastY) {
                        pw.heightM_ = rules.fullWallHeightM_;
                        pw.holeSeeds_.clear();
                    }
                }
                site.props_.push_back(ruinGenMakeProp(
                    rules, gableIdx, wx, wy, gz + rules.fullWallHeightM_, 90.0f, 0.0f, 0.0f, spanM / 4.0f, 1.0f,
                    rules.gablePeakHeightM_ / 1.65f, 0.0f, site.age01_ * 0.45f, 0.4f, 0.1f, 0.0f,
                    DamagedMaterialFlag::Damaged, mat.surfaceGroup_, site.seed_, true, true, false));
                ++gablesPlaced;
            }
        }
    } else {
        const int endYs[2] = {minY, maxY};
        for (int endY : endYs) {
            int tallCount = 0;
            int totalCount = 0;
            int firstX = sg.width;
            int lastX = -1;
            for (int lx = minX; lx <= maxX; ++lx) {
                const size_t idx = sg.lidx(lx, endY);
                if (ruinGenIsPlannedWall(sg.wallPlan[idx])) {
                    ++totalCount;
                    if (sg.wallHeight[idx] >= rules.fullWallHeightM_ - 1.05f) {
                        ++tallCount;
                        firstX = std::min(firstX, lx);
                        lastX = std::max(lastX, lx);
                    }
                }
            }
            if (totalCount >= 4 && tallCount >= std::max(3, totalCount / 2) && lastX - firstX >= 3) {
                const float spanM = static_cast<float>(lastX - firstX + 1);
                const float wx = static_cast<float>(sg.originX) + 0.5f * static_cast<float>(firstX + lastX + 1);
                const float wy = static_cast<float>(sg.originY + endY) + 0.5f;
                const float gz = effectiveGroundHeight(grid, site.carves_, wx, wy);
                for (PlacedWall& pw : site.walls_) {
                    if (pw.storey_ == 0 && pw.cellY_ == sg.originY + endY &&
                        pw.cellX_ >= sg.originX + firstX && pw.cellX_ <= sg.originX + lastX) {
                        pw.heightM_ = rules.fullWallHeightM_;
                        pw.holeSeeds_.clear();
                    }
                }
                site.props_.push_back(ruinGenMakeProp(
                    rules, gableIdx, wx, wy, gz + rules.fullWallHeightM_, 0.0f, 0.0f, 0.0f, spanM / 4.0f, 1.0f,
                    rules.gablePeakHeightM_ / 1.65f, 0.0f, site.age01_ * 0.45f, 0.4f, 0.1f, 0.0f,
                    DamagedMaterialFlag::Damaged, mat.surfaceGroup_, site.seed_, true, true, false));
                ++gablesPlaced;
            }
        }
    }
    (void)gablesPlaced;
}

// Pass 3 + 4 + 6 shared for architectural ruins (ColonyHouse, PreWarBunker, OvergrownTemple,
// IndustrialYard, DerelictOutpost, TenementShell): coherent wall collapse, door/window openings,
// BuildingHoles seeds, multi-storey upper floors/stairs/hanging slabs, volumetric rubble cones,
// fallen interior roof timbers/sheets, north-face moss, climbing vines, saplings/palms, roots lifting slabs.
void ruinGenApplyStructuralDecayAndWeathering(const TerrainGrid& grid,
                                              const RuinRules& rules,
                                              const MaterialProfile& mat,
                                              const EraProfile& era,
                                              const std::vector<RuinGenEpicentre>& epicentres,
                                              bool allowSealedVault,
                                              bool placeGables,
                                              int targetStoreys,
                                              RuinSite& site,
                                              RuinGenSiteGrid& sg) {
    Rng rngCollapse(splitMix64(site.seed_ ^ kRuinGenStreamCollapse), 1);
    Rng rngRubble(splitMix64(site.seed_ ^ kRuinGenStreamRubble), 2);
    Rng rngWeather(splitMix64(site.seed_ ^ kRuinGenStreamWeather), 3);
    Rng rngUpper(splitMix64(site.seed_ ^ kRuinGenStreamUpper), 4);

    const float age = site.age01_;
    const int wallMaxHp = static_cast<int>(std::lround(static_cast<float>(rules.wallBaseHp_) * mat.hpFactor_));
    const int numStoreys = std::max(1, targetStoreys);
    site.storeys_ = numStoreys;

    // Solve ground storey wall heights coherently along wall runs (multi-storey concrete frames resist collapse better on lower floors).
    const float groundSurvScale = (numStoreys >= 3) ? 1.38f : ((numStoreys == 2) ? 1.18f : 1.0f);
    ruinGenSolveCoherentWallHeights(rules, mat, epicentres, sg, nullptr, age, groundSurvScale, allowSealedVault,
                                    rngCollapse, sg.wallHeight, sg.fallenWall);

    // Emit ground-storey walls + record missing wall height for volumetric rubble cones.
    const int rebarIdxA = ruinGenFindPropByKind(rules, "Ruin_RebarStub_A");
    const int rebarIdxB = ruinGenFindPropByKind(rules, "Ruin_RebarStub_B");

    auto emitStoreyWalls = [&](int storey, const std::vector<float>& heights, const std::vector<uint8_t>& wallPlanRef) {
        for (int ly = 0; ly < sg.height; ++ly) {
            for (int lx = 0; lx < sg.width; ++lx) {
                const size_t idx = sg.lidx(lx, ly);
                const uint8_t wp = wallPlanRef[idx];
                if (!ruinGenIsPlannedWall(wp)) {
                    continue;
                }
                const float hM = heights[idx];
                if (hM < rules.fullWallHeightM_ - 0.05f) {
                    sg.missingWallH[idx] += (rules.fullWallHeightM_ - hM);
                }
                if (hM <= 0.01f) {
                    continue;
                }
                const int gx = sg.originX + lx;
                const int gy = sg.originY + ly;
                if (!ruinGenCellValidForPlacement(grid, rules, gx, gy)) {
                    if (storey == 0) {
                        sg.wallHeight[idx] = 0.0f;
                        sg.blocked[idx] = 0;
                    }
                    continue;
                }
                if (storey == 0) {
                    sg.blocked[idx] = 1;
                }

                bool hasH = false;
                bool hasV = false;
                const int nCount = ruinGenCountPlannedWallNeighbours(sg, lx, ly, hasH, hasV);
                const float wx = static_cast<float>(gx) + 0.5f;
                const float wy = static_cast<float>(gy) + 0.5f;
                const float baseZ = effectiveGroundHeight(grid, site.carves_, wx, wy);
                const float wz = baseZ + static_cast<float>(storey) * rules.storeyHeightM_;
                const float moist = grid.moistureAtCell(gx, gy);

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

                // North-shaded face (+Y open) gets tropical moss bias.
                const bool northOpen = !sg.inLocal(lx, ly + 1) || heights[sg.lidx(lx, ly + 1)] <= 0.01f;
                const float baseMoss =
                    ruinGenClamp((age - rules.mossMinAge_) * era.overgrowthMult_ * (0.45f + 0.55f * moist), 0.0f, 1.0f);
                const float northMoss =
                    northOpen ? ruinGenClamp(baseMoss + rules.northMossBonus_ * (0.4f + 0.6f * age), 0.0f, 1.0f)
                              : baseMoss;

                PlacedWall pw{};
                pw.defName_ = mat.wallDef_;
                pw.stuffDef_ = mat.defName_;
                pw.cellX_ = gx;
                pw.cellY_ = gy;
                pw.storey_ = storey;
                pw.x_ = wx;
                pw.y_ = wy;
                pw.z_ = wz;
                pw.heightM_ = hM;
                pw.thicknessM_ = rules.wallThicknessM_;
                pw.maxHp_ = wallMaxHp;
                const float hRatio = pw.heightM_ / rules.fullWallHeightM_;
                const float hpFrac = ruinGenClamp(
                    rules.minHpFraction_ + hRatio * (rules.maxHpFraction_ - rules.minHpFraction_) * (1.0f - 0.22f * age),
                    rules.minHpFraction_, rules.maxHpFraction_);
                pw.hp_ = std::max(1, static_cast<int>(std::lround(static_cast<float>(wallMaxHp) * hpFrac)));
                pw.surfaceGroup_ = mat.surfaceGroup_;
                pw.surfaceVariant_ =
                    pickSurfaceVariant(rules, mat.surfaceGroup_, wx, wy, site.seed_ ^ static_cast<uint64_t>(storey * 31));
                pw.moss_ = baseMoss;
                pw.northMoss_ = northMoss;
                pw.wet_ = ruinGenClamp(moist * 0.7f, 0.0f, 1.0f);
                pw.soot_ = soot;
                pw.isCorner_ = (hasH && hasV && nCount == 2);
                pw.isJunction_ = (hasH && hasV && nCount >= 3);
                pw.isSealedVault_ = (storey == 0 && allowSealedVault && wp == 3);
                pw.unowned_ = true;

                // Legible window opening if planned as window and wall stands above sill height.
                if (wp == 5 && pw.heightM_ >= rules.windowSillHeightM_ + 0.35f) {
                    pw.opening_ = WallOpeningKind::Window;
                    pw.openingSillM_ = rules.windowSillHeightM_;
                    pw.openingLintelM_ = rules.windowLintelHeightM_;
                }

                // Seed BuildingHoles hits on truncated walls so UWallHoleSubsystem renders jagged edges on load!
                ruinGenSeedWallHoles(rules, epicentres, pw, rngCollapse);

                // Exposed rebar on truncated reinforced concrete/lattice walls.
                const bool truncated =
                    pw.heightM_ >= rules.rebarMinWallHeightM_ && pw.heightM_ <= rules.rebarMaxWallHeightM_;
                if (mat.hasRebar_ && truncated && rngRubble.unit() < era.rebarChance_) {
                    pw.hasRebar_ = true;
                    const int rIdx = (rngRubble.below(2) == 0) ? rebarIdxA : rebarIdxB;
                    if (rIdx >= 0) {
                        const float yaw = hasH ? 0.0f : 90.0f;
                        site.props_.push_back(ruinGenMakeProp(
                            rules, rIdx, wx, wy, wz + pw.heightM_ - 0.05f, yaw, rngRubble.range(-14.0f, 14.0f),
                            rngRubble.range(-12.0f, 12.0f), rngRubble.range(0.85f, 1.15f), rngRubble.range(0.85f, 1.15f),
                            rngRubble.range(0.85f, 1.15f), 0.0f, pw.moss_ * 0.3f, pw.wet_, soot, 0.85f,
                            DamagedMaterialFlag::Damaged, "rusted_metal", site.seed_, true, true, false));
                    }
                }
                site.walls_.push_back(pw);
            }
        }
    };

    emitStoreyWalls(0, sg.wallHeight, sg.wallPlan);

    // Optional standing gable ends on single-storey colony houses.
    if (placeGables && numStoreys == 1) {
        ruinGenPlaceGableEnds(grid, rules, mat, site, sg, rngCollapse);
    }

    // Multi-storey upper shells: upper walls, collapsed upper floors, hanging slabs on rebar, broken stairs.
    std::vector<float> prevStoreyWallH = sg.wallHeight;
    const int hangingSlabIdx = ruinGenFindPropByKind(rules, "Ruin_HangingSlab_Rebar");
    const int brokenStairsIdxA = ruinGenFindPropByKind(rules, "Ruin_BrokenStairs_A");
    const int brokenStairsIdxB = ruinGenFindPropByKind(rules, "Ruin_BrokenStairs_B");

    if (numStoreys >= 2) {
        // Reserve a stairwell interior corner cell for real Stairs / broken concrete stairs.
        int stairLx = -1;
        int stairLy = -1;
        for (int ly = 2; ly < sg.height - 4 && stairLx < 0; ++ly) {
            for (int lx = 2; lx < sg.width - 3 && stairLx < 0; ++lx) {
                if (sg.roomId[sg.lidx(lx, ly)] >= 0 && sg.sealedCell[sg.lidx(lx, ly)] == 0 &&
                    ruinGenCanPlaceThing(grid, rules, sg, sg.originX + lx, sg.originY + ly, 1, 3)) {
                    stairLx = lx;
                    stairLy = ly;
                }
            }
        }

        for (int st = 1; st < numStoreys; ++st) {
            std::vector<float> upperWallH;
            std::vector<uint8_t> upperFallen;
            const float baseFrameScale = (numStoreys >= 3) ? 1.24f : 1.08f;
            const float survivalScale = baseFrameScale * std::pow(rules.upperWallSurvivalFactor_, static_cast<float>(st));
            // Upper storeys have even clearer window rows on exterior walls
            std::vector<uint8_t> upperPlan = sg.wallPlan;
            for (int ly = 0; ly < sg.height; ++ly) {
                for (int lx = 0; lx < sg.width; ++lx) {
                    const size_t idx = sg.lidx(lx, ly);
                    if (upperPlan[idx] == 4) {
                        // Ground-floor exterior doorway becomes a window above; interior doorway stays doorway
                        const bool isExt = (lx <= 2 || lx >= sg.width - 3 || ly <= 2 || ly >= sg.height - 3);
                        upperPlan[idx] = isExt ? 5 : 4;
                    }
                }
            }

            ruinGenSolveCoherentWallHeights(rules, mat, epicentres, sg, &prevStoreyWallH, age, survivalScale, false,
                                            rngUpper, upperWallH, upperFallen);
            // Any wall below that carries a standing upper-storey wall must reach full storey height (zero air gap).
            for (PlacedWall& lowerW : site.walls_) {
                if (lowerW.storey_ == st - 1) {
                    const int llx = lowerW.cellX_ - sg.originX;
                    const int lly = lowerW.cellY_ - sg.originY;
                    if (sg.inLocal(llx, lly) && upperWallH[sg.lidx(llx, lly)] > 0.01f) {
                        lowerW.heightM_ = rules.fullWallHeightM_;
                        lowerW.holeSeeds_.clear();
                    }
                }
            }
            emitStoreyWalls(st, upperWallH, upperPlan);

            // Emit UpperFloor slabs for interior cells supported by intact walls below & outside blast zone.
            std::vector<uint8_t> upperFloorMask(static_cast<size_t>(sg.width * sg.height), 0);
            int hangingPlaced = 0;
            for (int ly = 0; ly < sg.height; ++ly) {
                for (int lx = 0; lx < sg.width; ++lx) {
                    const size_t idx = sg.lidx(lx, ly);
                    if (sg.roomId[idx] < 0 || sg.sealedCell[idx] != 0) {
                        continue;
                    }
                    // Leave stair cutout open on upper floor
                    if (stairLx >= 0 && lx == stairLx && ly >= stairLy && ly < stairLy + 3) {
                        continue;
                    }
                    const int gx = sg.originX + lx;
                    const int gy = sg.originY + ly;
                    const float wx = static_cast<float>(gx) + 0.5f;
                    const float wy = static_cast<float>(gy) + 0.5f;

                    int supportWalls = 0;
                    int adjacentTall = 0;
                    for (int dy = -2; dy <= 2; ++dy) {
                        for (int dx = -2; dx <= 2; ++dx) {
                            const int nx = lx + dx;
                            const int ny = ly + dy;
                            if (sg.inLocal(nx, ny) && prevStoreyWallH[sg.lidx(nx, ny)] >= rules.fullWallHeightM_ - 0.3f) {
                                ++supportWalls;
                                if (std::abs(dx) + std::abs(dy) <= 1) {
                                    ++adjacentTall;
                                }
                            }
                        }
                    }
                    bool inBlast = false;
                    for (const RuinGenEpicentre& ep : epicentres) {
                        if (std::hypot(wx - ep.x, wy - ep.y) < ep.radius * (0.95f + 0.18f * static_cast<float>(st))) {
                            inBlast = true;
                        }
                    }
                    const float keepProb =
                        ruinGenClamp(rules.upperFloorSurviveBase_ - 0.12f * static_cast<float>(st - 1) - 0.25f * age +
                                         (adjacentTall >= 1 ? 0.28f : 0.0f),
                                     0.0f, 0.90f);
                    if (!inBlast && supportWalls >= 2 && rngUpper.unit() < keepProb) {
                        upperFloorMask[idx] = 1;
                        if (st == 1) {
                            sg.roofed[idx] = 1;  // ground room beneath upper slab is sheltered
                        }
                        PlacedFloor uf{};
                        uf.floorDef_ = "UpperFloor";
                        uf.cellX_ = gx;
                        uf.cellY_ = gy;
                        uf.storey_ = st;
                        uf.x_ = wx;
                        uf.y_ = wy;
                        uf.z_ = effectiveGroundHeight(grid, site.carves_, wx, wy) +
                                static_cast<float>(st) * rules.storeyHeightM_;
                        uf.intact_ = true;
                        uf.cracked_ = (rngUpper.unit() < 0.55f);
                        uf.roofed_ = false;
                        uf.surfaceGroup_ = mat.hasRebar_ ? "weathered_concrete" : "cracked_tiles";
                        uf.surfaceVariant_ =
                            pickSurfaceVariant(rules, uf.surfaceGroup_, wx, wy, site.seed_ ^ static_cast<uint64_t>(st * 97));
                        uf.moss_ = ruinGenClamp(age * era.overgrowthMult_ * 0.45f, 0.0f, 0.8f);
                        uf.wet_ = 0.35f;
                        site.floors_.push_back(uf);
                    }
                }
            }

            // Hanging concrete slabs dangling on bent rebar along broken edges of surviving upper floors!
            if (hangingSlabIdx >= 0) {
                for (int ly = 1; ly < sg.height - 1 && hangingPlaced < 2; ++ly) {
                    for (int lx = 1; lx < sg.width - 1 && hangingPlaced < 2; ++lx) {
                        const size_t idx = sg.lidx(lx, ly);
                        if (sg.roomId[idx] < 0 || upperFloorMask[idx] != 0) {
                            continue;
                        }
                        // Find an adjacent intact upper floor or standing upper wall to hang from
                        int anchorDx = 0;
                        int anchorDy = 0;
                        bool foundAnchor = false;
                        static constexpr int kDirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                        for (int d = 0; d < 4; ++d) {
                            const int nx = lx + kDirs[d][0];
                            const int ny = ly + kDirs[d][1];
                            if (sg.inLocal(nx, ny) &&
                                (upperFloorMask[sg.lidx(nx, ny)] != 0 || upperWallH[sg.lidx(nx, ny)] >= 1.5f)) {
                                anchorDx = kDirs[d][0];
                                anchorDy = kDirs[d][1];
                                foundAnchor = true;
                                break;
                            }
                        }
                        if (foundAnchor && rngUpper.unit() < rules.hangingSlabChance_ * 0.35f) {
                            const float wx = static_cast<float>(sg.originX + lx) + 0.5f + static_cast<float>(anchorDx) * 0.25f;
                            const float wy = static_cast<float>(sg.originY + ly) + 0.5f + static_cast<float>(anchorDy) * 0.25f;
                            const float gz = effectiveGroundHeight(grid, site.carves_, wx, wy);
                            const float yaw = std::atan2(static_cast<float>(-anchorDy), static_cast<float>(-anchorDx)) *
                                              kRuinGenRadToDeg;
                            site.props_.push_back(ruinGenMakeProp(
                                rules, hangingSlabIdx, wx, wy, gz + static_cast<float>(st) * rules.storeyHeightM_ - 0.12f,
                                yaw, rngUpper.range(30.0f, 52.0f), rngUpper.range(-10.0f, 10.0f),
                                rngUpper.range(0.75f, 1.0f), rngUpper.range(0.75f, 1.0f), 1.0f, 0.0f, age * 0.4f, 0.4f,
                                0.25f, 0.75f, DamagedMaterialFlag::Damaged, "weathered_concrete", site.seed_, true, true,
                                false));
                            ++hangingPlaced;
                        }
                    }
                }
            }

            // Stairs / broken concrete stairs connecting storey (st-1) -> st (only when stairwell walls/floors survived!)
            if (stairLx >= 0 && rngUpper.unit() < rules.brokenStairsChance_) {
                int stairSupport = 0;
                for (int dy = -1; dy <= 3; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = stairLx + dx;
                        const int ny = stairLy + dy;
                        if (sg.inLocal(nx, ny) &&
                            (prevStoreyWallH[sg.lidx(nx, ny)] >= 2.0f || upperFloorMask[sg.lidx(nx, ny)] != 0)) {
                            ++stairSupport;
                        }
                    }
                }
                const int gx = sg.originX + stairLx;
                const int gy = sg.originY + stairLy;
                if (st == 1 && ruinGenCanPlaceThing(grid, rules, sg, gx, gy, 1, 3)) {
                    ruinGenPlaceThing(grid, rules, site, sg, "Stairs", mat.defName_, gx, gy, 0, 1, 3, 0.0f,
                                      rules.stairsHp_, rngUpper.range(0.25f, 0.72f), true, DamagedMaterialFlag::Damaged);
                } else if (st >= 2 && stairSupport >= 4) {
                    const int bsIdx = (rngUpper.below(2) == 0 && brokenStairsIdxA >= 0) ? brokenStairsIdxA : brokenStairsIdxB;
                    if (bsIdx >= 0) {
                        const float wx = static_cast<float>(gx) + 0.5f;
                        const float wy = static_cast<float>(gy) + 1.5f;
                        const float gz = effectiveGroundHeight(grid, site.carves_, wx, wy);
                        site.props_.push_back(ruinGenMakeProp(
                            rules, bsIdx, wx, wy, gz + static_cast<float>(st - 1) * rules.storeyHeightM_, 0.0f,
                            rngUpper.range(-6.0f, 8.0f), rngUpper.range(-6.0f, 6.0f), 0.9f, 0.95f, 0.95f, 0.0f,
                            age * 0.45f, 0.4f, 0.2f, 0.35f, DamagedMaterialFlag::Damaged, "weathered_concrete",
                            site.seed_, true, true, false));
                    }
                }
            }

            prevStoreyWallH = std::move(upperWallH);
        }
    }

    // Ground-storey roof collapse pass (for single-storey buildings & sealed vaults).
    const int timberRoofIdx = ruinGenFindPropByKind(rules, "Ruin_CollapsedTimberRoof_A");
    const int plankIdx = ruinGenFindPropByKind(rules, "Ruin_RoofTimberPlank_A");
    const int sheetIdxA = ruinGenFindPropByKind(rules, "Ruin_CorrugatedSheet_A");
    const int sheetIdxB = ruinGenFindPropByKind(rules, "Ruin_CorrugatedSheet_B");
    const int slabIdx = ruinGenFindPropByKind(rules, "Ruin_CollapsedRoofSlab_A");
    const int beamIdx = ruinGenFindPropByKind(rules, "Ruin_ConcreteBeam_A");

    const bool isWoodOrMetalRoof =
        (site.kind_ == RuinKind::ColonyHouse || site.kind_ == RuinKind::IndustrialYard || mat.defName_ == "WoodLog" ||
         mat.defName_ == "Steel");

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

            // Sealed vault always keeps its concrete roof.
            const bool sealed = (allowSealedVault && sg.sealedCell[idx] != 0);
            if (sealed) {
                sg.roofed[idx] = 1;
                PlacedRoof pr{};
                pr.cellX_ = gx;
                pr.cellY_ = gy;
                pr.storey_ = 0;
                pr.x_ = wx;
                pr.y_ = wy;
                pr.z_ = effectiveGroundHeight(grid, site.carves_, wx, wy) + rules.storeyHeightM_;
                pr.sagDeg_ = 0.0f;
                pr.stuffDef_ = mat.defName_;
                pr.surfaceVariant_ = pickSurfaceVariant(rules, mat.surfaceGroup_, wx, wy, site.seed_ ^ 0x524F4F46ULL);
                pr.maxHp_ = rules.roofHp_;
                pr.hp_ = pr.maxHp_;
                site.roofs_.push_back(pr);
                continue;
            }

            if (numStoreys > 1 && sg.roofed[idx] != 0) {
                continue;  // already covered by surviving UpperFloor
            }

            // Check roof support from nearby tall ground walls (single-storey partial roofs)
            float nearestSupport = 99.0f;
            int tallWallsNearby = 0;
            int adjacentTallWalls = 0;
            float wallDirX = 0.0f;
            float wallDirY = 0.0f;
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
                        if (d < nearestSupport) {
                            nearestSupport = d;
                            wallDirX = static_cast<float>(dx);
                            wallDirY = static_cast<float>(dy);
                        }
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

            const float roofKeepProb =
                ruinGenClamp(0.84f - age * 0.65f - (nearestSupport / rules.roofSupportSpanM_) * 0.30f +
                                 (tallWallsNearby >= 2 ? 0.22f : 0.0f),
                             0.0f, 0.88f);

            if (numStoreys == 1 && !epicentreCollapsed && adjacentTallWalls >= 1 && tallWallsNearby >= 2 &&
                rngRubble.unit() < roofKeepProb) {
                sg.roofed[idx] = 1;
                PlacedRoof pr{};
                pr.cellX_ = gx;
                pr.cellY_ = gy;
                pr.storey_ = 0;
                pr.x_ = wx;
                pr.y_ = wy;
                pr.z_ = effectiveGroundHeight(grid, site.carves_, wx, wy) + rules.storeyHeightM_;
                pr.sagDeg_ = rngRubble.range(-4.5f, 4.5f) * age;
                pr.stuffDef_ = mat.defName_;
                pr.surfaceVariant_ = pickSurfaceVariant(rules, mat.surfaceGroup_, wx, wy, site.seed_ ^ 0x524F4F46ULL);
                pr.maxHp_ = rules.roofHp_;
                pr.hp_ = std::max(1, static_cast<int>(std::lround(static_cast<float>(pr.maxHp_) * (1.0f - 0.5f * age))));
                site.roofs_.push_back(pr);
            } else if (sg.keepClear[idx] == 0) {
                // Collapsed roof timbers / corrugated sheets / concrete slabs fallen INSIDE the room!
                const float fallChance = isWoodOrMetalRoof ? rules.interiorRoofFallChance_ * 0.52f
                                                           : rules.roofCollapsedSlabChance_ * 0.45f;
                if (rngRubble.unit() < fallChance) {
                    int useIdx = slabIdx;
                    std::string surfGrp = mat.surfaceGroup_;
                    float pitch = rngRubble.range(10.0f, 28.0f);
                    float yaw = (std::hypot(wallDirX, wallDirY) > 0.1f)
                                    ? std::atan2(wallDirY, wallDirX) * kRuinGenRadToDeg + rngRubble.range(-25.0f, 25.0f)
                                    : rngRubble.range(0.0f, 360.0f);
                    if (isWoodOrMetalRoof) {
                        const uint32_t roll = rngRubble.below(3);
                        if (roll == 0 && timberRoofIdx >= 0) {
                            useIdx = timberRoofIdx;
                            surfGrp = "broken_plaster";
                        } else if (roll == 1 && (sheetIdxA >= 0 || sheetIdxB >= 0)) {
                            useIdx = (rngRubble.below(2) == 0 && sheetIdxA >= 0) ? sheetIdxA : sheetIdxB;
                            surfGrp = "rusted_metal";
                            pitch = rngRubble.range(6.0f, 22.0f);
                        } else if (plankIdx >= 0) {
                            useIdx = plankIdx;
                            surfGrp = "broken_plaster";
                            pitch = rngRubble.range(14.0f, 32.0f);
                        }
                    } else if (mat.hasRebar_ && beamIdx >= 0 && rngRubble.below(3) == 0) {
                        useIdx = beamIdx;
                    }
                    ruinGenPushPropSafe(grid, rules, site, sg, useIdx, wx + rngRubble.range(-0.22f, 0.22f),
                                        wy + rngRubble.range(-0.22f, 0.22f), yaw, pitch, rngRubble.range(-12.0f, 12.0f),
                                        rngRubble.range(0.75f, 1.15f), rngRubble.range(0.75f, 1.10f), 1.0f, 0.02f,
                                        age * 0.45f, grid.moistureAtCell(gx, gy) * 0.5f, 0.22f, 0.55f,
                                        (mat.defName_ == "WoodLog") ? DamagedMaterialFlag::Burnt
                                                                    : DamagedMaterialFlag::Damaged,
                                        surfGrp, false, false, true);
                }
            }
        }
    }

    // Floor breakage pass (ground storey).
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
            pf.storey_ = 0;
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
                const int debIdx =
                    (mat.floorDef_ == "BrokenAsphalt" && asphaltDebrisIdx >= 0) ? asphaltDebrisIdx : brokenTilesIdx;
                if (debIdx >= 0) {
                    ruinGenPushPropSafe(grid, rules, site, sg, debIdx, wx + rngRubble.range(-0.18f, 0.18f),
                                        wy + rngRubble.range(-0.18f, 0.18f), rngRubble.range(0.0f, 360.0f), 0.0f, 0.0f,
                                        rngRubble.range(0.75f, 1.1f), rngRubble.range(0.75f, 1.1f), 1.0f, 0.0f, pf.moss_,
                                        pf.wet_, soot, 0.0f, DamagedMaterialFlag::Damaged, "rubble_ground", true, false);
                }
            }
        }
    }

    // Volumetric rubble cones at the foot of wall breaks (volume roughly matching missing wall!).
    const int coneIdx = ruinGenFindPropByKind(rules, "Ruin_RubbleCone_A");
    std::vector<uint8_t> coneConsumed(static_cast<size_t>(sg.width * sg.height), 0);
    for (int ly = 0; ly < sg.height; ++ly) {
        for (int lx = 0; lx < sg.width; ++lx) {
            const size_t idx = sg.lidx(lx, ly);
            if (coneConsumed[idx] != 0 || sg.missingWallH[idx] < 0.75f) {
                continue;
            }
            // Accumulate missing wall height in a 3x3 cluster around this break.
            float totalMissingH = 0.0f;
            float sumX = 0.0f;
            float sumY = 0.0f;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const int nx = lx + dx;
                    const int ny = ly + dy;
                    if (!sg.inLocal(nx, ny)) {
                        continue;
                    }
                    const size_t nIdx = sg.lidx(nx, ny);
                    if (coneConsumed[nIdx] == 0 && sg.missingWallH[nIdx] > 0.25f) {
                        const float mh = sg.missingWallH[nIdx];
                        totalMissingH += mh;
                        sumX += (static_cast<float>(sg.originX + nx) + 0.5f) * mh;
                        sumY += (static_cast<float>(sg.originY + ny) + 0.5f) * mh;
                        coneConsumed[nIdx] = 1;
                    }
                }
            }
            // Effective rubble volume (1 m wall * 0.35 m thick * 1.38 bulking factor ~= 0.48 m^3 per metre height).
            const float volM3 = totalMissingH * 0.48f;
            if (volM3 < rules.rubbleConeMinMissingM3_) {
                continue;
            }
            const float bx = sumX / totalMissingH;
            const float by = sumY / totalMissingH;

            // Slight bias away from nearest epicentre so rubble spills realistically away from the blast.
            float dirX = rngRubble.range(-1.0f, 1.0f);
            float dirY = rngRubble.range(-1.0f, 1.0f);
            float bestD = 1.0e9f;
            for (const RuinGenEpicentre& ep : epicentres) {
                const float d = std::hypot(bx - ep.x, by - ep.y);
                if (d < bestD && d > 0.05f) {
                    bestD = d;
                    dirX = (bx - ep.x) / d;
                    dirY = (by - ep.y) / d;
                }
            }
            const float dl = std::hypot(dirX, dirY);
            if (dl > 0.001f) {
                dirX /= dl;
                dirY /= dl;
            }
            // Cone dimensions from V = (1/3)*pi*r^2*h with angle of repose ~33 deg (r = 1.5*h):
            // h = cbrt(V / 2.356), clamped cleanly.
            const float coneH = ruinGenClamp(std::cbrt(volM3 / 2.356f), 0.42f, 1.65f);
            const float coneR = ruinGenClamp(coneH * 1.55f, 0.75f, 2.55f);
            const float sx = coneR / 1.10f;
            const float sy = (coneR * rngRubble.range(0.85f, 1.12f)) / 1.00f;
            const float sz = coneH / 1.05f;

            // Try candidate positions snugly banking at the foot of the wall break (away from epicentre first, then sides)
            const float candOffsets[5][2] = {
                {dirX * 0.55f, dirY * 0.55f},
                {dirX * 1.05f, dirY * 1.05f},
                {-dirX * 0.95f, -dirY * 0.95f},
                {-dirY * 0.95f, dirX * 0.95f},
                {dirY * 0.95f, -dirX * 0.95f},
            };
            const int useCone = (coneIdx >= 0) ? coneIdx : ruinGenPickPropFromGroup(rules, mat.rubbleGroup_, rngRubble);
            float placedRx = bx;
            float placedRy = by;
            bool placedCone = false;
            if (useCone >= 0) {
                for (int ci = 0; ci < 5 && !placedCone; ++ci) {
                    const float rx = bx + candOffsets[ci][0] +
                                     rngRubble.range(-rules.rubbleSpreadJitterM_, rules.rubbleSpreadJitterM_);
                    const float ry = by + candOffsets[ci][1] +
                                     rngRubble.range(-rules.rubbleSpreadJitterM_, rules.rubbleSpreadJitterM_);
                    if (ruinGenPushPropSafe(grid, rules, site, sg, useCone, rx, ry, rngRubble.range(0.0f, 360.0f), 0.0f,
                                            0.0f, sx, sy, sz, 0.04f, age * 0.65f,
                                            grid.moistureAtCell(sg.originX + lx, sg.originY + ly) * 0.55f, 0.22f, 0.15f,
                                            DamagedMaterialFlag::Damaged, "rubble_ground", false, false, true)) {
                        placedRx = rx;
                        placedRy = ry;
                        placedCone = true;
                    }
                }
            }
            // Skirt of broken masonry chunks spilling off the cone toe
            const int skirtIdx = ruinGenPickPropFromGroup(rules, mat.rubbleGroup_, rngRubble);
            if (placedCone && skirtIdx >= 0 && rngRubble.unit() < rules.rubblePerFallenWallChance_) {
                const float ang = rngRubble.range(0.0f, 2.0f * kRuinGenPi);
                const float sd = coneR * 0.68f;
                ruinGenPushPropSafe(grid, rules, site, sg, skirtIdx, placedRx + std::cos(ang) * sd,
                                    placedRy + std::sin(ang) * sd, rngRubble.range(0.0f, 360.0f),
                                    rngRubble.range(-5.0f, 5.0f), rngRubble.range(-5.0f, 5.0f),
                                    rngRubble.range(0.65f, 1.0f), rngRubble.range(0.65f, 1.0f),
                                    rngRubble.range(0.65f, 0.95f), 0.03f, age * 0.65f, 0.45f, 0.2f, 0.2f,
                                    DamagedMaterialFlag::Damaged, "rubble_ground", true, false, true);
            }
        }
    }

    // Weathering pass: soot decals at fire seats, windward sand/mud drifts, puddles inside.
    const int sootIdx = ruinGenFindPropByKind(rules, "Ruin_SootPatch_A");
    const int driftIdx = ruinGenFindPropByKind(rules, "Ruin_WindDrift_SandMud");
    const int puddleIdx = ruinGenFindPropByKind(rules, "Ruin_Puddle_A");

    for (const RuinGenEpicentre& ep : epicentres) {
        if (ep.isFire && sootIdx >= 0) {
            const float sc = rngWeather.range(0.95f, 1.55f);
            ruinGenPushPropSafe(grid, rules, site, sg, sootIdx, ep.x, ep.y, rngWeather.range(0.0f, 360.0f), 0.0f, 0.0f,
                                sc, sc, 1.0f, 0.0f, 0.0f, 0.1f, rules.maxSootOnBurntWreck_, 0.0f,
                                DamagedMaterialFlag::Burnt, "scorched_paint", true, false);
        }
    }

    const float windRad = site.windDirDeg_ * kRuinGenDegToRad;
    const float windX = std::cos(windRad);
    const float windY = std::sin(windRad);
    for (const PlacedWall& pw : site.walls_) {
        if (pw.storey_ != 0 || driftIdx < 0 || pw.heightM_ < 1.0f) {
            continue;
        }
        const int windCellX = pw.cellX_ + static_cast<int>(std::lround(windX));
        const int windCellY = pw.cellY_ + static_cast<int>(std::lround(windY));
        const int wlx = windCellX - sg.originX;
        const int wly = windCellY - sg.originY;
        const bool windSideOpen = !sg.inLocal(wlx, wly) || sg.wallHeight[sg.lidx(wlx, wly)] <= 0.01f;
        if (windSideOpen && rngWeather.unit() < rules.windDriftChance_ * (0.35f + 0.65f * age)) {
            const float dx = pw.x_ + windX * rules.windDriftOffsetM_;
            const float dy = pw.y_ + windY * rules.windDriftOffsetM_;
            const float sc = rngWeather.range(0.75f, 1.15f);
            ruinGenPushPropSafe(grid, rules, site, sg, driftIdx, dx, dy, site.windDirDeg_, 0.0f, 0.0f, sc, sc, 1.0f,
                                0.02f, age * 0.25f, pw.wet_, 0.0f, 0.0f, DamagedMaterialFlag::None, "rubble_ground", true,
                                false);
        }
    }

    // Puddles in unroofed interior cells when moisture is sufficient.
    if (puddleIdx >= 0) {
        for (const PlacedFloor& pf : site.floors_) {
            if (pf.storey_ != 0 || pf.roofed_) {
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
                const float sc = rngWeather.range(0.6f, 1.05f);
                site.props_.push_back(ruinGenMakeProp(rules, puddleIdx, pf.x_ + rngWeather.range(-0.15f, 0.15f),
                                                      pf.y_ + rngWeather.range(-0.15f, 0.15f), wz + rules.puddleLiftM_,
                                                      rngWeather.range(0.0f, 360.0f), 0.0f, 0.0f, sc, sc, 1.0f, 0.0f,
                                                      0.0f, 1.0f, 0.0f, 0.0f, DamagedMaterialFlag::None, "cracked_tiles",
                                                      site.seed_, true, false, false));
            }
        }
    }

    // Tropical overgrowth pass: north-face moss -> ferns -> climbing & hanging vines -> roots lifting slabs ->
    // tropical saplings/palms & full trees through broken floors.
    const float effectiveAge = ruinGenClamp(age * era.overgrowthMult_, 0.0f, 1.45f);
    if (effectiveAge >= rules.mossMinAge_) {
        for (const PlacedWall& pw : site.walls_) {
            if (pw.storey_ == 0) {
                // Strong tropical moss bias on north-shaded (+Y) wall base!
                const float mossProb = ruinGenClamp((effectiveAge - rules.mossMinAge_) * 0.90f, 0.0f, 0.78f);
                if (rngWeather.unit() < mossProb) {
                    const int mIdx = ruinGenPickPropFromGroup(rules, "overgrowth_moss", rngWeather);
                    const bool northBias = (rngWeather.unit() < 0.72f);
                    const float mx = pw.x_ + (northBias ? rngWeather.range(-0.28f, 0.28f) : rngWeather.range(-0.45f, 0.45f));
                    const float my = pw.y_ + (northBias ? 0.36f : rngWeather.range(-0.45f, 0.45f));
                    const float sc = rngWeather.range(0.8f, 1.35f);
                    ruinGenPushPropSafe(grid, rules, site, sg, mIdx, mx, my, rngWeather.range(0.0f, 360.0f), 0.0f, 0.0f,
                                        sc, sc, rngWeather.range(0.85f, 1.3f), 0.0f, 1.0f, pw.wet_, 0.0f, 0.0f,
                                        DamagedMaterialFlag::None, "mossy_stone", true, false);
                }
            }
            // Climbing & hanging tropical vines up standing walls (all storeys!)
            if (effectiveAge >= rules.vineMinAge_ && pw.heightM_ >= 1.35f &&
                rngWeather.unit() < ruinGenClamp((effectiveAge - rules.vineMinAge_) * 0.78f, 0.0f, 0.62f)) {
                const int vIdx = ruinGenPickPropFromGroup(rules, "overgrowth_vine", rngWeather);
                if (vIdx >= 0) {
                    const int wlx = pw.cellX_ - sg.originX;
                    const int wly = pw.cellY_ - sg.originY;
                    bool hasH = false;
                    bool hasV = false;
                    ruinGenCountPlannedWallNeighbours(sg, wlx, wly, hasH, hasV);
                    const bool runsY = hasV && !hasH;
                    // Prefer north/shaded face (+Y) when running E-W
                    const float faceSign = (!runsY && rngWeather.unit() < 0.65f) ? 1.0f : ((rngWeather.below(2) == 0) ? 1.0f : -1.0f);
                    const float vx = runsY ? (pw.x_ + faceSign * 0.19f) : pw.x_;
                    const float vy = runsY ? pw.y_ : (pw.y_ + faceSign * 0.19f);
                    const float yaw = runsY ? (faceSign > 0.0f ? 90.0f : 270.0f) : (faceSign > 0.0f ? 0.0f : 180.0f);
                    const float vh = ruinGenClamp(pw.heightM_ * rngWeather.range(0.65f, 0.96f), 0.9f, 2.85f);
                    site.props_.push_back(ruinGenMakeProp(
                        rules, vIdx, vx, vy, pw.z_ + 0.08f, yaw, 0.0f, 0.0f, rngWeather.range(0.8f, 1.15f), 1.0f,
                        vh / 1.6f, 0.0f, 1.0f, pw.wet_, 0.0f, 0.0f, DamagedMaterialFlag::None, "mossy_stone", site.seed_,
                        true, true, false));
                }
            }
        }
    }

    if (effectiveAge >= rules.fernMinAge_) {
        for (const PlacedFloor& pf : site.floors_) {
            if (pf.storey_ != 0 || pf.roofed_) {
                continue;
            }
            const int lx = pf.cellX_ - sg.originX;
            const int ly = pf.cellY_ - sg.originY;
            if (!sg.inLocal(lx, ly) || sg.blocked[sg.lidx(lx, ly)] != 0 || sg.keepClear[sg.lidx(lx, ly)] != 0) {
                continue;
            }
            const float chance = (pf.intact_ ? 0.14f : 0.42f) * (effectiveAge - rules.fernMinAge_);
            if (rngWeather.unit() < chance) {
                const int fIdx = ruinGenPickPropFromGroup(rules, "overgrowth_fern", rngWeather);
                const float sc = rngWeather.range(0.8f, 1.35f);
                ruinGenPushPropSafe(grid, rules, site, sg, fIdx, pf.x_ + rngWeather.range(-0.22f, 0.22f),
                                    pf.y_ + rngWeather.range(-0.22f, 0.22f), rngWeather.range(0.0f, 360.0f), 0.0f, 0.0f,
                                    sc, sc, sc, 0.0f, 0.85f, pf.wet_, 0.0f, 0.0f, DamagedMaterialFlag::None, "mossy_stone",
                                    true, false);
            }
        }
    }

    // Roots lifting & tilting broken flagstones!
    if (effectiveAge >= rules.rootMinAge_) {
        const int rootTarget = 2 + static_cast<int>(std::floor((effectiveAge - rules.rootMinAge_) * 7.5f));
        for (int r = 0; r < rootTarget; ++r) {
            const float rx = static_cast<float>(sg.originX) + rngWeather.range(1.5f, static_cast<float>(sg.width) - 1.5f);
            const float ry = static_cast<float>(sg.originY) + rngWeather.range(1.5f, static_cast<float>(sg.height) - 1.5f);
            const int lx = static_cast<int>(std::floor(rx)) - sg.originX;
            const int ly = static_cast<int>(std::floor(ry)) - sg.originY;
            if (sg.inLocal(lx, ly) && sg.roofed[sg.lidx(lx, ly)] == 0 && sg.sealedCell[sg.lidx(lx, ly)] == 0) {
                const int rootIdx = ruinGenPickPropFromGroup(rules, "overgrowth_root", rngWeather);
                const float sc = rngWeather.range(0.82f, 1.25f);
                if (ruinGenPushPropSafe(grid, rules, site, sg, rootIdx, rx, ry, rngWeather.range(0.0f, 360.0f), 0.0f,
                                        0.0f, sc, sc, sc, 0.04f, 0.95f, 0.65f, 0.0f, 0.0f, DamagedMaterialFlag::None,
                                        "mossy_stone", true, false)) {
                    // Heave and tilt surrounding unroofed floor slabs upward around this root!
                    for (PlacedFloor& pf : site.floors_) {
                        if (pf.storey_ != 0 || pf.roofed_) {
                            continue;
                        }
                        const float dist = std::hypot(pf.x_ - rx, pf.y_ - ry);
                        if (dist < 1.85f) {
                            const float factor = 1.0f - (dist / 1.85f);
                            const float tiltMag =
                                rngWeather.range(rules.rootLiftSlabTiltMinDeg_, rules.rootLiftSlabTiltMaxDeg_) * factor;
                            const float dx = pf.x_ - rx;
                            const float dy = pf.y_ - ry;
                            pf.tiltPitchDeg_ = (dy >= 0.0f ? -tiltMag : tiltMag);
                            pf.tiltRollDeg_ = (dx >= 0.0f ? tiltMag : -tiltMag);
                            pf.liftM_ = std::max(pf.liftM_, 0.16f * factor);
                            pf.cracked_ = true;
                        }
                    }
                }
            }
        }
    }

    // Tropical palm saplings bursting through broken floors (earlier than full mature trees!).
    if (effectiveAge >= rules.saplingMinAge_) {
        int saplingsPlaced = 0;
        const int maxSaplings = (site.kind_ == RuinKind::OvergrownTemple) ? 5 : 3;
        for (const PlacedFloor& pf : site.floors_) {
            if (saplingsPlaced >= maxSaplings || pf.storey_ != 0 || pf.roofed_) {
                continue;
            }
            const int lx = pf.cellX_ - sg.originX;
            const int ly = pf.cellY_ - sg.originY;
            if (!sg.inLocal(lx, ly) || sg.blocked[sg.lidx(lx, ly)] != 0 || sg.keepClear[sg.lidx(lx, ly)] != 0 ||
                sg.sealedCell[sg.lidx(lx, ly)] != 0) {
                continue;
            }
            bool clearOfWalls = true;
            for (const PlacedWall& pw : site.walls_) {
                if (pw.storey_ == 0 && std::hypot(pf.x_ - pw.x_, pf.y_ - pw.y_) < 1.15f) {
                    clearOfWalls = false;
                    break;
                }
            }
            if (!clearOfWalls || rngWeather.unit() > (pf.intact_ ? 0.10f : 0.28f)) {
                continue;
            }
            const int sapIdx = ruinGenPickPropFromGroup(rules, "overgrowth_sapling", rngWeather);
            const float sc = rngWeather.range(0.75f, 1.18f);
            if (ruinGenPushPropSafe(grid, rules, site, sg, sapIdx, pf.x_, pf.y_, rngWeather.range(0.0f, 360.0f),
                                    rngWeather.range(-5.0f, 5.0f), rngWeather.range(-5.0f, 5.0f), sc, sc, sc, 0.02f, 0.9f,
                                    pf.wet_, 0.0f, 0.0f, DamagedMaterialFlag::None, "mossy_stone", false, false)) {
                ++saplingsPlaced;
            }
        }
    }

    // Full tropical trees (palms, cecropias, oaks) growing straight up through unroofed broken floors.
    if (effectiveAge >= rules.treeThroughFloorMinAge_) {
        static const char* kTreeDefs[3] = {"Plant_TreePalm", "Plant_TreeCecropia", "Plant_TreeOak"};
        int treesPlaced = 0;
        const int maxTrees = (site.kind_ == RuinKind::OvergrownTemple) ? 4 : 2;
        for (const PlacedFloor& pf : site.floors_) {
            if (treesPlaced >= maxTrees || pf.storey_ != 0 || pf.roofed_ || pf.intact_) {
                continue;
            }
            const int lx = pf.cellX_ - sg.originX;
            const int ly = pf.cellY_ - sg.originY;
            if (!sg.inLocal(lx, ly) || sg.blocked[sg.lidx(lx, ly)] != 0 || sg.keepClear[sg.lidx(lx, ly)] != 0 ||
                sg.sealedCell[sg.lidx(lx, ly)] != 0) {
                continue;
            }
            bool clearOfWalls = true;
            for (const PlacedWall& pw : site.walls_) {
                if (pw.storey_ == 0 && std::hypot(pf.x_ - pw.x_, pf.y_ - pw.y_) < rules.treeWallClearanceM_) {
                    clearOfWalls = false;
                    break;
                }
            }
            if (!clearOfWalls || rngWeather.unit() > 0.25f) {
                continue;
            }
            // Bias toward tropical palms & cecropias
            const uint32_t ti = (rngWeather.below(4) < 2) ? 0U : (rngWeather.below(2) == 0 ? 1U : 2U);
            ruinGenPlaceThing(grid, rules, site, sg, kTreeDefs[ti], "", pf.cellX_, pf.cellY_, 0, 1, 1,
                              rngWeather.range(0.0f, 360.0f), 250, 1.0f, true, DamagedMaterialFlag::None);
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
                                                 [gx, gy](const PlacedWall& w) {
                                                     return w.storey_ == 0 && w.cellX_ == gx && w.cellY_ == gy;
                                                 }),
                                  site.walls_.end());
                site.things_.erase(std::remove_if(site.things_.begin(), site.things_.end(),
                                                  [gx, gy](const PlacedThing& t) {
                                                      return t.storey_ == 0 && t.blocksWalk_ && gx >= t.cellX_ &&
                                                             gx < t.cellX_ + t.sizeX_ && gy >= t.cellY_ &&
                                                             gy < t.cellY_ + t.sizeY_;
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
// Archetype Builders (all 11 types)
// ---------------------------------------------------------------------------

void ruinGenBuildLegacyRuin(const TerrainGrid& grid, const RuinRules& rules, RuinSite& site, RuinGenSiteGrid& sg) {
    Rng rng(splitMix64(site.seed_ ^ kRuinGenStreamLayout), 1);
    site.variantTag_ = "legacy_rect";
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
                pw.storey_ = 0;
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
                pw.northMoss_ = ruinGenClamp(pw.moss_ + 0.25f, 0.0f, 1.0f);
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
                    const float sc = rng.range(0.6f, 0.9f);
                    ruinGenPushPropSafe(grid, rules, site, sg, pIdx, wx, wy, rng.range(0.0f, 360.0f), 0.0f, 0.0f, sc, sc,
                                        sc, 0.02f, site.age01_ * 0.4f, 0.2f, 0.0f, 0.0f, DamagedMaterialFlag::Damaged,
                                        "rubble_ground", false, false, true);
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
    const int rot90 = static_cast<int>(rng.below(4));
    site.orientationDeg_ = rot90 * 90;
    const int pw = (rot90 % 2 == 0) ? sg.width : sg.height;
    const int ph = (rot90 % 2 == 0) ? sg.height : sg.width;

    // 4 distinct plan shapes per seed: rect_cabin, l_homestead, porch_cottage, t_wing
    const uint32_t shapeRoll = rng.below(4);
    const bool lCut = (shapeRoll == 1 && pw >= 10 && ph >= 9);
    const bool hasPorch = (shapeRoll == 2 && ph >= 9);
    const bool tWing = (shapeRoll == 3 && pw >= 11 && ph >= 9);
    site.variantTag_ = lCut ? "l_homestead" : (hasPorch ? "porch_cottage" : (tWing ? "t_wing" : "rect_cabin"));

    const int cutW = lCut ? (pw / 3) : 0;
    const int cutH = lCut ? (ph / 3) : 0;
    const int porchY = hasPorch ? 2 : 1;
    const int splitU = ruinGenClampInt(pw / 2 + static_cast<int>(rng.below(3)) - 1, 4, pw - 4);

    auto insideFootprint = [&](int u, int v) {
        if (u < 1 || v < porchY || u >= pw - 1 || v >= ph - 1) {
            return false;
        }
        if (lCut && u >= (pw - 1 - cutW) && v < (porchY + cutH)) {
            return false;
        }
        if (tWing && (u < 3 || u >= pw - 3) && v < porchY + 2) {
            return false;
        }
        return true;
    };

    for (int v = 0; v < ph; ++v) {
        for (int u = 0; u < pw; ++u) {
            int lx = 0;
            int ly = 0;
            ruinGenMapRotCoord(u, v, pw, ph, rot90, lx, ly);
            const size_t idx = sg.lidx(lx, ly);
            if (!insideFootprint(u, v)) {
                // Wooden porch deck in front of porch_cottage
                if (hasPorch && v == 1 && u >= 2 && u < pw - 2) {
                    sg.hasFloor[idx] = 1;
                }
                continue;
            }
            const bool border = !insideFootprint(u - 1, v) || !insideFootprint(u + 1, v) ||
                                !insideFootprint(u, v - 1) || !insideFootprint(u, v + 1);
            if (border) {
                sg.wallPlan[idx] = 1;
                sg.hasFloor[idx] = 1;
            } else if (u == splitU) {
                sg.wallPlan[idx] = 2;
                sg.hasFloor[idx] = 1;
            } else {
                sg.roomId[idx] = (u < splitU) ? 0 : 1;
                sg.hasFloor[idx] = 1;
            }
        }
    }

    auto carveDoorUV = [&](int u, int v) {
        int lx = 0;
        int ly = 0;
        ruinGenMapRotCoord(u, v, pw, ph, rot90, lx, ly);
        if (!sg.inLocal(lx, ly)) {
            return;
        }
        sg.wallPlan[sg.lidx(lx, ly)] = 4;
        sg.keepClear[sg.lidx(lx, ly)] = 1;
        for (int dv = -1; dv <= 1; ++dv) {
            for (int du = -1; du <= 1; ++du) {
                if (std::abs(du) + std::abs(dv) == 1) {
                    int nlx = 0;
                    int nly = 0;
                    ruinGenMapRotCoord(u + du, v + dv, pw, ph, rot90, nlx, nly);
                    if (sg.inLocal(nlx, nly)) {
                        sg.keepClear[sg.lidx(nlx, nly)] = 1;
                    }
                }
            }
        }
    };

    const int frontDoorU = ruinGenClampInt(splitU - 2, 2, pw - 3);
    const int backDoorU = ruinGenClampInt(splitU + 2, 2, pw - 3);
    const int innerDoorV = ruinGenClampInt((porchY + ph - 1) / 2, porchY + 1, ph - 3);
    // Find actual front wall v at frontDoorU
    for (int v = porchY; v < ph - 1; ++v) {
        if (insideFootprint(frontDoorU, v)) {
            carveDoorUV(frontDoorU, v);
            break;
        }
    }
    carveDoorUV(backDoorU, ph - 2);
    carveDoorUV(splitU, innerDoorV);

    // Legible window openings along long exterior walls!
    ruinGenMarkExteriorWindows(rules, sg, rng, rules.windowOpeningChance_, 2);

    // 1-2 localized damage epicentres (so one side/corner breaks into stepped runs while the opposite end + gable stands!)
    std::vector<RuinGenEpicentre> epicentres;
    const int epCount = (rng.unit() < 0.65f) ? 1 : 2;
    for (int e = 0; e < epCount; ++e) {
        // Place primary breach near one side/corner rather than obliterating every wall uniformly
        const float eu = (e == 0) ? rng.range(static_cast<float>(pw) * 0.55f, static_cast<float>(pw) - 1.5f)
                                  : rng.range(1.5f, static_cast<float>(pw) * 0.45f);
        const float ev = (e == 0) ? rng.range(static_cast<float>(porchY), static_cast<float>(ph) * 0.55f)
                                  : rng.range(static_cast<float>(ph) * 0.55f, static_cast<float>(ph) - 1.5f);
        int elx = 0;
        int ely = 0;
        ruinGenMapRotCoord(ruinGenClampInt(static_cast<int>(eu), 1, pw - 2),
                           ruinGenClampInt(static_cast<int>(ev), 1, ph - 2), pw, ph, rot90, elx, ely);
        epicentres.push_back(RuinGenEpicentre{static_cast<float>(sg.originX + elx) + 0.5f,
                                              static_cast<float>(sg.originY + ely) + 0.5f,
                                              rng.range(rules.epicentreRadiusMinM_, rules.epicentreRadiusMaxM_),
                                              rng.unit() < era.fireChance_});
    }

    ruinGenApplyStructuralDecayAndWeathering(grid, rules, mat, era, epicentres, false, true, 1, site, sg);

    // Interior salvageable furniture (RimWorld defs & HP): Bed, Table1x2.
    Rng rngFurn(splitMix64(site.seed_ ^ kRuinGenStreamWreck), 1);
    int blx = 0;
    int bly = 0;
    ruinGenMapRotCoord(ruinGenClampInt(splitU + 1, 2, pw - 4), ruinGenClampInt(ph - 4, 2, ph - 4), pw, ph, rot90, blx, bly);
    if (ruinGenCanPlaceThing(grid, rules, sg, sg.originX + blx, sg.originY + bly, 1, 2)) {
        ruinGenPlaceThing(grid, rules, site, sg, "Bed", "WoodLog", sg.originX + blx, sg.originY + bly, 0, 1, 2,
                          static_cast<float>(site.orientationDeg_), rules.bedHp_, rngFurn.range(0.25f, 0.7f), true,
                          DamagedMaterialFlag::Damaged);
    }
    int tlx = 0;
    int tly = 0;
    ruinGenMapRotCoord(2, ruinGenClampInt((porchY + ph) / 2, 2, ph - 4), pw, ph, rot90, tlx, tly);
    if (ruinGenCanPlaceThing(grid, rules, sg, sg.originX + tlx, sg.originY + tly, 1, 2)) {
        ruinGenPlaceThing(grid, rules, site, sg, "Table1x2", "WoodLog", sg.originX + tlx, sg.originY + tly, 0, 1, 2,
                          static_cast<float>((site.orientationDeg_ + 90) % 360), rules.table1x2Hp_,
                          rngFurn.range(0.3f, 0.75f), true, DamagedMaterialFlag::Damaged);
    }

    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, RuinKind::ColonyHouse);
    if (arch != nullptr && rngFurn.unit() < arch->lootChance_) {
        int llx = 0;
        int lly = 0;
        ruinGenMapRotCoord(ruinGenClampInt(splitU - 1, 2, pw - 3), ruinGenClampInt(ph - 3, 2, ph - 3), pw, ph, rot90, llx,
                           lly);
        const int gx = sg.originX + llx;
        const int gy = sg.originY + lly;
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
    const int rot90 = static_cast<int>(rng.below(4));
    site.orientationDeg_ = rot90 * 90;
    const int pw = (rot90 % 2 == 0) ? sg.width : sg.height;
    const int ph = (rot90 % 2 == 0) ? sg.height : sg.width;

    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, RuinKind::PreWarBunker);
    const bool hasVault = (pw >= 12 && ph >= 10 && arch != nullptr && rng.unit() < arch->ancientDangerChance_);
    const bool twoStorey = (rng.unit() < rules.bunkerSecondStoreyChance_);
    const bool lBastion = (!hasVault && pw >= 13 && ph >= 11 && rng.below(2) == 0);
    site.variantTag_ = twoStorey ? (lBastion ? "2f_l_bastion" : "2f_command_bunker") : "1f_pillbox_bunker";

    const int vaultSplitU = hasVault ? (pw - 6) : (pw / 2);

    for (int v = 2; v < ph - 2; ++v) {
        for (int u = 2; u < pw - 2; ++u) {
            if (lBastion && u > pw - 6 && v < 5) {
                continue;
            }
            int lx = 0;
            int ly = 0;
            ruinGenMapRotCoord(u, v, pw, ph, rot90, lx, ly);
            const size_t idx = sg.lidx(lx, ly);
            const bool outer = (u == 2 || v == 2 || u == pw - 3 || v == ph - 3) ||
                               (lBastion && ((u == pw - 6 && v <= 5) || (v == 5 && u >= pw - 6)));
            const bool vaultWall = hasVault && (u == vaultSplitU || ((u >= vaultSplitU) && outer));
            if (vaultWall) {
                sg.wallPlan[idx] = 3;
                sg.hasFloor[idx] = 1;
            } else if (outer) {
                sg.wallPlan[idx] = 1;
                sg.hasFloor[idx] = 1;
            } else if (!hasVault && u == vaultSplitU) {
                sg.wallPlan[idx] = 2;
                sg.hasFloor[idx] = 1;
            } else {
                sg.roomId[idx] = (u < vaultSplitU) ? 0 : 1;
                sg.hasFloor[idx] = 1;
                if (hasVault && u > vaultSplitU) {
                    sg.sealedCell[idx] = 1;
                }
            }
        }
    }

    auto setDoorUV = [&](int u, int v) {
        int lx = 0;
        int ly = 0;
        ruinGenMapRotCoord(u, v, pw, ph, rot90, lx, ly);
        if (sg.inLocal(lx, ly)) {
            sg.wallPlan[sg.lidx(lx, ly)] = 4;
            sg.keepClear[sg.lidx(lx, ly)] = 1;
        }
    };
    const int entryU = ruinGenClampInt(4, 3, vaultSplitU - 2);
    setDoorUV(entryU, 2);
    setDoorUV(entryU + 1, 2);
    int elx = 0;
    int ely = 0;
    ruinGenMapRotCoord(entryU, 1, pw, ph, rot90, elx, ely);
    if (sg.inLocal(elx, ely)) sg.keepClear[sg.lidx(elx, ely)] = 1;
    ruinGenMapRotCoord(entryU, 3, pw, ph, rot90, elx, ely);
    if (sg.inLocal(elx, ely)) sg.keepClear[sg.lidx(elx, ely)] = 1;
    if (!hasVault) {
        setDoorUV(vaultSplitU, ph / 2);
    }

    // Bunker firing slits / narrow observation windows
    ruinGenMarkExteriorWindows(rules, sg, rng, 0.34f, 3);

    std::vector<RuinGenEpicentre> epicentres;
    int epLx = 0;
    int epLy = 0;
    ruinGenMapRotCoord(3, ph - 3, pw, ph, rot90, epLx, epLy);
    epicentres.push_back(RuinGenEpicentre{static_cast<float>(sg.originX + epLx) + 0.5f,
                                          static_cast<float>(sg.originY + epLy) + 0.5f,
                                          rng.range(3.0f, 4.6f), rng.unit() < era.fireChance_});

    ruinGenApplyStructuralDecayAndWeathering(grid, rules, mat, era, epicentres, hasVault, false, twoStorey ? 2 : 1, site,
                                             sg);

    // Jammed blast door + exterior concrete Jersey barriers.
    Rng rngW(splitMix64(site.seed_ ^ kRuinGenStreamWreck), 1);
    const int blastDoorIdx = ruinGenFindPropByKind(rules, "Ruin_BunkerBlastDoor_Jammed");
    if (blastDoorIdx >= 0) {
        int bdlx = 0;
        int bdly = 0;
        ruinGenMapRotCoord(entryU + 1, 2, pw, ph, rot90, bdlx, bdly);
        ruinGenPushPropSafe(grid, rules, site, sg, blastDoorIdx, static_cast<float>(sg.originX + bdlx) + 0.5f,
                            static_cast<float>(sg.originY + bdly) + 0.5f, static_cast<float>(site.orientationDeg_) + 22.0f,
                            6.0f, 0.0f, 0.95f, 0.95f, 0.95f, 0.02f, site.age01_ * 0.35f, 0.4f, 0.2f, 0.7f,
                            DamagedMaterialFlag::Damaged, "rusted_metal", false, false, true);
    }

    const int barrierIdx = ruinGenPickPropFromGroup(rules, "barricade_prop", rngW);
    for (int b = 0; b < 2; ++b) {
        int blx = 0;
        int bly = 0;
        ruinGenMapRotCoord(ruinGenClampInt(2 + b * 5, 1, pw - 2), 0, pw, ph, rot90, blx, bly);
        ruinGenPushPropSafe(grid, rules, site, sg, barrierIdx, static_cast<float>(sg.originX + blx) + 0.5f,
                            static_cast<float>(sg.originY + bly) + 0.5f,
                            static_cast<float>(site.orientationDeg_) + rngW.range(-12.0f, 12.0f), 0.0f, 0.0f, 0.9f, 0.9f,
                            0.9f, 0.02f, site.age01_ * 0.45f, 0.35f, 0.15f, 0.1f, DamagedMaterialFlag::Damaged,
                            "weathered_concrete", false, true);
    }

    if (hasVault) {
        int caskets = 0;
        for (int cv = 4; cv < ph - 4 && caskets < 3; cv += 2) {
            int clx = 0;
            int cly = 0;
            ruinGenMapRotCoord(vaultSplitU + 2, cv, pw, ph, rot90, clx, cly);
            const int gx = sg.originX + clx;
            const int gy = sg.originY + cly;
            if (ruinGenCanPlaceThing(grid, rules, sg, gx, gy, 1, 2)) {
                ruinGenPlaceThing(grid, rules, site, sg, "CryptosleepCasket", "Steel", gx, gy, 0, 1, 2, 0.0f,
                                  rules.cryptosleepCasketHp_, 0.92f, true, DamagedMaterialFlag::None);
                ++caskets;
            }
        }
        int llx = 0;
        int lly = 0;
        ruinGenMapRotCoord(vaultSplitU + 1, ph / 2, pw, ph, rot90, llx, lly);
        const int lx = sg.originX + llx;
        const int ly = sg.originY + lly;
        const float wx = static_cast<float>(lx) + 0.5f;
        const float wy = static_cast<float>(ly) + 0.5f;
        site.lootHooks_.push_back(LootHook{"AncientDanger", lx, ly, wx, wy,
                                           effectiveGroundHeight(grid, site.carves_, wx, wy), 450.0f, true});
        site.dangerHooks_.push_back(DangerRoomHook{"AncientDanger", sg.originX + llx, sg.originY + 2, 4, ph - 4, caskets,
                                                   lx, ly});
    } else if (arch != nullptr && rngW.unit() < arch->lootChance_) {
        int llx = 0;
        int lly = 0;
        ruinGenMapRotCoord(ruinGenClampInt(pw - 5, 3, pw - 4), ph / 2, pw, ph, rot90, llx, lly);
        const int gx = sg.originX + llx;
        const int gy = sg.originY + lly;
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
    const int rot90 = static_cast<int>(rng.below(4));
    site.orientationDeg_ = rot90 * 90;
    const int pw = (rot90 % 2 == 0) ? sg.width : sg.height;
    const int ph = (rot90 % 2 == 0) ? sg.height : sg.width;

    const uint32_t style = rng.below(3);
    site.variantTag_ = (style == 0) ? "colonnade_sanctum" : ((style == 1) ? "stepped_shrine" : "cloister_court");

    const int sanctumV0 = (style == 1) ? (ph / 2) : (ph / 2 - 1);
    for (int v = 1; v < ph - 1; ++v) {
        for (int u = 1; u < pw - 1; ++u) {
            int lx = 0;
            int ly = 0;
            ruinGenMapRotCoord(u, v, pw, ph, rot90, lx, ly);
            const size_t idx = sg.lidx(lx, ly);
            sg.hasFloor[idx] = 1;
            const bool outer = (u == 1 || u == pw - 2 || v == ph - 2 || v == 1);
            if (v >= sanctumV0) {
                const bool shrink = (style == 1 && (u == 1 || u == pw - 2));
                if (shrink) {
                    continue;
                }
                const int uMin = (style == 1) ? 2 : 1;
                const int uMax = (style == 1) ? (pw - 3) : (pw - 2);
                if (u == uMin || u == uMax || v == ph - 2 || v == sanctumV0) {
                    sg.wallPlan[idx] = 1;
                } else {
                    sg.roomId[idx] = 1;
                }
            } else if (style == 2 && (u == 1 || u == pw - 2)) {
                sg.wallPlan[idx] = 1;
            } else if (!outer) {
                sg.roomId[idx] = 0;
            }
        }
    }

    const int midU = pw / 2;
    for (int du = -1; du <= 0; ++du) {
        int lx = 0;
        int ly = 0;
        ruinGenMapRotCoord(midU + du, sanctumV0, pw, ph, rot90, lx, ly);
        sg.wallPlan[sg.lidx(lx, ly)] = 4;
        sg.keepClear[sg.lidx(lx, ly)] = 1;
        ruinGenMapRotCoord(midU + du, sanctumV0 - 1, pw, ph, rot90, lx, ly);
        if (sg.inLocal(lx, ly)) sg.keepClear[sg.lidx(lx, ly)] = 1;
        ruinGenMapRotCoord(midU + du, sanctumV0 + 1, pw, ph, rot90, lx, ly);
        if (sg.inLocal(lx, ly)) sg.keepClear[sg.lidx(lx, ly)] = 1;
    }

    ruinGenMarkExteriorWindows(rules, sg, rng, 0.30f, 3);

    std::vector<RuinGenEpicentre> epicentres;
    int epLx = 0;
    int epLy = 0;
    ruinGenMapRotCoord(2, ph - 3, pw, ph, rot90, epLx, epLy);
    epicentres.push_back(RuinGenEpicentre{static_cast<float>(sg.originX + epLx) + 0.5f,
                                          static_cast<float>(sg.originY + epLy) + 0.5f,
                                          rng.range(3.0f, 4.8f), false});

    ruinGenApplyStructuralDecayAndWeathering(grid, rules, mat, era, epicentres, false, false, 1, site, sg);

    // Flanking stone columns + toppled pillars + split altar.
    Rng rngT(splitMix64(site.seed_ ^ kRuinGenStreamWreck), 1);
    const int pillarIdx = ruinGenFindPropByKind(rules, "Ruin_StainedPillar_A");
    for (int v = 2; v < sanctumV0; v += 3) {
        const int colUs[2] = {2, pw - 3};
        for (int cu : colUs) {
            int lx = 0;
            int ly = 0;
            ruinGenMapRotCoord(cu, v, pw, ph, rot90, lx, ly);
            const int gx = sg.originX + lx;
            const int gy = sg.originY + ly;
            if (rngT.unit() < 0.72f && ruinGenCanPlaceThing(grid, rules, sg, gx, gy, 1, 1)) {
                ruinGenPlaceThing(grid, rules, site, sg, "Column", mat.defName_, gx, gy, 0, 1, 1, 0.0f, rules.columnHp_,
                                  rngT.range(0.35f, 0.85f), true, DamagedMaterialFlag::Damaged);
            } else if (pillarIdx >= 0) {
                ruinGenPushPropSafe(grid, rules, site, sg, pillarIdx, static_cast<float>(gx) + 0.5f,
                                    static_cast<float>(gy) + 0.5f, rngT.range(0.0f, 360.0f), rngT.range(65.0f, 85.0f),
                                    0.0f, 0.85f, 0.85f, 0.85f, 0.1f, 0.85f, 0.5f, 0.0f, 0.0f,
                                    DamagedMaterialFlag::Damaged, "mossy_stone", false, false, true);
            }
        }
    }

    const int altarIdx = ruinGenFindPropByKind(rules, "Ruin_TempleAltar_Broken");
    if (altarIdx >= 0) {
        int alx = 0;
        int aly = 0;
        ruinGenMapRotCoord(midU, ph - 4, pw, ph, rot90, alx, aly);
        ruinGenPushPropSafe(grid, rules, site, sg, altarIdx, static_cast<float>(sg.originX + alx) + 0.5f,
                            static_cast<float>(sg.originY + aly) + 0.5f, static_cast<float>(site.orientationDeg_), 0.0f,
                            rngT.range(-5.0f, 5.0f), 1.0f, 1.0f, 1.0f, 0.02f, 0.85f, 0.55f, 0.0f, 0.0f,
                            DamagedMaterialFlag::Damaged, "mossy_stone", false, true);
    }

    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, RuinKind::OvergrownTemple);
    if (arch != nullptr && rngT.unit() < arch->lootChance_) {
        int llx = 0;
        int lly = 0;
        ruinGenMapRotCoord(midU, sanctumV0 + 2, pw, ph, rot90, llx, lly);
        const int gx = sg.originX + llx;
        const int gy = sg.originY + lly;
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
    const int rot90 = static_cast<int>(rng.below(4));
    site.orientationDeg_ = rot90 * 90;
    const int pw = (rot90 % 2 == 0) ? sg.width : sg.height;
    const int ph = (rot90 % 2 == 0) ? sg.height : sg.width;

    const bool twoStorey = (rng.unit() < rules.industrialSecondStoreyChance_);
    site.variantTag_ = twoStorey ? "2f_factory_bay" : "1f_warehouse_yard";

    const int shedW = ruinGenClampInt(pw / 2 + 2, 7, pw - 5);
    for (int v = 1; v < ph - 1; ++v) {
        for (int u = 1; u < pw - 1; ++u) {
            int lx = 0;
            int ly = 0;
            ruinGenMapRotCoord(u, v, pw, ph, rot90, lx, ly);
            const size_t idx = sg.lidx(lx, ly);
            sg.hasFloor[idx] = 1;
            if (u < shedW) {
                const bool wallCell = (u == 1 || u == shedW - 1 || v == 1 || v == ph - 2);
                if (wallCell) {
                    sg.wallPlan[idx] = 1;
                } else {
                    sg.roomId[idx] = 0;
                }
            }
        }
    }

    const int bayV = ph / 2;
    for (int dv = -1; dv <= 0; ++dv) {
        int lx = 0;
        int ly = 0;
        ruinGenMapRotCoord(shedW - 1, bayV + dv, pw, ph, rot90, lx, ly);
        sg.wallPlan[sg.lidx(lx, ly)] = 4;
        sg.keepClear[sg.lidx(lx, ly)] = 1;
    }
    int slx = 0;
    int sly = 0;
    ruinGenMapRotCoord(3, 1, pw, ph, rot90, slx, sly);
    sg.wallPlan[sg.lidx(slx, sly)] = 4;
    sg.keepClear[sg.lidx(slx, sly)] = 1;

    ruinGenMarkExteriorWindows(rules, sg, rng, 0.44f, 2);

    std::vector<RuinGenEpicentre> epicentres;
    int epLx = 0;
    int epLy = 0;
    ruinGenMapRotCoord(shedW - 1, ph - 2, pw, ph, rot90, epLx, epLy);
    epicentres.push_back(RuinGenEpicentre{static_cast<float>(sg.originX + epLx) + 0.5f,
                                          static_cast<float>(sg.originY + epLy) + 0.5f,
                                          rng.range(3.0f, 4.6f), rng.unit() < era.fireChance_});

    // Industrial warehouses use concrete/rebar structural walls when 2 storeys so hanging slabs & rebar read clearly.
    MaterialProfile indMat = mat;
    if (twoStorey) {
        indMat.hasRebar_ = true;
    }
    ruinGenApplyStructuralDecayAndWeathering(grid, rules, indMat, era, epicentres, false, false, twoStorey ? 2 : 1, site,
                                             sg);

    Rng rngI(splitMix64(site.seed_ ^ kRuinGenStreamWreck), 1);
    int glx = 0;
    int gly = 0;
    ruinGenMapRotCoord(2, ph - 5, pw, ph, rot90, glx, gly);
    if (ruinGenCanPlaceThing(grid, rules, sg, sg.originX + glx, sg.originY + gly, 2, 2)) {
        ruinGenPlaceThing(grid, rules, site, sg, "ChemfuelGenerator", "Steel", sg.originX + glx, sg.originY + gly, 0, 2,
                          2, 0.0f, rules.generatorHp_, rngI.range(0.2f, 0.6f), true, DamagedMaterialFlag::Burnt);
    }
    int blx = 0;
    int bly = 0;
    ruinGenMapRotCoord(2, 3, pw, ph, rot90, blx, bly);
    if (ruinGenCanPlaceThing(grid, rules, sg, sg.originX + blx, sg.originY + bly, 1, 2)) {
        ruinGenPlaceThing(grid, rules, site, sg, "Battery", "Steel", sg.originX + blx, sg.originY + bly, 0, 1, 2, 0.0f,
                          rules.batteryHp_, rngI.range(0.2f, 0.65f), true, DamagedMaterialFlag::Damaged);
    }

    const int barrelA = ruinGenFindPropByKind(rules, "Ind_RustyBarrel_A");
    const int barrelB = ruinGenFindPropByKind(rules, "Ind_RustyBarrel_B");
    const int pipeIdx = ruinGenFindPropByKind(rules, "Ind_ConcretePipe_A");
    const int scaffIdx = ruinGenFindPropByKind(rules, "Ind_Scaffolding_A");
    const int palletIdx = ruinGenFindPropByKind(rules, "Ind_PalletTarp_A");
    const int fenceIdx = ruinGenFindPropByKind(rules, "Ind_IronFence_A");

    for (int i = 0; i < 7; ++i) {
        const int u = shedW + 1 + static_cast<int>(rngI.below(static_cast<uint32_t>(std::max(1, pw - shedW - 2))));
        const int v = 2 + static_cast<int>(rngI.below(static_cast<uint32_t>(std::max(1, ph - 4))));
        int lx = 0;
        int ly = 0;
        ruinGenMapRotCoord(u, v, pw, ph, rot90, lx, ly);
        const float px = static_cast<float>(sg.originX + lx) + 0.5f;
        const float py = static_cast<float>(sg.originY + ly) + 0.5f;
        const int pick = (i == 0 && pipeIdx >= 0) ? pipeIdx
                         : (i == 1 && scaffIdx >= 0) ? scaffIdx
                         : (i == 2 && palletIdx >= 0) ? palletIdx
                         : ((rngI.below(2) == 0) ? barrelA : barrelB);
        const float sc = rngI.range(0.85f, 1.12f);
        ruinGenPushPropSafe(grid, rules, site, sg, pick, px, py, rngI.range(0.0f, 360.0f), 0.0f, 0.0f, sc, sc, sc, 0.01f,
                            site.age01_ * 0.35f, 0.4f, 0.3f, 0.85f, DamagedMaterialFlag::Damaged, "rusted_metal", false,
                            true);
    }

    if (fenceIdx >= 0) {
        for (int v = 2; v < ph - 2; v += 3) {
            if (rngI.unit() < 0.7f) {
                int lx = 0;
                int ly = 0;
                ruinGenMapRotCoord(pw - 1, v, pw, ph, rot90, lx, ly);
                ruinGenPushPropSafe(grid, rules, site, sg, fenceIdx, static_cast<float>(sg.originX + lx) + 0.5f,
                                    static_cast<float>(sg.originY + ly) + 0.5f,
                                    static_cast<float>((site.orientationDeg_ + 90) % 360) + rngI.range(-6.0f, 6.0f),
                                    rngI.range(-5.0f, 5.0f), 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, site.age01_ * 0.3f, 0.4f, 0.1f,
                                    0.85f, DamagedMaterialFlag::Damaged, "rusted_metal", false, true);
            }
        }
    }

    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, RuinKind::IndustrialYard);
    if (arch != nullptr && rngI.unit() < arch->lootChance_) {
        int llx = 0;
        int lly = 0;
        ruinGenMapRotCoord(ruinGenClampInt(shedW - 3, 2, shedW - 2), bayV, pw, ph, rot90, llx, lly);
        const int gx = sg.originX + llx;
        const int gy = sg.originY + lly;
        const float wx = static_cast<float>(gx) + 0.5f;
        const float wy = static_cast<float>(gy) + 0.5f;
        site.lootHooks_.push_back(LootHook{arch->lootTable_, gx, gy, wx, wy,
                                           effectiveGroundHeight(grid, site.carves_, wx, wy), 240.0f, false});
    }
    ruinGenEnsureWalkability(grid, rules, site, sg);
}

void ruinGenBuildTenementShell(const TerrainGrid& grid,
                               const RuinRules& rules,
                               const MaterialProfile& mat,
                               const EraProfile& era,
                               RuinSite& site,
                               RuinGenSiteGrid& sg) {
    // 3-4 storey Thalassa outskirts urban tenement shell:
    // regular rhythmic apartment windows, interior unit partitions, corner stairwell with broken stairs,
    // collapsed upper corner/bay exposing multi-storey cutaway, hanging concrete floor slabs on bent rebar,
    // massive ground-level rubble cones, tropical vines & palms reclaiming open upper rooms!
    Rng rng(splitMix64(site.seed_ ^ kRuinGenStreamLayout), 1);
    const int rot90 = static_cast<int>(rng.below(4));
    site.orientationDeg_ = rot90 * 90;
    const int pw = (rot90 % 2 == 0) ? sg.width : sg.height;
    const int ph = (rot90 % 2 == 0) ? sg.height : sg.width;

    const int storeys =
        rules.tenementMinStoreys_ +
        static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, rules.tenementMaxStoreys_ - rules.tenementMinStoreys_ + 1))));

    const uint32_t shapeRoll = rng.below(3);
    const bool lBlock = (shapeRoll == 1 && pw >= 13 && ph >= 11);
    const bool uCourt = (shapeRoll == 2 && pw >= 14 && ph >= 11);
    site.variantTag_ =
        std::to_string(storeys) + "f_" + (lBlock ? "l_tenement" : (uCourt ? "u_courtyard" : "slab_tenement"));

    const int cutW = pw / 3;
    const int cutH = ph / 3;
    const int splitU = pw / 2;
    const int splitV = ph / 2;

    auto insideBlock = [&](int u, int v) {
        if (u < 1 || v < 1 || u >= pw - 1 || v >= ph - 1) {
            return false;
        }
        if (lBlock && u >= pw - 1 - cutW && v < 1 + cutH) {
            return false;
        }
        if (uCourt && u >= cutW + 1 && u < pw - 1 - cutW && v < 1 + cutH) {
            return false;
        }
        return true;
    };

    for (int v = 0; v < ph; ++v) {
        for (int u = 0; u < pw; ++u) {
            if (!insideBlock(u, v)) {
                continue;
            }
            int lx = 0;
            int ly = 0;
            ruinGenMapRotCoord(u, v, pw, ph, rot90, lx, ly);
            const size_t idx = sg.lidx(lx, ly);
            const bool border = !insideBlock(u - 1, v) || !insideBlock(u + 1, v) ||
                                !insideBlock(u, v - 1) || !insideBlock(u, v + 1);
            sg.hasFloor[idx] = 1;
            if (border) {
                sg.wallPlan[idx] = 1;
            } else if (u == splitU || v == splitV) {
                sg.wallPlan[idx] = 2;
            } else {
                sg.roomId[idx] = static_cast<int8_t>((u >= splitU ? 1 : 0) + (v >= splitV ? 2 : 0));
            }
        }
    }

    auto carveDoorUV = [&](int u, int v) {
        int lx = 0;
        int ly = 0;
        ruinGenMapRotCoord(u, v, pw, ph, rot90, lx, ly);
        if (sg.inLocal(lx, ly)) {
            sg.wallPlan[sg.lidx(lx, ly)] = 4;
            sg.keepClear[sg.lidx(lx, ly)] = 1;
        }
    };
    // Street lobby doorway + interior apartment doorways
    carveDoorUV(ruinGenClampInt(3, 2, splitU - 1), 1);
    carveDoorUV(ruinGenClampInt(4, 2, splitU - 1), 1);
    carveDoorUV(splitU, ruinGenClampInt(splitV - 2, 2, ph - 3));
    carveDoorUV(splitU, ruinGenClampInt(splitV + 2, 2, ph - 3));
    carveDoorUV(ruinGenClampInt(splitU - 2, 2, pw - 3), splitV);
    carveDoorUV(ruinGenClampInt(splitU + 2, 2, pw - 3), splitV);

    // Dense urban facade windows along exterior walls!
    ruinGenMarkExteriorWindows(rules, sg, rng, 0.62f, 2);

    // One major shell/collapse epicentre on one corner/flank so the tenement has a dramatic 3-4 storey cutaway!
    std::vector<RuinGenEpicentre> epicentres;
    int epLx = 0;
    int epLy = 0;
    ruinGenMapRotCoord(pw - 3, ph - 3, pw, ph, rot90, epLx, epLy);
    epicentres.push_back(RuinGenEpicentre{static_cast<float>(sg.originX + epLx) + 0.5f,
                                          static_cast<float>(sg.originY + epLy) + 0.5f,
                                          rng.range(3.6f, 5.2f), rng.unit() < era.fireChance_});

    MaterialProfile tenMat = mat;
    tenMat.hasRebar_ = true;  // Thalassa tenements are reinforced concrete frame + plaster infill
    ruinGenApplyStructuralDecayAndWeathering(grid, rules, tenMat, era, epicentres, false, false, storeys, site, sg);

    // Salvageable urban apartment clutter on ground floor
    Rng rngF(splitMix64(site.seed_ ^ kRuinGenStreamWreck), 1);
    int flx = 0;
    int fly = 0;
    ruinGenMapRotCoord(2, ph - 4, pw, ph, rot90, flx, fly);
    if (ruinGenCanPlaceThing(grid, rules, sg, sg.originX + flx, sg.originY + fly, 1, 2)) {
        ruinGenPlaceThing(grid, rules, site, sg, "Bed", "WoodLog", sg.originX + flx, sg.originY + fly, 0, 1, 2, 0.0f,
                          rules.bedHp_, rngF.range(0.2f, 0.6f), true, DamagedMaterialFlag::Damaged);
    }

    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, RuinKind::TenementShell);
    if (arch != nullptr && rngF.unit() < arch->lootChance_) {
        int llx = 0;
        int lly = 0;
        ruinGenMapRotCoord(ruinGenClampInt(splitU - 2, 2, pw - 3), ruinGenClampInt(splitV + 1, 2, ph - 3), pw, ph, rot90,
                           llx, lly);
        const int gx = sg.originX + llx;
        const int gy = sg.originY + lly;
        const float wx = static_cast<float>(gx) + 0.5f;
        const float wy = static_cast<float>(gy) + 0.5f;
        site.lootHooks_.push_back(LootHook{arch->lootTable_, gx, gy, wx, wy,
                                           effectiveGroundHeight(grid, site.carves_, wx, wy), 290.0f, false});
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
    const int rot90 = static_cast<int>(rng.below(4));
    site.orientationDeg_ = rot90 * 90;
    const int pw = (rot90 % 2 == 0) ? sg.width : sg.height;
    const int ph = (rot90 % 2 == 0) ? sg.height : sg.width;
    site.variantTag_ = (rng.below(2) == 0) ? "checkpoint_outpost" : "perimeter_guardhouse";

    const int gx0 = 3;
    const int gy0 = 3;
    const int gx1 = pw - 4;
    const int gy1 = ph - 4;
    for (int v = gy0; v <= gy1; ++v) {
        for (int u = gx0; u <= gx1; ++u) {
            int lx = 0;
            int ly = 0;
            ruinGenMapRotCoord(u, v, pw, ph, rot90, lx, ly);
            const size_t idx = sg.lidx(lx, ly);
            sg.hasFloor[idx] = 1;
            if (u == gx0 || u == gx1 || v == gy0 || v == gy1) {
                sg.wallPlan[idx] = 1;
            } else {
                sg.roomId[idx] = 0;
            }
        }
    }
    const int doorU = (gx0 + gx1) / 2;
    for (int dv : {gy0, gy1}) {
        int lx = 0;
        int ly = 0;
        ruinGenMapRotCoord(doorU, dv, pw, ph, rot90, lx, ly);
        sg.wallPlan[sg.lidx(lx, ly)] = 4;
        sg.keepClear[sg.lidx(lx, ly)] = 1;
    }

    ruinGenMarkExteriorWindows(rules, sg, rng, 0.40f, 2);

    std::vector<RuinGenEpicentre> epicentres;
    int epLx = 0;
    int epLy = 0;
    ruinGenMapRotCoord(gx1, gy0 + 1, pw, ph, rot90, epLx, epLy);
    epicentres.push_back(RuinGenEpicentre{static_cast<float>(sg.originX + epLx) + 0.5f,
                                          static_cast<float>(sg.originY + epLy) + 0.5f,
                                          rng.range(2.6f, 4.0f), rng.unit() < era.fireChance_});

    ruinGenApplyStructuralDecayAndWeathering(grid, rules, mat, era, epicentres, false, false, 1, site, sg);

    Rng rngO(splitMix64(site.seed_ ^ kRuinGenStreamWreck), 1);
    for (int u = 1; u < pw - 1; ++u) {
        if (std::abs(u - doorU) <= 1) {
            continue;
        }
        int lx = 0;
        int ly = 0;
        ruinGenMapRotCoord(u, 1, pw, ph, rot90, lx, ly);
        if (rngO.unit() < 0.68f && ruinGenCanPlaceThing(grid, rules, sg, sg.originX + lx, sg.originY + ly, 1, 1)) {
            const bool isBag = (rngO.below(2) == 0);
            ruinGenPlaceThing(grid, rules, site, sg, isBag ? "Sandbags" : "Barricade", isBag ? "" : "Steel",
                              sg.originX + lx, sg.originY + ly, 0, 1, 1, static_cast<float>(site.orientationDeg_),
                              isBag ? rules.sandbagsHp_ : rules.barricadeHp_, rngO.range(0.25f, 0.75f), true,
                              DamagedMaterialFlag::Damaged);
        }
    }
    int tlx = 0;
    int tly = 0;
    ruinGenMapRotCoord(1, ph - 2, pw, ph, rot90, tlx, tly);
    if (ruinGenCanPlaceThing(grid, rules, sg, sg.originX + tlx, sg.originY + tly, 1, 1)) {
        ruinGenPlaceThing(grid, rules, site, sg, "Turret_Mini", "Steel", sg.originX + tlx, sg.originY + tly, 0, 1, 1,
                          45.0f, rules.miniTurretHp_, rngO.range(0.15f, 0.45f), true, DamagedMaterialFlag::Burnt);
    }

    const int crateA = ruinGenFindPropByKind(rules, "Mil_WoodenCrate_A");
    const int crateB = ruinGenFindPropByKind(rules, "Mil_WoodenCrate_B");
    for (int c = 0; c < 3; ++c) {
        const float px = static_cast<float>(sg.originX + 3) + rngO.range(0.5f, static_cast<float>(sg.width - 6));
        const float py = static_cast<float>(sg.originY + 3) + rngO.range(0.5f, static_cast<float>(sg.height - 6));
        const float sc = rngO.range(0.85f, 1.05f);
        ruinGenPushPropSafe(grid, rules, site, sg, (c % 2 == 0) ? crateA : crateB, px, py, rngO.range(0.0f, 360.0f),
                            0.0f, 0.0f, sc, sc, sc, 0.0f, site.age01_ * 0.3f, 0.35f, 0.25f, 0.3f,
                            DamagedMaterialFlag::Damaged, "broken_plaster", false, false);
    }

    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, RuinKind::DerelictOutpost);
    if (arch != nullptr && rngO.unit() < arch->lootChance_) {
        int llx = 0;
        int lly = 0;
        ruinGenMapRotCoord(doorU, (gy0 + gy1) / 2, pw, ph, rot90, llx, lly);
        const int gx = sg.originX + llx;
        const int gy = sg.originY + lly;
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

    // Orient along whichever footprint axis is longer (+ flip 180 deg + seeded oblique jitter for true directional variety).
    const bool wideX = (sg.width >= sg.height);
    const float baseDeg = wideX ? (rng.below(2) == 0 ? 0.0f : 180.0f) : (rng.below(2) == 0 ? 90.0f : 270.0f);
    const float approachDeg = baseDeg + rng.range(-18.0f, 18.0f);
    site.approachYawDeg_ = approachDeg;
    site.orientationDeg_ = static_cast<int>(std::lround(approachDeg)) % 360;
    const float rad = approachDeg * kRuinGenDegToRad;
    const float fwdX = std::cos(rad);
    const float fwdY = std::sin(rad);
    const float rightX = -fwdY;
    const float rightY = fwdX;

    const float longAxis = static_cast<float>(std::max(sg.width, sg.height));
    const float shortAxis = static_cast<float>(std::min(sg.width, sg.height));
    const float trenchLen = std::min(longAxis * 0.76f, rng.range(rules.trenchLengthMinM_, rules.trenchLengthMaxM_));
    const float halfW = 0.5f * std::min(shortAxis * 0.44f, rng.range(rules.trenchWidthMinM_, rules.trenchWidthMaxM_));
    const float maxDepth = rng.range(rules.trenchDepthMinM_, rules.trenchDepthMaxM_);
    const float bermH = rng.range(rules.bermHeightMinM_, rules.bermHeightMaxM_);

    const float hullX = site.centerX_ + fwdX * (trenchLen * 0.30f);
    const float hullY = site.centerY_ + fwdY * (trenchLen * 0.30f);

    // Pass 1: Deep gouge trench (1.55-2.85 m) + prominent ploughed soil berms + prow dirt pile + wide scorch fan!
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
            const float s = relX * fwdX + relY * fwdY;  // <= 0 trails behind nose; > 0 ahead of nose
            const float t = relX * rightX + relY * rightY;
            if (s < -trenchLen - 1.5f || s > 5.5f) {
                continue;
            }
            const float absT = std::abs(t);
            if (s <= 1.2f) {
                const float u = ruinGenClamp((s + trenchLen) / std::max(1.0f, trenchLen), 0.0f, 1.0f);
                const float longFactor = (s <= 0.0f) ? (0.32f + 0.68f * std::pow(u, 0.65f))
                                                     : std::max(0.0f, 1.0f - (s / 1.2f));
                const float curHalfW = halfW * (0.62f + 0.38f * u);
                // Scorch fan flares wider behind & beside the hull
                const float scorchFanW = curHalfW + 1.8f + (1.0f - u) * 2.6f;
                if (absT < curHalfW) {
                    const float cross = 1.0f - (absT / curHalfW) * (absT / curHalfW);
                    const float dz = -maxDepth * longFactor * cross;
                    const float scorch = ruinGenClamp(0.95f * (0.45f + 0.55f * longFactor) * cross, 0.0f, 1.0f);
                    ruinGenAddCarve(site.carves_, gx, gy, dz, scorch);
                } else if (absT < curHalfW + 2.4f) {
                    const float bermU = 1.0f - (absT - curHalfW) / 2.4f;
                    const float dz = bermH * longFactor * std::sin(bermU * kRuinGenPi);
                    const float scorch = (absT < scorchFanW) ? (0.55f * bermU) : 0.0f;
                    ruinGenAddCarve(site.carves_, gx, gy, dz, scorch);
                } else if (absT < scorchFanW) {
                    const float su = 1.0f - (absT - curHalfW) / std::max(0.5f, scorchFanW - curHalfW);
                    ruinGenAddCarve(site.carves_, gx, gy, 0.0f, 0.45f * su);
                }
            } else {
                // Ploughed dirt prow berm pushed up directly in front of the resting nose!
                const float prowU = 1.0f - (s - 1.2f) / 4.3f;
                const float prowW = halfW * 1.15f;
                if (prowU > 0.0f && absT < prowW) {
                    const float cross = std::cos((absT / prowW) * kRuinGenPi * 0.5f);
                    const float dz = rules.prowMoundHeightM_ * std::sin(prowU * kRuinGenPi) * cross;
                    ruinGenAddCarve(site.carves_, gx, gy, dz, 0.35f * prowU * cross);
                }
            }
        }
    }

    // Pass 2: Hull broken into 2-3 distinct sections along the carved gouge track!
    const uint32_t craftChoice = rng.below(3);
    const int numSections =
        rules.hullSectionsMin_ +
        static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, rules.hullSectionsMax_ - rules.hullSectionsMin_ + 1))));
    site.variantTag_ = (craftChoice == 0 ? "shuttle_" : (craftChoice == 1 ? "gunship_" : "starship_")) +
                       std::to_string(numSections) + "sec";

    const int primaryIdx = (craftChoice == 0)
                               ? ruinGenFindPropByKind(rules, "Wreck_Shuttle_VTOL")
                               : ((craftChoice == 1) ? ruinGenFindPropByKind(rules, "Wreck_Gunship_Kestrel")
                                                     : ruinGenFindPropByKind(rules, "Wreck_ShipHull_Section"));
    const int midSecIdx = ruinGenFindPropByKind(rules, "Wreck_FuselageSection_Mid");
    const int tailSecIdx = ruinGenFindPropByKind(rules, "Wreck_ShipEngine_Section");

    const float hullPitch = rng.range(rules.hullPitchMinDeg_, rules.hullPitchMaxDeg_);
    const float hullRoll = rng.range(rules.hullRollMinDeg_, rules.hullRollMaxDeg_) * (rng.below(2) == 0 ? 1.0f : -1.0f);
    const float hullSink = rng.range(rules.hullSinkMinM_, rules.hullSinkMaxM_);

    // Section 1: Main forward hull wedged nose-down against the ploughed dirt prow
    if (primaryIdx >= 0) {
        const float gz = effectiveGroundHeight(grid, site.carves_, hullX, hullY);
        site.props_.push_back(ruinGenMakeProp(rules, primaryIdx, hullX, hullY, gz, approachDeg, hullPitch, hullRoll,
                                              0.88f, 0.88f, 0.88f, hullSink, site.age01_ * 0.4f * era.overgrowthMult_,
                                              0.35f, rules.maxSootOnBurntWreck_, 0.65f, DamagedMaterialFlag::Burnt,
                                              "scorched_paint", site.seed_, false, false, true));
        sg.registerSolidProp(hullX, hullY, 2.8f);
    }

    // Section 2: Torn mid-fuselage section sheared off 8-10 m back along the gouge
    if (numSections >= 2 && midSecIdx >= 0) {
        const float backDist = std::min(trenchLen * 0.44f, rng.range(7.8f, 10.4f));
        const float latOff = rng.range(-1.4f, 1.4f);
        const float mx = hullX - fwdX * backDist + rightX * latOff;
        const float my = hullY - fwdY * backDist + rightY * latOff;
        ruinGenPushPropSafe(grid, rules, site, sg, midSecIdx, mx, my, approachDeg + rng.range(-40.0f, 40.0f),
                            rng.range(-12.0f, 14.0f), rng.range(-32.0f, 32.0f), 0.95f, 0.95f, 0.95f, 0.24f,
                            site.age01_ * 0.45f, 0.35f, 0.9f, 0.72f, DamagedMaterialFlag::Burnt, "scorched_paint", false,
                            true);
    }

    // Section 3: Detached tail/engine section lying 14-18 m back near the entry furrow
    if (numSections >= 3 && tailSecIdx >= 0) {
        const float backDist = std::min(trenchLen * 0.76f, rng.range(14.0f, 18.2f));
        const float latOff = rng.range(-2.2f, 2.2f);
        const float tx = hullX - fwdX * backDist + rightX * latOff;
        const float ty = hullY - fwdY * backDist + rightY * latOff;
        ruinGenPushPropSafe(grid, rules, site, sg, tailSecIdx, tx, ty, approachDeg + rng.range(-55.0f, 55.0f),
                            rng.range(-18.0f, 18.0f), rng.range(-38.0f, 38.0f), 0.92f, 0.92f, 0.92f, 0.22f,
                            site.age01_ * 0.45f, 0.35f, 0.88f, 0.75f, DamagedMaterialFlag::Burnt, "scorched_paint", false,
                            true);
    }

    // Pass 3: Uprooted & snapped trees / palm trunks pushed outward at the crash entry!
    const int snappedTreeIdx = ruinGenFindPropByKind(rules, "Wreck_SnappedTree_A");
    const int snappedPalmIdx = ruinGenFindPropByKind(rules, "Wreck_SnappedPalm_A");
    const int treeDebrisIdx = ruinGenFindPropByKind(rules, "Wreck_TreeDebris_A");
    const int treeCount =
        rules.snappedTreeCountMin_ +
        static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, rules.snappedTreeCountMax_ - rules.snappedTreeCountMin_ + 1))));

    for (int t = 0; t < treeCount; ++t) {
        const float side = (t % 2 == 0) ? 1.0f : -1.0f;
        const float along = rng.range(trenchLen * 0.42f, trenchLen * 0.96f);
        const float lateral = side * (halfW + rng.range(0.6f, 3.4f));
        const float tx = hullX - fwdX * along + rightX * lateral;
        const float ty = hullY - fwdY * along + rightY * lateral;
        const bool knockedFlat = (t % 3 != 0);
        const int useIdx = (t % 3 == 2 && treeDebrisIdx >= 0)
                               ? treeDebrisIdx
                               : ((rng.below(2) == 0 && snappedPalmIdx >= 0) ? snappedPalmIdx : snappedTreeIdx);
        // Lean outward & slightly forward along the impact blast direction
        const float outYaw = std::atan2(side * rightY + 0.4f * fwdY, side * rightX + 0.4f * fwdX) * kRuinGenRadToDeg;
        const float pitch = knockedFlat ? rng.range(64.0f, 84.0f) : rng.range(10.0f, 28.0f);
        const float sc = rng.range(0.82f, 1.22f);
        ruinGenPushPropSafe(grid, rules, site, sg, useIdx, tx, ty, outYaw, pitch, rng.range(-12.0f, 12.0f), sc, sc, sc,
                            0.08f, site.age01_ * 0.4f, 0.35f, 0.72f, 0.0f, DamagedMaterialFlag::Burnt, "rubble_ground",
                            false, false);
    }

    // Pass 4: Scorched ground fan decals along & radiating outward from the track
    const int sootIdx = ruinGenFindPropByKind(rules, "Ruin_SootPatch_A");
    if (sootIdx >= 0) {
        for (int s = 0; s < 7; ++s) {
            const float u = static_cast<float>(s) / 6.0f;
            const float along = u * trenchLen * 0.92f;
            const float lat = (s == 0) ? 0.0f : rngW.range(-halfW * (0.4f + 0.6f * u), halfW * (0.4f + 0.6f * u));
            const float sx = hullX - fwdX * along + rightX * lat;
            const float sy = hullY - fwdY * along + rightY * lat;
            const float sc = rngW.range(1.25f, 2.2f);
            ruinGenPushPropSafe(grid, rules, site, sg, sootIdx, sx, sy, approachDeg + rngW.range(-15.0f, 15.0f), 0.0f,
                                0.0f, sc, sc * 0.85f, 1.0f, 0.0f, 0.0f, 0.25f, 0.95f, 0.0f, DamagedMaterialFlag::Burnt,
                                "scorched_paint", true, false);
        }
    }

    // Pass 5: Small debris thinning with distance (power-law density + size decay outward from hull sections!)
    const int debrisCount =
        rules.debrisCountMin_ +
        static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, rules.debrisCountMax_ - rules.debrisCountMin_ + 1))));
    for (int d = 0; d < debrisCount; ++d) {
        // Power-law distance bias: dense near sections, progressively sparser & smaller further out
        const float distFrac = std::pow(rng.unit(), 1.0f / std::max(0.5f, rules.debrisThinningExponent_));
        const float along = 1.8f + distFrac * trenchLen * 0.95f;
        const float fanSpan = std::tan(rules.debrisSpreadAngleDeg_ * kRuinGenDegToRad) * along;
        const float maxLat = std::min(fanSpan, shortAxis * 0.44f);
        // Lateral spread also thins with distance from centerline
        const float latNorm = std::pow(rng.unit(), 1.35f) * (rng.below(2) == 0 ? 1.0f : -1.0f);
        const float lateral = latNorm * maxLat;
        const float dx = hullX - fwdX * along + rightX * lateral;
        const float dy = hullY - fwdY * along + rightY * lateral;
        const int gx = static_cast<int>(std::floor(dx));
        const int gy = static_cast<int>(std::floor(dy));

        if (d < 3 && distFrac < 0.55f && ruinGenCanPlaceThing(grid, rules, sg, gx, gy, 2, 2)) {
            ruinGenPlaceThing(grid, rules, site, sg, "ShipChunk", "Steel", gx, gy, 0, 2, 2, rng.range(0.0f, 360.0f),
                              rules.shipChunkHp_, rng.range(0.35f, 0.8f), true, DamagedMaterialFlag::Burnt);
            continue;
        }
        const float sizeFactor = ruinGenClamp(1.08f - 0.55f * distFrac - 0.25f * std::abs(latNorm), 0.38f, 1.10f);
        const int pIdx = (distFrac > 0.65f || rng.below(3) == 0)
                             ? ruinGenPickPropFromGroup(rules, "rubble_metal", rng)
                             : ruinGenPickPropFromGroup(rules, "wreck_ship_debris", rng);
        ruinGenPushPropSafe(grid, rules, site, sg, pIdx, dx, dy, approachDeg + rng.range(-80.0f, 80.0f),
                            rng.range(-18.0f, 18.0f), rng.range(-24.0f, 24.0f), sizeFactor, sizeFactor, sizeFactor,
                            0.08f, site.age01_ * 0.45f, 0.3f, 0.85f, 0.72f, DamagedMaterialFlag::Burnt, "scorched_paint",
                            false, false);
    }

    // Age-driven tropical ferns/moss reclaiming old crash scars
    if (site.age01_ >= rules.fernMinAge_) {
        const int plantCnt = static_cast<int>(std::floor(site.age01_ * 10.0f));
        for (int p = 0; p < plantCnt; ++p) {
            const float along = rngW.range(0.0f, trenchLen);
            const float lat = rngW.range(-halfW * 1.4f, halfW * 1.4f);
            const int fIdx = ruinGenPickPropFromGroup(rules, (p % 2 == 0) ? "overgrowth_fern" : "overgrowth_moss", rngW);
            const float sc = rngW.range(0.8f, 1.3f);
            ruinGenPushPropSafe(grid, rules, site, sg, fIdx, hullX - fwdX * along + rightX * lat,
                                hullY - fwdY * along + rightY * lat, rngW.range(0.0f, 360.0f), 0.0f, 0.0f, sc, sc, sc,
                                0.0f, 0.9f, 0.5f, 0.0f, 0.0f, DamagedMaterialFlag::None, "mossy_stone", true, false);
        }
    }

    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, RuinKind::CrashSite);
    if (arch != nullptr && rng.unit() < arch->lootChance_) {
        const float lx = hullX - fwdX * 5.0f + rightX * (halfW + 1.2f);
        const float ly = hullY - fwdY * 5.0f + rightY * (halfW + 1.2f);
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
    site.orientationDeg_ = static_cast<int>(std::lround(yawDeg)) % 360;
    const int vehIdx = ruinGenPickPropFromGroup(rules, "wreck_vehicle", rng);
    site.variantTag_ = (vehIdx >= 0) ? rules.props_[static_cast<size_t>(vehIdx)].kind_ : "vehicle";
    const float pitch = rng.range(rules.vehPitchMinDeg_, rules.vehPitchMaxDeg_);
    const float roll = rng.range(rules.vehRollMinDeg_, rules.vehRollMaxDeg_) * (rng.below(2) == 0 ? 1.0f : -1.0f);
    const float sink = rng.range(rules.vehSinkMinM_, rules.vehSinkMaxM_);

    if (vehIdx >= 0) {
        const float gz = effectiveGroundHeight(grid, site.carves_, site.centerX_, site.centerY_);
        site.props_.push_back(ruinGenMakeProp(rules, vehIdx, site.centerX_, site.centerY_, gz, yawDeg, pitch, roll, 1.0f,
                                              1.0f, 1.0f, sink, site.age01_ * 0.5f * era.overgrowthMult_, 0.3f,
                                              rules.maxSootOnBurntWreck_, 0.85f, DamagedMaterialFlag::Burnt,
                                              "scorched_paint", site.seed_, false, false, true));
        sg.registerSolidProp(site.centerX_, site.centerY_, 2.2f);
    }

    const int sootIdx = ruinGenFindPropByKind(rules, "Ruin_SootPatch_A");
    if (sootIdx >= 0) {
        ruinGenPushPropSafe(grid, rules, site, sg, sootIdx, site.centerX_, site.centerY_, yawDeg, 0.0f, 0.0f, 1.6f, 1.6f,
                            1.0f, 0.0f, 0.0f, 0.2f, 0.92f, 0.0f, DamagedMaterialFlag::Burnt, "scorched_paint", true,
                            false);
    }

    const int tireIdx = ruinGenFindPropByKind(rules, "Ind_WeatheredTire_A");
    for (int t = 0; t < 2; ++t) {
        if (tireIdx >= 0 && rng.unit() < rules.vehDetachedTireChance_) {
            const float ang = rng.range(0.0f, 2.0f * kRuinGenPi);
            const float dist = rng.range(2.4f, 4.2f);
            ruinGenPushPropSafe(grid, rules, site, sg, tireIdx, site.centerX_ + std::cos(ang) * dist,
                                site.centerY_ + std::sin(ang) * dist, rng.range(0.0f, 360.0f), 0.0f, 0.0f, 1.0f, 1.0f,
                                1.0f, 0.03f, site.age01_ * 0.4f, 0.3f, 0.7f, 0.0f, DamagedMaterialFlag::Burnt,
                                "scorched_paint", false, false);
        }
    }

    const int slagCount =
        rules.vehSlagCountMin_ +
        static_cast<int>(rng.below(static_cast<uint32_t>(rules.vehSlagCountMax_ - rules.vehSlagCountMin_ + 1)));
    const int slagIdx = ruinGenFindPropByKind(rules, "Rubble_ChunkSlagSteel");
    for (int s = 0; s < slagCount; ++s) {
        const float ang = rng.range(0.0f, 2.0f * kRuinGenPi);
        const float dist = rng.range(2.2f, 4.4f);
        const float sc = rng.range(0.8f, 1.2f);
        ruinGenPushPropSafe(grid, rules, site, sg, slagIdx, site.centerX_ + std::cos(ang) * dist,
                            site.centerY_ + std::sin(ang) * dist, rng.range(0.0f, 360.0f), 0.0f, 0.0f, sc, sc, sc, 0.02f,
                            site.age01_ * 0.4f, 0.3f, 0.8f, 0.9f, DamagedMaterialFlag::Burnt, "rusted_metal", false,
                            false);
    }

    const int driftIdx = ruinGenFindPropByKind(rules, "Ruin_WindDrift_SandMud");
    if (driftIdx >= 0) {
        const float wr = site.windDirDeg_ * kRuinGenDegToRad;
        ruinGenPushPropSafe(grid, rules, site, sg, driftIdx, site.centerX_ + std::cos(wr) * 1.9f,
                            site.centerY_ + std::sin(wr) * 1.9f, site.windDirDeg_, 0.0f, 0.0f, 1.25f, 1.25f, 1.0f, 0.02f,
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
                ruinGenAddCarve(site.carves_, gx, gy, -hDepth * u, 0.85f * u);
            } else if (d < hRad + 1.3f) {
                const float u = 1.0f - (d - hRad) / 1.3f;
                ruinGenAddCarve(site.carves_, gx, gy, 0.22f * std::sin(u * kRuinGenPi), 0.2f * u);
            }
        }
    }

    const bool heavy = (rng.below(2) == 0);
    const int mechIdx = ruinGenPickPropFromGroup(rules, heavy ? "wreck_mech_heavy" : "wreck_mech_light", rng);
    site.variantTag_ = (mechIdx >= 0) ? rules.props_[static_cast<size_t>(mechIdx)].kind_ : "mech";
    const float yawDeg = rng.range(0.0f, 360.0f);
    site.approachYawDeg_ = yawDeg;
    site.orientationDeg_ = static_cast<int>(std::lround(yawDeg)) % 360;
    if (mechIdx >= 0) {
        const PropDef& def = rules.props_[static_cast<size_t>(mechIdx)];
        const float sinkFrac = rng.range(rules.mechSinkFracMin_, rules.mechSinkFracMax_);
        const float sinkM = def.sizeZ_ * sinkFrac;
        const float pitch = rng.range(rules.mechPitchMinDeg_, rules.mechPitchMaxDeg_);
        const float roll = rng.range(rules.mechRollMinDeg_, rules.mechRollMaxDeg_) * (rng.below(2) == 0 ? 1.0f : -1.0f);
        const float gz = effectiveGroundHeight(grid, site.carves_, site.centerX_, site.centerY_);
        site.props_.push_back(ruinGenMakeProp(rules, mechIdx, site.centerX_, site.centerY_, gz, yawDeg, pitch, roll, 1.0f,
                                              1.0f, 1.0f, sinkM, site.age01_ * 0.65f * era.overgrowthMult_, 0.45f, 0.85f,
                                              0.75f, DamagedMaterialFlag::Burnt, "rusted_metal", site.seed_, false, false,
                                              true));
        sg.registerSolidProp(site.centerX_, site.centerY_, 2.0f);
    }

    if (heavy && rng.unit() < 0.45f) {
        const int escortIdx = ruinGenPickPropFromGroup(rules, "wreck_mech_light", rng);
        const float ang = rng.range(0.0f, 2.0f * kRuinGenPi);
        const float ex = site.centerX_ + std::cos(ang) * 3.8f;
        const float ey = site.centerY_ + std::sin(ang) * 3.8f;
        ruinGenPushPropSafe(grid, rules, site, sg, escortIdx, ex, ey, rng.range(0.0f, 360.0f), rng.range(18.0f, 40.0f),
                            rng.range(-45.0f, 45.0f), 1.0f, 1.0f, 1.0f, 0.35f, site.age01_ * 0.6f, 0.4f, 0.8f, 0.7f,
                            DamagedMaterialFlag::Burnt, "rusted_metal", false, true);
    }

    const int sootIdx = ruinGenFindPropByKind(rules, "Ruin_SootPatch_A");
    if (sootIdx >= 0) {
        ruinGenPushPropSafe(grid, rules, site, sg, sootIdx, site.centerX_, site.centerY_, yawDeg, 0.0f, 0.0f, 1.7f, 1.7f,
                            1.0f, 0.0f, 0.0f, 0.3f, 0.9f, 0.0f, DamagedMaterialFlag::Burnt, "scorched_paint", true,
                            false);
    }
    const int slagCount =
        rules.mechSlagCountMin_ +
        static_cast<int>(rng.below(static_cast<uint32_t>(rules.mechSlagCountMax_ - rules.mechSlagCountMin_ + 1)));
    const int slagIdx = ruinGenFindPropByKind(rules, "Rubble_ChunkSlagSteel");
    for (int s = 0; s < slagCount; ++s) {
        const float ang = rng.range(0.0f, 2.0f * kRuinGenPi);
        const float dist = rng.range(2.3f, 4.8f);
        const float sc = rng.range(0.75f, 1.15f);
        ruinGenPushPropSafe(grid, rules, site, sg, slagIdx, site.centerX_ + std::cos(ang) * dist,
                            site.centerY_ + std::sin(ang) * dist, rng.range(0.0f, 360.0f), 0.0f, 0.0f, sc, sc, sc, 0.04f,
                            site.age01_ * 0.6f, 0.4f, 0.75f, 0.85f, DamagedMaterialFlag::Burnt, "rusted_metal", false,
                            false);
    }
    for (int f = 0; f < 5; ++f) {
        const float ang = rng.range(0.0f, 2.0f * kRuinGenPi);
        const float dist = rng.range(1.8f, 3.8f);
        const int fIdx = ruinGenPickPropFromGroup(rules, (f % 2 == 0) ? "overgrowth_moss" : "overgrowth_fern", rng);
        const float sc = rng.range(0.8f, 1.25f);
        ruinGenPushPropSafe(grid, rules, site, sg, fIdx, site.centerX_ + std::cos(ang) * dist,
                            site.centerY_ + std::sin(ang) * dist, rng.range(0.0f, 360.0f), 0.0f, 0.0f, sc, sc, sc, 0.0f,
                            0.9f, 0.5f, 0.0f, 0.0f, DamagedMaterialFlag::None, "mossy_stone", true, false);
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
                                    const MaterialProfile& mat,
                                    const EraProfile& era,
                                    RuinSite& site,
                                    RuinGenSiteGrid& sg) {
    // Rich military battlefield remnant:
    // 1. Carved zigzag infantry trench line + parapet berms + trench revetments
    // 2. Flanking circular foxholes with sandbag lips
    // 3. Continuous sandbag walls & firing bays
    // 4. Concertina barbed wire coils forward of trench
    // 5. Overlapping shell crater clusters (2-3 clusters, 7-12 craters!) with muddy puddles
    // 6. Destroyed concrete pillbox/bunker integrated into trench anchor + exposed rebar + turret
    // 7. Burnt-out vehicle wreck in no-man's-land
    // 8. Spent shell casings decals in firing bays, foxholes & bunker
    // 9. Age-driven tropical overgrowth (raw mud when young -> jungle-choked palms/ferns/vines when old!)
    Rng rng(splitMix64(site.seed_ ^ kRuinGenStreamWreck), 1);
    Rng rngW(splitMix64(site.seed_ ^ kRuinGenStreamWeather), 2);

    const int rot90 = static_cast<int>(rng.below(4));
    site.orientationDeg_ = rot90 * 90;
    site.approachYawDeg_ = static_cast<float>(site.orientationDeg_);
    const int pw = (rot90 % 2 == 0) ? sg.width : sg.height;
    const int ph = (rot90 % 2 == 0) ? sg.height : sg.width;
    site.variantTag_ = (site.age01_ > 0.55f) ? "overgrown_trench_line" : "scarred_trench_line";

    auto uvToWorld = [&](float u, float v, float& wx, float& wy) {
        const float fu = ruinGenClamp(u, 0.5f, static_cast<float>(pw) - 0.5f);
        const float fv = ruinGenClamp(v, 0.5f, static_cast<float>(ph) - 0.5f);
        float lx = fu;
        float ly = fv;
        switch (rot90 & 3) {
            case 1:
                lx = static_cast<float>(ph) - fv;
                ly = fu;
                break;
            case 2:
                lx = static_cast<float>(pw) - fu;
                ly = static_cast<float>(ph) - fv;
                break;
            case 3:
                lx = fv;
                ly = static_cast<float>(pw) - fu;
                break;
            default:
                break;
        }
        wx = static_cast<float>(sg.originX) + lx;
        wy = static_cast<float>(sg.originY) + ly;
    };

    // Pass 1: Carve zigzag infantry trench across the south-middle band (v around 0.36 * ph).
    // Zigzag alternates between fire bays (v = baseV) and traverse offsets (v = baseV - 2.4).
    const float trenchBaseV = static_cast<float>(ph) * 0.38f;
    const int segs = std::max(3, rules.bfTrenchZigzagSegments_);
    const float uStart = 2.0f;
    const float uEnd = static_cast<float>(pw) - 2.0f;
    const float segLen = (uEnd - uStart) / static_cast<float>(segs);

    std::vector<std::pair<float, float>> trenchPts;
    for (int s = 0; s <= segs; ++s) {
        const float u = uStart + static_cast<float>(s) * segLen;
        const float v = trenchBaseV + ((s % 2 == 0) ? 0.0f : -2.4f);
        trenchPts.push_back({u, v});
    }

    auto distToPolyline = [&](float u, float v, float& closestV) {
        float bestD = 1.0e9f;
        closestV = trenchBaseV;
        for (size_t i = 0; i + 1 < trenchPts.size(); ++i) {
            const float x1 = trenchPts[i].first;
            const float y1 = trenchPts[i].second;
            const float x2 = trenchPts[i + 1].first;
            const float y2 = trenchPts[i + 1].second;
            const float dx = x2 - x1;
            const float dy = y2 - y1;
            const float l2 = dx * dx + dy * dy;
            const float t = (l2 > 1e-4f) ? ruinGenClamp(((u - x1) * dx + (v - y1) * dy) / l2, 0.0f, 1.0f) : 0.0f;
            const float px = x1 + t * dx;
            const float py = y1 + t * dy;
            const float d = std::hypot(u - px, v - py);
            if (d < bestD) {
                bestD = d;
                closestV = py;
            }
        }
        return bestD;
    };

    for (int v = 0; v < ph; ++v) {
        for (int u = 0; u < pw; ++u) {
            int lx = 0;
            int ly = 0;
            ruinGenMapRotCoord(u, v, pw, ph, rot90, lx, ly);
            const int gx = sg.originX + lx;
            const int gy = sg.originY + ly;
            if (!ruinGenCellValidForPlacement(grid, rules, gx, gy)) {
                continue;
            }
            float cv = trenchBaseV;
            const float d = distToPolyline(static_cast<float>(u) + 0.5f, static_cast<float>(v) + 0.5f, cv);
            if (d < 1.05f) {
                const float norm = 1.0f - (d / 1.05f) * (d / 1.05f);
                ruinGenAddCarve(site.carves_, gx, gy, -rules.bfTrenchDepthM_ * (0.65f + 0.35f * norm), 0.25f);
            } else if (d < 2.25f) {
                const float bu = 1.0f - (d - 1.05f) / 1.20f;
                ruinGenAddCarve(site.carves_, gx, gy, rules.bfTrenchBermHeightM_ * std::sin(bu * kRuinGenPi), 0.15f * bu);
            }
        }
    }

    // Pass 2: Carve foxholes FIRST (all terrain carving completes before any props are grounded!)
    const int foxholeCount =
        rules.bfFoxholeCountMin_ +
        static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, rules.bfFoxholeCountMax_ - rules.bfFoxholeCountMin_ + 1))));
    const int sandbagPile = ruinGenFindPropByKind(rules, "Mil_SandbagPile_A");
    const int sandbagTorn = ruinGenFindPropByKind(rules, "Mil_SandbagTorn_A");
    const int casingIdx = ruinGenFindPropByKind(rules, "Mil_SpentCasings_Decal");
    std::vector<std::pair<float, float>> foxholesUV;

    for (int f = 0; f < foxholeCount; ++f) {
        const float fu = 2.5f + static_cast<float>(f) * ((static_cast<float>(pw) - 5.0f) / static_cast<float>(std::max(1, foxholeCount))) +
                         rng.range(0.4f, 1.8f);
        const float fv = trenchBaseV + rng.range(2.2f, 3.8f);
        foxholesUV.push_back({fu, fv});
        float fwx = 0.0f;
        float fwy = 0.0f;
        uvToWorld(fu, fv, fwx, fwy);
        const float frad = rules.bfFoxholeRadiusM_;
        const int rInt = static_cast<int>(std::ceil(frad + 1.2f));
        const int cxI = static_cast<int>(std::floor(fwx));
        const int cyI = static_cast<int>(std::floor(fwy));
        for (int dy = -rInt; dy <= rInt; ++dy) {
            for (int dx = -rInt; dx <= rInt; ++dx) {
                const int gx = cxI + dx;
                const int gy = cyI + dy;
                if (!ruinGenCellValidForPlacement(grid, rules, gx, gy)) {
                    continue;
                }
                const float d = std::hypot(static_cast<float>(gx) + 0.5f - fwx, static_cast<float>(gy) + 0.5f - fwy);
                if (d < frad) {
                    const float u = 1.0f - (d / frad) * (d / frad);
                    ruinGenAddCarve(site.carves_, gx, gy, -rules.bfFoxholeDepthM_ * u, 0.35f * u);
                } else if (d < frad + 1.0f) {
                    const float u = 1.0f - (d - frad) / 1.0f;
                    ruinGenAddCarve(site.carves_, gx, gy, 0.30f * std::sin(u * kRuinGenPi), 0.15f * u);
                }
            }
        }
    }

    // Pass 3: Carve overlapping shell craters in 2-3 bombardment clusters (7-12 craters total) BEFORE placing props!
    const int clusterCount =
        rules.bfCraterClusterCountMin_ +
        static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, rules.bfCraterClusterCountMax_ - rules.bfCraterClusterCountMin_ + 1))));
    const int totalCraters =
        rules.bfCraterCountMin_ +
        static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, rules.bfCraterCountMax_ - rules.bfCraterCountMin_ + 1))));
    const int craterRimIdx = ruinGenFindPropByKind(rules, "Ruin_CraterRim_A");
    const int puddleIdx = ruinGenFindPropByKind(rules, "Ruin_Puddle_A");
    const int sootIdx = ruinGenFindPropByKind(rules, "Ruin_SootPatch_A");

    std::vector<std::pair<float, float>> clusterCentersUV;
    for (int cl = 0; cl < clusterCount; ++cl) {
        const float cu = 3.5f + static_cast<float>(cl) * ((static_cast<float>(pw) - 7.0f) / static_cast<float>(std::max(1, clusterCount))) +
                         rng.range(0.0f, 2.5f);
        const float cv = rng.range(static_cast<float>(ph) * 0.56f, static_cast<float>(ph) - 3.5f);
        clusterCentersUV.push_back({cu, cv});
    }

    std::vector<std::pair<std::pair<float, float>, float>> craterCircles;
    for (int c = 0; c < totalCraters; ++c) {
        const auto& clCenter = clusterCentersUV[static_cast<size_t>(c % clusterCount)];
        const float ang = rng.range(0.0f, 2.0f * kRuinGenPi);
        const float dist = (c < clusterCount) ? 0.0f : rng.range(1.4f, 3.6f);
        const float cu = ruinGenClamp(clCenter.first + std::cos(ang) * dist, 2.5f, static_cast<float>(pw) - 2.5f);
        const float cv = ruinGenClamp(clCenter.second + std::sin(ang) * dist, 2.5f, static_cast<float>(ph) - 2.5f);
        float cx = 0.0f;
        float cy = 0.0f;
        uvToWorld(cu, cv, cx, cy);

        const float rad = (c < clusterCount) ? rng.range(2.2f, rules.bfCraterRadiusMaxM_)
                                             : rng.range(rules.bfCraterRadiusMinM_, 2.4f);
        craterCircles.push_back({{cx, cy}, rad});
        const float depth = rng.range(rules.bfCraterDepthMinM_, rules.bfCraterDepthMaxM_) * (rad / 2.6f);
        const int rInt = static_cast<int>(std::ceil(rad + 1.4f));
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
                    ruinGenAddCarve(site.carves_, gx, gy, -depth * u, 0.92f * u);
                } else if (d < rad + 1.15f) {
                    const float u = 1.0f - (d - rad) / 1.15f;
                    ruinGenAddCarve(site.carves_, gx, gy, 0.28f * std::sin(u * kRuinGenPi), 0.35f * u);
                }
            }
        }
    }

    // All terrain carves are now finalized — place trench corners, foxhole lips/casings, and crater rims/puddles!
    const int trenchCornerIdx = ruinGenFindPropByKind(rules, "Mil_TrenchDirtCorner_A");
    for (size_t i = 1; i + 1 < trenchPts.size(); ++i) {
        float wx = 0.0f;
        float wy = 0.0f;
        uvToWorld(trenchPts[i].first, trenchPts[i].second, wx, wy);
        if (trenchCornerIdx >= 0) {
            ruinGenPushPropSafe(grid, rules, site, sg, trenchCornerIdx, wx, wy,
                                static_cast<float>(site.orientationDeg_) + (i % 2 == 0 ? 0.0f : 180.0f), 0.0f, 0.0f,
                                0.85f, 0.85f, 0.85f, 0.15f, site.age01_ * 0.65f, 0.5f, 0.2f, 0.0f,
                                DamagedMaterialFlag::None, "rubble_ground", true, false);
        }
    }
    for (size_t f = 0; f < foxholesUV.size(); ++f) {
        const float fu = foxholesUV[f].first;
        const float fv = foxholesUV[f].second;
        float fwx = 0.0f;
        float fwy = 0.0f;
        uvToWorld(fu, fv, fwx, fwy);
        float lipX = 0.0f;
        float lipY = 0.0f;
        uvToWorld(fu, fv + rules.bfFoxholeRadiusM_ * 0.95f, lipX, lipY);
        ruinGenPushPropSafe(grid, rules, site, sg, (f % 2 == 0) ? sandbagPile : sandbagTorn, lipX, lipY,
                            static_cast<float>(site.orientationDeg_) + rng.range(-15.0f, 15.0f), 0.0f, 0.0f, 0.95f,
                            0.95f, 0.95f, 0.02f, site.age01_ * 0.5f, 0.45f, 0.35f, 0.0f, DamagedMaterialFlag::Damaged,
                            "rubble_ground", false, false);
        if (casingIdx >= 0) {
            ruinGenPushPropSafe(grid, rules, site, sg, casingIdx, fwx, fwy, rng.range(0.0f, 360.0f), 0.0f, 0.0f, 0.85f,
                                0.85f, 1.0f, 0.0f, 0.0f, 0.3f, 0.15f, 0.4f, DamagedMaterialFlag::None, "rusted_metal",
                                true, false);
        }
    }
    for (size_t c = 0; c < craterCircles.size(); ++c) {
        const float cx = craterCircles[c].first.first;
        const float cy = craterCircles[c].first.second;
        const float rad = craterCircles[c].second;
        const int cxI = static_cast<int>(std::floor(cx));
        const int cyI = static_cast<int>(std::floor(cy));
        if (craterRimIdx >= 0) {
            const float gz = effectiveGroundHeight(grid, site.carves_, cx, cy);
            const float sc = rad / 2.1f;
            site.props_.push_back(ruinGenMakeProp(rules, craterRimIdx, cx, cy, gz, rng.range(0.0f, 360.0f), 0.0f, 0.0f,
                                                  sc, sc, 1.0f, 0.0f, site.age01_ * 0.4f, 0.5f, 0.85f, 0.0f,
                                                  DamagedMaterialFlag::Burnt, "rubble_ground", site.seed_, true, false,
                                                  false));
        }
        if (sootIdx >= 0 && c % 2 == 0) {
            const float sc = rad * 0.72f;
            ruinGenPushPropSafe(grid, rules, site, sg, sootIdx, cx, cy, rng.range(0.0f, 360.0f), 0.0f, 0.0f, sc, sc, 1.0f,
                                0.0f, 0.0f, 0.45f, 0.9f, 0.0f, DamagedMaterialFlag::Burnt, "scorched_paint", true, false);
        }
        if (puddleIdx >= 0 && grid.moistureAtCell(cxI, cyI) >= rules.puddleMinMoisture_ && rng.unit() < 0.65f) {
            const float gz = effectiveGroundHeight(grid, site.carves_, cx, cy);
            const float sc = rad * 0.44f;
            site.props_.push_back(ruinGenMakeProp(rules, puddleIdx, cx, cy, gz + rules.puddleLiftM_,
                                                  rng.range(0.0f, 360.0f), 0.0f, 0.0f, sc, sc, 1.0f, 0.0f, 0.0f, 1.0f,
                                                  0.0f, 0.0f, DamagedMaterialFlag::None, "cracked_tiles", site.seed_, true,
                                                  false, false));
        }
    }

    // Pass 4: Destroyed concrete bunker / pillbox integrated into one end of the trench line!
    if (rng.unit() < rules.bfDestroyedBunkerChance_) {
        const int bkU0 = 2;
        const int bkV0 = std::max(1, static_cast<int>(trenchBaseV) - 5);
        const int bkW = 5;
        const int bkH = 4;
        const int wallMaxHp = rules.wallBaseHp_;
        const int rebarIdx = ruinGenFindPropByKind(rules, "Ruin_RebarStub_A");
        const int slabIdx = ruinGenFindPropByKind(rules, "Ruin_CollapsedRoofSlab_A");
        for (int dv = 0; dv < bkH; ++dv) {
            for (int du = 0; du < bkW; ++du) {
                const int u = bkU0 + du;
                const int v = bkV0 + dv;
                int lx = 0;
                int ly = 0;
                ruinGenMapRotCoord(u, v, pw, ph, rot90, lx, ly);
                const int gx = sg.originX + lx;
                const int gy = sg.originY + ly;
                if (!ruinGenCellValidForPlacement(grid, rules, gx, gy)) {
                    continue;
                }
                const float wx = static_cast<float>(gx) + 0.5f;
                const float wy = static_cast<float>(gy) + 0.5f;
                const float wz = effectiveGroundHeight(grid, site.carves_, wx, wy);
                const bool edge = (du == 0 || du == bkW - 1 || dv == 0 || dv == bkH - 1);
                // Concrete floor inside destroyed bunker
                PlacedFloor pf{};
                pf.floorDef_ = "StoneTile";
                pf.cellX_ = gx;
                pf.cellY_ = gy;
                pf.storey_ = 0;
                pf.x_ = wx;
                pf.y_ = wy;
                pf.z_ = wz;
                pf.intact_ = (du + dv) % 3 != 0;
                pf.cracked_ = true;
                pf.surfaceGroup_ = "weathered_concrete";
                pf.surfaceVariant_ = pickSurfaceVariant(rules, "weathered_concrete", wx, wy, site.seed_);
                pf.moss_ = site.age01_ * 0.7f;
                pf.soot_ = 0.55f;
                site.floors_.push_back(pf);

                // Leave rear entrance open (dv == 0, du == 2) & breach one front corner
                const bool isRearDoor = (dv == 0 && du == 2);
                const bool isBlastedCorner = (du == bkW - 1 && dv == bkH - 1);
                if (edge && !isRearDoor && !isBlastedCorner) {
                    PlacedWall pwWall{};
                    pwWall.defName_ = "Wall";
                    pwWall.stuffDef_ = "BlocksGranite";
                    pwWall.cellX_ = gx;
                    pwWall.cellY_ = gy;
                    pwWall.storey_ = 0;
                    pwWall.x_ = wx;
                    pwWall.y_ = wy;
                    pwWall.z_ = wz;
                    // Front embrasure wall stepped down to 1.75 m, rear walls 2.25-2.75 m
                    pwWall.heightM_ = (dv == bkH - 1) ? 1.75f : ((du == bkW - 1) ? 1.50f : 2.50f);
                    pwWall.thicknessM_ = 0.32f;
                    pwWall.maxHp_ = wallMaxHp;
                    pwWall.hp_ = static_cast<int>(std::lround(static_cast<float>(wallMaxHp) * 0.45f));
                    pwWall.surfaceGroup_ = "weathered_concrete";
                    pwWall.surfaceVariant_ = pickSurfaceVariant(rules, "weathered_concrete", wx, wy, site.seed_);
                    pwWall.moss_ = site.age01_ * 0.65f;
                    pwWall.northMoss_ = ruinGenClamp(pwWall.moss_ + rules.northMossBonus_, 0.0f, 1.0f);
                    pwWall.soot_ = 0.62f;
                    pwWall.hasRebar_ = true;
                    pwWall.isCorner_ = ((du == 0 || du == bkW - 1) && (dv == 0 || dv == bkH - 1));
                    if (dv == bkH - 1 && du == 2) {
                        pwWall.opening_ = WallOpeningKind::Window;
                        pwWall.openingSillM_ = 1.0f;
                        pwWall.openingLintelM_ = 1.65f;
                    }
                    ruinGenSeedWallHoles(rules, {}, pwWall, rng);
                    site.walls_.push_back(pwWall);
                    sg.blocked[sg.lidx(lx, ly)] = 1;
                    sg.wallHeight[sg.lidx(lx, ly)] = pwWall.heightM_;

                    if (rebarIdx >= 0 && rng.unit() < 0.72f) {
                        site.props_.push_back(ruinGenMakeProp(
                            rules, rebarIdx, wx, wy, wz + pwWall.heightM_ - 0.05f, rng.range(0.0f, 180.0f),
                            rng.range(-15.0f, 15.0f), rng.range(-12.0f, 12.0f), 1.0f, 1.0f, 1.0f, 0.0f,
                            site.age01_ * 0.4f, 0.4f, 0.6f, 0.9f, DamagedMaterialFlag::Burnt, "rusted_metal", site.seed_,
                            true, true, false));
                    }
                }
            }
        }
        // Fallen cracked bunker roof slab resting inside
        if (slabIdx >= 0) {
            float bkx = 0.0f;
            float bky = 0.0f;
            uvToWorld(static_cast<float>(bkU0) + 2.5f, static_cast<float>(bkV0) + 2.0f, bkx, bky);
            ruinGenPushPropSafe(grid, rules, site, sg, slabIdx, bkx, bky, static_cast<float>(site.orientationDeg_) + 15.0f,
                                18.0f, -12.0f, 1.15f, 1.1f, 1.0f, 0.02f, site.age01_ * 0.6f, 0.4f, 0.55f, 0.4f,
                                DamagedMaterialFlag::Damaged, "weathered_concrete", false, false, true);
        }
    }

    // Pass 5: Continuous sandbag walls along the forward parapet of the zigzag trench + broken turret
    const int sbWallTorn = ruinGenFindPropByKind(rules, "Mil_SandbagWallTorn_A");
    const int sbBarrier = ruinGenFindPropByKind(rules, "Mil_SandbagBarrier_A");
    const int sbCorner = ruinGenFindPropByKind(rules, "Mil_SandbagCorner_A");

    for (size_t i = 0; i + 1 < trenchPts.size(); ++i) {
        const float x1 = trenchPts[i].first;
        const float y1 = trenchPts[i].second;
        const float x2 = trenchPts[i + 1].first;
        const float y2 = trenchPts[i + 1].second;
        const int steps = std::max(2, static_cast<int>(std::round(std::hypot(x2 - x1, y2 - y1))));
        const float segYaw = std::atan2(y2 - y1, x2 - x1) * kRuinGenRadToDeg + static_cast<float>(site.orientationDeg_);
        for (int st = 0; st < steps; ++st) {
            const float frac = (static_cast<float>(st) + 0.5f) / static_cast<float>(steps);
            const float su = x1 + frac * (x2 - x1);
            const float sv = y1 + frac * (y2 - y1) + 1.35f;  // forward lip of trench
            float wx = 0.0f;
            float wy = 0.0f;
            uvToWorld(su, sv, wx, wy);
            bool inCrater = false;
            for (const auto& c : craterCircles) {
                if (std::hypot(wx - c.first.first, wy - c.first.second) < c.second + 0.5f) {
                    inCrater = true;
                    break;
                }
            }
            if (inCrater || rng.unit() < 0.14f) {
                continue;
            }
            const int gx = static_cast<int>(std::floor(wx));
            const int gy = static_cast<int>(std::floor(wy));
            if (st % 2 == 0 && ruinGenCanPlaceThing(grid, rules, sg, gx, gy, 1, 1)) {
                const bool isBag = (rng.unit() < 0.72f);
                ruinGenPlaceThing(grid, rules, site, sg, isBag ? "Sandbags" : "Barricade", isBag ? "" : "Steel", gx, gy,
                                  0, 1, 1, segYaw, isBag ? rules.sandbagsHp_ : rules.barricadeHp_,
                                  rng.range(0.25f, 0.75f), true, DamagedMaterialFlag::Damaged);
            } else {
                const int sbIdx = (st == 0 && sbCorner >= 0) ? sbCorner : ((rng.below(2) == 0 && sbWallTorn >= 0) ? sbWallTorn : sbBarrier);
                ruinGenPushPropSafe(grid, rules, site, sg, sbIdx, wx, wy, segYaw, 0.0f, 0.0f, 0.95f, 0.95f, 0.95f, 0.03f,
                                    site.age01_ * 0.55f, 0.45f, 0.35f, 0.0f, DamagedMaterialFlag::Damaged, "rubble_ground",
                                    false, false, true);
            }
        }
    }

    // Ruined heavy autocannon / mini turret emplacement behind trench center
    if (rng.unit() < rules.bfTurretChance_) {
        float tx = 0.0f;
        float ty = 0.0f;
        uvToWorld(static_cast<float>(pw) * 0.58f, trenchBaseV - 3.2f, tx, ty);
        const int gx = static_cast<int>(std::floor(tx));
        const int gy = static_cast<int>(std::floor(ty));
        const bool bigTurret = (rng.below(2) == 0);
        if (ruinGenCanPlaceThing(grid, rules, sg, gx, gy, bigTurret ? 2 : 1, bigTurret ? 2 : 1)) {
            ruinGenPlaceThing(grid, rules, site, sg, bigTurret ? "Turret_Autocannon" : "Turret_Mini", "Steel", gx, gy, 0,
                              bigTurret ? 2 : 1, bigTurret ? 2 : 1, static_cast<float>(site.orientationDeg_),
                              bigTurret ? rules.autocannonTurretHp_ : rules.miniTurretHp_, rng.range(0.15f, 0.4f), true,
                              DamagedMaterialFlag::Burnt);
        }
    }

    // Pass 6: Burnt-out vehicle wreck in no-man's-land (placed before wire so focal wreck always claims clear ground!)
    if (rng.unit() < rules.bfDownedUnitChance_) {
        const int vehIdx = ruinGenPickPropFromGroup(rules, "wreck_vehicle", rng);
        for (int attempt = 0; attempt < 8; ++attempt) {
            float vx = 0.0f;
            float vy = 0.0f;
            uvToWorld(static_cast<float>(pw) * rng.range(0.28f, 0.80f),
                      static_cast<float>(ph) * rng.range(0.62f, 0.84f), vx, vy);
            if (ruinGenPushPropSafe(grid, rules, site, sg, vehIdx, vx, vy, rng.range(0.0f, 360.0f),
                                    rng.range(6.0f, 18.0f), rng.range(-38.0f, 38.0f), 1.0f, 1.0f, 1.0f, 0.14f,
                                    site.age01_ * 0.45f, 0.35f, 0.92f, 0.85f, DamagedMaterialFlag::Burnt,
                                    "scorched_paint", false, true)) {
                if (sootIdx >= 0) {
                    ruinGenPushPropSafe(grid, rules, site, sg, sootIdx, vx, vy, rng.range(0.0f, 360.0f), 0.0f, 0.0f,
                                        1.65f, 1.65f, 1.0f, 0.0f, 0.0f, 0.25f, 0.95f, 0.0f, DamagedMaterialFlag::Burnt,
                                        "scorched_paint", true, false);
                }
                break;
            }
        }
    }

    // Pass 7: Barbed wire concertina coils stretched in staggered broken rows forward of the trench!
    const int wireIdx = ruinGenFindPropByKind(rules, "Mil_BarbedWire_Coil");
    const int wireCount =
        rules.bfWireCountMin_ +
        static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, rules.bfWireCountMax_ - rules.bfWireCountMin_ + 1))));
    if (wireIdx >= 0) {
        for (int w = 0; w < wireCount; ++w) {
            const float baseWu = 2.0f + (static_cast<float>(w) + 0.5f) * ((static_cast<float>(pw) - 4.0f) / static_cast<float>(wireCount));
            const float baseWv = trenchBaseV + 3.4f + ((w % 2 == 0) ? 0.0f : 1.8f);
            for (int att = 0; att < 3; ++att) {
                float wx = 0.0f;
                float wy = 0.0f;
                uvToWorld(baseWu + rng.range(-0.8f, 0.8f), baseWv + static_cast<float>(att) * 0.9f, wx, wy);
                if (ruinGenPushPropSafe(grid, rules, site, sg, wireIdx, wx, wy,
                                        static_cast<float>(site.orientationDeg_) + rng.range(-18.0f, 18.0f),
                                        rng.range(-6.0f, 6.0f), rng.range(-6.0f, 6.0f), rng.range(0.88f, 1.15f), 1.0f,
                                        1.0f, 0.04f, site.age01_ * 0.35f, 0.4f, 0.25f, 0.9f,
                                        DamagedMaterialFlag::Damaged, "rusted_metal", false, false, true)) {
                    break;
                }
            }
        }
    }

    // Pass 8: Military crates, broken barriers, and spent shell casings decals in firing bays!
    const int crateA = ruinGenFindPropByKind(rules, "Mil_WoodenCrate_A");
    const int crateB = ruinGenFindPropByKind(rules, "Mil_WoodenCrate_B");
    const int barrierIdx = ruinGenFindPropByKind(rules, "Ruin_BrokenBarrier_A");
    for (int p = 0; p < 6; ++p) {
        float px = 0.0f;
        float py = 0.0f;
        uvToWorld(rng.range(2.5f, static_cast<float>(pw) - 2.5f), trenchBaseV + rng.range(-3.2f, 2.0f), px, py);
        bool onCrater = false;
        for (const auto& c : craterCircles) {
            if (std::hypot(px - c.first.first, py - c.first.second) < c.second + 0.8f) {
                onCrater = true;
                break;
            }
        }
        if (onCrater) {
            continue;
        }
        const int idx = (p == 0 && barrierIdx >= 0) ? barrierIdx : ((p % 2 == 0) ? crateA : crateB);
        const float sc = rng.range(0.85f, 1.1f);
        ruinGenPushPropSafe(grid, rules, site, sg, idx, px, py, rng.range(0.0f, 360.0f), 0.0f, 0.0f, sc, sc, sc, 0.02f,
                            site.age01_ * 0.4f, 0.4f, 0.35f, 0.3f, DamagedMaterialFlag::Damaged, "rubble_ground", false,
                            false);
    }

    if (casingIdx >= 0) {
        const int casingCount =
            rules.bfCasingDecalCountMin_ +
            static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, rules.bfCasingDecalCountMax_ - rules.bfCasingDecalCountMin_ + 1))));
        for (int c = 0; c < casingCount; ++c) {
            const float u = rng.range(2.5f, static_cast<float>(pw) - 2.5f);
            const float v = trenchBaseV + rng.range(-2.2f, 1.0f);
            float cx = 0.0f;
            float cy = 0.0f;
            uvToWorld(u, v, cx, cy);
            const float sc = rng.range(0.75f, 1.2f);
            ruinGenPushPropSafe(grid, rules, site, sg, casingIdx, cx, cy, rng.range(0.0f, 360.0f), 0.0f, 0.0f, sc, sc,
                                1.0f, 0.0f, 0.0f, 0.25f, 0.1f, 0.45f, DamagedMaterialFlag::None, "rusted_metal", true,
                                false);
        }
    }

    // Pass 9: Age decides tropical overgrowth on the battlefield!
    const float bfVegAge = ruinGenClamp(site.age01_ * era.overgrowthMult_ * 1.45f, 0.0f, 1.4f);
    if (bfVegAge >= rules.mossMinAge_) {
        const int vegCount = static_cast<int>(std::floor((bfVegAge - rules.mossMinAge_) * 26.0f));
        for (int v = 0; v < vegCount; ++v) {
            float vx = 0.0f;
            float vy = 0.0f;
            uvToWorld(rngW.range(1.5f, static_cast<float>(pw) - 1.5f), rngW.range(1.5f, static_cast<float>(ph) - 1.5f), vx,
                      vy);
            const char* grp = (bfVegAge >= rules.fernMinAge_ && v % 2 == 0) ? "overgrowth_fern" : "overgrowth_moss";
            const int pIdx = ruinGenPickPropFromGroup(rules, grp, rngW);
            const float sc = rngW.range(0.8f, 1.35f);
            ruinGenPushPropSafe(grid, rules, site, sg, pIdx, vx, vy, rngW.range(0.0f, 360.0f), 0.0f, 0.0f, sc, sc, sc,
                                0.0f, 0.95f, 0.5f, 0.0f, 0.0f, DamagedMaterialFlag::None, "mossy_stone", true, false);
        }
    }
    if (bfVegAge >= rules.saplingMinAge_) {
        const int sapCount = 1 + static_cast<int>(std::floor((bfVegAge - rules.saplingMinAge_) * 5.0f));
        for (int s = 0; s < sapCount; ++s) {
            float sx = 0.0f;
            float sy = 0.0f;
            uvToWorld(rngW.range(2.5f, static_cast<float>(pw) - 2.5f), rngW.range(2.5f, static_cast<float>(ph) - 2.5f), sx,
                      sy);
            const int sapIdx = ruinGenPickPropFromGroup(rules, "overgrowth_sapling", rngW);
            const float sc = rngW.range(0.8f, 1.15f);
            ruinGenPushPropSafe(grid, rules, site, sg, sapIdx, sx, sy, rngW.range(0.0f, 360.0f), 0.0f, 0.0f, sc, sc, sc,
                                0.02f, 0.9f, 0.5f, 0.0f, 0.0f, DamagedMaterialFlag::None, "mossy_stone", false, false);
        }
    }
    if (bfVegAge >= rules.vineMinAge_) {
        for (const PlacedWall& pwWall : site.walls_) {
            if (rngW.unit() < 0.55f) {
                const int vIdx = ruinGenPickPropFromGroup(rules, "overgrowth_vine", rngW);
                if (vIdx >= 0) {
                    site.props_.push_back(ruinGenMakeProp(rules, vIdx, pwWall.x_, pwWall.y_ + 0.2f, pwWall.z_ + 0.1f,
                                                          0.0f, 0.0f, 0.0f, 0.95f, 1.0f, pwWall.heightM_ / 1.7f, 0.0f,
                                                          1.0f, 0.5f, 0.0f, 0.0f, DamagedMaterialFlag::None, "mossy_stone",
                                                          site.seed_, true, true, false));
                }
            }
        }
    }

    const ArchetypeProfile* arch = ruinGenFindArchetype(rules, RuinKind::BattlefieldRemnant);
    if (arch != nullptr && rng.unit() < arch->lootChance_) {
        float lx = 0.0f;
        float ly = 0.0f;
        uvToWorld(static_cast<float>(pw) * 0.45f, trenchBaseV - 1.5f, lx, ly);
        const int gx = static_cast<int>(std::floor(lx));
        const int gy = static_cast<int>(std::floor(ly));
        if (ruinGenCellValidForPlacement(grid, rules, gx, gy)) {
            site.lootHooks_.push_back(LootHook{arch->lootTable_, gx, gy, lx, ly,
                                               effectiveGroundHeight(grid, site.carves_, lx, ly), 240.0f, false});
        }
    }
    (void)mat;
}

void ruinGenAccumulateTotals(RuinPlan& plan) {
    plan.totalWalls_ = 0;
    plan.totalFloors_ = 0;
    plan.totalRoofs_ = 0;
    plan.totalThings_ = 0;
    plan.totalProps_ = 0;
    plan.totalCarves_ = 0;
    plan.totalHoleSeeds_ = 0;
    plan.totalLootHooks_ = 0;
    plan.totalDangerHooks_ = 0;
    for (const RuinSite& s : plan.sites_) {
        plan.totalWalls_ += static_cast<int>(s.walls_.size());
        plan.totalFloors_ += static_cast<int>(s.floors_.size());
        plan.totalRoofs_ += static_cast<int>(s.roofs_.size());
        plan.totalThings_ += static_cast<int>(s.things_.size());
        plan.totalProps_ += static_cast<int>(s.props_.size());
        plan.totalCarves_ += static_cast<int>(s.carves_.size());
        for (const PlacedWall& w : s.walls_) {
            plan.totalHoleSeeds_ += static_cast<int>(w.holeSeeds_.size());
        }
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
        case RuinKind::TenementShell: return "tenement_shell";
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

const char* wallOpeningName(WallOpeningKind opening) {
    switch (opening) {
        case WallOpeningKind::Window: return "window";
        case WallOpeningKind::Door: return "door";
        case WallOpeningKind::None:
        default: return "none";
    }
}

const char* holeSeedKindName(HoleSeedKind kind) {
    switch (kind) {
        case HoleSeedKind::Shot: return "shot";
        case HoleSeedKind::Blow: return "blow";
        case HoleSeedKind::Blast:
        default: return "blast";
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
    std::string rulesText;
    std::string texturesText;
    std::string propsText;
    if (!procgen::readFile(rulesPath, rulesText) || !procgen::readFile(texturesPath, texturesText) || !procgen::readFile(propsPath, propsText)) {
        if (outError != nullptr) {
            *outError = "Cannot open ruin rules: " + rulesPath + ", " + texturesPath + " or " + propsPath;
        }
        return false;
    }
    return loadRulesFromText(rulesText, texturesText, propsText, outRules, outError);
}

bool loadRulesFromText(const std::string& rulesText,
                       const std::string& texturesText,
                       const std::string& propsText,
                       RuinRules& outRules,
                       std::string* outError) {
    outRules = RuinRules{};
    const Json rJson = procgen::parseDef(rulesText, "RuinRules");
    const Json tJson = texturesText.empty() ? Json::object() : procgen::parseDef(texturesText, "RuinTextures");
    const Json pJson = procgen::parseDef(propsText, "RuinProps");
    if (rJson.is_discarded() || tJson.is_discarded() || pJson.is_discarded()) {
        if (outError != nullptr) {
            *outError = "Invalid ruin rules";
        }
        return false;
    }

    outRules.version_ = ruinGenReadInt(rJson, "version", 2);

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
        outRules.stairsHp_ = ruinGenReadInt(rw, "stairsHp", outRules.stairsHp_);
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
        outRules.wallRunSmoothPasses_ = ruinGenReadInt(c, "wallRunSmoothPasses", outRules.wallRunSmoothPasses_);
        outRules.wallStepMaxDeltaM_ = ruinGenReadFloat(c, "wallStepMaxDeltaM", outRules.wallStepMaxDeltaM_);
        outRules.epicentreMinCount_ = ruinGenReadInt(c, "epicentreMinCount", outRules.epicentreMinCount_);
        outRules.epicentreMaxCount_ = ruinGenReadInt(c, "epicentreMaxCount", outRules.epicentreMaxCount_);
        outRules.epicentreRadiusMinM_ = ruinGenReadFloat(c, "epicentreRadiusMinM", outRules.epicentreRadiusMinM_);
        outRules.epicentreRadiusMaxM_ = ruinGenReadFloat(c, "epicentreRadiusMaxM", outRules.epicentreRadiusMaxM_);
        outRules.minStandingHeightM_ = ruinGenReadFloat(c, "minStandingHeightM", outRules.minStandingHeightM_);
        outRules.fullWallHeightM_ = ruinGenReadFloat(c, "fullWallHeightM", outRules.fullWallHeightM_);
        outRules.roofSupportMinWallHeightM_ =
            ruinGenReadFloat(c, "roofSupportMinWallHeightM", outRules.roofSupportMinWallHeightM_);
        outRules.holeSeedThresholdM_ = ruinGenReadFloat(c, "holeSeedThresholdM", outRules.holeSeedThresholdM_);
        outRules.minHpFraction_ = ruinGenReadFloat(c, "minHpFraction", outRules.minHpFraction_);
        outRules.maxHpFraction_ = ruinGenReadFloat(c, "maxHpFraction", outRules.maxHpFraction_);
        outRules.rubbleOutwardBiasM_ = ruinGenReadFloat(c, "rubbleOutwardBiasM", outRules.rubbleOutwardBiasM_);
        outRules.rubbleSpreadJitterM_ = ruinGenReadFloat(c, "rubbleSpreadJitterM", outRules.rubbleSpreadJitterM_);
        outRules.rubblePerFallenWallChance_ =
            ruinGenReadFloat(c, "rubblePerFallenWallChance", outRules.rubblePerFallenWallChance_);
        outRules.rubbleConeMinMissingM3_ = ruinGenReadFloat(c, "rubbleConeMinMissingM3", outRules.rubbleConeMinMissingM3_);
        outRules.rebarMinWallHeightM_ = ruinGenReadFloat(c, "rebarMinWallHeightM", outRules.rebarMinWallHeightM_);
        outRules.rebarMaxWallHeightM_ = ruinGenReadFloat(c, "rebarMaxWallHeightM", outRules.rebarMaxWallHeightM_);
        outRules.floorBreakNearFallenChance_ =
            ruinGenReadFloat(c, "floorBreakNearFallenChance", outRules.floorBreakNearFallenChance_);
        outRules.floorBreakBaseChance_ = ruinGenReadFloat(c, "floorBreakBaseChance", outRules.floorBreakBaseChance_);
        outRules.roofCollapsedSlabChance_ =
            ruinGenReadFloat(c, "roofCollapsedSlabChance", outRules.roofCollapsedSlabChance_);
        outRules.interiorRoofFallChance_ = ruinGenReadFloat(c, "interiorRoofFallChance", outRules.interiorRoofFallChance_);
        outRules.windowOpeningChance_ = ruinGenReadFloat(c, "windowOpeningChance", outRules.windowOpeningChance_);
        outRules.windowSillHeightM_ = ruinGenReadFloat(c, "windowSillHeightM", outRules.windowSillHeightM_);
        outRules.windowLintelHeightM_ = ruinGenReadFloat(c, "windowLintelHeightM", outRules.windowLintelHeightM_);
        outRules.gableEndChance_ = ruinGenReadFloat(c, "gableEndChance", outRules.gableEndChance_);
        outRules.gablePeakHeightM_ = ruinGenReadFloat(c, "gablePeakHeightM", outRules.gablePeakHeightM_);
    }

    if (rJson.contains("multiStorey") && rJson["multiStorey"].is_object()) {
        const Json& ms = rJson["multiStorey"];
        outRules.bunkerSecondStoreyChance_ =
            ruinGenReadFloat(ms, "bunkerSecondStoreyChance", outRules.bunkerSecondStoreyChance_);
        outRules.industrialSecondStoreyChance_ =
            ruinGenReadFloat(ms, "industrialSecondStoreyChance", outRules.industrialSecondStoreyChance_);
        outRules.tenementMinStoreys_ = ruinGenReadInt(ms, "tenementMinStoreys", outRules.tenementMinStoreys_);
        outRules.tenementMaxStoreys_ = ruinGenReadInt(ms, "tenementMaxStoreys", outRules.tenementMaxStoreys_);
        outRules.upperWallSurvivalFactor_ =
            ruinGenReadFloat(ms, "upperWallSurvivalFactor", outRules.upperWallSurvivalFactor_);
        outRules.upperFloorSurviveBase_ = ruinGenReadFloat(ms, "upperFloorSurviveBase", outRules.upperFloorSurviveBase_);
        outRules.hangingSlabChance_ = ruinGenReadFloat(ms, "hangingSlabChance", outRules.hangingSlabChance_);
        outRules.brokenStairsChance_ = ruinGenReadFloat(ms, "brokenStairsChance", outRules.brokenStairsChance_);
    }

    if (rJson.contains("weathering") && rJson["weathering"].is_object()) {
        const Json& w = rJson["weathering"];
        outRules.mossMinAge_ = ruinGenReadFloat(w, "mossMinAge", outRules.mossMinAge_);
        outRules.fernMinAge_ = ruinGenReadFloat(w, "fernMinAge", outRules.fernMinAge_);
        outRules.vineMinAge_ = ruinGenReadFloat(w, "vineMinAge", outRules.vineMinAge_);
        outRules.saplingMinAge_ = ruinGenReadFloat(w, "saplingMinAge", outRules.saplingMinAge_);
        outRules.rootMinAge_ = ruinGenReadFloat(w, "rootMinAge", outRules.rootMinAge_);
        outRules.treeThroughFloorMinAge_ =
            ruinGenReadFloat(w, "treeThroughFloorMinAge", outRules.treeThroughFloorMinAge_);
        outRules.treeWallClearanceM_ = ruinGenReadFloat(w, "treeWallClearanceM", outRules.treeWallClearanceM_);
        outRules.northMossBonus_ = ruinGenReadFloat(w, "northMossBonus", outRules.northMossBonus_);
        outRules.rootLiftSlabTiltMinDeg_ = ruinGenReadFloat(w, "rootLiftSlabTiltMinDeg", outRules.rootLiftSlabTiltMinDeg_);
        outRules.rootLiftSlabTiltMaxDeg_ = ruinGenReadFloat(w, "rootLiftSlabTiltMaxDeg", outRules.rootLiftSlabTiltMaxDeg_);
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
        outRules.prowMoundHeightM_ = ruinGenReadFloat(cs, "prowMoundHeightM", outRules.prowMoundHeightM_);
        outRules.hullSectionsMin_ = ruinGenReadInt(cs, "hullSectionsMin", outRules.hullSectionsMin_);
        outRules.hullSectionsMax_ = ruinGenReadInt(cs, "hullSectionsMax", outRules.hullSectionsMax_);
        outRules.snappedTreeCountMin_ = ruinGenReadInt(cs, "snappedTreeCountMin", outRules.snappedTreeCountMin_);
        outRules.snappedTreeCountMax_ = ruinGenReadInt(cs, "snappedTreeCountMax", outRules.snappedTreeCountMax_);
        outRules.debrisCountMin_ = ruinGenReadInt(cs, "debrisCountMin", outRules.debrisCountMin_);
        outRules.debrisCountMax_ = ruinGenReadInt(cs, "debrisCountMax", outRules.debrisCountMax_);
        outRules.debrisSpreadAngleDeg_ = ruinGenReadFloat(cs, "debrisSpreadAngleDeg", outRules.debrisSpreadAngleDeg_);
        outRules.debrisThinningExponent_ = ruinGenReadFloat(cs, "debrisThinningExponent", outRules.debrisThinningExponent_);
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
        outRules.bfCraterClusterCountMin_ = ruinGenReadInt(bf, "craterClusterCountMin", outRules.bfCraterClusterCountMin_);
        outRules.bfCraterClusterCountMax_ = ruinGenReadInt(bf, "craterClusterCountMax", outRules.bfCraterClusterCountMax_);
        outRules.bfCraterCountMin_ = ruinGenReadInt(bf, "craterCountMin", outRules.bfCraterCountMin_);
        outRules.bfCraterCountMax_ = ruinGenReadInt(bf, "craterCountMax", outRules.bfCraterCountMax_);
        outRules.bfCraterRadiusMinM_ = ruinGenReadFloat(bf, "craterRadiusMinM", outRules.bfCraterRadiusMinM_);
        outRules.bfCraterRadiusMaxM_ = ruinGenReadFloat(bf, "craterRadiusMaxM", outRules.bfCraterRadiusMaxM_);
        outRules.bfCraterDepthMinM_ = ruinGenReadFloat(bf, "craterDepthMinM", outRules.bfCraterDepthMinM_);
        outRules.bfCraterDepthMaxM_ = ruinGenReadFloat(bf, "craterDepthMaxM", outRules.bfCraterDepthMaxM_);
        outRules.bfTrenchDepthM_ = ruinGenReadFloat(bf, "trenchDepthM", outRules.bfTrenchDepthM_);
        outRules.bfTrenchBermHeightM_ = ruinGenReadFloat(bf, "trenchBermHeightM", outRules.bfTrenchBermHeightM_);
        outRules.bfTrenchZigzagSegments_ = ruinGenReadInt(bf, "trenchZigzagSegments", outRules.bfTrenchZigzagSegments_);
        outRules.bfFoxholeCountMin_ = ruinGenReadInt(bf, "foxholeCountMin", outRules.bfFoxholeCountMin_);
        outRules.bfFoxholeCountMax_ = ruinGenReadInt(bf, "foxholeCountMax", outRules.bfFoxholeCountMax_);
        outRules.bfFoxholeRadiusM_ = ruinGenReadFloat(bf, "foxholeRadiusM", outRules.bfFoxholeRadiusM_);
        outRules.bfFoxholeDepthM_ = ruinGenReadFloat(bf, "foxholeDepthM", outRules.bfFoxholeDepthM_);
        outRules.bfWireCountMin_ = ruinGenReadInt(bf, "wireCountMin", outRules.bfWireCountMin_);
        outRules.bfWireCountMax_ = ruinGenReadInt(bf, "wireCountMax", outRules.bfWireCountMax_);
        outRules.bfCasingDecalCountMin_ = ruinGenReadInt(bf, "casingDecalCountMin", outRules.bfCasingDecalCountMin_);
        outRules.bfCasingDecalCountMax_ = ruinGenReadInt(bf, "casingDecalCountMax", outRules.bfCasingDecalCountMax_);
        outRules.bfBarricadeSegMin_ = ruinGenReadInt(bf, "barricadeSegmentsMin", outRules.bfBarricadeSegMin_);
        outRules.bfBarricadeSegMax_ = ruinGenReadInt(bf, "barricadeSegmentsMax", outRules.bfBarricadeSegMax_);
        outRules.bfDestroyedBunkerChance_ =
            ruinGenReadFloat(bf, "destroyedBunkerChance", outRules.bfDestroyedBunkerChance_);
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
                      !outRules.props_.empty() && (texturesText.empty() || !outRules.textureGroups_.empty());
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

    const uint64_t macroH = splitMix64(seed ^ (static_cast<uint64_t>(px) * 0x9E3779B97F4A7C15ULL) ^
                                       (static_cast<uint64_t>(py) * 0xBF58476D1CE4E5B9ULL));
    const uint64_t detailH = splitMix64(macroH ^ (static_cast<uint64_t>(dx) * 0x94D049BB133111EBULL) ^
                                        (static_cast<uint64_t>(dy) * 0x517CC1B727220A95ULL));
    const size_t baseIdx = static_cast<size_t>(macroH % grp.layers_.size());
    const bool useDetailShift = ((detailH & 3ULL) == 0ULL);
    const size_t finalIdx = useDetailShift
                                ? ((baseIdx + 1 + static_cast<size_t>((detailH >> 8) % (grp.layers_.size() - 1))) %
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

    int w = arch->footprintMinW_ +
            static_cast<int>(rngPlace.below(static_cast<uint32_t>(std::max(1, arch->footprintMaxW_ - arch->footprintMinW_ + 1))));
    int h = arch->footprintMinH_ +
            static_cast<int>(rngPlace.below(static_cast<uint32_t>(std::max(1, arch->footprintMaxH_ - arch->footprintMinH_ + 1))));

    // For crash sites on large maps, allow 90-degree aspect swap so tracks run N-S as well as E-W!
    if (kind == RuinKind::CrashSite && !request.forceOrigin_ && rngPlace.below(2) == 0) {
        std::swap(w, h);
    }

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
            ruinGenBuildBattlefieldRemnant(grid, rules, mat, era, outSite, sg);
            break;
        case RuinKind::TenementShell:
            ruinGenBuildTenementShell(grid, rules, mat, era, outSite, sg);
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

        const int wMax = std::max(arch->footprintMaxW_, arch->footprintMaxH_);
        const int hMax = wMax;
        const int edge = rules.edgeMarginM_;
        if (grid.width_ <= wMax + 2 * edge + 2 || grid.height_ <= hMax + 2 * edge + 2) {
            continue;
        }

        for (int attempt = 0; attempt < rules.placementAttempts_; ++attempt) {
            const int candX = edge + static_cast<int>(rngScatter.below(static_cast<uint32_t>(grid.width_ - wMax - 2 * edge)));
            const int candY = edge + static_cast<int>(rngScatter.below(static_cast<uint32_t>(grid.height_ - hMax - 2 * edge)));
            const float cx = static_cast<float>(candX) + static_cast<float>(arch->footprintMaxW_) * 0.5f;
            const float cy = static_cast<float>(candY) + static_cast<float>(arch->footprintMaxH_) * 0.5f;
            const float midX = static_cast<float>(grid.width_) * 0.5f;
            const float midY = static_cast<float>(grid.height_) * 0.5f;
            if (std::hypot(cx - midX, cy - midY) < rules.centreClearRadiusM_) {
                continue;
            }
            bool farEnough = true;
            const float myRadius = 0.5f * std::hypot(static_cast<float>(arch->footprintMaxW_), static_cast<float>(arch->footprintMaxH_));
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
        {"holeSeeds", plan.totalHoleSeeds_},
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
        sj["variantTag"] = s.variantTag_;
        sj["age01"] = s.age01_;
        sj["storeys"] = s.storeys_;
        sj["orientationDeg"] = s.orientationDeg_;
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
            Json hArr = Json::array();
            for (const WallHoleSeed& hs : w.holeSeeds_) {
                hArr.push_back({{"x", hs.x_},
                                {"y", hs.y_},
                                {"z", hs.z_},
                                {"hpBefore", hs.hpBefore_},
                                {"damage", hs.damage_},
                                {"kind", holeSeedKindName(hs.kind_)}});
            }
            walls.push_back({{"def", w.defName_},
                             {"stuff", w.stuffDef_},
                             {"cx", w.cellX_},
                             {"cy", w.cellY_},
                             {"storey", w.storey_},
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
                             {"northMoss", w.northMoss_},
                             {"wet", w.wet_},
                             {"soot", w.soot_},
                             {"opening", wallOpeningName(w.opening_)},
                             {"openingSillM", w.openingSillM_},
                             {"openingLintelM", w.openingLintelM_},
                             {"isCorner", w.isCorner_},
                             {"isSealedVault", w.isSealedVault_},
                             {"hasRebar", w.hasRebar_},
                             {"unowned", w.unowned_},
                             {"holeSeeds", std::move(hArr)}});
        }
        sj["walls"] = std::move(walls);

        Json floors = Json::array();
        for (const PlacedFloor& f : s.floors_) {
            floors.push_back({{"def", f.floorDef_},
                              {"cx", f.cellX_},
                              {"cy", f.cellY_},
                              {"storey", f.storey_},
                              {"x", f.x_},
                              {"y", f.y_},
                              {"z", f.z_},
                              {"liftM", f.liftM_},
                              {"tiltPitchDeg", f.tiltPitchDeg_},
                              {"tiltRollDeg", f.tiltRollDeg_},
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
                             {"storey", r.storey_},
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
                              {"storey", t.storey_},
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
