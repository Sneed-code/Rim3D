#include "TribalVillage.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <queue>
#include <string>
#include <utility>
#include <vector>

#include "ColonySim/Random.h"

namespace colony {
namespace tribalvillage {

namespace {

// Pass stream salts (independent RNG per pass so changing clutter/wear never reshuffles plots)
inline constexpr uint64_t kTvSaltSite = 0x5456534954450001ULL;
inline constexpr uint64_t kTvSaltPlots = 0x5456504C4F540002ULL;
inline constexpr uint64_t kTvSaltPaths = 0x5456504154480003ULL;
inline constexpr uint64_t kTvSaltBuild = 0x54564255494C0004ULL;
inline constexpr uint64_t kTvSaltClutter = 0x5456434C55540005ULL;
inline constexpr uint64_t kTvSaltWear = 0x5456574541520006ULL;

inline constexpr int kTvFloodBandDepth = 7;
inline constexpr double kTvPi = 3.14159265358979323846;

enum class TvOcc : uint8_t {
    Empty = 0,
    Water,
    Plaza,
    Path,
    Building,
    DoorApproach,
    Garden,
    Palisade,
    Landing,
    WorkYard,
    KinYard
};

struct TvPlot {
    BuildingKind kind_ = BuildingKind::FamilyHut;
    int ox_ = 0;
    int oy_ = 0;
    int w_ = 4;
    int d_ = 4;
    int yaw_ = 0;          // front facing: 0=S(-Y), 90=E(+X), 180=N(+Y), 270=W(-X)
    int doorX_ = -1;       // doorway cell (inside perimeter)
    int doorY_ = -1;
    int approachX_ = -1;   // walkable cell directly outside door/entry (on dry land)
    int approachY_ = -1;
    int walkwayX_ = -1;    // optional bridge deck cell over water for over-water stilt huts
    int walkwayY_ = -1;
    int targetBeds_ = 0;
    double deckZ_ = 0.0;
    bool inFloodZone_ = false;
    bool isOverWater_ = false;
    bool isHeadman_ = false;
    uint64_t seed_ = 0;
};

struct TvKinYard {
    int cx_ = 0;
    int cy_ = 0;
    int hutCount_ = 0;
};

struct TvSiteState {
    VillageSpec spec_{};
    int siteW_ = 44;
    int siteD_ = 44;
    int dryMinX_ = 0;
    int dryMaxX_ = 44;
    int dryMinY_ = 0;
    int dryMaxY_ = 44;
    int plazaX_ = 22;
    int plazaY_ = 22;
    int plazaRadius_ = 5;
    int traderX_ = 24;
    int traderY_ = 22;
    int firePitX_ = 22;
    int firePitY_ = 22;
    int landingBankX_ = -1;
    int landingBankY_ = -1;
    int gateX_ = -1;
    int gateY_ = -1;
    int palMinX_ = 0;
    int palMaxX_ = 0;
    int palMinY_ = 0;
    int palMaxY_ = 0;
    bool hasPalBounds_ = false;
    int mainApproachSide_ = 0;  // 0=S, 1=E, 2=N, 3=W
    std::vector<TvOcc> occ_;
    std::vector<uint8_t> cellClaimed_;  // [level * siteW * siteD + y * siteW + x]
    std::vector<uint8_t> pathMain_;     // 1 = main spine cell (wider swept earth)
    std::vector<TvPlot> plots_;
    std::vector<TvKinYard> kinYards_;
    std::vector<std::pair<int, int>> pathCells_;
    int nextGlobalIndex_ = 0;
};

int tvClampInt(int v, int lo, int hi) {
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

double tvClampDouble(double v, double lo, double hi) {
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

int tvCellIdx(const TvSiteState& st, int cx, int cy) {
    return cy * st.siteW_ + cx;
}

bool tvInSite(const TvSiteState& st, int cx, int cy) {
    return cx >= 0 && cx < st.siteW_ && cy >= 0 && cy < st.siteD_;
}

bool tvIsWaterCell(const TvSiteState& st, int cx, int cy) {
    switch (st.spec_.waterEdge_) {
        case WaterEdge::North:
            return cy >= st.siteD_ - kWaterStripDepth;
        case WaterEdge::South:
            return cy < kWaterStripDepth;
        case WaterEdge::East:
            return cx >= st.siteW_ - kWaterStripDepth;
        case WaterEdge::West:
            return cx < kWaterStripDepth;
        case WaterEdge::None:
        default:
            return false;
    }
}

int tvDistToWater(const TvSiteState& st, int cx, int cy) {
    switch (st.spec_.waterEdge_) {
        case WaterEdge::North:
            return (st.siteD_ - kWaterStripDepth) - 1 - cy;
        case WaterEdge::South:
            return cy - kWaterStripDepth;
        case WaterEdge::East:
            return (st.siteW_ - kWaterStripDepth) - 1 - cx;
        case WaterEdge::West:
            return cx - kWaterStripDepth;
        case WaterEdge::None:
        default:
            return 100;
    }
}

bool tvInFloodBand(const TvSiteState& st, int cx, int cy) {
    if (st.spec_.waterEdge_ == WaterEdge::None) {
        return false;
    }
    const int dist = tvDistToWater(st, cx, cy);
    return dist >= 0 && dist < kTvFloodBandDepth;
}

double tvGroundZ(const TvSiteState& st, double wx, double wy) {
    const double dx = wx - static_cast<double>(st.plazaX_);
    const double dy = wy - static_cast<double>(st.plazaY_);
    double gz = dx * st.spec_.slopeX_ + dy * st.spec_.slopeY_;
    if (st.spec_.waterEdge_ != WaterEdge::None) {
        const int dist = tvDistToWater(st, static_cast<int>(std::floor(wx)), static_cast<int>(std::floor(wy)));
        if (dist < 0) {
            gz -= 0.45;
        }
    }
    return tvClampDouble(gz, -0.80, 1.20);
}

bool tvClaimCell(TvSiteState& st, int cx, int cy, int level) {
    if (!tvInSite(st, cx, cy) || level < 0 || level > 1) {
        return false;
    }
    const std::size_t idx =
        static_cast<std::size_t>(level) * static_cast<std::size_t>(st.siteW_ * st.siteD_) +
        static_cast<std::size_t>(cy * st.siteW_ + cx);
    if (st.cellClaimed_[idx] != 0) {
        return false;
    }
    st.cellClaimed_[idx] = 1;
    return true;
}

bool tvIsCellClaimed(const TvSiteState& st, int cx, int cy, int level) {
    if (!tvInSite(st, cx, cy) || level < 0 || level > 1) {
        return true;
    }
    const std::size_t idx =
        static_cast<std::size_t>(level) * static_cast<std::size_t>(st.siteW_ * st.siteD_) +
        static_cast<std::size_t>(cy * st.siteW_ + cx);
    return st.cellClaimed_[idx] != 0;
}

Material tvDefaultMaterial(Part part, uint8_t variant) {
    switch (part) {
        case Part::Post:
            return variant == 0 ? Material::Timber : Material::Bamboo;
        case Part::PostCarved:
            return Material::CarvedWood;
        case Part::Beam:
            return Material::Timber;
        case Part::Deck:
            return variant == 0 ? Material::BambooSlat : Material::Timber;
        case Part::RatGuard:
        case Part::Steps:
        case Part::NotchedLog:
        case Part::Piling:
        case Part::PierRamp:
            return Material::Timber;
        case Part::Ladder:
            return Material::Bamboo;
        case Part::WallBamboo:
            return Material::BambooSlat;
        case Part::WallMat:
            return variant == 0 ? Material::WovenMatOpen : Material::WovenMat;
        case Part::WallMud:
            return Material::Mud;
        case Part::WallTimber:
            return Material::Timber;
        case Part::Corner:
            return variant == 0 ? Material::Timber : Material::Bamboo;
        case Part::Window:
            return variant == 0 ? Material::BambooSlat : Material::Mud;
        case Part::Door:
            return variant == 0 ? Material::BambooSlat : Material::CarvedWood;
        case Part::Railing:
            return variant == 0 ? Material::Bamboo : Material::Timber;
        case Part::RoofGable:
        case Part::RoofHip:
        case Part::RoofSaddle:
        case Part::RoofCone:
        case Part::RidgeCap:
            return Material::Thatch;
        case Part::EaveFascia:
        case Part::GableFinial:
            return Material::CarvedWood;
        case Part::ScrapPatch:
            return Material::Stone;
        case Part::BedMat:
            return variant == 0 ? Material::WovenMat : Material::Bamboo;
        case Part::Hearth:
            return Material::Mud;
        case Part::FirePit:
            return Material::Stone;
        case Part::Bench:
        case Part::CraftBench:
        case Part::Mortar:
            return Material::Timber;
        case Part::ShrineAltar:
            return Material::CarvedWood;
        case Part::TradeMat:
            return Material::WovenMat;
        case Part::DryingRack:
            return Material::Bamboo;
        case Part::WaterJar:
            return Material::Mud;
        case Part::BasketPile:
            return Material::WovenMatOpen;
        case Part::WoodStack:
            return Material::Timber;
        case Part::TorchPost:
            return Material::Bamboo;
        case Part::Totem:
            return Material::CarvedWood;
        case Part::Palisade:
            return variant == 0 ? Material::Bamboo : Material::Timber;
        case Part::Gate:
        case Part::Canoe:
            return Material::Timber;
        case Part::Fence:
            return variant == 0 ? Material::Bamboo : Material::Plant;
        case Part::Crop:
        case Part::PalmCanopy:
        case Part::Shrub:
            return Material::Plant;
        case Part::PalmTrunk:
            return Material::Timber;
        case Part::GroundPatch:
        case Part::GardenBed:
            return Material::Ground;
        case Part::WaterPatch:
            return Material::Water;
        case Part::Count:
        default:
            return Material::Timber;
    }
}

Shape tvDefaultShape(Part part, uint8_t variant) {
    switch (part) {
        case Part::Post:
        case Part::PostCarved:
        case Part::Piling:
        case Part::Corner:
        case Part::WaterJar:
        case Part::BasketPile:
        case Part::TorchPost:
        case Part::Totem:
        case Part::PalmTrunk:
        case Part::Mortar:
            return Shape::Cylinder;
        case Part::Beam:
        case Part::RidgeCap:
        case Part::Bench:
            return Shape::CylinderX;
        case Part::RoofGable:
        case Part::RoofSaddle:
            return Shape::Gable;
        case Part::RoofHip:
            return Shape::Pyramid;
        case Part::RoofCone:
            return Shape::Cone;
        case Part::PalmCanopy:
        case Part::Shrub:
            return Shape::Box;
        case Part::Crop:
            return variant == 2 ? Shape::Cylinder : Shape::Box;
        case Part::RatGuard:
        case Part::Hearth:
        case Part::FirePit:
            return Shape::Disc;
        case Part::GroundPatch:
        case Part::WaterPatch:
            return Shape::Plane;
        default:
            return Shape::Box;
    }
}

// Adds a piece to building and returns its global piece index (or -1 if rejected for Cell collision).
int tvEmitPiece(TvSiteState& st, Building& bldg, Part part, uint8_t variant, Layer layer, int level,
                double px, double py, double pz, int yaw, Vec3 size, int parent = -1,
                int otherSup = -1, int thirdSup = -1, int fourthSup = -1,
                bool forceShape = false, Shape customShape = Shape::Box,
                double tiltDeg = 0.0, bool forceMat = false, Material customMat = Material::Timber) {
    const int cx = static_cast<int>(std::floor(px));
    const int cy = static_cast<int>(std::floor(py));
    if (layer == Layer::Cell) {
        if (!tvClaimCell(st, cx, cy, level)) {
            return -1;
        }
    }
    const double clampedX = tvClampDouble(px, 0.05, static_cast<double>(st.siteW_) - 0.05);
    const double clampedY = tvClampDouble(py, 0.05, static_cast<double>(st.siteD_) - 0.05);

    const uint8_t clampedVar =
        static_cast<uint8_t>(static_cast<int>(variant) % std::max(1, partVariants(part)));
    const int hpVal = partHitPoints(part, clampedVar);

    Piece piece{};
    piece.part_ = part;
    piece.variant_ = clampedVar;
    piece.material_ = forceMat ? customMat : tvDefaultMaterial(part, clampedVar);
    piece.shape_ = forceShape ? customShape : tvDefaultShape(part, clampedVar);
    piece.layer_ = layer;
    piece.level_ = level;
    piece.position_ = Vec3{clampedX, clampedY, pz};
    piece.yaw_ = ((yaw % 360) + 360) % 360;
    piece.tilt_ = tiltDeg;
    piece.tint_ = Vec3{1.0, 1.0, 1.0};
    piece.hp_ = hpVal;
    piece.maxHp_ = hpVal;
    piece.parent_ = parent;
    piece.otherSupport_ = otherSup;
    piece.thirdSupport_ = thirdSup;
    piece.fourthSupport_ = fourthSup;
    piece.size_ = size;
    piece.flammability_ = partFlammability(part, clampedVar);

    const int globalIdx = st.nextGlobalIndex_++;
    bldg.pieces_.push_back(piece);
    return globalIdx;
}

// Compute door and approach cells for a rectangular footprint [ox, ox+w) x [oy, oy+d) facing yaw.
void tvComputeDoorCells(int ox, int oy, int w, int d, int yaw, int& outDoorX, int& outDoorY,
                        int& outAppX, int& outAppY) {
    const int normYaw = ((yaw % 360) + 360) % 360;
    if (normYaw == 0) {  // South (-Y)
        outDoorX = ox + w / 2;
        outDoorY = oy;
        outAppX = outDoorX;
        outAppY = oy - 1;
    } else if (normYaw == 90) {  // East (+X)
        outDoorX = ox + w - 1;
        outDoorY = oy + d / 2;
        outAppX = ox + w;
        outAppY = outDoorY;
    } else if (normYaw == 180) {  // North (+Y)
        outDoorX = ox + w / 2;
        outDoorY = oy + d - 1;
        outAppX = outDoorX;
        outAppY = oy + d;
    } else {  // West (-X), 270
        outDoorX = ox;
        outDoorY = oy + d / 2;
        outAppX = ox - 1;
        outAppY = outDoorY;
    }
}

int tvYawFacingPoint(double fromX, double fromY, double toX, double toY) {
    const double dx = toX - fromX;
    const double dy = toY - fromY;
    if (std::fabs(dx) > std::fabs(dy)) {
        return dx >= 0.0 ? 90 : 270;
    }
    return dy >= 0.0 ? 180 : 0;
}

// Checks whether a plot [ox, ox+w) x [oy, oy+d) + its door approach cell fit cleanly with clearance.
bool tvCanPlacePlot(const TvSiteState& st, int ox, int oy, int w, int d, int yaw, int clearance,
                    int borderMargin, bool allowFloodZone) {
    if (ox < st.dryMinX_ + borderMargin || oy < st.dryMinY_ + borderMargin ||
        ox + w > st.dryMaxX_ - borderMargin || oy + d > st.dryMaxY_ - borderMargin) {
        return false;
    }

    int doorX = 0;
    int doorY = 0;
    int appX = 0;
    int appY = 0;
    tvComputeDoorCells(ox, oy, w, d, yaw, doorX, doorY, appX, appY);
    if (!tvInSite(st, appX, appY) || tvIsWaterCell(st, appX, appY)) {
        return false;
    }
    const TvOcc appOcc = st.occ_[static_cast<std::size_t>(tvCellIdx(st, appX, appY))];
    if (appOcc != TvOcc::Empty && appOcc != TvOcc::Path && appOcc != TvOcc::Plaza &&
        appOcc != TvOcc::KinYard && appOcc != TvOcc::WorkYard) {
        return false;
    }

    for (int gy = oy - clearance; gy < oy + d + clearance; ++gy) {
        for (int gx = ox - clearance; gx < ox + w + clearance; ++gx) {
            if (!tvInSite(st, gx, gy)) {
                return false;
            }
            const bool inside = (gx >= ox && gx < ox + w && gy >= oy && gy < oy + d);
            const TvOcc occ = st.occ_[static_cast<std::size_t>(tvCellIdx(st, gx, gy))];
            if (inside) {
                if (occ != TvOcc::Empty) {
                    return false;
                }
                if (!allowFloodZone && tvInFloodBand(st, gx, gy)) {
                    return false;
                }
            } else {
                if (occ == TvOcc::Building || occ == TvOcc::Garden || occ == TvOcc::Water ||
                    occ == TvOcc::Landing || occ == TvOcc::Palisade) {
                    return false;
                }
            }
        }
    }
    return true;
}

void tvReservePlot(TvSiteState& st, const TvPlot& plot, TvOcc kindOcc) {
    for (int gy = plot.oy_; gy < plot.oy_ + plot.d_; ++gy) {
        for (int gx = plot.ox_; gx < plot.ox_ + plot.w_; ++gx) {
            if (tvInSite(st, gx, gy)) {
                st.occ_[static_cast<std::size_t>(tvCellIdx(st, gx, gy))] = kindOcc;
            }
        }
    }
    if (tvInSite(st, plot.approachX_, plot.approachY_)) {
        const std::size_t aIdx = static_cast<std::size_t>(tvCellIdx(st, plot.approachX_, plot.approachY_));
        if (st.occ_[aIdx] != TvOcc::Building && st.occ_[aIdx] != TvOcc::Water) {
            st.occ_[aIdx] = TvOcc::DoorApproach;
        }
    }
}

// Exhaustive deterministic scored placement near an arbitrary anchor (anchorX, anchorY),
// facing faceX/faceY (or varied quarter-turns when varyYaw is true).
bool tvFindPlotNear(TvSiteState& st, colony::Rng& rng, BuildingKind kind, int w, int d,
                    double anchorX, double anchorY, double faceX, double faceY,
                    double idealDist, double inlandBias, double waterBias, bool allowFlood,
                    int preferredClearance, int borderMargin, int targetBeds, bool varyYaw,
                    TvPlot& outPlot) {
    double inDx = 0.0;
    double inDy = 1.0;
    if (st.spec_.waterEdge_ == WaterEdge::North) {
        inDx = 0.0;
        inDy = -1.0;
    } else if (st.spec_.waterEdge_ == WaterEdge::South) {
        inDx = 0.0;
        inDy = 1.0;
    } else if (st.spec_.waterEdge_ == WaterEdge::East) {
        inDx = -1.0;
        inDy = 0.0;
    } else if (st.spec_.waterEdge_ == WaterEdge::West) {
        inDx = 1.0;
        inDy = 0.0;
    }

    const double px = static_cast<double>(st.plazaX_);
    const double py = static_cast<double>(st.plazaY_);

    for (int attempt = 0; attempt < 2; ++attempt) {
        const int clearance = (attempt == 0) ? preferredClearance : std::max(1, preferredClearance - 1);
        bool found = false;
        double bestScore = 1e9;
        TvPlot bestPlot{};

        for (int gy = st.dryMinY_ + borderMargin; gy <= st.dryMaxY_ - borderMargin - d; ++gy) {
            for (int gx = st.dryMinX_ + borderMargin; gx <= st.dryMaxX_ - borderMargin - w; ++gx) {
                const double cx = static_cast<double>(gx) + static_cast<double>(w) * 0.5;
                const double cy = static_cast<double>(gy) + static_cast<double>(d) * 0.5;
                int yaw = tvYawFacingPoint(cx, cy, faceX, faceY);
                if (varyYaw && ((gx * 7 + gy * 13) % 5 == 0)) {
                    // Occasional 90-degree quarter turn to face a side lane or break grid symmetry
                    yaw = (yaw + (((gx + gy) & 1) == 0 ? 90 : 270)) % 360;
                }

                if (!tvCanPlacePlot(st, gx, gy, w, d, yaw, clearance, borderMargin, allowFlood)) {
                    continue;
                }

                const double dist = std::sqrt((cx - anchorX) * (cx - anchorX) + (cy - anchorY) * (cy - anchorY));
                const double proj = (cx - px) * inDx + (cy - py) * inDy;
                const double jitter = static_cast<double>(rng.range(-2.1f, 2.1f));

                double score = std::fabs(dist - idealDist) * 1.45 + jitter;
                score -= proj * inlandBias;
                score += proj * waterBias;

                if (score < bestScore) {
                    bestScore = score;
                    found = true;
                    bestPlot.kind_ = kind;
                    bestPlot.ox_ = gx;
                    bestPlot.oy_ = gy;
                    bestPlot.w_ = w;
                    bestPlot.d_ = d;
                    bestPlot.yaw_ = yaw;
                    tvComputeDoorCells(gx, gy, w, d, yaw, bestPlot.doorX_, bestPlot.doorY_,
                                       bestPlot.approachX_, bestPlot.approachY_);
                    bestPlot.targetBeds_ = targetBeds;
                    bestPlot.inFloodZone_ =
                        tvInFloodBand(st, gx + w / 2, gy + d / 2) || tvInFloodBand(st, gx, gy);
                }
            }
        }

        if (found) {
            outPlot = bestPlot;
            outPlot.seed_ = colony::splitMix64(st.spec_.seed_ ^
                                               (static_cast<uint64_t>(st.plots_.size() + 1) * 0x9E3779B97F4A7C15ULL));
            return true;
        }
    }
    return false;
}

// Helper: emit real multi-frond palm tree (tilted trunk + 10-12 drooping box fronds, whole-degree yaws)
void tvEmitPalmTree(TvSiteState& st, Building& bldg, double wx, double wy, double gz,
                    double trunkH, colony::Rng& rng) {
    const int trunkYaw = static_cast<int>(rng.below(360));
    const double trunkTilt = static_cast<double>(rng.range(4.0f, 10.5f));
    const double diam = static_cast<double>(rng.range(0.28f, 0.36f));

    const int trunkIdx = tvEmitPiece(st, bldg, Part::PalmTrunk, 0, Layer::Dressing, 0, wx, wy, gz, trunkYaw,
                                     Vec3{diam, diam, trunkH}, -1, -1, -1, -1, true, Shape::Cylinder, trunkTilt);

    // Exact world crown position under Rz(trunkYaw) * Rx(trunkTilt)
    const double radYaw = static_cast<double>(trunkYaw) * kTvPi / 180.0;
    const double radTilt = trunkTilt * kTvPi / 180.0;
    const double crownX = wx + trunkH * std::sin(radTilt) * std::sin(radYaw);
    const double crownY = wy - trunkH * std::sin(radTilt) * std::cos(radYaw);
    const double crownZ = gz + trunkH * std::cos(radTilt) - 0.10;

    // Upper tier (4-5 gently arching fronds) + lower tier (6-7 longer drooping fronds) = 10-12 fronds
    const int upperCount = 4 + static_cast<int>(rng.below(2));
    const int lowerCount = 6 + static_cast<int>(rng.below(2));
    const int baseYaw = static_cast<int>(rng.below(360));

    for (int fi = 0; fi < upperCount; ++fi) {
        const int fyaw = (baseYaw + (fi * 360) / upperCount + static_cast<int>(rng.below(24)) - 12 + 360) % 360;
        const double droop = -static_cast<double>(rng.range(10.0f, 22.0f));
        const double flen = static_cast<double>(rng.range(1.90f, 2.35f));
        const double fwid = static_cast<double>(rng.range(0.38f, 0.48f));

        const double rY = static_cast<double>(fyaw) * kTvPi / 180.0;
        const double rT = droop * kTvPi / 180.0;
        const double dirX = -std::cos(rT) * std::sin(rY);
        const double dirY = std::cos(rT) * std::cos(rY);
        const double dirZ = std::sin(rT);

        const double fx = tvClampDouble(crownX + dirX * (flen * 0.46),
                                        static_cast<double>(st.dryMinX_) + 0.15, static_cast<double>(st.dryMaxX_) - 0.15);
        const double fy = tvClampDouble(crownY + dirY * (flen * 0.46),
                                        static_cast<double>(st.dryMinY_) + 0.15, static_cast<double>(st.dryMaxY_) - 0.15);
        const double fz = crownZ + dirZ * (flen * 0.46) + 0.08;
        tvEmitPiece(st, bldg, Part::PalmCanopy, 0, Layer::Dressing, 0, fx, fy, fz, fyaw,
                    Vec3{fwid, flen, 0.055}, trunkIdx, -1, -1, -1, true, Shape::Box, droop);
    }

    for (int fi = 0; fi < lowerCount; ++fi) {
        const int fyaw = (baseYaw + 180 / lowerCount + (fi * 360) / lowerCount + static_cast<int>(rng.below(22)) - 11 + 360) % 360;
        const double droop = -static_cast<double>(rng.range(28.0f, 46.0f));
        const double flen = static_cast<double>(rng.range(2.35f, 3.05f));
        const double fwid = static_cast<double>(rng.range(0.42f, 0.54f));

        const double rY = static_cast<double>(fyaw) * kTvPi / 180.0;
        const double rT = droop * kTvPi / 180.0;
        const double dirX = -std::cos(rT) * std::sin(rY);
        const double dirY = std::cos(rT) * std::cos(rY);
        const double dirZ = std::sin(rT);

        const double fx = tvClampDouble(crownX + dirX * (flen * 0.46),
                                        static_cast<double>(st.dryMinX_) + 0.15, static_cast<double>(st.dryMaxX_) - 0.15);
        const double fy = tvClampDouble(crownY + dirY * (flen * 0.46),
                                        static_cast<double>(st.dryMinY_) + 0.15, static_cast<double>(st.dryMaxY_) - 0.15);
        const double fz = crownZ + dirZ * (flen * 0.46);
        tvEmitPiece(st, bldg, Part::PalmCanopy, 0, Layer::Dressing, 0, fx, fy, fz, fyaw,
                    Vec3{fwid, flen, 0.055}, trunkIdx, -1, -1, -1, true, Shape::Box, droop);
    }
}

// Helper: emit tall tropical rainforest broadleaf canopy tree (sturdy trunk + multi-lobe flat bough canopy)
void tvEmitJungleTree(TvSiteState& st, Building& bldg, double wx, double wy, double gz,
                      double trunkH, colony::Rng& rng) {
    const int trunkYaw = static_cast<int>(rng.below(360));
    const double trunkTilt = static_cast<double>(rng.range(1.5f, 5.0f));
    const double diam = static_cast<double>(rng.range(0.46f, 0.64f));

    const int trunkIdx = tvEmitPiece(st, bldg, Part::PalmTrunk, 0, Layer::Dressing, 0, wx, wy, gz, trunkYaw,
                                     Vec3{diam, diam, trunkH}, -1, -1, -1, -1, true, Shape::Cylinder, trunkTilt);

    const double radYaw = static_cast<double>(trunkYaw) * kTvPi / 180.0;
    const double radTilt = trunkTilt * kTvPi / 180.0;
    const double topX = tvClampDouble(wx + trunkH * std::sin(radTilt) * std::sin(radYaw),
                                      static_cast<double>(st.dryMinX_) + 0.20, static_cast<double>(st.dryMaxX_) - 0.20);
    const double topY = tvClampDouble(wy - trunkH * std::sin(radTilt) * std::cos(radYaw),
                                      static_cast<double>(st.dryMinY_) + 0.20, static_cast<double>(st.dryMaxY_) - 0.20);
    const double topZ = gz + trunkH * std::cos(radTilt) - 0.55;

    // 5 overlapping wide organic bough discs/clusters (reads as layered rainforest crown, not a cone)
    const int lobes = 5;
    const int baseYaw = static_cast<int>(rng.below(360));
    // Central upper crown cap
    const double mainW = static_cast<double>(rng.range(3.0f, 3.8f));
    tvEmitPiece(st, bldg, Part::PalmCanopy, 0, Layer::Dressing, 0, topX, topY, topZ + 0.55, baseYaw,
                Vec3{mainW, mainW * 0.90, 1.05}, trunkIdx, -1, -1, -1, true, Shape::Disc,
                static_cast<double>(rng.range(-5.0f, 5.0f)));

    for (int li = 0; li < lobes - 1; ++li) {
        const int lyaw = (baseYaw + li * 90 + static_cast<int>(rng.below(34)) - 17 + 360) % 360;
        const double ang = static_cast<double>(lyaw) * kTvPi / 180.0;
        const double dist = static_cast<double>(rng.range(0.95f, 1.55f));
        const double lw = static_cast<double>(rng.range(2.2f, 3.0f));
        const double lh = static_cast<double>(rng.range(0.75f, 1.15f));
        const double dz = static_cast<double>(rng.range(-0.45f, 0.35f));
        const double bx = tvClampDouble(topX + std::cos(ang) * dist,
                                        static_cast<double>(st.dryMinX_) + 0.20, static_cast<double>(st.dryMaxX_) - 0.20);
        const double by = tvClampDouble(topY + std::sin(ang) * dist,
                                        static_cast<double>(st.dryMinY_) + 0.20, static_cast<double>(st.dryMaxY_) - 0.20);
        tvEmitPiece(st, bldg, Part::PalmCanopy, 0, Layer::Dressing, 0, bx, by, topZ + dz, lyaw,
                    Vec3{lw, lw * 0.85, lh}, trunkIdx, -1, -1, -1, true, Shape::Disc,
                    static_cast<double>(rng.range(-9.0f, 9.0f)));
    }
}

// Helper: emit banana plant (short thick pseudostem + 5 arching broad paddle leaves)
void tvEmitBananaPlant(TvSiteState& st, Building& bldg, double wx, double wy, double gz,
                       double scale, colony::Rng& rng) {
    const double stemH = static_cast<double>(rng.range(1.05f, 1.45f)) * scale;
    const int stemYaw = static_cast<int>(rng.below(360));
    const double stemTilt = static_cast<double>(rng.range(2.0f, 6.0f));
    const int stemIdx = tvEmitPiece(st, bldg, Part::Crop, 1, Layer::Dressing, 0, wx, wy, gz, stemYaw,
                                    Vec3{0.22 * scale, 0.22 * scale, stemH}, -1, -1, -1, -1, true, Shape::Cylinder,
                                    stemTilt);

    const double topZ = gz + stemH * 0.94;
    const int leaves = 5;
    const int baseYaw = static_cast<int>(rng.below(360));
    for (int li = 0; li < leaves; ++li) {
        const int lyaw = (baseYaw + (li * 360) / leaves + static_cast<int>(rng.below(28)) - 14 + 360) % 360;
        const double droop = -static_cast<double>(rng.range(16.0f, 38.0f));
        const double llen = static_cast<double>(rng.range(1.15f, 1.50f)) * scale;
        const double lwid = static_cast<double>(rng.range(0.36f, 0.48f)) * scale;

        const double rY = static_cast<double>(lyaw) * kTvPi / 180.0;
        const double rT = droop * kTvPi / 180.0;
        const double dirX = -std::cos(rT) * std::sin(rY);
        const double dirY = std::cos(rT) * std::cos(rY);
        const double dirZ = std::sin(rT);

        const double lx = tvClampDouble(wx + dirX * (llen * 0.45),
                                        static_cast<double>(st.dryMinX_) + 0.15, static_cast<double>(st.dryMaxX_) - 0.15);
        const double ly = tvClampDouble(wy + dirY * (llen * 0.45),
                                        static_cast<double>(st.dryMinY_) + 0.15, static_cast<double>(st.dryMaxY_) - 0.15);
        tvEmitPiece(st, bldg, Part::Crop, 1, Layer::Dressing, 0, lx, ly, topZ + dirZ * (llen * 0.45), lyaw,
                    Vec3{lwid, llen, 0.045}, stemIdx, -1, -1, -1, true, Shape::Box, droop);
    }
}

// Helper: emit low tropical fern / taro / understory shrub clump (4-5 radiating tilted leaves)
void tvEmitShrubClump(TvSiteState& st, Building& bldg, Part part, uint8_t variant, double wx, double wy, double gz,
                      double scale, colony::Rng& rng) {
    const int fronds = 4 + static_cast<int>(rng.below(2));
    const int baseYaw = static_cast<int>(rng.below(360));
    const double baseZ = gz + 0.34 * scale;
    for (int fi = 0; fi < fronds; ++fi) {
        const int fyaw = (baseYaw + (fi * 360) / fronds + static_cast<int>(rng.below(30)) - 15 + 360) % 360;
        const double droop = -static_cast<double>(rng.range(24.0f, 46.0f));
        const double flen = static_cast<double>(rng.range(0.75f, 1.15f)) * scale;
        const double fwid = static_cast<double>(rng.range(0.36f, 0.50f)) * scale;

        const double rY = static_cast<double>(fyaw) * kTvPi / 180.0;
        const double rT = droop * kTvPi / 180.0;
        const double dirX = -std::cos(rT) * std::sin(rY);
        const double dirY = std::cos(rT) * std::cos(rY);
        const double dirZ = std::sin(rT);

        const double lx = tvClampDouble(wx + dirX * (flen * 0.38),
                                        static_cast<double>(st.dryMinX_) + 0.15, static_cast<double>(st.dryMaxX_) - 0.15);
        const double ly = tvClampDouble(wy + dirY * (flen * 0.38),
                                        static_cast<double>(st.dryMinY_) + 0.15, static_cast<double>(st.dryMaxY_) - 0.15);
        tvEmitPiece(st, bldg, part, variant, Layer::Dressing, 0, lx, ly,
                    std::max(gz + 0.06, baseZ + dirZ * (flen * 0.38)), fyaw, Vec3{fwid, flen, 0.05}, -1, -1, -1, -1,
                    true, Shape::Box, droop);
    }
}

// ---------------------------------------------------------------------------
// Pass 1: Site Analysis
// ---------------------------------------------------------------------------

void tvPassSiteAnalysis(TvSiteState& st) {
    colony::Rng rng(colony::splitMix64(st.spec_.seed_ ^ kTvSaltSite), 1);

    st.siteW_ = std::max(28, st.spec_.siteWidth_);
    st.siteD_ = std::max(28, st.spec_.siteDepth_);
    st.spec_.siteWidth_ = st.siteW_;
    st.spec_.siteDepth_ = st.siteD_;
    st.spec_.population_ = tvClampInt(st.spec_.population_, 4, 40);
    st.spec_.slopeX_ = tvClampDouble(st.spec_.slopeX_, -0.04, 0.04);
    st.spec_.slopeY_ = tvClampDouble(st.spec_.slopeY_, -0.04, 0.04);

    st.occ_.assign(static_cast<std::size_t>(st.siteW_ * st.siteD_), TvOcc::Empty);
    st.cellClaimed_.assign(static_cast<std::size_t>(2 * st.siteW_ * st.siteD_), 0);
    st.pathMain_.assign(static_cast<std::size_t>(st.siteW_ * st.siteD_), 0);

    st.dryMinX_ = (st.spec_.waterEdge_ == WaterEdge::West) ? kWaterStripDepth : 0;
    st.dryMaxX_ = (st.spec_.waterEdge_ == WaterEdge::East) ? (st.siteW_ - kWaterStripDepth) : st.siteW_;
    st.dryMinY_ = (st.spec_.waterEdge_ == WaterEdge::South) ? kWaterStripDepth : 0;
    st.dryMaxY_ = (st.spec_.waterEdge_ == WaterEdge::North) ? (st.siteD_ - kWaterStripDepth) : st.siteD_;

    for (int gy = 0; gy < st.siteD_; ++gy) {
        for (int gx = 0; gx < st.siteW_; ++gx) {
            if (tvIsWaterCell(st, gx, gy)) {
                st.occ_[static_cast<std::size_t>(tvCellIdx(st, gx, gy))] = TvOcc::Water;
            }
        }
    }

    // Plaza centre near middle of dry buildable area, gently jittered by seed
    const int dryMidX = (st.dryMinX_ + st.dryMaxX_) / 2;
    const int dryMidY = (st.dryMinY_ + st.dryMaxY_) / 2;
    const int jx = static_cast<int>(rng.below(5)) - 2;
    const int jy = static_cast<int>(rng.below(5)) - 2;
    st.plazaX_ = tvClampInt(dryMidX + jx, st.dryMinX_ + 9, st.dryMaxX_ - 10);
    st.plazaY_ = tvClampInt(dryMidY + jy, st.dryMinY_ + 9, st.dryMaxY_ - 10);

    int rad = 4;
    if (st.spec_.population_ >= 22) {
        rad = 5;
    }
    if (st.spec_.clan_ == ClanKind::Gentle && st.siteW_ >= 42 && st.siteD_ >= 42) {
        rad = std::min(6, rad + 1);
    }
    if (st.spec_.clan_ == ClanKind::Savage) {
        rad = std::max(4, rad - 1);
    }
    st.plazaRadius_ = rad;

    for (int gy = st.plazaY_ - rad; gy <= st.plazaY_ + rad; ++gy) {
        for (int gx = st.plazaX_ - rad; gx <= st.plazaX_ + rad; ++gx) {
            const int dx = gx - st.plazaX_;
            const int dy = gy - st.plazaY_;
            if (dx * dx + dy * dy <= rad * rad && tvInSite(st, gx, gy) && !tvIsWaterCell(st, gx, gy)) {
                st.occ_[static_cast<std::size_t>(tvCellIdx(st, gx, gy))] = TvOcc::Plaza;
            }
        }
    }

    st.firePitX_ = st.plazaX_;
    st.firePitY_ = st.plazaY_;
    st.traderX_ = tvClampInt(st.plazaX_ + 2, st.dryMinX_ + 2, st.dryMaxX_ - 3);
    st.traderY_ = st.plazaY_;

    // Main landward approach side (opposite water edge if present, else seeded)
    switch (st.spec_.waterEdge_) {
        case WaterEdge::North:
            st.mainApproachSide_ = 0;  // South
            break;
        case WaterEdge::South:
            st.mainApproachSide_ = 2;  // North
            break;
        case WaterEdge::East:
            st.mainApproachSide_ = 3;  // West
            break;
        case WaterEdge::West:
            st.mainApproachSide_ = 1;  // East
            break;
        case WaterEdge::None:
        default:
            st.mainApproachSide_ = static_cast<int>(rng.below(4));
            break;
    }
}

// ---------------------------------------------------------------------------
// Pass 2: Plot Allocation & Massing (Kin Groups, Work Yard, Animal Pen,
//         Over-Water Stilt Huts, Tight Village-Hugging Palisade Bounds)
// ---------------------------------------------------------------------------

void tvPassPlotMassing(TvSiteState& st) {
    colony::Rng rng(colony::splitMix64(st.spec_.seed_ ^ kTvSaltPlots), 2);

    const bool hasPalisade = (st.spec_.clan_ != ClanKind::Gentle);
    // Keep an outer jungle ring margin (wider on large 56x56 sites so jungle surrounds village)
    const int dryW = st.dryMaxX_ - st.dryMinX_;
    const int dryD = st.dryMaxY_ - st.dryMinY_;
    const int margin = (dryW >= 50 || dryD >= 50) ? 5 : (hasPalisade ? 4 : 3);
    const int pop = st.spec_.population_;

    int bedsPlanned = 0;

    // 1. Canoe Landing on water edge
    if (st.spec_.waterEdge_ != WaterEdge::None) {
        TvPlot landing{};
        landing.kind_ = BuildingKind::CanoeLanding;
        landing.deckZ_ = 0.60;
        landing.inFloodZone_ = true;
        landing.seed_ = colony::splitMix64(st.spec_.seed_ ^ 0xCA0E0001ULL);

        if (st.spec_.waterEdge_ == WaterEdge::North) {
            landing.w_ = 3;
            landing.d_ = 6;
            landing.ox_ = tvClampInt(st.plazaX_ - 1, 4, st.siteW_ - 7);
            landing.oy_ = st.siteD_ - kWaterStripDepth - 2;
            landing.yaw_ = 0;
            landing.doorX_ = landing.ox_ + 1;
            landing.doorY_ = landing.oy_;
            landing.approachX_ = landing.ox_ + 1;
            landing.approachY_ = landing.oy_ - 1;
        } else if (st.spec_.waterEdge_ == WaterEdge::South) {
            landing.w_ = 3;
            landing.d_ = 6;
            landing.ox_ = tvClampInt(st.plazaX_ - 1, 4, st.siteW_ - 7);
            landing.oy_ = 1;
            landing.yaw_ = 180;
            landing.doorX_ = landing.ox_ + 1;
            landing.doorY_ = landing.oy_ + landing.d_ - 1;
            landing.approachX_ = landing.ox_ + 1;
            landing.approachY_ = landing.oy_ + landing.d_;
        } else if (st.spec_.waterEdge_ == WaterEdge::East) {
            landing.w_ = 6;
            landing.d_ = 3;
            landing.ox_ = st.siteW_ - kWaterStripDepth - 2;
            landing.oy_ = tvClampInt(st.plazaY_ - 1, 4, st.siteD_ - 7);
            landing.yaw_ = 270;
            landing.doorX_ = landing.ox_;
            landing.doorY_ = landing.oy_ + 1;
            landing.approachX_ = landing.ox_ - 1;
            landing.approachY_ = landing.oy_ + 1;
        } else {  // West
            landing.w_ = 6;
            landing.d_ = 3;
            landing.ox_ = 1;
            landing.oy_ = tvClampInt(st.plazaY_ - 1, 4, st.siteD_ - 7);
            landing.yaw_ = 90;
            landing.doorX_ = landing.ox_ + landing.w_ - 1;
            landing.doorY_ = landing.oy_ + 1;
            landing.approachX_ = landing.ox_ + landing.w_;
            landing.approachY_ = landing.oy_ + 1;
        }

        for (int gy = landing.oy_; gy < landing.oy_ + landing.d_; ++gy) {
            for (int gx = landing.ox_; gx < landing.ox_ + landing.w_; ++gx) {
                if (tvInSite(st, gx, gy)) {
                    st.occ_[static_cast<std::size_t>(tvCellIdx(st, gx, gy))] = TvOcc::Landing;
                }
            }
        }
        if (tvInSite(st, landing.approachX_, landing.approachY_)) {
            st.occ_[static_cast<std::size_t>(tvCellIdx(st, landing.approachX_, landing.approachY_))] =
                TvOcc::DoorApproach;
        }
        st.landingBankX_ = landing.approachX_;
        st.landingBankY_ = landing.approachY_;
        st.plots_.push_back(landing);

        // 1b. Over-Water Stilt Family Huts (1 to 3 huts out over the shallows with walkways to bank)
        const int desiredWaterHuts = (pop >= 22) ? 3 : (pop >= 12) ? 2 : 1;
        const bool horizShore = (st.spec_.waterEdge_ == WaterEdge::North || st.spec_.waterEdge_ == WaterEdge::South);
        const int shoreSpan = horizShore ? st.siteW_ : st.siteD_;
        const int landingCentre = horizShore ? (landing.ox_ + landing.w_ / 2) : (landing.oy_ + landing.d_ / 2);

        // Candidate shore offsets alternating left and right of the canoe landing
        const std::array<int, 6> shoreOffsets = {-9, 9, -15, 15, -6, 6};
        int waterHutsPlaced = 0;
        for (int si = 0; si < 6 && waterHutsPlaced < desiredWaterHuts; ++si) {
            const int jitter = static_cast<int>(rng.below(3)) - 1;
            const int pos = landingCentre + shoreOffsets[static_cast<std::size_t>(si)] + jitter;
            const int hw = 4;
            const int hd = 4;
            if (pos < 3 || pos + 4 > shoreSpan - 3) {
                continue;
            }

            TvPlot wh{};
            wh.kind_ = BuildingKind::FamilyHut;
            wh.w_ = hw;
            wh.d_ = hd;
            wh.isOverWater_ = true;
            wh.inFloodZone_ = true;
            wh.deckZ_ = 1.45 + static_cast<double>(rng.range(0.0f, 0.20f));
            wh.targetBeds_ = 2;
            wh.seed_ = colony::splitMix64(st.spec_.seed_ ^ (0xAA7E0001ULL + static_cast<uint64_t>(si) * 97ULL));

            if (st.spec_.waterEdge_ == WaterEdge::South) {
                wh.ox_ = pos;
                wh.oy_ = 0;
                wh.yaw_ = 180;
                wh.doorX_ = pos + 2;
                wh.doorY_ = 3;
                wh.walkwayX_ = pos + 2;
                wh.walkwayY_ = 4;
                wh.approachX_ = pos + 2;
                wh.approachY_ = 5;
            } else if (st.spec_.waterEdge_ == WaterEdge::North) {
                wh.ox_ = pos;
                wh.oy_ = st.siteD_ - 4;
                wh.yaw_ = 0;
                wh.doorX_ = pos + 2;
                wh.doorY_ = st.siteD_ - 4;
                wh.walkwayX_ = pos + 2;
                wh.walkwayY_ = st.siteD_ - 5;
                wh.approachX_ = pos + 2;
                wh.approachY_ = st.siteD_ - 6;
            } else if (st.spec_.waterEdge_ == WaterEdge::East) {
                wh.ox_ = st.siteW_ - 4;
                wh.oy_ = pos;
                wh.yaw_ = 270;
                wh.doorX_ = st.siteW_ - 4;
                wh.doorY_ = pos + 2;
                wh.walkwayX_ = st.siteW_ - 5;
                wh.walkwayY_ = pos + 2;
                wh.approachX_ = st.siteW_ - 6;
                wh.approachY_ = pos + 2;
            } else {  // West
                wh.ox_ = 0;
                wh.oy_ = pos;
                wh.yaw_ = 90;
                wh.doorX_ = 3;
                wh.doorY_ = pos + 2;
                wh.walkwayX_ = 4;
                wh.walkwayY_ = pos + 2;
                wh.approachX_ = 5;
                wh.approachY_ = pos + 2;
            }

            // Ensure hut footprint + 1-cell clearance over water is free of landing/other huts and bank approach is dry Empty
            bool ok = tvInSite(st, wh.approachX_, wh.approachY_) && !tvIsWaterCell(st, wh.approachX_, wh.approachY_) &&
                      st.occ_[static_cast<std::size_t>(tvCellIdx(st, wh.approachX_, wh.approachY_))] == TvOcc::Empty;
            for (int cy = wh.oy_ - 1; cy <= wh.oy_ + wh.d_ && ok; ++cy) {
                for (int cx = wh.ox_ - 1; cx <= wh.ox_ + wh.w_ && ok; ++cx) {
                    if (!tvInSite(st, cx, cy)) {
                        continue;
                    }
                    const TvOcc cellO = st.occ_[static_cast<std::size_t>(tvCellIdx(st, cx, cy))];
                    if (cellO == TvOcc::Landing || cellO == TvOcc::Building) {
                        ok = false;
                    }
                }
            }
            if (!ok) {
                continue;
            }

            for (int cy = wh.oy_; cy < wh.oy_ + wh.d_; ++cy) {
                for (int cx = wh.ox_; cx < wh.ox_ + wh.w_; ++cx) {
                    st.occ_[static_cast<std::size_t>(tvCellIdx(st, cx, cy))] = TvOcc::Building;
                }
            }
            if (tvInSite(st, wh.walkwayX_, wh.walkwayY_)) {
                st.occ_[static_cast<std::size_t>(tvCellIdx(st, wh.walkwayX_, wh.walkwayY_))] = TvOcc::Landing;
            }
            st.occ_[static_cast<std::size_t>(tvCellIdx(st, wh.approachX_, wh.approachY_))] = TvOcc::DoorApproach;
            st.plots_.push_back(wh);
            bedsPlanned += wh.targetBeds_;
            ++waterHutsPlaced;
        }
    }

    const double px = static_cast<double>(st.plazaX_);
    const double py = static_cast<double>(st.plazaY_);

    // 2. Longhouse (communal hall + barracks facing plaza)
    {
        int lhW = 7;
        int lhD = 5;
        int lhBeds = 6;
        if (pop >= 22) {
            lhW = 9;
            lhD = 6;
            lhBeds = 10;
        } else if (pop >= 14) {
            lhW = 8;
            lhD = 5;
            lhBeds = 8;
        }
        const bool verticalWater = (st.spec_.waterEdge_ == WaterEdge::East || st.spec_.waterEdge_ == WaterEdge::West);
        const int useW = verticalWater ? lhD : lhW;
        const int useD = verticalWater ? lhW : lhD;

        TvPlot lh{};
        if (tvFindPlotNear(st, rng, BuildingKind::Longhouse, useW, useD, px, py, px, py,
                           static_cast<double>(st.plazaRadius_) + 5.0, 0.35, 0.0, true, 2, margin, lhBeds, false,
                           lh)) {
            lh.deckZ_ = lh.inFloodZone_ ? 1.50 : 1.15;
            tvReservePlot(st, lh, TvOcc::Building);
            st.plots_.push_back(lh);
            bedsPlanned += lhBeds;
        }
    }

    // 3. Work Yard Compound: WorkYard open ground + CookShelter(s) + Granary(s) + Workshop clustered together
    double workAnchorX = px + ((st.spec_.waterEdge_ == WaterEdge::East) ? -8.0 : 8.0);
    double workAnchorY = py + ((st.spec_.waterEdge_ == WaterEdge::North) ? -5.0 : 5.0);
    workAnchorX = tvClampDouble(workAnchorX, static_cast<double>(st.dryMinX_ + margin + 3),
                                static_cast<double>(st.dryMaxX_ - margin - 4));
    workAnchorY = tvClampDouble(workAnchorY, static_cast<double>(st.dryMinY_ + margin + 3),
                                static_cast<double>(st.dryMaxY_ - margin - 4));

    // Cook Shelter(s) near plaza / work yard edge
    const int cookCount = (pop >= 20) ? 2 : 1;
    for (int ci = 0; ci < cookCount; ++ci) {
        TvPlot cook{};
        const double ax = (ci == 0) ? workAnchorX : (px - (workAnchorX - px) * 0.8);
        const double ay = (ci == 0) ? workAnchorY : py;
        if (tvFindPlotNear(st, rng, BuildingKind::CookShelter, 4, 4, ax, ay, px, py,
                           3.5, 0.0, 0.05, true, 2, margin, 0, false, cook)) {
            cook.deckZ_ = 0.0;
            tvReservePlot(st, cook, TvOcc::Building);
            st.plots_.push_back(cook);
            if (ci == 0) {
                workAnchorX = static_cast<double>(cook.ox_) + 2.0;
                workAnchorY = static_cast<double>(cook.oy_) + 2.0;
            }
        }
    }

    // Open beaten-earth WorkYard right next to CookShelter / Granary (drying racks, mortar, wood stacks)
    {
        TvPlot wy{};
        if (tvFindPlotNear(st, rng, BuildingKind::WorkYard, 4, 4, workAnchorX, workAnchorY, workAnchorX, workAnchorY,
                           4.5, 0.05, 0.0, true, 1, margin, 0, false, wy)) {
            wy.deckZ_ = 0.0;
            tvReservePlot(st, wy, TvOcc::WorkYard);
            st.plots_.push_back(wy);
            workAnchorX = static_cast<double>(wy.ox_) + 2.0;
            workAnchorY = static_cast<double>(wy.oy_) + 2.0;
        }
    }

    // Granary(s) beside WorkYard (tall stilts + rat guards + miniature saddle roof)
    const int granCount = (pop >= 22) ? 2 : 1;
    for (int gi = 0; gi < granCount; ++gi) {
        TvPlot gran{};
        if (tvFindPlotNear(st, rng, BuildingKind::Granary, 3, 4, workAnchorX, workAnchorY, workAnchorX, workAnchorY,
                           5.0 + static_cast<double>(gi) * 3.5, 0.12, 0.0, true, 2, margin, 0, true, gran)) {
            gran.deckZ_ = 1.55;
            tvReservePlot(st, gran, TvOcc::Building);
            st.plots_.push_back(gran);
        }
    }

    // Workshop beside WorkYard
    {
        TvPlot ws{};
        if (tvFindPlotNear(st, rng, BuildingKind::Workshop, 4, 5, workAnchorX, workAnchorY, workAnchorX, workAnchorY,
                           5.5, 0.0, 0.05, true, 2, margin, 0, true, ws)) {
            ws.deckZ_ = ws.inFloodZone_ ? 1.25 : 0.0;
            tvReservePlot(st, ws, TvOcc::Building);
            st.plots_.push_back(ws);
        }
    }

    // 4. Headman's House (larger 6x5 or 5x5 family house on taller stilts, carved front posts & door)
    {
        TvPlot head{};
        const int hw = (rng.below(2) == 0) ? 6 : 5;
        const int hd = 5;
        if (tvFindPlotNear(st, rng, BuildingKind::FamilyHut, hw, hd, px, py, px, py,
                           static_cast<double>(st.plazaRadius_) + 6.5, 0.15, 0.0, true, 2, margin, 4, false, head)) {
            head.deckZ_ = head.inFloodZone_ ? 1.65 : 1.40;
            head.isHeadman_ = true;
            tvReservePlot(st, head, TvOcc::Building);
            st.plots_.push_back(head);
            bedsPlanned += head.targetBeds_;
        }
    }

    // 5. Shaman Hut (raised hut with carved posts & resonance altar on a quiet flank)
    {
        TvPlot sh{};
        if (tvFindPlotNear(st, rng, BuildingKind::ShamanHut, 4, 4, px, py, px, py,
                           static_cast<double>(st.plazaRadius_) + 9.5, -0.05, 0.12, true, 2, margin, 1, true, sh)) {
            sh.deckZ_ = sh.inFloodZone_ ? 1.55 : 1.25;
            tvReservePlot(st, sh, TvOcc::Building);
            st.plots_.push_back(sh);
            bedsPlanned += 1;
        }
    }

    // 6. Kin Groups along Secondary Branching Paths (2 to 4 clusters sharing small yards)
    // Spread kin yard anchors across the site (scaled to dryW/dryD so 56x56 looks genuinely full!)
    const int desiredKinGroups = (pop >= 24 || dryW >= 50) ? 4 : (pop >= 14 ? 3 : 2);
    const double reachX = static_cast<double>(dryW) * 0.27;
    const double reachY = static_cast<double>(dryD) * 0.27;
    const double angleOffset = static_cast<double>(rng.range(0.0f, 1.4f));

    for (int ki = 0; ki < desiredKinGroups; ++ki) {
        const double ang = angleOffset + static_cast<double>(ki) * (2.0 * kTvPi / static_cast<double>(desiredKinGroups));
        const int kcx = tvClampInt(static_cast<int>(std::round(px + std::cos(ang) * reachX)),
                                   st.dryMinX_ + margin + 5, st.dryMaxX_ - margin - 6);
        const int kcy = tvClampInt(static_cast<int>(std::round(py + std::sin(ang) * reachY)),
                                   st.dryMinY_ + margin + 5, st.dryMaxY_ - margin - 6);
        st.kinYards_.push_back(TvKinYard{kcx, kcy, 0});
    }

    // Populate Kin Groups with 2-4 huts each (varied footprints, varied heights, staggered setbacks, all 4 yaws)
    const int targetTotalBeds = pop + 3;
    const float mudChance = (st.spec_.clan_ == ClanKind::Savage)   ? 0.44f
                            : (st.spec_.clan_ == ClanKind::Fierce) ? 0.28f
                                                                   : 0.16f;
    static constexpr double kStiltHeights[4] = {0.85, 1.05, 1.25, 1.45};

    int kinCursor = 0;
    for (int hi = 0; hi < 28 && bedsPlanned < targetTotalBeds; ++hi) {
        TvKinYard& ky = st.kinYards_[static_cast<std::size_t>(kinCursor % static_cast<int>(st.kinYards_.size()))];
        ++kinCursor;

        const bool tryMud = (rng.unit() < mudChance);
        // Varied hut sizes: 4x4, 5x4, 4x5, 5x5
        const int sizeRoll = static_cast<int>(rng.below(4));
        int hw = 4;
        int hd = 4;
        int hutBeds = 2;
        if (sizeRoll == 1) {
            hw = 5;
            hd = 4;
            hutBeds = 3;
        } else if (sizeRoll == 2) {
            hw = 4;
            hd = 5;
            hutBeds = 3;
        } else if (sizeRoll == 3 && pop >= 16) {
            hw = 5;
            hd = 5;
            hutBeds = 3;
        }

        const double kax = static_cast<double>(ky.cx_);
        const double kay = static_cast<double>(ky.cy_);
        // Staggered setback from kin yard centre (3.2 to 6.8 m)
        const double idealR = 3.2 + static_cast<double>(ky.hutCount_) * 1.1 + static_cast<double>(rng.range(0.0f, 1.4f));
        TvPlot hut{};
        bool placed = false;

        if (tryMud) {
            placed = tvFindPlotNear(st, rng, BuildingKind::MudHut, hw, hd, kax, kay, kax, kay, idealR,
                                    0.06, 0.0, false, 2, margin, hutBeds, true, hut);
            if (placed) {
                hut.deckZ_ = 0.0;
            }
        }
        if (!placed) {
            placed = tvFindPlotNear(st, rng, BuildingKind::FamilyHut, hw, hd, kax, kay, kax, kay, idealR,
                                    0.0, 0.02, true, 2, margin, hutBeds, true, hut);
            if (placed) {
                const double baseStilt = kStiltHeights[static_cast<std::size_t>(rng.below(4))];
                hut.deckZ_ = hut.inFloodZone_ ? std::max(1.45, baseStilt + 0.25) : baseStilt;
            }
        }
        if (!placed) {
            // Fallback compact 4x4 anywhere in dry site (tighter border margin if site is small/crowded)
            placed = tvFindPlotNear(st, rng, BuildingKind::FamilyHut, 4, 4, px, py, px, py,
                                    static_cast<double>(st.plazaRadius_) + 7.5, 0.0, 0.0, true, 1,
                                    std::max(2, margin - 2), 2, true, hut);
            if (placed) {
                hut.deckZ_ = hut.inFloodZone_ ? 1.50 : kStiltHeights[static_cast<std::size_t>(rng.below(4))];
            }
        }
        if (!placed) {
            break;
        }
        tvReservePlot(st, hut, TvOcc::Building);
        st.plots_.push_back(hut);
        bedsPlanned += hut.targetBeds_;
        ++ky.hutCount_;
    }

    // 7. Animal Pen (fenced paddock with mud floor & thatch lean-to near WorkYard / village edge)
    const int penCount = (dryW >= 50 && pop >= 24) ? 2 : 1;
    for (int pi = 0; pi < penCount; ++pi) {
        TvPlot pen{};
        const double penAx = (pi == 0) ? workAnchorX : px;
        const double penAy = (pi == 0) ? workAnchorY : py;
        if (tvFindPlotNear(st, rng, BuildingKind::AnimalPen, 5, 4, penAx, penAy, px, py,
                           7.0 + static_cast<double>(pi) * 5.0, 0.22, 0.0, false, 1, margin, 0, true, pen)) {
            pen.deckZ_ = 0.0;
            tvReservePlot(st, pen, TvOcc::Building);
            st.plots_.push_back(pen);
        }
    }

    // 8. WatchTowers (placed right at the perimeter of the built area so they guard the tight palisade)
    const int towerCount = (st.spec_.clan_ == ClanKind::Savage)   ? 3
                           : (st.spec_.clan_ == ClanKind::Fierce) ? ((dryW >= 50) ? 3 : 2)
                                                                  : (pop >= 20 ? 1 : 0);
    // Compute preliminary built bounding box to place WatchTowers on its perimeter
    int bMinX = st.plazaX_ - st.plazaRadius_;
    int bMaxX = st.plazaX_ + st.plazaRadius_;
    int bMinY = st.plazaY_ - st.plazaRadius_;
    int bMaxY = st.plazaY_ + st.plazaRadius_;
    for (std::size_t pi = 0; pi < st.plots_.size(); ++pi) {
        const TvPlot& pl = st.plots_[pi];
        if (pl.kind_ == BuildingKind::CanoeLanding || pl.isOverWater_) {
            continue;
        }
        bMinX = std::min(bMinX, pl.ox_);
        bMaxX = std::max(bMaxX, pl.ox_ + pl.w_ - 1);
        bMinY = std::min(bMinY, pl.oy_);
        bMaxY = std::max(bMaxY, pl.oy_ + pl.d_ - 1);
    }

    for (int ti = 0; ti < towerCount; ++ti) {
        TvPlot tw{};
        // Aim towers toward opposite corners of the built village perimeter
        const double targetX = (ti % 2 == 0) ? static_cast<double>(bMaxX) : static_cast<double>(bMinX);
        const double targetY = (ti < 2) ? static_cast<double>(bMinY) : static_cast<double>(bMaxY);
        if (tvFindPlotNear(st, rng, BuildingKind::WatchTower, 3, 3, targetX, targetY, px, py,
                           2.5, 0.05, (ti == 0 && st.spec_.waterEdge_ != WaterEdge::None) ? 0.15 : 0.0, true, 1,
                           margin, 0, false, tw)) {
            tw.deckZ_ = 3.0;
            tvReservePlot(st, tw, TvOcc::Building);
            st.plots_.push_back(tw);
            bMinX = std::min(bMinX, tw.ox_);
            bMaxX = std::max(bMaxX, tw.ox_ + tw.w_ - 1);
            bMinY = std::min(bMinY, tw.oy_);
            bMaxY = std::max(bMaxY, tw.oy_ + tw.d_ - 1);
        }
    }

    // 9. Compute TIGHT Palisade Bounding Box hugging the built village + compact work yard (2-3 m out)
    if (hasPalisade) {
        const int palPad = (st.spec_.clan_ == ClanKind::Savage) ? 2 : 3;
        st.palMinX_ = tvClampInt(bMinX - palPad, st.dryMinX_ + 2, st.plazaX_ - st.plazaRadius_ - 1);
        st.palMaxX_ = tvClampInt(bMaxX + palPad, st.plazaX_ + st.plazaRadius_ + 1, st.dryMaxX_ - 3);
        st.palMinY_ = tvClampInt(bMinY - palPad, st.dryMinY_ + 2, st.plazaY_ - st.plazaRadius_ - 1);
        st.palMaxY_ = tvClampInt(bMaxY + palPad, st.plazaY_ + st.plazaRadius_ + 1, st.dryMaxY_ - 3);
        st.hasPalBounds_ = true;

        // Reserve the palisade perimeter ring temporarily so outer Gardens never clip across the wall
        const bool skipN = (st.spec_.waterEdge_ == WaterEdge::North);
        const bool skipS = (st.spec_.waterEdge_ == WaterEdge::South);
        const bool skipE = (st.spec_.waterEdge_ == WaterEdge::East);
        const bool skipW = (st.spec_.waterEdge_ == WaterEdge::West);
        auto markPalCell = [&](int pxCell, int pyCell) {
            if (tvInSite(st, pxCell, pyCell) &&
                st.occ_[static_cast<std::size_t>(tvCellIdx(st, pxCell, pyCell))] == TvOcc::Empty) {
                st.occ_[static_cast<std::size_t>(tvCellIdx(st, pxCell, pyCell))] = TvOcc::Palisade;
            }
        };
        if (!skipS) {
            for (int pxCell = st.palMinX_; pxCell <= st.palMaxX_; ++pxCell) {
                markPalCell(pxCell, st.palMinY_);
            }
        }
        if (!skipN) {
            for (int pxCell = st.palMinX_; pxCell <= st.palMaxX_; ++pxCell) {
                markPalCell(pxCell, st.palMaxY_);
            }
        }
        if (!skipW) {
            for (int pyCell = st.palMinY_ + 1; pyCell < st.palMaxY_; ++pyCell) {
                markPalCell(st.palMinX_, pyCell);
            }
        }
        if (!skipE) {
            for (int pyCell = st.palMinY_ + 1; pyCell < st.palMaxY_; ++pyCell) {
                markPalCell(st.palMaxX_, pyCell);
            }
        }
    }

    // 10. Gardens with visible rows of crops on the open inland side
    //     (for fortified clans, placed cleanly outside the tight palisade on the open side, or in free yards)
    const int gardenCount = (dryW >= 50) ? ((st.spec_.clan_ == ClanKind::Savage) ? 3 : 5)
                            : (st.spec_.clan_ == ClanKind::Gentle) ? 4
                            : (st.spec_.clan_ == ClanKind::Fierce) ? 3
                                                                   : 2;
    const int gardenMargin = 1;
    for (int gi = 0; gi < gardenCount; ++gi) {
        const int gw = (st.spec_.clan_ == ClanKind::Gentle || (gi % 2 == 0)) ? 6 : 5;
        const int gd = 4;
        const double idealDist = hasPalisade ? (static_cast<double>(std::max(bMaxX - bMinX, bMaxY - bMinY)) * 0.5 + 6.0)
                                             : (static_cast<double>(st.plazaRadius_) + 11.5);
        TvPlot garden{};
        if (tvFindPlotNear(st, rng, BuildingKind::Garden, gw, gd, px, py, px, py, idealDist,
                           0.65, 0.0, false, 1, gardenMargin, 0, true, garden)) {
            garden.deckZ_ = 0.0;
            tvReservePlot(st, garden, TvOcc::Garden);
            st.plots_.push_back(garden);
        }
    }

    // Release temporary palisade reservation so Pass 3 BFS paths can cross freely into gates!
    if (st.hasPalBounds_) {
        for (std::size_t idx = 0; idx < st.occ_.size(); ++idx) {
            if (st.occ_[idx] == TvOcc::Palisade) {
                st.occ_[idx] = TvOcc::Empty;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Pass 3: Swept-Earth Paths & Guaranteed BFS Reachability
// ---------------------------------------------------------------------------

void tvCarvePathBFS(TvSiteState& st, int startX, int startY, int goalX, int goalY, bool isMainSpine) {
    if (!tvInSite(st, startX, startY) || !tvInSite(st, goalX, goalY)) {
        return;
    }
    const int total = st.siteW_ * st.siteD_;
    std::vector<int> parent(static_cast<std::size_t>(total), -1);
    std::vector<uint8_t> visited(static_cast<std::size_t>(total), 0);
    std::queue<int> q;

    const int startIdx = tvCellIdx(st, startX, startY);
    const int goalIdx = tvCellIdx(st, goalX, goalY);
    visited[static_cast<std::size_t>(startIdx)] = 1;
    q.push(startIdx);

    static constexpr int kDx[4] = {1, -1, 0, 0};
    static constexpr int kDy[4] = {0, 0, 1, -1};

    bool reached = false;
    while (!q.empty()) {
        const int cur = q.front();
        q.pop();
        if (cur == goalIdx) {
            reached = true;
            break;
        }
        const int cx = cur % st.siteW_;
        const int cy = cur / st.siteW_;

        for (int dir = 0; dir < 4; ++dir) {
            const int nx = cx + kDx[dir];
            const int ny = cy + kDy[dir];
            if (!tvInSite(st, nx, ny)) {
                continue;
            }
            const int nIdx = tvCellIdx(st, nx, ny);
            if (visited[static_cast<std::size_t>(nIdx)] != 0) {
                continue;
            }
            const TvOcc occ = st.occ_[static_cast<std::size_t>(nIdx)];
            const bool isTarget = (nIdx == goalIdx);
            const bool traversable =
                isTarget || occ == TvOcc::Empty || occ == TvOcc::Plaza || occ == TvOcc::Path ||
                occ == TvOcc::DoorApproach || occ == TvOcc::KinYard || occ == TvOcc::WorkYard;
            if (!traversable) {
                continue;
            }
            if (nx == st.firePitX_ && ny == st.firePitY_) {
                continue;
            }
            visited[static_cast<std::size_t>(nIdx)] = 1;
            parent[static_cast<std::size_t>(nIdx)] = cur;
            q.push(nIdx);
        }
    }

    if (!reached) {
        return;
    }
    int cur = goalIdx;
    while (cur != -1 && cur != startIdx) {
        const TvOcc occ = st.occ_[static_cast<std::size_t>(cur)];
        if (occ == TvOcc::Empty || occ == TvOcc::KinYard) {
            st.occ_[static_cast<std::size_t>(cur)] = TvOcc::Path;
            st.pathCells_.push_back(std::make_pair(cur % st.siteW_, cur / st.siteW_));
        }
        if (isMainSpine) {
            st.pathMain_[static_cast<std::size_t>(cur)] = 1;
        }
        cur = parent[static_cast<std::size_t>(cur)];
    }
}

void tvPassPaths(TvSiteState& st) {
    colony::Rng rng(colony::splitMix64(st.spec_.seed_ ^ kTvSaltPaths), 3);
    (void)rng.next();

    // 1. Main palisade gate on the tight palisade perimeter (main landward approach side)
    if (st.hasPalBounds_) {
        if (st.mainApproachSide_ == 0 || st.mainApproachSide_ == 2) {
            const int gy = (st.mainApproachSide_ == 0) ? st.palMinY_ : st.palMaxY_;
            int bestGx = tvClampInt(st.plazaX_, st.palMinX_ + 2, st.palMaxX_ - 2);
            for (int off = 0; off <= 6; ++off) {
                const int c1 = tvClampInt(bestGx + off, st.palMinX_ + 2, st.palMaxX_ - 2);
                const int c2 = tvClampInt(bestGx - off, st.palMinX_ + 2, st.palMaxX_ - 2);
                if (st.occ_[static_cast<std::size_t>(tvCellIdx(st, c1, gy))] == TvOcc::Empty) {
                    bestGx = c1;
                    break;
                }
                if (st.occ_[static_cast<std::size_t>(tvCellIdx(st, c2, gy))] == TvOcc::Empty) {
                    bestGx = c2;
                    break;
                }
            }
            st.gateX_ = bestGx;
            st.gateY_ = gy;
        } else {
            const int gx = (st.mainApproachSide_ == 1) ? st.palMaxX_ : st.palMinX_;
            int bestGy = tvClampInt(st.plazaY_, st.palMinY_ + 2, st.palMaxY_ - 2);
            for (int off = 0; off <= 6; ++off) {
                const int c1 = tvClampInt(bestGy + off, st.palMinY_ + 2, st.palMaxY_ - 2);
                const int c2 = tvClampInt(bestGy - off, st.palMinY_ + 2, st.palMaxY_ - 2);
                if (st.occ_[static_cast<std::size_t>(tvCellIdx(st, gx, c1))] == TvOcc::Empty) {
                    bestGy = c1;
                    break;
                }
                if (st.occ_[static_cast<std::size_t>(tvCellIdx(st, gx, c2))] == TvOcc::Empty) {
                    bestGy = c2;
                    break;
                }
            }
            st.gateX_ = gx;
            st.gateY_ = bestGy;
        }
        tvCarvePathBFS(st, st.traderX_, st.traderY_, st.gateX_, st.gateY_, true);

        // Extend main village trail 4 m outside the main gate toward the approach edge
        int outerX = st.gateX_;
        int outerY = st.gateY_;
        if (st.mainApproachSide_ == 0) {
            outerY = std::max(st.dryMinY_ + 1, st.gateY_ - 4);
        } else if (st.mainApproachSide_ == 2) {
            outerY = std::min(st.dryMaxY_ - 2, st.gateY_ + 4);
        } else if (st.mainApproachSide_ == 1) {
            outerX = std::min(st.dryMaxX_ - 2, st.gateX_ + 4);
        } else {
            outerX = std::max(st.dryMinX_ + 1, st.gateX_ - 4);
        }
        tvCarvePathBFS(st, st.gateX_, st.gateY_, outerX, outerY, true);
    }

    // 2. Secondary branch spines from Plaza to each populated Kin Yard centre
    for (std::size_t ki = 0; ki < st.kinYards_.size(); ++ki) {
        const TvKinYard& ky = st.kinYards_[ki];
        if (ky.hutCount_ > 0 && tvInSite(st, ky.cx_, ky.cy_) &&
            st.occ_[static_cast<std::size_t>(tvCellIdx(st, ky.cx_, ky.cy_))] != TvOcc::Building) {
            tvCarvePathBFS(st, st.traderX_, st.traderY_, ky.cx_, ky.cy_, true);
        }
    }

    // 3. Connect every building door, landing, work yard, animal pen, and garden to the path network
    for (std::size_t pi = 0; pi < st.plots_.size(); ++pi) {
        const TvPlot& plot = st.plots_[pi];
        if (plot.approachX_ >= 0 && plot.approachY_ >= 0) {
            const bool isMain = (plot.kind_ == BuildingKind::CanoeLanding ||
                                 plot.kind_ == BuildingKind::Longhouse ||
                                 plot.kind_ == BuildingKind::WorkYard);
            tvCarvePathBFS(st, st.traderX_, st.traderY_, plot.approachX_, plot.approachY_, isMain);
        }
    }
}

// ---------------------------------------------------------------------------
// Pass 4: Building Piece-by-Piece Assembly
// ---------------------------------------------------------------------------

int tvNearestCorner(int lx, int ly, int w, int d) {
    const bool east = (lx * 2 >= w - 1);
    const bool north = (ly * 2 >= d - 1);
    if (!north && !east) {
        return 0;
    }
    if (!north && east) {
        return 1;
    }
    if (north && east) {
        return 2;
    }
    return 3;
}

// Helper: emit a hip roof with steep tropical pitch + mandatory bound thatch RidgeCap
int tvEmitSteepHipRoof(TvSiteState& st, Building& bldg, double centreX, double centreY, double roofZ,
                       double spanX, double spanY, double roofH, int level,
                       int sup0, int sup1, int sup2, int sup3) {
    const int rIdx = tvEmitPiece(st, bldg, Part::RoofHip, 0, Layer::Roof, level, centreX, centreY, roofZ, 0,
                                 Vec3{spanX, spanY, roofH}, sup0, sup1, sup2, sup3);
    if (rIdx >= 0) {
        const bool alongX = (spanX >= spanY);
        const int ridgeYaw = alongX ? 0 : 90;
        const double ridgeLen = std::max(0.85, std::fabs(spanX - spanY) + 0.75);
        tvEmitPiece(st, bldg, Part::RidgeCap, 0, Layer::Roof, level, centreX, centreY, roofZ + roofH - 0.18,
                    ridgeYaw, Vec3{ridgeLen, 0.34, 0.30}, rIdx);
    }
    return rIdx;
}

// Build a stilt or ground enclosed hut / longhouse / granary / shaman hut (including over-water stilt huts).
Building tvAssembleEnclosedBuilding(TvSiteState& st, const TvPlot& plot, colony::Rng& rng) {
    Building bldg{};
    bldg.seed_ = plot.seed_;
    bldg.kind_ = plot.kind_;
    bldg.originX_ = static_cast<double>(plot.ox_);
    bldg.originY_ = static_cast<double>(plot.oy_);
    bldg.width_ = static_cast<double>(plot.w_);
    bldg.depth_ = static_cast<double>(plot.d_);
    bldg.deckZ_ = plot.deckZ_;
    bldg.doorApproachX_ = plot.approachX_;
    bldg.doorApproachY_ = plot.approachY_;

    const double baseGround = plot.isOverWater_
                                  ? 0.0
                                  : tvGroundZ(st, bldg.originX_ + bldg.width_ * 0.5, bldg.originY_ + bldg.depth_ * 0.5);
    const double deckTopZ = (plot.deckZ_ > 0.01) ? (baseGround + plot.deckZ_) : baseGround;
    const bool hasStilts = (plot.deckZ_ > 0.25);

    const bool isLonghouse = (plot.kind_ == BuildingKind::Longhouse);
    const bool isGranary = (plot.kind_ == BuildingKind::Granary);
    const bool isMudHut = (plot.kind_ == BuildingKind::MudHut);
    const bool isShaman = (plot.kind_ == BuildingKind::ShamanHut);
    const bool isPrestigious = (isLonghouse || isShaman || plot.isHeadman_);

    // Choose wall material style
    Part wallPart = Part::WallBamboo;
    uint8_t wallVar = static_cast<uint8_t>(rng.below(2));
    if (isMudHut) {
        wallPart = Part::WallMud;
    } else if (isLonghouse) {
        wallPart = (st.spec_.clan_ == ClanKind::Gentle && rng.unit() < 0.35f) ? Part::WallBamboo : Part::WallTimber;
    } else if (isShaman) {
        wallPart = (rng.unit() < 0.55f) ? Part::WallTimber : Part::WallMat;
    } else if (isGranary) {
        wallPart = Part::WallBamboo;
    } else if (plot.isHeadman_) {
        wallPart = (rng.unit() < 0.60f) ? Part::WallTimber : Part::WallBamboo;
    } else {
        const float r = rng.unit();
        if (r < 0.45f) {
            wallPart = Part::WallBamboo;
        } else if (r < 0.84f) {
            wallPart = Part::WallMat;
        } else {
            wallPart = Part::WallTimber;
        }
    }

    const uint8_t postVar = (isPrestigious || isGranary || plot.isOverWater_ || st.spec_.clan_ == ClanKind::Savage) ? 0 : 1;
    const uint8_t deckVar = (isPrestigious || isGranary || plot.isOverWater_) ? 1 : 0;
    const double wallH = isGranary ? 2.05 : (isLonghouse ? 2.75 : (plot.isHeadman_ ? 2.60 : 2.40));

    // Corner cell coordinates: 0=SW, 1=SE, 2=NE, 3=NW
    const std::array<int, 4> cX = {plot.ox_, plot.ox_ + plot.w_ - 1, plot.ox_ + plot.w_ - 1, plot.ox_};
    const std::array<int, 4> cY = {plot.oy_, plot.oy_, plot.oy_ + plot.d_ - 1, plot.oy_ + plot.d_ - 1};
    std::array<int, 4> stiltIdx = {-1, -1, -1, -1};

    // 1. Substructure: pilings (over water) or stilt posts, rat guards, bearer beams
    if (hasStilts) {
        const Part stiltPart = plot.isOverWater_ ? Part::Piling : Part::Post;
        for (int ci = 0; ci < 4; ++ci) {
            const double sx = static_cast<double>(cX[static_cast<std::size_t>(ci)]) + 0.5;
            const double sy = static_cast<double>(cY[static_cast<std::size_t>(ci)]) + 0.5;
            const double footZ = plot.isOverWater_ ? -1.25 : (tvGroundZ(st, sx, sy) - 0.25);
            const double postLen = std::max(0.45, deckTopZ - footZ);
            stiltIdx[static_cast<std::size_t>(ci)] =
                tvEmitPiece(st, bldg, stiltPart, postVar, Layer::Substructure, 0, sx, sy, footZ, 0,
                            Vec3{0.23, 0.23, postLen}, -1);
            if (isGranary && stiltIdx[static_cast<std::size_t>(ci)] >= 0) {
                tvEmitPiece(st, bldg, Part::RatGuard, 0, Layer::Substructure, 0, sx, sy, deckTopZ - 0.44, 0,
                            Vec3{0.62, 0.62, 0.06}, stiltIdx[static_cast<std::size_t>(ci)]);
            }
        }

        if (plot.w_ >= 5) {
            const int midX = plot.ox_ + plot.w_ / 2;
            for (int row = 0; row < 2; ++row) {
                const int syi = (row == 0) ? plot.oy_ : (plot.oy_ + plot.d_ - 1);
                const double sx = static_cast<double>(midX) + 0.5;
                const double sy = static_cast<double>(syi) + 0.5;
                const double footZ = plot.isOverWater_ ? -1.25 : (tvGroundZ(st, sx, sy) - 0.25);
                tvEmitPiece(st, bldg, stiltPart, postVar, Layer::Substructure, 0, sx, sy, footZ, 0,
                            Vec3{0.22, 0.22, std::max(0.45, deckTopZ - footZ)}, -1);
            }
        }
        if (plot.d_ >= 5) {
            const int midY = plot.oy_ + plot.d_ / 2;
            for (int col = 0; col < 2; ++col) {
                const int sxi = (col == 0) ? plot.ox_ : (plot.ox_ + plot.w_ - 1);
                const double sx = static_cast<double>(sxi) + 0.5;
                const double sy = static_cast<double>(midY) + 0.5;
                const double footZ = plot.isOverWater_ ? -1.25 : (tvGroundZ(st, sx, sy) - 0.25);
                tvEmitPiece(st, bldg, stiltPart, postVar, Layer::Substructure, 0, sx, sy, footZ, 0,
                            Vec3{0.22, 0.22, std::max(0.45, deckTopZ - footZ)}, -1);
            }
        }

        const double beamZ = deckTopZ - 0.26;
        tvEmitPiece(st, bldg, Part::Beam, 0, Layer::Substructure, 0,
                    bldg.originX_ + bldg.width_ * 0.5, static_cast<double>(plot.oy_) + 0.5, beamZ, 0,
                    Vec3{bldg.width_ - 0.6, 0.18, 0.18}, stiltIdx[0], stiltIdx[1]);
        tvEmitPiece(st, bldg, Part::Beam, 0, Layer::Substructure, 0,
                    bldg.originX_ + bldg.width_ * 0.5, static_cast<double>(plot.oy_ + plot.d_ - 1) + 0.5, beamZ, 0,
                    Vec3{bldg.width_ - 0.6, 0.18, 0.18}, stiltIdx[3], stiltIdx[2]);
    }

    // 2. Floor deck tiles (Layer::Floor)
    std::vector<int> deckIdx(static_cast<std::size_t>(plot.w_ * plot.d_), -1);
    if (hasStilts) {
        for (int ly = 0; ly < plot.d_; ++ly) {
            for (int lx = 0; lx < plot.w_; ++lx) {
                const int nc = tvNearestCorner(lx, ly, plot.w_, plot.d_);
                const double dx = static_cast<double>(plot.ox_ + lx) + 0.5;
                const double dy = static_cast<double>(plot.oy_ + ly) + 0.5;
                deckIdx[static_cast<std::size_t>(ly * plot.w_ + lx)] =
                    tvEmitPiece(st, bldg, Part::Deck, deckVar, Layer::Floor, 0, dx, dy, deckTopZ - 0.16, 0,
                                Vec3{1.0, 1.0, 0.16}, stiltIdx[static_cast<std::size_t>(nc)]);
            }
        }
    }

    // Over-water walkway deck + pilings bridging water cell (walkwayX, walkwayY) to bank steps!
    int entryAccessParent = -1;
    if (hasStilts) {
        const int entryLx = tvClampInt(plot.doorX_ - plot.ox_, 0, plot.w_ - 1);
        const int entryLy = tvClampInt(plot.doorY_ - plot.oy_, 0, plot.d_ - 1);
        entryAccessParent = deckIdx[static_cast<std::size_t>(entryLy * plot.w_ + entryLx)];
    }

    if (plot.isOverWater_ && tvInSite(st, plot.walkwayX_, plot.walkwayY_)) {
        const double wwx = static_cast<double>(plot.walkwayX_) + 0.5;
        const double wwy = static_cast<double>(plot.walkwayY_) + 0.5;
        const int walkPiling = tvEmitPiece(st, bldg, Part::Piling, 0, Layer::Substructure, 0, wwx, wwy, -1.25, 0,
                                           Vec3{0.22, 0.22, deckTopZ + 1.25}, -1);
        const int walkDeck = tvEmitPiece(st, bldg, Part::Deck, 1, Layer::Floor, 0, wwx, wwy, deckTopZ - 0.16,
                                         plot.yaw_, Vec3{1.15, 1.15, 0.16}, walkPiling, entryAccessParent);
        entryAccessParent = walkDeck;
    }

    // Entry steps or notched-log ladder on dry doorApproach cell (Layer::Floor)
    if (hasStilts && tvInSite(st, plot.approachX_, plot.approachY_)) {
        const double ax = static_cast<double>(plot.approachX_) + 0.5;
        const double ay = static_cast<double>(plot.approachY_) + 0.5;
        const double agz = tvGroundZ(st, ax, ay);
        const double rise = std::max(0.45, deckTopZ - agz);
        const bool useNotched =
            (!plot.isOverWater_) && (isGranary || plot.deckZ_ >= 1.38 || st.spec_.clan_ == ClanKind::Savage);
        const Part accessPart = useNotched ? Part::NotchedLog : Part::Steps;
        const Vec3 accessSize = useNotched ? Vec3{0.42, 1.05, rise} : Vec3{0.96, 1.05, rise};
        tvEmitPiece(st, bldg, accessPart, 0, Layer::Floor, 0, ax, ay, agz, plot.yaw_, accessSize, entryAccessParent);
    }

    // 3. Envelope walls, corners, windows, doors (Layer::Cell)
    int wallMinX = plot.ox_;
    int wallMaxX = plot.ox_ + plot.w_ - 1;
    int wallMinY = plot.oy_;
    int wallMaxY = plot.oy_ + plot.d_ - 1;
    int actualDoorX = plot.doorX_;
    int actualDoorY = plot.doorY_;
    int verandaEntryX = -1;
    int verandaEntryY = -1;

    if (isLonghouse || plot.isHeadman_) {
        verandaEntryX = plot.doorX_;
        verandaEntryY = plot.doorY_;
        if (plot.yaw_ == 0 && plot.d_ >= 5) {
            wallMinY += 1;
            actualDoorY += 1;
        } else if (plot.yaw_ == 180 && plot.d_ >= 5) {
            wallMaxY -= 1;
            actualDoorY -= 1;
        } else if (plot.yaw_ == 90 && plot.w_ >= 5) {
            wallMaxX -= 1;
            actualDoorX -= 1;
        } else if (plot.yaw_ == 270 && plot.w_ >= 5) {
            wallMinX += 1;
            actualDoorX += 1;
        }
    }

    // Four outer footprint corner columns (carved posts ONLY on Longhouse / Shaman / Headman)
    std::array<int, 4> cornerIdx = {-1, -1, -1, -1};
    const Part cornerPart = isPrestigious ? Part::PostCarved : Part::Corner;
    for (int ci = 0; ci < 4; ++ci) {
        const double cx = static_cast<double>(cX[static_cast<std::size_t>(ci)]) + 0.5;
        const double cy = static_cast<double>(cY[static_cast<std::size_t>(ci)]) + 0.5;
        const int sup = hasStilts ? stiltIdx[static_cast<std::size_t>(ci)] : -1;
        const double postThick = (cornerPart == Part::PostCarved) ? 0.28 : 0.26;
        cornerIdx[static_cast<std::size_t>(ci)] =
            tvEmitPiece(st, bldg, cornerPart, postVar, Layer::Cell, 0, cx, cy, deckTopZ, 0,
                        Vec3{postThick, postThick, wallH}, sup);
    }

    // Covered veranda front railing (leaving verandaEntry open!)
    if ((isLonghouse || plot.isHeadman_) &&
        (wallMinX != plot.ox_ || wallMaxX != plot.ox_ + plot.w_ - 1 ||
         wallMinY != plot.oy_ || wallMaxY != plot.oy_ + plot.d_ - 1)) {
        const uint8_t railVar = (st.spec_.clan_ == ClanKind::Gentle) ? 1 : 0;
        if (plot.yaw_ == 0 || plot.yaw_ == 180) {
            const int vy = (plot.yaw_ == 0) ? plot.oy_ : (plot.oy_ + plot.d_ - 1);
            for (int vx = plot.ox_ + 1; vx < plot.ox_ + plot.w_ - 1; ++vx) {
                if (vx == verandaEntryX && vy == verandaEntryY) {
                    continue;
                }
                const int lx = vx - plot.ox_;
                const int ly = vy - plot.oy_;
                const int dParent = hasStilts ? deckIdx[static_cast<std::size_t>(ly * plot.w_ + lx)] : cornerIdx[0];
                tvEmitPiece(st, bldg, Part::Railing, railVar, Layer::Cell, 0, static_cast<double>(vx) + 0.5,
                            static_cast<double>(vy) + 0.5, deckTopZ, plot.yaw_, Vec3{1.0, 0.14, 1.0}, dParent);
            }
        } else {
            const int vx = (plot.yaw_ == 270) ? plot.ox_ : (plot.ox_ + plot.w_ - 1);
            for (int vy = plot.oy_ + 1; vy < plot.oy_ + plot.d_ - 1; ++vy) {
                if (vx == verandaEntryX && vy == verandaEntryY) {
                    continue;
                }
                const int lx = vx - plot.ox_;
                const int ly = vy - plot.oy_;
                const int dParent = hasStilts ? deckIdx[static_cast<std::size_t>(ly * plot.w_ + lx)] : cornerIdx[0];
                tvEmitPiece(st, bldg, Part::Railing, railVar, Layer::Cell, 0, static_cast<double>(vx) + 0.5,
                            static_cast<double>(vy) + 0.5, deckTopZ, plot.yaw_, Vec3{1.0, 0.14, 1.0}, dParent);
            }
        }
    }

    // Perimeter wall / window / door loop around [wallMinX..wallMaxX] x [wallMinY..wallMaxY]
    // Carved door frame (Door_B) ONLY on Longhouse / ShamanHut / Headman's house
    const uint8_t doorVar = isPrestigious ? 1 : 0;
    const uint8_t winVar = isMudHut ? 1 : 0;

    for (int gy = wallMinY; gy <= wallMaxY; ++gy) {
        for (int gx = wallMinX; gx <= wallMaxX; ++gx) {
            const bool onS = (gy == wallMinY);
            const bool onN = (gy == wallMaxY);
            const bool onW = (gx == wallMinX);
            const bool onE = (gx == wallMaxX);
            if (!onS && !onN && !onW && !onE) {
                continue;
            }
            if (tvIsCellClaimed(st, gx, gy, 0)) {
                continue;
            }

            const int lx = gx - plot.ox_;
            const int ly = gy - plot.oy_;
            const int nc = tvNearestCorner(lx, ly, plot.w_, plot.d_);
            const int wallParent = cornerIdx[static_cast<std::size_t>(nc)];

            if ((onS || onN) && (onW || onE)) {
                tvEmitPiece(st, bldg, cornerPart, postVar, Layer::Cell, 0, static_cast<double>(gx) + 0.5,
                            static_cast<double>(gy) + 0.5, deckTopZ, 0, Vec3{0.26, 0.26, wallH}, wallParent);
                continue;
            }

            int wyaw = 0;
            if (onS) {
                wyaw = 0;
            } else if (onE) {
                wyaw = 90;
            } else if (onN) {
                wyaw = 180;
            } else {
                wyaw = 270;
            }

            const bool isDoorCell = (gx == actualDoorX && gy == actualDoorY);
            if (isDoorCell) {
                tvEmitPiece(st, bldg, Part::Door, doorVar, Layer::Cell, 0, static_cast<double>(gx) + 0.5,
                            static_cast<double>(gy) + 0.5, deckTopZ, wyaw, Vec3{1.0, 0.25, wallH}, wallParent);
            } else {
                const bool midWall = ((onS || onN) && (gx == (wallMinX + wallMaxX) / 2)) ||
                                     ((onE || onW) && (gy == (wallMinY + wallMaxY) / 2));
                const bool putWindow = (!isGranary) && midWall && (rng.unit() < 0.70f);
                if (putWindow) {
                    tvEmitPiece(st, bldg, Part::Window, winVar, Layer::Cell, 0, static_cast<double>(gx) + 0.5,
                                static_cast<double>(gy) + 0.5, deckTopZ, wyaw, Vec3{1.0, 0.25, wallH}, wallParent);
                } else {
                    tvEmitPiece(st, bldg, wallPart, wallVar, Layer::Cell, 0, static_cast<double>(gx) + 0.5,
                                static_cast<double>(gy) + 0.5, deckTopZ, wyaw, Vec3{1.0, 0.25, wallH}, wallParent);
                }
            }
        }
    }

    // 4. Interior furnishings (beds, altar, grain baskets)
    int insideDoorX = actualDoorX;
    int insideDoorY = actualDoorY;
    if (plot.yaw_ == 0) {
        insideDoorY += 1;
    } else if (plot.yaw_ == 180) {
        insideDoorY -= 1;
    } else if (plot.yaw_ == 90) {
        insideDoorX -= 1;
    } else {
        insideDoorX += 1;
    }

    if (isShaman) {
        const int ax = (wallMinX + wallMaxX) / 2;
        const int ay = (plot.yaw_ == 0) ? (wallMaxY - 1) : (plot.yaw_ == 180) ? (wallMinY + 1) : (wallMinY + wallMaxY) / 2;
        if (ax > wallMinX && ax < wallMaxX && ay > wallMinY && ay < wallMaxY && !(ax == insideDoorX && ay == insideDoorY)) {
            const int dParent = hasStilts ? deckIdx[static_cast<std::size_t>((ay - plot.oy_) * plot.w_ + (ax - plot.ox_))] : -1;
            tvEmitPiece(st, bldg, Part::ShrineAltar, 0, Layer::Cell, 0, static_cast<double>(ax) + 0.5,
                        static_cast<double>(ay) + 0.5, deckTopZ, plot.yaw_, Vec3{0.92, 0.72, 1.10}, dParent);
        }
    }

    if (isGranary) {
        for (int gy = wallMinY + 1; gy <= wallMaxY - 1; ++gy) {
            for (int gx = wallMinX + 1; gx <= wallMaxX - 1; ++gx) {
                if (gx == insideDoorX && gy == insideDoorY) {
                    continue;
                }
                const int dParent = hasStilts ? deckIdx[static_cast<std::size_t>((gy - plot.oy_) * plot.w_ + (gx - plot.ox_))] : -1;
                tvEmitPiece(st, bldg, Part::BasketPile, 0, Layer::Cell, 0, static_cast<double>(gx) + 0.5,
                            static_cast<double>(gy) + 0.5, deckTopZ, 0, Vec3{0.80, 0.76, 0.64}, dParent);
            }
        }
    }

    int bedsPlaced = 0;
    const uint8_t bedVar = (st.spec_.clan_ == ClanKind::Gentle && !isMudHut) ? 1 : 0;
    const Vec3 bedSize = (bedVar == 1) ? Vec3{0.88, 0.92, 0.42} : Vec3{0.86, 0.92, 0.14};

    for (int pass = 0; pass < 2 && bedsPlaced < plot.targetBeds_; ++pass) {
        for (int gy = wallMinY + 1; gy <= wallMaxY - 1 && bedsPlaced < plot.targetBeds_; ++gy) {
            for (int gx = wallMinX + 1; gx <= wallMaxX - 1 && bedsPlaced < plot.targetBeds_; ++gx) {
                if (gx == insideDoorX && gy == insideDoorY) {
                    continue;
                }
                const bool againstWall =
                    (gx == wallMinX + 1 || gx == wallMaxX - 1 || gy == wallMinY + 1 || gy == wallMaxY - 1);
                if (pass == 0 && !againstWall) {
                    continue;
                }
                if (tvIsCellClaimed(st, gx, gy, 0)) {
                    continue;
                }
                const int dParent =
                    hasStilts ? deckIdx[static_cast<std::size_t>((gy - plot.oy_) * plot.w_ + (gx - plot.ox_))] : -1;
                const int bedYaw = (gy == wallMinY + 1) ? 180 : (gy == wallMaxY - 1) ? 0 : (gx == wallMinX + 1) ? 90 : 270;
                if (tvEmitPiece(st, bldg, Part::BedMat, bedVar, Layer::Cell, 0, static_cast<double>(gx) + 0.5,
                                static_cast<double>(gy) + 0.5, deckTopZ, bedYaw, bedSize, dParent) >= 0) {
                    ++bedsPlaced;
                }
            }
        }
    }

    // 5. Steep Deep Thatch Roofs (48-56 deg pitch, low overhanging eaves, upswept saddle prows, ridge caps)
    const double roofZ = deckTopZ + wallH - 0.52;  // deep low eaves dropping well below wall top!
    const double centreX = bldg.originX_ + bldg.width_ * 0.5;
    const double centreY = bldg.originY_ + bldg.depth_ * 0.5;
    const double eaveOverhang = 1.55;  // ~0.78 m overhang per side

    const bool ridgeAlongX = (plot.w_ >= plot.d_);
    const int roofYaw = ridgeAlongX ? 0 : 90;
    const double ridgeSpan = (ridgeAlongX ? bldg.width_ : bldg.depth_) + eaveOverhang;
    const double crossSpan = (ridgeAlongX ? bldg.depth_ : bldg.width_) + eaveOverhang;

    if (isMudHut || isShaman) {
        // Steep 51-54 deg conical palm-thatch roof with deep eaves
        const double diam = std::max(bldg.width_, bldg.depth_) + 1.65;
        const double coneH = (diam * 0.5) * (isShaman ? 1.32 : 1.22);
        const int roofIdx = tvEmitPiece(st, bldg, Part::RoofCone, 0, Layer::Roof, 0, centreX, centreY, roofZ, 0,
                                        Vec3{diam, diam, coneH}, cornerIdx[0], cornerIdx[1], cornerIdx[2], cornerIdx[3]);
        if (roofIdx >= 0) {
            const uint8_t finVar = (st.spec_.clan_ == ClanKind::Gentle) ? 0 : 1;
            tvEmitPiece(st, bldg, Part::GableFinial, finVar, Layer::Roof, 0, centreX, centreY, roofZ + coneH - 0.14, 0,
                        Vec3{0.22, 0.22, 0.95}, roofIdx);
        }
    } else if (isLonghouse || isGranary) {
        // Iconic steep saddle-ridge thatch roof WITH TWO UPSWEPT TILTED GABLE END PROWS!
        const int bays = isLonghouse ? ((std::max(plot.w_, plot.d_) >= 9) ? 3 : 2) : 1;
        const double bayLen = ridgeSpan / static_cast<double>(bays);
        const double roofH = crossSpan * (isGranary ? 0.66 : 0.60);  // ~50-53 deg steep monsoon pitch
        int firstRoofIdx = -1;
        int lastRoofIdx = -1;

        for (int bi = 0; bi < bays; ++bi) {
            const double offset = -ridgeSpan * 0.5 + (static_cast<double>(bi) + 0.5) * bayLen;
            const double bx = ridgeAlongX ? (centreX + offset) : centreX;
            const double by = ridgeAlongX ? centreY : (centreY + offset);
            const int supA = (bi == 0) ? cornerIdx[0] : cornerIdx[1];
            const int supB = (bi == 0) ? cornerIdx[3] : cornerIdx[2];
            const int rIdx =
                tvEmitPiece(st, bldg, Part::RoofSaddle, 0, Layer::Roof, 0, bx, by, roofZ, roofYaw,
                            Vec3{bayLen + 0.10, crossSpan, roofH}, supA, supB, cornerIdx[0], cornerIdx[2]);
            if (bi == 0) {
                firstRoofIdx = rIdx;
            }
            lastRoofIdx = rIdx;
            if (rIdx >= 0) {
                tvEmitPiece(st, bldg, Part::RidgeCap, 0, Layer::Roof, 0, bx, by, roofZ + roofH - 0.20, roofYaw,
                            Vec3{bayLen + 0.20, 0.36, 0.34}, rIdx);
            }
        }

        // Two tilted upswept gable prow end pieces (pyramid tilted outward by -21 deg along ridge axis!)
        // Under Rz(yaw) * Rx(-21 deg), peak (0,0,prowH) leans outward by +prowH*sin(21 deg) and rises above ridge!
        if (firstRoofIdx >= 0) {
            const double prowTilt = -21.0;
            const double prowH = roofH * 1.18;
            const double prowDepth = isLonghouse ? 2.40 : 1.75;
            const double endInset = ridgeSpan * 0.5 - prowDepth * 0.36;
            const double prowZ = roofZ + 0.12;
            const double radP = std::fabs(prowTilt) * kTvPi / 180.0;
            const double peakOut = prowH * std::sin(radP);
            const double peakZ = prowZ + prowH * std::cos(radP);

            const int yawPos = ridgeAlongX ? 270 : 0;   // local +Y -> world +X (or +Y)
            const int yawNeg = ridgeAlongX ? 90 : 180;  // local +Y -> world -X (or -Y)
            const double p0x = ridgeAlongX ? (centreX - endInset) : centreX;
            const double p0y = ridgeAlongX ? centreY : (centreY - endInset);
            const double p1x = ridgeAlongX ? (centreX + endInset) : centreX;
            const double p1y = ridgeAlongX ? centreY : (centreY + endInset);

            const int end0 = tvEmitPiece(st, bldg, Part::RoofSaddle, 0, Layer::Roof, 0, p0x, p0y, prowZ, yawNeg,
                                         Vec3{crossSpan * 0.98, prowDepth, prowH}, firstRoofIdx, -1, -1, -1, true,
                                         Shape::Pyramid, prowTilt);
            const int end1 = tvEmitPiece(st, bldg, Part::RoofSaddle, 0, Layer::Roof, 0, p1x, p1y, prowZ, yawPos,
                                         Vec3{crossSpan * 0.98, prowDepth, prowH},
                                         lastRoofIdx >= 0 ? lastRoofIdx : firstRoofIdx, -1, -1, -1, true,
                                         Shape::Pyramid, prowTilt);

            // Carved gable finials perched right on the two upswept peaks!
            const uint8_t finVar = (st.spec_.clan_ == ClanKind::Gentle) ? 0 : 1;
            const double minDryX = plot.isOverWater_ ? 0.15 : (static_cast<double>(st.dryMinX_) + 0.15);
            const double maxDryX = plot.isOverWater_ ? (static_cast<double>(st.siteW_) - 0.15)
                                                     : (static_cast<double>(st.dryMaxX_) - 0.15);
            const double minDryY = plot.isOverWater_ ? 0.15 : (static_cast<double>(st.dryMinY_) + 0.15);
            const double maxDryY = plot.isOverWater_ ? (static_cast<double>(st.siteD_) - 0.15)
                                                     : (static_cast<double>(st.dryMaxY_) - 0.15);
            const double f0x = tvClampDouble(ridgeAlongX ? (p0x - peakOut) : p0x, minDryX, maxDryX);
            const double f0y = tvClampDouble(ridgeAlongX ? p0y : (p0y - peakOut), minDryY, maxDryY);
            const double f1x = tvClampDouble(ridgeAlongX ? (p1x + peakOut) : p1x, minDryX, maxDryX);
            const double f1y = tvClampDouble(ridgeAlongX ? p1y : (p1y + peakOut), minDryY, maxDryY);
            tvEmitPiece(st, bldg, Part::GableFinial, finVar, Layer::Roof, 0, f0x, f0y, peakZ - 0.18, roofYaw,
                        Vec3{0.24, 0.24, isLonghouse ? 1.20 : 0.85}, end0 >= 0 ? end0 : firstRoofIdx);
            tvEmitPiece(st, bldg, Part::GableFinial, finVar, Layer::Roof, 0, f1x, f1y, peakZ - 0.18, roofYaw,
                        Vec3{0.24, 0.24, isLonghouse ? 1.20 : 0.85}, end1 >= 0 ? end1 : firstRoofIdx);

            // Carved eave fascia board along Longhouse front eave
            if (isLonghouse) {
                const double fOff = crossSpan * 0.47;
                const double efx = ridgeAlongX ? centreX : (centreX - fOff);
                const double efy = ridgeAlongX ? (centreY - fOff) : centreY;
                tvEmitPiece(st, bldg, Part::EaveFascia, 0, Layer::Roof, 0, efx, efy, roofZ + 0.04, roofYaw,
                            Vec3{ridgeSpan - 0.2, 0.12, 0.30}, firstRoofIdx);
            }
        }
    } else {
        // FamilyHut (dry or over-water): steep 50-55 deg Gable or Hip thatch roof + mandatory RidgeCap
        const bool useGable = plot.isHeadman_ || (rng.unit() < 0.56f);
        const double pitchFactor = static_cast<double>(rng.range(0.58f, 0.68f));  // 49..54 deg!
        const double roofH = crossSpan * pitchFactor;
        int rIdx = -1;
        if (useGable) {
            const uint8_t rVar = static_cast<uint8_t>(rng.below(2));
            rIdx = tvEmitPiece(st, bldg, Part::RoofGable, rVar, Layer::Roof, 0, centreX, centreY, roofZ, roofYaw,
                               Vec3{ridgeSpan, crossSpan, roofH}, cornerIdx[0], cornerIdx[1], cornerIdx[2],
                               cornerIdx[3]);
            if (rIdx >= 0) {
                tvEmitPiece(st, bldg, Part::RidgeCap, 0, Layer::Roof, 0, centreX, centreY, roofZ + roofH - 0.18,
                            roofYaw, Vec3{ridgeSpan + 0.18, 0.34, 0.30}, rIdx);
                if (plot.isHeadman_ || st.spec_.clan_ != ClanKind::Savage || rng.unit() < 0.55f) {
                    const uint8_t finVar = (st.spec_.clan_ == ClanKind::Gentle) ? 0 : 1;
                    const double halfR = ridgeSpan * 0.48;
                    const double fx0 = ridgeAlongX ? (centreX - halfR) : centreX;
                    const double fy0 = ridgeAlongX ? centreY : (centreY - halfR);
                    const double fx1 = ridgeAlongX ? (centreX + halfR) : centreX;
                    const double fy1 = ridgeAlongX ? centreY : (centreY + halfR);
                    tvEmitPiece(st, bldg, Part::GableFinial, finVar, Layer::Roof, 0, fx0, fy0, roofZ + roofH - 0.14,
                                roofYaw, Vec3{0.20, 0.20, 0.90}, rIdx);
                    tvEmitPiece(st, bldg, Part::GableFinial, finVar, Layer::Roof, 0, fx1, fy1, roofZ + roofH - 0.14,
                                roofYaw, Vec3{0.20, 0.20, 0.90}, rIdx);
                }
            }
        } else {
            rIdx = tvEmitSteepHipRoof(st, bldg, centreX, centreY, roofZ, bldg.width_ + eaveOverhang,
                                      bldg.depth_ + eaveOverhang, roofH, 0, cornerIdx[0], cornerIdx[1],
                                      cornerIdx[2], cornerIdx[3]);
        }

        // Occasional fray-world salvaged alloy roof repair patch
        const float scrapProb =
            (st.spec_.clan_ == ClanKind::Savage) ? 0.28f : (st.spec_.clan_ == ClanKind::Fierce) ? 0.18f : 0.12f;
        if (rIdx >= 0 && rng.unit() < scrapProb) {
            tvEmitPiece(st, bldg, Part::ScrapPatch, 0, Layer::Roof, 0, centreX + 0.35, centreY - 0.35,
                        roofZ + roofH * 0.50, roofYaw, Vec3{1.15, 0.85, 0.06}, rIdx);
        }
    }

    return bldg;
}

// Build an open-sided CookShelter or half-open Workshop pavilion with steep hip roof + ridge cap.
Building tvAssemblePavilion(TvSiteState& st, const TvPlot& plot, colony::Rng& rng) {
    Building bldg{};
    bldg.seed_ = plot.seed_;
    bldg.kind_ = plot.kind_;
    bldg.originX_ = static_cast<double>(plot.ox_);
    bldg.originY_ = static_cast<double>(plot.oy_);
    bldg.width_ = static_cast<double>(plot.w_);
    bldg.depth_ = static_cast<double>(plot.d_);
    bldg.deckZ_ = 0.0;
    bldg.doorApproachX_ = plot.approachX_;
    bldg.doorApproachY_ = plot.approachY_;

    const double centreX = bldg.originX_ + bldg.width_ * 0.5;
    const double centreY = bldg.originY_ + bldg.depth_ * 0.5;
    const double gz = tvGroundZ(st, centreX, centreY);
    const double postH = 2.40;
    const uint8_t postVar = (plot.kind_ == BuildingKind::Workshop) ? 0 : 1;

    // Swept earth floor patch flush above ground
    tvEmitPiece(st, bldg, Part::GroundPatch, 0, Layer::Site, 0, centreX, centreY, gz + 0.016, 0,
                Vec3{bldg.width_ + 0.2, bldg.depth_ + 0.2, 0.02}, -1);

    const std::array<int, 4> cX = {plot.ox_, plot.ox_ + plot.w_ - 1, plot.ox_ + plot.w_ - 1, plot.ox_};
    const std::array<int, 4> cY = {plot.oy_, plot.oy_, plot.oy_ + plot.d_ - 1, plot.oy_ + plot.d_ - 1};
    std::array<int, 4> postIdx = {-1, -1, -1, -1};
    for (int ci = 0; ci < 4; ++ci) {
        const double sx = static_cast<double>(cX[static_cast<std::size_t>(ci)]) + 0.5;
        const double sy = static_cast<double>(cY[static_cast<std::size_t>(ci)]) + 0.5;
        postIdx[static_cast<std::size_t>(ci)] =
            tvEmitPiece(st, bldg, Part::Post, postVar, Layer::Cell, 0, sx, sy, gz, 0, Vec3{0.24, 0.24, postH}, -1);
    }

    if (plot.kind_ == BuildingKind::Workshop) {
        const int backYaw = (plot.yaw_ + 180) % 360;
        if (backYaw == 0 || backYaw == 180) {
            const int by = (backYaw == 0) ? plot.oy_ : (plot.oy_ + plot.d_ - 1);
            for (int bx = plot.ox_ + 1; bx < plot.ox_ + plot.w_ - 1; ++bx) {
                tvEmitPiece(st, bldg, Part::WallBamboo, 0, Layer::Cell, 0, static_cast<double>(bx) + 0.5,
                            static_cast<double>(by) + 0.5, gz, backYaw, Vec3{1.0, 0.25, postH}, postIdx[0]);
            }
        } else {
            const int bx = (backYaw == 270) ? plot.ox_ : (plot.ox_ + plot.w_ - 1);
            for (int by = plot.oy_ + 1; by < plot.oy_ + plot.d_ - 1; ++by) {
                tvEmitPiece(st, bldg, Part::WallBamboo, 0, Layer::Cell, 0, static_cast<double>(bx) + 0.5,
                            static_cast<double>(by) + 0.5, gz, backYaw, Vec3{1.0, 0.25, postH}, postIdx[0]);
            }
        }
    }

    const int midX = plot.ox_ + plot.w_ / 2;
    const int midY = plot.oy_ + plot.d_ / 2;
    if (plot.kind_ == BuildingKind::CookShelter) {
        tvEmitPiece(st, bldg, Part::Hearth, 0, Layer::Cell, 0, static_cast<double>(midX) + 0.5,
                    static_cast<double>(midY) + 0.5, gz, 0, Vec3{0.96, 0.96, 0.34}, -1);
        tvEmitPiece(st, bldg, Part::WoodStack, 0, Layer::Dressing, 0, static_cast<double>(plot.ox_ + 1) + 0.5,
                    static_cast<double>(plot.oy_ + 1) + 0.5, gz, 0, Vec3{1.05, 0.54, 0.68}, -1);
        tvEmitPiece(st, bldg, Part::WaterJar, static_cast<uint8_t>(rng.below(2)), Layer::Dressing, 0,
                    static_cast<double>(plot.ox_ + plot.w_ - 2) + 0.5, static_cast<double>(plot.oy_ + 1) + 0.5, gz, 0,
                    Vec3{0.48, 0.48, 0.66}, -1);
    } else {
        tvEmitPiece(st, bldg, Part::CraftBench, 0, Layer::Cell, 0, static_cast<double>(midX) + 0.5,
                    static_cast<double>(midY) + 0.5, gz, plot.yaw_, Vec3{1.85, 0.80, 0.84}, -1);
        tvEmitPiece(st, bldg, Part::BasketPile, 0, Layer::Dressing, 0, static_cast<double>(plot.ox_ + 1) + 0.5,
                    static_cast<double>(plot.oy_ + plot.d_ - 2) + 0.5, gz, 0, Vec3{0.80, 0.76, 0.64}, -1);
        tvEmitPiece(st, bldg, Part::WoodStack, 0, Layer::Dressing, 0, static_cast<double>(plot.ox_ + plot.w_ - 2) + 0.5,
                    static_cast<double>(plot.oy_ + 1) + 0.5, gz, 90, Vec3{1.10, 0.55, 0.70}, -1);
    }

    // Steep overhanging hip thatch roof (50 deg) + bound ridge cap
    const double spanX = bldg.width_ + 1.60;
    const double spanY = bldg.depth_ + 1.60;
    const double roofH = std::min(spanX, spanY) * 0.58;
    tvEmitSteepHipRoof(st, bldg, centreX, centreY, gz + postH - 0.48, spanX, spanY, roofH, 0,
                       postIdx[0], postIdx[1], postIdx[2], postIdx[3]);

    return bldg;
}

// Build an open beaten-earth WorkYard beside CookShelter & Granary (drying racks, mortar, wood stacks, jars).
Building tvAssembleWorkYard(TvSiteState& st, const TvPlot& plot, colony::Rng& rng) {
    Building bldg{};
    bldg.seed_ = plot.seed_;
    bldg.kind_ = BuildingKind::WorkYard;
    bldg.originX_ = static_cast<double>(plot.ox_);
    bldg.originY_ = static_cast<double>(plot.oy_);
    bldg.width_ = static_cast<double>(plot.w_);
    bldg.depth_ = static_cast<double>(plot.d_);
    bldg.deckZ_ = 0.0;
    bldg.doorApproachX_ = plot.approachX_;
    bldg.doorApproachY_ = plot.approachY_;

    const double cx = bldg.originX_ + bldg.width_ * 0.5;
    const double cy = bldg.originY_ + bldg.depth_ * 0.5;
    const double gz = tvGroundZ(st, cx, cy);

    // Soft muddy verge + swept-earth work yard pad
    tvEmitPiece(st, bldg, Part::GroundPatch, 0, Layer::Site, 0, cx, cy, gz + 0.008, 0,
                Vec3{bldg.width_ + 0.8, bldg.depth_ + 0.8, 0.02}, -1, -1, -1, -1, true, Shape::Plane, 0.0, true,
                Material::Mud);
    tvEmitPiece(st, bldg, Part::GroundPatch, 0, Layer::Site, 0, cx, cy, gz + 0.017, 0,
                Vec3{bldg.width_, bldg.depth_, 0.02}, -1);

    // Drying rack along one edge
    tvEmitPiece(st, bldg, Part::DryingRack, 0, Layer::Dressing, 0, bldg.originX_ + 1.0, bldg.originY_ + 1.0, gz, 0,
                Vec3{1.80, 0.62, 1.48}, -1);
    // Grain-pounding hardwood mortar & pestle in the yard
    tvEmitPiece(st, bldg, Part::Mortar, 0, Layer::Dressing, 0, bldg.originX_ + bldg.width_ - 1.1,
                bldg.originY_ + 1.1, gz, 0, Vec3{0.54, 0.54, 0.72}, -1);
    // Stacked firewood & grain baskets
    tvEmitPiece(st, bldg, Part::WoodStack, 0, Layer::Dressing, 0, bldg.originX_ + bldg.width_ - 1.0,
                bldg.originY_ + bldg.depth_ - 0.9, gz, 90, Vec3{1.30, 0.62, 0.76}, -1);
    tvEmitPiece(st, bldg, Part::BasketPile, 0, Layer::Dressing, 0, bldg.originX_ + 0.9,
                bldg.originY_ + bldg.depth_ - 0.9, gz, 0, Vec3{0.84, 0.80, 0.66}, -1);
    tvEmitPiece(st, bldg, Part::WaterJar, static_cast<uint8_t>(rng.below(2)), Layer::Dressing, 0,
                bldg.originX_ + 2.1, bldg.originY_ + bldg.depth_ - 0.8, gz, 0, Vec3{0.50, 0.50, 0.68}, -1);

    return bldg;
}

// Build a fenced AnimalPen paddock with muddy beaten floor, bamboo hurdle fence, water trough & thatch lean-to shade.
Building tvAssembleAnimalPen(TvSiteState& st, const TvPlot& plot) {
    Building bldg{};
    bldg.seed_ = plot.seed_;
    bldg.kind_ = BuildingKind::AnimalPen;
    bldg.originX_ = static_cast<double>(plot.ox_);
    bldg.originY_ = static_cast<double>(plot.oy_);
    bldg.width_ = static_cast<double>(plot.w_);
    bldg.depth_ = static_cast<double>(plot.d_);
    bldg.deckZ_ = 0.0;
    bldg.doorApproachX_ = plot.approachX_;
    bldg.doorApproachY_ = plot.approachY_;

    const double cx = bldg.originX_ + bldg.width_ * 0.5;
    const double cy = bldg.originY_ + bldg.depth_ * 0.5;
    const double gz = tvGroundZ(st, cx, cy);

    // Muddy trampled paddock earth
    tvEmitPiece(st, bldg, Part::GroundPatch, 0, Layer::Site, 0, cx, cy, gz + 0.015, 0,
                Vec3{bldg.width_ - 0.2, bldg.depth_ - 0.2, 0.02}, -1, -1, -1, -1, true, Shape::Plane, 0.0, true,
                Material::Mud);

    // Bamboo hurdle perimeter fence leaving entry cell open
    for (int ly = 0; ly < plot.d_; ++ly) {
        for (int lx = 0; lx < plot.w_; ++lx) {
            const int gx = plot.ox_ + lx;
            const int gy = plot.oy_ + ly;
            const bool onBorder = (lx == 0 || lx == plot.w_ - 1 || ly == 0 || ly == plot.d_ - 1);
            if (!onBorder || (gx == plot.doorX_ && gy == plot.doorY_)) {
                continue;
            }
            const int fyaw = (ly == 0) ? 0 : (ly == plot.d_ - 1) ? 180 : (lx == 0) ? 270 : 90;
            const double wx = static_cast<double>(gx) + 0.5;
            const double wy = static_cast<double>(gy) + 0.5;
            tvEmitPiece(st, bldg, Part::Fence, 0, Layer::Cell, 0, wx, wy, tvGroundZ(st, wx, wy), fyaw,
                        Vec3{0.98, 0.16, 1.10}, -1);
        }
    }

    // Small open thatch shade shelter tucked in one interior corner (Dressing posts + RoofHip)
    const double sx = bldg.originX_ + 1.5;
    const double sy = bldg.originY_ + bldg.depth_ - 1.5;
    const int p0 = tvEmitPiece(st, bldg, Part::Post, 1, Layer::Substructure, 0, sx - 0.65, sy - 0.65, gz, 0,
                               Vec3{0.16, 0.16, 1.65}, -1);
    const int p1 = tvEmitPiece(st, bldg, Part::Post, 1, Layer::Substructure, 0, sx + 0.65, sy - 0.65, gz, 0,
                               Vec3{0.16, 0.16, 1.65}, -1);
    const int p2 = tvEmitPiece(st, bldg, Part::Post, 1, Layer::Substructure, 0, sx + 0.65, sy + 0.65, gz, 0,
                               Vec3{0.16, 0.16, 1.65}, -1);
    const int p3 = tvEmitPiece(st, bldg, Part::Post, 1, Layer::Substructure, 0, sx - 0.65, sy + 0.65, gz, 0,
                               Vec3{0.16, 0.16, 1.65}, -1);
    tvEmitSteepHipRoof(st, bldg, sx, sy, gz + 1.35, 2.30, 2.10, 1.20, 0, p0, p1, p2, p3);

    // Water trough (wide clay jar) & feed baskets
    tvEmitPiece(st, bldg, Part::WaterJar, 0, Layer::Dressing, 0, bldg.originX_ + bldg.width_ - 1.4,
                bldg.originY_ + 1.4, gz, 0, Vec3{0.64, 0.64, 0.42}, -1);
    tvEmitPiece(st, bldg, Part::BasketPile, 0, Layer::Dressing, 0, bldg.originX_ + bldg.width_ - 1.4,
                bldg.originY_ + bldg.depth_ - 1.4, gz, 0, Vec3{0.78, 0.74, 0.56}, -1);

    return bldg;
}

// Build a full 3 m storey WatchTower with steep thatched roof + ridge cap.
Building tvAssembleWatchTower(TvSiteState& st, const TvPlot& plot) {
    Building bldg{};
    bldg.seed_ = plot.seed_;
    bldg.kind_ = BuildingKind::WatchTower;
    bldg.originX_ = static_cast<double>(plot.ox_);
    bldg.originY_ = static_cast<double>(plot.oy_);
    bldg.width_ = static_cast<double>(plot.w_);
    bldg.depth_ = static_cast<double>(plot.d_);
    bldg.deckZ_ = 3.0;
    bldg.doorApproachX_ = plot.approachX_;
    bldg.doorApproachY_ = plot.approachY_;

    const double centreX = bldg.originX_ + bldg.width_ * 0.5;
    const double centreY = bldg.originY_ + bldg.depth_ * 0.5;
    const double gz = tvGroundZ(st, centreX, centreY);
    const double deckTopZ = gz + 3.0;

    const std::array<int, 4> cX = {plot.ox_, plot.ox_ + plot.w_ - 1, plot.ox_ + plot.w_ - 1, plot.ox_};
    const std::array<int, 4> cY = {plot.oy_, plot.oy_, plot.oy_ + plot.d_ - 1, plot.oy_ + plot.d_ - 1};
    std::array<int, 4> basePost = {-1, -1, -1, -1};
    for (int ci = 0; ci < 4; ++ci) {
        const double sx = static_cast<double>(cX[static_cast<std::size_t>(ci)]) + 0.5;
        const double sy = static_cast<double>(cY[static_cast<std::size_t>(ci)]) + 0.5;
        basePost[static_cast<std::size_t>(ci)] =
            tvEmitPiece(st, bldg, Part::Post, 0, Layer::Cell, 0, sx, sy, gz, 0, Vec3{0.24, 0.24, 3.05}, -1);
    }

    tvEmitPiece(st, bldg, Part::Beam, 0, Layer::Substructure, 0, centreX, static_cast<double>(plot.oy_) + 0.5,
                deckTopZ - 0.26, 0, Vec3{bldg.width_ - 0.6, 0.18, 0.18}, basePost[0], basePost[1]);
    tvEmitPiece(st, bldg, Part::Beam, 0, Layer::Substructure, 0, centreX,
                static_cast<double>(plot.oy_ + plot.d_ - 1) + 0.5, deckTopZ - 0.26, 0,
                Vec3{bldg.width_ - 0.6, 0.18, 0.18}, basePost[3], basePost[2]);

    tvEmitPiece(st, bldg, Part::Ladder, 0, Layer::Floor, 0, static_cast<double>(plot.doorX_) + 0.5,
                static_cast<double>(plot.doorY_) + 0.5, gz, plot.yaw_, Vec3{0.55, 0.16, 3.0}, basePost[0]);

    std::vector<int> deckIdx(static_cast<std::size_t>(plot.w_ * plot.d_), -1);
    for (int ly = 0; ly < plot.d_; ++ly) {
        for (int lx = 0; lx < plot.w_; ++lx) {
            const int nc = tvNearestCorner(lx, ly, plot.w_, plot.d_);
            deckIdx[static_cast<std::size_t>(ly * plot.w_ + lx)] =
                tvEmitPiece(st, bldg, Part::Deck, 1, Layer::Floor, 1, static_cast<double>(plot.ox_ + lx) + 0.5,
                            static_cast<double>(plot.oy_ + ly) + 0.5, deckTopZ - 0.16, 0, Vec3{1.0, 1.0, 0.16},
                            basePost[static_cast<std::size_t>(nc)]);
        }
    }

    std::array<int, 4> topPost = {-1, -1, -1, -1};
    for (int ci = 0; ci < 4; ++ci) {
        const double sx = static_cast<double>(cX[static_cast<std::size_t>(ci)]) + 0.5;
        const double sy = static_cast<double>(cY[static_cast<std::size_t>(ci)]) + 0.5;
        topPost[static_cast<std::size_t>(ci)] =
            tvEmitPiece(st, bldg, Part::Post, 1, Layer::Cell, 1, sx, sy, deckTopZ, 0, Vec3{0.18, 0.18, 2.05},
                        basePost[static_cast<std::size_t>(ci)]);
    }

    const int midX = plot.ox_ + 1;
    const int midY = plot.oy_ + 1;
    tvEmitPiece(st, bldg, Part::Railing, 0, Layer::Cell, 1, static_cast<double>(midX) + 0.5,
                static_cast<double>(plot.oy_) + 0.5, deckTopZ, 0, Vec3{1.0, 0.14, 1.05}, deckIdx[1]);
    tvEmitPiece(st, bldg, Part::Railing, 0, Layer::Cell, 1, static_cast<double>(midX) + 0.5,
                static_cast<double>(plot.oy_ + 2) + 0.5, deckTopZ, 180, Vec3{1.0, 0.14, 1.05}, deckIdx[7]);
    tvEmitPiece(st, bldg, Part::Railing, 0, Layer::Cell, 1, static_cast<double>(plot.ox_) + 0.5,
                static_cast<double>(midY) + 0.5, deckTopZ, 270, Vec3{1.0, 0.14, 1.05}, deckIdx[3]);
    tvEmitPiece(st, bldg, Part::Railing, 0, Layer::Cell, 1, static_cast<double>(plot.ox_ + 2) + 0.5,
                static_cast<double>(midY) + 0.5, deckTopZ, 90, Vec3{1.0, 0.14, 1.05}, deckIdx[5]);

    const double span = bldg.width_ + 1.45;
    tvEmitSteepHipRoof(st, bldg, centreX, centreY, deckTopZ + 1.72, span, span, span * 0.58, 1,
                       topPost[0], topPost[1], topPost[2], topPost[3]);

    return bldg;
}

// Build a CanoeLanding timber pier extending into the water strip + moored dugout canoe + canoes pulled onto bank.
Building tvAssembleCanoeLanding(TvSiteState& st, const TvPlot& plot) {
    Building bldg{};
    bldg.seed_ = plot.seed_;
    bldg.kind_ = BuildingKind::CanoeLanding;
    bldg.originX_ = static_cast<double>(plot.ox_);
    bldg.originY_ = static_cast<double>(plot.oy_);
    bldg.width_ = static_cast<double>(plot.w_);
    bldg.depth_ = static_cast<double>(plot.d_);
    bldg.deckZ_ = 0.60;
    bldg.doorApproachX_ = plot.approachX_;
    bldg.doorApproachY_ = plot.approachY_;

    const double deckTopZ = 0.48;
    const double bedZ = -1.25;

    std::vector<int> pilingIdx;
    const bool alongY = (plot.d_ > plot.w_);
    const int span = alongY ? plot.d_ : plot.w_;
    for (int step = 0; step < span; step += 2) {
        for (int side = 0; side < 2; ++side) {
            const int gx = alongY ? (plot.ox_ + (side == 0 ? 0 : plot.w_ - 1)) : (plot.ox_ + step);
            const int gy = alongY ? (plot.oy_ + step) : (plot.oy_ + (side == 0 ? 0 : plot.d_ - 1));
            const int pIdx =
                tvEmitPiece(st, bldg, Part::Piling, 0, Layer::Substructure, 0, static_cast<double>(gx) + 0.5,
                            static_cast<double>(gy) + 0.5, bedZ, 0, Vec3{0.24, 0.24, deckTopZ - bedZ + 0.45}, -1);
            pilingIdx.push_back(pIdx);
        }
    }
    const int firstPiling = pilingIdx.empty() ? -1 : pilingIdx.front();
    const int lastPiling = pilingIdx.empty() ? -1 : pilingIdx.back();

    int endDeck = -1;
    for (int ly = 0; ly < plot.d_; ++ly) {
        for (int lx = 0; lx < plot.w_; ++lx) {
            const int gx = plot.ox_ + lx;
            const int gy = plot.oy_ + ly;
            const bool isShoreEntry = (gx == plot.doorX_ && gy == plot.doorY_);
            const int sup = (ly < plot.d_ / 2 && lx < plot.w_ / 2) ? firstPiling : lastPiling;
            if (isShoreEntry) {
                endDeck = tvEmitPiece(st, bldg, Part::PierRamp, 0, Layer::Floor, 0, static_cast<double>(gx) + 0.5,
                                      static_cast<double>(gy) + 0.5, 0.0, plot.yaw_, Vec3{1.0, 1.0, 0.48}, sup);
            } else {
                endDeck = tvEmitPiece(st, bldg, Part::Deck, 1, Layer::Floor, 0, static_cast<double>(gx) + 0.5,
                                      static_cast<double>(gy) + 0.5, deckTopZ - 0.16, 0, Vec3{1.0, 1.0, 0.16}, sup);
            }
        }
    }

    // 1. Moored dugout canoe floating alongside the waterward end of the pier
    double canoeX = bldg.originX_ + bldg.width_ * 0.5;
    double canoeY = bldg.originY_ + bldg.depth_ * 0.5;
    int canoeYaw = 0;
    if (st.spec_.waterEdge_ == WaterEdge::North) {
        canoeX = tvClampDouble(bldg.originX_ + bldg.width_ + 0.65, 1.0, static_cast<double>(st.siteW_) - 1.0);
        canoeY = static_cast<double>(st.siteD_) - 2.4;
        canoeYaw = 90;
    } else if (st.spec_.waterEdge_ == WaterEdge::South) {
        canoeX = tvClampDouble(bldg.originX_ + bldg.width_ + 0.65, 1.0, static_cast<double>(st.siteW_) - 1.0);
        canoeY = 2.4;
        canoeYaw = 90;
    } else if (st.spec_.waterEdge_ == WaterEdge::East) {
        canoeX = static_cast<double>(st.siteW_) - 2.4;
        canoeY = tvClampDouble(bldg.originY_ + bldg.depth_ + 0.65, 1.0, static_cast<double>(st.siteD_) - 1.0);
        canoeYaw = 0;
    } else {
        canoeX = 2.4;
        canoeY = tvClampDouble(bldg.originY_ + bldg.depth_ + 0.65, 1.0, static_cast<double>(st.siteD_) - 1.0);
        canoeYaw = 0;
    }
    tvEmitPiece(st, bldg, Part::Canoe, 0, Layer::Dressing, 0, canoeX, canoeY, -0.35, canoeYaw,
                Vec3{3.50, 0.82, 0.52}, -1);

    // 2. Dugout canoes pulled up onto the dry bank flanking the landing (1 on each side when clear)
    for (int side = -1; side <= 1; side += 2) {
        double bx = 0.0;
        double by = 0.0;
        int byaw = 0;
        if (st.spec_.waterEdge_ == WaterEdge::South) {
            bx = bldg.originX_ + bldg.width_ * 0.5 + static_cast<double>(side) * 3.8;
            by = static_cast<double>(kWaterStripDepth) + 1.25;
            byaw = 90;
        } else if (st.spec_.waterEdge_ == WaterEdge::North) {
            bx = bldg.originX_ + bldg.width_ * 0.5 + static_cast<double>(side) * 3.8;
            by = static_cast<double>(st.siteD_ - kWaterStripDepth) - 1.25;
            byaw = 90;
        } else if (st.spec_.waterEdge_ == WaterEdge::East) {
            bx = static_cast<double>(st.siteW_ - kWaterStripDepth) - 1.25;
            by = bldg.originY_ + bldg.depth_ * 0.5 + static_cast<double>(side) * 3.8;
            byaw = 0;
        } else {
            bx = static_cast<double>(kWaterStripDepth) + 1.25;
            by = bldg.originY_ + bldg.depth_ * 0.5 + static_cast<double>(side) * 3.8;
            byaw = 0;
        }
        const int bcx = static_cast<int>(std::floor(bx));
        const int bcy = static_cast<int>(std::floor(by));
        if (tvInSite(st, bcx, bcy) && !tvIsWaterCell(st, bcx, bcy) &&
            st.occ_[static_cast<std::size_t>(tvCellIdx(st, bcx, bcy))] == TvOcc::Empty) {
            tvEmitPiece(st, bldg, Part::Canoe, 0, Layer::Dressing, 0, bx, by, tvGroundZ(st, bx, by) + 0.02, byaw,
                        Vec3{3.30, 0.80, 0.48}, -1, -1, -1, -1, false, Shape::Box, 3.0);
        }
    }

    // Torch post on the pier corner
    const double torchX = (st.spec_.waterEdge_ == WaterEdge::East) ? (bldg.originX_ + bldg.width_ - 0.5)
                                                                   : (bldg.originX_ + 0.5);
    const double torchY = (st.spec_.waterEdge_ == WaterEdge::North) ? (bldg.originY_ + bldg.depth_ - 0.5)
                                                                    : (bldg.originY_ + 0.5);
    tvEmitPiece(st, bldg, Part::TorchPost, 0, Layer::Dressing, 0, torchX, torchY, deckTopZ, 0,
                Vec3{0.20, 0.20, 1.90}, endDeck);

    return bldg;
}

// Build a raised-bed tropical Garden with visible parallel crop rows (taro clumps, banana plants, cassava).
Building tvAssembleGarden(TvSiteState& st, const TvPlot& plot, colony::Rng& rng) {
    Building bldg{};
    bldg.seed_ = plot.seed_;
    bldg.kind_ = BuildingKind::Garden;
    bldg.originX_ = static_cast<double>(plot.ox_);
    bldg.originY_ = static_cast<double>(plot.oy_);
    bldg.width_ = static_cast<double>(plot.w_);
    bldg.depth_ = static_cast<double>(plot.d_);
    bldg.deckZ_ = 0.0;
    bldg.doorApproachX_ = plot.approachX_;
    bldg.doorApproachY_ = plot.approachY_;

    const uint8_t cropKind = static_cast<uint8_t>(rng.below(3));  // 0 taro, 1 banana, 2 cassava
    const uint8_t fenceVar = (st.spec_.clan_ == ClanKind::Gentle && rng.unit() < 0.55f) ? 1 : 0;

    // 1. Border fence / living hedge leaving entry cell open
    for (int ly = 0; ly < plot.d_; ++ly) {
        for (int lx = 0; lx < plot.w_; ++lx) {
            const int gx = plot.ox_ + lx;
            const int gy = plot.oy_ + ly;
            const bool onBorder = (lx == 0 || lx == plot.w_ - 1 || ly == 0 || ly == plot.d_ - 1);
            const bool isEntry = (gx == plot.doorX_ && gy == plot.doorY_);
            if (onBorder && !isEntry) {
                const int fyaw = (ly == 0) ? 0 : (ly == plot.d_ - 1) ? 180 : (lx == 0) ? 270 : 90;
                const double wx = static_cast<double>(gx) + 0.5;
                const double wy = static_cast<double>(gy) + 0.5;
                const Vec3 fSize = (fenceVar == 1) ? Vec3{0.96, 0.34, 1.05} : Vec3{0.96, 0.16, 0.98};
                tvEmitPiece(st, bldg, Part::Fence, fenceVar, Layer::Cell, 0, wx, wy, tvGroundZ(st, wx, wy), fyaw,
                            fSize, -1);
            }
        }
    }

    // 2. Visible parallel raised soil ridges along the longer axis of the garden interior + row crops
    const bool rowsAlongX = (plot.w_ >= plot.d_);
    const int innerMinX = plot.ox_ + 1;
    const int innerMaxX = plot.ox_ + plot.w_ - 2;
    const int innerMinY = plot.oy_ + 1;
    const int innerMaxY = plot.oy_ + plot.d_ - 2;
    const double midX = (static_cast<double>(innerMinX + innerMaxX) + 1.0) * 0.5;
    const double midY = (static_cast<double>(innerMinY + innerMaxY) + 1.0) * 0.5;

    if (rowsAlongX) {
        const double rowLen = static_cast<double>(innerMaxX - innerMinX + 1) + 0.15;
        for (int ry = innerMinY; ry <= innerMaxY; ++ry) {
            const double wy = static_cast<double>(ry) + 0.5;
            const double gz = tvGroundZ(st, midX, wy);
            // Continuous raised tilled earth bed row (with narrow furrow between rows!)
            tvEmitPiece(st, bldg, Part::GardenBed, 0, Layer::Site, 0, midX, wy, gz + 0.01, 0,
                        Vec3{rowLen, 0.68, 0.16}, -1, -1, -1, -1, true, Shape::Box, 0.0, true, Material::Mud);
            for (int rx = innerMinX; rx <= innerMaxX; ++rx) {
                const double wx = static_cast<double>(rx) + 0.5;
                const double cgz = tvGroundZ(st, wx, wy) + 0.15;
                if (cropKind == 1) {
                    tvEmitBananaPlant(st, bldg, wx, wy, cgz, 0.85, rng);
                } else if (cropKind == 0) {
                    tvEmitShrubClump(st, bldg, Part::Crop, 0, wx, wy, cgz, 0.72, rng);
                } else {
                    // Cassava woody stem + leafy top clump
                    tvEmitPiece(st, bldg, Part::Crop, 2, Layer::Dressing, 0, wx, wy, cgz,
                                static_cast<int>(rng.below(360)), Vec3{0.16, 0.16, 0.95}, -1, -1, -1, -1, true,
                                Shape::Cylinder, static_cast<double>(rng.range(-5.0f, 5.0f)));
                    tvEmitShrubClump(st, bldg, Part::Crop, 2, wx, wy, cgz + 0.58, 0.60, rng);
                }
            }
        }
    } else {
        const double rowLen = static_cast<double>(innerMaxY - innerMinY + 1) + 0.15;
        for (int rx = innerMinX; rx <= innerMaxX; ++rx) {
            const double wx = static_cast<double>(rx) + 0.5;
            const double gz = tvGroundZ(st, wx, midY);
            tvEmitPiece(st, bldg, Part::GardenBed, 0, Layer::Site, 0, wx, midY, gz + 0.01, 90,
                        Vec3{rowLen, 0.68, 0.16}, -1, -1, -1, -1, true, Shape::Box, 0.0, true, Material::Mud);
            for (int ry = innerMinY; ry <= innerMaxY; ++ry) {
                const double wy = static_cast<double>(ry) + 0.5;
                const double cgz = tvGroundZ(st, wx, wy) + 0.15;
                if (cropKind == 1) {
                    tvEmitBananaPlant(st, bldg, wx, wy, cgz, 0.85, rng);
                } else if (cropKind == 0) {
                    tvEmitShrubClump(st, bldg, Part::Crop, 0, wx, wy, cgz, 0.72, rng);
                } else {
                    tvEmitPiece(st, bldg, Part::Crop, 2, Layer::Dressing, 0, wx, wy, cgz,
                                static_cast<int>(rng.below(360)), Vec3{0.16, 0.16, 0.95}, -1, -1, -1, -1, true,
                                Shape::Cylinder, static_cast<double>(rng.range(-5.0f, 5.0f)));
                    tvEmitShrubClump(st, bldg, Part::Crop, 2, wx, wy, cgz + 0.58, 0.60, rng);
                }
            }
        }
    }

    return bldg;
}

// Build tight village-hugging Palisade + Gate(s) (for Fierce and Savage clans).
Building tvAssemblePalisade(TvSiteState& st, colony::Rng& rng) {
    Building bldg{};
    bldg.seed_ = colony::splitMix64(st.spec_.seed_ ^ 0xBA115ADEULL);
    bldg.kind_ = BuildingKind::Palisade;

    const int minX = st.palMinX_;
    const int maxX = st.palMaxX_;
    const int minY = st.palMinY_;
    const int maxY = st.palMaxY_;
    bldg.originX_ = static_cast<double>(minX);
    bldg.originY_ = static_cast<double>(minY);
    bldg.width_ = static_cast<double>(maxX - minX + 1);
    bldg.depth_ = static_cast<double>(maxY - minY + 1);

    const bool skipN = (st.spec_.waterEdge_ == WaterEdge::North);
    const bool skipS = (st.spec_.waterEdge_ == WaterEdge::South);
    const bool skipE = (st.spec_.waterEdge_ == WaterEdge::East);
    const bool skipW = (st.spec_.waterEdge_ == WaterEdge::West);

    const uint8_t palVar = (st.spec_.clan_ == ClanKind::Savage) ? 1 : 0;

    auto placeWallOrGate = [&](int gx, int gy, int yaw) {
        if (!tvInSite(st, gx, gy) || tvIsWaterCell(st, gx, gy)) {
            return;
        }
        const TvOcc occ = st.occ_[static_cast<std::size_t>(tvCellIdx(st, gx, gy))];
        if (occ == TvOcc::Building || occ == TvOcc::Landing || occ == TvOcc::Garden || occ == TvOcc::DoorApproach ||
            occ == TvOcc::WorkYard) {
            return;
        }
        const double wx = static_cast<double>(gx) + 0.5;
        const double wy = static_cast<double>(gy) + 0.5;
        const double gz = tvGroundZ(st, wx, wy);

        const bool isMainGate = (gx == st.gateX_ && gy == st.gateY_);
        const bool isGateWing = (std::abs(gx - st.gateX_) + std::abs(gy - st.gateY_) == 1);
        if (isMainGate) {
            tvEmitPiece(st, bldg, Part::Gate, 0, Layer::Cell, 0, wx, wy, gz, yaw, Vec3{1.0, 0.34, 2.80}, -1);
            return;
        }
        if (isGateWing) {
            return;
        }
        // Any secondary path (e.g. to gardens or water landing) piercing the tight palisade becomes an open Gate!
        if (occ == TvOcc::Path) {
            tvEmitPiece(st, bldg, Part::Gate, 0, Layer::Cell, 0, wx, wy, gz, yaw, Vec3{1.0, 0.32, 2.65}, -1);
            return;
        }
        const uint8_t v = (rng.unit() < 0.78f) ? palVar : static_cast<uint8_t>(1 - palVar);
        if (tvEmitPiece(st, bldg, Part::Palisade, v, Layer::Cell, 0, wx, wy, gz, yaw, Vec3{1.0, 0.25, 2.55}, -1) >=
            0) {
            st.occ_[static_cast<std::size_t>(tvCellIdx(st, gx, gy))] = TvOcc::Palisade;
        }
    };

    if (!skipS) {
        for (int gx = minX; gx <= maxX; ++gx) {
            placeWallOrGate(gx, minY, 0);
        }
    }
    if (!skipN) {
        for (int gx = minX; gx <= maxX; ++gx) {
            placeWallOrGate(gx, maxY, 180);
        }
    }
    if (!skipW) {
        for (int gy = minY + 1; gy < maxY; ++gy) {
            placeWallOrGate(minX, gy, 270);
        }
    }
    if (!skipE) {
        for (int gy = minY + 1; gy < maxY; ++gy) {
            placeWallOrGate(maxX, gy, 90);
        }
    }

    if (st.gateX_ >= 0 && st.gateY_ >= 0) {
        const double gzx = tvGroundZ(st, static_cast<double>(st.gateX_), static_cast<double>(st.gateY_));
        const bool horizGate = (st.mainApproachSide_ == 0 || st.mainApproachSide_ == 2);
        const double t1x = static_cast<double>(st.gateX_) + (horizGate ? -0.9 : 0.5);
        const double t1y = static_cast<double>(st.gateY_) + (horizGate ? 0.5 : -0.9);
        const double t2x = static_cast<double>(st.gateX_) + (horizGate ? 1.9 : 0.5);
        const double t2y = static_cast<double>(st.gateY_) + (horizGate ? 0.5 : 1.9);
        tvEmitPiece(st, bldg, Part::TorchPost, 0, Layer::Dressing, 0, t1x, t1y, gzx, 0, Vec3{0.20, 0.20, 1.95}, -1);
        tvEmitPiece(st, bldg, Part::TorchPost, 0, Layer::Dressing, 0, t2x, t2y, gzx, 0, Vec3{0.20, 0.20, 1.95}, -1);
    }

    return bldg;
}

// Emit per-building yard clutter (water jars, under-stilt firewood, cook drying racks)
void tvEmitBuildingClutter(TvSiteState& st, Building& b, colony::Rng& rng) {
    const bool isHouse = (b.kind_ == BuildingKind::FamilyHut || b.kind_ == BuildingKind::Longhouse ||
                          b.kind_ == BuildingKind::MudHut || b.kind_ == BuildingKind::ShamanHut);
    const bool isCook = (b.kind_ == BuildingKind::CookShelter);
    const bool overWater = tvIsWaterCell(st, static_cast<int>(std::floor(b.originX_ + b.width_ * 0.5)),
                                         static_cast<int>(std::floor(b.originY_ + b.depth_ * 0.5)));

    if (isHouse && !overWater) {
        const int jx = static_cast<int>(std::floor(b.originX_)) - 1;
        const int jy = static_cast<int>(std::floor(b.originY_));
        if (tvInSite(st, jx, jy) && !tvIsWaterCell(st, jx, jy) &&
            st.occ_[static_cast<std::size_t>(tvCellIdx(st, jx, jy))] == TvOcc::Empty) {
            const double wx = static_cast<double>(jx) + 0.65;
            const double wy = static_cast<double>(jy) + 0.5;
            const uint8_t jv = static_cast<uint8_t>(rng.below(2));
            const Vec3 jSize = (jv == 0) ? Vec3{0.50, 0.50, 0.66} : Vec3{0.42, 0.42, 0.76};
            tvEmitPiece(st, b, Part::WaterJar, jv, Layer::Dressing, 0, wx, wy, tvGroundZ(st, wx, wy), 0, jSize, -1);
        }
        if (b.deckZ_ >= 0.85 && rng.unit() < 0.70f) {
            const double ux = b.originX_ + b.width_ * 0.5;
            const double uy = b.originY_ + b.depth_ * 0.5;
            const double ugz = tvGroundZ(st, ux, uy);
            if (rng.unit() < 0.55f) {
                tvEmitPiece(st, b, Part::WoodStack, 0, Layer::Dressing, 0, ux, uy, ugz, 0,
                            Vec3{1.15, 0.58, 0.65}, -1);
            } else {
                tvEmitPiece(st, b, Part::BasketPile, 0, Layer::Dressing, 0, ux, uy, ugz, 0,
                            Vec3{0.80, 0.74, 0.60}, -1);
            }
        }
    }

    if (isCook) {
        const int rx = static_cast<int>(std::floor(b.originX_ + b.width_));
        const int ry = static_cast<int>(std::floor(b.originY_ + 1.0));
        if (tvInSite(st, rx, ry) && !tvIsWaterCell(st, rx, ry) &&
            st.occ_[static_cast<std::size_t>(tvCellIdx(st, rx, ry))] == TvOcc::Empty) {
            const double wx = static_cast<double>(rx) + 0.5;
            const double wy = static_cast<double>(ry) + 0.5;
            tvEmitPiece(st, b, Part::DryingRack, 0, Layer::Dressing, 0, wx, wy, tvGroundZ(st, wx, wy), 90,
                        Vec3{1.70, 0.62, 1.45}, -1);
        }
    }
}

// Emit continuous straight-run swept-earth path strips (each run = 1 soft margin strip + 1 main swept-earth strip)
// plus shared beaten-earth kin-yard ground patches!
Building tvBuildContinuousPaths(TvSiteState& st) {
    Building paths{};
    paths.seed_ = colony::splitMix64(st.spec_.seed_ ^ 0x50415448ULL);
    paths.kind_ = BuildingKind::Paths;
    paths.originX_ = static_cast<double>(st.dryMinX_);
    paths.originY_ = static_cast<double>(st.dryMinY_);
    paths.width_ = static_cast<double>(st.dryMaxX_ - st.dryMinX_);
    paths.depth_ = static_cast<double>(st.dryMaxY_ - st.dryMinY_);

    const int sw = st.siteW_;
    const int sd = st.siteD_;
    std::vector<uint8_t> isPath(static_cast<std::size_t>(sw * sd), 0);
    for (int gy = 0; gy < sd; ++gy) {
        for (int gx = 0; gx < sw; ++gx) {
            const TvOcc o = st.occ_[static_cast<std::size_t>(gy * sw + gx)];
            if ((o == TvOcc::Path || o == TvOcc::DoorApproach) && !tvIsWaterCell(st, gx, gy)) {
                isPath[static_cast<std::size_t>(gy * sw + gx)] = 1;
            }
        }
    }

    auto emitRun = [&](double cx, double cy, double len, double width, int yaw) {
        const double gz = tvGroundZ(st, cx, cy);
        // Softer, wider verge margin strip (TV_Mud with dusty earth-verge tint)
        tvEmitPiece(st, paths, Part::GroundPatch, 0, Layer::Site, 0, cx, cy, gz + 0.007, yaw,
                    Vec3{len + 0.55, width + 0.65, 0.02}, -1, -1, -1, -1, true, Shape::Plane, 0.0, true,
                    Material::Mud);
        // Continuous swept-earth main path strip (Ground)
        tvEmitPiece(st, paths, Part::GroundPatch, 0, Layer::Site, 0, cx, cy, gz + 0.018, yaw,
                    Vec3{len + 0.35, width, 0.02}, -1, -1, -1, -1, true, Shape::Plane);
    };

    // 1. Horizontal maximal runs along X (yaw = 0, length in size.x)
    for (int gy = 0; gy < sd; ++gy) {
        int gx = 0;
        while (gx < sw) {
            if (isPath[static_cast<std::size_t>(gy * sw + gx)] == 0) {
                ++gx;
                continue;
            }
            const int x0 = gx;
            bool anyMain = false;
            const double startZ = tvGroundZ(st, static_cast<double>(x0) + 0.5, static_cast<double>(gy) + 0.5);
            while (gx < sw && isPath[static_cast<std::size_t>(gy * sw + gx)] != 0) {
                const double curZ = tvGroundZ(st, static_cast<double>(gx) + 0.5, static_cast<double>(gy) + 0.5);
                if (gx > x0 && std::fabs(curZ - startZ) > 0.10) {
                    break;
                }
                if (st.pathMain_[static_cast<std::size_t>(gy * sw + gx)] != 0) {
                    anyMain = true;
                }
                ++gx;
            }
            const int x1 = gx - 1;
            const int runLen = x1 - x0 + 1;
            const bool hasVertNb = (gy > 0 && isPath[static_cast<std::size_t>((gy - 1) * sw + x0)] != 0) ||
                                   (gy + 1 < sd && isPath[static_cast<std::size_t>((gy + 1) * sw + x0)] != 0);
            if (runLen >= 2 || !hasVertNb) {
                const double cx = (static_cast<double>(x0 + x1) + 1.0) * 0.5;
                const double cy = static_cast<double>(gy) + 0.5;
                const double w = anyMain ? 1.65 : 1.25;
                emitRun(cx, cy, static_cast<double>(runLen), w, 0);
            }
        }
    }

    // 2. Vertical maximal runs along Y (yaw = 90, length in size.x)
    for (int gx = 0; gx < sw; ++gx) {
        int gy = 0;
        while (gy < sd) {
            if (isPath[static_cast<std::size_t>(gy * sw + gx)] == 0) {
                ++gy;
                continue;
            }
            const int y0 = gy;
            bool anyMain = false;
            const double startZ = tvGroundZ(st, static_cast<double>(gx) + 0.5, static_cast<double>(y0) + 0.5);
            while (gy < sd && isPath[static_cast<std::size_t>(gy * sw + gx)] != 0) {
                const double curZ = tvGroundZ(st, static_cast<double>(gx) + 0.5, static_cast<double>(gy) + 0.5);
                if (gy > y0 && std::fabs(curZ - startZ) > 0.10) {
                    break;
                }
                if (st.pathMain_[static_cast<std::size_t>(gy * sw + gx)] != 0) {
                    anyMain = true;
                }
                ++gy;
            }
            const int y1 = gy - 1;
            const int runLen = y1 - y0 + 1;
            if (runLen >= 2) {
                const double cx = static_cast<double>(gx) + 0.5;
                const double cy = (static_cast<double>(y0 + y1) + 1.0) * 0.5;
                const double w = anyMain ? 1.65 : 1.25;
                emitRun(cx, cy, static_cast<double>(runLen), w, 90);
            }
        }
    }

    // 3. Shared beaten-earth Kin Yard pads for every kin group with >= 2 huts
    for (std::size_t ki = 0; ki < st.kinYards_.size(); ++ki) {
        const TvKinYard& ky = st.kinYards_[ki];
        if (ky.hutCount_ < 2) {
            continue;
        }
        const double kx = static_cast<double>(ky.cx_) + 0.5;
        const double kyPos = static_cast<double>(ky.cy_) + 0.5;
        const double kgz = tvGroundZ(st, kx, kyPos);
        tvEmitPiece(st, paths, Part::GroundPatch, 0, Layer::Site, 0, kx, kyPos, kgz + 0.008, 0,
                    Vec3{5.0, 5.0, 0.02}, -1, -1, -1, -1, true, Shape::Disc, 0.0, true, Material::Mud);
        tvEmitPiece(st, paths, Part::GroundPatch, 0, Layer::Site, 0, kx, kyPos, kgz + 0.019, 0,
                    Vec3{4.0, 4.0, 0.02}, -1, -1, -1, -1, true, Shape::Disc);
    }

    return paths;
}

// Assemble Site layers & all buildings.
void tvPassBuildSiteAndStructures(TvSiteState& st, Village& out) {
    colony::Rng rng(colony::splitMix64(st.spec_.seed_ ^ kTvSaltBuild), 4);

    // 1. Water strip plane
    if (st.spec_.waterEdge_ != WaterEdge::None) {
        Building wb{};
        wb.seed_ = colony::splitMix64(st.spec_.seed_ ^ 0x57415445ULL);
        wb.kind_ = BuildingKind::Water;
        if (st.spec_.waterEdge_ == WaterEdge::North) {
            wb.originX_ = 0.0;
            wb.originY_ = static_cast<double>(st.siteD_ - kWaterStripDepth);
            wb.width_ = static_cast<double>(st.siteW_);
            wb.depth_ = static_cast<double>(kWaterStripDepth);
        } else if (st.spec_.waterEdge_ == WaterEdge::South) {
            wb.originX_ = 0.0;
            wb.originY_ = 0.0;
            wb.width_ = static_cast<double>(st.siteW_);
            wb.depth_ = static_cast<double>(kWaterStripDepth);
        } else if (st.spec_.waterEdge_ == WaterEdge::East) {
            wb.originX_ = static_cast<double>(st.siteW_ - kWaterStripDepth);
            wb.originY_ = 0.0;
            wb.width_ = static_cast<double>(kWaterStripDepth);
            wb.depth_ = static_cast<double>(st.siteD_);
        } else {
            wb.originX_ = 0.0;
            wb.originY_ = 0.0;
            wb.width_ = static_cast<double>(kWaterStripDepth);
            wb.depth_ = static_cast<double>(st.siteD_);
        }
        tvEmitPiece(st, wb, Part::WaterPatch, 0, Layer::Site, 0, wb.originX_ + wb.width_ * 0.5,
                    wb.originY_ + wb.depth_ * 0.5, -0.45, 0, Vec3{wb.width_, wb.depth_, 0.05}, -1);
        out.buildings_.push_back(std::move(wb));
    }

    // 2. Central Plaza (one disc + soft verge disc + fire pit + trader mat + benches + carved totems + torches)
    {
        Building pb{};
        pb.seed_ = colony::splitMix64(st.spec_.seed_ ^ 0x504C415AULL);
        pb.kind_ = BuildingKind::Plaza;
        const double rad = static_cast<double>(st.plazaRadius_);
        pb.originX_ = std::max(0.0, static_cast<double>(st.plazaX_) - rad);
        pb.originY_ = std::max(0.0, static_cast<double>(st.plazaY_) - rad);
        pb.width_ = std::min(static_cast<double>(st.siteW_) - pb.originX_, rad * 2.0 + 1.0);
        pb.depth_ = std::min(static_cast<double>(st.siteD_) - pb.originY_, rad * 2.0 + 1.0);

        const double pcx = static_cast<double>(st.plazaX_) + 0.5;
        const double pcy = static_cast<double>(st.plazaY_) + 0.5;
        const double pgz = tvGroundZ(st, pcx, pcy);

        // Soft outer earth verge + main swept-earth plaza disc
        tvEmitPiece(st, pb, Part::GroundPatch, 0, Layer::Site, 0, pcx, pcy, pgz + 0.009, 0,
                    Vec3{rad * 2.0 + 1.8, rad * 2.0 + 1.8, 0.02}, -1, -1, -1, -1, true, Shape::Disc, 0.0, true,
                    Material::Mud);
        tvEmitPiece(st, pb, Part::GroundPatch, 0, Layer::Site, 0, pcx, pcy, pgz + 0.022, 0,
                    Vec3{rad * 2.0 + 0.8, rad * 2.0 + 0.8, 0.02}, -1, -1, -1, -1, true, Shape::Disc);

        tvEmitPiece(st, pb, Part::FirePit, 0, Layer::Cell, 0, pcx, pcy, pgz + 0.02, 0, Vec3{2.40, 2.40, 0.34}, -1);

        const double tx = static_cast<double>(st.traderX_) + 0.5;
        const double ty = static_cast<double>(st.traderY_) + 0.5;
        tvEmitPiece(st, pb, Part::TradeMat, 0, Layer::Floor, 0, tx, ty, tvGroundZ(st, tx, ty) + 0.026, 0,
                    Vec3{2.10, 2.10, 0.06}, -1);

        static constexpr int kBenchOff[4][3] = {
            {-2, -2, 0}, {2, -2, 0}, {2, 2, 180}, {-2, 2, 180}};
        for (int bi = 0; bi < 4; ++bi) {
            const int bx = st.plazaX_ + kBenchOff[bi][0];
            const int by = st.plazaY_ + kBenchOff[bi][1];
            if (tvInSite(st, bx, by) && !tvIsWaterCell(st, bx, by) && !(bx == st.traderX_ && by == st.traderY_) &&
                st.occ_[static_cast<std::size_t>(tvCellIdx(st, bx, by))] == TvOcc::Plaza) {
                const double bwx = static_cast<double>(bx) + 0.5;
                const double bwy = static_cast<double>(by) + 0.5;
                tvEmitPiece(st, pb, Part::Bench, 0, Layer::Cell, 0, bwx, bwy, tvGroundZ(st, bwx, bwy) + 0.02,
                            kBenchOff[bi][2], Vec3{1.75, 0.44, 0.42}, -1);
            }
        }

        const uint8_t totemVar = (st.spec_.clan_ == ClanKind::Gentle) ? 0 : 1;
        const int totX = st.plazaX_ - 3;
        const int totY = st.plazaY_ + 2;
        if (tvInSite(st, totX, totY) && !tvIsWaterCell(st, totX, totY) &&
            st.occ_[static_cast<std::size_t>(tvCellIdx(st, totX, totY))] == TvOcc::Plaza) {
            const double twx = static_cast<double>(totX) + 0.5;
            const double twy = static_cast<double>(totY) + 0.5;
            tvEmitPiece(st, pb, Part::Totem, totemVar, Layer::Cell, 0, twx, twy, tvGroundZ(st, twx, twy), 0,
                        Vec3{0.42, 0.42, 3.50}, -1);
        }
        if (st.spec_.clan_ != ClanKind::Gentle) {
            const int tot2X = st.plazaX_ + 3;
            const int tot2Y = st.plazaY_ - 2;
            if (tvInSite(st, tot2X, tot2Y) && !tvIsWaterCell(st, tot2X, tot2Y) &&
                st.occ_[static_cast<std::size_t>(tvCellIdx(st, tot2X, tot2Y))] == TvOcc::Plaza) {
                const double twx = static_cast<double>(tot2X) + 0.5;
                const double twy = static_cast<double>(tot2Y) + 0.5;
                tvEmitPiece(st, pb, Part::Totem, 1, Layer::Cell, 0, twx, twy, tvGroundZ(st, twx, twy), 180,
                            Vec3{0.44, 0.44, 3.60}, -1);
            }
        }

        static constexpr int kTorchOff[4][2] = {{-3, -3}, {3, -3}, {3, 3}, {-3, 3}};
        for (int ti = 0; ti < 4; ++ti) {
            const int lx = st.plazaX_ + kTorchOff[ti][0];
            const int ly = st.plazaY_ + kTorchOff[ti][1];
            if (tvInSite(st, lx, ly) && !tvIsWaterCell(st, lx, ly)) {
                const double lwx = static_cast<double>(lx) + 0.5;
                const double lwy = static_cast<double>(ly) + 0.5;
                tvEmitPiece(st, pb, Part::TorchPost, 0, Layer::Dressing, 0, lwx, lwy, tvGroundZ(st, lwx, lwy), 0,
                            Vec3{0.20, 0.20, 1.95}, -1);
            }
        }

        out.buildings_.push_back(std::move(pb));
    }

    // 3. Continuous swept-earth path strips + kin-yard pads
    {
        Building paths = tvBuildContinuousPaths(st);
        if (!paths.pieces_.empty()) {
            out.buildings_.push_back(std::move(paths));
        }
    }

    // 4. All allocated buildings
    for (std::size_t bi = 0; bi < st.plots_.size(); ++bi) {
        const TvPlot& plot = st.plots_[bi];
        colony::Rng bRng(colony::splitMix64(plot.seed_ ^ kTvSaltBuild), static_cast<uint64_t>(bi + 10));
        colony::Rng cRng(colony::splitMix64(plot.seed_ ^ kTvSaltClutter), static_cast<uint64_t>(bi + 100));

        Building built{};
        if (plot.kind_ == BuildingKind::CanoeLanding) {
            built = tvAssembleCanoeLanding(st, plot);
        } else if (plot.kind_ == BuildingKind::CookShelter || plot.kind_ == BuildingKind::Workshop) {
            built = tvAssemblePavilion(st, plot, bRng);
        } else if (plot.kind_ == BuildingKind::WorkYard) {
            built = tvAssembleWorkYard(st, plot, bRng);
        } else if (plot.kind_ == BuildingKind::AnimalPen) {
            built = tvAssembleAnimalPen(st, plot);
        } else if (plot.kind_ == BuildingKind::WatchTower) {
            built = tvAssembleWatchTower(st, plot);
        } else if (plot.kind_ == BuildingKind::Garden) {
            built = tvAssembleGarden(st, plot, bRng);
        } else {
            built = tvAssembleEnclosedBuilding(st, plot, bRng);
        }
        tvEmitBuildingClutter(st, built, cRng);
        out.buildings_.push_back(std::move(built));
    }

    // 5. Tight Village-Hugging Palisade & Gate(s) (Fierce / Savage)
    if (st.hasPalBounds_) {
        Building pal = tvAssemblePalisade(st, rng);
        if (!pal.pieces_.empty()) {
            out.buildings_.push_back(std::move(pal));
        }
    }
}

// ---------------------------------------------------------------------------
// Pass 5: Surrounding Jungle Clearing Ring + Interior Shade Palms & Clumps
// ---------------------------------------------------------------------------

void tvPassClutterAndFoliage(TvSiteState& st, Village& out) {
    colony::Rng rng(colony::splitMix64(st.spec_.seed_ ^ kTvSaltClutter), 5);

    Building foliage{};
    foliage.seed_ = colony::splitMix64(st.spec_.seed_ ^ 0x50414C4DULL);
    foliage.kind_ = BuildingKind::Foliage;
    foliage.originX_ = static_cast<double>(st.dryMinX_);
    foliage.originY_ = static_cast<double>(st.dryMinY_);
    foliage.width_ = static_cast<double>(st.dryMaxX_ - st.dryMinX_);
    foliage.depth_ = static_cast<double>(st.dryMaxY_ - st.dryMinY_);

    // Compute built core bounds to distinguish dense outer jungle ring from interior shade trees
    int coreMinX = st.plazaX_ - st.plazaRadius_;
    int coreMaxX = st.plazaX_ + st.plazaRadius_;
    int coreMinY = st.plazaY_ - st.plazaRadius_;
    int coreMaxY = st.plazaY_ + st.plazaRadius_;
    if (st.hasPalBounds_) {
        coreMinX = st.palMinX_;
        coreMaxX = st.palMaxX_;
        coreMinY = st.palMinY_;
        coreMaxY = st.palMaxY_;
    } else {
        for (std::size_t pi = 0; pi < st.plots_.size(); ++pi) {
            const TvPlot& pl = st.plots_[pi];
            if (pl.kind_ == BuildingKind::CanoeLanding || pl.isOverWater_ || pl.kind_ == BuildingKind::Garden) {
                continue;
            }
            coreMinX = std::min(coreMinX, pl.ox_);
            coreMaxX = std::max(coreMaxX, pl.ox_ + pl.w_ - 1);
            coreMinY = std::min(coreMinY, pl.oy_);
            coreMaxY = std::max(coreMaxY, pl.oy_ + pl.d_ - 1);
        }
    }

    auto isCellClearForPlant = [&](int gx, int gy, int pad, int minWaterDist) -> bool {
        if (!tvInSite(st, gx, gy) || tvIsWaterCell(st, gx, gy)) {
            return false;
        }
        if (st.spec_.waterEdge_ != WaterEdge::None && tvDistToWater(st, gx, gy) < minWaterDist) {
            return false;
        }
        if (st.occ_[static_cast<std::size_t>(tvCellIdx(st, gx, gy))] != TvOcc::Empty) {
            return false;
        }
        for (int dy = -pad; dy <= pad; ++dy) {
            for (int dx = -pad; dx <= pad; ++dx) {
                if (!tvInSite(st, gx + dx, gy + dy)) {
                    continue;
                }
                const TvOcc nb = st.occ_[static_cast<std::size_t>(tvCellIdx(st, gx + dx, gy + dy))];
                if (nb == TvOcc::Building || nb == TvOcc::Path || nb == TvOcc::DoorApproach ||
                    nb == TvOcc::Water || nb == TvOcc::Landing || nb == TvOcc::Plaza || nb == TvOcc::Palisade ||
                    nb == TvOcc::Garden || nb == TvOcc::WorkYard) {
                    return false;
                }
            }
        }
        return true;
    };

    const bool bigSite = (st.siteW_ >= 50 || st.siteD_ >= 50);
    std::vector<std::pair<int, int>> treeCoords;

    auto farFromTrees = [&](int gx, int gy, int minDistSq) -> bool {
        for (std::size_t ti = 0; ti < treeCoords.size(); ++ti) {
            const int ddx = gx - treeCoords[ti].first;
            const int ddy = gy - treeCoords[ti].second;
            if (ddx * ddx + ddy * ddy < minDistSq) {
                return false;
            }
        }
        return true;
    };

    // 1. Dense Outer Jungle Ring around the outside of the village clearing (palms + broadleaf canopy trees)
    const int desiredOuterTrees = bigSite ? 34 : 24;
    int placedOuter = 0;
    const int spanX = std::max(1, st.dryMaxX_ - st.dryMinX_ - 2);
    const int spanY = std::max(1, st.dryMaxY_ - st.dryMinY_ - 2);

    for (int tries = 0; tries < 520 && placedOuter < desiredOuterTrees; ++tries) {
        const int gx = st.dryMinX_ + 1 + static_cast<int>(rng.below(static_cast<uint32_t>(spanX)));
        const int gy = st.dryMinY_ + 1 + static_cast<int>(rng.below(static_cast<uint32_t>(spanY)));
        const bool outsideCore = (gx < coreMinX - 1 || gx > coreMaxX + 1 || gy < coreMinY - 1 || gy > coreMaxY + 1);
        if (!outsideCore) {
            continue;
        }
        if (!isCellClearForPlant(gx, gy, 1, 3) || !farFromTrees(gx, gy, 11)) {
            continue;
        }
        const double wx = static_cast<double>(gx) + 0.5;
        const double wy = static_cast<double>(gy) + 0.5;
        const double gz = tvGroundZ(st, wx, wy);

        if (rng.unit() < 0.60f) {
            tvEmitPalmTree(st, foliage, wx, wy, gz, static_cast<double>(rng.range(4.4f, 6.8f)), rng);
        } else {
            tvEmitJungleTree(st, foliage, wx, wy, gz, static_cast<double>(rng.range(5.2f, 7.6f)), rng);
        }
        treeCoords.push_back(std::make_pair(gx, gy));
        ++placedOuter;
    }

    // 2. Interior Shade Trees (4-7 palms / banana clusters tucked inside yards & near waterfront)
    const int desiredInnerTrees = (st.spec_.clan_ == ClanKind::Gentle) ? 7 : 5;
    int placedInner = 0;
    for (int tries = 0; tries < 240 && placedInner < desiredInnerTrees; ++tries) {
        const int gx = st.dryMinX_ + 2 + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, spanX - 2))));
        const int gy = st.dryMinY_ + 2 + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, spanY - 2))));
        const bool insideCore = (gx >= coreMinX && gx <= coreMaxX && gy >= coreMinY && gy <= coreMaxY);
        if (!insideCore) {
            continue;
        }
        if (!isCellClearForPlant(gx, gy, 1, 3) || !farFromTrees(gx, gy, 22)) {
            continue;
        }
        const double wx = static_cast<double>(gx) + 0.5;
        const double wy = static_cast<double>(gy) + 0.5;
        const double gz = tvGroundZ(st, wx, wy);
        tvEmitPalmTree(st, foliage, wx, wy, gz, static_cast<double>(rng.range(4.2f, 5.8f)), rng);
        treeCoords.push_back(std::make_pair(gx, gy));
        ++placedInner;
    }

