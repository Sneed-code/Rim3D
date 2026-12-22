#include "StreetDress.h"

#include "ColonySim/Random.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace colony::citygen {

namespace {

constexpr double kStreetDressPi = 3.14159265358979323846;
constexpr double kStreetDressRadToDeg = 180.0 / kStreetDressPi;
constexpr double kStreetDressDegToRad = kStreetDressPi / 180.0;

constexpr std::uint64_t kStreetDressStreamSurfaces = 101ULL;
constexpr std::uint64_t kStreetDressStreamDecals = 202ULL;
constexpr std::uint64_t kStreetDressStreamInfra = 303ULL;
constexpr std::uint64_t kStreetDressStreamClusters = 404ULL;
constexpr std::uint64_t kStreetDressStreamFurniture = 505ULL;

double streetDressRound3(double value) {
    return std::round(value * 1000.0) / 1000.0;
}

double streetDressClamp(double value, double lo, double hi) {
    return value < lo ? lo : (value > hi ? hi : value);
}

double streetDressWrapDeg(double deg) {
    double out = std::fmod(deg, 360.0);
    if (out <= -180.0) {
        out += 360.0;
    } else if (out > 180.0) {
        out -= 360.0;
    }
    return out;
}

std::uint64_t streetDressHashString(std::uint64_t seed, const std::string &text) {
    std::uint64_t h = splitMix64(seed ^ 0xA24BAED4963EE407ULL);
    for (unsigned char ch : text) {
        h = splitMix64(h ^ static_cast<std::uint64_t>(ch));
    }
    return h;
}

double streetDressUnitHash(std::uint64_t h) {
    return static_cast<double>(h >> 11) * (1.0 / 9007199254740992.0);
}

double streetDressReadDouble(const Json &obj, const char *key, double fallback) {
    if (!obj.is_object() || !obj.contains(key) || !obj[key].is_number()) {
        return fallback;
    }
    return obj[key].get<double>();
}

int streetDressReadInt(const Json &obj, const char *key, int fallback) {
    if (!obj.is_object() || !obj.contains(key) || !obj[key].is_number()) {
        return fallback;
    }
    return obj[key].get<int>();
}

bool streetDressReadBool(const Json &obj, const char *key, bool fallback) {
    if (!obj.is_object() || !obj.contains(key) || !obj[key].is_boolean()) {
        return fallback;
    }
    return obj[key].get<bool>();
}

std::string streetDressReadString(const Json &obj, const char *key, const std::string &fallback) {
    if (!obj.is_object() || !obj.contains(key) || !obj[key].is_string()) {
        return fallback;
    }
    return obj[key].get<std::string>();
}

std::vector<std::string> streetDressReadStringVec(const Json &obj, const char *key) {
    std::vector<std::string> out;
    if (!obj.is_object() || !obj.contains(key) || !obj[key].is_array()) {
        return out;
    }
    for (const auto &item : obj[key]) {
        if (item.is_string()) {
            out.push_back(item.get<std::string>());
        }
    }
    return out;
}

std::map<std::string, double> streetDressReadDoubleMap(const Json &obj, const char *key) {
    std::map<std::string, double> out;
    if (!obj.is_object() || !obj.contains(key) || !obj[key].is_object()) {
        return out;
    }
    for (const auto &[k, v] : obj[key].items()) {
        if (v.is_number()) {
            out[k] = v.get<double>();
        }
    }
    return out;
}

Json streetDressReadJsonFile(const std::string &path) {
    std::ifstream file(path);
    if (!file) {
        return Json{};
    }
    Json parsed = Json::parse(file, nullptr, false);
    if (parsed.is_discarded()) {
        return Json{};
    }
    return parsed;
}

bool streetDressIsForbiddenProp(const std::string &propId,
                                const std::string &meshSource,
                                const std::set<std::string> &forbidden) {
    if (forbidden.contains(propId) || forbidden.contains(meshSource)) {
        return true;
    }
    if (propId.find("UR_Bin") != std::string::npos || propId.find("SR_Bin") != std::string::npos ||
        meshSource.find("UR_Bin") != std::string::npos || meshSource.find("SR_Bin") != std::string::npos) {
        return true;
    }
    return false;
}

bool streetDressIsBollardPropId(const std::string &propId) {
    return propId.find("Bollard") != std::string::npos && propId != "ThalassaQuayBollard" &&
           propId != "MsRustyBollard";
}

double streetDressClipSegLenToTile(double x0,
                                   double y0,
                                   double x1,
                                   double y1,
                                   double ox,
                                   double oy) {
    const double dx = x1 - x0;
    const double dy = y1 - y0;
    double t0 = 0.0;
    double t1 = 1.0;
    const std::array<double, 4> pArr = {-dx, dx, -dy, dy};
    const std::array<double, 4> qArr = {x0 - ox, ox + 1000.0 - x0, y0 - oy, oy + 1000.0 - y0};
    for (std::size_t idx = 0U; idx < 4U; ++idx) {
        const double p = pArr[idx];
        const double q = qArr[idx];
        if (std::abs(p) < 1e-12) {
            if (q < 0.0) {
                return 0.0;
            }
        } else {
            const double ratio = q / p;
            if (p < 0.0) {
                if (ratio > t1) {
                    return 0.0;
                }
                if (ratio > t0) {
                    t0 = ratio;
                }
            } else {
                if (ratio < t0) {
                    return 0.0;
                }
                if (ratio < t1) {
                    t1 = ratio;
                }
            }
        }
    }
    return std::hypot(dx, dy) * std::max(0.0, t1 - t0);
}

double streetDressPointToSegDistSq(double px,
                                   double py,
                                   double ax,
                                   double ay,
                                   double bx,
                                   double by,
                                   double *outT = nullptr) {
    const double dx = bx - ax;
    const double dy = by - ay;
    const double len2 = dx * dx + dy * dy;
    double t = 0.0;
    if (len2 > 1e-12) {
        t = streetDressClamp(((px - ax) * dx + (py - ay) * dy) / len2, 0.0, 1.0);
    }
    if (outT != nullptr) {
        *outT = t;
    }
    const double qx = ax + t * dx;
    const double qy = ay + t * dy;
    const double ex = px - qx;
    const double ey = py - qy;
    return ex * ex + ey * ey;
}

bool streetDressSegIntersect2D(double ax,
                               double ay,
                               double bx,
                               double by,
                               double cx,
                               double cy,
                               double dx,
                               double dy,
                               double &ix,
                               double &iy) {
    const double rX = bx - ax;
    const double rY = by - ay;
    const double sX = dx - cx;
    const double sY = dy - cy;
    const double denom = rX * sY - rY * sX;
    if (std::abs(denom) < 1e-7) {
        return false;
    }
    const double qpX = cx - ax;
    const double qpY = cy - ay;
    const double t = (qpX * sY - qpY * sX) / denom;
    const double u = (qpX * rY - qpY * rX) / denom;
    if (t >= -0.04 && t <= 1.04 && u >= -0.04 && u <= 1.04) {
        const double ct = streetDressClamp(t, 0.0, 1.0);
        ix = ax + ct * rX;
        iy = ay + ct * rY;
        return true;
    }
    return false;
}

// Fast exact 2D Separating Axis Theorem (SAT) overlap test for two oriented boxes.
bool streetDressObbOverlap2D(double ax,
                             double ay,
                             double aHalfW,
                             double aHalfD,
                             double aCos,
                             double aSin,
                             double bx,
                             double by,
                             double bHalfW,
                             double bHalfD,
                             double bCos,
                             double bSin) {
    const double dx = bx - ax;
    const double dy = by - ay;
    const std::array<std::pair<double, double>, 4> axes = {
        std::make_pair(aCos, aSin),
        std::make_pair(-aSin, aCos),
        std::make_pair(bCos, bSin),
        std::make_pair(-bSin, bCos)};
    for (const auto &[ux, uy] : axes) {
        const double dist = std::abs(dx * ux + dy * uy);
        const double rA = aHalfW * std::abs(aCos * ux + aSin * uy) +
                          aHalfD * std::abs(-aSin * ux + aCos * uy);
        const double rB = bHalfW * std::abs(bCos * ux + bSin * uy) +
                          bHalfD * std::abs(-bSin * ux + bCos * uy);
        if (dist >= rA + rB) {
            return false;
        }
    }
    return true;
}

struct StreetDressSegInfo {
    int streetIdx = 0;
    double x0 = 0.0;
    double y0 = 0.0;
    double x1 = 0.0;
    double y1 = 0.0;
    double tx = 1.0;
    double ty = 0.0;
    double nx = 0.0;
    double ny = 1.0;
    double yawDeg = 0.0;
    double lengthM = 0.0;
    double chainageStart = 0.0;
    double carriagewayHalfW = 0.0;
    double gutterOuterW = 0.0;
    double kerbOuterW = 0.0;
    double totalHalfW = 0.0;
    double kerbHeightM = 0.0;
};

struct StreetDressJunctionClip {
    int junctionIdx = -1;
    double chainageM = 0.0;
    double cwClearDist = 4.0;
    double paveClearDist = 5.0;
    double stopBarDist = 9.0;
};

struct StreetDressStreetInfo {
    int streetIdx = 0;
    std::string id;
    std::string district;
    std::string kind;
    double widthM = 12.0;
    double carriagewayHalfW = 3.5;
    double gutterW = 0.4;
    double kerbW = 0.2;
    double pavementEachW = 1.9;
    double kerbHeightM = 0.15;
    bool kerbs = true;
    bool closed = false;
    bool autoCrossings = true;
    double totalLengthM = 0.0;
    double inTileLengthM = 0.0;
    bool hasMarketZone = false;
    bool hasUnderBridge = false;
    std::vector<int> segIndices;
    std::vector<StreetDressJunctionClip> junctionClips;
    std::vector<double> crossingChainages;
    std::vector<double> frontageBreaksLeft;
    std::vector<double> frontageBreaksRight;
};

struct StreetDressJunctionArm {
    int streetIdx = -1;
    int segIdx = -1;
    double dirSign = 1.0;  // +1 along seg, -1 against seg
    double chainageAtJn = 0.0;
    double crossKerbHalfW = 4.0;
    double crossTotalHalfW = 6.0;
    double cwClearDist = 5.0;
    double paveClearDist = 6.0;
    double zebraDist = 8.0;
    double stopBarDist = 10.5;
    double armAvailLen = 0.0;
};

struct StreetDressJunctionNode {
    double x = 0.0;
    double y = 0.0;
    double yawDeg = 0.0;
    double primaryHalfW = 4.0;
    double crossHalfW = 4.0;
    double cornerRadiusM = 2.0;
    double boxRadiusM = 6.0;
    std::string district = "CC";
    std::string primaryRoadKind = "Street";
    std::vector<StreetDressJunctionArm> arms;
};

struct StreetDressCrossingInfo {
    int streetIdx = -1;
    int segIdx = -1;
    double chainageM = 0.0;
    double x = 0.0;
    double y = 0.0;
    double tx = 1.0;
    double ty = 0.0;
    double nx = 0.0;
    double ny = 1.0;
    double yawDeg = 0.0;
    double cwHalfW = 3.5;
    double gutterOuterW = 3.9;
    double kerbOuterW = 4.1;
    double pavementEachW = 1.9;
    double kerbHeightM = 0.15;
    double approachDirSign = 0.0;  // 0 = both directions (mid-block), +1/-1 = away from junction
    bool isJunctionApproach = false;
};

struct StreetDressPlotObb {
    double cx = 0.0;
    double cy = 0.0;
    double halfW = 0.0;
    double halfD = 0.0;
    double axisC = 1.0;
    double axisS = 0.0;
    double boundRadius = 0.0;
};

struct StreetDressDoorWay {
    double doorX = 0.0;
    double doorY = 0.0;
    double kerbX = 0.0;
    double kerbY = 0.0;
};

struct StreetDressPointRadius {
    double x = 0.0;
    double y = 0.0;
    double radius = 0.0;
};

struct StreetDressViaductSeg {
    double x0 = 0.0;
    double y0 = 0.0;
    double x1 = 0.0;
    double y1 = 0.0;
    double halfW = 12.0;
};

struct StreetDressPlacedObb {
    double x = 0.0;
    double y = 0.0;
    double halfW = 0.25;
    double halfD = 0.25;
    double cosY = 1.0;
    double sinY = 0.0;
    double boundRadius = 0.36;
    bool isFlush = false;
    bool isOverhead = false;
};

struct StreetDressGrid2D {
    double minX = 0.0;
    double minY = 0.0;
    double cellSize = 25.0;
    int cols = 1;
    int rows = 1;
    std::vector<std::vector<int>> buckets;

    void init(double ox, double oy, double spanX, double spanY, double cSize) {
        minX = ox;
        minY = oy;
        cellSize = cSize;
        cols = std::max(1, static_cast<int>(std::ceil(spanX / cSize)));
        rows = std::max(1, static_cast<int>(std::ceil(spanY / cSize)));
        buckets.assign(static_cast<std::size_t>(cols * rows), {});
    }

    int clampCol(double wx) const {
        const int c = static_cast<int>(std::floor((wx - minX) / cellSize));
        return c < 0 ? 0 : (c >= cols ? cols - 1 : c);
    }

    int clampRow(double wy) const {
        const int r = static_cast<int>(std::floor((wy - minY) / cellSize));
        return r < 0 ? 0 : (r >= rows ? rows - 1 : r);
    }

    void insertAabb(int idx, double ax0, double ay0, double ax1, double ay1) {
        const int c0 = clampCol(ax0);
        const int c1 = clampCol(ax1);
        const int r0 = clampRow(ay0);
        const int r1 = clampRow(ay1);
        for (int r = r0; r <= r1; ++r) {
            for (int c = c0; c <= c1; ++c) {
                buckets[static_cast<std::size_t>(r * cols + c)].push_back(idx);
            }
        }
    }

    void insertPoint(int idx, double px, double py, double rad) {
        insertAabb(idx, px - rad, py - rad, px + rad, py + rad);
    }
};

struct StreetDressContext {
    double originX = 0.0;
    double originY = 0.0;
    double totalInTileLengthM = 0.0;
    std::map<std::string, double> districtInTileLengthM;
    std::vector<StreetDressStreetInfo> streets;
    std::vector<StreetDressSegInfo> segments;
    std::vector<StreetDressPlotObb> plots;
    std::vector<StreetDressDoorWay> doors;
    std::vector<StreetDressPointRadius> marketZones;
    std::vector<StreetDressPointRadius> crossings;
    std::vector<StreetDressCrossingInfo> crossingInfos;
    std::vector<StreetDressPointRadius> junctions;
    std::vector<StreetDressJunctionNode> junctionNodes;
    std::vector<StreetDressPointRadius> piers;
    std::vector<StreetDressPointRadius> ramps;
    std::vector<StreetDressViaductSeg> viaducts;
    std::vector<StreetDressPlacedObb> placedProps;

    StreetDressGrid2D segGrid;
    StreetDressGrid2D plotGrid;
    StreetDressGrid2D doorGrid;
    StreetDressGrid2D crossingGrid;
    StreetDressGrid2D junctionGrid;
    StreetDressGrid2D pierGrid;
    StreetDressGrid2D rampGrid;
    StreetDressGrid2D viaductGrid;
    StreetDressGrid2D propGrid;

    bool inTile(double x, double y) const {
        return x >= originX && y >= originY && x < originX + 1000.0 && y < originY + 1000.0;
    }

    bool isMarketZone(double x, double y) const {
        for (const auto &mz : marketZones) {
            const double dx = x - mz.x;
            const double dy = y - mz.y;
            if (dx * dx + dy * dy <= mz.radius * mz.radius) {
                return true;
            }
        }
        return false;
    }