    // 3. Outer Jungle Understory Clumps & Wild Banana Stools (frames the clearing edges lushly)
    const int desiredClumps = bigSite ? 30 : 20;
    int placedClumps = 0;
    for (int tries = 0; tries < 360 && placedClumps < desiredClumps; ++tries) {
        const int gx = st.dryMinX_ + 1 + static_cast<int>(rng.below(static_cast<uint32_t>(spanX)));
        const int gy = st.dryMinY_ + 1 + static_cast<int>(rng.below(static_cast<uint32_t>(spanY)));
        const bool outsideCore = (gx < coreMinX - 1 || gx > coreMaxX + 1 || gy < coreMinY - 1 || gy > coreMaxY + 1);
        if (!outsideCore && rng.unit() < 0.78f) {
            continue;
        }
        if (!isCellClearForPlant(gx, gy, 0, 2)) {
            continue;
        }
        const double wx = static_cast<double>(gx) + 0.5;
        const double wy = static_cast<double>(gy) + 0.5;
        const double gz = tvGroundZ(st, wx, wy);
        if (rng.unit() < 0.30f) {
            tvEmitBananaPlant(st, foliage, wx, wy, gz, static_cast<double>(rng.range(0.85f, 1.15f)), rng);
        } else {
            tvEmitShrubClump(st, foliage, Part::Shrub, 0, wx, wy, gz,
                             static_cast<double>(rng.range(0.95f, 1.45f)), rng);
        }
        ++placedClumps;
    }

    if (!foliage.pieces_.empty()) {
        out.buildings_.push_back(std::move(foliage));
    }
}

// ---------------------------------------------------------------------------
// Pass 6: Wear, Grime, Natural & Clan Pigment Palettes, Subtle Rustic Tilt
// ---------------------------------------------------------------------------

Vec3 tvLerpVec3(const Vec3& a, const Vec3& b, double t) {
    const double ct = tvClampDouble(t, 0.0, 1.0);
    return Vec3{a.x_ + (b.x_ - a.x_) * ct, a.y_ + (b.y_ - a.y_) * ct, a.z_ + (b.z_ - a.z_) * ct};
}

void tvPassWearAndTint(const TvSiteState& st, Village& out) {
    colony::Rng rng(colony::splitMix64(st.spec_.seed_ ^ kTvSaltWear), 6);

    const double baseGrime =
        (st.spec_.clan_ == ClanKind::Gentle) ? 0.30 : (st.spec_.clan_ == ClanKind::Fierce) ? 0.50 : 0.72;

    const Vec3 clanAccent = (st.spec_.clan_ == ClanKind::Gentle)   ? Vec3{0.82, 0.72, 0.52}
                            : (st.spec_.clan_ == ClanKind::Fierce) ? Vec3{0.72, 0.30, 0.20}
                                                                   : Vec3{0.38, 0.26, 0.22};

    for (std::size_t bi = 0; bi < out.buildings_.size(); ++bi) {
        Building& b = out.buildings_[bi];
        const double grimeOff = static_cast<double>(rng.range(-0.14f, 0.14f));
        const bool floodBoost = (b.deckZ_ >= 1.35 && b.kind_ != BuildingKind::WatchTower);
        b.grime_ = tvClampDouble(baseGrime + grimeOff + (floodBoost ? 0.10 : 0.0), 0.10, 0.92);

        const double thatchAge = static_cast<double>(rng.unit());
        const double woodTone = static_cast<double>(rng.unit());
        const double mudTone = static_cast<double>(rng.unit());

        const Vec3 thatchTint =
            tvLerpVec3(Vec3{0.86, 0.78, 0.62}, Vec3{0.48, 0.42, 0.32}, thatchAge * 0.65 + b.grime_ * 0.35);
        const Vec3 bambooTint =
            tvLerpVec3(Vec3{0.84, 0.82, 0.60}, Vec3{0.62, 0.56, 0.40}, woodTone * 0.70 + b.grime_ * 0.30);
        const Vec3 slatTint =
            tvLerpVec3(Vec3{0.84, 0.74, 0.54}, Vec3{0.56, 0.48, 0.34}, woodTone * 0.55 + b.grime_ * 0.45);
        const Vec3 mudTint =
            tvLerpVec3(Vec3{0.76, 0.60, 0.44}, Vec3{0.52, 0.40, 0.28}, mudTone * 0.60 + b.grime_ * 0.40);
        const Vec3 timberTint =
            tvLerpVec3(Vec3{0.78, 0.68, 0.56}, Vec3{0.48, 0.40, 0.32}, woodTone * 0.55 + b.grime_ * 0.45);
        const Vec3 carvedTint =
            tvLerpVec3(Vec3{0.72, 0.56, 0.42}, Vec3{0.46, 0.34, 0.24}, woodTone * 0.50 + b.grime_ * 0.50);
        const Vec3 matTint =
            tvLerpVec3(Vec3{0.88, 0.78, 0.56}, Vec3{0.60, 0.50, 0.34}, b.grime_ * 0.60);

        for (std::size_t pi = 0; pi < b.pieces_.size(); ++pi) {
            Piece& p = b.pieces_[pi];
            const double microVar = static_cast<double>(rng.range(0.92f, 1.08f));

            switch (p.material_) {
                case Material::Thatch:
                    p.tint_ = thatchTint;
                    break;
                case Material::Bamboo:
                    p.tint_ = bambooTint;
                    break;
                case Material::BambooSlat:
                    p.tint_ = slatTint;
                    break;
                case Material::Mud:
                    if (p.part_ == Part::GroundPatch) {
                        // Soft earthy path verge / paddock floor
                        p.tint_ = (b.kind_ == BuildingKind::AnimalPen) ? Vec3{0.42, 0.32, 0.22}
                                                                       : Vec3{0.54, 0.48, 0.32};
                    } else if (p.part_ == Part::GardenBed) {
                        p.tint_ = Vec3{0.34, 0.24, 0.16};
                    } else {
                        p.tint_ = mudTint;
                    }
                    break;
                case Material::Timber:
                    if (p.part_ == Part::PalmTrunk) {
                        p.tint_ = Vec3{0.58, 0.50, 0.40};
                    } else {
                        p.tint_ = timberTint;
                    }
                    break;
                case Material::CarvedWood:
                    if (p.part_ == Part::Totem || p.part_ == Part::GableFinial || p.part_ == Part::EaveFascia) {
                        p.tint_ = tvLerpVec3(carvedTint, clanAccent, 0.60);
                    } else {
                        p.tint_ = carvedTint;
                    }
                    break;
                case Material::WovenMat:
                case Material::WovenMatOpen:
                    p.tint_ = (p.part_ == Part::TradeMat) ? tvLerpVec3(matTint, clanAccent, 0.40) : matTint;
                    break;
                case Material::Ground:
                    p.tint_ = (p.part_ == Part::GardenBed) ? Vec3{0.20, 0.14, 0.08} : Vec3{0.34, 0.24, 0.14};
                    break;
                case Material::Plant:
                    p.tint_ = tvLerpVec3(Vec3{0.12, 0.30, 0.08}, Vec3{0.24, 0.42, 0.12},
                                         static_cast<double>(rng.unit()));
                    break;
                case Material::Water:
                    p.tint_ = Vec3{0.08, 0.24, 0.28};
                    break;
                case Material::Stone:
                    p.tint_ = (p.part_ == Part::ScrapPatch) ? Vec3{0.44, 0.42, 0.38} : Vec3{0.32, 0.30, 0.28};
                    break;
            }

            p.tint_.x_ = tvClampDouble(p.tint_.x_ * microVar, 0.02, 0.98);
            p.tint_.y_ = tvClampDouble(p.tint_.y_ * microVar, 0.02, 0.98);
            p.tint_.z_ = tvClampDouble(p.tint_.z_ * microVar, 0.02, 0.98);

            if ((p.part_ == Part::WallBamboo || p.part_ == Part::WallMud || p.part_ == Part::RoofGable) &&
                b.grime_ > 0.52) {
                if (static_cast<double>(rng.unit()) < (b.grime_ - 0.30)) {
                    p.variant_ = 1;
                }
            }

            // Subtle organic lean on rustic freestanding items (preserve intentional tilt on palms, fronds, roof prows)
            if (std::fabs(p.tilt_) < 1e-4 &&
                (p.part_ == Part::TorchPost || p.part_ == Part::Fence || p.part_ == Part::Palisade ||
                 p.part_ == Part::Totem)) {
                const float maxTilt = (st.spec_.clan_ == ClanKind::Savage) ? 2.4f : 1.3f;
                p.tilt_ = static_cast<double>(rng.range(-maxTilt, maxTilt));
            }
        }
    }
}

Piece* tvFindPiece(Village& village, int globalIndex) {
    if (globalIndex < 0) {
        return nullptr;
    }
    int cursor = 0;
    for (std::size_t bi = 0; bi < village.buildings_.size(); ++bi) {
        auto& pieces = village.buildings_[bi].pieces_;
        const int count = static_cast<int>(pieces.size());
        if (globalIndex < cursor + count) {
            return &pieces[static_cast<std::size_t>(globalIndex - cursor)];
        }
        cursor += count;
    }
    return nullptr;
}

const Piece* tvFindPieceConst(const Village& village, int globalIndex) {
    if (globalIndex < 0) {
        return nullptr;
    }
    int cursor = 0;
    for (std::size_t bi = 0; bi < village.buildings_.size(); ++bi) {
        const auto& pieces = village.buildings_[bi].pieces_;
        const int count = static_cast<int>(pieces.size());
        if (globalIndex < cursor + count) {
            return &pieces[static_cast<std::size_t>(globalIndex - cursor)];
        }
        cursor += count;
    }
    return nullptr;
}

void tvPropagateCollapse(Village& village, std::vector<uint8_t>& brokenFlags, std::vector<int>& newlyBroken) {
    int globalIdx = 0;
    for (std::size_t bi = 0; bi < village.buildings_.size(); ++bi) {
        auto& pieces = village.buildings_[bi].pieces_;
        for (std::size_t pi = 0; pi < pieces.size(); ++pi, ++globalIdx) {
            Piece& p = pieces[pi];
            if (p.hp_ <= 0) {
                brokenFlags[static_cast<std::size_t>(globalIdx)] = 1;
                continue;
            }
            auto isSupBroken = [&](int supIdx) -> bool {
                return supIdx >= 0 && supIdx < globalIdx && brokenFlags[static_cast<std::size_t>(supIdx)] != 0;
            };
            if (isSupBroken(p.parent_) || isSupBroken(p.otherSupport_) || isSupBroken(p.thirdSupport_) ||
                isSupBroken(p.fourthSupport_)) {
                p.hp_ = 0;
                brokenFlags[static_cast<std::size_t>(globalIdx)] = 1;
                newlyBroken.push_back(globalIdx);
            }
        }
    }
}

void tvAppendFloat(std::string& out, double val) {
    if (std::fabs(val) < 1e-6) {
        out.push_back('0');
        return;
    }
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.4f", val);
    std::size_t len = 0;
    while (buf[len] != '\0') {
        ++len;
    }
    while (len > 1 && buf[len - 1] == '0') {
        --len;
    }
    if (len > 1 && buf[len - 1] == '.') {
        --len;
    }
    out.append(buf, len);
}

void tvAppendInt(std::string& out, int val) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%d", val);
    out.append(buf);
}