    bool isUnderBridge(double x, double y) const {
        const int c = viaductGrid.clampCol(x);
        const int r = viaductGrid.clampRow(y);
        const auto &bucket = viaductGrid.buckets[static_cast<std::size_t>(r * viaductGrid.cols + c)];
        for (int vi : bucket) {
            const auto &vs = viaducts[static_cast<std::size_t>(vi)];
            const double d2 = streetDressPointToSegDistSq(x, y, vs.x0, vs.y0, vs.x1, vs.y1);
            if (d2 <= vs.halfW * vs.halfW) {
                return true;
            }
        }
        return false;
    }
};

bool streetDressLocateChainage(const StreetDressContext &ctx,
                               const StreetDressStreetInfo &st,
                               double chainageM,
                               int &outSegIdx,
                               double &outU) {
    for (int si : st.segIndices) {
        const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
        if (chainageM >= seg.chainageStart - 1e-4 && chainageM <= seg.chainageStart + seg.lengthM + 1e-4) {
            outSegIdx = si;
            outU = streetDressClamp(chainageM - seg.chainageStart, 0.0, seg.lengthM);
            return true;
        }
    }
    return false;
}

bool streetDressInStreetJunctionCw(const StreetDressStreetInfo &st, double chainageM, double extraM = 0.0) {
    for (const auto &jc : st.junctionClips) {
        if (std::abs(chainageM - jc.chainageM) < jc.cwClearDist + extraM) {
            return true;
        }
    }
    return false;
}

bool streetDressInStreetJunctionPave(const StreetDressStreetInfo &st, double chainageM, double extraM = 0.0) {
    for (const auto &jc : st.junctionClips) {
        if (std::abs(chainageM - jc.chainageM) < jc.paveClearDist + extraM) {
            return true;
        }
    }
    return false;
}

bool streetDressInStreetStopZone(const StreetDressStreetInfo &st, double chainageM) {
    for (const auto &jc : st.junctionClips) {
        if (std::abs(chainageM - jc.chainageM) < jc.stopBarDist) {
            return true;
        }
    }
    return false;
}

bool streetDressInOtherStreetCorridor(const StreetDressContext &ctx,
                                      int ownStreetIdx,
                                      double x,
                                      double y,
                                      double extraPadM) {
    const double q = 14.0 + extraPadM;
    const int c0 = ctx.segGrid.clampCol(x - q);
    const int c1 = ctx.segGrid.clampCol(x + q);
    const int r0 = ctx.segGrid.clampRow(y - q);
    const int r1 = ctx.segGrid.clampRow(y + q);
    for (int row = r0; row <= r1; ++row) {
        for (int col = c0; col <= c1; ++col) {
            const auto &bucket = ctx.segGrid.buckets[static_cast<std::size_t>(row * ctx.segGrid.cols + col)];
            for (int si : bucket) {
                const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
                if (seg.streetIdx == ownStreetIdx || seg.carriagewayHalfW <= 0.01) {
                    continue;
                }
                const double lim = seg.kerbOuterW + extraPadM;
                const double d2 = streetDressPointToSegDistSq(x, y, seg.x0, seg.y0, seg.x1, seg.y1);
                if (d2 < lim * lim) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool streetDressObbOverlapsPlot(const StreetDressContext &ctx,
                                double x,
                                double y,
                                double halfW,
                                double halfD,
                                double cosY,
                                double sinY) {
    const double boundR = std::hypot(halfW, halfD);
    const int c0 = ctx.plotGrid.clampCol(x - boundR);
    const int c1 = ctx.plotGrid.clampCol(x + boundR);
    const int r0 = ctx.plotGrid.clampRow(y - boundR);
    const int r1 = ctx.plotGrid.clampRow(y + boundR);
    for (int row = r0; row <= r1; ++row) {
        for (int col = c0; col <= c1; ++col) {
            const auto &bucket = ctx.plotGrid.buckets[static_cast<std::size_t>(row * ctx.plotGrid.cols + col)];
            for (int pi : bucket) {
                const auto &ob = ctx.plots[static_cast<std::size_t>(pi)];
                const double dx = x - ob.cx;
                const double dy = y - ob.cy;
                const double maxR = ob.boundRadius + boundR + 0.15;
                if (dx * dx + dy * dy > maxR * maxR) {
                    continue;
                }
                if (streetDressObbOverlap2D(x,
                                            y,
                                            halfW + 0.08,
                                            halfD + 0.08,
                                            cosY,
                                            sinY,
                                            ob.cx,
                                            ob.cy,
                                            ob.halfW,
                                            ob.halfD,
                                            ob.axisC,
                                            ob.axisS)) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool streetDressObbViolatesCarriageway(const StreetDressContext &ctx,
                                       double x,
                                       double y,
                                       double halfW,
                                       double halfD,
                                       double cosY,
                                       double sinY) {
    const double boundR = std::hypot(halfW, halfD);
    const double q = boundR + 14.0;
    const int c0 = ctx.segGrid.clampCol(x - q);
    const int c1 = ctx.segGrid.clampCol(x + q);
    const int r0 = ctx.segGrid.clampRow(y - q);
    const int r1 = ctx.segGrid.clampRow(y + q);

    // 9 sample points on the OBB (centre, 4 corners, 4 edge midpoints) ensure exact clearance
    // for long rectangular kerb-aligned props without circular over-rejection.
    const std::array<std::pair<double, double>, 9> samples = {
        std::make_pair(0.0, 0.0),
        std::make_pair(-halfW, -halfD),
        std::make_pair(halfW, -halfD),
        std::make_pair(halfW, halfD),
        std::make_pair(-halfW, halfD),
        std::make_pair(0.0, -halfD),
        std::make_pair(0.0, halfD),
        std::make_pair(-halfW, 0.0),
        std::make_pair(halfW, 0.0)};

    std::array<std::pair<double, double>, 9> worldPts;
    for (std::size_t idx = 0U; idx < 9U; ++idx) {
        const double lx = samples[idx].first;
        const double ly = samples[idx].second;
        worldPts[idx] = {x + lx * cosY - ly * sinY, y + lx * sinY + ly * cosY};
    }

    for (int row = r0; row <= r1; ++row) {
        for (int col = c0; col <= c1; ++col) {
            const auto &bucket = ctx.segGrid.buckets[static_cast<std::size_t>(row * ctx.segGrid.cols + col)];
            for (int si : bucket) {
                const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
                if (seg.carriagewayHalfW <= 0.01) {
                    continue;
                }
                const double quickLim = seg.carriagewayHalfW + boundR + 0.10;
                if (streetDressPointToSegDistSq(x, y, seg.x0, seg.y0, seg.x1, seg.y1) >= quickLim * quickLim) {
                    continue;
                }
                const double strictLim = seg.carriagewayHalfW + 0.08;
                const double strictLim2 = strictLim * strictLim;
                for (const auto &[wx, wy] : worldPts) {
                    if (streetDressPointToSegDistSq(wx, wy, seg.x0, seg.y0, seg.x1, seg.y1) < strictLim2) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

bool streetDressViolatesDoors(const StreetDressContext &ctx,
                              double x,
                              double y,
                              double radius,
                              double minDoorDist) {
    const double doorLimit = std::max(minDoorDist, 2.0) + radius;
    const double pathLimit = 0.90 + radius;
    const double queryR = std::max(doorLimit, pathLimit) + 2.0;
    const int c0 = ctx.doorGrid.clampCol(x - queryR);
    const int c1 = ctx.doorGrid.clampCol(x + queryR);
    const int r0 = ctx.doorGrid.clampRow(y - queryR);
    const int r1 = ctx.doorGrid.clampRow(y + queryR);
    for (int row = r0; row <= r1; ++row) {
        for (int col = c0; col <= c1; ++col) {
            const auto &bucket = ctx.doorGrid.buckets[static_cast<std::size_t>(row * ctx.doorGrid.cols + col)];
            for (int di : bucket) {
                const auto &dw = ctx.doors[static_cast<std::size_t>(di)];
                const double dx = x - dw.doorX;
                const double dy = y - dw.doorY;
                if (dx * dx + dy * dy < doorLimit * doorLimit) {
                    return true;
                }
                const double d2 = streetDressPointToSegDistSq(x, y, dw.doorX, dw.doorY, dw.kerbX, dw.kerbY);
                if (d2 < pathLimit * pathLimit) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool streetDressViolatesPoints(const StreetDressGrid2D &grid,
                               const std::vector<StreetDressPointRadius> &pts,
                               double x,
                               double y,
                               double radius,
                               double extraClearance) {
    const double q = radius + extraClearance + 5.0;
    const int c0 = grid.clampCol(x - q);
    const int c1 = grid.clampCol(x + q);
    const int r0 = grid.clampRow(y - q);
    const int r1 = grid.clampRow(y + q);
    for (int row = r0; row <= r1; ++row) {
        for (int col = c0; col <= c1; ++col) {
            const auto &bucket = grid.buckets[static_cast<std::size_t>(row * grid.cols + col)];
            for (int idx : bucket) {
                const auto &pt = pts[static_cast<std::size_t>(idx)];
                const double limit = pt.radius + radius + extraClearance;
                const double dx = x - pt.x;
                const double dy = y - pt.y;
                if (dx * dx + dy * dy < limit * limit) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool streetDressObbOverlapsProps(const StreetDressContext &ctx,
                                 double x,
                                 double y,
                                 double halfW,
                                 double halfD,
                                 double cosY,
                                 double sinY,
                                 bool isFlush,
                                 bool isOverhead) {
    const double boundR = std::hypot(halfW, halfD);
    const double q = boundR + 4.5;
    const int c0 = ctx.propGrid.clampCol(x - q);
    const int c1 = ctx.propGrid.clampCol(x + q);
    const int r0 = ctx.propGrid.clampRow(y - q);
    const int r1 = ctx.propGrid.clampRow(y + q);
    for (int row = r0; row <= r1; ++row) {
        for (int col = c0; col <= c1; ++col) {
            const auto &bucket = ctx.propGrid.buckets[static_cast<std::size_t>(row * ctx.propGrid.cols + col)];
            for (int idx : bucket) {
                const auto &other = ctx.placedProps[static_cast<std::size_t>(idx)];
                if (other.isFlush != isFlush || other.isOverhead != isOverhead) {
                    continue;
                }
                const double maxR = other.boundRadius + boundR + 0.08;
                const double dx = x - other.x;
                const double dy = y - other.y;
                if (dx * dx + dy * dy >= maxR * maxR) {
                    continue;
                }
                if (streetDressObbOverlap2D(x,
                                            y,
                                            halfW + 0.04,
                                            halfD + 0.04,
                                            cosY,
                                            sinY,
                                            other.x,
                                            other.y,
                                            other.halfW + 0.04,
                                            other.halfD + 0.04,
                                            other.cosY,
                                            other.sinY)) {
                    return true;
                }
            }
        }
    }
    return false;
}

struct StreetDressPatchSample {
    std::string primaryLayer;
    std::string secondaryLayer;
    double blendWeight = 0.0;
};

std::size_t streetDressPickCycleSlot(std::size_t poolCount, std::int64_t patchIdx, std::uint64_t seed) {
    if (poolCount <= 1U) {
        return 0U;
    }
    const std::int64_t n = static_cast<std::int64_t>(poolCount);
    const std::int64_t cycle = patchIdx >= 0 ? (patchIdx / n) : ((patchIdx - n + 1) / n);
    const std::size_t slot = static_cast<std::size_t>(((patchIdx % n) + n) % n);

    std::vector<std::size_t> order(poolCount);
    for (std::size_t idx = 0U; idx < poolCount; ++idx) {
        order[idx] = idx;
    }
    Rng shufRng(splitMix64(seed ^ (static_cast<std::uint64_t>(cycle) * 0x9E3779B97F4A7C15ULL)), 77ULL);
    for (std::size_t idx = poolCount - 1U; idx > 0U; --idx) {
        const std::size_t swapIdx = static_cast<std::size_t>(shufRng.below(static_cast<std::uint32_t>(idx + 1U)));
        std::swap(order[idx], order[swapIdx]);
    }
    return order[slot];
}

// Soft ~18 m patch blend: continuous smoothstep envelope over a wide 44% transition band
// so asphalt variants crossfade organically instead of snapping at hard rectangle edges.
StreetDressPatchSample streetDressSampleSoftPatch(const std::vector<std::string> &pool,
                                                  double chainageM,
                                                  double patchSpanM,
                                                  std::uint64_t seed) {
    StreetDressPatchSample sample;
    if (pool.empty()) {
        return sample;
    }
    if (pool.size() == 1U) {
        sample.primaryLayer = pool[0];
        sample.secondaryLayer = pool[0];
        sample.blendWeight = 0.0;
        return sample;
    }
    const double span = std::max(12.0, patchSpanM);
    const double phase = streetDressUnitHash(splitMix64(seed)) * 6.283185307179586;
    const double warpedCh = chainageM + 1.4 * std::sin(chainageM * 0.045 + phase);
    const double scaled = warpedCh / span;
    const std::int64_t patchIdx = static_cast<std::int64_t>(std::floor(scaled));
    const double localFrac = scaled - static_cast<double>(patchIdx);

    const std::size_t primaryIdx = streetDressPickCycleSlot(pool.size(), patchIdx, seed);
    const std::int64_t neighborPatch = localFrac < 0.5 ? (patchIdx - 1) : (patchIdx + 1);
    std::size_t secondaryIdx = streetDressPickCycleSlot(pool.size(), neighborPatch, seed);
    if (secondaryIdx == primaryIdx) {
        secondaryIdx = (primaryIdx + 1U) % pool.size();
    }

    double blend = 0.0;
    const double edgeZone = 0.44;
    if (localFrac < edgeZone) {
        const double t = streetDressClamp(1.0 - localFrac / edgeZone, 0.0, 1.0);
        blend = 0.5 * t * t * (3.0 - 2.0 * t);
    } else if (localFrac > 1.0 - edgeZone) {
        const double t = streetDressClamp((localFrac - (1.0 - edgeZone)) / edgeZone, 0.0, 1.0);
        blend = 0.5 * t * t * (3.0 - 2.0 * t);
    }

    sample.primaryLayer = pool[primaryIdx];
    sample.secondaryLayer = pool[secondaryIdx];
    sample.blendWeight = streetDressRound3(blend);
    return sample;
}

// Coherent street sub-pool: picks 6 closely-related scans from the family pool for one street
// so a whole street keeps a consistent dark asphalt base with wear variants (never a patchwork quilt)
// while guaranteeing <= 25% max single-variant share on long streets.
std::vector<std::string> streetDressSelectStreetSubPool(const std::vector<std::string> &fullPool,
                                                        std::size_t targetSize,
                                                        std::uint64_t streetSeed) {
    if (fullPool.size() <= targetSize) {
        return fullPool;
    }
    std::vector<std::string> copy = fullPool;
    Rng subRng(splitMix64(streetSeed ^ 0x517CC1B727220A95ULL), 13ULL);
    for (std::size_t idx = copy.size() - 1U; idx > 0U; --idx) {
        const std::size_t j = static_cast<std::size_t>(subRng.below(static_cast<std::uint32_t>(idx + 1U)));
        std::swap(copy[idx], copy[j]);
    }
    copy.resize(targetSize);
    return copy;
}

// Frontage selector: one clean paving type per plot/block frontage, changing only at plot boundaries.
StreetDressPatchSample streetDressSampleFrontage(const std::vector<std::string> &pool,
                                                 const std::vector<double> &breaks,
                                                 double chainageM,
                                                 std::uint64_t seed) {
    StreetDressPatchSample sample;
    if (pool.empty()) {
        return sample;
    }
    if (pool.size() == 1U) {
        sample.primaryLayer = pool[0];
        sample.secondaryLayer = pool[0];
        sample.blendWeight = 0.0;
        return sample;
    }
    std::int64_t bayIdx = 0;
    if (breaks.size() >= 2U) {
        auto it = std::upper_bound(breaks.begin(), breaks.end(), chainageM);
        bayIdx = std::max<std::int64_t>(0, static_cast<std::int64_t>(it - breaks.begin()) - 1);
    } else {
        bayIdx = static_cast<std::int64_t>(std::floor(chainageM / 28.0));
    }
    const std::size_t primaryIdx = streetDressPickCycleSlot(pool.size(), bayIdx, seed);
    std::size_t secondaryIdx = streetDressPickCycleSlot(pool.size(), bayIdx + 1, seed);
    if (secondaryIdx == primaryIdx) {
        secondaryIdx = (primaryIdx + 1U) % pool.size();
    }
    sample.primaryLayer = pool[primaryIdx];
    sample.secondaryLayer = pool[secondaryIdx];
    // Clean stone joint at plot boundary (no muddy mid-frontage swaps).
    sample.blendWeight = 0.0;
    return sample;
}

std::vector<std::string> streetDressResolveLayerPool(const StreetDressRules &rules,
                                                     const std::vector<std::string> &groupIds,
                                                     std::string &outPrimaryGroup) {
    std::vector<std::string> result;
    std::set<std::string> seen;
    for (const auto &gid : groupIds) {
        auto it = rules.variantGroups.find(gid);
        if (it == rules.variantGroups.end()) {
            continue;
        }
        if (outPrimaryGroup.empty()) {
            outPrimaryGroup = gid;
        }
        for (const auto &lid : it->second.layers) {
            if (rules.layers.contains(lid) && !seen.contains(lid)) {
                seen.insert(lid);
                result.push_back(lid);
            }
        }
    }
    if (result.empty() && !rules.layers.empty()) {
        outPrimaryGroup = rules.variantGroups.empty() ? "default" : rules.variantGroups.begin()->first;
        for (const auto &[lid, layerInfo] : rules.layers) {
            (void)layerInfo;
            result.push_back(lid);
            if (result.size() >= 8U) {
                break;
            }
        }
    }
    return result;
}

const StreetKindSection &streetDressFindSection(const StreetDressRules &rules,
                                                const std::string &kind,
                                                const StreetKindSection &fallback) {
    auto it = rules.roadKinds.find(kind);
    if (it != rules.roadKinds.end()) {
        return it->second;
    }
    auto stIt = rules.roadKinds.find("Street");
    if (stIt != rules.roadKinds.end()) {
        return stIt->second;
    }
    return fallback;
}

double streetDressLookupMult(const std::map<std::string, double> &table,
                             const std::string &key,
                             double fallback) {
    auto it = table.find(key);
    return it == table.end() ? fallback : it->second;
}

bool streetDressCanLight(const StreetPropRule &rule, int hour) {
    if (!rule.light.emitsLight) {
        return false;
    }
    if (rule.dayNight == "always") {
        return true;
    }
    const int wrappedHour = ((hour % 24) + 24) % 24;
    return wrappedHour >= 18 || wrappedHour < 6;
}

bool streetDressCanPlaceProp(const StreetDressContext &ctx,
                             const StreetPropRule &rule,
                             double x,
                             double y,
                             double halfW,
                             double halfD,
                             double cosY,
                             double sinY,
                             bool isFlush,
                             bool isOverhead,
                             bool isJunctionCorner,
                             bool isCrossingSign) {
    if (!ctx.inTile(x, y)) {
        return false;
    }
    const double effRadius = std::max(halfW, halfD);
    if (!isFlush && !isOverhead) {
        if (rule.forbidCarriageway &&
            streetDressObbViolatesCarriageway(ctx, x, y, halfW, halfD, cosY, sinY)) {
            return false;
        }
        if (streetDressObbOverlapsPlot(ctx, x, y, halfW, halfD, cosY, sinY)) {
            return false;
        }
        if (streetDressViolatesDoors(ctx, x, y, effRadius, rule.minDistDoorM)) {
            return false;
        }
        const double crossClear = isCrossingSign ? 0.5 : std::max(0.6, rule.minDistCrossingM - 0.8);
        if (streetDressViolatesPoints(ctx.crossingGrid, ctx.crossings, x, y, effRadius, crossClear)) {
            return false;
        }
        if (!isJunctionCorner && !isCrossingSign &&
            streetDressViolatesPoints(ctx.junctionGrid, ctx.junctions, x, y, effRadius, 0.4)) {
            return false;
        }
        if (streetDressViolatesPoints(ctx.pierGrid, ctx.piers, x, y, effRadius, rule.minDistPierM)) {
            return false;
        }
        if (streetDressViolatesPoints(ctx.rampGrid, ctx.ramps, x, y, effRadius, rule.minDistRampM)) {
            return false;
        }
    } else if (isFlush) {
        if (rule.forbidCarriageway &&
            streetDressObbViolatesCarriageway(ctx, x, y, halfW, halfD, cosY, sinY)) {
            return false;
        }
        if (streetDressObbOverlapsPlot(ctx, x, y, halfW, halfD, cosY, sinY)) {
            return false;
        }
        if (streetDressViolatesPoints(ctx.pierGrid, ctx.piers, x, y, effRadius, 1.0)) {
            return false;
        }
    }
    if (streetDressObbOverlapsProps(ctx, x, y, halfW, halfD, cosY, sinY, isFlush, isOverhead)) {
        return false;
    }
    return true;
}

bool streetDressEmitProp(StreetDressContext &ctx,
                         const Json &tile,
                         const StreetDressRules &rules,
                         StreetDressOutput &out,
                         const StreetPropRule &rule,
                         const std::string &streetId,
                         const std::string &district,
                         const std::string &clusterId,
                         double x,
                         double y,
                         double kerbRaiseM,
                         double yawDeg,
                         double scale,
                         int hour,
                         bool isJunctionCorner,
                         bool isCrossingSign,
                         int &litCount,
                         std::map<std::string, int> &districtLitCount,
                         const std::map<std::string, int> &districtLitCap) {
    if (static_cast<int>(out.props.size()) >= rules.maxPropsPerTile) {
        return false;
    }
    if (streetDressIsForbiddenProp(rule.id, rule.meshSource, rules.forbiddenPieces)) {
        return false;
    }
    const bool isFlush =
        (rule.placementZone == "gutter_flush" || rule.placementZone == "carriageway_flush" ||
         rule.snapMode == "gutter_invert" || rule.snapMode == "flush_road" ||
         rule.id == "ThalassaTreeGratePit" || rule.id == "ThalassaTrenchDuctPlate");
    const bool isOverhead =
        (rule.placementZone == "overhead_span" || rule.placementZone == "wall_mount" ||
         rule.snapMode == "overhead_height" || rule.snapMode == "wall_height" || rule.mountOffsetZM > 0.05);

    const double scaledW = rule.footprintW * scale;
    const double scaledD = rule.footprintD * scale;
    const double halfW = 0.5 * scaledW;
    const double halfD = 0.5 * scaledD;
    const double normYaw = streetDressWrapDeg(yawDeg);
    const double yawRad = normYaw * kStreetDressDegToRad;
    const double cosY = std::cos(yawRad);
    const double sinY = std::sin(yawRad);

    if (!streetDressCanPlaceProp(ctx,
                                 rule,
                                 x,
                                 y,
                                 halfW,
                                 halfD,
                                 cosY,
                                 sinY,
                                 isFlush,
                                 isOverhead,
                                 isJunctionCorner,
                                 isCrossingSign)) {
        return false;
    }

    const double baseHillZ = sampleStreetGroundZ(tile, x, y);
    double groundZ = baseHillZ;
    if (rule.snapMode == "pavement_top") {
        groundZ = baseHillZ + kerbRaiseM;
    } else if (rule.snapMode == "gutter_invert") {
        groundZ = baseHillZ - 0.02;
    }

    const double mountZ = rule.mountOffsetZM;
    bool lit = streetDressCanLight(rule, hour);
    if (lit) {
        const auto capIt = districtLitCap.find(district);
        const int dCap = capIt == districtLitCap.end() ? rules.maxLitPropsPerTile : capIt->second;
        if (litCount >= rules.maxLitPropsPerTile || districtLitCount[district] >= dCap) {
            lit = false;
        } else {
            ++litCount;
            districtLitCount[district] += 1;
        }
    }

    StreetPropInstance inst;
    inst.propId = rule.id;
    inst.meshSource = rule.meshSource;
    inst.category = rule.category;
    inst.streetId = streetId;
    inst.district = district;
    inst.clusterId = clusterId;
    inst.x = streetDressRound3(x);
    inst.y = streetDressRound3(y);
    inst.groundZ = streetDressRound3(groundZ);
    inst.mountOffsetZ = streetDressRound3(mountZ);
    inst.z = streetDressRound3(groundZ + mountZ);
    inst.yawDeg = streetDressRound3(normYaw);
    inst.scale = streetDressRound3(scale);
    inst.footprintW = streetDressRound3(scaledW);
    inst.footprintD = streetDressRound3(scaledD);
    inst.footprintH = streetDressRound3(rule.footprintH * scale);
    inst.isFlush = isFlush;
    inst.isOverhead = isOverhead;
    inst.lit = lit;
    inst.lightKelvin = lit ? rule.light.kelvin : 0;
    inst.lightLumens = lit ? rule.light.lumens : 0;
    inst.lightChannel = lit ? rule.light.channel : "";

    const double boundR = std::hypot(halfW, halfD);
    const int placedIdx = static_cast<int>(ctx.placedProps.size());
    ctx.placedProps.push_back({inst.x, inst.y, halfW, halfD, cosY, sinY, boundR, isFlush, isOverhead});
    ctx.propGrid.insertPoint(placedIdx, inst.x, inst.y, boundR);
    out.props.push_back(std::move(inst));
    return true;
}

void streetDressBuildFrontageBreaks(const StreetDressContext &ctx,
                                    StreetDressStreetInfo &st,
                                    int side,
                                    std::vector<double> &outBreaks) {
    outBreaks.clear();
    outBreaks.push_back(0.0);
    outBreaks.push_back(st.totalLengthM);
    for (const auto &jc : st.junctionClips) {
        outBreaks.push_back(streetDressClamp(jc.chainageM - jc.paveClearDist, 0.0, st.totalLengthM));
        outBreaks.push_back(streetDressClamp(jc.chainageM + jc.paveClearDist, 0.0, st.totalLengthM));
    }

    const double sSign = static_cast<double>(side);
    for (int si : st.segIndices) {
        const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
        const double pad = seg.totalHalfW + 22.0;
        const int c0 = ctx.plotGrid.clampCol(std::min(seg.x0, seg.x1) - pad);
        const int c1 = ctx.plotGrid.clampCol(std::max(seg.x0, seg.x1) + pad);
        const int r0 = ctx.plotGrid.clampRow(std::min(seg.y0, seg.y1) - pad);
        const int r1 = ctx.plotGrid.clampRow(std::max(seg.y0, seg.y1) + pad);
        std::set<int> seenPlots;
        for (int row = r0; row <= r1; ++row) {
            for (int col = c0; col <= c1; ++col) {
                const auto &bucket =
                    ctx.plotGrid.buckets[static_cast<std::size_t>(row * ctx.plotGrid.cols + col)];
                for (int pi : bucket) {
                    if (seenPlots.contains(pi)) {
                        continue;
                    }
                    seenPlots.insert(pi);
                    const auto &ob = ctx.plots[static_cast<std::size_t>(pi)];
                    const double rx = ob.cx - seg.x0;
                    const double ry = ob.cy - seg.y0;
                    const double along = rx * seg.tx + ry * seg.ty;
                    const double across = rx * seg.nx + ry * seg.ny;
                    if (across * sSign <= 0.0) {
                        continue;
                    }
                    const double latDist = std::abs(across);
                    if (latDist > seg.totalHalfW + ob.boundRadius + 10.0) {
                        continue;
                    }
                    const double spanAlong = ob.halfW * std::abs(ob.axisC * seg.tx + ob.axisS * seg.ty) +
                                             ob.halfD * std::abs(-ob.axisS * seg.tx + ob.axisC * seg.ty);
                    const double chA = seg.chainageStart + along - spanAlong;
                    const double chB = seg.chainageStart + along + spanAlong;
                    if (chB > 0.0 && chA < st.totalLengthM) {
                        outBreaks.push_back(streetDressClamp(chA, 0.0, st.totalLengthM));
                        outBreaks.push_back(streetDressClamp(chB, 0.0, st.totalLengthM));
                    }
                }
            }
        }
    }

    std::sort(outBreaks.begin(), outBreaks.end());
    std::vector<double> filtered;
    filtered.reserve(outBreaks.size());
    for (double val : outBreaks) {
        if (filtered.empty() || val - filtered.back() >= 14.0) {
            filtered.push_back(val);
        }
    }
    if (filtered.back() < st.totalLengthM - 1.0) {
        filtered.push_back(st.totalLengthM);
    }

    // Subdivide very long unplotted or megablock frontages (> 32 m) into ~24 m architectural bays
    // so long streets keep clean per-frontage paving while never exceeding 25% single-scan share.
    std::vector<double> finalBreaks;
    finalBreaks.push_back(filtered.front());
    for (std::size_t idx = 1U; idx < filtered.size(); ++idx) {
        const double prev = filtered[idx - 1U];
        const double cur = filtered[idx];
        const double span = cur - prev;
        if (span > 32.0) {
            const int subs = std::max(2, static_cast<int>(std::round(span / 24.0)));
            for (int k = 1; k < subs; ++k) {
                finalBreaks.push_back(prev + span * (static_cast<double>(k) / static_cast<double>(subs)));
            }
        }
        finalBreaks.push_back(cur);
    }
    outBreaks = std::move(finalBreaks);
}

void streetDressBuildContext(const Json &tile, const StreetDressRules &rules, StreetDressContext &ctx) {
    if (tile.contains("origin") && tile["origin"].is_array() && tile["origin"].size() >= 2) {
        ctx.originX = tile["origin"][0].get<double>();
        ctx.originY = tile["origin"][1].get<double>();
    }
    const double pad = 40.0;
    const double span = 1000.0 + 2.0 * pad;
    ctx.segGrid.init(ctx.originX - pad, ctx.originY - pad, span, span, 25.0);
    ctx.plotGrid.init(ctx.originX - pad, ctx.originY - pad, span, span, 25.0);
    ctx.doorGrid.init(ctx.originX - pad, ctx.originY - pad, span, span, 25.0);
    ctx.crossingGrid.init(ctx.originX - pad, ctx.originY - pad, span, span, 25.0);
    ctx.junctionGrid.init(ctx.originX - pad, ctx.originY - pad, span, span, 25.0);
    ctx.pierGrid.init(ctx.originX - pad, ctx.originY - pad, span, span, 25.0);
    ctx.rampGrid.init(ctx.originX - pad, ctx.originY - pad, span, span, 25.0);
    ctx.viaductGrid.init(ctx.originX - pad, ctx.originY - pad, span, span, 25.0);
    ctx.propGrid.init(ctx.originX - pad, ctx.originY - pad, span, span, 8.0);

    StreetKindSection fallbackSection;

    // 1. Parse plots, doorway approaches, and market sub-zones.
    if (tile.contains("plots") && tile["plots"].is_object()) {
        for (const auto &[pid, p] : tile["plots"].items()) {
            (void)pid;
            if (!p.is_object() || !p.contains("x") || !p.contains("y") || !p.contains("w") ||
                !p.contains("d")) {
                continue;
            }
            StreetDressPlotObb ob;
            ob.cx = p["x"].get<double>();
            ob.cy = p["y"].get<double>();
            ob.halfW = 0.5 * p["w"].get<double>();
            ob.halfD = 0.5 * p["d"].get<double>();
            if (p.contains("axis") && p["axis"].is_array() && p["axis"].size() >= 2) {
                ob.axisC = p["axis"][0].get<double>() / 1000000.0;
                ob.axisS = p["axis"][1].get<double>() / 1000000.0;
            }
            ob.boundRadius = std::hypot(ob.halfW, ob.halfD);
            const int plotIdx = static_cast<int>(ctx.plots.size());
            ctx.plots.push_back(ob);
            ctx.plotGrid.insertPoint(plotIdx, ob.cx, ob.cy, ob.boundRadius + 1.0);

            if (p.contains("walk") && p["walk"].is_array() && p["walk"].size() >= 2 &&
                p["walk"][0].is_array() && p["walk"][0].size() >= 2 && p["walk"][1].is_array() &&
                p["walk"][1].size() >= 2) {
                StreetDressDoorWay dw;
                dw.doorX = p["walk"][0][0].get<double>();
                dw.doorY = p["walk"][0][1].get<double>();
                dw.kerbX = p["walk"][1][0].get<double>();
                dw.kerbY = p["walk"][1][1].get<double>();
                const int doorIdx = static_cast<int>(ctx.doors.size());
                ctx.doors.push_back(dw);
                ctx.doorGrid.insertAabb(doorIdx,
                                        std::min(dw.doorX, dw.kerbX) - 3.5,
                                        std::min(dw.doorY, dw.kerbY) - 3.5,
                                        std::max(dw.doorX, dw.kerbX) + 3.5,
                                        std::max(dw.doorY, dw.kerbY) + 3.5);
            }

            const std::string pType = streetDressReadString(p, "type", "");
            if (pType == "NightMarket" || pType == "FishMarket" || pType == "Bazaar" ||
                pType == "BoatMarket") {
                ctx.marketZones.push_back({ob.cx, ob.cy, ob.boundRadius + 45.0});
            }
        }
    }

    // 2. Parse elevated routes, viaduct spans, bridge piers and ramp touchdown zones.
    if (tile.contains("routes") && tile["routes"].is_object()) {
        for (const auto &[rid, r] : tile["routes"].items()) {
            (void)rid;
            if (!r.is_object()) {
                continue;
            }
            const std::string rKind = streetDressReadString(r, "kind", "");
            const double rHalfW = 0.5 * streetDressReadDouble(r, "width", 18.0);
            if ((rKind == "Expressway" || rKind == "Maglev" || rKind == "Ramp") && r.contains("points") &&
                r["points"].is_array() && r["points"].size() >= 2) {
                const auto &pts = r["points"];
                for (std::size_t idx = 1U; idx < pts.size(); ++idx) {
                    if (!pts[idx - 1U].is_array() || pts[idx - 1U].size() < 2 || !pts[idx].is_array() ||
                        pts[idx].size() < 2) {
                        continue;
                    }
                    StreetDressViaductSeg vs;
                    vs.x0 = pts[idx - 1U][0].get<double>();
                    vs.y0 = pts[idx - 1U][1].get<double>();
                    vs.x1 = pts[idx][0].get<double>();
                    vs.y1 = pts[idx][1].get<double>();
                    vs.halfW = rHalfW + 3.0;
                    const int vIdx = static_cast<int>(ctx.viaducts.size());
                    ctx.viaducts.push_back(vs);
                    ctx.viaductGrid.insertAabb(vIdx,
                                               std::min(vs.x0, vs.x1) - vs.halfW,
                                               std::min(vs.y0, vs.y1) - vs.halfW,
                                               std::max(vs.x0, vs.x1) + vs.halfW,
                                               std::max(vs.y0, vs.y1) + vs.halfW);
                }
                if (rKind == "Ramp") {
                    const auto &endPt = pts.back();
                    if (endPt.is_array() && endPt.size() >= 2) {
                        const double rx = endPt[0].get<double>();
                        const double ry = endPt[1].get<double>();
                        const int rampIdx = static_cast<int>(ctx.ramps.size());
                        ctx.ramps.push_back({rx, ry, 7.0});
                        ctx.rampGrid.insertPoint(rampIdx, rx, ry, 9.0);
                    }
                }
            }
            if (r.contains("fixtures") && r["fixtures"].is_array()) {
                for (const auto &fix : r["fixtures"]) {
                    if (!fix.is_array() || fix.size() < 4 || !fix[0].is_string()) {
                        continue;
                    }
                    const std::string mesh = fix[0].get<std::string>();
                    const double fx = fix[1].get<double>();
                    const double fy = fix[2].get<double>();
                    if (mesh == "CT_X_Pier" || mesh == "CT_X_MagPier") {
                        const double pr = mesh == "CT_X_Pier" ? 3.2 : 2.0;
                        const int pierIdx = static_cast<int>(ctx.piers.size());
                        ctx.piers.push_back({fx, fy, pr});
                        ctx.pierGrid.insertPoint(pierIdx, fx, fy, pr + 2.0);
                    } else if (mesh == "CT_P_GuardBooth" || mesh == "CT_P_BoomBarrier") {
                        const int rampIdx = static_cast<int>(ctx.ramps.size());
                        ctx.ramps.push_back({fx, fy, 4.5});
                        ctx.rampGrid.insertPoint(rampIdx, fx, fy, 6.0);
                    }
                }
            }
        }
    }

    // 3. Parse streets, compute exact in-tile lengths, and build segment spatial index.
    if (tile.contains("streets") && tile["streets"].is_object()) {
        for (const auto &[sid, s] : tile["streets"].items()) {
            if (!s.is_object() || !s.contains("points") || !s["points"].is_array() ||
                s["points"].size() < 2U) {
                continue;
            }
            StreetDressStreetInfo st;
            st.streetIdx = static_cast<int>(ctx.streets.size());
            st.id = sid;
            st.district = streetDressReadString(s, "district", "CC");
            st.kind = streetDressReadString(s, "kind", "Street");
            st.closed = streetDressReadBool(s, "closed", false);
            const auto &sec = streetDressFindSection(rules, st.kind, fallbackSection);
            st.widthM = streetDressReadDouble(s, "width", sec.totalWidthM);
            st.kerbs = sec.kerbs;
            st.kerbHeightM = sec.kerbs ? sec.kerbHeightM : 0.0;
            st.autoCrossings = sec.autoCrossings;

            if (sec.carriagewayM <= 0.01) {
                st.carriagewayHalfW = 0.0;
                st.gutterW = 0.0;
                st.kerbW = 0.0;
                st.pavementEachW = 0.5 * st.widthM;
            } else {
                const double scaleW = st.widthM / std::max(1.0, sec.totalWidthM);
                st.carriagewayHalfW = 0.5 * sec.carriagewayM * std::min(1.0, scaleW);
                st.gutterW = sec.gutterM * std::min(1.0, scaleW);
                st.kerbW = sec.kerbM * std::min(1.0, scaleW);
                st.pavementEachW =
                    std::max(0.85, 0.5 * st.widthM - st.carriagewayHalfW - st.gutterW - st.kerbW);
            }

            double chainage = 0.0;
            double inTileLen = 0.0;
            const auto &pts = s["points"];
            for (std::size_t idx = 1U; idx < pts.size(); ++idx) {
                if (!pts[idx - 1U].is_array() || pts[idx - 1U].size() < 2 || !pts[idx].is_array() ||
                    pts[idx].size() < 2) {
                    continue;
                }
                const double x0 = pts[idx - 1U][0].get<double>();
                const double y0 = pts[idx - 1U][1].get<double>();
                const double x1 = pts[idx][0].get<double>();
                const double y1 = pts[idx][1].get<double>();
                const double dx = x1 - x0;
                const double dy = y1 - y0;
                const double len = std::hypot(dx, dy);
                if (len < 0.25) {
                    continue;
                }
                StreetDressSegInfo seg;
                seg.streetIdx = st.streetIdx;
                seg.x0 = x0;
                seg.y0 = y0;
                seg.x1 = x1;
                seg.y1 = y1;
                seg.tx = dx / len;
                seg.ty = dy / len;
                seg.nx = -seg.ty;
                seg.ny = seg.tx;
                seg.yawDeg = std::atan2(seg.ty, seg.tx) * kStreetDressRadToDeg;
                seg.lengthM = len;
                seg.chainageStart = chainage;
                seg.carriagewayHalfW = st.carriagewayHalfW;
                seg.gutterOuterW = st.carriagewayHalfW + st.gutterW;
                seg.kerbOuterW = seg.gutterOuterW + st.kerbW;
                seg.totalHalfW = seg.kerbOuterW + st.pavementEachW;
                seg.kerbHeightM = st.kerbHeightM;

                const int segIdx = static_cast<int>(ctx.segments.size());
                ctx.segments.push_back(seg);
                st.segIndices.push_back(segIdx);
                const double envPad = seg.totalHalfW + 2.0;
                ctx.segGrid.insertAabb(segIdx,
                                       std::min(x0, x1) - envPad,
                                       std::min(y0, y1) - envPad,
                                       std::max(x0, x1) + envPad,
                                       std::max(y0, y1) + envPad);
                chainage += len;
                inTileLen += streetDressClipSegLenToTile(x0, y0, x1, y1, ctx.originX, ctx.originY);
            }
            st.totalLengthM = chainage;
            st.inTileLengthM = inTileLen;

            // Pre-register existing street fixtures from citygen so we never overlap them.
            if (s.contains("fixtures") && s["fixtures"].is_array()) {
                for (const auto &fix : s["fixtures"]) {
                    if (!fix.is_array() || fix.size() < 5 || !fix[0].is_string()) {
                        continue;
                    }
                    const std::string mesh = fix[0].get<std::string>();
                    const double ax = fix[1].get<double>();
                    const double ay = fix[2].get<double>();
                    const double yawRad = fix[4].get<double>() * kStreetDressDegToRad;
                    const double latOff = fix.size() >= 8 ? fix[7].get<double>() : 0.0;
                    const double fx = ax - std::sin(yawRad) * latOff;
                    const double fy = ay + std::cos(yawRad) * latOff;
                    const bool fixFlush = (mesh == "UR_Inlet" || mesh == "UR_Pit");
                    const bool fixOverhead = (mesh == "UR_CrossWire" || mesh == "UR_Palm");
                    const double fr = mesh == "CT_P_Transformer" ? 1.8 : 0.65;
                    const int pIdx = static_cast<int>(ctx.placedProps.size());
                    ctx.placedProps.push_back({fx, fy, fr, fr, 1.0, 0.0, fr * 1.42, fixFlush, fixOverhead});
                    ctx.propGrid.insertPoint(pIdx, fx, fy, fr * 1.42);
                }
            }

            if (!st.segIndices.empty()) {
                ctx.totalInTileLengthM += st.inTileLengthM;
                ctx.districtInTileLengthM[st.district] += st.inTileLengthM;
                ctx.streets.push_back(std::move(st));
            }
        }
    }

    // Tag streets that pass through market or under-bridge zones.
    for (auto &st : ctx.streets) {
        for (int si : st.segIndices) {
            const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
            const int probes = std::max(2, static_cast<int>(std::ceil(seg.lengthM / 12.0)));
            for (int k = 0; k <= probes; ++k) {
                const double t = static_cast<double>(k) / static_cast<double>(probes);
                const double px = seg.x0 + (seg.x1 - seg.x0) * t;
                const double py = seg.y0 + (seg.y1 - seg.y0) * t;
                if (!ctx.inTile(px, py)) {
                    continue;
                }
                if (ctx.isMarketZone(px, py)) {
                    st.hasMarketZone = true;
                }
                if (ctx.isUnderBridge(px, py)) {
                    st.hasUnderBridge = true;
                }
            }
        }
    }

    // 4. Detect street junctions (crossing + T-junctions) and cluster into unified junction nodes.
    struct StreetDressRawHit {
        double x = 0.0;
        double y = 0.0;
    };
    std::vector<StreetDressRawHit> rawHits;
    const std::size_t segCount = ctx.segments.size();
    for (std::size_t aIdx = 0U; aIdx < segCount; ++aIdx) {
        const auto &segA = ctx.segments[aIdx];
        const double searchPad = segA.totalHalfW + 6.0;
        const int c0 = ctx.segGrid.clampCol(std::min(segA.x0, segA.x1) - searchPad);
        const int c1 = ctx.segGrid.clampCol(std::max(segA.x0, segA.x1) + searchPad);
        const int r0 = ctx.segGrid.clampRow(std::min(segA.y0, segA.y1) - searchPad);
        const int r1 = ctx.segGrid.clampRow(std::max(segA.y0, segA.y1) + searchPad);
        std::set<int> tested;
        for (int row = r0; row <= r1; ++row) {
            for (int col = c0; col <= c1; ++col) {
                const auto &bucket =
                    ctx.segGrid.buckets[static_cast<std::size_t>(row * ctx.segGrid.cols + col)];
                for (int bIdx : bucket) {
                    if (bIdx <= static_cast<int>(aIdx) || tested.contains(bIdx)) {
                        continue;
                    }
                    tested.insert(bIdx);
                    const auto &segB = ctx.segments[static_cast<std::size_t>(bIdx)];
                    if (segA.streetIdx == segB.streetIdx) {
                        continue;
                    }
                    double ix = 0.0;
                    double iy = 0.0;
                    if (streetDressSegIntersect2D(segA.x0,
                                                  segA.y0,
                                                  segA.x1,
                                                  segA.y1,
                                                  segB.x0,
                                                  segB.y0,
                                                  segB.x1,
                                                  segB.y1,
                                                  ix,
                                                  iy)) {
                        rawHits.push_back({ix, iy});
                    } else {
                        // Also catch T-junction endpoints landing within cross-street corridor.
                        const double tSnap = segB.totalHalfW + 1.5;
                        double uProj = 0.0;
                        if (streetDressPointToSegDistSq(segA.x0, segA.y0, segB.x0, segB.y0, segB.x1, segB.y1, &uProj) <
                            tSnap * tSnap) {
                            rawHits.push_back({segB.x0 + uProj * (segB.x1 - segB.x0),
                                               segB.y0 + uProj * (segB.y1 - segB.y0)});
                        } else if (streetDressPointToSegDistSq(
                                       segA.x1, segA.y1, segB.x0, segB.y0, segB.x1, segB.y1, &uProj) <
                                   tSnap * tSnap) {
                            rawHits.push_back({segB.x0 + uProj * (segB.x1 - segB.x0),
                                               segB.y0 + uProj * (segB.y1 - segB.y0)});
                        }
                    }
                }
            }
        }
    }

    // Merge raw hits within 5.0 m into single StreetDressJunctionNode instances.
    std::vector<int> clusterCounts;
    for (const auto &rh : rawHits) {
        int mergedIdx = -1;
        for (std::size_t jIdx = 0U; jIdx < ctx.junctionNodes.size(); ++jIdx) {
            const double dx = rh.x - ctx.junctionNodes[jIdx].x;
            const double dy = rh.y - ctx.junctionNodes[jIdx].y;
            if (dx * dx + dy * dy <= 25.0) {
                mergedIdx = static_cast<int>(jIdx);
                break;
            }
        }
        if (mergedIdx < 0) {
            StreetDressJunctionNode jn;
            jn.x = rh.x;
            jn.y = rh.y;
            ctx.junctionNodes.push_back(jn);
            clusterCounts.push_back(1);
        } else {
            auto &jn = ctx.junctionNodes[static_cast<std::size_t>(mergedIdx)];
            const int prevCnt = clusterCounts[static_cast<std::size_t>(mergedIdx)];
            jn.x = (jn.x * static_cast<double>(prevCnt) + rh.x) / static_cast<double>(prevCnt + 1);
            jn.y = (jn.y * static_cast<double>(prevCnt) + rh.y) / static_cast<double>(prevCnt + 1);
            clusterCounts[static_cast<std::size_t>(mergedIdx)] = prevCnt + 1;
        }
    }

    // Populate incident arms, junction box dimensions, and per-street junction clips.
    for (std::size_t jIdx = 0U; jIdx < ctx.junctionNodes.size(); ++jIdx) {
        auto &jn = ctx.junctionNodes[jIdx];
        const double searchR = 16.0;
        const int c0 = ctx.segGrid.clampCol(jn.x - searchR);
        const int c1 = ctx.segGrid.clampCol(jn.x + searchR);
        const int r0 = ctx.segGrid.clampRow(jn.y - searchR);
        const int r1 = ctx.segGrid.clampRow(jn.y + searchR);
        std::set<int> incidentSegs;
        for (int row = r0; row <= r1; ++row) {
            for (int col = c0; col <= c1; ++col) {
                const auto &bucket =
                    ctx.segGrid.buckets[static_cast<std::size_t>(row * ctx.segGrid.cols + col)];
                for (int si : bucket) {
                    const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
                    const double lim = seg.totalHalfW + 3.5;
                    if (streetDressPointToSegDistSq(jn.x, jn.y, seg.x0, seg.y0, seg.x1, seg.y1) <= lim * lim) {
                        incidentSegs.insert(si);
                    }
                }
            }
        }

        double widestCw = 0.0;
        double widestKerb = 3.5;
        double crossKerb = 3.5;
        int primarySegIdx = -1;
        for (int si : incidentSegs) {
            const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
            if (seg.carriagewayHalfW > widestCw) {
                widestCw = seg.carriagewayHalfW;
                widestKerb = seg.kerbOuterW;
                primarySegIdx = si;
            }
        }
        if (primarySegIdx >= 0) {
            const auto &pSeg = ctx.segments[static_cast<std::size_t>(primarySegIdx)];
            const auto &pSt = ctx.streets[static_cast<std::size_t>(pSeg.streetIdx)];
            jn.yawDeg = pSeg.yawDeg;
            jn.primaryHalfW = std::max(2.5, widestKerb);
            jn.district = pSt.district;
            jn.primaryRoadKind = pSt.kind;
            for (int si : incidentSegs) {
                const auto &oSeg = ctx.segments[static_cast<std::size_t>(si)];
                if (oSeg.streetIdx == pSeg.streetIdx) {
                    continue;
                }
                const double sinA = std::abs(pSeg.tx * oSeg.ty - pSeg.ty * oSeg.tx);
                if (sinA >= 0.25) {
                    crossKerb = std::max(crossKerb, oSeg.kerbOuterW / std::max(0.55, sinA));
                }
            }
        }
        jn.crossHalfW = std::max(2.5, crossKerb);
        jn.cornerRadiusM = streetDressClamp(0.32 * std::max(widestCw, 2.5), 1.5, 3.0);
        jn.boxRadiusM = std::max(jn.primaryHalfW, jn.crossHalfW) + jn.cornerRadiusM * 0.55;

        const int jPtIdx = static_cast<int>(ctx.junctions.size());
        ctx.junctions.push_back({jn.x, jn.y, jn.boxRadiusM});
        ctx.junctionGrid.insertPoint(jPtIdx, jn.x, jn.y, jn.boxRadiusM + 2.0);

        // Register per-street clips & approach arms.
        std::set<int> clippedStreets;
        for (int si : incidentSegs) {
            const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
            if (clippedStreets.contains(seg.streetIdx)) {
                continue;
            }
            double tHit = 0.0;
            streetDressPointToSegDistSq(jn.x, jn.y, seg.x0, seg.y0, seg.x1, seg.y1, &tHit);
            const double uHit = tHit * seg.lengthM;
            const double chHit = seg.chainageStart + uHit;

            double otherKerb = 3.2;
            double otherTotal = 5.0;
            for (int osi : incidentSegs) {
                const auto &oSeg = ctx.segments[static_cast<std::size_t>(osi)];
                if (oSeg.streetIdx == seg.streetIdx) {
                    continue;
                }
                const double sinA = std::abs(seg.tx * oSeg.ty - seg.ty * oSeg.tx);
                const double denom = std::max(0.55, sinA);
                otherKerb = std::max(otherKerb, oSeg.kerbOuterW / denom);
                otherTotal = std::max(otherTotal, oSeg.totalHalfW / denom);
            }

            const double cwClear = otherKerb + jn.cornerRadiusM * 0.40;
            const double paveClear = otherKerb + jn.cornerRadiusM * 0.65;
            const double zebraDist = std::max(otherTotal + 1.2, paveClear + 1.6);
            const double stopDist = zebraDist + 2.3;

            auto &st = ctx.streets[static_cast<std::size_t>(seg.streetIdx)];
            st.junctionClips.push_back(
                {static_cast<int>(jIdx), chHit, cwClear, paveClear, stopDist});
            clippedStreets.insert(seg.streetIdx);

            // Create up to 2 approach arms away from junction along this street.
            for (double dirSign : {-1.0, 1.0}) {
                const double avail = dirSign > 0.0 ? (st.totalLengthM - chHit) : chHit;
                if (avail >= zebraDist + 3.5) {
                    StreetDressJunctionArm arm;
                    arm.streetIdx = seg.streetIdx;
                    arm.segIdx = si;
                    arm.dirSign = dirSign;
                    arm.chainageAtJn = chHit;
                    arm.crossKerbHalfW = otherKerb;
                    arm.crossTotalHalfW = otherTotal;
                    arm.cwClearDist = cwClear;
                    arm.paveClearDist = paveClear;
                    arm.zebraDist = zebraDist;
                    arm.stopBarDist = stopDist;
                    arm.armAvailLen = avail;
                    jn.arms.push_back(arm);
                }
            }
        }
    }

    // 5. Build real zebra crossings: first at junction approaches, then mid-block on long stretches.
    auto tryAddCrossing = [&](StreetDressStreetInfo &st,
                              double crossCh,
                              double approachDirSign,
                              bool isJnApproach) {
        if (st.carriagewayHalfW <= 0.01) {
            return;
        }
        // Keep >= 20 m between consecutive crossings on the same street.
        for (double existingCh : st.crossingChainages) {
            if (std::abs(crossCh - existingCh) < 20.0) {
                return;
            }
        }
        int segIdx = -1;
        double uPos = 0.0;
        if (!streetDressLocateChainage(ctx, st, crossCh, segIdx, uPos)) {
            return;
        }
        const auto &seg = ctx.segments[static_cast<std::size_t>(segIdx)];
        const double cx = seg.x0 + seg.tx * uPos;
        const double cy = seg.y0 + seg.ty * uPos;
        if (!ctx.inTile(cx, cy)) {
            return;
        }
        // Never place a crossing inside another street's carriageway.
        if (streetDressInOtherStreetCorridor(ctx, st.streetIdx, cx, cy, 1.2)) {
            return;
        }
        st.crossingChainages.push_back(crossCh);
        const int cIdx = static_cast<int>(ctx.crossings.size());
        ctx.crossings.push_back({cx, cy, 1.9});
        ctx.crossingGrid.insertPoint(cIdx, cx, cy, 4.0);

        StreetDressCrossingInfo ci;
        ci.streetIdx = st.streetIdx;
        ci.segIdx = segIdx;
        ci.chainageM = crossCh;
        ci.x = cx;
        ci.y = cy;
        ci.tx = seg.tx;
        ci.ty = seg.ty;
        ci.nx = seg.nx;
        ci.ny = seg.ny;
        ci.yawDeg = seg.yawDeg;
        ci.cwHalfW = seg.carriagewayHalfW;
        ci.gutterOuterW = seg.gutterOuterW;
        ci.kerbOuterW = seg.kerbOuterW;
        ci.pavementEachW = st.pavementEachW;
        ci.kerbHeightM = seg.kerbHeightM;
        ci.approachDirSign = approachDirSign;
        ci.isJunctionApproach = isJnApproach;
        ctx.crossingInfos.push_back(ci);
    };

    // 5a. Junction approach zebra crossings on kerbed Boulevards, Streets, and major Lane junctions.
    for (const auto &jn : ctx.junctionNodes) {
        for (const auto &arm : jn.arms) {
            auto &st = ctx.streets[static_cast<std::size_t>(arm.streetIdx)];
            if (!st.kerbs || st.carriagewayHalfW <= 0.01) {
                continue;
            }
            const bool qualifies =
                (st.kind == "Boulevard" || st.kind == "Street" || st.kind == "Avenue" || st.kind == "Road" ||
                 (st.kind == "Lane" && (jn.primaryRoadKind == "Boulevard" || jn.primaryRoadKind == "Street")));
            if (!qualifies) {
                continue;
            }
            const double crossCh = arm.chainageAtJn + arm.dirSign * arm.zebraDist;
            if (crossCh > 4.0 && crossCh + 4.0 < st.totalLengthM) {
                tryAddCrossing(st, crossCh, arm.dirSign, true);
            }
        }
    }

    // 5b. Mid-block zebra crossings on long uninterrupted Boulevard / Street runs (> 85 m).
    for (auto &st : ctx.streets) {
        if (!st.autoCrossings || !st.kerbs || st.carriagewayHalfW < 2.8) {
            continue;
        }
        const double pitch = st.kind == "Boulevard" ? 80.0 : 95.0;
        for (double ch = 35.0; ch + 35.0 < st.totalLengthM; ch += pitch) {
            if (!streetDressInStreetStopZone(st, ch)) {
                bool nearJn = false;
                for (const auto &jc : st.junctionClips) {
                    if (std::abs(ch - jc.chainageM) < 26.0) {
                        nearJn = true;
                        break;
                    }
                }
                if (!nearJn) {
                    tryAddCrossing(st, ch, 0.0, false);
                }
            }
        }
    }

    // 6. Compute plot-boundary frontage breakpoints per street side for clean pavement dressing.
    for (auto &st : ctx.streets) {
        streetDressBuildFrontageBreaks(ctx, st, -1, st.frontageBreaksLeft);
        streetDressBuildFrontageBreaks(ctx, st, 1, st.frontageBreaksRight);
    }
}

}  // namespace

double sampleStreetGroundZ(const Json &tile, double x, double y) {
    double z = 0.0;
    if (!tile.is_object() || !tile.contains("terrain") || !tile["terrain"].is_object()) {
        return z;
    }
    const auto &terrain = tile["terrain"];
    if (!terrain.contains("hills") || !terrain["hills"].is_array()) {
        return z;
    }
    for (const auto &h : terrain["hills"]) {
        if (!h.is_array() || h.size() < 5U) {
            continue;
        }
        const double cx = h[0].get<double>();
        const double cy = h[1].get<double>();
        const double rx = h[2].get<double>();
        const double ry = h[3].get<double>();
        const double lift = h[4].get<double>();
        if (rx <= 0.0 || ry <= 0.0) {
            continue;
        }
        const double dx = (x - cx) / rx;
        const double dy = (y - cy) / ry;
        const double rem = 1.0 - (dx * dx + dy * dy);
        if (rem > 0.0) {
            z += rem * rem * lift;
        }
    }
    return z;
}

bool StreetDressRules::loadFromFolder(const std::string &assetsFolder) {
    const Json texJson = streetDressReadJsonFile(assetsFolder + "/street_textures.json");
    const Json decJson = streetDressReadJsonFile(assetsFolder + "/street_decals.json");
    const Json prpJson = streetDressReadJsonFile(assetsFolder + "/street_props.json");
    return loadFromJson(texJson, decJson, prpJson);
}

bool StreetDressRules::loadFromJson(const Json &texturesJson,
                                    const Json &decalsJson,
                                    const Json &propsJson) {
    layers.clear();
    variantGroups.clear();
    variantPools.clear();
    roadKinds.clear();
    districts.clear();
    decals.clear();
    props.clear();
    clusters.clear();
    forbiddenPieces = {"UR_Bin", "SR_Bin", "SR_BinGreen", "SR_BinYellow", "SR_BinBlue"};

    if (!texturesJson.is_object() || !texturesJson.contains("layers") ||
        !texturesJson.contains("variantGroups")) {
        return false;
    }

    if (texturesJson.contains("variantPools") && texturesJson["variantPools"].is_object()) {
        const auto &vp = texturesJson["variantPools"];
        patchMetres = streetDressReadDouble(vp, "patchMetres", 18.0);
        for (const auto &[k, v] : vp.items()) {
            if (v.is_array()) {
                std::vector<std::string> gs;
                for (const auto &g : v) {
                    if (g.is_string()) {
                        gs.push_back(g.get<std::string>());
                    }
                }
                variantPools[k] = std::move(gs);
            }
        }
    }

    for (const auto &[lid, lobj] : texturesJson["layers"].items()) {
        if (!lobj.is_object()) {
            continue;
        }
        StreetTextureLayer layer;
        layer.id = lid;
        layer.source = streetDressReadString(lobj, "source", "polyhaven");
        layer.assetId = streetDressReadString(lobj, "id", lid);
        layer.tileMetres = streetDressReadDouble(lobj, "tileMetres", 2.0);
        layer.roughness = streetDressReadDouble(lobj, "roughness", 0.80);
        layer.wetRoughness = streetDressReadDouble(lobj, "wetRoughness", 0.11);
        layer.wetDarken = streetDressReadDouble(lobj, "wetDarken", 0.32);
        layers[lid] = std::move(layer);
    }

    for (const auto &[gid, gobj] : texturesJson["variantGroups"].items()) {
        if (!gobj.is_object()) {
            continue;
        }
        StreetVariantGroup grp;
        grp.id = gid;
        grp.layers = streetDressReadStringVec(gobj, "layers");
        grp.patchSpanM = streetDressReadDouble(gobj, "patchSpanM", patchMetres);
        grp.detailSpanM = streetDressReadDouble(gobj, "detailSpanM", 7.0);
        grp.bias = streetDressReadString(gobj, "bias", "");
        variantGroups[gid] = std::move(grp);
    }

    if (texturesJson.contains("roadKinds") && texturesJson["roadKinds"].is_array()) {
        for (const auto &rk : texturesJson["roadKinds"]) {
            if (!rk.is_object() || streetDressReadString(rk, "type", "") != "kind") {
                continue;
            }
            StreetKindSection sec;
            sec.id = streetDressReadString(rk, "defName", "");
            sec.mapsToRoadKind = sec.id;
            sec.carriagewayM = streetDressReadDouble(rk, "width", 7.0);
            sec.pavementEachM = streetDressReadDouble(rk, "pavement", 2.0);
            sec.kerbs = streetDressReadBool(rk, "kerbs", true);
            sec.gutterM = sec.kerbs ? 0.4 : 0.0;
            sec.kerbM = sec.kerbs ? 0.2 : 0.0;
            sec.totalWidthM = sec.carriagewayM + 2.0 * (sec.gutterM + sec.kerbM + sec.pavementEachM);
            sec.autoCrossings = streetDressReadBool(rk, "autoCrossings", true);
            sec.centreLine = streetDressReadString(rk, "centreLine", "none");
            sec.laneLine = streetDressReadString(rk, "laneLine", "none");
            sec.edgeLine = streetDressReadString(rk, "edgeLine", "none");
            if (rk.contains("surfaceLayers") && rk["surfaceLayers"].is_object()) {
                const auto &sl = rk["surfaceLayers"];
                sec.carriagewayGroups = streetDressReadStringVec(sl, "carriageway");
                sec.pavementGroups = streetDressReadStringVec(sl, "pavement");
                sec.kerbGroup = streetDressReadString(sl, "kerb", "kerb_stone_concrete");
                sec.gutterGroup = streetDressReadString(sl, "gutter", "gutter_drain_grate");
                sec.crossingGroup = streetDressReadString(sl, "crossing", "tactile_crossing");
                sec.laneMarkingsGroup = streetDressReadString(sl, "laneMarkings", "lane_markings");
                sec.kerbHeightM = streetDressReadDouble(sl, "kerbHeightM", sec.kerbs ? 0.15 : 0.0);
                sec.wetnessBase = streetDressReadDouble(sl, "wetnessBase", 0.80);
                sec.wearBase = streetDressReadDouble(sl, "wearBase", 0.55);
            }
            if (!sec.id.empty()) {
                roadKinds[sec.id] = std::move(sec);
            }
        }
    }

    if (texturesJson.contains("citygenRoadKinds") && texturesJson["citygenRoadKinds"].is_object()) {
        for (const auto &[ckId, ck] : texturesJson["citygenRoadKinds"].items()) {
            if (!ck.is_object()) {
                continue;
            }
            StreetKindSection sec;
            sec.id = ckId;
            sec.mapsToRoadKind = streetDressReadString(ck, "mapsToRoadKind", ckId);
            sec.totalWidthM = streetDressReadDouble(ck, "totalWidthM", 12.0);
            sec.carriagewayM = streetDressReadDouble(ck, "carriagewayM", 7.0);
            sec.gutterM = streetDressReadDouble(ck, "gutterM", 0.4);
            sec.kerbM = streetDressReadDouble(ck, "kerbM", 0.2);
            sec.pavementEachM = streetDressReadDouble(ck, "pavementEachM", 1.9);
            sec.kerbs = streetDressReadBool(ck, "kerbs", true);
            sec.elevated = streetDressReadBool(ck, "elevated", false);
            sec.kerbHeightM = streetDressReadDouble(ck, "kerbHeightM", sec.kerbs ? 0.15 : 0.0);
            sec.autoCrossings = streetDressReadBool(ck, "autoCrossings", true);
            sec.centreLine = streetDressReadString(ck, "centreLine", "none");
            sec.laneLine = streetDressReadString(ck, "laneLine", "none");
            sec.edgeLine = streetDressReadString(ck, "edgeLine", "none");
            if (ck.contains("surfaceLayers") && ck["surfaceLayers"].is_object()) {
                const auto &sl = ck["surfaceLayers"];
                sec.carriagewayGroups = streetDressReadStringVec(sl, "carriageway");
                sec.pavementGroups = streetDressReadStringVec(sl, "pavement");
                sec.kerbGroup = streetDressReadString(sl, "kerb", "kerb_stone_concrete");
                sec.gutterGroup = streetDressReadString(sl, "gutter", "gutter_drain_grate");
                sec.crossingGroup = streetDressReadString(sl, "crossing", "tactile_crossing");
                sec.laneMarkingsGroup = streetDressReadString(sl, "laneMarkings", "lane_markings");
                sec.wetnessBase = streetDressReadDouble(sl, "wetnessBase", 0.80);
                sec.wearBase = streetDressReadDouble(sl, "wearBase", 0.55);
            }
            roadKinds[ckId] = std::move(sec);
        }
    }

    if (texturesJson.contains("districtOverrides") && texturesJson["districtOverrides"].is_object()) {
        for (const auto &[did, dobj] : texturesJson["districtOverrides"].items()) {
            if (!dobj.is_object()) {
                continue;
            }
            StreetDistrictSurface ds;
            ds.id = did;
            ds.carriagewayGroups = streetDressReadStringVec(dobj, "carriageway");
            ds.pavementGroups = streetDressReadStringVec(dobj, "pavement");
            ds.kerbGroup = streetDressReadString(dobj, "kerb", "kerb_stone_concrete");
            ds.gutterGroup = streetDressReadString(dobj, "gutter", "gutter_drain_grate");
            ds.wetnessMult = streetDressReadDouble(dobj, "wetnessMult", 1.0);
            ds.wearMult = streetDressReadDouble(dobj, "wearMult", 1.0);
            ds.puddleBias = streetDressReadDouble(dobj, "puddleBias", 0.60);
            districts[did] = std::move(ds);
        }
    }

    if (decalsJson.is_object()) {
        if (decalsJson.contains("globalTuning") && decalsJson["globalTuning"].is_object()) {
            maxDecalsPerTile = streetDressReadInt(decalsJson["globalTuning"], "maxDecalsPerTile", 7000);
        }
        if (decalsJson.contains("decals") && decalsJson["decals"].is_array()) {
            for (const auto &dobj : decalsJson["decals"]) {
                if (!dobj.is_object()) {
                    continue;
                }
                StreetDecalRule rule;
                rule.id = streetDressReadString(dobj, "id", "");
                rule.category = streetDressReadString(dobj, "category", "wear");
                rule.placement = streetDressReadString(dobj, "placement", "carriageway");
                rule.yawMode = streetDressReadString(dobj, "yawMode", "along_road");
                if (dobj.contains("textureSource") && dobj["textureSource"].is_object()) {
                    rule.textureSource = streetDressReadString(dobj["textureSource"], "source", "");
                    rule.textureId = streetDressReadString(dobj["textureSource"], "id", "");
                }
                if (dobj.contains("sizeM") && dobj["sizeM"].is_array() && dobj["sizeM"].size() >= 4U) {
                    rule.minW = dobj["sizeM"][0].get<double>();
                    rule.maxW = dobj["sizeM"][1].get<double>();
                    rule.minL = dobj["sizeM"][2].get<double>();
                    rule.maxL = dobj["sizeM"][3].get<double>();
                }
                rule.densityPer100m = streetDressReadDouble(dobj, "densityPer100m", 1.8);
                rule.roughnessOverride = streetDressReadDouble(dobj, "roughnessOverride", 0.50);
                if (dobj.contains("opacityRange") && dobj["opacityRange"].is_array() &&
                    dobj["opacityRange"].size() >= 2U) {
                    rule.opacityMin = dobj["opacityRange"][0].get<double>();
                    rule.opacityMax = dobj["opacityRange"][1].get<double>();
                }
                rule.minSpacingM = streetDressReadDouble(dobj, "minSpacingM", 8.0);
                rule.seedOffset = static_cast<std::uint64_t>(streetDressReadInt(dobj, "seedOffset", 1));
                rule.roadKindMult = streetDressReadDoubleMap(dobj, "roadKindMult");
                rule.districtMult = streetDressReadDoubleMap(dobj, "districtMult");
                if (!rule.id.empty()) {
                    decals.push_back(std::move(rule));
                }
            }
        }
    }

    if (propsJson.is_object()) {
        for (const auto &fb : streetDressReadStringVec(propsJson, "forbiddenPieces")) {
            forbiddenPieces.insert(fb);
        }
        if (propsJson.contains("globalClearances") && propsJson["globalClearances"].is_object()) {
            const auto &gc = propsJson["globalClearances"];
            kerbHeightM = streetDressReadDouble(gc, "kerbHeightM", 0.15);
            maxPropsPerTile = streetDressReadInt(gc, "maxPropsPerTile", 5200);
            maxLitPropsPerTile = streetDressReadInt(gc, "maxLitPropsPerTile", 1200);
        }
        if (propsJson.contains("props") && propsJson["props"].is_array()) {
            for (const auto &pobj : propsJson["props"]) {
                if (!pobj.is_object()) {
                    continue;
                }
                StreetPropRule pr;
                pr.id = streetDressReadString(pobj, "id", "");
                pr.legacyDefName = streetDressReadString(pobj, "legacyDefName", "");
                pr.isNew = streetDressReadBool(pobj, "isNew", false);
                pr.category = streetDressReadString(pobj, "category", "misc");
                pr.meshSource = streetDressReadString(pobj, "meshSource", "");
                pr.meshPath = streetDressReadString(pobj, "meshPath", "");
                if (pr.id.empty() || streetDressIsForbiddenProp(pr.id, pr.meshSource, forbiddenPieces)) {
                    continue;
                }
                if (pobj.contains("footprintM") && pobj["footprintM"].is_array() &&
                    pobj["footprintM"].size() >= 3U) {
                    pr.footprintW = pobj["footprintM"][0].get<double>();
                    pr.footprintD = pobj["footprintM"][1].get<double>();
                    pr.footprintH = pobj["footprintM"][2].get<double>();
                }
                pr.clearanceM = streetDressReadDouble(pobj, "clearanceM", 0.4);
                pr.placementZone = streetDressReadString(pobj, "placementZone", "pavement_outer");
                pr.snapMode = streetDressReadString(pobj, "snapMode", "pavement_top");
                pr.mountOffsetZM = streetDressReadDouble(pobj, "mountOffsetZM", 0.0);
                pr.spacingM = streetDressReadDouble(pobj, "spacingM", 20.0);
                if (pobj.contains("rowLengthRange") && pobj["rowLengthRange"].is_array() &&
                    pobj["rowLengthRange"].size() >= 2U) {
                    pr.rowMin = pobj["rowLengthRange"][0].get<int>();
                    pr.rowMax = pobj["rowLengthRange"][1].get<int>();
                }
                pr.minDistDoorM = streetDressReadDouble(pobj, "minDistDoorM", 2.2);
                pr.minDistCrossingM = streetDressReadDouble(pobj, "minDistCrossingM", 2.5);
                pr.minDistJunctionM = streetDressReadDouble(pobj, "minDistJunctionM", 3.0);
                pr.minDistPierM = streetDressReadDouble(pobj, "minDistPierM", 2.2);
                pr.minDistRampM = streetDressReadDouble(pobj, "minDistRampM", 3.0);
                pr.forbidCarriageway = streetDressReadBool(pobj, "forbidCarriageway", true);
                pr.keepPedestrianAisleM = streetDressReadDouble(pobj, "keepPedestrianAisleM", 1.5);
                pr.roadKindDensity = streetDressReadDoubleMap(pobj, "roadKindDensity");
                pr.districtDensity = streetDressReadDoubleMap(pobj, "districtDensity");
                pr.dayNight = streetDressReadString(pobj, "dayNight", "always");
                if (pobj.contains("light") && pobj["light"].is_object()) {
                    const auto &lo = pobj["light"];
                    pr.light.emitsLight = streetDressReadBool(lo, "emitsLight", false);
                    pr.light.kelvin = streetDressReadInt(lo, "kelvin", 3200);
                    pr.light.lumens = streetDressReadInt(lo, "lumens", 0);
                    pr.light.mountHeightM = streetDressReadDouble(lo, "mountHeightM", 0.0);
                    pr.light.radiusM = streetDressReadDouble(lo, "radiusM", 0.0);
                    pr.light.channel = streetDressReadString(lo, "channel", "street");
                }
                props[pr.id] = std::move(pr);
            }
        }
        if (propsJson.contains("clusters") && propsJson["clusters"].is_object()) {
            for (const auto &[cid, cobj] : propsJson["clusters"].items()) {
                if (!cobj.is_object()) {
                    continue;
                }
                StreetClusterRule cl;
                cl.id = cid;
                cl.anchorPropId = streetDressReadString(cobj, "anchorProp", "");
                cl.radiusM = streetDressReadDouble(cobj, "radiusM", 2.5);
                cl.requireUnderBridge = streetDressReadBool(cobj, "requireUnderBridge", false);
                for (const auto &d : streetDressReadStringVec(cobj, "districts")) {
                    cl.districts.insert(d);
                }
                for (const auto &rk : streetDressReadStringVec(cobj, "roadKinds")) {
                    cl.roadKinds.insert(rk);
                }
                if (cobj.contains("members") && cobj["members"].is_array()) {
                    for (const auto &mobj : cobj["members"]) {
                        if (!mobj.is_object()) {
                            continue;
                        }
                        StreetClusterMemberRule mr;
                        mr.propId = streetDressReadString(mobj, "prop", "");
                        if (mobj.contains("localOffsetM") && mobj["localOffsetM"].is_array() &&
                            mobj["localOffsetM"].size() >= 3U) {
                            mr.offsetX = mobj["localOffsetM"][0].get<double>();
                            mr.offsetY = mobj["localOffsetM"][1].get<double>();
                            mr.offsetZ = mobj["localOffsetM"][2].get<double>();
                        }
                        mr.yawOffsetDeg = streetDressReadDouble(mobj, "yawOffsetDeg", 0.0);
                        mr.chance = streetDressReadDouble(mobj, "chance", 1.0);
                        if (!mr.propId.empty()) {
                            cl.members.push_back(std::move(mr));
                        }
                    }
                }
                if (!cl.anchorPropId.empty()) {
                    clusters[cid] = std::move(cl);
                }
            }
        }
    }

    return !layers.empty() && !variantGroups.empty();
}

void StreetDressRules::loadDefaults() {
    layers.clear();
    variantGroups.clear();
    roadKinds.clear();
    districts.clear();
    decals.clear();
    props.clear();
    clusters.clear();
    forbiddenPieces = {"UR_Bin", "SR_Bin", "SR_BinGreen", "SR_BinYellow", "SR_BinBlue"};

    const std::array<const char *, 8> kAsphalt = {"asphalt_01", "asphalt_02", "asphalt_03", "asphalt_04",
                                                  "asphalt_06", "asphalt_07", "clean_asphalt", "asphalt_pit_lane"};
    const std::array<const char *, 8> kPavers = {"pavement_01", "pavement_02", "pavement_03", "pavement_04",
                                                 "pavement_05", "pavement_06", "granite_tile", "slate_floor"};
    StreetVariantGroup gAsph;
    gAsph.id = "asphalt_carriageway";
    for (const char *n : kAsphalt) {
        layers[n] = {n, "polyhaven", n, 2.2, 0.78, 0.10, 0.34};
        gAsph.layers.push_back(n);
    }
    variantGroups[gAsph.id] = std::move(gAsph);

    StreetVariantGroup gPav;
    gPav.id = "pavement_pavers";
    for (const char *n : kPavers) {
        layers[n] = {n, "polyhaven", n, 2.0, 0.76, 0.10, 0.32};
        gPav.layers.push_back(n);
    }
    variantGroups[gPav.id] = std::move(gPav);

    StreetKindSection sec;
    sec.id = "Street";
    sec.carriagewayGroups = {"asphalt_carriageway"};
    sec.pavementGroups = {"pavement_pavers"};
    sec.kerbGroup = "pavement_pavers";
    sec.gutterGroup = "asphalt_carriageway";
    sec.crossingGroup = "pavement_pavers";
    roadKinds["Street"] = sec;
    sec.id = "Boulevard";
    sec.totalWidthM = 20.0;
    sec.carriagewayM = 10.0;
    sec.pavementEachM = 4.15;
    roadKinds["Boulevard"] = sec;
    sec.id = "Lane";
    sec.totalWidthM = 8.0;
    sec.carriagewayM = 4.0;
    sec.pavementEachM = 1.55;
    roadKinds["Lane"] = sec;
    sec.id = "Boardwalk";
    sec.totalWidthM = 4.0;
    sec.carriagewayM = 0.0;
    sec.kerbs = false;
    sec.kerbHeightM = 0.0;
    sec.pavementEachM = 2.0;
    roadKinds["Boardwalk"] = sec;

    StreetDecalRule puddle;
    puddle.id = "puddle_low_spot";
    puddle.category = "wet";
    puddle.placement = "pavement";
    puddle.minW = 0.65;
    puddle.maxW = 1.55;
    puddle.minL = 0.85;
    puddle.maxL = 2.00;
    puddle.densityPer100m = 2.0;
    puddle.roughnessOverride = 0.05;
    decals.push_back(puddle);

    StreetPropRule lamp;
    lamp.id = "ThalassaStreetLampArm";
    lamp.category = "lighting";
    lamp.meshSource = "kit:UR_LampPost";
    lamp.footprintW = 0.4;
    lamp.footprintD = 0.4;
    lamp.footprintH = 5.3;
    lamp.placementZone = "kerb_verge";
    lamp.snapMode = "pavement_top";
    lamp.spacingM = 28.0;
    lamp.dayNight = "night_lit";
    lamp.light = {true, 3200, 4200, 5.0, 11.0, "street"};
    props[lamp.id] = lamp;

    StreetPropRule bollard;
    bollard.id = "ThalassaKerbBollard";
    bollard.category = "barrier";
    bollard.meshSource = "kit:UR_Bollard";
    bollard.footprintW = 0.34;
    bollard.footprintD = 0.34;
    bollard.footprintH = 0.94;
    bollard.placementZone = "kerb_verge";
    bollard.snapMode = "pavement_top";
    bollard.spacingM = 14.0;
    props[bollard.id] = bollard;

    StreetPropRule stall;
    stall.id = "ThalassaMarketCounter";
    stall.category = "market";
    stall.meshSource = "kit:UR_Counter";
    stall.footprintW = 2.4;
    stall.footprintD = 1.2;
    stall.footprintH = 0.92;
    stall.placementZone = "market_apron";
    stall.snapMode = "pavement_top";
    stall.spacingM = 12.0;
    props[stall.id] = stall;

    StreetPropRule stool;
    stool.id = "ThalassaMarketStool";
    stool.category = "market";
    stool.meshSource = "kit:TC_Stool";
    stool.footprintW = 0.42;
    stool.footprintD = 0.42;
    stool.footprintH = 0.71;
    stool.placementZone = "market_apron";
    stool.snapMode = "pavement_top";
    props[stool.id] = stool;

    StreetClusterRule cl;
    cl.id = "market_stall_cluster";
    cl.anchorPropId = "ThalassaMarketCounter";
    cl.radiusM = 2.2;
    cl.members.push_back({"ThalassaMarketStool", -1.0, -0.8, 0.0, 0.0, 1.0});
    clusters[cl.id] = std::move(cl);
}

StreetDressOutput dressTileStreets(const Json &tile,
                                   const StreetDressRules &rules,
                                   std::uint64_t seed,
                                   int hour) {
    const auto startTime = std::chrono::steady_clock::now();

    StreetDressOutput out;
    out.tile = streetDressReadString(tile, "tile", "");
    out.seed = seed;
    out.hour = hour;

    StreetDressContext ctx;
    streetDressBuildContext(tile, rules, ctx);
    out.stats.streetCount = static_cast<int>(ctx.streets.size());

    StreetKindSection fallbackSection;
    std::set<std::string> usedLayers;

    const double totalLen = std::max(1.0, ctx.totalInTileLengthM);

    // Distribute per-district lit prop caps proportionally so no district is left unlit.
    std::map<std::string, int> districtLitCap;
    std::map<std::string, int> districtLitCount;
    for (const auto &[distId, distLen] : ctx.districtInTileLengthM) {
        const double share = distLen / totalLen;
        districtLitCap[distId] = std::max(25, static_cast<int>(std::floor(rules.maxLitPropsPerTile * share)));
        districtLitCount[distId] = 0;
    }

    // -------------------------------------------------------------------------
    // PASS 1A: Unified junction surfaces & kerb-return corner fillets
    // -------------------------------------------------------------------------
    Rng surfRng(splitMix64(seed ^ kStreetDressStreamSurfaces), kStreetDressStreamSurfaces);
    for (std::size_t jIdx = 0U; jIdx < ctx.junctionNodes.size(); ++jIdx) {
        const auto &jn = ctx.junctionNodes[jIdx];
        if (!ctx.inTile(jn.x, jn.y)) {
            continue;
        }
        std::string jCwGrp;
        std::vector<std::string> jCwPool =
            streetDressResolveLayerPool(rules, {"asphalt_carriageway"}, jCwGrp);
        if (jCwPool.empty()) {
            continue;
        }
        const std::uint64_t jSeed = splitMix64(seed ^ (static_cast<std::uint64_t>(jIdx) * 0x9E3779B97F4A7C15ULL));
        const std::size_t jPrim = static_cast<std::size_t>(jSeed % jCwPool.size());
        const std::size_t jSec = (jPrim + 1U) % jCwPool.size();
        const double baseZ = sampleStreetGroundZ(tile, jn.x, jn.y);

        StreetSurfaceCell jCell;
        jCell.streetId = "junction_" + std::to_string(jIdx);
        jCell.district = jn.district;
        jCell.roadKind = jn.primaryRoadKind;
        jCell.zone = "junction";
        jCell.x = streetDressRound3(jn.x);
        jCell.y = streetDressRound3(jn.y);
        jCell.z = streetDressRound3(baseZ);
        jCell.yawDeg = streetDressRound3(jn.yawDeg);
        jCell.lengthM = streetDressRound3(2.0 * (jn.crossHalfW + jn.cornerRadiusM * 0.40));
        jCell.widthM = streetDressRound3(2.0 * (jn.primaryHalfW + jn.cornerRadiusM * 0.40));
        jCell.variantGroup = jCwGrp;
        jCell.primaryLayerId = jCwPool[jPrim];
        jCell.secondaryLayerId = jCwPool[jSec];
        jCell.blendWeight = 0.25;
        jCell.wetness = 0.80;
        jCell.wear = 0.60;
        usedLayers.insert(jCell.primaryLayerId);
        usedLayers.insert(jCell.secondaryLayerId);
        out.surfaces.push_back(std::move(jCell));

        // Emit 4 curved-tangent kerb-return corner fillets.
        std::string kGrp;
        const auto kPool = streetDressResolveLayerPool(rules, {"kerb_stone_concrete"}, kGrp);
        if (!kPool.empty()) {
            const double radYaw = jn.yawDeg * kStreetDressDegToRad;
            const double cosJ = std::cos(radYaw);
            const double sinJ = std::sin(radYaw);
            const double offX = jn.crossHalfW + jn.cornerRadiusM * 0.28;
            const double offY = jn.primaryHalfW + jn.cornerRadiusM * 0.28;
            for (int sx : {-1, 1}) {
                for (int sy : {-1, 1}) {
                    const double lx = static_cast<double>(sx) * offX;
                    const double ly = static_cast<double>(sy) * offY;
                    const double fx = jn.x + lx * cosJ - ly * sinJ;
                    const double fy = jn.y + lx * sinJ + ly * cosJ;
                    if (!ctx.inTile(fx, fy)) {
                        continue;
                    }
                    StreetSurfaceCell kr;
                    kr.streetId = "junction_" + std::to_string(jIdx);
                    kr.district = jn.district;
                    kr.roadKind = jn.primaryRoadKind;
                    kr.zone = "kerb_return";
                    kr.x = streetDressRound3(fx);
                    kr.y = streetDressRound3(fy);
                    kr.z = streetDressRound3(sampleStreetGroundZ(tile, fx, fy) + rules.kerbHeightM);
                    kr.yawDeg = streetDressRound3(streetDressWrapDeg(jn.yawDeg + (sx * sy > 0 ? -45.0 : 45.0)));
                    kr.lengthM = streetDressRound3(jn.cornerRadiusM * 1.15);
                    kr.widthM = 0.25;
                    kr.variantGroup = kGrp;
                    kr.primaryLayerId = kPool[0];
                    kr.secondaryLayerId = kPool[kPool.size() > 1U ? 1U : 0U];
                    kr.blendWeight = 0.0;
                    kr.wetness = 0.78;
                    kr.wear = 0.55;
                    usedLayers.insert(kr.primaryLayerId);
                    usedLayers.insert(kr.secondaryLayerId);
                    out.surfaces.push_back(std::move(kr));
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // PASS 1B: Street carriageways (coherent base + soft ~18 m blend, clipped at junctions),
    //          plot-frontage pavements (clipped at cross-streets), kerbs, gutters, & crossings
    // -------------------------------------------------------------------------
    const double surfaceStepM = 4.0;
    for (const auto &st : ctx.streets) {
        const auto &sec = streetDressFindSection(rules, st.kind, fallbackSection);
        const auto distIt = rules.districts.find(st.district);
        const StreetDistrictSurface *distOv = distIt == rules.districts.end() ? nullptr : &distIt->second;

        // Build coherent street-level carriageway and pavement pools (never moss/mud on roads!).
        std::vector<std::string> baseCwGroups = sec.carriagewayGroups;
        std::vector<std::string> basePvGroups = sec.pavementGroups;
        std::string baseKerbGrp = sec.kerbGroup;
        std::string baseGutterGrp = sec.gutterGroup;
        double baseWetMult = 1.0;
        double baseWearMult = 1.0;

        if (st.kind != "Boardwalk" && distOv != nullptr) {
            if (!distOv->carriagewayGroups.empty()) {
                baseCwGroups = distOv->carriagewayGroups;
            }
            if (!distOv->pavementGroups.empty()) {
                basePvGroups = distOv->pavementGroups;
            }
            if (!distOv->kerbGroup.empty()) {
                baseKerbGrp = distOv->kerbGroup;
            }
            if (!distOv->gutterGroup.empty()) {
                baseGutterGrp = distOv->gutterGroup;
            }
            baseWetMult *= distOv->wetnessMult;
            baseWearMult *= distOv->wearMult;
        }

        std::string cwPrimaryGrp;
        const std::vector<std::string> fullCwPool =
            streetDressResolveLayerPool(rules, baseCwGroups, cwPrimaryGrp);
        const std::uint64_t stSurfSeed = streetDressHashString(seed, st.id);
        // Coherent 8-scan sub-pool per street: consistent dark asphalt base + subtle wear variants,
        // guaranteeing <= 25% max single-variant share on every street >= 120 m.
        const std::vector<std::string> streetCwPool =
            streetDressSelectStreetSubPool(fullCwPool, 8U, stSurfSeed);

        std::string pvPrimaryGrp;
        const std::vector<std::string> fullPvPool =
            streetDressResolveLayerPool(rules, basePvGroups, pvPrimaryGrp);

        std::string kGrpOut;
        const std::vector<std::string> kPool = streetDressResolveLayerPool(rules, {baseKerbGrp}, kGrpOut);
        std::string gGrpOut;
        const std::vector<std::string> gPool = streetDressResolveLayerPool(rules, {baseGutterGrp}, gGrpOut);

        for (int segIdx : st.segIndices) {
            const auto &seg = ctx.segments[static_cast<std::size_t>(segIdx)];
            const int steps = std::max(1, static_cast<int>(std::ceil(seg.lengthM / surfaceStepM)));
            const double stepLen = seg.lengthM / static_cast<double>(steps);

            for (int stepIdx = 0; stepIdx < steps; ++stepIdx) {
                const double localU = (static_cast<double>(stepIdx) + 0.5) * stepLen;
                const double absCh = seg.chainageStart + localU;
                const double cx = seg.x0 + seg.tx * localU;
                const double cy = seg.y0 + seg.ty * localU;
                if (!ctx.inTile(cx, cy)) {
                    continue;
                }
                const double baseZ = sampleStreetGroundZ(tile, cx, cy);
                const bool inMarket = ctx.isMarketZone(cx, cy);
                const bool underBridge = ctx.isUnderBridge(cx, cy);

                double wetMult = baseWetMult;
                double wearMult = baseWearMult;
                if (inMarket) {
                    wetMult *= 1.18;
                    wearMult *= 1.20;
                } else if (underBridge) {
                    wetMult *= 0.85;
                    wearMult *= 1.25;
                }
                const double wetNoise = 0.88 + 0.24 * static_cast<double>(surfRng.unit());
                const double wearNoise = 0.85 + 0.30 * static_cast<double>(surfRng.unit());
                const double wetness = streetDressClamp(sec.wetnessBase * wetMult * wetNoise, 0.10, 1.0);
                const double wear = streetDressClamp(sec.wearBase * wearMult * wearNoise, 0.06, 1.0);

                // Emit carriageway strip ONLY outside unified junction boxes and real crossings
                // (real crossings emit their own exact-centered carriageway + tactile cells in Pass 1C).
                if (seg.carriagewayHalfW > 0.01 && !streetDressInStreetJunctionCw(st, absCh) &&
                    !streetDressInOtherStreetCorridor(ctx, st.streetIdx, cx, cy, -0.3)) {
                    bool isCrossing = false;
                    for (double crossCh : st.crossingChainages) {
                        if (std::abs(absCh - crossCh) <= 1.6) {
                            isCrossing = true;
                            break;
                        }
                    }
                    if (!isCrossing) {
                        const auto ps = streetDressSampleSoftPatch(
                            streetCwPool, absCh, rules.patchMetres, stSurfSeed ^ 0x11001100ULL);
                        StreetSurfaceCell cell;
                        cell.streetId = st.id;
                        cell.district = st.district;
                        cell.roadKind = st.kind;
                        cell.zone = "carriageway";
                        cell.x = streetDressRound3(cx);
                        cell.y = streetDressRound3(cy);
                        cell.z = streetDressRound3(baseZ);
                        cell.yawDeg = streetDressRound3(seg.yawDeg);
                        cell.lengthM = streetDressRound3(stepLen);
                        cell.widthM = streetDressRound3(seg.carriagewayHalfW * 2.0);
                        cell.variantGroup = cwPrimaryGrp;
                        cell.primaryLayerId = ps.primaryLayer;
                        cell.secondaryLayerId = ps.secondaryLayer;
                        cell.blendWeight = ps.blendWeight;
                        cell.wetness = streetDressRound3(wetness);
                        cell.wear = streetDressRound3(wear);
                        usedLayers.insert(cell.primaryLayerId);
                        usedLayers.insert(cell.secondaryLayerId);
                        out.surfaces.push_back(std::move(cell));
                    }
                }

                // Pavements, kerbs & gutters STOP cleanly at junction kerb lines and NEVER cross
                // any other street's carriageway.
                if (streetDressInStreetJunctionPave(st, absCh)) {
                    continue;
                }

                for (int side : {-1, 1}) {
                    const double sSign = static_cast<double>(side);
                    const double pvOff = seg.carriagewayHalfW > 0.01
                                             ? 0.5 * (seg.kerbOuterW + seg.totalHalfW)
                                             : 0.5 * seg.totalHalfW;
                    const double px = cx + seg.nx * (sSign * pvOff);
                    const double py = cy + seg.ny * (sSign * pvOff);
                    if (!ctx.inTile(px, py) ||
                        streetDressInOtherStreetCorridor(ctx, st.streetIdx, px, py, 0.25)) {
                        continue;
                    }
                    const double pvZ = sampleStreetGroundZ(tile, px, py) + seg.kerbHeightM;
                    const std::uint64_t sideSalt = side > 0 ? 0x22002201ULL : 0x22002202ULL;
                    const auto &breaks = side > 0 ? st.frontageBreaksRight : st.frontageBreaksLeft;
                    // Offset right-side pool rotation by half-pool so opposing frontages stay varied.
                    const std::uint64_t pvSeed =
                        side > 0 ? (stSurfSeed ^ 0x22002201ULL) : (stSurfSeed ^ 0x99334477ULL);
                    const auto pvSample = streetDressSampleFrontage(fullPvPool, breaks, absCh, pvSeed);

                    StreetSurfaceCell pvCell;
                    pvCell.streetId = st.id;
                    pvCell.district = st.district;
                    pvCell.roadKind = st.kind;
                    pvCell.zone = "pavement";
                    pvCell.x = streetDressRound3(px);
                    pvCell.y = streetDressRound3(py);
                    pvCell.z = streetDressRound3(pvZ);
                    pvCell.yawDeg = streetDressRound3(seg.yawDeg);
                    pvCell.lengthM = streetDressRound3(stepLen);
                    pvCell.widthM = streetDressRound3(std::max(0.85, seg.totalHalfW - seg.kerbOuterW));
                    pvCell.variantGroup = pvPrimaryGrp;
                    pvCell.primaryLayerId = pvSample.primaryLayer;
                    pvCell.secondaryLayerId = pvSample.secondaryLayer;
                    pvCell.blendWeight = pvSample.blendWeight;
                    pvCell.wetness = streetDressRound3(wetness);
                    pvCell.wear = streetDressRound3(wear);
                    usedLayers.insert(pvCell.primaryLayerId);
                    usedLayers.insert(pvCell.secondaryLayerId);
                    out.surfaces.push_back(std::move(pvCell));

                    // Emit kerb & gutter strips (clipped cleanly at cross-streets).
                    if (st.kerbs && (stepIdx % 2 == 0) && seg.carriagewayHalfW > 0.01) {
                        const double kx = cx + seg.nx * (sSign * (seg.gutterOuterW + 0.5 * st.kerbW));
                        const double ky = cy + seg.ny * (sSign * (seg.gutterOuterW + 0.5 * st.kerbW));
                        if (ctx.inTile(kx, ky) && !kPool.empty() &&
                            !streetDressInOtherStreetCorridor(ctx, st.streetIdx, kx, ky, 0.15)) {
                            const auto kSample = streetDressSampleSoftPatch(
                                kPool, absCh, 24.0, stSurfSeed ^ sideSalt ^ 0x33003300ULL);
                            StreetSurfaceCell kCell;
                            kCell.streetId = st.id;
                            kCell.district = st.district;
                            kCell.roadKind = st.kind;
                            kCell.zone = "kerb";
                            kCell.x = streetDressRound3(kx);
                            kCell.y = streetDressRound3(ky);
                            kCell.z = streetDressRound3(sampleStreetGroundZ(tile, kx, ky) + seg.kerbHeightM);
                            kCell.yawDeg = streetDressRound3(seg.yawDeg);
                            kCell.lengthM = streetDressRound3(stepLen * 2.0);
                            kCell.widthM = streetDressRound3(std::max(0.20, st.kerbW));
                            kCell.variantGroup = kGrpOut;
                            kCell.primaryLayerId = kSample.primaryLayer;
                            kCell.secondaryLayerId = kSample.secondaryLayer;
                            kCell.blendWeight = kSample.blendWeight;
                            kCell.wetness = streetDressRound3(wetness);
                            kCell.wear = streetDressRound3(wear);
                            usedLayers.insert(kCell.primaryLayerId);
                            usedLayers.insert(kCell.secondaryLayerId);
                            out.surfaces.push_back(std::move(kCell));
                        }

                        const double gx = cx + seg.nx * (sSign * (seg.carriagewayHalfW + 0.5 * st.gutterW));
                        const double gy = cy + seg.ny * (sSign * (seg.carriagewayHalfW + 0.5 * st.gutterW));
                        if (ctx.inTile(gx, gy) && !gPool.empty() &&
                            !streetDressInOtherStreetCorridor(ctx, st.streetIdx, gx, gy, 0.15)) {
                            const auto gSample = streetDressSampleSoftPatch(
                                gPool, absCh, 20.0, stSurfSeed ^ sideSalt ^ 0x44004400ULL);
                            StreetSurfaceCell gCell;
                            gCell.streetId = st.id;
                            gCell.district = st.district;
                            gCell.roadKind = st.kind;
                            gCell.zone = "gutter";
                            gCell.x = streetDressRound3(gx);
                            gCell.y = streetDressRound3(gy);
                            gCell.z = streetDressRound3(sampleStreetGroundZ(tile, gx, gy) - 0.02);
                            gCell.yawDeg = streetDressRound3(seg.yawDeg);
                            gCell.lengthM = streetDressRound3(stepLen * 2.0);
                            gCell.widthM = streetDressRound3(std::max(0.30, st.gutterW));
                            gCell.variantGroup = gGrpOut;
                            gCell.primaryLayerId = gSample.primaryLayer;
                            gCell.secondaryLayerId = gSample.secondaryLayer;
                            gCell.blendWeight = gSample.blendWeight;
                            gCell.wetness = streetDressRound3(std::min(1.0, wetness + 0.12));
                            gCell.wear = streetDressRound3(wear);
                            usedLayers.insert(gCell.primaryLayerId);
                            usedLayers.insert(gCell.secondaryLayerId);
                            out.surfaces.push_back(std::move(gCell));
                        }
                    }
                }
            }
        }
    }

    // PASS 1C: Exact-centered zebra crossing carriageway cells + tactile paving aprons on both pavements
    {
        std::string tacGrp;
        const auto tacPool = streetDressResolveLayerPool(rules, {"tactile_crossing"}, tacGrp);
        std::string crCwGrp;
        const auto crCwPool = streetDressResolveLayerPool(rules, {"asphalt_carriageway"}, crCwGrp);
        for (std::size_t cIdx = 0U; cIdx < ctx.crossingInfos.size(); ++cIdx) {
            const auto &cr = ctx.crossingInfos[cIdx];
            const auto &st = ctx.streets[static_cast<std::size_t>(cr.streetIdx)];
            if (!crCwPool.empty() && ctx.inTile(cr.x, cr.y)) {
                StreetSurfaceCell cc;
                cc.streetId = st.id;
                cc.district = st.district;
                cc.roadKind = st.kind;
                cc.zone = "crossing";
                cc.x = streetDressRound3(cr.x);
                cc.y = streetDressRound3(cr.y);
                cc.z = streetDressRound3(sampleStreetGroundZ(tile, cr.x, cr.y));
                cc.yawDeg = streetDressRound3(cr.yawDeg);
                cc.lengthM = 3.2;
                cc.widthM = streetDressRound3(cr.cwHalfW * 2.0);
                cc.variantGroup = crCwGrp;
                cc.primaryLayerId = crCwPool[cIdx % crCwPool.size()];
                cc.secondaryLayerId = crCwPool[(cIdx + 1U) % crCwPool.size()];
                cc.blendWeight = 0.20;
                cc.wetness = 0.78;
                cc.wear = 0.62;
                usedLayers.insert(cc.primaryLayerId);
                usedLayers.insert(cc.secondaryLayerId);
                out.surfaces.push_back(std::move(cc));
            }
            if (!tacPool.empty()) {
                const double tacW = std::min(1.15, std::max(0.55, cr.pavementEachW * 0.60));
                const std::string &prim = tacPool[cIdx % tacPool.size()];
                const std::string &secL = tacPool[(cIdx + 1U) % tacPool.size()];
                for (int side : {-1, 1}) {
                    const double sSign = static_cast<double>(side);
                    const double tx = cr.x + cr.nx * (sSign * (cr.kerbOuterW + 0.5 * tacW));
                    const double ty = cr.y + cr.ny * (sSign * (cr.kerbOuterW + 0.5 * tacW));
                    if (!ctx.inTile(tx, ty)) {
                        continue;
                    }
                    StreetSurfaceCell tc;
                    tc.streetId = st.id;
                    tc.district = st.district;
                    tc.roadKind = st.kind;
                    tc.zone = "tactile";
                    tc.x = streetDressRound3(tx);
                    tc.y = streetDressRound3(ty);
                    tc.z = streetDressRound3(sampleStreetGroundZ(tile, tx, ty) + cr.kerbHeightM + 0.005);
                    tc.yawDeg = streetDressRound3(cr.yawDeg);
                    tc.lengthM = 3.0;
                    tc.widthM = streetDressRound3(tacW);
                    tc.variantGroup = tacGrp;
                    tc.primaryLayerId = prim;
                    tc.secondaryLayerId = secL;
                    tc.blendWeight = 0.0;
                    tc.wetness = 0.72;
                    tc.wear = 0.45;
                    usedLayers.insert(tc.primaryLayerId);
                    usedLayers.insert(tc.secondaryLayerId);
                    out.surfaces.push_back(std::move(tc));
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // PASS 2A: Structural zebra bars & stop bars at every real crossing
    // -------------------------------------------------------------------------
    {
        Rng markRng(splitMix64(seed ^ kStreetDressStreamDecals ^ 0x7777ULL), kStreetDressStreamDecals);
        for (const auto &cr : ctx.crossingInfos) {
            const auto &st = ctx.streets[static_cast<std::size_t>(cr.streetIdx)];
            const double halfSpan = std::max(0.6, cr.cwHalfW - 0.55);
            const double barStep = 0.90;
            const int barCount = std::max(3, static_cast<int>(std::floor((2.0 * halfSpan) / barStep)) + 1);
            for (int bIdx = 0; bIdx < barCount; ++bIdx) {
                if (static_cast<int>(out.decals.size()) >= rules.maxDecalsPerTile) {
                    break;
                }
                const double lat =
                    -halfSpan + (barCount > 1 ? (2.0 * halfSpan) * (static_cast<double>(bIdx) /
                                                                     static_cast<double>(barCount - 1))
                                              : 0.0);
                const double bx = cr.x + cr.nx * lat;
                const double by = cr.y + cr.ny * lat;
                if (!ctx.inTile(bx, by)) {
                    continue;
                }
                StreetDecalInstance bar;
                bar.decalId = "paint_wear_zebra_bar";
                bar.category = "marking";
                bar.streetId = st.id;
                bar.district = st.district;
                bar.zone = "crossing";
                bar.x = streetDressRound3(bx);
                bar.y = streetDressRound3(by);
                bar.z = streetDressRound3(sampleStreetGroundZ(tile, bx, by) + 0.008);
                bar.yawDeg = streetDressRound3(cr.yawDeg);
                bar.widthM = 0.45;
                bar.lengthM = 2.70;
                bar.opacity = streetDressRound3(0.68 + 0.22 * static_cast<double>(markRng.unit()));
                bar.roughness = 0.58;
                bar.seed = markRng.next();
                out.decals.push_back(std::move(bar));
            }

            // Stop bar(s) 2.2 m before the zebra crossing across the incoming lane(s).
            std::vector<double> stopDirs;
            if (cr.isJunctionApproach) {
                stopDirs.push_back(cr.approachDirSign);
            } else {
                stopDirs.push_back(-1.0);
                stopDirs.push_back(1.0);
            }
            const double barLen = streetDressClamp(cr.cwHalfW - 0.35, 1.4, 2.85);
            for (double dSign : stopDirs) {
                if (static_cast<int>(out.decals.size()) >= rules.maxDecalsPerTile) {
                    break;
                }
                // Approach travelling toward crossing from dSign side uses right-hand lane.
                const double laneSide = dSign > 0.0 ? 1.0 : -1.0;
                const double sx = cr.x + cr.tx * (dSign * 2.2) + cr.nx * (laneSide * 0.5 * cr.cwHalfW);
                const double sy = cr.y + cr.ty * (dSign * 2.2) + cr.ny * (laneSide * 0.5 * cr.cwHalfW);
                if (!ctx.inTile(sx, sy)) {
                    continue;
                }
                StreetDecalInstance sb;
                sb.decalId = "paint_wear_stop_bar";
                sb.category = "marking";
                sb.streetId = st.id;
                sb.district = st.district;
                sb.zone = "junction";
                sb.x = streetDressRound3(sx);
                sb.y = streetDressRound3(sy);
                sb.z = streetDressRound3(sampleStreetGroundZ(tile, sx, sy) + 0.008);
                sb.yawDeg = streetDressRound3(streetDressWrapDeg(cr.yawDeg + 90.0));
                sb.widthM = 0.36;
                sb.lengthM = streetDressRound3(barLen);
                sb.opacity = streetDressRound3(0.66 + 0.22 * static_cast<double>(markRng.unit()));
                sb.roughness = 0.58;
                sb.seed = markRng.next();
                out.decals.push_back(std::move(sb));
            }
        }
    }

    // -------------------------------------------------------------------------
    // PASS 2B: Distributed per-street wear, puddle, organic, grime & lane markings
    // -------------------------------------------------------------------------
    const int remainingDecalPool =
        std::max(0, rules.maxDecalsPerTile - 80 - static_cast<int>(out.decals.size()));

    for (const auto &st : ctx.streets) {
        if (st.inTileLengthM < 2.0 || static_cast<int>(out.decals.size()) >= rules.maxDecalsPerTile) {
            continue;
        }
        const double stShare = st.inTileLengthM / totalLen;
        const int streetDecalCap =
            std::max(st.inTileLengthM >= 30.0 ? 16 : 6,
                     static_cast<int>(std::floor(static_cast<double>(remainingDecalPool) * stShare)));
        int streetDecalsPlaced = 0;

        const std::uint64_t streetSeed = streetDressHashString(seed ^ kStreetDressStreamDecals, st.id);

        // 2B-1. Clean centre dashes stopping strictly before stop bars & crossings!
        if (st.carriagewayHalfW >= 2.8 &&
            (st.kind == "Boulevard" || st.kind == "Street" || st.kind == "Avenue" || st.kind == "Road")) {
            Rng dashRng(splitMix64(streetSeed ^ 0xCA5E1111ULL), kStreetDressStreamDecals);
            const double dashPitch = 8.5;
            const int dashBudget = std::max(4, streetDecalCap / 3);
            int dashesPlaced = 0;
            for (double ch = 4.0; ch + 4.0 < st.totalLengthM && dashesPlaced < dashBudget &&
                                  streetDecalsPlaced < streetDecalCap;
                 ch += dashPitch) {
                if (streetDressInStreetStopZone(st, ch)) {
                    continue;
                }
                bool nearCross = false;
                for (double crossCh : st.crossingChainages) {
                    if (std::abs(ch - crossCh) < 4.5) {
                        nearCross = true;
                        break;
                    }
                }
                if (nearCross) {
                    continue;
                }
                int si = -1;
                double u = 0.0;
                if (!streetDressLocateChainage(ctx, st, ch, si, u)) {
                    continue;
                }
                const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
                const double dx = seg.x0 + seg.tx * u;
                const double dy = seg.y0 + seg.ty * u;
                if (!ctx.inTile(dx, dy) || streetDressInOtherStreetCorridor(ctx, st.streetIdx, dx, dy, 0.5)) {
                    continue;
                }
                StreetDecalInstance di;
                di.decalId = "paint_wear_centre_dash";
                di.category = "marking";
                di.streetId = st.id;
                di.district = st.district;
                di.zone = "carriageway";
                di.x = streetDressRound3(dx);
                di.y = streetDressRound3(dy);
                di.z = streetDressRound3(sampleStreetGroundZ(tile, dx, dy) + 0.007);
                di.yawDeg = streetDressRound3(seg.yawDeg);
                di.widthM = 0.15;
                di.lengthM = streetDressRound3(2.2 + 0.3 * static_cast<double>(dashRng.unit()));
                di.opacity = streetDressRound3(0.58 + 0.28 * static_cast<double>(dashRng.unit()));
                di.roughness = 0.58;
                di.seed = dashRng.next();
                out.decals.push_back(std::move(di));
                ++dashesPlaced;
                ++streetDecalsPlaced;
            }
        }

        // 2B-2. All other wear/puddle/grime/organic decals with per-rule fair cap on this street.
        std::vector<const StreetDecalRule *> activeRules;
        for (const auto &rule : rules.decals) {
            if (rule.id == "paint_wear_centre_dash" || rule.id == "paint_wear_zebra_bar" ||
                rule.id == "paint_wear_stop_bar" || rule.densityPer100m <= 0.01) {
                continue;
            }
            const double rkMult = streetDressLookupMult(rule.roadKindMult, st.kind, 0.8);
            const double dMult = streetDressLookupMult(rule.districtMult, st.district, 0.8);
            if (rule.densityPer100m * rkMult * dMult <= 0.05) {
                continue;
            }
            if ((rule.placement == "carriageway" || rule.placement == "wheel_track") &&
                st.carriagewayHalfW <= 0.01) {
                continue;
            }
            if ((rule.placement == "gutter" || rule.placement == "kerb_edge") && !st.kerbs) {
                continue;
            }
            activeRules.push_back(&rule);
        }

        const int perRuleCap = activeRules.empty()
                                   ? 0
                                   : std::max(2, (streetDecalCap - streetDecalsPlaced) /
                                                     static_cast<int>(activeRules.size()) +
                                                     2);

        for (const StreetDecalRule *rulePtr : activeRules) {
            if (streetDecalsPlaced >= streetDecalCap ||
                static_cast<int>(out.decals.size()) >= rules.maxDecalsPerTile) {
                break;
            }
            const auto &rule = *rulePtr;
            const double rkMult = streetDressLookupMult(rule.roadKindMult, st.kind, 0.8);
            const double dMult = streetDressLookupMult(rule.districtMult, st.district, 0.8);
            const double effDensity = rule.densityPer100m * rkMult * dMult;
            const double pitch = std::max(rule.minSpacingM, 100.0 / effDensity);

            Rng decRng(splitMix64(streetSeed ^ (rule.seedOffset * 0x9E3779B97F4A7C15ULL)),
                       kStreetDressStreamDecals);

            int placedForRule = 0;
            double ch = decRng.range(1.5f, static_cast<float>(std::min(pitch, 14.0)));
            while (ch + 1.5 < st.totalLengthM && placedForRule < perRuleCap &&
                   streetDecalsPlaced < streetDecalCap &&
                   static_cast<int>(out.decals.size()) < rules.maxDecalsPerTile) {
                int si = -1;
                double u = 0.0;
                if (streetDressLocateChainage(ctx, st, ch, si, u)) {
                    const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
                    const double bx = seg.x0 + seg.tx * u;
                    const double by = seg.y0 + seg.ty * u;
                    const double sSign = decRng.below(2U) == 0U ? -1.0 : 1.0;

                    double latOff = 0.0;
                    double zAdd = 0.005;
                    bool keep = true;

                    if (rule.placement == "carriageway") {
                        if (streetDressInStreetJunctionCw(st, ch)) {
                            keep = false;
                        }
                        latOff = (static_cast<double>(decRng.unit()) * 2.0 - 1.0) *
                                 std::max(0.1, seg.carriagewayHalfW - 0.55);
                    } else if (rule.placement == "wheel_track") {
                        if (streetDressInStreetJunctionCw(st, ch)) {
                            keep = false;
                        }
                        const double track = std::min(seg.carriagewayHalfW * 0.52, 1.75);
                        latOff = sSign * track + (static_cast<double>(decRng.unit()) - 0.5) * 0.30;
                    } else if (rule.placement == "gutter") {
                        if (streetDressInStreetJunctionPave(st, ch, 1.0)) {
                            keep = false;
                        }
                        latOff = sSign * (seg.carriagewayHalfW + 0.5 * st.gutterW);
                        zAdd = -0.015;
                    } else if (rule.placement == "kerb_edge") {
                        if (streetDressInStreetJunctionPave(st, ch, 1.5)) {
                            keep = false;
                        }
                        latOff = sSign * (seg.gutterOuterW + 0.14);
                        zAdd = seg.kerbHeightM + 0.004;
                    } else if (rule.placement == "pavement" || rule.placement == "lamp_foot") {
                        if (streetDressInStreetJunctionPave(st, ch, 1.0)) {
                            keep = false;
                        }
                        const double pvMid = seg.carriagewayHalfW > 0.01
                                                 ? 0.5 * (seg.kerbOuterW + seg.totalHalfW)
                                                 : 0.35 * seg.totalHalfW;
                        latOff = sSign * pvMid;
                        zAdd = seg.kerbHeightM + 0.004;
                    } else if (rule.placement == "market_apron") {
                        if (streetDressInStreetJunctionPave(st, ch, 1.0) ||
                            (!ctx.isMarketZone(bx, by) && st.district != "HA" && st.district != "DC")) {
                            keep = false;
                        }
                        latOff = sSign * (seg.kerbOuterW + 0.60 * st.pavementEachW);
                        zAdd = seg.kerbHeightM + 0.004;
                    } else if (rule.placement == "under_bridge") {
                        if (!ctx.isUnderBridge(bx, by)) {
                            keep = false;
                        }
                        latOff = sSign * (seg.carriagewayHalfW + 0.55);
                        zAdd = 0.005;
                    } else if (rule.placement == "junction") {
                        keep = streetDressInStreetStopZone(st, ch) && !streetDressInStreetJunctionCw(st, ch);
                        latOff = sSign * (0.5 * seg.carriagewayHalfW);
                    }

                    const double dx = bx + seg.nx * latOff;
                    const double dy = by + seg.ny * latOff;
                    if (keep && ctx.inTile(dx, dy)) {
                        if ((rule.placement == "pavement" || rule.placement == "kerb_edge" ||
                             rule.placement == "gutter" || rule.placement == "market_apron") &&
                            streetDressInOtherStreetCorridor(ctx, st.streetIdx, dx, dy, 0.25)) {
                            keep = false;
                        }
                    } else {
                        keep = false;
                    }

                    if (keep) {
                        double yaw = seg.yawDeg;
                        if (rule.yawMode == "across_road") {
                            yaw += 90.0;
                        } else if (rule.yawMode == "random") {
                            yaw = static_cast<double>(decRng.unit()) * 360.0;
                        } else {
                            yaw += (static_cast<double>(decRng.unit()) - 0.5) * 6.0;
                        }
                        const double dw =
                            std::min(2.0, rule.minW + (rule.maxW - rule.minW) * static_cast<double>(decRng.unit()));
                        const double dl =
                            std::min(2.90, rule.minL + (rule.maxL - rule.minL) * static_cast<double>(decRng.unit()));
                        const double op =
                            rule.opacityMin + (rule.opacityMax - rule.opacityMin) * static_cast<double>(decRng.unit());

                        StreetDecalInstance di;
                        di.decalId = rule.id;
                        di.category = rule.category;
                        di.streetId = st.id;
                        di.district = st.district;
                        di.zone = rule.placement;
                        di.x = streetDressRound3(dx);
                        di.y = streetDressRound3(dy);
                        di.z = streetDressRound3(sampleStreetGroundZ(tile, dx, dy) + zAdd);
                        di.yawDeg = streetDressRound3(streetDressWrapDeg(yaw));
                        di.widthM = streetDressRound3(dw);
                        di.lengthM = streetDressRound3(dl);
                        di.opacity = streetDressRound3(op);
                        di.roughness = streetDressRound3(rule.roughnessOverride);
                        di.seed = decRng.next();
                        out.decals.push_back(std::move(di));
                        ++placedForRule;
                        ++streetDecalsPlaced;
                    }
                }
                ch += pitch * (0.75 + 0.50 * static_cast<double>(decRng.unit()));
            }
        }

        // Guaranteed coverage fallback: every street >= 25 m in-tile gets at least 1 realistic decal.
        if (st.inTileLengthM >= 25.0 && streetDecalsPlaced == 0 &&
            static_cast<int>(out.decals.size()) < rules.maxDecalsPerTile) {
            Rng fbRng(splitMix64(streetSeed ^ 0xFBDEC001ULL), kStreetDressStreamDecals);
            for (double ch = 4.0; ch + 2.0 < st.totalLengthM; ch += 4.0) {
                int si = -1;
                double u = 0.0;
                if (!streetDressLocateChainage(ctx, st, ch, si, u)) {
                    continue;
                }
                const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
                const double lat = seg.carriagewayHalfW > 0.01 ? 0.5 * (seg.kerbOuterW + seg.totalHalfW) : 0.0;
                const double dx = seg.x0 + seg.tx * u + seg.nx * lat;
                const double dy = seg.y0 + seg.ty * u + seg.ny * lat;
                if (!ctx.inTile(dx, dy)) {
                    continue;
                }
                StreetDecalInstance di;
                di.decalId = "puddle_low_spot";
                di.category = "wet";
                di.streetId = st.id;
                di.district = st.district;
                di.zone = "pavement";
                di.x = streetDressRound3(dx);
                di.y = streetDressRound3(dy);
                di.z = streetDressRound3(sampleStreetGroundZ(tile, dx, dy) + seg.kerbHeightM + 0.004);
                di.yawDeg = streetDressRound3(seg.yawDeg);
                di.widthM = 0.95;
                di.lengthM = 1.35;
                di.opacity = 0.48;
                di.roughness = 0.05;
                di.seed = fbRng.next();
                out.decals.push_back(std::move(di));
                ++streetDecalsPlaced;
                break;
            }
        }
    }

    // -------------------------------------------------------------------------
    // PASS 3: Calibrated Infrastructure — Inlets, Manholes, Road-Kind Lighting,
    //         Crossing Signs, Straight Kerb Bollard Rows & Junction Signals
    // -------------------------------------------------------------------------
    int litPropCount = 0;

    auto findPropRule = [&](const std::string &id) -> const StreetPropRule * {
        auto it = rules.props.find(id);
        return it == rules.props.end() ? nullptr : &it->second;
    };

    const StreetPropRule *inletRule = findPropRule("ThalassaStormInlet");
    const StreetPropRule *underLampRule = findPropRule("ThalassaUnderBridgeLight");
    const StreetPropRule *lanternStrRule = findPropRule("ThalassaLanternString");
    const StreetPropRule *hangLanternRule = findPropRule("ThalassaHangingLantern");
    const StreetPropRule *bladeSignRule = findPropRule("ThalassaBladeSignLit");
    const StreetPropRule *crossSignRule = findPropRule("StreetSignCrossing");

    std::vector<const StreetPropRule *> manholeRules;
    for (const char *mhId :
         {"ThalassaManholeAccess", "PropManholeCoverHeavy", "MsManholeMetal", "MsManholeFrame"}) {
        if (const auto *r = findPropRule(mhId); r != nullptr) {
            manholeRules.push_back(r);
        }
    }

    const int infraTileBudget = static_cast<int>(std::floor(rules.maxPropsPerTile * 0.45));

    for (const auto &st : ctx.streets) {
        if (st.inTileLengthM < 2.0) {
            continue;
        }
        const double stShare = st.inTileLengthM / totalLen;
        const int stInfraCap =
            std::max(st.inTileLengthM >= 30.0 ? 8 : 3,
                     static_cast<int>(std::floor(static_cast<double>(infraTileBudget) * stShare)));
        int stInfraPlaced = 0;

        const std::uint64_t streetSeed = streetDressHashString(seed ^ kStreetDressStreamInfra, st.id);
        Rng infraRng(streetSeed, kStreetDressStreamInfra);

        // 3a. Storm drain inlets: strictly IN the gutter line, outside junctions/cross-streets,
        //     every 36 m per gutter on Boulevards/Streets, 40 m staggered on Lanes, plus terrain low points.
        if (inletRule != nullptr && st.kerbs && st.carriagewayHalfW > 0.01) {
            const double inletPitch = (st.kind == "Lane") ? 40.0 : 36.0;
            int inletStep = 0;
            for (double ch = 12.0; ch + 8.0 < st.totalLengthM && stInfraPlaced < stInfraCap; ch += inletPitch) {
                ++inletStep;
                if (streetDressInStreetJunctionPave(st, ch, 2.0)) {
                    continue;
                }
                int si = -1;
                double u = 0.0;
                if (!streetDressLocateChainage(ctx, st, ch, si, u)) {
                    continue;
                }
                const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
                const double bx = seg.x0 + seg.tx * u;
                const double by = seg.y0 + seg.ty * u;
                const bool isLane = (st.kind == "Lane");
                const std::array<int, 2> bothSides = {-1, 1};
                for (int sideIdx = 0; sideIdx < 2; ++sideIdx) {
                    if (isLane && ((inletStep + sideIdx) % 2 != 0)) {
                        continue;
                    }
                    const int side = bothSides[static_cast<std::size_t>(sideIdx)];
                    const double lat = static_cast<double>(side) * (seg.carriagewayHalfW + 0.5 * st.gutterW);
                    const double ix = bx + seg.nx * lat;
                    const double iy = by + seg.ny * lat;
                    if (!ctx.inTile(ix, iy) ||
                        streetDressInOtherStreetCorridor(ctx, st.streetIdx, ix, iy, 0.5)) {
                        continue;
                    }
                    if (streetDressEmitProp(ctx,
                                            tile,
                                            rules,
                                            out,
                                            *inletRule,
                                            st.id,
                                            st.district,
                                            "",
                                            ix,
                                            iy,
                                            seg.kerbHeightM,
                                            seg.yawDeg + (side > 0 ? 0.0 : 180.0),
                                            1.0,
                                            hour,
                                            false,
                                            false,
                                            litPropCount,
                                            districtLitCount,
                                            districtLitCap)) {
                        ++stInfraPlaced;
                    }
                }
            }
            // Also place inlets at local terrain low points along kerbed streets.
            if (st.totalLengthM >= 36.0) {
                for (double ch = 18.0; ch + 18.0 < st.totalLengthM && stInfraPlaced < stInfraCap; ch += 12.0) {
                    if (streetDressInStreetJunctionPave(st, ch, 2.0)) {
                        continue;
                    }
                    int siM = -1;
                    double uM = 0.0;
                    int siP = -1;
                    double uP = 0.0;
                    int siN = -1;
                    double uN = 0.0;
                    if (!streetDressLocateChainage(ctx, st, ch, siM, uM) ||
                        !streetDressLocateChainage(ctx, st, ch - 12.0, siP, uP) ||
                        !streetDressLocateChainage(ctx, st, ch + 12.0, siN, uN)) {
                        continue;
                    }
                    const auto &segM = ctx.segments[static_cast<std::size_t>(siM)];
                    const auto &segP = ctx.segments[static_cast<std::size_t>(siP)];
                    const auto &segN = ctx.segments[static_cast<std::size_t>(siN)];
                    const double bx = segM.x0 + segM.tx * uM;
                    const double by = segM.y0 + segM.ty * uM;
                    if (!ctx.inTile(bx, by)) {
                        continue;
                    }
                    const double zMid = sampleStreetGroundZ(tile, bx, by);
                    const double zPrev = sampleStreetGroundZ(tile, segP.x0 + segP.tx * uP, segP.y0 + segP.ty * uP);
                    const double zNext = sampleStreetGroundZ(tile, segN.x0 + segN.tx * uN, segN.y0 + segN.ty * uN);
                    if (zMid + 0.03 < zPrev && zMid + 0.03 < zNext) {
                        for (int side : {-1, 1}) {
                            const double lat =
                                static_cast<double>(side) * (segM.carriagewayHalfW + 0.5 * st.gutterW);
                            const double ix = bx + segM.nx * lat;
                            const double iy = by + segM.ny * lat;
                            if (!ctx.inTile(ix, iy) ||
                                streetDressInOtherStreetCorridor(ctx, st.streetIdx, ix, iy, 0.5)) {
                                continue;
                            }
                            if (streetDressEmitProp(ctx,
                                                    tile,
                                                    rules,
                                                    out,
                                                    *inletRule,
                                                    st.id,
                                                    st.district,
                                                    "",
                                                    ix,
                                                    iy,
                                                    segM.kerbHeightM,
                                                    segM.yawDeg + (side > 0 ? 0.0 : 180.0),
                                                    1.0,
                                                    hour,
                                                    false,
                                                    false,
                                                    litPropCount,
                                                    districtLitCount,
                                                    districtLitCap)) {
                                ++stInfraPlaced;
                            }
                        }
                    }
                }
            }
        }

        // 3b. Flush inspection manholes every 65 m along Boulevard / Street carriageways (outside junctions).
        if (!manholeRules.empty() && st.carriagewayHalfW >= 2.6) {
            int mhSerial = 0;
            for (double ch = 22.0; ch + 12.0 < st.totalLengthM && stInfraPlaced < stInfraCap; ch += 65.0) {
                if (streetDressInStreetJunctionCw(st, ch, 2.0)) {
                    continue;
                }
                int si = -1;
                double u = 0.0;
                if (!streetDressLocateChainage(ctx, st, ch, si, u)) {
                    continue;
                }
                const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
                const double side = (mhSerial % 2 == 0) ? 1.0 : -1.0;
                const double lat = side * (seg.carriagewayHalfW * 0.42);
                const double mx = seg.x0 + seg.tx * u + seg.nx * lat;
                const double my = seg.y0 + seg.ty * u + seg.ny * lat;
                const StreetPropRule *mhRule =
                    manholeRules[static_cast<std::size_t>(mhSerial) % manholeRules.size()];
                ++mhSerial;
                if (streetDressEmitProp(ctx,
                                        tile,
                                        rules,
                                        out,
                                        *mhRule,
                                        st.id,
                                        st.district,
                                        "",
                                        mx,
                                        my,
                                        0.0,
                                        seg.yawDeg,
                                        1.0,
                                        hour,
                                        false,
                                        false,
                                        litPropCount,
                                        districtLitCount,
                                        districtLitCap)) {
                    ++stInfraPlaced;
                }
            }
        }

        // 3c. Road-kind & district lighting:
        //     - Boulevards / Avenues: main road lamps 30 m staggered
        //     - Streets / Roads: street lamps 28 m staggered
        //     - Lanes / Alleys: hanging catenary lanterns & wall lamps (NO highway poles!)
        //     - UnderBridge: soffit lamps every 18 m
        if (st.kind == "Lane") {
            const double alleyPitch = (st.district == "HA" || st.hasMarketZone) ? 20.0 : 26.0;
            int alleyStep = 0;
            for (double ch = 10.0; ch + 8.0 < st.totalLengthM && stInfraPlaced < stInfraCap; ch += alleyPitch) {
                ++alleyStep;
                if (streetDressInStreetJunctionCw(st, ch)) {
                    continue;
                }
                int si = -1;
                double u = 0.0;
                if (!streetDressLocateChainage(ctx, st, ch, si, u)) {
                    continue;
                }
                const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
                const double bx = seg.x0 + seg.tx * u;
                const double by = seg.y0 + seg.ty * u;
                const bool marketAlley = (st.district == "HA" || ctx.isMarketZone(bx, by));
                const StreetPropRule *pickLamp =
                    (marketAlley && lanternStrRule != nullptr) ? lanternStrRule : hangLanternRule;
                if (pickLamp != nullptr) {
                    const double sSign = (alleyStep % 2 == 0) ? 1.0 : -1.0;
                    const double lat = (pickLamp == lanternStrRule) ? 0.0 : sSign * (seg.totalHalfW - 0.30);
                    if (streetDressEmitProp(ctx,
                                            tile,
                                            rules,
                                            out,
                                            *pickLamp,
                                            st.id,
                                            st.district,
                                            "",
                                            bx + seg.nx * lat,
                                            by + seg.ny * lat,
                                            seg.kerbHeightM,
                                            seg.yawDeg,
                                            1.0,
                                            hour,
                                            false,
                                            false,
                                            litPropCount,
                                            districtLitCount,
                                            districtLitCap)) {
                        ++stInfraPlaced;
                    }
                }
                if (bladeSignRule != nullptr && (st.district == "HA" || st.district == "CC" || marketAlley) &&
                    (alleyStep % 2 == 1)) {
                    const double sSign = (alleyStep % 4 == 1) ? 1.0 : -1.0;
                    const double lat = sSign * (seg.totalHalfW - 0.30);
                    if (streetDressEmitProp(ctx,
                                            tile,
                                            rules,
                                            out,
                                            *bladeSignRule,
                                            st.id,
                                            st.district,
                                            "",
                                            bx + seg.nx * lat,
                                            by + seg.ny * lat,
                                            seg.kerbHeightM,
                                            seg.yawDeg + (sSign > 0.0 ? -90.0 : 90.0),
                                            1.0,
                                            hour,
                                            false,
                                            false,
                                            litPropCount,
                                            districtLitCount,
                                            districtLitCap)) {
                        ++stInfraPlaced;
                    }
                }
            }
        } else {
            std::string lampId = "ThalassaStreetLampArm";
            if (st.district == "PA" || st.district == "HG") {
                lampId = findPropRule("PropStreetLampHeritage") != nullptr ? "PropStreetLampHeritage" : lampId;
            } else if (st.district == "HA" || st.district == "FU") {
                lampId = findPropRule("StreetStreetLightOld") != nullptr ? "StreetStreetLightOld" : lampId;
            } else if ((st.kind == "Boulevard" || st.kind == "Avenue") &&
                       findPropRule("StreetStreetLightSingle") != nullptr) {
                lampId = "StreetStreetLightSingle";
            } else if ((st.kind == "Boardwalk" || st.kind == "Footpath") &&
                       findPropRule("StreetPedestrianLamp") != nullptr) {
                lampId = "StreetPedestrianLamp";
            }
            const StreetPropRule *lampRule = findPropRule(lampId);
            const double lampPitch = (st.kind == "Boulevard" || st.kind == "Avenue") ? 30.0 : 28.0;
            int lampParity = 0;
            if (lampRule != nullptr && st.pavementEachW >= 0.85) {
                for (double ch = 12.0; ch + 8.0 < st.totalLengthM && stInfraPlaced < stInfraCap; ch += lampPitch) {
                    const double sSign = (lampParity++ % 2 == 0) ? 1.0 : -1.0;
                    if (streetDressInStreetJunctionPave(st, ch, 2.5)) {
                        continue;
                    }
                    int si = -1;
                    double u = 0.0;
                    if (!streetDressLocateChainage(ctx, st, ch, si, u)) {
                        continue;
                    }
                    const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
                    const double lampLat = seg.gutterOuterW + 0.55;
                    const double lx = seg.x0 + seg.tx * u + seg.nx * (sSign * lampLat);
                    const double ly = seg.y0 + seg.ty * u + seg.ny * (sSign * lampLat);
                    if (streetDressEmitProp(ctx,
                                            tile,
                                            rules,
                                            out,
                                            *lampRule,
                                            st.id,
                                            st.district,
                                            "",
                                            lx,
                                            ly,
                                            seg.kerbHeightM,
                                            seg.yawDeg + (sSign > 0.0 ? 0.0 : 180.0),
                                            1.0,
                                            hour,
                                            false,
                                            false,
                                            litPropCount,
                                            districtLitCount,
                                            districtLitCap)) {
                        ++stInfraPlaced;
                    }
                }
            }
        }

        // Under-bridge warm soffit lamps on any street passing beneath elevated viaducts.
        if (st.hasUnderBridge && underLampRule != nullptr) {
            for (double ch = 8.0; ch + 6.0 < st.totalLengthM && stInfraPlaced < stInfraCap; ch += 18.0) {
                int si = -1;
                double u = 0.0;
                if (!streetDressLocateChainage(ctx, st, ch, si, u)) {
                    continue;
                }
                const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
                const double bx = seg.x0 + seg.tx * u;
                const double by = seg.y0 + seg.ty * u;
                if (ctx.isUnderBridge(bx, by)) {
                    if (streetDressEmitProp(ctx,
                                            tile,
                                            rules,
                                            out,
                                            *underLampRule,
                                            st.id,
                                            st.district,
                                            "",
                                            bx,
                                            by,
                                            0.0,
                                            seg.yawDeg,
                                            1.0,
                                            hour,
                                            false,
                                            false,
                                            litPropCount,
                                            districtLitCount,
                                            districtLitCap)) {
                        ++stInfraPlaced;
                    }
                }
            }
        }

        // Occasional glowing vertical blade signs on CC/HA/ST streets (mounted on building edge).
        if (st.kind != "Lane" && bladeSignRule != nullptr &&
            (st.district == "CC" || st.district == "HA" || st.district == "ST")) {
            for (double ch = 18.0; ch + 12.0 < st.totalLengthM && stInfraPlaced < stInfraCap; ch += 38.0) {
                if (streetDressInStreetJunctionPave(st, ch, 2.0) || infraRng.unit() > 0.55f) {
                    continue;
                }
                int si = -1;
                double u = 0.0;
                if (!streetDressLocateChainage(ctx, st, ch, si, u)) {
                    continue;
                }
                const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
                const double sSign = infraRng.below(2U) == 0U ? -1.0 : 1.0;
                const double lat = sSign * (seg.totalHalfW - 0.30);
                if (streetDressEmitProp(ctx,
                                        tile,
                                        rules,
                                        out,
                                        *bladeSignRule,
                                        st.id,
                                        st.district,
                                        "",
                                        seg.x0 + seg.tx * u + seg.nx * lat,
                                        seg.y0 + seg.ty * u + seg.ny * lat,
                                        seg.kerbHeightM,
                                        seg.yawDeg + (sSign > 0.0 ? -90.0 : 90.0),
                                        1.0,
                                        hour,
                                        false,
                                        false,
                                        litPropCount,
                                        districtLitCount,
                                        districtLitCap)) {
                    ++stInfraPlaced;
                }
            }
        }
    }

    // 3d. Crossing signs (ONE per approach at real crossings ONLY) + straight kerb-parallel bollard rows
    //     0.50 m behind the kerb face flanking crossings and corners!
    auto pickDistrictBollard = [&](const std::string &dist, std::uint64_t h) -> const StreetPropRule * {
        std::vector<const char *> cands;
        if (dist == "CC" || dist == "PA") {
            cands = {"StreetBollardLight", "ThalassaKerbBollard", "MsMetalBollardHeavy", "MsMetalBollardSlim"};
        } else if (dist == "HG") {
            cands = {"MsCementBollard", "MsCementBollardShort", "StreetBollardSteel", "MsMetalBollardSlim"};
        } else {
            cands = {"StreetBollardConcrete", "MsCementBollard", "MsBrokenBollard", "MsMetalBollardHeavy"};
        }
        for (std::size_t tries = 0U; tries < cands.size(); ++tries) {
            const auto *r = findPropRule(cands[(h + tries) % cands.size()]);
            if (r != nullptr) {
                return r;
            }
        }
        return findPropRule("ThalassaKerbBollard");
    };

    for (std::size_t cIdx = 0U; cIdx < ctx.crossingInfos.size(); ++cIdx) {
        const auto &cr = ctx.crossingInfos[cIdx];
        const auto &st = ctx.streets[static_cast<std::size_t>(cr.streetIdx)];
        const auto &seg = ctx.segments[static_cast<std::size_t>(cr.segIdx)];

        // One StreetSignCrossing per real approach, on the kerb verge at the stop bar.
        if (crossSignRule != nullptr) {
            std::vector<double> signDirs;
            if (cr.isJunctionApproach) {
                signDirs.push_back(cr.approachDirSign);
            } else {
                signDirs.push_back(-1.0);
                signDirs.push_back(1.0);
            }
            for (double dSign : signDirs) {
                const double side = dSign > 0.0 ? 1.0 : -1.0;
                const double lat = cr.gutterOuterW + 0.50;
                const double sx = cr.x + cr.tx * (dSign * 2.4) + cr.nx * (side * lat);
                const double sy = cr.y + cr.ty * (dSign * 2.4) + cr.ny * (side * lat);
                streetDressEmitProp(ctx,
                                    tile,
                                    rules,
                                    out,
                                    *crossSignRule,
                                    st.id,
                                    st.district,
                                    "",
                                    sx,
                                    sy,
                                    cr.kerbHeightM,
                                    cr.yawDeg + (side > 0.0 ? 0.0 : 180.0),
                                    1.0,
                                    hour,
                                    false,
                                    true,
                                    litPropCount,
                                    districtLitCount,
                                    districtLitCap);
            }
        }

        // Straight kerb-parallel bollard row (3 bollards, 1.65 m exact pitch, 0.50 m behind kerb face)
        // flanking the crossing on the approach side — strictly within the same straight segment!
        const StreetPropRule *bolRule =
            pickDistrictBollard(st.district, splitMix64(seed ^ static_cast<std::uint64_t>(cIdx)));
        if (bolRule != nullptr && st.pavementEachW >= 1.1) {
            const double dirSign = cr.isJunctionApproach ? cr.approachDirSign : 1.0;
            const double bolLat = cr.gutterOuterW + 0.50;  // Exactly 0.50 m behind kerb face
            const double startCh = cr.chainageM + dirSign * 3.8;
            const double uStart = startCh - seg.chainageStart;
            for (int side : {-1, 1}) {
                const double sSign = static_cast<double>(side);
                const double yaw = seg.yawDeg + (sSign > 0.0 ? 0.0 : 180.0);
                for (int bIdx = 0; bIdx < 3; ++bIdx) {
                    const double uPos = uStart + dirSign * (static_cast<double>(bIdx) * 1.65);
                    if (uPos < 0.8 || uPos > seg.lengthM - 0.8) {
                        break;
                    }
                    const double bx = seg.x0 + seg.tx * uPos + seg.nx * (sSign * bolLat);
                    const double by = seg.y0 + seg.ty * uPos + seg.ny * (sSign * bolLat);
                    streetDressEmitProp(ctx,
                                        tile,
                                        rules,
                                        out,
                                        *bolRule,
                                        st.id,
                                        st.district,
                                        "",
                                        bx,
                                        by,
                                        cr.kerbHeightM,
                                        yaw,
                                        1.0,
                                        hour,
                                        false,
                                        false,
                                        litPropCount,
                                        districtLitCount,
                                        districtLitCap);
                }
            }
        }
    }

    // 3e. Junction corner signals, street-name signs & priority signs (aligned cleanly to kerb).
    {
        Rng juncRng(splitMix64(seed ^ (kStreetDressStreamInfra + 77ULL)), kStreetDressStreamInfra);
        const StreetPropRule *sigMast = findPropRule("StreetTrafficSignalMast");
        const StreetPropRule *sigPost = findPropRule("StreetTrafficSignalPost");
        const StreetPropRule *nameSign = findPropRule("StreetSignStreetName");
        const StreetPropRule *stopSign = findPropRule("StreetSignStop");
        const StreetPropRule *giveWaySign = findPropRule("StreetSignGiveWay");

        for (std::size_t jIdx = 0U; jIdx < ctx.junctionNodes.size(); ++jIdx) {
            const auto &jn = ctx.junctionNodes[jIdx];
            if (!ctx.inTile(jn.x, jn.y)) {
                continue;
            }
            const bool majorJn = (jn.primaryRoadKind == "Boulevard" || jn.primaryRoadKind == "Street" ||
                                  jn.primaryRoadKind == "Avenue");
            const double radYaw = jn.yawDeg * kStreetDressDegToRad;
            const double cosJ = std::cos(radYaw);
            const double sinJ = std::sin(radYaw);
            const double cxOff = jn.crossHalfW + jn.cornerRadiusM * 0.55 + 0.55;
            const double cyOff = jn.primaryHalfW + jn.cornerRadiusM * 0.55 + 0.55;

            int q = 0;
            for (int sx : {-1, 1}) {
                for (int sy : {-1, 1}) {
                    const double lx = static_cast<double>(sx) * cxOff;
                    const double ly = static_cast<double>(sy) * cyOff;
                    const double px = jn.x + lx * cosJ - ly * sinJ;
                    const double py = jn.y + lx * sinJ + ly * cosJ;

                    const StreetPropRule *pick = nullptr;
                    if (majorJn) {
                        if (q == 0 && sigMast != nullptr) {
                            pick = sigMast;
                        } else if (q == 2 && sigPost != nullptr) {
                            pick = sigPost;
                        } else if (q == 1 && nameSign != nullptr) {
                            pick = nameSign;
                        }
                    } else {
                        if (q == 0 && nameSign != nullptr) {
                            pick = nameSign;
                        } else if (q == 2) {
                            pick = (juncRng.below(2U) == 0U && stopSign != nullptr) ? stopSign : giveWaySign;
                        }
                    }
                    ++q;
                    if (pick != nullptr) {
                        streetDressEmitProp(ctx,
                                            tile,
                                            rules,
                                            out,
                                            *pick,
                                            "junction_" + std::to_string(jIdx),
                                            jn.district,
                                            "",
                                            px,
                                            py,
                                            rules.kerbHeightM,
                                            streetDressWrapDeg(jn.yawDeg + (sy > 0 ? 0.0 : 180.0)),
                                            1.0,
                                            hour,
                                            true,
                                            false,
                                            litPropCount,
                                            districtLitCount,
                                            districtLitCap);
                    }
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // PASS 4: Organic Street Clusters (reserved 30% tile budget, runs BEFORE Pass 5!
    //         Dense stall rows in Market & UnderBridge zones; rich variety in CC/HG/HA)
    // -------------------------------------------------------------------------
    int clusterSerial = 0;
    const int clusterTileBudget = static_cast<int>(std::floor(rules.maxPropsPerTile * 0.30));

    for (const auto &st : ctx.streets) {
        if (st.inTileLengthM < 8.0 || static_cast<int>(out.props.size()) >= rules.maxPropsPerTile) {
            continue;
        }
        const std::uint64_t cSeed = streetDressHashString(seed ^ kStreetDressStreamClusters, st.id);
        Rng clRng(cSeed, kStreetDressStreamClusters);

        std::vector<const StreetClusterRule *> regularEligible;
        std::vector<const StreetClusterRule *> marketEligible;
        std::vector<const StreetClusterRule *> underBridgeEligible;

        for (const auto &[cid, cl] : rules.clusters) {
            (void)cid;
            if (!cl.districts.empty() && !cl.districts.contains(st.district)) {
                continue;
            }
            if (!cl.roadKinds.empty() && !cl.roadKinds.contains(st.kind)) {
                continue;
            }
            if (findPropRule(cl.anchorPropId) == nullptr) {
                continue;
            }
            if (cl.requireUnderBridge) {
                underBridgeEligible.push_back(&cl);
            } else {
                regularEligible.push_back(&cl);
                if (cl.id == "market_stall_cluster" || cl.id == "noodle_bar_cluster" ||
                    cl.id == "harbour_fish_market_cluster" || cl.id == "cafe_seating_cluster" ||
                    cl.id == "quay_cargo_cluster") {
                    marketEligible.push_back(&cl);
                }
            }
        }
        if (regularEligible.empty() && underBridgeEligible.empty()) {
            continue;
        }

        const double stShare = st.inTileLengthM / totalLen;
        const double zoneBoost = (st.hasMarketZone || st.hasUnderBridge || st.district == "HA") ? 1.8 : 1.0;
        const int stClusterPropCap =
            std::max(10, static_cast<int>(std::floor(static_cast<double>(clusterTileBudget) * stShare * zoneBoost)));
        int stClusterPropsPlaced = 0;

        // Dense stall rows (pitch 9.5 m) in market & under-bridge corridors; 24-30 m elsewhere.
        const double basePitch =
            (st.hasMarketZone || st.hasUnderBridge || st.district == "HA") ? 11.0 : 24.0;
        std::size_t deckCursor = static_cast<std::size_t>(clRng.next());

        for (double ch = 8.0; ch + 6.0 < st.totalLengthM && stClusterPropsPlaced < stClusterPropCap &&
                              static_cast<int>(out.props.size()) < rules.maxPropsPerTile;
             ch += basePitch) {
            if (streetDressInStreetJunctionPave(st, ch, 2.0)) {
                continue;
            }
            int si = -1;
            double u = 0.0;
            if (!streetDressLocateChainage(ctx, st, ch, si, u)) {
                continue;
            }
            const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
            const double bx = seg.x0 + seg.tx * u;
            const double by = seg.y0 + seg.ty * u;
            if (!ctx.inTile(bx, by)) {
                continue;
            }
            const bool underBridge = ctx.isUnderBridge(bx, by);
            const bool inMarket = ctx.isMarketZone(bx, by) || (st.district == "HA" && st.kind == "Lane");

            const float spawnChance = (inMarket || underBridge) ? 0.92f : 0.65f;
            if (clRng.unit() > spawnChance) {
                continue;
            }

            const StreetClusterRule *chosenCl = nullptr;
            if (underBridge && !underBridgeEligible.empty() && clRng.unit() < 0.72f) {
                chosenCl = underBridgeEligible[deckCursor % underBridgeEligible.size()];
            } else if (inMarket && !marketEligible.empty()) {
                chosenCl = marketEligible[deckCursor % marketEligible.size()];
            } else if (!regularEligible.empty()) {
                chosenCl = regularEligible[deckCursor % regularEligible.size()];
            }
            ++deckCursor;

            if (chosenCl == nullptr) {
                continue;
            }
            const StreetPropRule *anchorRule = findPropRule(chosenCl->anchorPropId);
            if (anchorRule == nullptr) {
                continue;
            }

            // Try both pavement sides if first side is blocked by a doorway or tight plot.
            const int firstSide = clRng.below(2U) == 0U ? -1 : 1;
            const std::array<int, 2> trySides = {firstSide, -firstSide};
            bool anchorPlaced = false;
            double placedAx = 0.0;
            double placedAy = 0.0;
            double placedYaw = 0.0;
            double placedSign = 1.0;

            for (int side : trySides) {
                const double sSign = static_cast<double>(side);
                const double halfD = 0.5 * anchorRule->footprintD;
                // Keep stalls/kiosks tucked cleanly inside pavement corridor (away from kerb face).
                const double minLat = seg.kerbOuterW + halfD + 0.18;
                const double maxLat = seg.totalHalfW - halfD - 0.12;
                double latOff = minLat;
                if (maxLat >= minLat) {
                    // Place stalls/kiosks/cargo toward building edge so pedestrians walk near kerb.
                    latOff = (anchorRule->category == "market" || anchorRule->category == "commercial" ||
                              anchorRule->category == "cargo")
                                 ? maxLat
                                 : 0.5 * (minLat + maxLat);
                } else if (seg.carriagewayHalfW + halfD + 0.20 <= seg.totalHalfW + 0.40) {
                    latOff = seg.kerbOuterW + halfD + 0.12;
                } else {
                    continue;
                }

                const double ax = bx + seg.nx * (sSign * latOff);
                const double ay = by + seg.ny * (sSign * latOff);
                // Align cluster anchor strictly parallel to the kerb!
                const double anchorYaw = streetDressWrapDeg(seg.yawDeg + (sSign > 0.0 ? 0.0 : 180.0));
                const std::string clTag = chosenCl->id + "#" + std::to_string(clusterSerial);

                if (streetDressEmitProp(ctx,
                                        tile,
                                        rules,
                                        out,
                                        *anchorRule,
                                        st.id,
                                        st.district,
                                        clTag,
                                        ax,
                                        ay,
                                        seg.kerbHeightM,
                                        anchorYaw,
                                        1.0,
                                        hour,
                                        false,
                                        false,
                                        litPropCount,
                                        districtLitCount,
                                        districtLitCap)) {
                    anchorPlaced = true;
                    placedAx = ax;
                    placedAy = ay;
                    placedYaw = anchorYaw;
                    placedSign = sSign;
                    ++stClusterPropsPlaced;
                    break;
                }
            }

            if (!anchorPlaced) {
                continue;
            }
            const std::string clTag = chosenCl->id + "#" + std::to_string(clusterSerial);
            ++clusterSerial;

            // Place cluster satellite props around anchor in anchor-local kerb-aligned frame.
            // +X runs along kerb (seg.tx * placedSign), +Y runs inward away from kerb (seg.nx * placedSign).
            const double lxAxisX = seg.tx * placedSign;
            const double lxAxisY = seg.ty * placedSign;
            const double lyAxisX = seg.nx * placedSign;
            const double lyAxisY = seg.ny * placedSign;

            for (const auto &mem : chosenCl->members) {
                if (stClusterPropsPlaced >= stClusterPropCap ||
                    static_cast<int>(out.props.size()) >= rules.maxPropsPerTile) {
                    break;
                }
                if (clRng.unit() > static_cast<float>(mem.chance)) {
                    continue;
                }
                const StreetPropRule *memRule = findPropRule(mem.propId);
                if (memRule == nullptr) {
                    continue;
                }
                const double mx = placedAx + mem.offsetX * lxAxisX + mem.offsetY * lyAxisX;
                const double my = placedAy + mem.offsetX * lxAxisY + mem.offsetY * lyAxisY;
                StreetPropRule adjustedRule = *memRule;
                if (mem.offsetZ > 0.05) {
                    adjustedRule.mountOffsetZM = mem.offsetZ;
                }
                if (streetDressEmitProp(ctx,
                                        tile,
                                        rules,
                                        out,
                                        adjustedRule,
                                        st.id,
                                        st.district,
                                        clTag,
                                        mx,
                                        my,
                                        seg.kerbHeightM,
                                        streetDressWrapDeg(placedYaw + mem.yawOffsetDeg),
                                        1.0,
                                        hour,
                                        false,
                                        false,
                                        litPropCount,
                                        districtLitCount,
                                        districtLitCap)) {
                    ++stClusterPropsPlaced;
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // PASS 5: District-Matched Street Furniture, Quay/Harbour Props & Wall Mounts
    //         Distributed proportionally across ALL streets with deck cycling
    //         so > 75% of the prop catalogue appears naturally across C3 + C4!
    // -------------------------------------------------------------------------
    const int remainingFurnPool =
        std::max(0, rules.maxPropsPerTile - 80 - static_cast<int>(out.props.size()));

    // Maintain a per-district deck index so every valid prop kind cycles evenly across streets!
    std::map<std::string, std::size_t> districtDeckCursor;

    for (const auto &st : ctx.streets) {
        if (st.inTileLengthM < 4.0 || static_cast<int>(out.props.size()) >= rules.maxPropsPerTile) {
            continue;
        }
        const double stShare = st.inTileLengthM / totalLen;
        const int stFurnCap =
            std::max(st.inTileLengthM >= 30.0 ? 8 : 3,
                     static_cast<int>(std::floor(static_cast<double>(remainingFurnPool) * stShare)));
        int stFurnPlaced = 0;

        const std::uint64_t fSeed = streetDressHashString(seed ^ kStreetDressStreamFurniture, st.id);
        Rng furnRng(fSeed, kStreetDressStreamFurniture);

        // Collect all non-lamp, non-drainage, non-crossing, non-junction-corner, non-bollard-row props
        // that belong to this district & road kind.
        std::vector<const StreetPropRule *> deck;
        for (const auto &[pid, pr] : rules.props) {
            (void)pid;
            if (pr.category == "lighting" || pr.category == "drainage" ||
                pr.placementZone == "junction_corner" || pr.placementZone == "crossing_approach" ||
                pr.placementZone == "median" || pr.placementZone == "gutter_flush" ||
                pr.placementZone == "carriageway_flush" || pr.id == "ThalassaPlazaFountain" ||
                streetDressIsBollardPropId(pr.id)) {
                continue;
            }
            const double rkd = streetDressLookupMult(pr.roadKindDensity, st.kind, 0.0);
            const double dd = streetDressLookupMult(pr.districtDensity, st.district, 0.0);
            if (rkd * dd < 0.20) {
                continue;
            }
            // Skip oversized props that cannot physically fit this street's pavement.
            if (pr.placementZone != "wall_mount" && pr.placementZone != "overhead_span" &&
                pr.footprintD > st.pavementEachW + 0.15) {
                continue;
            }
            deck.push_back(&pr);
        }
        if (deck.empty()) {
            continue;
        }

        // Deterministic shuffle of deck per district so catalogue order is organic.
        Rng deckRng(streetDressHashString(seed ^ 0xDECC0001ULL, st.district + "_" + st.kind), 51ULL);
        for (std::size_t idx = deck.size() - 1U; idx > 0U; --idx) {
            const std::size_t j = static_cast<std::size_t>(deckRng.below(static_cast<std::uint32_t>(idx + 1U)));
            std::swap(deck[idx], deck[j]);
        }

        const double furnPitch = st.kind == "Boulevard" ? 15.0 : (st.kind == "Street" ? 17.0 : 19.0);
        std::size_t &cursor = districtDeckCursor[st.district + "_" + st.kind];
        const double startCh = static_cast<double>(furnRng.range(7.0f, 11.5f));

        for (double ch = startCh; ch + 5.0 < st.totalLengthM && stFurnPlaced < stFurnCap &&
                                  static_cast<int>(out.props.size()) < rules.maxPropsPerTile;
             ch += furnPitch) {
            if (streetDressInStreetJunctionPave(st, ch, 2.0)) {
                continue;
            }
            int si = -1;
            double u = 0.0;
            if (!streetDressLocateChainage(ctx, st, ch, si, u)) {
                continue;
            }
            const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
            const double bx = seg.x0 + seg.tx * u;
            const double by = seg.y0 + seg.ty * u;
            if (!ctx.inTile(bx, by)) {
                continue;
            }

            for (int side : {-1, 1}) {
                if (stFurnPlaced >= stFurnCap ||
                    static_cast<int>(out.props.size()) >= rules.maxPropsPerTile) {
                    break;
                }
                const double sSign = static_cast<double>(side);
                const StreetPropRule *chosen = deck[cursor % deck.size()];
                ++cursor;

                double latOff = seg.kerbOuterW + 0.5 * chosen->footprintD + 0.20;
                double yaw = streetDressWrapDeg(seg.yawDeg + (sSign > 0.0 ? 0.0 : 180.0));

                if (chosen->placementZone == "overhead_span") {
                    latOff = 0.0;
                    yaw = seg.yawDeg;
                } else if (chosen->placementZone == "wall_mount") {
                    latOff = seg.totalHalfW - 0.25;
                } else if (chosen->placementZone == "pavement_inner" ||
                           chosen->placementZone == "market_apron" ||
                           chosen->placementZone == "under_bridge") {
                    latOff = std::max(seg.kerbOuterW + 0.5 * chosen->footprintD + 0.16,
                                      seg.totalHalfW - 0.5 * chosen->footprintD - 0.14);
                } else if (chosen->placementZone == "kerb_verge") {
                    latOff = seg.gutterOuterW + std::max(0.50, 0.5 * chosen->footprintD + 0.25);
                } else {
                    // pavement_outer / quay_edge
                    latOff = seg.kerbOuterW + 0.5 * chosen->footprintD + 0.24;
                }

                const double px = bx + seg.nx * (sSign * latOff);
                const double py = by + seg.ny * (sSign * latOff);
                if (streetDressEmitProp(ctx,
                                        tile,
                                        rules,
                                        out,
                                        *chosen,
                                        st.id,
                                        st.district,
                                        "",
                                        px,
                                        py,
                                        seg.kerbHeightM,
                                        yaw,
                                        1.0,
                                        hour,
                                        false,
                                        false,
                                        litPropCount,
                                        districtLitCount,
                                        districtLitCap)) {
                    ++stFurnPlaced;
                }
            }
        }
    }

    // Guaranteed prop coverage fallback: ensure every street >= 25 m in-tile has >= 1 valid prop.
    {
        std::set<std::string> streetsWithProps;
        for (const auto &pr : out.props) {
            streetsWithProps.insert(pr.streetId);
        }
        const std::array<const char *, 5> fbIds = {
            "ThalassaStreetLampArm", "MsStreetTrashCan", "ThalassaKerbBollard", "ThalassaHangingLantern",
            "ThalassaStormInlet"};
        for (const auto &st : ctx.streets) {
            if (st.inTileLengthM < 25.0 || streetsWithProps.contains(st.id) ||
                static_cast<int>(out.props.size()) >= rules.maxPropsPerTile) {
                continue;
            }
            bool placed = false;
            for (double ch = 3.0; ch + 2.0 < st.totalLengthM && !placed; ch += 3.5) {
                int si = -1;
                double u = 0.0;
                if (!streetDressLocateChainage(ctx, st, ch, si, u)) {
                    continue;
                }
                const auto &seg = ctx.segments[static_cast<std::size_t>(si)];
                const double bx = seg.x0 + seg.tx * u;
                const double by = seg.y0 + seg.ty * u;
                for (const char *fbId : fbIds) {
                    const StreetPropRule *fbRule = findPropRule(fbId);
                    if (fbRule == nullptr) {
                        continue;
                    }
                    for (int side : {-1, 1}) {
                        const double sSign = static_cast<double>(side);
                        const double lat = (fbRule->placementZone == "gutter_flush")
                                               ? (seg.carriagewayHalfW + 0.5 * st.gutterW)
                                               : (fbRule->placementZone == "overhead_span"
                                                      ? 0.0
                                                      : (seg.gutterOuterW + 0.50));
                        const double px = bx + seg.nx * (sSign * lat);
                        const double py = by + seg.ny * (sSign * lat);
                        if (streetDressEmitProp(ctx,
                                                tile,
                                                rules,
                                                out,
                                                *fbRule,
                                                st.id,
                                                st.district,
                                                "",
                                                px,
                                                py,
                                                seg.kerbHeightM,
                                                streetDressWrapDeg(seg.yawDeg + (sSign > 0.0 ? 0.0 : 180.0)),
                                                1.0,
                                                hour,
                                                false,
                                                false,
                                                litPropCount,
                                                districtLitCount,
                                                districtLitCap)) {
                            placed = true;
                            streetsWithProps.insert(st.id);
                            break;
                        }
                    }
                    if (placed) {
                        break;
                    }
                }
            }
        }
    }

    const auto endTime = std::chrono::steady_clock::now();
    out.stats.surfaceCount = static_cast<int>(out.surfaces.size());
    out.stats.decalCount = static_cast<int>(out.decals.size());
    out.stats.propCount = static_cast<int>(out.props.size());
    out.stats.litPropCount = litPropCount;
    out.stats.clusterCount = clusterSerial;
    out.stats.uniqueLayerCount = static_cast<int>(usedLayers.size());
    out.stats.elapsedMs =
        streetDressRound3(std::chrono::duration<double, std::milli>(endTime - startTime).count());
    return out;
}

Json streetDressToJson(const StreetDressOutput &output) {
    Json surfacesJson = Json::array();
    for (const auto &s : output.surfaces) {
        surfacesJson.push_back({{"street", s.streetId},
                                {"district", s.district},
                                {"kind", s.roadKind},
                                {"zone", s.zone},
                                {"x", s.x},
                                {"y", s.y},
                                {"z", s.z},
                                {"yaw", s.yawDeg},
                                {"length", s.lengthM},
                                {"width", s.widthM},
                                {"group", s.variantGroup},
                                {"primary", s.primaryLayerId},
                                {"secondary", s.secondaryLayerId},
                                {"blend", s.blendWeight},
                                {"wet", s.wetness},
                                {"wear", s.wear}});
    }

    Json decalsJson = Json::array();
    for (const auto &d : output.decals) {
        decalsJson.push_back({{"id", d.decalId},
                              {"category", d.category},
                              {"street", d.streetId},
                              {"district", d.district},
                              {"zone", d.zone},
                              {"x", d.x},
                              {"y", d.y},
                              {"z", d.z},
                              {"yaw", d.yawDeg},
                              {"w", d.widthM},
                              {"l", d.lengthM},
                              {"opacity", d.opacity},
                              {"roughness", d.roughness},
                              {"seed", d.seed}});
    }

    Json propsJson = Json::array();
    for (const auto &p : output.props) {
        Json item = {{"id", p.propId},
                     {"mesh", p.meshSource},
                     {"category", p.category},
                     {"street", p.streetId},
                     {"district", p.district},
                     {"x", p.x},
                     {"y", p.y},
                     {"z", p.z},
                     {"groundZ", p.groundZ},
                     {"mountOffsetZ", p.mountOffsetZ},
                     {"yaw", p.yawDeg},
                     {"scale", p.scale},
                     {"footprint", {p.footprintW, p.footprintD, p.footprintH}},
                     {"flush", p.isFlush},
                     {"overhead", p.isOverhead},
                     {"lit", p.lit}};
        if (!p.clusterId.empty()) {
            item["cluster"] = p.clusterId;
        }
        if (p.lit) {
            item["light"] = {
                {"kelvin", p.lightKelvin}, {"lumens", p.lightLumens}, {"channel", p.lightChannel}};
        }
        propsJson.push_back(std::move(item));
    }

    // Note: elapsedMs is intentionally excluded from the deterministic JSON output
    // so repeated runs with the same seed compare byte-for-byte identical.
    return Json{{"tile", output.tile},
                {"seed", output.seed},
                {"hour", output.hour},
                {"stats",
                 {{"streets", output.stats.streetCount},
                  {"surfaces", output.stats.surfaceCount},
                  {"decals", output.stats.decalCount},
                  {"props", output.stats.propCount},
                  {"litProps", output.stats.litPropCount},
                  {"clusters", output.stats.clusterCount},
                  {"uniqueLayers", output.stats.uniqueLayerCount}}},
                {"surfaces", std::move(surfacesJson)},
                {"decals", std::move(decalsJson)},
                {"props", std::move(propsJson)}};
}

}  // namespace colony::citygen