void tvAppendU64(std::string& out, uint64_t val) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%llu", static_cast<unsigned long long>(val));
    out.append(buf);
}

}  // namespace

// ---------------------------------------------------------------------------
// Public Metadata Helpers
// ---------------------------------------------------------------------------

const char* clanName(ClanKind clan) {
    switch (clan) {
        case ClanKind::Gentle:
            return "ClanGentle";
        case ClanKind::Fierce:
            return "ClanFierce";
        case ClanKind::Savage:
            return "ClanSavage";
        default:
            return "ClanGentle";
    }
}

const char* waterEdgeName(WaterEdge edge) {
    switch (edge) {
        case WaterEdge::None:
            return "none";
        case WaterEdge::North:
            return "north";
        case WaterEdge::South:
            return "south";
        case WaterEdge::East:
            return "east";
        case WaterEdge::West:
            return "west";
        default:
            return "none";
    }
}

const char* buildingKindName(BuildingKind kind) {
    switch (kind) {
        case BuildingKind::Plaza:
            return "Plaza";
        case BuildingKind::Paths:
            return "Paths";
        case BuildingKind::Water:
            return "Water";
        case BuildingKind::CanoeLanding:
            return "CanoeLanding";
        case BuildingKind::Longhouse:
            return "Longhouse";
        case BuildingKind::FamilyHut:
            return "FamilyHut";
        case BuildingKind::MudHut:
            return "MudHut";
        case BuildingKind::ShamanHut:
            return "ShamanHut";
        case BuildingKind::CookShelter:
            return "CookShelter";
        case BuildingKind::Granary:
            return "Granary";
        case BuildingKind::Workshop:
            return "Workshop";
        case BuildingKind::WorkYard:
            return "WorkYard";
        case BuildingKind::AnimalPen:
            return "AnimalPen";
        case BuildingKind::WatchTower:
            return "WatchTower";
        case BuildingKind::Garden:
            return "Garden";
        case BuildingKind::Palisade:
            return "Palisade";
        case BuildingKind::Foliage:
            return "Foliage";
        default:
            return "FamilyHut";
    }
}

const char* shapeName(Shape shape) {
    switch (shape) {
        case Shape::Box:
            return "box";
        case Shape::Cylinder:
            return "cylinder";
        case Shape::CylinderX:
            return "cylinder_x";
        case Shape::Cone:
            return "cone";
        case Shape::Pyramid:
            return "pyramid";
        case Shape::Gable:
            return "gable";
        case Shape::Disc:
            return "disc";
        case Shape::Plane:
            return "plane";
        default:
            return "box";
    }
}

const char* materialName(Material mat) {
    switch (mat) {
        case Material::Thatch:
            return "TV_Thatch";
        case Material::Bamboo:
            return "TV_Bamboo";
        case Material::BambooSlat:
            return "TV_BambooSlat";
        case Material::Mud:
            return "TV_Mud";
        case Material::CarvedWood:
            return "TV_CarvedWood";
        case Material::Timber:
            return "TV_Timber";
        case Material::WovenMat:
            return "TV_WovenMat";
        case Material::WovenMatOpen:
            return "TV_WovenMatOpen";
        case Material::Ground:
            return "Ground";
        case Material::Plant:
            return "Plant";
        case Material::Water:
            return "Water";
        case Material::Stone:
            return "Stone";
        default:
            return "TV_Timber";
    }
}

const char* partName(Part part) {
    switch (part) {
        case Part::Post:
            return "TV_Post";
        case Part::PostCarved:
            return "TV_PostCarved";
        case Part::Beam:
            return "TV_Beam";
        case Part::Deck:
            return "TV_Deck";
        case Part::RatGuard:
            return "TV_RatGuard";
        case Part::Steps:
            return "TV_Steps";
        case Part::NotchedLog:
            return "TV_NotchedLog";
        case Part::Ladder:
            return "TV_Ladder";
        case Part::Piling:
            return "TV_Piling";
        case Part::PierRamp:
            return "TV_PierRamp";
        case Part::WallBamboo:
            return "TV_WallBamboo";
        case Part::WallMat:
            return "TV_WallMat";
        case Part::WallMud:
            return "TV_WallMud";
        case Part::WallTimber:
            return "TV_WallTimber";
        case Part::Corner:
            return "TV_Corner";
        case Part::Window:
            return "TV_Window";
        case Part::Door:
            return "TV_Door";
        case Part::Railing:
            return "TV_Railing";
        case Part::RoofGable:
            return "TV_RoofGable";
        case Part::RoofHip:
            return "TV_RoofHip";
        case Part::RoofSaddle:
            return "TV_RoofSaddle";
        case Part::RoofCone:
            return "TV_RoofCone";
        case Part::RidgeCap:
            return "TV_RidgeCap";
        case Part::EaveFascia:
            return "TV_EaveFascia";
        case Part::GableFinial:
            return "TV_GableFinial";
        case Part::ScrapPatch:
            return "TV_ScrapPatch";
        case Part::BedMat:
            return "TV_BedMat";
        case Part::Hearth:
            return "TV_Hearth";
        case Part::FirePit:
            return "TV_FirePit";
        case Part::Bench:
            return "TV_Bench";
        case Part::CraftBench:
            return "TV_CraftBench";
        case Part::TradeMat:
            return "TV_TradeMat";
        case Part::DryingRack:
            return "TV_DryingRack";
        case Part::ShrineAltar:
            return "TV_ShrineAltar";
        case Part::Mortar:
            return "TV_Mortar";
        case Part::WaterJar:
            return "TV_WaterJar";
        case Part::BasketPile:
            return "TV_BasketPile";
        case Part::WoodStack:
            return "TV_WoodStack";
        case Part::TorchPost:
            return "TV_TorchPost";
        case Part::Totem:
            return "TV_Totem";
        case Part::Palisade:
            return "TV_Palisade";
        case Part::Gate:
            return "TV_Gate";
        case Part::Fence:
            return "TV_Fence";
        case Part::Canoe:
            return "TV_Canoe";
        case Part::Crop:
            return "TV_Crop";
        case Part::PalmTrunk:
            return "TV_PalmTrunk";
        case Part::PalmCanopy:
            return "TV_PalmCanopy";
        case Part::Shrub:
            return "TV_Shrub";
        case Part::GroundPatch:
            return "TV_GroundPatch";
        case Part::WaterPatch:
            return "TV_WaterPatch";
        case Part::GardenBed:
            return "TV_GardenBed";
        case Part::Count:
        default:
            return "TV_Post";
    }
}

int partVariants(Part part) {
    switch (part) {
        case Part::Post:
        case Part::Deck:
        case Part::WallBamboo:
        case Part::WallMat:
        case Part::WallMud:
        case Part::Corner:
        case Part::Window:
        case Part::Door:
        case Part::Railing:
        case Part::RoofGable:
        case Part::GableFinial:
        case Part::BedMat:
        case Part::WaterJar:
        case Part::Totem:
        case Part::Palisade:
        case Part::Fence:
            return 2;
        case Part::Crop:
            return 3;
        default:
            return 1;
    }
}

std::string meshName(Part part, uint8_t variant) {
    std::string name(partName(part));
    const int count = partVariants(part);
    if (count > 1) {
        const int idx = static_cast<int>(variant) % count;
        name.push_back('_');
        name.push_back(static_cast<char>('A' + idx));
    } else if (part == Part::Beam || part == Part::RoofHip) {
        name.append("_A");
    }
    return name;
}

int partHitPoints(Part part, uint8_t variant) {
    switch (part) {
        case Part::Post:
            return variant == 0 ? 195 : 165;
        case Part::PostCarved:
        case Part::Piling:
        case Part::WallTimber:
        case Part::Totem:
        case Part::Gate:
            return 195;
        case Part::Corner:
            return variant == 0 ? 195 : 165;
        case Part::WallMud:
            return 210;
        case Part::WallBamboo:
            return 100;
        case Part::WallMat:
            return 60;
        case Part::Window:
            return variant == 0 ? 90 : 160;
        case Part::Door:
            return 104;
        case Part::Beam:
        case Part::ScrapPatch:
        case Part::Hearth:
        case Part::ShrineAltar:
        case Part::PalmTrunk:
            return 150;
        case Part::Deck:
            return variant == 0 ? 120 : 150;
        case Part::PierRamp:
            return 140;
        case Part::Steps:
        case Part::CraftBench:
        case Part::Canoe:
            return 130;
        case Part::NotchedLog:
        case Part::Bench:
            return 120;
        case Part::Mortar:
            return 110;
        case Part::Railing:
            return variant == 0 ? 80 : 110;
        case Part::EaveFascia:
            return 100;
        case Part::Ladder:
        case Part::WoodStack:
            return 90;
        case Part::RatGuard:
        case Part::GableFinial:
            return 80;
        case Part::BedMat:
            return variant == 0 ? 60 : 80;
        case Part::DryingRack:
        case Part::TorchPost:
            return 70;
        case Part::Fence:
            return variant == 0 ? 70 : 60;
        case Part::Palisade:
            return variant == 0 ? 160 : 195;
        case Part::FirePit:
            return 250;
        case Part::RoofGable:
        case Part::RoofHip:
        case Part::RoofSaddle:
        case Part::RoofCone:
        case Part::RidgeCap:
        case Part::TradeMat:
        case Part::WaterJar:
        case Part::BasketPile:
        case Part::PalmCanopy:
            return 60;
        case Part::Crop:
            return variant == 1 ? 50 : 40;
        case Part::Shrub:
            return 40;
        case Part::GroundPatch:
        case Part::WaterPatch:
        case Part::GardenBed:
            return 9999;
        case Part::Count:
        default:
            return 100;
    }
}

double partFlammability(Part part, uint8_t variant) {
    switch (part) {
        case Part::RoofGable:
        case Part::RoofHip:
        case Part::RoofSaddle:
        case Part::RoofCone:
        case Part::RidgeCap:
            return 1.8;
        case Part::WoodStack:
            return 1.5;
        case Part::WallMat:
        case Part::BasketPile:
            return 1.4;
        case Part::BedMat:
            return variant == 0 ? 1.4 : 1.2;
        case Part::TradeMat:
        case Part::DryingRack:
            return 1.3;
        case Part::WallBamboo:
        case Part::TorchPost:
            return 1.2;
        case Part::Deck:
            return variant == 0 ? 1.2 : 1.0;
        case Part::Fence:
            return variant == 0 ? 1.2 : 0.9;
        case Part::Post:
        case Part::Corner:
        case Part::Railing:
            return variant == 0 ? 1.0 : 1.1;
        case Part::Door:
        case Part::Palisade:
            return variant == 0 ? 1.1 : 1.0;
        case Part::Beam:
        case Part::Ladder:
            return 1.1;
        case Part::Window:
            return variant == 0 ? 1.2 : 0.25;
        case Part::PostCarved:
        case Part::Steps:
        case Part::NotchedLog:
        case Part::WallTimber:
        case Part::EaveFascia:
        case Part::GableFinial:
        case Part::Bench:
        case Part::CraftBench:
        case Part::Gate:
        case Part::PalmCanopy:
            return 1.0;
        case Part::Totem:
        case Part::Canoe:
        case Part::PalmTrunk:
        case Part::Mortar:
            return 0.9;
        case Part::RatGuard:
        case Part::PierRamp:
        case Part::ShrineAltar:
        case Part::Shrub:
            return 0.8;
        case Part::Crop:
            return variant == 2 ? 0.8 : 0.7;
        case Part::Piling:
            return 0.3;
        case Part::WallMud:
            return 0.15;
        case Part::ScrapPatch:
        case Part::Hearth:
        case Part::FirePit:
        case Part::WaterJar:
        case Part::GroundPatch:
        case Part::WaterPatch:
        case Part::GardenBed:
        case Part::Count:
        default:
            return 0.0;
    }
}

int totalPieceCount(const Village& village) {
    int total = 0;
    for (std::size_t bi = 0; bi < village.buildings_.size(); ++bi) {
        total += static_cast<int>(village.buildings_[bi].pieces_.size());
    }
    return total;
}

int countBeds(const Village& village) {
    int beds = 0;
    for (std::size_t bi = 0; bi < village.buildings_.size(); ++bi) {
        const auto& pieces = village.buildings_[bi].pieces_;
        for (std::size_t pi = 0; pi < pieces.size(); ++pi) {
            if (pieces[pi].part_ == Part::BedMat && pieces[pi].hp_ > 0) {
                ++beds;
            }
        }
    }
    return beds;
}

// ---------------------------------------------------------------------------
// Core Generation
// ---------------------------------------------------------------------------

Village generate(const VillageSpec& spec) {
    TvSiteState st{};
    st.spec_ = spec;

    tvPassSiteAnalysis(st);
    tvPassPlotMassing(st);
    tvPassPaths(st);

    Village out{};
    out.spec_ = st.spec_;
    out.plazaX_ = st.plazaX_;
    out.plazaY_ = st.plazaY_;
    out.plazaRadius_ = st.plazaRadius_;
    out.traderX_ = st.traderX_;
    out.traderY_ = st.traderY_;
    out.firePitX_ = st.firePitX_;
    out.firePitY_ = st.firePitY_;

    tvPassBuildSiteAndStructures(st, out);
    tvPassClutterAndFoliage(st, out);
    tvPassWearAndTint(st, out);

    return out;
}

Village generate(uint64_t seed, ClanKind clan, int population, WaterEdge waterEdge) {
    VillageSpec spec{};
    spec.seed_ = seed;
    spec.clan_ = clan;
    spec.population_ = population;
    spec.waterEdge_ = waterEdge;
    return generate(spec);
}

// ---------------------------------------------------------------------------
// Damage, Structural Collapse, Save & Restore
// ---------------------------------------------------------------------------

std::vector<int> hit(Village& village, int globalIndex, int amount) {
    std::vector<int> broken;
    if (amount <= 0) {
        return broken;
    }
    Piece* target = tvFindPiece(village, globalIndex);
    if (target == nullptr || target->hp_ <= 0) {
        return broken;
    }
    target->hp_ = std::max(0, target->hp_ - amount);
    if (target->hp_ > 0) {
        return broken;
    }

    const int count = totalPieceCount(village);
    std::vector<uint8_t> flags(static_cast<std::size_t>(count), 0);
    flags[static_cast<std::size_t>(globalIndex)] = 1;
    broken.push_back(globalIndex);

    tvPropagateCollapse(village, flags, broken);
    return broken;
}

Save save(const Village& village) {
    Save out{};
    out.spec_ = village.spec_;
    int globalIdx = 0;
    for (std::size_t bi = 0; bi < village.buildings_.size(); ++bi) {
        const auto& pieces = village.buildings_[bi].pieces_;
        for (std::size_t pi = 0; pi < pieces.size(); ++pi, ++globalIdx) {
            if (pieces[pi].hp_ < pieces[pi].maxHp_) {
                out.damage_.push_back(Damage{globalIdx, pieces[pi].hp_});
            }
        }
    }
    return out;
}

bool restore(const Save& data, Village& output) {
    Village candidate = generate(data.spec_);
    const int count = totalPieceCount(candidate);
    int prevIdx = -1;

    for (std::size_t di = 0; di < data.damage_.size(); ++di) {
        const Damage& d = data.damage_[di];
        if (d.index_ <= prevIdx || d.index_ < 0 || d.index_ >= count) {
            return false;
        }
        Piece* p = tvFindPiece(candidate, d.index_);
        if (p == nullptr || d.hp_ < 0 || d.hp_ > p->maxHp_) {
            return false;
        }
        p->hp_ = d.hp_;
        prevIdx = d.index_;
    }

    std::vector<uint8_t> flags(static_cast<std::size_t>(count), 0);
    std::vector<int> collapsed;
    tvPropagateCollapse(candidate, flags, collapsed);

    output = std::move(candidate);
    return true;
}

// ---------------------------------------------------------------------------
// Fire Propagation
// ---------------------------------------------------------------------------

double flammability(const Piece& piece) {
    return piece.flammability_;
}

std::vector<int> fireTargets(const Village& village, int globalIndex) {
    std::vector<int> result;
    const Piece* src = tvFindPieceConst(village, globalIndex);
    if (src == nullptr || src->hp_ <= 0 || src->flammability_ <= 0.0) {
        return result;
    }

    struct TvFireCand {
        int tier_ = 0;
        double distSq_ = 0.0;
        int index_ = 0;
    };
    std::vector<TvFireCand> cands;
    const bool emberSource = (src->flammability_ >= 1.5);

    int curIdx = 0;
    for (std::size_t bi = 0; bi < village.buildings_.size(); ++bi) {
        const auto& pieces = village.buildings_[bi].pieces_;
        for (std::size_t pi = 0; pi < pieces.size(); ++pi, ++curIdx) {
            if (curIdx == globalIndex) {
                continue;
            }
            const Piece& dst = pieces[pi];
            if (dst.hp_ <= 0 || dst.flammability_ <= 0.0) {
                continue;
            }
            const double dx = dst.position_.x_ - src->position_.x_;
            const double dy = dst.position_.y_ - src->position_.y_;
            const double dz = dst.position_.z_ - src->position_.z_;
            const double dxySq = dx * dx + dy * dy;
            const double d3Sq = dxySq + dz * dz;

            int tier = -1;
            if (dz > 0.2 && dz <= 3.5 && dxySq <= 2.2 * 2.2) {
                tier = 0;
            } else if (emberSource && std::fabs(dz) <= 3.0 && dxySq <= 4.5 * 4.5) {
                tier = 1;
            } else if (d3Sq <= 2.5 * 2.5) {
                tier = 2;
            } else if (dz < -0.2 && dz >= -3.5 && dxySq <= 2.0 * 2.0) {
                tier = 3;
            }

            if (tier >= 0) {
                cands.push_back(TvFireCand{tier, d3Sq, curIdx});
            }
        }
    }

    std::sort(cands.begin(), cands.end(), [](const TvFireCand& a, const TvFireCand& b) {
        if (a.tier_ != b.tier_) {
            return a.tier_ < b.tier_;
        }
        if (std::fabs(a.distSq_ - b.distSq_) > 1e-6) {
            return a.distSq_ < b.distSq_;
        }
        return a.index_ < b.index_;
    });

    result.reserve(cands.size());
    for (std::size_t ci = 0; ci < cands.size(); ++ci) {
        result.push_back(cands[ci].index_);
    }
    return result;
}

// ---------------------------------------------------------------------------
// JSON Serialization
// ---------------------------------------------------------------------------

std::string toJson(const Village& village) {
    std::string out;
    out.reserve(static_cast<std::size_t>(totalPieceCount(village)) * 220 + 512);
    out.append("{\"buildings\":[");

    for (std::size_t bi = 0; bi < village.buildings_.size(); ++bi) {
        if (bi > 0) {
            out.push_back(',');
        }
        const Building& b = village.buildings_[bi];
        out.append("{\"seed\":");
        tvAppendU64(out, b.seed_);
        out.append(",\"kind\":\"");
        out.append(buildingKindName(b.kind_));
        out.append("\",\"originX\":");
        tvAppendFloat(out, b.originX_);
        out.append(",\"originY\":");
        tvAppendFloat(out, b.originY_);
        out.append(",\"width\":");
        tvAppendFloat(out, b.width_);
        out.append(",\"depth\":");
        tvAppendFloat(out, b.depth_);
        out.append(",\"pieces\":[");

        for (std::size_t pi = 0; pi < b.pieces_.size(); ++pi) {
            if (pi > 0) {
                out.push_back(',');
            }
            const Piece& p = b.pieces_[pi];
            out.append("{\"mesh\":\"");
            out.append(meshName(p.part_, p.variant_));
            out.append("\",\"part\":\"");
            out.append(partName(p.part_));
            out.append("\",\"material\":\"");
            out.append(materialName(p.material_));
            out.append("\",\"shape\":\"");
            out.append(shapeName(p.shape_));
            out.append("\",\"level\":");
            tvAppendInt(out, p.level_);
            out.append(",\"x\":");
            tvAppendFloat(out, p.position_.x_);
            out.append(",\"y\":");
            tvAppendFloat(out, p.position_.y_);
            out.append(",\"z\":");
            tvAppendFloat(out, p.position_.z_);
            out.append(",\"yaw\":");
            tvAppendInt(out, p.yaw_);
            out.append(",\"tilt\":");
            tvAppendFloat(out, p.tilt_);
            out.append(",\"tint\":[");
            tvAppendFloat(out, p.tint_.x_);
            out.push_back(',');
            tvAppendFloat(out, p.tint_.y_);
            out.push_back(',');
            tvAppendFloat(out, p.tint_.z_);
            out.append("],\"hp\":");
            tvAppendInt(out, p.hp_);
            out.append(",\"maxHp\":");
            tvAppendInt(out, p.maxHp_);
            out.append(",\"parent\":");
            tvAppendInt(out, p.parent_);
            out.append(",\"size\":[");
            tvAppendFloat(out, p.size_.x_);
            out.push_back(',');
            tvAppendFloat(out, p.size_.y_);
            out.push_back(',');
            tvAppendFloat(out, p.size_.z_);
            out.append("]}");
        }
        out.append("]}");
    }

    out.append("]}");
    return out;
}

}  // namespace tribalvillage
}  // namespace colony
