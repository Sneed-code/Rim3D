#include "HighwayGen.h"

#include "ColonySim/Random.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace colony::highways {

namespace {

constexpr double kHwGenPi = 3.14159265358979323846;
constexpr double kHwGenDegToRad = kHwGenPi / 180.0;
constexpr double kHwGenRadToDeg = 180.0 / kHwGenPi;

constexpr std::uint64_t kHwGenStreamLayout = 0x11A001ULL;
constexpr std::uint64_t kHwGenStreamPiers = 0x22B002ULL;
constexpr std::uint64_t kHwGenStreamDeck = 0x33C003ULL;
constexpr std::uint64_t kHwGenStreamSurfaces = 0x44D004ULL;
constexpr std::uint64_t kHwGenStreamUnderDeck = 0x55E005ULL;
constexpr std::uint64_t kHwGenStreamWalkable = 0x66F006ULL;

double hwGenRound3(double value) {
    return std::round(value * 1000.0) / 1000.0;
}

double hwGenClamp(double value, double lo, double hi) {
    return value < lo ? lo : (value > hi ? hi : value);
}

double hwGenWrapDeg(double deg) {
    double out = std::fmod(deg, 360.0);
    if (out <= -180.0) {
        out += 360.0;
    } else if (out > 180.0) {
        out -= 360.0;
    }
    return out;
}

double hwGenAngleDiffDeg(double aDeg, double bDeg) {
    return hwGenWrapDeg(aDeg - bDeg);
}

std::uint64_t hwGenHashString(std::uint64_t seed, const std::string &text) {
    std::uint64_t h = splitMix64(seed ^ 0x9E3779B97F4A7C15ULL);
    for (unsigned char ch : text) {
        h = splitMix64(h ^ static_cast<std::uint64_t>(ch));
    }
    return h;
}

std::uint64_t hwGenHashCell(std::uint64_t seed, int gx, int gy, std::uint64_t salt) {
    std::uint64_t h = splitMix64(seed ^ salt);
    h = splitMix64(h ^ static_cast<std::uint64_t>(static_cast<std::int64_t>(gx) * 73856093LL));
    h = splitMix64(h ^ static_cast<std::uint64_t>(static_cast<std::int64_t>(gy) * 19349663LL));
    return h;
}

double hwGenReadDouble(const Json &obj, const char *key, double fallback) {
    if (!obj.is_object() || !obj.contains(key) || !obj[key].is_number()) {
        return fallback;
    }
    return obj[key].get<double>();
}

int hwGenReadInt(const Json &obj, const char *key, int fallback) {
    if (!obj.is_object() || !obj.contains(key) || !obj[key].is_number()) {
        return fallback;
    }
    return obj[key].get<int>();
}

bool hwGenReadBool(const Json &obj, const char *key, bool fallback) {
    if (!obj.is_object() || !obj.contains(key) || !obj[key].is_boolean()) {
        return fallback;
    }
    return obj[key].get<bool>();
}

std::string hwGenReadString(const Json &obj, const char *key, const std::string &fallback) {
    if (!obj.is_object() || !obj.contains(key) || !obj[key].is_string()) {
        return fallback;
    }
    return obj[key].get<std::string>();
}

Json hwGenReadJsonFile(const std::string &path) {
    std::ifstream f(path);
    if (!f) {
        return Json{};
    }
    Json parsed = Json::parse(f, nullptr, false);
    if (parsed.is_discarded()) {
        return Json{};
    }
    return parsed;
}

PierKind hwGenParsePierKind(const std::string &name) {
    if (name == "Hammerhead") {
        return PierKind::Hammerhead;
    }
    if (name == "PortalFrame") {
        return PierKind::PortalFrame;
    }
    if (name == "DoubleColumnBent") {
        return PierKind::DoubleColumnBent;
    }
    if (name == "MaglevColumn") {
        return PierKind::MaglevColumn;
    }
    if (name == "Abutment") {
        return PierKind::Abutment;
    }
    return PierKind::SingleColumn;
}

const CrossSectionRule &hwGenSectionFor(const HighwayRules &rules, RouteKind kind) {
    const std::string key = routeKindName(kind);
    const auto it = rules.crossSections.find(key);
    if (it != rules.crossSections.end()) {
        return it->second;
    }
    static const CrossSectionRule kFallback{};
    return kFallback;
}

const DesignSpeedRule &hwGenSpeedFor(const HighwayRules &rules, RouteKind kind) {
    const std::string key = routeKindName(kind);
    const auto it = rules.designSpeeds.find(key);
    if (it != rules.designSpeeds.end()) {
        return it->second;
    }
    const auto expIt = rules.designSpeeds.find("Expressway");
    if (expIt != rules.designSpeeds.end()) {
        return expIt->second;
    }
    static const DesignSpeedRule kFallback{};
    return kFallback;
}

const DistrictUnderDeckProfile &hwGenProfileFor(const HighwayRules &rules, const std::string &district) {
    const auto it = rules.districtProfiles.find(district);
    if (it != rules.districtProfiles.end()) {
        return it->second;
    }
    const auto haIt = rules.districtProfiles.find("HA");
    if (haIt != rules.districtProfiles.end()) {
        return haIt->second;
    }
    static const DistrictUnderDeckProfile kFallback{};
    return kFallback;
}

double hwGenPointToSegmentDist(Vec2 pt, Vec2 a, Vec2 b, Vec2 *outClosest = nullptr) {
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    const double lenSq = dx * dx + dy * dy;
    double t = 0.0;
    if (lenSq > 1e-9) {
        t = hwGenClamp(((pt.x - a.x) * dx + (pt.y - a.y) * dy) / lenSq, 0.0, 1.0);
    }
    const Vec2 proj{a.x + t * dx, a.y + t * dy};
    if (outClosest != nullptr) {
        *outClosest = proj;
    }
    return std::hypot(pt.x - proj.x, pt.y - proj.y);
}

struct HwGenStreetHit {
    bool hit = false;
    double distToCenterM = 1e9;
    double clearanceToEdgeM = 1e9;
    double streetWidthM = 12.0;
    double streetYawDeg = 0.0;
    std::string streetId;
};

HwGenStreetHit hwGenQueryStreets(Vec2 pt, const std::vector<StreetSegmentInput> &streets) {
    HwGenStreetHit best;
    for (const auto &st : streets) {
        if (st.points.size() < 2U) {
            continue;
        }
        const double halfW = 0.5 * st.widthM;
        for (std::size_t idx = 1U; idx < st.points.size(); ++idx) {
            const Vec2 a = st.points[idx - 1U];
            const Vec2 b = st.points[idx];
            const double d = hwGenPointToSegmentDist(pt, a, b);
            const double edgeDist = d - halfW;
            if (edgeDist < best.clearanceToEdgeM) {
                best.clearanceToEdgeM = edgeDist;
                best.distToCenterM = d;
                best.streetWidthM = st.widthM;
                best.streetYawDeg = std::atan2(b.y - a.y, b.x - a.x) * kHwGenRadToDeg;
                best.streetId = st.id;
                best.hit = true;
            }
        }
    }
    return best;
}

bool hwGenPointBlocksBuildingOrDoor(Vec2 pt,
                                    double radiusM,
                                    double doorMarginM,
                                    const std::vector<BuildingFootprintInput> &buildings) {
    for (const auto &bld : buildings) {
        if (bld.hasDoor) {
            const double dd = std::hypot(pt.x - bld.doorPos.x, pt.y - bld.doorPos.y);
            if (dd < doorMarginM + radiusM) {
                return true;
            }
        }
        const double rad = -bld.yawDeg * kHwGenDegToRad;
        const double cs = std::cos(rad);
        const double sn = std::sin(rad);
        const double dx = pt.x - bld.x;
        const double dy = pt.y - bld.y;
        const double lx = dx * cs - dy * sn;
        const double ly = dx * sn + dy * cs;
        const double halfW = 0.5 * bld.widthM + radiusM;
        const double halfD = 0.5 * bld.depthM + radiusM;
        if (std::abs(lx) < halfW && std::abs(ly) < halfD) {
            return true;
        }
    }
    return false;
}

Vec2 hwGenRotateLocal(Vec2 local, double yawDeg, Vec2 origin) {
    const double rad = yawDeg * kHwGenDegToRad;
    const double cs = std::cos(rad);
    const double sn = std::sin(rad);
    return Vec2{origin.x + local.x * cs - local.y * sn, origin.y + local.x * sn + local.y * cs};
}

// Smooth ramp height curve with quadratic crest/sag vertical curves and strict max grade cap.
double hwGenRampElevation(double s,
                          double totalLen,
                          double startZ,
                          double endZ,
                          double vCurveLen) {
    if (totalLen <= 1e-3) {
        return endZ;
    }
    const double u = hwGenClamp(s / totalLen, 0.0, 1.0);
    const double vc = std::min(vCurveLen, 0.25 * totalLen);
    if (vc <= 1e-3) {
        return startZ + (endZ - startZ) * u;
    }
    // Piecewise C1 parabola-linear-parabola profile whose max slope is (dz / (L - vc)).
    const double dz = endZ - startZ;
    const double denom = std::max(1.0, totalLen - vc);
    const double gMid = dz / denom;
    if (s < vc) {
        return startZ + 0.5 * (gMid / vc) * s * s;
    }
    if (s > totalLen - vc) {
        const double rem = totalLen - s;
        return endZ - 0.5 * (gMid / vc) * rem * rem;
    }
    return startZ + 0.5 * gMid * vc + gMid * (s - vc);
}

void hwGenComputeStationKinematics(HighwayRouteInput &route,
                                   const HeightGrid &terrain,
                                   const HighwayRules &rules) {
    const std::size_t n = route.stations.size();
    if (n < 2U) {
        return;
    }
    const DesignSpeedRule &spd = hwGenSpeedFor(rules, route.kind);
    const double speed = route.designSpeedKmh > 1.0 ? route.designSpeedKmh : spd.speedKmh;

    for (std::size_t idx = 0U; idx < n; ++idx) {
        RouteStation &st = route.stations[idx];
        st.groundZ = terrain.sample(st.x, st.y);
        st.widthM = route.widthM;
        st.isClosedLoop = route.closedLoop;
    }

    for (std::size_t idx = 0U; idx < n; ++idx) {
        const std::size_t prevIdx = (idx == 0U) ? (route.closedLoop ? n - 1U : 0U) : idx - 1U;
        const std::size_t nextIdx = (idx + 1U == n) ? (route.closedLoop ? 0U : n - 1U) : idx + 1U;
        const RouteStation &a = route.stations[prevIdx];
        const RouteStation &b = route.stations[nextIdx];
        const double dx = b.x - a.x;
        const double dy = b.y - a.y;
        const double ds = std::hypot(dx, dy);
        if (ds > 1e-4) {
            route.stations[idx].yawDeg = std::atan2(dy, dx) * kHwGenRadToDeg;
            const double rawGrade = (b.deckZ - a.deckZ) / ds;
            const double maxG =
                (route.kind == RouteKind::Ramp || route.kind == RouteKind::LoopRamp)
                    ? rules.maxRampGrade
                    : spd.maxGrade;
            route.stations[idx].grade = hwGenClamp(rawGrade, -maxG, maxG);
            route.stations[idx].pitchDeg = std::atan(route.stations[idx].grade) * kHwGenRadToDeg;
        }
    }

    for (std::size_t idx = 0U; idx < n; ++idx) {
        const std::size_t prevIdx = (idx == 0U) ? (route.closedLoop ? n - 1U : 0U) : idx - 1U;
        const std::size_t nextIdx = (idx + 1U == n) ? (route.closedLoop ? 0U : n - 1U) : idx + 1U;
        const RouteStation &a = route.stations[prevIdx];
        const RouteStation &b = route.stations[nextIdx];
        const double ds = std::hypot(b.x - a.x, b.y - a.y);
        if (ds > 1e-3) {
            const double dYawRad = hwGenAngleDiffDeg(b.yawDeg, a.yawDeg) * kHwGenDegToRad;
            const double invR = dYawRad / ds;
            route.stations[idx].curvatureInvR = invR;
            const double sup = computeSuperelevation(
                speed, invR, spd.maxSuperelevation, rules.comfortLateralAccel);
            route.stations[idx].rollDeg = -std::atan(sup) * kHwGenRadToDeg;  // roll lifts the left edge
        } else {
            route.stations[idx].curvatureInvR = 0.0;
            route.stations[idx].rollDeg = 0.0;
        }
    }
    // Banking eases in and out along the road instead of snapping between two stations.
    const double rate = std::atan(rules.superelevationRatePerM) * kHwGenRadToDeg;
    const std::size_t laps = route.closedLoop ? 2U : 1U;
    const auto ease = [&](std::size_t from, std::size_t to) {
        const RouteStation &a = route.stations[from];
        RouteStation &b = route.stations[to];
        const double room = rate * std::hypot(b.x - a.x, b.y - a.y);
        b.rollDeg = hwGenClamp(b.rollDeg, a.rollDeg - room, a.rollDeg + room);
    };
    for (std::size_t k = 1U; k < n * laps; ++k) ease((k - 1U) % n, k % n);
    for (std::size_t k = n * laps - 1U; k > 0U; --k) ease(k % n, (k - 1U) % n);
}

HighwayRouteInput hwGenSampleLineRoute(const std::string &id,
                                       const std::string &district,
                                       RouteKind kind,
                                       double widthM,
                                       double stepM,
                                       const std::vector<Vec2> &pts,
                                       const std::vector<double> &deckZs,
                                       const HeightGrid &terrain,
                                       const HighwayRules &rules,
                                       bool closedLoop = false,
                                       bool hasCheckpoint = false) {
    HighwayRouteInput route;
    route.id = id;
    route.district = district;
    route.kind = kind;
    route.widthM = widthM;
    route.designSpeedKmh = hwGenSpeedFor(rules, kind).speedKmh;
    route.closedLoop = closedLoop;
    route.hasCheckpointAtFoot = hasCheckpoint;
    if (pts.size() < 2U || pts.size() != deckZs.size()) {
        return route;
    }

    std::vector<double> cumDist(pts.size(), 0.0);
    for (std::size_t idx = 1U; idx < pts.size(); ++idx) {
        cumDist[idx] = cumDist[idx - 1U] +
                       std::hypot(pts[idx].x - pts[idx - 1U].x, pts[idx].y - pts[idx - 1U].y);
    }
    const double totalLen = cumDist.back();
    if (totalLen < 1.0) {
        return route;
    }
    route.nominalHeightM = deckZs.front();

    const double step = std::max(2.0, stepM);
    const int count = std::max(2, static_cast<int>(std::floor(totalLen / step)) + 1);
    std::size_t seg = 0U;
    for (int i = 0; i < count; ++i) {
        const double s = std::min(totalLen, static_cast<double>(i) * step);
        while (seg + 1U < cumDist.size() - 1U && cumDist[seg + 1U] < s) {
            ++seg;
        }
        const double segLen = std::max(1e-6, cumDist[seg + 1U] - cumDist[seg]);
        const double u = hwGenClamp((s - cumDist[seg]) / segLen, 0.0, 1.0);
        RouteStation st;
        st.x = pts[seg].x + u * (pts[seg + 1U].x - pts[seg].x);
        st.y = pts[seg].y + u * (pts[seg + 1U].y - pts[seg].y);
        st.deckZ = deckZs[seg] + u * (deckZs[seg + 1U] - deckZs[seg]);
        st.chainageM = s;
        route.stations.push_back(st);
    }
    hwGenComputeStationKinematics(route, terrain, rules);
    return route;
}

// Build a smooth descending/ascending ramp polyline with enforced <= maxRampGrade and street touchdown.
// Same profile, but level for `holdStart` and `holdEnd` metres. Two roads that share an edge must share a height:
// nothing may climb or sink until it is clear of the road it leaves, or concrete would run through concrete.
double hwGenHeldElevation(double s, double totalLen, double startZ, double endZ, double holdStart, double holdEnd,
                          double vCurveLen) {
    if (s <= holdStart) return startZ;
    if (s >= totalLen - holdEnd) return endZ;
    return hwGenRampElevation(s - holdStart, totalLen - holdStart - holdEnd, startZ, endZ, vCurveLen);
}

HighwayRouteInput hwGenBuildRampRoute(const std::string &id,
                                      const std::string &district,
                                      RouteKind kind,
                                      Vec2 topPt,
                                      Vec2 footPt,
                                      double topDeckZ,
                                      const HeightGrid &terrain,
                                      const std::vector<StreetSegmentInput> &streets,
                                      const HighwayRules &rules,
                                      bool hasCheckpoint,
                                      Vec2 mainDir) {
    const CrossSectionRule &sec = hwGenSectionFor(rules, kind);
    // Optionally snap ramp foot slightly toward the nearest street centerline if within snap radius.
    Vec2 snappedFoot = footPt;
    double bestDist = rules.rampTouchdownSnapRadiusM;
    for (const auto &st : streets) {
        if (st.points.size() < 2U) {
            continue;
        }
        for (std::size_t idx = 1U; idx < st.points.size(); ++idx) {
            Vec2 closest{};
            const double d = hwGenPointToSegmentDist(footPt, st.points[idx - 1U], st.points[idx], &closest);
            if (d < bestDist) {
                bestDist = d;
                snappedFoot = closest;
            }
        }
    }

    const double footGroundZ = terrain.sample(snappedFoot.x, snappedFoot.y);
    const double dz = std::max(0.0, topDeckZ - footGroundZ);
    const double rawLen = std::hypot(snappedFoot.x - topPt.x, snappedFoot.y - topPt.y);
    // Ensure horizontal length is long enough that even with parabolic vertical curves, grade <= maxRampGrade.
    const double minLenForGrade = (dz / std::max(0.02, rules.maxRampGrade * 0.94)) + rules.verticalCurveLengthM +
                                  rules.rampSplitLengthM;
    const double effLen = std::max(rawLen, minLenForGrade);

    Vec2 dir{1.0, 0.0};
    if (rawLen > 1e-4) {
        dir = Vec2{(snappedFoot.x - topPt.x) / rawLen, (snappedFoot.y - topPt.y) / rawLen};
    }
    const Vec2 adjFoot{topPt.x + dir.x * effLen, topPt.y + dir.y * effLen};
    const double adjFootZ = terrain.sample(adjFoot.x, adjFoot.y);

    std::vector<Vec2> pts;
    std::vector<double> zs;
    const int samples = std::max(8, static_cast<int>(std::ceil(effLen / rules.stationStepM)));
    pts.reserve(static_cast<std::size_t>(samples + 1));
    zs.reserve(static_cast<std::size_t>(samples + 1));
    // Leave the main road first: slide sideways by the overlap within the split length, then run on to the foot.
    const double along = (dir.x * mainDir.x + dir.y * mainDir.y) * effLen;
    const Vec2 sideDir{dir.x * effLen - mainDir.x * along, dir.y * effLen - mainDir.y * along};
    const double sideLen = std::hypot(sideDir.x, sideDir.y);
    const Vec2 side = sideLen > 1e-6 ? Vec2{sideDir.x / sideLen, sideDir.y / sideLen} : Vec2{-dir.y, dir.x};
    const double split = std::min(rules.rampSplitLateralM, sideLen);
    for (int i = 0; i <= samples; ++i) {
        const double s = effLen * static_cast<double>(i) / static_cast<double>(samples);
        const double u = hwGenClamp(s / rules.rampSplitLengthM, 0.0, 1.0);
        const double rest = hwGenClamp((s - rules.rampSplitLengthM * 0.5) /
                                           std::max(1.0, effLen - rules.rampSplitLengthM * 0.5), 0.0, 1.0);
        const double lat = split * u * u * (3.0 - 2.0 * u) + (sideLen - split) * rest * rest * (3.0 - 2.0 * rest);
        const double fwd = along * s / effLen;
        const Vec2 p{topPt.x + mainDir.x * fwd + side.x * lat, topPt.y + mainDir.y * fwd + side.y * lat};
        pts.push_back(p);
        zs.push_back(hwGenHeldElevation(s, effLen, topDeckZ, adjFootZ, rules.rampSplitLengthM, 0.0,
                                        rules.verticalCurveLengthM));
    }

    return hwGenSampleLineRoute(
        id, district, kind, sec.totalWidthM, rules.stationStepM, pts, zs, terrain, rules, false, hasCheckpoint);
}

// Build a circular-arc loop or directional flyover connector.
HighwayRouteInput hwGenBuildArcRoute(const std::string &id,
                                     const std::string &district,
                                     RouteKind kind,
                                     Vec2 arcCenter,
                                     double radiusM,
                                     double startAngleDeg,
                                     double sweepDeg,
                                     double startZ,
                                     double endZ,
                                     const HeightGrid &terrain,
                                     const HighwayRules &rules,
                                     double holdStart = 0.0,
                                     double holdEnd = 0.0) {
    const CrossSectionRule &sec = hwGenSectionFor(rules, kind);
    const DesignSpeedRule &spd = hwGenSpeedFor(rules, kind);
    const double safeRadius = std::max(radiusM, spd.minCurveRadiusM);
    const double arcLen = std::abs(sweepDeg * kHwGenDegToRad) * safeRadius;
    const int steps = std::max(12, static_cast<int>(std::ceil(arcLen / rules.stationStepM)));

    std::vector<Vec2> pts;
    std::vector<double> zs;
    pts.reserve(static_cast<std::size_t>(steps + 1));
    zs.reserve(static_cast<std::size_t>(steps + 1));
    for (int i = 0; i <= steps; ++i) {
        const double u = static_cast<double>(i) / static_cast<double>(steps);
        const double angRad = (startAngleDeg + u * sweepDeg) * kHwGenDegToRad;
        pts.push_back(Vec2{arcCenter.x + safeRadius * std::cos(angRad),
                           arcCenter.y + safeRadius * std::sin(angRad)});
        zs.push_back(hwGenHeldElevation(u * arcLen, arcLen, startZ, endZ, holdStart, holdEnd, rules.verticalCurveLengthM));
    }
    return hwGenSampleLineRoute(
        id, district, kind, sec.totalWidthM, rules.stationStepM, pts, zs, terrain, rules, false, false);
}

void hwGenExpandInterchange(const InterchangeSpec &spec,
                            const HeightGrid &terrain,
                            const std::vector<StreetSegmentInput> &streets,
                            const HighwayRules &rules,
                            std::vector<HighwayRouteInput> &outRoutes) {
    const Vec2 origin{spec.centerX, spec.centerY};
    const double h1 = spec.deckHeightM > 6.0 ? spec.deckHeightM : rules.level1DeckHeightM;
    const double halfMain = 0.5 * std::max(320.0, spec.mainlineLengthM);
    const double halfCross = 0.5 * std::max(280.0, spec.crossLengthM);
    const CrossSectionRule &expSec = hwGenSectionFor(rules, RouteKind::Expressway);
    const CrossSectionRule &ringSec = hwGenSectionFor(rules, RouteKind::Ringway);
    const CrossSectionRule &flySec = hwGenSectionFor(rules, RouteKind::Flyover);

    const auto heading = [&](double x, double y) { return hwGenRotateLocal(Vec2{x, y}, spec.yawDeg, Vec2{0.0, 0.0}); };
    auto makeStraight = [&](const std::string &rid,
                            RouteKind rk,
                            Vec2 aLocal,
                            Vec2 bLocal,
                            double zA,
                            double zB,
                            double wM) {
        const Vec2 aW = hwGenRotateLocal(aLocal, spec.yawDeg, origin);
        const Vec2 bW = hwGenRotateLocal(bLocal, spec.yawDeg, origin);
        outRoutes.push_back(hwGenSampleLineRoute(
            rid, spec.district, rk, wM, rules.stationStepM, {aW, bW}, {zA, zB}, terrain, rules, false, false));
    };

    if (spec.kind == InterchangeKind::Diamond) {
        const double z0 = terrain.sample(origin.x, origin.y);
        makeStraight(spec.id + ".Mainline", RouteKind::Expressway,
                     Vec2{-halfMain, 0.0}, Vec2{halfMain, 0.0}, z0 + h1, z0 + h1, expSec.totalWidthM);

        const double rampL = rules.diamondRampLengthM;
        const double latOff = rules.diamondLateralOffsetM;
        // 4 diagonal ramps landing cleanly onto the north-south ground arterial at x = ±14 m.
        const std::array<std::tuple<std::string, Vec2, Vec2>, 4> defs = {{
            {spec.id + ".RampNW", Vec2{-rampL - 12.0, 11.0}, Vec2{-16.0, latOff}},
            {spec.id + ".RampNE", Vec2{rampL + 12.0, 11.0}, Vec2{16.0, latOff}},
            {spec.id + ".RampSW", Vec2{-rampL - 12.0, -11.0}, Vec2{-16.0, -latOff}},
            {spec.id + ".RampSE", Vec2{rampL + 12.0, -11.0}, Vec2{16.0, -latOff}},
        }};
        for (const auto &[rname, topLoc, footLoc] : defs) {
            const Vec2 topW = hwGenRotateLocal(topLoc, spec.yawDeg, origin);
            const Vec2 footW = hwGenRotateLocal(footLoc, spec.yawDeg, origin);
            outRoutes.push_back(hwGenBuildRampRoute(
                rname, spec.district, RouteKind::Ramp, topW, footW, z0 + h1, terrain, streets, rules, false,
                heading(topLoc.x < 0.0 ? 1.0 : -1.0, 0.0)));
        }
    } else if (spec.kind == InterchangeKind::PartialCloverleaf) {
        const double z0 = terrain.sample(origin.x, origin.y);
        makeStraight(spec.id + ".Mainline", RouteKind::Expressway,
                     Vec2{-halfMain, 0.0}, Vec2{halfMain, 0.0}, z0 + h1, z0 + h1, expSec.totalWidthM);

        const double loopR = rules.parcloLoopRadiusM;
        const double sweep = 270.0;
        // Center each 270-deg loop so start (ang=-90/+90) touches mainline outer edge (y=+-11m)
        // and exit (ang=180/0) lands right on Arterial_NS (x=+-8m) at street elevation!
        const Vec2 cNE = hwGenRotateLocal(Vec2{loopR + 8.0, loopR + 11.0}, spec.yawDeg, origin);
        const Vec2 cSW = hwGenRotateLocal(Vec2{-(loopR + 8.0), -(loopR + 11.0)}, spec.yawDeg, origin);
        outRoutes.push_back(hwGenBuildArcRoute(
            spec.id + ".LoopNE", spec.district, RouteKind::LoopRamp, cNE, loopR,
            spec.yawDeg - 90.0, sweep, z0 + h1, terrain.sample(cNE.x - loopR, cNE.y), terrain, rules,
            rules.loopSplitLengthM));
        outRoutes.push_back(hwGenBuildArcRoute(
            spec.id + ".LoopSW", spec.district, RouteKind::LoopRamp, cSW, loopR,
            spec.yawDeg + 90.0, sweep, z0 + h1, terrain.sample(cSW.x + loopR, cSW.y), terrain, rules,
            rules.loopSplitLengthM));

        const double outerL = rules.parcloOuterRampLengthM;
        outRoutes.push_back(hwGenBuildRampRoute(
            spec.id + ".OuterNW", spec.district, RouteKind::Ramp,
            hwGenRotateLocal(Vec2{-outerL, 11.0}, spec.yawDeg, origin),
            hwGenRotateLocal(Vec2{-16.0, 26.0}, spec.yawDeg, origin),
            z0 + h1, terrain, streets, rules, false, heading(1.0, 0.0)));
        outRoutes.push_back(hwGenBuildRampRoute(
            spec.id + ".OuterSE", spec.district, RouteKind::Ramp,
            hwGenRotateLocal(Vec2{outerL, -11.0}, spec.yawDeg, origin),
            hwGenRotateLocal(Vec2{16.0, -26.0}, spec.yawDeg, origin),
            z0 + h1, terrain, streets, rules, false, heading(-1.0, 0.0)));
    } else if (spec.kind == InterchangeKind::Trumpet) {
        const double z0 = terrain.sample(origin.x, origin.y);
        const double h2 = rules.level2FlyoverHeightM;
        makeStraight(spec.id + ".Mainline", RouteKind::Expressway,
                     Vec2{-halfMain, 0.0}, Vec2{halfMain, 0.0}, z0 + h1, z0 + h1, expSec.totalWidthM);

        // Large-radius Level-2 semi-directional flyover sweeping smoothly from North Spoke (0, dirR + 10)
        // around center (dirR, dirR + 10) to merge tangent due East onto Mainline at (dirR, 10)!
        const double dirR = rules.trumpetDirectionalRadiusM;
        const double fork = z0 + h1 + 2.0;     // the spoke climbs a little before it forks
        const double over = z0 + h2 + 0.6;     // clear of trucks on the main road
        makeStraight(spec.id + ".SpokeNorth", RouteKind::Expressway,
                     Vec2{0.0, halfCross + 60.0}, Vec2{0.0, dirR + 10.0}, z0 + h1, fork, expSec.totalWidthM);

        const Vec2 dirCenter = hwGenRotateLocal(Vec2{dirR, dirR + 10.0}, spec.yawDeg, origin);
        outRoutes.push_back(hwGenBuildArcRoute(
            spec.id + ".DirectionalFlyover", spec.district, RouteKind::Flyover, dirCenter, dirR,
            spec.yawDeg + 180.0, 90.0, fork, z0 + h1, terrain, rules, 40.0, 50.0));

        // The other branch keeps straight on, crosses above the main road, and only then turns: 270 degrees to the
        // left, sinking all the way, until it slides into the far carriageway from its outer side.
        const double loopR = rules.trumpetLoopRadiusM;
        const double loopY = -(loopR + 11.0);
        {
            const double top = dirR + 10.0;
            const double climb = top - 14.0;   // level again before the main road's edge
            const double total = top - loopY;
            std::vector<Vec2> entry;
            std::vector<double> entryZ;
            const int steps = static_cast<int>(std::ceil(total / rules.stationStepM));
            for (int i = 0; i <= steps; ++i) {
                const double d = total * static_cast<double>(i) / static_cast<double>(steps);
                entry.push_back(hwGenRotateLocal(Vec2{-8.0, top - d}, spec.yawDeg, origin));
                entryZ.push_back(d >= climb ? over : hwGenHeldElevation(d, climb, fork, over, 36.0, 0.0,
                                                                       rules.verticalCurveLengthM));
            }
            outRoutes.push_back(hwGenSampleLineRoute(spec.id + ".LoopEntry", spec.district, RouteKind::Flyover,
                                                     flySec.totalWidthM, rules.stationStepM, entry, entryZ, terrain,
                                                     rules, false, false));
        }
        const Vec2 loopC = hwGenRotateLocal(Vec2{-8.0 + loopR, loopY}, spec.yawDeg, origin);
        outRoutes.push_back(hwGenBuildArcRoute(
            spec.id + ".TrumpetLoop", spec.district, RouteKind::LoopRamp, loopC, loopR,
            spec.yawDeg + 180.0, 270.0, over, z0 + h1, terrain, rules, 0.0, rules.loopSplitLengthM + 8.0));

        // Outer direct street touchdown ramp on south flank
        outRoutes.push_back(hwGenBuildRampRoute(
            spec.id + ".ServiceRampS", spec.district, RouteKind::Ramp,
            hwGenRotateLocal(Vec2{-halfMain + 4.0, -11.0}, spec.yawDeg, origin),
            hwGenRotateLocal(Vec2{-30.0, -40.0}, spec.yawDeg, origin),
            z0 + h1, terrain, streets, rules, true, heading(1.0, 0.0)));
    } else if (spec.kind == InterchangeKind::Stacked) {
        const double z0 = terrain.sample(origin.x, origin.y);
        const double h2 = rules.level2FlyoverHeightM;
        const double h3 = rules.level3FlyoverHeightM;

        // Level-1 East-West Ringway (24 m wide at +12 m)
        makeStraight(spec.id + ".Level1_EW", RouteKind::Ringway,
                     Vec2{-halfMain, 0.0}, Vec2{halfMain, 0.0}, z0 + h1, z0 + h1, ringSec.totalWidthM);
        // Level-2 North-South Expressway (18 m wide at +18.5 m — clear 6.5 m step over Level 1!)
        makeStraight(spec.id + ".Level2_NS", RouteKind::Expressway,
                     Vec2{0.0, -halfCross}, Vec2{0.0, halfCross}, z0 + h2, z0 + h2, expSec.totalWidthM);

        // Two direct directional flyovers sweeping smoothly from Level-1 (12 m) up into Level-2 (18.5 m)
        // with exact tangent alignment on both ends (zero overhangs or dead ends!).
        const double connR = rules.stackedConnectorRadiusM;
        // Metres of arc before the connector is clear of the 8 m it shares with each road.
        const double connHold = std::sqrt(2.0 * connR * 8.0) + 2.0;
        const Vec2 cNW = hwGenRotateLocal(Vec2{-connR - 10.0, connR + 10.0}, spec.yawDeg, origin);
        const Vec2 cSE = hwGenRotateLocal(Vec2{connR + 10.0, -(connR + 10.0)}, spec.yawDeg, origin);
        outRoutes.push_back(hwGenBuildArcRoute(
            spec.id + ".StackFlyover_WtoN", spec.district, RouteKind::Flyover, cNW, connR,
            spec.yawDeg - 90.0, 90.0, z0 + h1, z0 + h2, terrain, rules, connHold, connHold));
        outRoutes.push_back(hwGenBuildArcRoute(
            spec.id + ".StackFlyover_EtoS", spec.district, RouteKind::Flyover, cSE, connR,
            spec.yawDeg + 90.0, 90.0, z0 + h1, z0 + h2, terrain, rules, connHold, connHold));

        // Third level: an express road that passes over the whole stack without touching it, from the south-west to the
        // north-east quadrant, where no connector stands in its way.
        {
            const int arcSteps = 60;
            std::vector<Vec2> flyPts;
            std::vector<double> flyZs;
            const double reach = 0.5 * std::max(halfMain, halfCross) * std::sqrt(2.0) + 60.0;
            for (int i = 0; i <= arcSteps; ++i) {
                const double t = 2.0 * static_cast<double>(i) / static_cast<double>(arcSteps) - 1.0;
                const double along = t * reach;
                const double bow = 26.0 * t * t * t;  // a long S, straight where it crosses the middle
                const double c = std::sqrt(0.5);
                flyPts.push_back(hwGenRotateLocal(Vec2{(along - bow) * c, (along + bow) * c}, spec.yawDeg, origin));
                flyZs.push_back(z0 + h3);
            }
            outRoutes.push_back(hwGenSampleLineRoute(
                spec.id + ".Level3_Express", spec.district, RouteKind::Flyover,
                flySec.totalWidthM, rules.stationStepM, flyPts, flyZs, terrain, rules, false, false));
        }

        // Two ground-level touchdown ramps from Level-1 onto the city street network
        outRoutes.push_back(hwGenBuildRampRoute(
            spec.id + ".TouchdownSW", spec.district, RouteKind::Ramp,
            hwGenRotateLocal(Vec2{-halfMain + 16.0, -14.0}, spec.yawDeg, origin),
            hwGenRotateLocal(Vec2{-40.0, -48.0}, spec.yawDeg, origin),
            z0 + h1, terrain, streets, rules, false, heading(1.0, 0.0)));
        outRoutes.push_back(hwGenBuildRampRoute(
            spec.id + ".TouchdownNE", spec.district, RouteKind::Ramp,
            hwGenRotateLocal(Vec2{halfMain - 16.0, 14.0}, spec.yawDeg, origin),
            hwGenRotateLocal(Vec2{40.0, 48.0}, spec.yawDeg, origin),
            z0 + h1, terrain, streets, rules, false, heading(-1.0, 0.0)));
    } else if (spec.kind == InterchangeKind::Ringway) {
        const double rx = rules.ringwayRadiusXM;
        const double ry = rules.ringwayRadiusYM;
        const int ringSamples = 180;
        std::vector<Vec2> pts;
        std::vector<double> zs;
        pts.reserve(static_cast<std::size_t>(ringSamples + 1));
        zs.reserve(static_cast<std::size_t>(ringSamples + 1));
        for (int i = 0; i <= ringSamples; ++i) {
            const double ang = (2.0 * kHwGenPi * static_cast<double>(i)) / static_cast<double>(ringSamples);
            const Vec2 local{rx * std::cos(ang), ry * std::sin(ang)};
            const Vec2 w = hwGenRotateLocal(local, spec.yawDeg, origin);
            pts.push_back(w);
            zs.push_back(terrain.sample(w.x, w.y) + h1);
        }
        outRoutes.push_back(hwGenSampleLineRoute(
            spec.id + ".RingBelt", spec.district, RouteKind::Ringway, ringSec.totalWidthM,
            rules.stationStepM, pts, zs, terrain, rules, true, false));

        if (spec.includeRingRamps) {
            const double stepDeg = std::max(45.0, rules.ringwayRampIntervalDeg);
            for (double deg = 0.0; deg < 359.0; deg += stepDeg) {
                const double ang = deg * kHwGenDegToRad;
                const Vec2 pLocal{rx * std::cos(ang), ry * std::sin(ang)};
                const Vec2 tLocal{-rx * std::sin(ang), ry * std::cos(ang)};
                const double tLen = std::max(1e-4, std::hypot(tLocal.x, tLocal.y));
                const Vec2 tUnit{tLocal.x / tLen, tLocal.y / tLen};
                const Vec2 outNormal{tUnit.y, -tUnit.x};

                const Vec2 topLocal{pLocal.x + outNormal.x * 14.0, pLocal.y + outNormal.y * 14.0};
                const Vec2 footLocal{topLocal.x + tUnit.x * rules.diamondRampLengthM +
                                         outNormal.x * rules.ringwayRampLateralOffsetM,
                                     topLocal.y + tUnit.y * rules.diamondRampLengthM +
                                         outNormal.y * rules.ringwayRampLateralOffsetM};
                const Vec2 topW = hwGenRotateLocal(topLocal, spec.yawDeg, origin);
                const Vec2 footW = hwGenRotateLocal(footLocal, spec.yawDeg, origin);
                const std::string rname = spec.id + ".RingRamp_" + std::to_string(static_cast<int>(deg));
                outRoutes.push_back(hwGenBuildRampRoute(
                    rname, spec.district, RouteKind::Ramp, topW, footW,
                    terrain.sample(topW.x, topW.y) + h1, terrain, streets, rules, true, heading(tUnit.x, tUnit.y)));
            }
        }
    }
}

void hwGenPickVariant(const HighwayRules &rules,
                      const std::string &groupId,
                      double x,
                      double y,
                      std::uint64_t seed,
                      std::string &outPrimary,
                      std::string &outSecondary,
                      double &outBlend) {
    const auto it = rules.variantGroups.find(groupId);
    if (it == rules.variantGroups.end() || it->second.layers.empty()) {
        outPrimary = "hw_conc_clean_01";
        outSecondary = outPrimary;
        outBlend = 0.0;
        return;
    }
    const auto &layers = it->second.layers;
    const double span = std::max(4.0, it->second.patchSpanM);
    const double detail = std::max(2.0, it->second.detailSpanM);
    const int gx = static_cast<int>(std::floor(x / span));
    const int gy = static_cast<int>(std::floor(y / span));
    const int dx = static_cast<int>(std::floor(x / detail));
    const int dy = static_cast<int>(std::floor(y / detail));

    const std::uint64_t h1 = hwGenHashCell(seed, gx, gy, 0xA101ULL);
    const std::uint64_t h2 = hwGenHashCell(seed, dx, dy, 0xB202ULL);
    const std::size_t idx1 = static_cast<std::size_t>(h1 % layers.size());
    std::size_t idx2 = static_cast<std::size_t>(h2 % layers.size());
    if (idx2 == idx1 && layers.size() > 1U) {
        idx2 = (idx1 + 1U) % layers.size();
    }
    outPrimary = layers[idx1];
    outSecondary = layers[idx2];
    const double fx = (x / span) - std::floor(x / span);
    const double fy = (y / span) - std::floor(y / span);
    const double edge = std::min({fx, 1.0 - fx, fy, 1.0 - fy});
    outBlend = hwGenClamp(0.5 - edge, 0.0, 0.48);
}

std::string hwGenPickPool(const HighwayRules &rules, const std::string &poolId, Rng &rng) {
    const auto it = rules.variantPools.find(poolId);
    if (it == rules.variantPools.end() || it->second.empty()) {
        return "";
    }
    const auto &vec = it->second;
    return vec[rng.below(static_cast<std::uint32_t>(vec.size()))];
}

struct HwGenPlacedPropBox {
    double x = 0.0;
    double y = 0.0;
    double radiusM = 0.8;
};

bool hwGenPropOverlapsAny(double x,
                          double y,
                          double radiusM,
                          const std::vector<HwGenPlacedPropBox> &existing) {
    for (const auto &b : existing) {
        const double minDist = radiusM + b.radiusM;
        const double dx = x - b.x;
        const double dy = y - b.y;
        if (dx * dx + dy * dy < minDist * minDist) {
            return true;
        }
    }
    return false;
}

bool hwGenInsideClip(const HighwaySceneInput &input, double x, double y, double marginM = 0.0) {
    if (!input.clipToBounds) {
        return true;
    }
    return x >= input.originX - marginM && x <= input.originX + input.sizeXM + marginM &&
           y >= input.originY - marginM && y <= input.originY + input.sizeYM + marginM;
}

struct HwGenPierRecord {
    int pieceIndex = -1;
    double chainageM = 0.0;
    double x = 0.0;
    double y = 0.0;
    double groundZ = 0.0;
    double deckZ = 0.0;
    double yawDeg = 0.0;
    double widthM = 18.0;
    PierKind kind = PierKind::SingleColumn;
    std::string routeId;
    std::string district;
};

}  // namespace

// -------------------- HeightGrid --------------------

double HeightGrid::sample(double x, double y) const {
    double z = baseElevationM;
    if (width >= 2 && height >= 2 && static_cast<int>(heights.size()) == width * height) {
        const double gx = hwGenClamp((x - originX) / std::max(0.1, cellSizeM), 0.0, static_cast<double>(width - 1));
        const double gy = hwGenClamp((y - originY) / std::max(0.1, cellSizeM), 0.0, static_cast<double>(height - 1));
        const int ix = std::min(width - 2, static_cast<int>(std::floor(gx)));
        const int iy = std::min(height - 2, static_cast<int>(std::floor(gy)));
        const double tx = gx - static_cast<double>(ix);
        const double ty = gy - static_cast<double>(iy);
        const double h00 = heights[static_cast<std::size_t>(iy * width + ix)];
        const double h10 = heights[static_cast<std::size_t>(iy * width + ix + 1)];
        const double h01 = heights[static_cast<std::size_t>((iy + 1) * width + ix)];
        const double h11 = heights[static_cast<std::size_t>((iy + 1) * width + ix + 1)];
        const double hx0 = h00 + tx * (h10 - h00);
        const double hx1 = h01 + tx * (h11 - h01);
        z = hx0 + ty * (hx1 - hx0);
    }
    for (const auto &hill : hills) {
        const double nx = (x - hill.cx) / std::max(1.0, hill.rx);
        const double ny = (y - hill.cy) / std::max(1.0, hill.ry);
        const double rem = 1.0 - (nx * nx + ny * ny);
        if (rem > 0.0) {
            z += rem * rem * hill.liftM;
        }
    }
    return z;
}

// -------------------- Enum Names & Pure Physics --------------------

const char *routeKindName(RouteKind kind) {
    switch (kind) {
        case RouteKind::Ringway: return "Ringway";
        case RouteKind::Expressway: return "Expressway";
        case RouteKind::NorthBridge: return "NorthBridge";
        case RouteKind::Flyover: return "Flyover";
        case RouteKind::Ramp: return "Ramp";
        case RouteKind::LoopRamp: return "LoopRamp";
        case RouteKind::Maglev: return "Maglev";
    }
    return "Expressway";
}

const char *interchangeKindName(InterchangeKind kind) {
    switch (kind) {
        case InterchangeKind::None: return "None";
        case InterchangeKind::Diamond: return "Diamond";
        case InterchangeKind::PartialCloverleaf: return "PartialCloverleaf";
        case InterchangeKind::Trumpet: return "Trumpet";
        case InterchangeKind::Stacked: return "Stacked";
        case InterchangeKind::Ringway: return "Ringway";
    }
    return "None";
}

const char *pierKindName(PierKind kind) {
    switch (kind) {
        case PierKind::SingleColumn: return "SingleColumn";
        case PierKind::Hammerhead: return "Hammerhead";
        case PierKind::PortalFrame: return "PortalFrame";
        case PierKind::DoubleColumnBent: return "DoubleColumnBent";
        case PierKind::MaglevColumn: return "MaglevColumn";
        case PierKind::Abutment: return "Abutment";
    }
    return "SingleColumn";
}

const char *pieceKindName(PieceKind kind) {
    switch (kind) {
        case PieceKind::Deck: return "Deck";
        case PieceKind::Ramp: return "Ramp";
        case PieceKind::Pier: return "Pier";
        case PieceKind::PortalBeam: return "PortalBeam";
        case PieceKind::HammerheadCap: return "HammerheadCap";
        case PieceKind::Abutment: return "Abutment";
        case PieceKind::ExpansionJoint: return "ExpansionJoint";
        case PieceKind::Gantry: return "Gantry";
        case PieceKind::Barrier: return "Barrier";
        case PieceKind::NoiseWall: return "NoiseWall";
        case PieceKind::TaperGore: return "TaperGore";
        case PieceKind::MagTrack: return "MagTrack";
        case PieceKind::MagPier: return "MagPier";
        case PieceKind::MagPlatform: return "MagPlatform";
        case PieceKind::MagCanopy: return "MagCanopy";
    }
    return "Deck";
}

double computeMinCurveRadiusM(double speedKmh, double maxSuperelevation, double sideFriction) {
    const double denom = std::max(0.05, 127.0 * (maxSuperelevation + sideFriction));
    return (speedKmh * speedKmh) / denom;
}

double computeSuperelevation(double speedKmh,
                             double curvatureInvR,
                             double maxSuperelevation,
                             double comfortLateralAccel) {
    const double absInvR = std::abs(curvatureInvR);
    if (absInvR < 1e-6) {
        return 0.0;
    }
    const double raw = (speedKmh * speedKmh * absInvR) / 127.0 - comfortLateralAccel;
    const double mag = hwGenClamp(raw, 0.0, maxSuperelevation);
    return curvatureInvR >= 0.0 ? mag : -mag;
}

namespace {

// Height of the route's road surface under a point, if the point lies within its edges plus `margin`.
bool hwGenDeckAt(const HighwayRouteInput &route, double x, double y, double margin, double zWanted, double *deckZ) {
    bool found = false;
    for (std::size_t k = 1U; k < route.stations.size(); ++k) {
        const RouteStation &a = route.stations[k - 1U];
        const RouteStation &b = route.stations[k];
        const double reach = 0.5 * a.widthM + std::abs(margin) + 8.0;
        if (std::abs(x - a.x) > reach || std::abs(y - a.y) > reach) continue;
        const double dx = b.x - a.x;
        const double dy = b.y - a.y;
        const double len2 = dx * dx + dy * dy;
        if (len2 < 1e-9) continue;
        const double raw = ((x - a.x) * dx + (y - a.y) * dy) / len2;
        if (raw < -0.02 || raw > 1.02) continue;
        const double t = hwGenClamp(raw, 0.0, 1.0);
        const double side = std::abs((x - a.x) * dy - (y - a.y) * dx) / std::sqrt(len2);
        if (side >= 0.5 * (a.widthM + (b.widthM - a.widthM) * t) + margin) continue;
        const double z = a.deckZ + (b.deckZ - a.deckZ) * t;
        if (!found || std::abs(z - zWanted) < std::abs(*deckZ - zWanted)) *deckZ = z;
        found = true;
    }
    return found;
}

}  // namespace

bool pointOnDeck(const HighwayRouteInput &route, double x, double y, double z, double inset) {
    double deckZ = 0.0;
    return hwGenDeckAt(route, x, y, -inset, z, &deckZ) && std::abs(z - deckZ) < 1.1;
}

bool deckBelow(const HighwayRouteInput &route, double x, double y, double z, double margin) {
    double deckZ = 0.0;
    return hwGenDeckAt(route, x, y, margin, -1e9, &deckZ) && deckZ < z;
}

// -------------------- Rules Loading --------------------

bool HighwayRules::loadFromFolder(const std::string &assetsFolder) {
    const Json rj = hwGenReadJsonFile(assetsFolder + "/highway_rules.json");
    const Json tj = hwGenReadJsonFile(assetsFolder + "/highway_textures.json");
    const Json pj = hwGenReadJsonFile(assetsFolder + "/highway_props.json");
    if (!rj.is_object() || !tj.is_object() || !pj.is_object()) {
        return false;
    }
    return loadFromJson(rj, tj, pj);
}

bool HighwayRules::loadFromJson(const Json &rulesJson, const Json &texturesJson, const Json &propsJson) {
    if (!rulesJson.is_object() || !texturesJson.is_object() || !propsJson.is_object()) {
        return false;
    }

    if (rulesJson.contains("install") && rulesJson["install"].is_object()) {
        const Json &ins = rulesJson["install"];
        roadBearingM = hwGenReadDouble(ins, "roadBearingM", roadBearingM);
        deckSoffitDepthM = hwGenReadDouble(ins, "deckSoffitDepthM", deckSoffitDepthM);
        rampSoffitDepthM = hwGenReadDouble(ins, "rampSoffitDepthM", rampSoffitDepthM);
        canopySeatM = hwGenReadDouble(ins, "canopySeatM", canopySeatM);
        trackDropM = hwGenReadDouble(ins, "trackDropM", trackDropM);
        platformOffsetM = hwGenReadDouble(ins, "platformOffsetM", platformOffsetM);
        trainGapM = hwGenReadDouble(ins, "trainGapM", trainGapM);
        pierNominalHeightM = hwGenReadDouble(ins, "pierNominalHeightM", pierNominalHeightM);
        magPierNominalHeightM = hwGenReadDouble(ins, "magPierNominalHeightM", magPierNominalHeightM);
        northBridgeBentHeightM = hwGenReadDouble(ins, "northBridgeBentHeightM", northBridgeBentHeightM);
        northBridgeCrossheadHeightM = hwGenReadDouble(ins, "northBridgeCrossheadHeightM", northBridgeCrossheadHeightM);
        northBridgeUnderLightOffsetYM = hwGenReadDouble(ins, "northBridgeUnderLightOffsetYM", northBridgeUnderLightOffsetYM);
        northBridgeUnderLightOffsetXM = hwGenReadDouble(ins, "northBridgeUnderLightOffsetXM", northBridgeUnderLightOffsetXM);
        northBridgeUnderLightDropM = hwGenReadDouble(ins, "northBridgeUnderLightDropM", northBridgeUnderLightDropM);
        stationStepM = hwGenReadDouble(ins, "stationStepM", stationStepM);
        bayLengthM = hwGenReadDouble(ins, "bayLengthM", bayLengthM);
        footingEmbedM = hwGenReadDouble(ins, "footingEmbedM", footingEmbedM);
    }

    if (rulesJson.contains("geometry") && rulesJson["geometry"].is_object()) {
        const Json &g = rulesJson["geometry"];
        minVerticalClearanceM = hwGenReadDouble(g, "minVerticalClearanceM", minVerticalClearanceM);
        targetArterialClearanceM = hwGenReadDouble(g, "targetArterialClearanceM", targetArterialClearanceM);
        multiLevelStackStepM = hwGenReadDouble(g, "multiLevelStackStepM", multiLevelStackStepM);
        level1DeckHeightM = hwGenReadDouble(g, "level1DeckHeightM", level1DeckHeightM);
        northBridgeDeckHeightM = hwGenReadDouble(g, "northBridgeDeckHeightM", northBridgeDeckHeightM);
        level2FlyoverHeightM = hwGenReadDouble(g, "level2FlyoverHeightM", level2FlyoverHeightM);
        level3FlyoverHeightM = hwGenReadDouble(g, "level3FlyoverHeightM", level3FlyoverHeightM);
        maxMainlineGrade = hwGenReadDouble(g, "maxMainlineGrade", maxMainlineGrade);
        nominalRampGrade = hwGenReadDouble(g, "nominalRampGrade", nominalRampGrade);
        maxRampGrade = hwGenReadDouble(g, "maxRampGrade", maxRampGrade);
        rampSplitLengthM = hwGenReadDouble(g, "rampSplitLengthM", rampSplitLengthM);
        rampSplitLateralM = hwGenReadDouble(g, "rampSplitLateralM", rampSplitLateralM);
        loopSplitLengthM = hwGenReadDouble(g, "loopSplitLengthM", loopSplitLengthM);
        superelevationRatePerM = hwGenReadDouble(g, "superelevationRatePerM", superelevationRatePerM);
        minRampGrade = hwGenReadDouble(g, "minRampGrade", minRampGrade);
        verticalCurveLengthM = hwGenReadDouble(g, "verticalCurveLengthM", verticalCurveLengthM);
        maxSuperelevation = hwGenReadDouble(g, "maxSuperelevation", maxSuperelevation);
        normalCrownCrossfall = hwGenReadDouble(g, "normalCrownCrossfall", normalCrownCrossfall);
        sideFrictionFactor = hwGenReadDouble(g, "sideFrictionFactor", sideFrictionFactor);
        comfortLateralAccel = hwGenReadDouble(g, "comfortLateralAccel", comfortLateralAccel);
        abutmentThresholdHeightM = hwGenReadDouble(g, "abutmentThresholdHeightM", abutmentThresholdHeightM);
        abutmentLengthM = hwGenReadDouble(g, "abutmentLengthM", abutmentLengthM);
        approachSlabLengthM = hwGenReadDouble(g, "approachSlabLengthM", approachSlabLengthM);
        expansionJointSpacingM = hwGenReadDouble(g, "expansionJointSpacingM", expansionJointSpacingM);
        pierMinSpacingM = hwGenReadDouble(g, "pierMinSpacingM", pierMinSpacingM);
        pierMaxSpacingM = hwGenReadDouble(g, "pierMaxSpacingM", pierMaxSpacingM);
        pierDefaultSpacingM = hwGenReadDouble(g, "pierDefaultSpacingM", pierDefaultSpacingM);
        pierMainlineSpacingM = hwGenReadDouble(g, "pierMainlineSpacingM", pierMainlineSpacingM);
        pierCurveSpacingM = hwGenReadDouble(g, "pierCurveSpacingM", pierCurveSpacingM);
        pierRampSpacingM = hwGenReadDouble(g, "pierRampSpacingM", pierRampSpacingM);
        pierShiftSearchM = hwGenReadDouble(g, "pierShiftSearchM", pierShiftSearchM);
        pierShiftStepM = hwGenReadDouble(g, "pierShiftStepM", pierShiftStepM);
        pierStreetLaneMarginM = hwGenReadDouble(g, "pierStreetLaneMarginM", pierStreetLaneMarginM);
        pierDoorClearanceM = hwGenReadDouble(g, "pierDoorClearanceM", pierDoorClearanceM);
        pierFootprintHalfXM = hwGenReadDouble(g, "pierFootprintHalfXM", pierFootprintHalfXM);
        pierFootprintHalfYM = hwGenReadDouble(g, "pierFootprintHalfYM", pierFootprintHalfYM);
        portalColumnMarginM = hwGenReadDouble(g, "portalColumnMarginM", portalColumnMarginM);
        portalMaxSpanM = hwGenReadDouble(g, "portalMaxSpanM", portalMaxSpanM);
        portalColumnWidthM = hwGenReadDouble(g, "portalColumnWidthM", portalColumnWidthM);
        portalBeamDepthM = hwGenReadDouble(g, "portalBeamDepthM", portalBeamDepthM);
        jerseyBarrierWidthM = hwGenReadDouble(g, "jerseyBarrierWidthM", jerseyBarrierWidthM);
        jerseyBarrierHeightM = hwGenReadDouble(g, "jerseyBarrierHeightM", jerseyBarrierHeightM);
        noiseWallThicknessM = hwGenReadDouble(g, "noiseWallThicknessM", noiseWallThicknessM);
        noiseWallHeightM = hwGenReadDouble(g, "noiseWallHeightM", noiseWallHeightM);
        gantrySpacingM = hwGenReadDouble(g, "gantrySpacingM", gantrySpacingM);
        rampTouchdownSnapRadiusM = hwGenReadDouble(g, "rampTouchdownSnapRadiusM", rampTouchdownSnapRadiusM);
        rampGuardBoothOffsetYM = hwGenReadDouble(g, "rampGuardBoothOffsetYM", rampGuardBoothOffsetYM);
    }

    if (rulesJson.contains("interchanges") && rulesJson["interchanges"].is_object()) {
        const Json &ic = rulesJson["interchanges"];
        if (ic.contains("Diamond")) {
            diamondRampLengthM = hwGenReadDouble(ic["Diamond"], "rampLengthM", diamondRampLengthM);
            diamondLateralOffsetM = hwGenReadDouble(ic["Diamond"], "lateralOffsetM", diamondLateralOffsetM);
        }
        if (ic.contains("PartialCloverleaf")) {
            parcloLoopRadiusM = hwGenReadDouble(ic["PartialCloverleaf"], "loopRadiusM", parcloLoopRadiusM);
            parcloLoopArcDeg = hwGenReadDouble(ic["PartialCloverleaf"], "loopArcDeg", parcloLoopArcDeg);
            parcloOuterRampLengthM = hwGenReadDouble(ic["PartialCloverleaf"], "outerRampLengthM", parcloOuterRampLengthM);
        }
        if (ic.contains("Trumpet")) {
            trumpetLoopRadiusM = hwGenReadDouble(ic["Trumpet"], "loopRadiusM", trumpetLoopRadiusM);
            trumpetLoopArcDeg = hwGenReadDouble(ic["Trumpet"], "loopArcDeg", trumpetLoopArcDeg);
            trumpetDirectionalRadiusM = hwGenReadDouble(ic["Trumpet"], "directionalRadiusM", trumpetDirectionalRadiusM);
        }
        if (ic.contains("Stacked")) {
            stackedConnectorRadiusM = hwGenReadDouble(ic["Stacked"], "connectorRadiusM", stackedConnectorRadiusM);
        }
        if (ic.contains("Ringway")) {
            ringwayRadiusXM = hwGenReadDouble(ic["Ringway"], "radiusXM", ringwayRadiusXM);
            ringwayRadiusYM = hwGenReadDouble(ic["Ringway"], "radiusYM", ringwayRadiusYM);
            ringwayRampIntervalDeg = hwGenReadDouble(ic["Ringway"], "rampIntervalDeg", ringwayRampIntervalDeg);
            ringwayRampLateralOffsetM = hwGenReadDouble(ic["Ringway"], "rampLateralOffsetM", ringwayRampLateralOffsetM);
        }
    }

    designSpeeds.clear();
    if (rulesJson.contains("designSpeeds") && rulesJson["designSpeeds"].is_object()) {
        for (const auto &[k, v] : rulesJson["designSpeeds"].items()) {
            DesignSpeedRule r;
            r.speedKmh = hwGenReadDouble(v, "speedKmh", r.speedKmh);
            r.minCurveRadiusM = hwGenReadDouble(v, "minCurveRadiusM", r.minCurveRadiusM);
            r.maxGrade = hwGenReadDouble(v, "maxGrade", r.maxGrade);
            r.maxSuperelevation = hwGenReadDouble(v, "maxSuperelevation", r.maxSuperelevation);
            r.divergeTaperRatio = hwGenReadDouble(v, "divergeTaperRatio", r.divergeTaperRatio);
            r.mergeTaperRatio = hwGenReadDouble(v, "mergeTaperRatio", r.mergeTaperRatio);
            r.decelLengthM = hwGenReadDouble(v, "decelLengthM", r.decelLengthM);
            r.accelLengthM = hwGenReadDouble(v, "accelLengthM", r.accelLengthM);
            r.goreNoseWidthM = hwGenReadDouble(v, "goreNoseWidthM", r.goreNoseWidthM);
            designSpeeds[k] = r;
        }
    }

    crossSections.clear();
    if (rulesJson.contains("crossSections") && rulesJson["crossSections"].is_object()) {
        for (const auto &[k, v] : rulesJson["crossSections"].items()) {
            CrossSectionRule s;
            s.lanesPerDirection = hwGenReadInt(v, "lanesPerDirection", s.lanesPerDirection);
            s.bidirectional = hwGenReadBool(v, "bidirectional", s.bidirectional);
            s.laneWidthM = hwGenReadDouble(v, "laneWidthM", s.laneWidthM);
            s.outerShoulderM = hwGenReadDouble(v, "outerShoulderM", s.outerShoulderM);
            s.innerShoulderM = hwGenReadDouble(v, "innerShoulderM", s.innerShoulderM);
            s.medianWidthM = hwGenReadDouble(v, "medianWidthM", s.medianWidthM);
            s.totalWidthM = hwGenReadDouble(v, "totalWidthM", s.totalWidthM);
            s.deckThicknessM = hwGenReadDouble(v, "deckThicknessM", s.deckThicknessM);
            s.deckMesh = hwGenReadString(v, "deckMesh", s.deckMesh);
            s.jointMesh = hwGenReadString(v, "jointMesh", s.jointMesh);
            s.gantryMesh = hwGenReadString(v, "gantryMesh", s.gantryMesh);
            s.defaultPierKind = hwGenParsePierKind(hwGenReadString(v, "defaultPierKind", "Hammerhead"));
            s.pierSpacingM = hwGenReadDouble(v, "pierSpacingM", s.pierSpacingM);
            s.lightSpacingM = hwGenReadDouble(v, "lightSpacingM", s.lightSpacingM);
            s.lightHeightM = hwGenReadDouble(v, "lightHeightM", s.lightHeightM);
            s.lightKelvin = hwGenReadInt(v, "lightKelvin", s.lightKelvin);
            s.lightLumens = hwGenReadInt(v, "lightLumens", s.lightLumens);
            s.hasMedianBarrier = hwGenReadBool(v, "hasMedianBarrier", s.hasMedianBarrier);
            s.hasOuterBarrier = hwGenReadBool(v, "hasOuterBarrier", s.hasOuterBarrier);
            s.deckMaxHp = hwGenReadInt(v, "deckMaxHp", s.deckMaxHp);
            s.pierMaxHp = hwGenReadInt(v, "pierMaxHp", s.pierMaxHp);
            s.barrierMaxHp = hwGenReadInt(v, "barrierMaxHp", s.barrierMaxHp);
            crossSections[k] = s;
        }
    }

    districtProfiles.clear();
    if (rulesJson.contains("underDeck") && rulesJson["underDeck"].is_object()) {
        const Json &ud = rulesJson["underDeck"];
        marketStallPitchM = hwGenReadDouble(ud, "marketStallPitchM", marketStallPitchM);
        minHeadroomForMarketM = hwGenReadDouble(ud, "minHeadroomForMarketM", minHeadroomForMarketM);
        minHeadroomForShelterM = hwGenReadDouble(ud, "minHeadroomForShelterM", minHeadroomForShelterM);
        pedestrianSpineWidthM = hwGenReadDouble(ud, "pedestrianSpineWidthM", pedestrianSpineWidthM);
        pierKeepoutRadiusM = hwGenReadDouble(ud, "pierKeepoutRadiusM", pierKeepoutRadiusM);
        streetKeepoutMarginM = hwGenReadDouble(ud, "streetKeepoutMarginM", streetKeepoutMarginM);
        doorKeepoutRadiusM = hwGenReadDouble(ud, "doorKeepoutRadiusM", doorKeepoutRadiusM);
        underLightSpacingM = hwGenReadDouble(ud, "underLightSpacingM", underLightSpacingM);
        underLightKelvin = hwGenReadInt(ud, "underLightKelvin", underLightKelvin);
        underLightLumens = hwGenReadInt(ud, "underLightLumens", underLightLumens);
        signSpacingM = hwGenReadDouble(ud, "signSpacingM", signSpacingM);

        if (ud.contains("districtProfiles") && ud["districtProfiles"].is_object()) {
            for (const auto &[k, v] : ud["districtProfiles"].items()) {
                DistrictUnderDeckProfile p;
                p.era = hwGenReadString(v, "era", p.era);
                p.grime = hwGenReadDouble(v, "grime", p.grime);
                p.rust = hwGenReadDouble(v, "rust", p.rust);
                p.overgrowth = hwGenReadDouble(v, "overgrowth", p.overgrowth);
                p.wetness = hwGenReadDouble(v, "wetness", p.wetness);
                p.marketWeight = hwGenReadDouble(v, "marketWeight", p.marketWeight);
                p.shelterWeight = hwGenReadDouble(v, "shelterWeight", p.shelterWeight);
                p.maintenanceWeight = hwGenReadDouble(v, "maintenanceWeight", p.maintenanceWeight);
                p.openWeight = hwGenReadDouble(v, "openWeight", p.openWeight);
                if (ud.contains("noiseWallChanceByDistrict") && ud["noiseWallChanceByDistrict"].contains(k)) {
                    p.noiseWallChance = hwGenReadDouble(ud["noiseWallChanceByDistrict"], k.c_str(), p.noiseWallChance);
                }
                districtProfiles[k] = p;
            }
        }
    }

    if (rulesJson.contains("walkableGrid") && rulesJson["walkableGrid"].is_object()) {
        const Json &wg = rulesJson["walkableGrid"];
        defaultWalkableCellSizeM = hwGenReadDouble(wg, "defaultCellSizeM", defaultWalkableCellSizeM);
        levelStepM = hwGenReadDouble(wg, "levelStepM", levelStepM);
        rampPortalHeightThresholdM = hwGenReadDouble(wg, "rampPortalHeightThresholdM", rampPortalHeightThresholdM);
        maxWalkableSlope = hwGenReadDouble(wg, "maxWalkableSlope", maxWalkableSlope);
        vehicleMoveSpeedMult = hwGenReadDouble(wg, "vehicleMoveSpeedMult", vehicleMoveSpeedMult);
        pawnDeckMoveSpeedMult = hwGenReadDouble(wg, "pawnDeckMoveSpeedMult", pawnDeckMoveSpeedMult);
    }

    if (rulesJson.contains("budgets") && rulesJson["budgets"].is_object()) {
        const Json &b = rulesJson["budgets"];
        maxPiecesPerTile = hwGenReadInt(b, "maxPiecesPerTile", maxPiecesPerTile);
        maxPropsPerTile = hwGenReadInt(b, "maxPropsPerTile", maxPropsPerTile);
        maxDecalsPerTile = hwGenReadInt(b, "maxDecalsPerTile", maxDecalsPerTile);
        maxLightsPerTile = hwGenReadInt(b, "maxLightsPerTile", maxLightsPerTile);
        maxWalkableCellsPerTile = hwGenReadInt(b, "maxWalkableCellsPerTile", maxWalkableCellsPerTile);
        maxBuildTimeMs = hwGenReadDouble(b, "maxBuildTimeMs", maxBuildTimeMs);
    }

    if (rulesJson.contains("surfaceMaterial") && rulesJson["surfaceMaterial"].is_object()) {
        const Json &sm = rulesJson["surfaceMaterial"];
        patchSpanM = hwGenReadDouble(sm, "patchSpanM", patchSpanM);
        detailSpanM = hwGenReadDouble(sm, "detailSpanM", detailSpanM);
        deckAsphaltGroup = hwGenReadString(sm, "deckAsphaltGroup", deckAsphaltGroup);
        rampAsphaltGroup = hwGenReadString(sm, "rampAsphaltGroup", rampAsphaltGroup);
        concretePierGroup = hwGenReadString(sm, "concretePierGroup", concretePierGroup);
        concreteDeckGroup = hwGenReadString(sm, "concreteDeckGroup", concreteDeckGroup);
        steelGirderGroup = hwGenReadString(sm, "steelGirderGroup", steelGirderGroup);
        noiseWallGroup = hwGenReadString(sm, "noiseWallGroup", noiseWallGroup);
        underDeckPavingGroup = hwGenReadString(sm, "underDeckPavingGroup", underDeckPavingGroup);
    }

    textureLayers.clear();
    if (texturesJson.contains("layers") && texturesJson["layers"].is_object()) {
        for (const auto &[k, v] : texturesJson["layers"].items()) {
            TextureLayerDef tl;
            tl.id = k;
            tl.source = hwGenReadString(v, "source", "polyhaven");
            tl.assetId = hwGenReadString(v, "id", k);
            tl.tileMetres = hwGenReadDouble(v, "tileMetres", 2.0);
            tl.roughness = hwGenReadDouble(v, "roughness", 0.8);
            tl.wetRoughness = hwGenReadDouble(v, "wetRoughness", 0.12);
            tl.wetDarken = hwGenReadDouble(v, "wetDarken", 0.32);
            tl.isDecal = hwGenReadBool(v, "decal", false);
            textureLayers[k] = tl;
        }
    }

    variantGroups.clear();
    if (texturesJson.contains("variantGroups") && texturesJson["variantGroups"].is_object()) {
        for (const auto &[k, v] : texturesJson["variantGroups"].items()) {
            VariantGroupDef vg;
            vg.id = k;
            vg.patchSpanM = hwGenReadDouble(v, "patchSpanM", patchSpanM);
            vg.detailSpanM = hwGenReadDouble(v, "detailSpanM", detailSpanM);
            if (v.contains("layers") && v["layers"].is_array()) {
                for (const auto &item : v["layers"]) {
                    if (item.is_string()) {
                        vg.layers.push_back(item.get<std::string>());
                    }
                }
            }
            variantGroups[k] = vg;
        }
    }

    variantPools.clear();
    if (texturesJson.contains("variantPools") && texturesJson["variantPools"].is_object()) {
        for (const auto &[k, v] : texturesJson["variantPools"].items()) {
            if (v.is_array()) {
                std::vector<std::string> vec;
                for (const auto &item : v) {
                    if (item.is_string()) {
                        vec.push_back(item.get<std::string>());
                    }
                }
                variantPools[k] = std::move(vec);
            }
        }
    }

    props.clear();
    if (propsJson.contains("props") && propsJson["props"].is_object()) {
        for (const auto &[k, v] : propsJson["props"].items()) {
            PropDef pd;
            pd.id = k;
            pd.reused = hwGenReadBool(v, "reused", true);
            pd.isNew = hwGenReadBool(v, "isNew", false);
            pd.structural = hwGenReadBool(v, "structural", false);
            pd.category = hwGenReadString(v, "category", "prop");
            pd.meshSource = hwGenReadString(v, "meshSource", "");
            pd.meshPath = hwGenReadString(v, "meshPath", "");
            pd.maxHp = hwGenReadInt(v, "maxHp", 150);
            if (v.contains("sizeM") && v["sizeM"].is_array() && v["sizeM"].size() >= 3U) {
                pd.sizeX = v["sizeM"][0].get<double>();
                pd.sizeY = v["sizeM"][1].get<double>();
                pd.sizeZ = v["sizeM"][2].get<double>();
            }
            if (v.contains("light") && v["light"].is_object()) {
                pd.emitsLight = hwGenReadBool(v["light"], "emitsLight", false);
                pd.lightKelvin = hwGenReadInt(v["light"], "kelvin", 0);
                pd.lightLumens = hwGenReadInt(v["light"], "lumens", 0);
            }
            props[k] = pd;
        }
    }

    clusters.clear();
    if (propsJson.contains("clusters") && propsJson["clusters"].is_object()) {
        for (const auto &[k, v] : propsJson["clusters"].items()) {
            ClusterDef cd;
            cd.id = k;
            cd.anchorPropId = hwGenReadString(v, "anchor", "");
            cd.minHeadroomM = hwGenReadDouble(v, "minHeadroomM", 3.5);
            cd.keepSpineWidthM = hwGenReadDouble(v, "keepSpineWidthM", pedestrianSpineWidthM);
            if (v.contains("districts") && v["districts"].is_array()) {
                for (const auto &d : v["districts"]) {
                    if (d.is_string()) {
                        cd.districts.push_back(d.get<std::string>());
                    }
                }
            }
            if (v.contains("members") && v["members"].is_array()) {
                for (const auto &m : v["members"]) {
                    ClusterMemberDef md;
                    md.propId = hwGenReadString(m, "prop", "");
                    if (m.contains("offset") && m["offset"].is_array() && m["offset"].size() >= 3U) {
                        md.offsetX = m["offset"][0].get<double>();
                        md.offsetY = m["offset"][1].get<double>();
                        md.offsetZ = m["offset"][2].get<double>();
                    }
                    md.yawDeg = hwGenReadDouble(m, "yawDeg", 0.0);
                    md.chance = hwGenReadDouble(m, "chance", 1.0);
                    cd.members.push_back(md);
                }
            }
            clusters[k] = cd;
        }
    }

    return !designSpeeds.empty() && !crossSections.empty() && !textureLayers.empty() && !props.empty();
}

// -------------------- Standalone Showcase Builder --------------------

HighwaySceneInput buildInterchangeShowcaseScene(InterchangeKind kind,
                                                const HighwayRules &rules,
                                                const std::string &district) {
    HighwaySceneInput scene;
    scene.sceneId = std::string("showcase_") + interchangeKindName(kind);
    scene.defaultDistrict = district;
    scene.originX = -320.0;
    scene.originY = -320.0;
    scene.sizeXM = 640.0;
    scene.sizeYM = 640.0;
    scene.clipToBounds = false;
    scene.walkableCellSizeM = rules.defaultWalkableCellSizeM;

    // Gentle coastal slope/hill so pier footings and ramp grading exercise non-flat terrain.
    scene.terrain.baseElevationM = 0.0;
    scene.terrain.hills.push_back(HillControl{-180.0, 140.0, 220.0, 200.0, 2.4});
    scene.terrain.hills.push_back(HillControl{210.0, -150.0, 200.0, 180.0, 1.8});

    // Ground street network beneath the interchange / ringway so piers straddle streets and ramps touch down!
    scene.streets.push_back(StreetSegmentInput{
        "Arterial_NS", district, "Boulevard", 16.0, {Vec2{0.0, -300.0}, Vec2{0.0, 300.0}}});
    scene.streets.push_back(StreetSegmentInput{
        "Cross_EW_South", district, "Street", 12.0, {Vec2{-300.0, -110.0}, Vec2{300.0, -110.0}}});
    scene.streets.push_back(StreetSegmentInput{
        "Cross_EW_North", district, "Street", 12.0, {Vec2{-300.0, 110.0}, Vec2{300.0, 110.0}}});
    scene.streets.push_back(StreetSegmentInput{
        "Market_Lane_W", district, "Lane", 8.0, {Vec2{-130.0, -240.0}, Vec2{-130.0, 240.0}}});
    scene.streets.push_back(StreetSegmentInput{
        "Market_Lane_E", district, "Lane", 8.0, {Vec2{130.0, -240.0}, Vec2{130.0, 240.0}}});

    // Ground buildings flanking the streets (with doors facing streets) positioned cleanly outside loop quadrants.
    const std::array<std::tuple<std::string, double, double, double, double, double>, 8> bldSpecs = {{
        {"Bld_NW_1", -75.0, 145.0, 24.0, 16.0, 0.0},
        {"Bld_NW_2", -185.0, 72.0, 22.0, 16.0, 0.0},
        {"Bld_NE_1", 155.0, 145.0, 24.0, 16.0, 0.0},
        {"Bld_NE_2", 185.0, 72.0, 22.0, 16.0, 0.0},
        {"Bld_SW_1", -155.0, -145.0, 24.0, 16.0, 180.0},
        {"Bld_SW_2", -185.0, -72.0, 22.0, 16.0, 180.0},
        {"Bld_SE_1", 75.0, -145.0, 24.0, 16.0, 180.0},
        {"Bld_SE_2", 185.0, -72.0, 22.0, 16.0, 180.0},
    }};
    for (const auto &[bid, bx, by, bw, bd, byaw] : bldSpecs) {
        BuildingFootprintInput bld;
        bld.id = bid;
        bld.district = district;
        bld.x = bx;
        bld.y = by;
        bld.widthM = bw;
        bld.depthM = bd;
        bld.yawDeg = byaw;
        bld.hasDoor = true;
        bld.doorPos = hwGenRotateLocal(Vec2{0.0, -0.5 * bd - 0.5}, byaw, Vec2{bx, by});
        scene.buildings.push_back(bld);
    }

    InterchangeSpec spec;
    spec.id = std::string("IC_") + interchangeKindName(kind);
    spec.kind = kind;
    spec.district = district;
    spec.centerX = 0.0;
    spec.centerY = 0.0;
    spec.yawDeg = 0.0;
    spec.mainlineLengthM = 560.0;
    spec.crossLengthM = 460.0;
    spec.deckHeightM = rules.level1DeckHeightM;
    spec.includeRingRamps = true;
    scene.interchanges.push_back(spec);

    return scene;
}

// -------------------- astra_tcr Tile Adapter --------------------

HighwaySceneInput sceneFromAstraTile(const Json &tile, const HighwayRules &rules) {
    HighwaySceneInput scene;
    scene.sceneId = hwGenReadString(tile, "tile", "astra_tile");
    scene.walkableCellSizeM = rules.defaultWalkableCellSizeM;
    scene.clipToBounds = true;
    scene.sizeXM = 1000.0;
    scene.sizeYM = 1000.0;
    if (tile.contains("origin") && tile["origin"].is_array() && tile["origin"].size() >= 2U) {
        scene.originX = tile["origin"][0].get<double>();
        scene.originY = tile["origin"][1].get<double>();
    }

    if (tile.contains("terrain") && tile["terrain"].is_object() && tile["terrain"].contains("hills") &&
        tile["terrain"]["hills"].is_array()) {
        for (const auto &h : tile["terrain"]["hills"]) {
            if (h.is_array() && h.size() >= 5U) {
                scene.terrain.hills.push_back(HillControl{
                    h[0].get<double>(), h[1].get<double>(), h[2].get<double>(),
                    h[3].get<double>(), h[4].get<double>()});
            }
        }
    }

    // Parse ground streets.
    std::map<std::string, int> districtCounts;
    if (tile.contains("streets") && tile["streets"].is_object()) {
        for (const auto &[sid, sObj] : tile["streets"].items()) {
            StreetSegmentInput st;
            st.id = sid;
            st.district = hwGenReadString(sObj, "district", "HA");
            st.kind = hwGenReadString(sObj, "kind", "Street");
            st.widthM = hwGenReadDouble(sObj, "width", 12.0);
            districtCounts[st.district]++;
            if (sObj.contains("points") && sObj["points"].is_array()) {
                for (const auto &pt : sObj["points"]) {
                    if (pt.is_array() && pt.size() >= 2U) {
                        st.points.push_back(Vec2{pt[0].get<double>(), pt[1].get<double>()});
                    }
                }
            }
            if (st.points.size() >= 2U) {
                scene.streets.push_back(std::move(st));
            }
        }
    }
    int bestCount = -1;
    for (const auto &[dk, cnt] : districtCounts) {
        if (cnt > bestCount) {
            bestCount = cnt;
            scene.defaultDistrict = dk;
        }
    }

    // Parse building plots & doors (local -Y front).
    if (tile.contains("plots") && tile["plots"].is_object()) {
        for (const auto &[pid, pObj] : tile["plots"].items()) {
            const int storeys = hwGenReadInt(pObj, "storeys", 0);
            if (storeys <= 0) {
                continue;
            }
            BuildingFootprintInput bld;
            bld.id = pid;
            bld.district = hwGenReadString(pObj, "district", scene.defaultDistrict);
            bld.x = hwGenReadDouble(pObj, "x", 0.0);
            bld.y = hwGenReadDouble(pObj, "y", 0.0);
            bld.widthM = hwGenReadDouble(pObj, "w", 12.0);
            bld.depthM = hwGenReadDouble(pObj, "d", 12.0);
            bld.yawDeg = hwGenReadDouble(pObj, "yaw", 0.0);
            bld.hasDoor = true;
            bld.doorPos = hwGenRotateLocal(Vec2{0.0, -0.5 * bld.depthM}, bld.yawDeg, Vec2{bld.x, bld.y});
            scene.buildings.push_back(std::move(bld));
        }
    }

    // Parse elevated routes (Expressway, Ramp, Maglev, North Bridge).
    if (tile.contains("routes") && tile["routes"].is_object()) {
        for (const auto &[rid, rObj] : tile["routes"].items()) {
            const std::string kindStr = hwGenReadString(rObj, "kind", "");
            if (kindStr != "Expressway" && kindStr != "Ramp" && kindStr != "Maglev") {
                continue;
            }
            if (!rObj.contains("points") || !rObj["points"].is_array() || rObj["points"].size() < 2U) {
                continue;
            }
            RouteKind rk = RouteKind::Expressway;
            if (rid == "Ring Expressway") {
                rk = RouteKind::Ringway;
            } else if (rid == "North Bridge") {
                rk = RouteKind::NorthBridge;
            } else if (kindStr == "Ramp") {
                rk = RouteKind::Ramp;
            } else if (kindStr == "Maglev") {
                rk = RouteKind::Maglev;
            }

            const double widthM = hwGenReadDouble(rObj, "width", hwGenSectionFor(rules, rk).totalWidthM);
            const double baseHeight = hwGenReadDouble(rObj, "z", rules.level1DeckHeightM);
            const int magStop = hwGenReadInt(rObj, "stop", -1);

            std::vector<Vec2> rawPts;
            for (const auto &pt : rObj["points"]) {
                if (pt.is_array() && pt.size() >= 2U) {
                    rawPts.push_back(Vec2{pt[0].get<double>(), pt[1].get<double>()});
                }
            }
            if (rawPts.size() < 2U) {
                continue;
            }

            // Compute cumulative length to build continuous chainage stations matching astra_tcr!
            std::vector<double> cum(rawPts.size(), 0.0);
            for (std::size_t idx = 1U; idx < rawPts.size(); ++idx) {
                cum[idx] = cum[idx - 1U] +
                           std::hypot(rawPts[idx].x - rawPts[idx - 1U].x, rawPts[idx].y - rawPts[idx - 1U].y);
            }
            const double totalLen = cum.back();
            if (totalLen < 4.0) {
                continue;
            }

            // Compute elevation along points following astra_tcr rules (Ring 12m, North Bridge 14+1.85m, Ramp 5-6% down, Maglev 18m->9m at stop).
            std::vector<double> zs(rawPts.size(), 0.0);
            const bool isNorthBridgeRamp = (rk == RouteKind::Ramp && rid.rfind("North Bridge.", 0) == 0);
            for (std::size_t idx = 0U; idx < rawPts.size(); ++idx) {
                const double h = scene.terrain.sample(rawPts[idx].x, rawPts[idx].y);
                const double s = cum[idx];
                if (rk == RouteKind::NorthBridge) {
                    zs[idx] = h + rules.northBridgeDeckHeightM + rules.roadBearingM;
                } else if (rk == RouteKind::Ramp) {
                    const double startTop = baseHeight + (isNorthBridgeRamp ? rules.roadBearingM : 0.0);
                    zs[idx] = h + hwGenRampElevation(s, totalLen, startTop, 0.0, rules.verticalCurveLengthM);
                } else if (rk == RouteKind::Maglev) {
                    const double delta = std::max(0.0, std::abs(s - static_cast<double>(magStop)) - 32.0);
                    zs[idx] = h + 9.0 + std::min(9.0, delta * 0.06);
                } else {
                    zs[idx] = h + baseHeight;
                }
            }

            const bool closed = (rid == "Ring Expressway");
            HighwayRouteInput route = hwGenSampleLineRoute(
                rid, scene.defaultDistrict, rk, widthM, rules.stationStepM, rawPts, zs, scene.terrain,
                rules, closed, rk == RouteKind::Ramp);
            route.maglevStopChainageM = magStop;

            // Keep route only if at least two stations intersect this tile's 1 km window (+ margin).
            int inTile = 0;
            for (const auto &st : route.stations) {
                if (hwGenInsideClip(scene, st.x, st.y, 40.0)) {
                    ++inTile;
                }
            }
            if (inTile >= 2) {
                scene.routes.push_back(std::move(route));
            }
        }
    }

    return scene;
}

// -------------------- Main 7-Pass Generator --------------------

HighwayOutput generateHighways(const HighwaySceneInput &input,
                               const HighwayRules &rules,
                               std::uint64_t seed,
                               int hour) {
    const auto tStart = std::chrono::steady_clock::now();

    HighwayOutput out;
    out.sceneId = input.sceneId;
    out.seed = seed;
    out.hour = hour;
    out.walkableCellSizeM = input.walkableCellSizeM > 0.25 ? input.walkableCellSizeM : rules.defaultWalkableCellSizeM;
    out.streets = input.streets;
    out.buildings = input.buildings;

    const bool isNight = (hour >= 18 || hour <= 6);

    // ---- Pass 1: Layout & Interchange Alignment Synthesis ----
    out.resolvedRoutes = input.routes;
    for (auto &rt : out.resolvedRoutes) {
        hwGenComputeStationKinematics(rt, input.terrain, rules);
    }
    for (const auto &ic : input.interchanges) {
        hwGenExpandInterchange(ic, input.terrain, input.streets, rules, out.resolvedRoutes);
    }
    out.stats.routeCount = static_cast<int>(out.resolvedRoutes.size());

    // Track max ramp grade & max superelevation across resolved routes.
    for (const auto &rt : out.resolvedRoutes) {
        for (const auto &st : rt.stations) {
            if (!hwGenInsideClip(input, st.x, st.y, 8.0)) {
                continue;
            }
            if (rt.kind == RouteKind::Ramp || rt.kind == RouteKind::LoopRamp) {
                out.stats.maxRampGrade = std::max(out.stats.maxRampGrade, std::abs(st.grade));
            }
            out.stats.maxSuperelevation =
                std::max(out.stats.maxSuperelevation, std::abs(std::tan(st.rollDeg * kHwGenDegToRad)));
        }
    }

    // ---- Pass 2: Structural Substructure (Piers, Portal Frames, Bents, Abutments) ----
    std::vector<std::vector<HwGenPierRecord>> routePiers(out.resolvedRoutes.size());
    std::vector<HwGenPlacedPropBox> pierExclusionBoxes;

    auto addPiece = [&](HighwayPieceInstance piece) -> int {
        if (static_cast<int>(out.pieces.size()) >= rules.maxPiecesPerTile) {
            return -1;
        }
        piece.index = static_cast<int>(out.pieces.size());
        out.pieces.push_back(std::move(piece));
        return out.pieces.back().index;
    };

    for (std::size_t rIdx = 0U; rIdx < out.resolvedRoutes.size(); ++rIdx) {
        const HighwayRouteInput &rt = out.resolvedRoutes[rIdx];
        if (rt.stations.size() < 2U) {
            continue;
        }
        const CrossSectionRule &sec = hwGenSectionFor(rules, rt.kind);
        const std::uint64_t rSeed = hwGenHashString(seed ^ kHwGenStreamPiers, rt.id);
        Rng pierRng(rSeed, 1U);

        double lastPierS = -1e9;
        bool abutmentPlaced = false;

        for (std::size_t sIdx = 0U; sIdx < rt.stations.size(); ++sIdx) {
            const RouteStation &st = rt.stations[sIdx];
            if (!hwGenInsideClip(input, st.x, st.y, 16.0)) {
                continue;
            }

            const double clearH = st.deckZ - sec.deckThicknessM - st.groundZ;
            const double targetSpacing =
                (std::abs(st.curvatureInvR) > 0.008) ? rules.pierCurveSpacingM : sec.pierSpacingM;
            const double spacing = hwGenClamp(targetSpacing, rules.pierMinSpacingM, rules.pierMaxSpacingM);

            // Check street vertical clearance metric whenever deck passes over a street!
            const HwGenStreetHit stHit = hwGenQueryStreets(Vec2{st.x, st.y}, input.streets);
            if (stHit.hit && stHit.clearanceToEdgeM < 0.0 && rt.kind != RouteKind::Ramp &&
                rt.kind != RouteKind::LoopRamp) {
                out.stats.minStreetClearanceM = std::min(out.stats.minStreetClearanceM, clearH);
            }

            // Ramp foot abutment transition when clearance drops below abutmentThresholdHeightM.
            if ((rt.kind == RouteKind::Ramp || rt.kind == RouteKind::LoopRamp) &&
                clearH <= rules.abutmentThresholdHeightM && clearH >= 0.4 && !abutmentPlaced) {
                HighwayPieceInstance abut;
                abut.supportIndex = -1;
                abut.kind = PieceKind::Abutment;
                abut.pierKind = PierKind::Abutment;
                abut.meshId = "HW_AbutmentWall";
                abut.routeId = rt.id;
                abut.district = rt.district;
                abut.x = st.x;
                abut.y = st.y;
                abut.groundZ = st.groundZ;
                abut.z = st.groundZ - rules.footingEmbedM;
                abut.yawDeg = st.yawDeg;
                abut.lengthM = rules.abutmentLengthM;
                abut.widthM = rt.widthM;
                abut.heightM = std::max(1.2, (st.deckZ - st.groundZ) + rules.footingEmbedM);
                abut.chainageM = st.chainageM;
                abut.maxHp = sec.pierMaxHp;
                abut.materialGroup = rules.concretePierGroup;
                std::string dummySec;
                double dummyBlend = 0.0;
                hwGenPickVariant(rules, rules.concretePierGroup, st.x, st.y, seed ^ 19ULL,
                                 abut.primaryLayerId, dummySec, dummyBlend);
                const int pIdx = addPiece(abut);
                if (pIdx >= 0) {
                    routePiers[rIdx].push_back(HwGenPierRecord{
                        pIdx, st.chainageM, st.x, st.y, st.groundZ, st.deckZ, st.yawDeg, rt.widthM,
                        PierKind::Abutment, rt.id, rt.district});
                    out.stats.abutmentCount++;
                    abutmentPlaced = true;
                    lastPierS = st.chainageM;
                }
                continue;
            }

            if (clearH < rules.abutmentThresholdHeightM) {
                continue;
            }

            const bool isFirstInTile = (lastPierS < -1e8);
            const double distSinceLast = st.chainageM - lastPierS;
            const bool alignedToGlobal =
                (std::fmod(st.chainageM, spacing) < rules.stationStepM * 0.9);
            if ((!isFirstInTile && distSinceLast < rules.pierMinSpacingM) ||
                (!alignedToGlobal && distSinceLast < spacing)) {
                continue;
            }

            // Try to place pier cleanly off ground street lanes and building doors!
            std::size_t chosenIdx = sIdx;
            bool needPortal = false;
            const auto onLowerDeck = [&](double px, double py, double topZ) {
                for (std::size_t o = 0U; o < out.resolvedRoutes.size(); ++o) {
                    if (o == rIdx) continue;
                    if (deckBelow(out.resolvedRoutes[o], px, py, topZ, rules.pierFootprintHalfXM + 0.6)) return true;
                }
                return false;
            };
            auto isSpotClear = [&](std::size_t candIdx) -> bool {
                const RouteStation &c = rt.stations[candIdx];
                if (onLowerDeck(c.x, c.y, c.deckZ - 1.0)) {
                    return false;
                }
                const HwGenStreetHit sh = hwGenQueryStreets(Vec2{c.x, c.y}, input.streets);
                if (sh.hit && sh.clearanceToEdgeM < rules.pierStreetLaneMarginM + rules.pierFootprintHalfXM) {
                    return false;
                }
                if (hwGenPointBlocksBuildingOrDoor(
                        Vec2{c.x, c.y}, rules.pierFootprintHalfXM, rules.pierDoorClearanceM, input.buildings)) {
                    return false;
                }
                return true;
            };

            if (!isSpotClear(sIdx)) {
                bool foundShift = false;
                const int maxStepIdx = static_cast<int>(std::ceil(rules.pierShiftSearchM / rules.stationStepM));
                for (int dStep = 1; dStep <= maxStepIdx && !foundShift; ++dStep) {
                    for (int dir : {-1, 1}) {
                        const int cand = static_cast<int>(sIdx) + dir * dStep;
                        if (cand < 0 || cand >= static_cast<int>(rt.stations.size())) {
                            continue;
                        }
                        const double candS = rt.stations[static_cast<std::size_t>(cand)].chainageM;
                        if (!isFirstInTile &&
                            (candS - lastPierS < rules.pierMinSpacingM || candS - lastPierS > rules.pierMaxSpacingM)) {
                            continue;
                        }
                        if (isSpotClear(static_cast<std::size_t>(cand))) {
                            chosenIdx = static_cast<std::size_t>(cand);
                            foundShift = true;
                            break;
                        }
                    }
                }
                if (!foundShift) {
                    // Upgrade to PortalFrame straddle pier spanning cleanly over the ground street!
                    needPortal = true;
                }
            }

            const RouteStation &ps = rt.stations[chosenIdx];
            if (needPortal) {
                // Never stand a leg on a lower road: span on to the next clear station instead.
                const double legYaw = ps.yawDeg * kHwGenDegToRad;
                const double legHalf = 0.5 * std::max(rt.widthM, 14.0);
                if (onLowerDeck(ps.x, ps.y, ps.deckZ - 1.0) ||
                    onLowerDeck(ps.x - std::sin(legYaw) * legHalf, ps.y + std::cos(legYaw) * legHalf, ps.deckZ - 1.0) ||
                    onLowerDeck(ps.x + std::sin(legYaw) * legHalf, ps.y - std::cos(legYaw) * legHalf, ps.deckZ - 1.0)) {
                    continue;
                }
            }
            PierKind pKind = needPortal ? PierKind::PortalFrame : sec.defaultPierKind;
            if (rt.kind == RouteKind::Maglev && !needPortal) {
                pKind = PierKind::MaglevColumn;
            } else if (!needPortal && (ps.deckZ - ps.groundZ) >= 15.0 &&
                       (rt.kind == RouteKind::Expressway || rt.kind == RouteKind::Ringway ||
                        rt.kind == RouteKind::NorthBridge)) {
                pKind = PierKind::DoubleColumnBent;
            }

            const double bearingTopZ =
                (rt.kind == RouteKind::Maglev)
                    ? (ps.deckZ - rules.trackDropM - 1.52)
                    : (ps.deckZ - (rt.kind == RouteKind::Ramp || rt.kind == RouteKind::LoopRamp
                                       ? rules.rampSoffitDepthM
                                       : rules.roadBearingM));
            const double stemH = std::max(1.5, bearingTopZ - ps.groundZ + rules.footingEmbedM);
            std::string pierLayer;
            std::string dummySec;
            double dummyBlend = 0.0;
            hwGenPickVariant(rules, rules.concretePierGroup, ps.x, ps.y, seed ^ 23ULL,
                             pierLayer, dummySec, dummyBlend);

            int primaryPieceIdx = -1;
            if (pKind == PierKind::PortalFrame) {
                const HwGenStreetHit sh = hwGenQueryStreets(Vec2{ps.x, ps.y}, input.streets);
                const double clearSpan = hwGenClamp(
                    std::max(rt.widthM, (sh.hit ? sh.streetWidthM : 12.0) + 2.0 * rules.portalColumnMarginM),
                    14.0, rules.portalMaxSpanM);
                const double halfSpan = 0.5 * clearSpan;
                const double rad = ps.yawDeg * kHwGenDegToRad;
                const Vec2 leftNormal{-std::sin(rad), std::cos(rad)};

                // Two straddle legs grounded cleanly outside the carriageway + overhead crossbeam!
                int leftLegIdx = -1;
                for (int side : {-1, 1}) {
                    const double lx = ps.x + static_cast<double>(side) * halfSpan * leftNormal.x;
                    const double ly = ps.y + static_cast<double>(side) * halfSpan * leftNormal.y;
                    const double lgZ = input.terrain.sample(lx, ly);
                    HighwayPieceInstance leg;
                    leg.supportIndex = -1;
                    leg.kind = PieceKind::Pier;
                    leg.pierKind = PierKind::PortalFrame;
                    leg.meshId = "CT_X_Pier";
                    leg.routeId = rt.id;
                    leg.district = rt.district;
                    leg.x = lx;
                    leg.y = ly;
                    leg.groundZ = lgZ;
                    leg.z = lgZ - rules.footingEmbedM;
                    leg.yawDeg = ps.yawDeg;
                    leg.lengthM = rules.portalColumnWidthM;
                    leg.widthM = rules.portalColumnWidthM;
                    leg.heightM = std::max(2.0, bearingTopZ - lgZ + rules.footingEmbedM);
                    leg.scaleZ = leg.heightM / rules.pierNominalHeightM;
                    leg.chainageM = ps.chainageM;
                    leg.maxHp = sec.pierMaxHp;
                    leg.materialGroup = rules.concretePierGroup;
                    leg.primaryLayerId = pierLayer;
                    const int idx = addPiece(leg);
                    if (side == -1) {
                        leftLegIdx = idx;
                    }
                    pierExclusionBoxes.push_back(HwGenPlacedPropBox{lx, ly, rules.pierKeepoutRadiusM});
                }

                HighwayPieceInstance beam;
                beam.supportIndex = leftLegIdx;
                beam.kind = PieceKind::PortalBeam;
                beam.pierKind = PierKind::PortalFrame;
                beam.meshId = "HW_PortalStraddle";
                beam.routeId = rt.id;
                beam.district = rt.district;
                beam.x = ps.x;
                beam.y = ps.y;
                beam.groundZ = ps.groundZ;
                beam.z = bearingTopZ - rules.portalBeamDepthM;
                beam.yawDeg = ps.yawDeg;
                beam.lengthM = 2.4;
                beam.widthM = clearSpan + rules.portalColumnWidthM;
                beam.heightM = rules.portalBeamDepthM;
                beam.chainageM = ps.chainageM;
                beam.maxHp = sec.pierMaxHp;
                beam.materialGroup = rules.concretePierGroup;
                beam.primaryLayerId = pierLayer;
                primaryPieceIdx = addPiece(beam);
                out.stats.pierPortalCount++;
            } else if (pKind == PierKind::DoubleColumnBent) {
                HighwayPieceInstance bent;
                bent.supportIndex = -1;
                bent.kind = PieceKind::Pier;
                bent.pierKind = PierKind::DoubleColumnBent;
                bent.meshId = "TC_Bent";
                bent.routeId = rt.id;
                bent.district = rt.district;
                bent.x = ps.x;
                bent.y = ps.y;
                bent.groundZ = ps.groundZ;
                bent.z = ps.groundZ - rules.footingEmbedM;
                bent.yawDeg = ps.yawDeg;
                bent.lengthM = 4.2;
                bent.widthM = std::min(rt.widthM - 2.0, 14.0);
                bent.heightM = std::max(2.0, stemH - rules.northBridgeCrossheadHeightM);
                bent.scaleZ = bent.heightM / rules.northBridgeBentHeightM;
                bent.chainageM = ps.chainageM;
                bent.maxHp = sec.pierMaxHp;
                bent.materialGroup = rules.concretePierGroup;
                bent.primaryLayerId = pierLayer;
                const int bentIdx = addPiece(bent);

                HighwayPieceInstance cross;
                cross.supportIndex = bentIdx;
                cross.kind = PieceKind::HammerheadCap;
                cross.pierKind = PierKind::DoubleColumnBent;
                cross.meshId = "TC_Crosshead";
                cross.routeId = rt.id;
                cross.district = rt.district;
                cross.x = ps.x;
                cross.y = ps.y;
                cross.groundZ = ps.groundZ;
                cross.z = bearingTopZ - rules.northBridgeCrossheadHeightM;
                cross.yawDeg = ps.yawDeg;
                cross.lengthM = 4.0;
                cross.widthM = rt.widthM;
                cross.heightM = rules.northBridgeCrossheadHeightM;
                cross.chainageM = ps.chainageM;
                cross.maxHp = sec.pierMaxHp;
                cross.materialGroup = rules.concretePierGroup;
                cross.primaryLayerId = pierLayer;
                primaryPieceIdx = addPiece(cross);
                out.stats.pierBentCount++;
                pierExclusionBoxes.push_back(HwGenPlacedPropBox{ps.x, ps.y, rules.pierKeepoutRadiusM + 1.5});
            } else if (pKind == PierKind::Hammerhead) {
                HighwayPieceInstance stem;
                stem.supportIndex = -1;
                stem.kind = PieceKind::Pier;
                stem.pierKind = PierKind::Hammerhead;
                stem.meshId = "CT_X_Pier";
                stem.routeId = rt.id;
                stem.district = rt.district;
                stem.x = ps.x;
                stem.y = ps.y;
                stem.groundZ = ps.groundZ;
                stem.z = ps.groundZ - rules.footingEmbedM;
                stem.yawDeg = ps.yawDeg + 90.0;
                stem.lengthM = 3.0;
                stem.widthM = 6.0;
                stem.heightM = std::max(2.0, stemH - 2.0);
                stem.scaleZ = stem.heightM / rules.pierNominalHeightM;
                stem.chainageM = ps.chainageM;
                stem.maxHp = sec.pierMaxHp;
                stem.materialGroup = rules.concretePierGroup;
                stem.primaryLayerId = pierLayer;
                const int stemIdx = addPiece(stem);

                HighwayPieceInstance cap;
                cap.supportIndex = stemIdx;
                cap.kind = PieceKind::HammerheadCap;
                cap.pierKind = PierKind::Hammerhead;
                cap.meshId = "HW_HammerheadCap";
                cap.routeId = rt.id;
                cap.district = rt.district;
                cap.x = ps.x;
                cap.y = ps.y;
                cap.groundZ = ps.groundZ;
                cap.z = bearingTopZ - 2.2;
                cap.yawDeg = ps.yawDeg;
                cap.lengthM = 3.2;
                cap.widthM = std::min(rt.widthM - 2.0, 16.0);
                cap.heightM = 2.2;
                cap.chainageM = ps.chainageM;
                cap.maxHp = sec.pierMaxHp;
                cap.materialGroup = rules.concretePierGroup;
                cap.primaryLayerId = pierLayer;
                primaryPieceIdx = addPiece(cap);
                out.stats.pierHammerheadCount++;
                pierExclusionBoxes.push_back(HwGenPlacedPropBox{ps.x, ps.y, rules.pierKeepoutRadiusM + 0.8});
            } else if (pKind == PierKind::MaglevColumn) {
                HighwayPieceInstance mp;
                mp.supportIndex = -1;
                mp.kind = PieceKind::MagPier;
                mp.pierKind = PierKind::MaglevColumn;
                mp.meshId = "CT_X_MagPier";
                mp.routeId = rt.id;
                mp.district = rt.district;
                mp.x = ps.x;
                mp.y = ps.y;
                mp.groundZ = ps.groundZ;
                mp.z = ps.groundZ - rules.footingEmbedM;
                mp.yawDeg = ps.yawDeg;
                mp.lengthM = 2.4;
                mp.widthM = 3.0;
                mp.heightM = stemH;
                mp.scaleZ = stemH / rules.magPierNominalHeightM;
                mp.chainageM = ps.chainageM;
                mp.maxHp = sec.pierMaxHp;
                mp.materialGroup = rules.concretePierGroup;
                mp.primaryLayerId = pierLayer;
                primaryPieceIdx = addPiece(mp);
                out.stats.pierMaglevCount++;
                pierExclusionBoxes.push_back(HwGenPlacedPropBox{ps.x, ps.y, rules.pierKeepoutRadiusM});
            } else {
                HighwayPieceInstance sp;
                sp.supportIndex = -1;
                sp.kind = PieceKind::Pier;
                sp.pierKind = PierKind::SingleColumn;
                sp.meshId = "CT_X_Pier";
                sp.routeId = rt.id;
                sp.district = rt.district;
                sp.x = ps.x;
                sp.y = ps.y;
                sp.groundZ = ps.groundZ;
                sp.z = ps.groundZ - rules.footingEmbedM;
                sp.yawDeg = ps.yawDeg + 90.0;
                sp.lengthM = 2.8;
                sp.widthM = 5.4;
                sp.heightM = stemH;
                sp.scaleZ = stemH / rules.pierNominalHeightM;
                sp.chainageM = ps.chainageM;
                sp.maxHp = sec.pierMaxHp;
                sp.materialGroup = rules.concretePierGroup;
                sp.primaryLayerId = pierLayer;
                primaryPieceIdx = addPiece(sp);
                out.stats.pierSingleCount++;
                pierExclusionBoxes.push_back(HwGenPlacedPropBox{ps.x, ps.y, rules.pierKeepoutRadiusM});
            }

            if (primaryPieceIdx >= 0) {
                routePiers[rIdx].push_back(HwGenPierRecord{
                    primaryPieceIdx, ps.chainageM, ps.x, ps.y, ps.groundZ, ps.deckZ, ps.yawDeg,
                    rt.widthM, pKind, rt.id, rt.district});
                lastPierS = ps.chainageM;
            }
            (void)pierRng.next();  // Consume deterministic pier jitter slot for future variation.
        }
    }

    // ---- Pass 3 & 4: Superstructure (Decks, Ramps, Joints, Barriers, Gantries, Noise Walls) + Surface Patches ----
    std::map<std::string, int> layerUsageCounts;

    auto emitSurfacePatch = [&](const std::string &routeId,
                                const std::string &district,
                                const std::string &role,
                                double x,
                                double y,
                                double z,
                                double yawDeg,
                                double lenM,
                                double widM,
                                const std::string &groupId) {
        HighwaySurfacePatch sp;
        sp.routeId = routeId;
        sp.district = district;
        sp.surfaceRole = role;
        sp.x = x;
        sp.y = y;
        sp.z = z;
        sp.yawDeg = yawDeg;
        sp.lengthM = lenM;
        sp.widthM = widM;
        sp.variantGroup = groupId;
        hwGenPickVariant(rules, groupId, x, y, seed ^ kHwGenStreamSurfaces,
                         sp.primaryLayerId, sp.secondaryLayerId, sp.blendWeight);
        const auto &prof = hwGenProfileFor(rules, district);
        sp.wetness = prof.wetness;
        sp.grime = prof.grime;
        sp.rust = prof.rust;
        sp.overgrowth = prof.overgrowth;
        layerUsageCounts[sp.primaryLayerId]++;
        out.surfaces.push_back(std::move(sp));
    };

    const auto mergesAt = [&](std::size_t self, const RouteStation &st, double lateral) {
        const double yaw = st.yawDeg * kHwGenDegToRad;
        const double px = st.x - std::sin(yaw) * lateral;
        const double py = st.y + std::cos(yaw) * lateral;
        const double pz = st.deckZ + lateral * std::tan(st.rollDeg * kHwGenDegToRad);
        for (std::size_t o = 0U; o < out.resolvedRoutes.size(); ++o) {
            if (o != self && out.resolvedRoutes[o].kind != RouteKind::Maglev &&
                pointOnDeck(out.resolvedRoutes[o], px, py, pz, 0.25)) {
                return true;
            }
        }
        return false;
    };
    for (std::size_t rIdx = 0U; rIdx < out.resolvedRoutes.size(); ++rIdx) {
        const HighwayRouteInput &rt = out.resolvedRoutes[rIdx];
        if (rt.stations.size() < 2U) {
            continue;
        }
        const CrossSectionRule &sec = hwGenSectionFor(rules, rt.kind);
        const DistrictUnderDeckProfile &prof = hwGenProfileFor(rules, rt.district);
        const std::uint64_t rSeed = hwGenHashString(seed ^ kHwGenStreamDeck, rt.id);
        Rng deckRng(rSeed, 2U);

        const bool useNoiseWall =
            (rt.kind == RouteKind::Ringway || rt.kind == RouteKind::Expressway || rt.kind == RouteKind::Flyover) &&
            (deckRng.unit() < static_cast<float>(prof.noiseWallChance));

        auto findSupportPier = [&](double chainageM) -> int {
            int bestIdx = -1;
            double bestDist = 1e9;
            for (const auto &pr : routePiers[rIdx]) {
                const double d = std::abs(pr.chainageM - chainageM);
                if (d < bestDist) {
                    bestDist = d;
                    bestIdx = pr.pieceIndex;
                }
            }
            return bestIdx;
        };

        const int bayStride = std::max(1, static_cast<int>(std::round(rules.bayLengthM / rules.stationStepM)));
        for (std::size_t sIdx = 0U; sIdx < rt.stations.size(); sIdx += static_cast<std::size_t>(bayStride)) {
            const RouteStation &st = rt.stations[sIdx];
            if (!hwGenInsideClip(input, st.x, st.y, 8.0)) {
                continue;
            }
            const int supportIdx = findSupportPier(st.chainageM);
            const bool isRamp = (rt.kind == RouteKind::Ramp || rt.kind == RouteKind::LoopRamp);
            const bool isMaglev = (rt.kind == RouteKind::Maglev);
            const bool isJoint =
                !isMaglev && !isRamp && st.chainageM > 1.0 &&
                (std::fmod(st.chainageM, rules.expansionJointSpacingM) < rules.bayLengthM * 0.9);

            const std::string surfGroup =
                isMaglev ? rules.concreteDeckGroup : (isRamp ? rules.rampAsphaltGroup : rules.deckAsphaltGroup);
            std::string priLayer;
            std::string secLayer;
            double blendW = 0.0;
            hwGenPickVariant(rules, surfGroup, st.x, st.y, seed ^ kHwGenStreamSurfaces, priLayer, secLayer, blendW);

            HighwayPieceInstance bay;
            bay.supportIndex = supportIdx;
            bay.routeId = rt.id;
            bay.district = rt.district;
            bay.x = st.x;
            bay.y = st.y;
            bay.groundZ = st.groundZ;
            bay.z = isMaglev ? (st.deckZ - rules.trackDropM) : st.deckZ;
            bay.yawDeg = st.yawDeg;
            bay.pitchDeg = st.pitchDeg;
            bay.rollDeg = st.rollDeg;
            bay.lengthM = rules.bayLengthM;
            bay.widthM = rt.widthM;
            bay.heightM = sec.deckThicknessM;
            bay.curvatureInvR = st.curvatureInvR;
            bay.slope = st.grade;
            bay.scaleY = isMaglev ? 1.0 : (isRamp ? (rt.widthM / 12.0) : (rt.widthM / 24.0));
            bay.chainageM = st.chainageM;
            bay.maxHp = sec.deckMaxHp;
            bay.materialGroup = surfGroup;
            bay.primaryLayerId = priLayer;

            if (isMaglev) {
                bay.kind = PieceKind::MagTrack;
                bay.meshId = "CT_X_MagTrack";
            } else if (isRamp) {
                bay.kind = PieceKind::Ramp;
                bay.meshId = "CT_X_Ramp";
                out.stats.rampCount++;
            } else if (isJoint) {
                bay.kind = PieceKind::ExpansionJoint;
                bay.meshId = "CT_X_Joint";
                out.stats.jointCount++;
            } else {
                bay.kind = PieceKind::Deck;
                bay.meshId = "CT_X_Deck";
                out.stats.deckCount++;
            }
            const int deckIdx = addPiece(bay);

            emitSurfacePatch(rt.id, rt.district, isRamp ? "ramp_asphalt" : "deck_asphalt",
                             st.x, st.y, st.deckZ, st.yawDeg, rules.bayLengthM, rt.widthM, surfGroup);

            // Expansion plate + steel girder surface patch at expansion joints.
            if (isJoint && deckIdx >= 0) {
                emitSurfacePatch(rt.id, rt.district, "steel_joint", st.x, st.y, st.deckZ + 0.02,
                                 st.yawDeg, 1.2, rt.widthM, rules.steelGirderGroup);
            }

            // Outer & median Jersey barriers (skip outer barrier right at ramp foot ground touchdown).
            const double clearAboveGround = st.deckZ - st.groundZ;
            if (!isMaglev && sec.hasOuterBarrier && clearAboveGround > 0.6 && deckIdx >= 0) {
                const double rad = st.yawDeg * kHwGenDegToRad;
                const Vec2 leftN{-std::sin(rad), std::cos(rad)};
                const double halfEdge = 0.5 * rt.widthM - 0.5 * rules.jerseyBarrierWidthM;
                for (int side : {-1, 1}) {
                    if (mergesAt(rIdx, st, static_cast<double>(side) * halfEdge)) continue;
                    HighwayPieceInstance bar;
                    bar.supportIndex = deckIdx;
                    bar.kind = PieceKind::Barrier;
                    bar.meshId = "RD_S_Barrier_Jersey";
                    bar.routeId = rt.id;
                    bar.district = rt.district;
                    bar.x = st.x + static_cast<double>(side) * halfEdge * leftN.x;
                    bar.y = st.y + static_cast<double>(side) * halfEdge * leftN.y;
                    bar.groundZ = st.groundZ;
                    bar.z = st.deckZ;
                    bar.yawDeg = st.yawDeg;
                    bar.pitchDeg = st.pitchDeg;
                    bar.rollDeg = st.rollDeg;
                    bar.lengthM = rules.bayLengthM;
                    bar.widthM = rules.jerseyBarrierWidthM;
                    bar.heightM = rules.jerseyBarrierHeightM;
                    bar.chainageM = st.chainageM;
                    bar.maxHp = sec.barrierMaxHp;
                    bar.materialGroup = rules.concreteDeckGroup;
                    bar.primaryLayerId = priLayer;
                    addPiece(bar);
                }
                if (sec.hasMedianBarrier) {
                    HighwayPieceInstance med;
                    med.supportIndex = deckIdx;
                    med.kind = PieceKind::Barrier;
                    med.meshId = "MsConcreteBarrier";
                    med.routeId = rt.id;
                    med.district = rt.district;
                    med.x = st.x;
                    med.y = st.y;
                    med.groundZ = st.groundZ;
                    med.z = st.deckZ;
                    med.yawDeg = st.yawDeg;
                    med.pitchDeg = st.pitchDeg;
                    med.rollDeg = st.rollDeg;
                    med.lengthM = rules.bayLengthM;
                    med.widthM = sec.medianWidthM;
                    med.heightM = rules.jerseyBarrierHeightM;
                    med.chainageM = st.chainageM;
                    med.maxHp = sec.barrierMaxHp;
                    med.materialGroup = rules.concreteDeckGroup;
                    med.primaryLayerId = priLayer;
                    addPiece(med);
                }
            }

            // Continuous acoustic noise walls along outer edges in residential/civic districts
            // (leave brief gaps only right at expansion joints/gantries for clean structural breaks).
            if (useNoiseWall && !isMaglev && !isRamp && !isJoint && deckIdx >= 0) {
                const double rad = st.yawDeg * kHwGenDegToRad;
                const Vec2 leftN{-std::sin(rad), std::cos(rad)};
                const double wallOff = 0.5 * rt.widthM - 0.15;
                std::string nwPri;
                std::string nwSec;
                double nwBlend = 0.0;
                hwGenPickVariant(rules, rules.noiseWallGroup, st.x, st.y, seed ^ 71ULL, nwPri, nwSec, nwBlend);
                for (int side : {-1, 1}) {
                    if (mergesAt(rIdx, st, static_cast<double>(side) * wallOff)) continue;
                    HighwayPieceInstance nw;
                    nw.supportIndex = deckIdx;
                    nw.kind = PieceKind::NoiseWall;
                    nw.meshId = "HW_NoiseWallPanel";
                    nw.routeId = rt.id;
                    nw.district = rt.district;
                    nw.x = st.x + static_cast<double>(side) * wallOff * leftN.x;
                    nw.y = st.y + static_cast<double>(side) * wallOff * leftN.y;
                    nw.groundZ = st.groundZ;
                    nw.z = st.deckZ + rules.jerseyBarrierHeightM;
                    nw.yawDeg = st.yawDeg;
                    nw.pitchDeg = st.pitchDeg;
                    nw.rollDeg = st.rollDeg;
                    nw.lengthM = rules.bayLengthM;
                    nw.widthM = rules.noiseWallThicknessM;
                    nw.heightM = rules.noiseWallHeightM;
                    nw.chainageM = st.chainageM;
                    nw.maxHp = 250;
                    nw.materialGroup = rules.noiseWallGroup;
                    nw.primaryLayerId = nwPri;
                    if (addPiece(nw) >= 0) {
                        out.stats.noiseWallCount++;
                    }
                }
                emitSurfacePatch(rt.id, rt.district, "noise_wall", st.x, st.y,
                                 st.deckZ + 2.0, st.yawDeg, rules.bayLengthM, rules.noiseWallHeightM,
                                 rules.noiseWallGroup);
            }

            // Overhead highway gantry signs every gantrySpacingM.
            if (!isMaglev && !isRamp && deckIdx >= 0 &&
                std::fmod(st.chainageM, rules.gantrySpacingM) < rules.bayLengthM * 0.9) {
                HighwayPieceInstance g;
                g.supportIndex = deckIdx;
                g.kind = PieceKind::Gantry;
                g.meshId = "CT_X_Gantry";
                g.routeId = rt.id;
                g.district = rt.district;
                g.x = st.x;
                g.y = st.y;
                g.groundZ = st.groundZ;
                g.z = st.deckZ + rules.canopySeatM;
                g.yawDeg = st.yawDeg;
                g.lengthM = 1.8;
                g.widthM = rt.widthM;
                g.heightM = 8.2;
                g.scaleY = rt.widthM / 24.0;
                g.chainageM = st.chainageM;
                g.maxHp = 300;
                g.materialGroup = rules.steelGirderGroup;
                g.primaryLayerId = "hw_steel_plate_01";
                addPiece(g);
            }

            // Maglev station platform & canopy around maglevStopChainageM (exact astra_tcr parity!).
            if (isMaglev && rt.maglevStopChainageM >= 0 &&
                std::abs(st.chainageM - static_cast<double>(rt.maglevStopChainageM)) <= 24.0 && deckIdx >= 0) {
                const double rad = st.yawDeg * kHwGenDegToRad;
                const Vec2 leftN{-std::sin(rad), std::cos(rad)};
                const double px = st.x + rules.platformOffsetM * leftN.x;
                const double py = st.y + rules.platformOffsetM * leftN.y;
                HighwayPieceInstance plat;
                plat.supportIndex = deckIdx;
                plat.kind = PieceKind::MagPlatform;
                plat.meshId = "CT_X_MagPlatform";
                plat.routeId = rt.id;
                plat.district = rt.district;
                plat.x = px;
                plat.y = py;
                plat.groundZ = st.groundZ;
                plat.z = st.deckZ;
                plat.yawDeg = st.yawDeg;
                plat.lengthM = 8.0;
                plat.widthM = 6.0;
                plat.heightM = 2.9;
                plat.chainageM = st.chainageM;
                plat.maxHp = 450;
                plat.materialGroup = rules.concreteDeckGroup;
                plat.primaryLayerId = priLayer;
                const int platIdx = addPiece(plat);

                HighwayPieceInstance can;
                can.supportIndex = platIdx >= 0 ? platIdx : deckIdx;
                can.kind = PieceKind::MagCanopy;
                can.meshId = "CT_X_MagCanopy";
                can.routeId = rt.id;
                can.district = rt.district;
                can.x = px;
                can.y = py;
                can.groundZ = st.groundZ;
                can.z = st.deckZ;
                can.yawDeg = st.yawDeg;
                can.lengthM = 8.0;
                can.widthM = 8.0;
                can.heightM = 5.0;
                can.chainageM = st.chainageM;
                can.maxHp = 300;
                can.materialGroup = rules.steelGirderGroup;
                can.primaryLayerId = "hw_steel_plate_02";
                addPiece(can);
            }

            // Highway carriageway lights at sec.lightSpacingM intervals (alternating outer edges).
            if (static_cast<int>(out.lights.size()) < rules.maxLightsPerTile &&
                std::fmod(st.chainageM, sec.lightSpacingM) < rules.bayLengthM * 0.9) {
                const int idxNum = static_cast<int>(std::round(st.chainageM / sec.lightSpacingM));
                const double side = (idxNum % 2 == 0) ? 1.0 : -1.0;
                const double rad = st.yawDeg * kHwGenDegToRad;
                const Vec2 leftN{-std::sin(rad), std::cos(rad)};
                const double off = side * (0.5 * rt.widthM - 1.0);
                if (mergesAt(rIdx, st, off)) {
                    continue;  // a road joins here: the post would stand in its lane
                }
                HighwayLightInstance lgt;
                lgt.id = rt.id + "@" + std::to_string(static_cast<int>(std::round(st.chainageM)));
                lgt.channel = isMaglev ? "maglev" : (isRamp ? "ramp" : "highway");
                lgt.routeId = rt.id;
                lgt.x = st.x + off * leftN.x;
                lgt.y = st.y + off * leftN.y;
                lgt.z = st.deckZ + sec.lightHeightM;
                lgt.yawDeg = st.yawDeg;
                lgt.kelvin = sec.lightKelvin;
                lgt.lumens = sec.lightLumens;
                lgt.active = isNight;
                out.lights.push_back(std::move(lgt));
            }
        }

        // Diverge/Merge Gore nose & crash attenuator at top of every Ramp!
        if ((rt.kind == RouteKind::Ramp || rt.kind == RouteKind::LoopRamp) && !rt.stations.empty()) {
            // The nose stands where the ramp's edge has just come free of the road it left.
            std::size_t noseIdx = 0U;
            double noseSide = 1.0;
            for (std::size_t k = 0U; k < rt.stations.size() / 2U; ++k) {
                for (const double side : {1.0, -1.0}) {
                    if (mergesAt(rIdx, rt.stations[k], side * (0.5 * rt.widthM - 0.3))) {
                        noseIdx = k + 1U;
                        noseSide = side;
                    }
                }
            }
            const RouteStation &top = rt.stations[noseIdx];
            if (hwGenInsideClip(input, top.x, top.y, 8.0)) {
                const int supIdx = findSupportPier(top.chainageM);
                HighwayPieceInstance gore;
                gore.supportIndex = supIdx;
                gore.kind = PieceKind::TaperGore;
                gore.meshId = "HW_GoreAttenuator";
                gore.routeId = rt.id;
                gore.district = rt.district;
                const double rad = top.yawDeg * kHwGenDegToRad;
                const Vec2 leftN{-std::sin(rad), std::cos(rad)};
                gore.x = top.x + noseSide * (0.5 * rt.widthM + 0.2) * leftN.x;
                gore.y = top.y + noseSide * (0.5 * rt.widthM + 0.2) * leftN.y;
                gore.groundZ = top.groundZ;
                gore.z = top.deckZ;
                gore.yawDeg = top.yawDeg;
                gore.lengthM = 4.5;
                gore.widthM = 2.2;
                gore.heightM = 1.1;
                gore.chainageM = top.chainageM;
                gore.maxHp = 250;
                gore.materialGroup = rules.steelGirderGroup;
                gore.primaryLayerId = "hw_markings_thermoplastic";
                addPiece(gore);
            }

            // Ramp foot checkpoint (boom barrier + guard booth) where enabled & clear of streets/buildings.
            // The barrier stands back from the street the ramp runs into, never in its lanes.
            std::size_t footIdx = rt.stations.size() - 1U;
            const auto clearOfStreet = [&](std::size_t k) {
                const RouteStation &c = rt.stations[k];
                const double yaw = c.yawDeg * kHwGenDegToRad;
                const double side = rules.rampGuardBoothOffsetYM;
                for (const Vec2 &q : {Vec2{c.x, c.y}, Vec2{c.x - std::sin(yaw) * side, c.y + std::cos(yaw) * side}}) {
                    const HwGenStreetHit sh = hwGenQueryStreets(q, input.streets);
                    if (sh.hit && sh.clearanceToEdgeM < 2.0) return false;
                }
                return true;
            };
            while (footIdx > 0U && rt.stations[footIdx].deckZ - rt.stations[footIdx].groundZ < 0.6 &&
                   !clearOfStreet(footIdx)) {
                --footIdx;
            }
            const RouteStation &foot = rt.stations[footIdx];
            if (clearOfStreet(footIdx) && rt.hasCheckpointAtFoot && hwGenInsideClip(input, foot.x, foot.y, 4.0) &&
                static_cast<int>(out.props.size()) + 2 <= rules.maxPropsPerTile) {
                const double rad = foot.yawDeg * kHwGenDegToRad;
                const Vec2 leftN{-std::sin(rad), std::cos(rad)};
                HighwayPropInstance boom;
                boom.propId = "CT_P_BoomBarrier";
                boom.meshSource = "kit:CT_P_BoomBarrier";
                boom.category = "checkpoint";
                boom.routeId = rt.id;
                boom.district = rt.district;
                boom.bayKind = "RampFoot";
                boom.x = foot.x;
                boom.y = foot.y;
                boom.groundZ = foot.groundZ;
                boom.z = foot.groundZ;
                boom.yawDeg = foot.yawDeg + 90.0;
                boom.sizeX = 5.83;
                boom.sizeY = 0.78;
                boom.sizeZ = 1.5;
                out.props.push_back(boom);

                const double bx = foot.x + rules.rampGuardBoothOffsetYM * leftN.x;
                const double by = foot.y + rules.rampGuardBoothOffsetYM * leftN.y;
                const double bgZ = input.terrain.sample(bx, by);
                if (!hwGenPointBlocksBuildingOrDoor(Vec2{bx, by}, 1.8, rules.doorKeepoutRadiusM, input.buildings)) {
                    HighwayPropInstance booth;
                    booth.propId = "CT_P_GuardBooth";
                    booth.meshSource = "kit:CT_P_GuardBooth";
                    booth.category = "checkpoint";
                    booth.routeId = rt.id;
                    booth.district = rt.district;
                    booth.bayKind = "RampFoot";
                    booth.x = bx;
                    booth.y = by;
                    booth.groundZ = bgZ;
                    booth.z = bgZ;
                    booth.yawDeg = foot.yawDeg + 90.0;
                    booth.sizeX = 2.89;
                    booth.sizeY = 2.89;
                    booth.sizeZ = 3.34;
                    booth.lit = isNight;
                    booth.lightKelvin = 3400;
                    booth.lightLumens = 1800;
                    out.props.push_back(booth);
                }
            }
        }
    }

    // ---- Pass 5: Under-the-Bridge Life (Night Markets, Shelters, Maintenance, Drainage, Lights, Overgrowth, Stains) ----
    std::vector<HwGenPlacedPropBox> allPlacedPropBoxes = pierExclusionBoxes;

    auto addPropChecked = [&](const std::string &propId,
                              const std::string &routeId,
                              const std::string &district,
                              const std::string &bayKind,
                              int parentPieceIdx,
                              double x,
                              double y,
                              double z,
                              double groundZ,
                              double yawDeg,
                              bool checkCollision,
                              double soffitZ) -> bool {
        if (static_cast<int>(out.props.size()) >= rules.maxPropsPerTile) {
            return false;
        }
        const auto pit = rules.props.find(propId);
        if (pit == rules.props.end()) {
            return false;
        }
        const PropDef &pd = pit->second;
        if (z + pd.sizeZ > soffitZ - 0.15) {
            return false;
        }
        const double radM = 0.45 * std::hypot(pd.sizeX, pd.sizeY);
        if (checkCollision) {
            const HwGenStreetHit sh = hwGenQueryStreets(Vec2{x, y}, input.streets);
            if (sh.hit && sh.clearanceToEdgeM < rules.streetKeepoutMarginM + radM) {
                return false;
            }
            if (hwGenPointBlocksBuildingOrDoor(Vec2{x, y}, radM, rules.doorKeepoutRadiusM, input.buildings)) {
                return false;
            }
            if (hwGenPropOverlapsAny(x, y, radM, allPlacedPropBoxes)) {
                return false;
            }
            allPlacedPropBoxes.push_back(HwGenPlacedPropBox{x, y, radM});
        }

        HighwayPropInstance inst;
        inst.propId = pd.id;
        inst.meshSource = pd.meshSource;
        inst.category = pd.category;
        inst.routeId = routeId;
        inst.district = district;
        inst.bayKind = bayKind;
        inst.parentPieceIndex = parentPieceIdx;
        inst.x = x;
        inst.y = y;
        inst.z = z;
        inst.groundZ = groundZ;
        inst.yawDeg = yawDeg;
        inst.sizeX = pd.sizeX;
        inst.sizeY = pd.sizeY;
        inst.sizeZ = pd.sizeZ;
        inst.lit = pd.emitsLight && (isNight || pd.category == "lighting");
        inst.lightKelvin = pd.lightKelvin;
        inst.lightLumens = pd.lightLumens;
        out.props.push_back(inst);

        if (inst.lit && static_cast<int>(out.lights.size()) < rules.maxLightsPerTile && pd.lightLumens > 0) {
            HighwayLightInstance lgt;
            lgt.id = routeId + ".prop." + std::to_string(out.props.size());
            lgt.channel = (pd.category == "market" || pd.id == "CT_P_LanternString") ? "market" : "underdeck";
            lgt.routeId = routeId;
            lgt.x = x;
            lgt.y = y;
            lgt.z = z + std::min(pd.sizeZ, 2.2);
            lgt.yawDeg = yawDeg;
            lgt.kelvin = pd.lightKelvin;
            lgt.lumens = pd.lightLumens;
            lgt.active = true;
            out.lights.push_back(std::move(lgt));
        }
        return true;
    };

    auto addDecal = [&](const std::string &layerId,
                        const std::string &category,
                        const std::string &routeId,
                        const std::string &district,
                        double x,
                        double y,
                        double z,
                        double yawDeg,
                        double pitchDeg,
                        double w,
                        double l,
                        double opacity) {
        if (layerId.empty() || static_cast<int>(out.decals.size()) >= rules.maxDecalsPerTile) {
            return;
        }
        if (!rules.textureLayers.contains(layerId)) {
            return;
        }
        HighwayDecalInstance dec;
        dec.layerId = layerId;
        dec.category = category;
        dec.routeId = routeId;
        dec.district = district;
        dec.x = x;
        dec.y = y;
        dec.z = z;
        dec.yawDeg = yawDeg;
        dec.pitchDeg = pitchDeg;
        dec.widthM = w;
        dec.lengthM = l;
        dec.opacity = opacity;
        out.decals.push_back(std::move(dec));
    };

    // A pier can straddle a street, so what belongs at its foot must not land in the lanes.
    const auto inStreet = [&](double x, double y) {
        const HwGenStreetHit sh = hwGenQueryStreets(Vec2{x, y}, input.streets);
        return sh.hit && sh.clearanceToEdgeM < 0.3;
    };

    // 5a. Pier drainage downspouts, storm inlets, weathering stains/rust/graffiti, and tropical overgrowth!
    for (std::size_t rIdx = 0U; rIdx < out.resolvedRoutes.size(); ++rIdx) {
        const auto &piers = routePiers[rIdx];
        const HighwayRouteInput &rt = out.resolvedRoutes[rIdx];
        const DistrictUnderDeckProfile &prof = hwGenProfileFor(rules, rt.district);
        Rng udRng(hwGenHashString(seed ^ kHwGenStreamUnderDeck, rt.id), 3U);

        for (std::size_t pIdx = 0U; pIdx < piers.size(); ++pIdx) {
            const HwGenPierRecord &pr = piers[pIdx];
            const double soffitZ = pr.deckZ - hwGenSectionFor(rules, rt.kind).deckThicknessM;
            const double rad = pr.yawDeg * kHwGenDegToRad;
            const Vec2 fwd{std::cos(rad), std::sin(rad)};
            const Vec2 leftN{-std::sin(rad), std::cos(rad)};

            // Drainage downspout + storm catch basin at every pier (except abutments).
            if (pr.kind != PierKind::Abutment && soffitZ - pr.groundZ >= 3.5) {
                const double dx = pr.x + 1.55 * fwd.x;
                const double dy = pr.y + 1.55 * fwd.y;
                const double dgZ = input.terrain.sample(dx, dy);
                if (!inStreet(dx, dy)) {
                    addPropChecked("HW_DrainDownspout", rt.id, rt.district, "Drainage", pr.pieceIndex,
                                   dx, dy, dgZ, dgZ, pr.yawDeg, false, soffitZ + 5.0);
                    addPropChecked("UR_Inlet", rt.id, rt.district, "Drainage", pr.pieceIndex,
                                   dx + 0.6 * fwd.x, dy + 0.6 * fwd.y, dgZ, dgZ, pr.yawDeg, false, soffitZ);
                }
            }

            // Leak runoff, rust streak, concrete crack & graffiti decals on aged piers!
            if (udRng.unit() < static_cast<float>(0.35 + 0.65 * prof.grime)) {
                addDecal(hwGenPickPool(rules, "decals_leak", udRng), "leak", rt.id, rt.district,
                         pr.x + 1.45 * leftN.x, pr.y + 1.45 * leftN.y,
                         pr.groundZ + 0.55 * std::max(2.0, soffitZ - pr.groundZ),
                         pr.yawDeg, 90.0, 1.4, 3.2, 0.45 + 0.4 * prof.grime);
            }
            if (udRng.unit() < static_cast<float>(0.25 + 0.70 * prof.rust)) {
                addDecal(hwGenPickPool(rules, "decals_rust", udRng), "rust", rt.id, rt.district,
                         pr.x - 1.45 * leftN.x, pr.y - 1.45 * leftN.y,
                         soffitZ - 1.1, pr.yawDeg + 180.0, 90.0, 1.1, 2.2, 0.40 + 0.45 * prof.rust);
            }
            if (udRng.unit() < static_cast<float>(0.30 + 0.50 * prof.grime)) {
                addDecal(hwGenPickPool(rules, "decals_crack", udRng), "crack", rt.id, rt.district,
                         pr.x, pr.y, pr.groundZ + 1.6, pr.yawDeg, 90.0, 1.5, 1.8, 0.50);
            }
            if (prof.era != "Concord" && udRng.unit() < static_cast<float>(0.20 + 0.55 * prof.grime)) {
                addDecal(hwGenPickPool(rules, "decals_graffiti", udRng), "graffiti", rt.id, rt.district,
                         pr.x - 1.5 * fwd.x, pr.y - 1.5 * fwd.y, pr.groundZ + 1.4,
                         pr.yawDeg + 180.0, 90.0, 2.2, 1.6, 0.72);
            }

            // Tropical hanging vines & ferns on aged/wet piers!
            if (udRng.unit() < static_cast<float>(prof.overgrowth)) {
                const double vx = pr.x + 1.8 * leftN.x;
                const double vy = pr.y + 1.8 * leftN.y;
                const double vgZ = input.terrain.sample(vx, vy);
                addPropChecked("MsHangingVine", rt.id, rt.district, "Overgrowth", pr.pieceIndex,
                               vx, vy, std::max(vgZ, soffitZ - 2.9), vgZ, pr.yawDeg, false, soffitZ + 0.2);
                const double fernYaw = static_cast<double>(udRng.below(360U));
                const Vec2 fern{pr.x - 2.1 * leftN.x, pr.y - 2.1 * leftN.y};
                if (!inStreet(fern.x, fern.y)) {
                    addPropChecked("MsLeatherFern", rt.id, rt.district, "Overgrowth", pr.pieceIndex,
                                   fern.x, fern.y, vgZ, vgZ, fernYaw, false, soffitZ);
                }
            }

            // 5b. Under-deck bays between pier pIdx and pier pIdx + 1!
            if (pIdx + 1U >= piers.size()) {
                continue;
            }
            const HwGenPierRecord &prNext = piers[pIdx + 1U];
            const double spanLen = std::hypot(prNext.x - pr.x, prNext.y - pr.y);
            if (spanLen < 14.0 || spanLen > 48.0) {
                continue;
            }

            const double midX = 0.5 * (pr.x + prNext.x);
            const double midY = 0.5 * (pr.y + prNext.y);
            const double midGroundZ = input.terrain.sample(midX, midY);
            const double midDeckZ = 0.5 * (pr.deckZ + prNext.deckZ);
            const double midSoffitZ = midDeckZ - hwGenSectionFor(rules, rt.kind).deckThicknessM;
            const double headroom = midSoffitZ - midGroundZ;
            const double bayYaw = std::atan2(prNext.y - pr.y, prNext.x - pr.x) * kHwGenRadToDeg;

            if (midGroundZ < input.terrain.waterLevelM + 0.3 || headroom < rules.minHeadroomForShelterM) {
                continue;
            }

            // Suspended cable tray & under-deck soffit lighting along every viable elevated bay!
            if (rt.kind != RouteKind::Maglev) {
                addPropChecked("HW_CableTray", rt.id, rt.district, "Utility", pr.pieceIndex,
                               midX, midY, midSoffitZ - 0.55, midGroundZ, bayYaw, false, midSoffitZ + 0.1);
                addPropChecked("TC_UnderLight", rt.id, rt.district, "Lighting", pr.pieceIndex,
                               midX, midY, midSoffitZ - 0.35, midGroundZ, bayYaw, false, midSoffitZ + 0.1);
            }

            // If a ground street crosses this bay, place a clearance sign on the fascia and keep the ground lane 100% clear!
            const HwGenStreetHit midStreet = hwGenQueryStreets(Vec2{midX, midY}, input.streets);
            if (midStreet.hit && midStreet.clearanceToEdgeM < 4.5) {
                const double bRad = bayYaw * kHwGenDegToRad;
                const Vec2 bLeft{-std::sin(bRad), std::cos(bRad)};
                const double signOff = 0.5 * rt.widthM + 0.15;
                addPropChecked("HW_ClearanceSign", rt.id, rt.district, "StreetCrossing", pr.pieceIndex,
                               midX + signOff * bLeft.x, midY + signOff * bLeft.y,
                               midSoffitZ + 0.15, midGroundZ, bayYaw + 90.0, false, midDeckZ + 1.0);
                continue;
            }

            // Emit under-deck paving surface patch for usable bays.
            emitSurfacePatch(rt.id, rt.district, "underdeck_paving", midX, midY, midGroundZ + 0.02,
                             bayYaw, spanLen - 6.0, std::max(8.0, rt.widthM - 2.0), rules.underDeckPavingGroup);

            // Oil stain or pavement crack under-deck decal.
            if (udRng.unit() < 0.65f) {
                addDecal(hwGenPickPool(rules, "decals_oil", udRng), "oil", rt.id, rt.district,
                         midX + static_cast<double>(udRng.range(-4.0f, 4.0f)),
                         midY + static_cast<double>(udRng.range(-2.5f, 2.5f)),
                         midGroundZ + 0.03, static_cast<double>(udRng.below(360U)), 0.0, 1.8, 2.4, 0.55);
            }

            // Choose under-deck bay programme weighted by district profile!
            const double wMarket = (headroom >= rules.minHeadroomForMarketM && rt.widthM >= 14.0)
                                       ? prof.marketWeight
                                       : 0.0;
            const double wShelter = prof.shelterWeight;
            const double wMaint = prof.maintenanceWeight;
            const double wOpen = prof.openWeight;
            const double wSum = std::max(1e-4, wMarket + wShelter + wMaint + wOpen);
            const double roll = static_cast<double>(udRng.unit()) * wSum;

            std::string chosenCluster;
            std::string bayLabel = "Open";
            if (roll < wMarket) {
                chosenCluster = (udRng.below(2U) == 0U) ? "underdeck_night_market" : "underdeck_noodle_bay";
                bayLabel = "NightMarket";
                out.stats.underDeckMarketBays++;
            } else if (roll < wMarket + wShelter) {
                chosenCluster = (prof.era == "Fray" && udRng.below(2U) == 0U) ? "underdeck_informal_shelter"
                                                                              : "underdeck_transit_shelter";
                bayLabel = "Shelter";
                out.stats.underDeckShelterBays++;
            } else if (roll < wMarket + wShelter + wMaint) {
                chosenCluster = "underdeck_maintenance_yard";
                bayLabel = "Maintenance";
                out.stats.underDeckMaintenanceBays++;
            }

            if (chosenCluster.empty()) {
                continue;
            }
            const auto clIt = rules.clusters.find(chosenCluster);
            if (clIt == rules.clusters.end()) {
                continue;
            }
            // A market is a row of stalls shoulder to shoulder, food and goods mixed; other uses stand further apart.
            const bool isMarket = bayLabel == "NightMarket";

            // Place sub-bays along the span (leaving a clear pedestrian aisle down local Y = 0!).
            const int subBays = isMarket ? std::max(1, static_cast<int>((spanLen - 6.0) / rules.marketStallPitchM))
                                         : ((spanLen >= 28.0) ? 2 : 1);
            const double subPitch = isMarket ? rules.marketStallPitchM : 13.0;
            for (int sb = 0; sb < subBays; ++sb) {
                double alongOff = (static_cast<double>(sb) - 0.5 * static_cast<double>(subBays - 1)) * subPitch;
                double stallTurn = 0.0;
                const ClusterDef *stall = &clIt->second;
                if (isMarket) {
                    alongOff += static_cast<double>(udRng.range(-0.35f, 0.35f));
                    stallTurn = static_cast<double>(udRng.range(-5.0f, 5.0f));
                    const auto mixed = rules.clusters.find(udRng.below(2U) == 0U ? "underdeck_night_market"
                                                                                 : "underdeck_noodle_bay");
                    if (mixed != rules.clusters.end()) stall = &mixed->second;
                }
                const ClusterDef &cl = *stall;
                const Vec2 sbCenter = hwGenRotateLocal(Vec2{alongOff, 0.0}, bayYaw, Vec2{midX, midY});
                bool anchorPlaced = false;
                for (const auto &mem : cl.members) {
                    if (static_cast<double>(udRng.unit()) > mem.chance) {
                        continue;
                    }
                    // Keep the central pedestrian spine clear for ground-level props!
                    const bool isGroundProp = (mem.offsetZ < 0.2);
                    if (!isGroundProp && !anchorPlaced && mem.propId != "CT_P_LanternString") {
                        continue;  // Never spawn an awning/tray/pot floating without its ground stall!
                    }
                    if (isGroundProp && std::abs(mem.offsetY) < 0.5 * cl.keepSpineWidthM) {
                        continue;
                    }
                    // Keep inside the deck width overhang.
                    if (std::abs(mem.offsetY) > 0.5 * rt.widthM - 1.2) {
                        continue;
                    }
                    const Vec2 wp = hwGenRotateLocal(Vec2{mem.offsetX, mem.offsetY}, bayYaw, sbCenter);
                    const double wgZ = input.terrain.sample(wp.x, wp.y);
                    const bool ok = addPropChecked(mem.propId, rt.id, rt.district, bayLabel, pr.pieceIndex,
                                                   wp.x, wp.y, wgZ + mem.offsetZ, wgZ,
                                                   hwGenWrapDeg(bayYaw + mem.yawDeg + stallTurn), isGroundProp, midSoffitZ);
                    if (ok && isGroundProp) {
                        anchorPlaced = true;
                    }
                }
            }
        }
    }

    // ---- Pass 6: Walkable Deck Cells & Ramp Navigation Portals ----
    const double cellM = out.walkableCellSizeM;
    std::set<std::tuple<int, int, int>> seenCells;

    for (const auto &rt : out.resolvedRoutes) {
        if (rt.stations.size() < 2U) {
            continue;
        }
        const bool isMaglev = (rt.kind == RouteKind::Maglev);
        const bool isRamp = (rt.kind == RouteKind::Ramp || rt.kind == RouteKind::LoopRamp);
        const double usableHalfW = isMaglev ? 3.0 : std::max(2.0, 0.5 * rt.widthM - rules.jerseyBarrierWidthM - 0.25);

        for (std::size_t sIdx = 0U; sIdx < rt.stations.size(); ++sIdx) {
            const RouteStation &st = rt.stations[sIdx];
            if (!hwGenInsideClip(input, st.x, st.y, 4.0)) {
                continue;
            }
            if (isMaglev && (rt.maglevStopChainageM < 0 ||
                             std::abs(st.chainageM - static_cast<double>(rt.maglevStopChainageM)) > 24.0)) {
                continue;  // Only maglev station platforms are walkable; live guideway tracks are not.
            }

            const double rad = st.yawDeg * kHwGenDegToRad;
            const double cs = std::cos(rad);
            const double sn = std::sin(rad);
            const Vec2 leftN{-sn, cs};
            const double slopeX = st.grade * cs;
            const double slopeY = st.grade * sn;

            const double lateralStep = std::max(1.0, cellM * 0.85);
            for (double lat = -usableHalfW; lat <= usableHalfW + 0.01; lat += lateralStep) {
                if (static_cast<int>(out.walkableCells.size()) >= rules.maxWalkableCellsPerTile) {
                    break;
                }
                const double wx = st.x + lat * leftN.x;
                const double wy = st.y + lat * leftN.y;
                const int cx = static_cast<int>(std::floor(wx / cellM));
                const int cy = static_cast<int>(std::floor(wy / cellM));
                const double gZ = input.terrain.sample(wx, wy);
                const double rollLift = lat * std::tan(st.rollDeg * kHwGenDegToRad);
                const double dZ = st.deckZ + rollLift;
                const double relH = std::max(0.0, dZ - gZ);
                const int level = static_cast<int>(std::round(relH / std::max(1.0, rules.levelStepM)));
                const auto key = std::make_tuple(cx, cy, level);
                if (seenCells.contains(key)) {
                    continue;
                }
                seenCells.insert(key);

                WalkableDeckCell wc;
                wc.cellX = cx;
                wc.cellY = cy;
                wc.level = level;
                wc.worldX = (static_cast<double>(cx) + 0.5) * cellM;
                wc.worldY = (static_cast<double>(cy) + 0.5) * cellM;
                wc.deckZ = dZ;
                wc.groundZ = gZ;
                wc.slopeX = slopeX;
                wc.slopeY = slopeY;
                wc.surfaceKind = isMaglev ? "maglev_platform" : (isRamp ? "ramp_asphalt" : "deck_asphalt");
                wc.routeId = rt.id;
                wc.vehiclePassable = !isMaglev && (std::abs(st.grade) <= rules.maxWalkableSlope);
                wc.pawnPassable = (std::abs(st.grade) <= rules.maxWalkableSlope);
                wc.isRampPortal = isRamp && (relH <= rules.rampPortalHeightThresholdM);
                wc.isUnderDeckCover = false;
                if (wc.isRampPortal) {
                    out.stats.rampPortalCellCount++;
                }
                out.walkableCells.push_back(std::move(wc));

                // Also emit covered walkable ground cell (level 0) underneath elevated decks!
                if (!isMaglev && relH >= rules.minHeadroomForShelterM && gZ >= input.terrain.waterLevelM + 0.2) {
                    const auto gKey = std::make_tuple(cx, cy, 0);
                    if (!seenCells.contains(gKey) &&
                        static_cast<int>(out.walkableCells.size()) < rules.maxWalkableCellsPerTile) {
                        const double gxW = (static_cast<double>(cx) + 0.5) * cellM;
                        const double gyW = (static_cast<double>(cy) + 0.5) * cellM;
                        if (!hwGenPropOverlapsAny(gxW, gyW, 0.4 * cellM, allPlacedPropBoxes)) {
                            seenCells.insert(gKey);
                            WalkableDeckCell gc;
                            gc.cellX = cx;
                            gc.cellY = cy;
                            gc.level = 0;
                            gc.worldX = gxW;
                            gc.worldY = gyW;
                            gc.deckZ = gZ;
                            gc.groundZ = gZ;
                            gc.surfaceKind = "underdeck_paving";
                            gc.routeId = rt.id;
                            gc.vehiclePassable = false;
                            gc.pawnPassable = true;
                            gc.isRampPortal = false;
                            gc.isUnderDeckCover = true;
                            out.walkableCells.push_back(std::move(gc));
                        }
                    }
                }
            }
        }
    }

    // ---- Pass 7: Stats & Variety Telemetry ----
    out.stats.pieceCount = static_cast<int>(out.pieces.size());
    out.stats.surfacePatchCount = static_cast<int>(out.surfaces.size());
    out.stats.propCount = static_cast<int>(out.props.size());
    out.stats.decalCount = static_cast<int>(out.decals.size());
    out.stats.lightCount = static_cast<int>(out.lights.size());
    out.stats.walkableCellCount = static_cast<int>(out.walkableCells.size());
    out.stats.uniqueLayerCount = static_cast<int>(layerUsageCounts.size());

    if (!out.surfaces.empty()) {
        int maxCnt = 0;
        for (const auto &[lid, cnt] : layerUsageCounts) {
            (void)lid;
            if (cnt > maxCnt) {
                maxCnt = cnt;
            }
        }
        out.stats.maxSingleVariantShare =
            static_cast<double>(maxCnt) / static_cast<double>(out.surfaces.size());
    }

    const auto tEnd = std::chrono::steady_clock::now();
    out.stats.elapsedMs =
        std::chrono::duration<double, std::milli>(tEnd - tStart).count();

    (void)kHwGenStreamLayout;
    (void)kHwGenStreamWalkable;
    return out;
}

HighwayOutput generateHighwaysForAstraTile(const Json &tile,
                                           const HighwayRules &rules,
                                           std::uint64_t seed,
                                           int hour) {
    const HighwaySceneInput scene = sceneFromAstraTile(tile, rules);
    return generateHighways(scene, rules, seed, hour);
}

// -------------------- Deterministic JSON Export --------------------

Json highwayOutputToJson(const HighwayOutput &output) {
    Json root = Json::object();
    root["schemaVersion"] = 2;
    root["sceneId"] = output.sceneId;
    root["seed"] = output.seed;
    root["hour"] = output.hour;
    root["walkableCellSizeM"] = hwGenRound3(output.walkableCellSizeM);

    Json streetsArr = Json::array();
    for (const auto &st : output.streets) {
        Json pts = Json::array();
        for (const auto &p : st.points) {
            pts.push_back({hwGenRound3(p.x), hwGenRound3(p.y)});
        }
        streetsArr.push_back({{"id", st.id},
                              {"district", st.district},
                              {"kind", st.kind},
                              {"widthM", hwGenRound3(st.widthM)},
                              {"points", std::move(pts)}});
    }
    root["streets"] = std::move(streetsArr);

    Json bldArr = Json::array();
    for (const auto &b : output.buildings) {
        bldArr.push_back({{"id", b.id},
                          {"district", b.district},
                          {"x", hwGenRound3(b.x)},
                          {"y", hwGenRound3(b.y)},
                          {"widthM", hwGenRound3(b.widthM)},
                          {"depthM", hwGenRound3(b.depthM)},
                          {"yawDeg", hwGenRound3(b.yawDeg)},
                          {"door", {hwGenRound3(b.doorPos.x), hwGenRound3(b.doorPos.y)}}});
    }
    root["buildings"] = std::move(bldArr);

    Json piecesArr = Json::array();
    for (const auto &p : output.pieces) {
        piecesArr.push_back({{"index", p.index},
                             {"supportIndex", p.supportIndex},
                             {"kind", pieceKindName(p.kind)},
                             {"pierKind", pierKindName(p.pierKind)},
                             {"meshId", p.meshId},
                             {"routeId", p.routeId},
                             {"district", p.district},
                             {"x", hwGenRound3(p.x)},
                             {"y", hwGenRound3(p.y)},
                             {"z", hwGenRound3(p.z)},
                             {"groundZ", hwGenRound3(p.groundZ)},
                             {"yawDeg", hwGenRound3(p.yawDeg)},
                             {"pitchDeg", hwGenRound3(p.pitchDeg)},
                             {"rollDeg", hwGenRound3(p.rollDeg)},
                             {"lengthM", hwGenRound3(p.lengthM)},
                             {"widthM", hwGenRound3(p.widthM)},
                             {"heightM", hwGenRound3(p.heightM)},
                             {"curvatureInvR", hwGenRound3(p.curvatureInvR)},
                             {"slope", hwGenRound3(p.slope)},
                             {"scaleY", hwGenRound3(p.scaleY)},
                             {"scaleZ", hwGenRound3(p.scaleZ)},
                             {"chainageM", hwGenRound3(p.chainageM)},
                             {"maxHp", p.maxHp},
                             {"materialGroup", p.materialGroup},
                             {"primaryLayerId", p.primaryLayerId}});
    }
    root["pieces"] = std::move(piecesArr);

    Json surfArr = Json::array();
    for (const auto &s : output.surfaces) {
        surfArr.push_back({{"routeId", s.routeId},
                           {"district", s.district},
                           {"role", s.surfaceRole},
                           {"x", hwGenRound3(s.x)},
                           {"y", hwGenRound3(s.y)},
                           {"z", hwGenRound3(s.z)},
                           {"yawDeg", hwGenRound3(s.yawDeg)},
                           {"lengthM", hwGenRound3(s.lengthM)},
                           {"widthM", hwGenRound3(s.widthM)},
                           {"variantGroup", s.variantGroup},
                           {"primaryLayerId", s.primaryLayerId},
                           {"secondaryLayerId", s.secondaryLayerId},
                           {"blendWeight", hwGenRound3(s.blendWeight)},
                           {"wetness", hwGenRound3(s.wetness)},
                           {"grime", hwGenRound3(s.grime)},
                           {"rust", hwGenRound3(s.rust)},
                           {"overgrowth", hwGenRound3(s.overgrowth)}});
    }
    root["surfaces"] = std::move(surfArr);

    Json propArr = Json::array();
    for (const auto &pr : output.props) {
        propArr.push_back({{"propId", pr.propId},
                           {"meshSource", pr.meshSource},
                           {"category", pr.category},
                           {"routeId", pr.routeId},
                           {"district", pr.district},
                           {"bayKind", pr.bayKind},
                           {"parentPieceIndex", pr.parentPieceIndex},
                           {"x", hwGenRound3(pr.x)},
                           {"y", hwGenRound3(pr.y)},
                           {"z", hwGenRound3(pr.z)},
                           {"groundZ", hwGenRound3(pr.groundZ)},
                           {"yawDeg", hwGenRound3(pr.yawDeg)},
                           {"sizeM", {hwGenRound3(pr.sizeX), hwGenRound3(pr.sizeY), hwGenRound3(pr.sizeZ)}},
                           {"lit", pr.lit},
                           {"lightKelvin", pr.lightKelvin},
                           {"lightLumens", pr.lightLumens}});
    }
    root["props"] = std::move(propArr);

    Json decArr = Json::array();
    for (const auto &d : output.decals) {
        decArr.push_back({{"layerId", d.layerId},
                          {"category", d.category},
                          {"routeId", d.routeId},
                          {"district", d.district},
                          {"x", hwGenRound3(d.x)},
                          {"y", hwGenRound3(d.y)},
                          {"z", hwGenRound3(d.z)},
                          {"yawDeg", hwGenRound3(d.yawDeg)},
                          {"pitchDeg", hwGenRound3(d.pitchDeg)},
                          {"widthM", hwGenRound3(d.widthM)},
                          {"lengthM", hwGenRound3(d.lengthM)},
                          {"opacity", hwGenRound3(d.opacity)}});
    }
    root["decals"] = std::move(decArr);

    Json lgtArr = Json::array();
    for (const auto &l : output.lights) {
        lgtArr.push_back({{"id", l.id},
                          {"channel", l.channel},
                          {"routeId", l.routeId},
                          {"x", hwGenRound3(l.x)},
                          {"y", hwGenRound3(l.y)},
                          {"z", hwGenRound3(l.z)},
                          {"yawDeg", hwGenRound3(l.yawDeg)},
                          {"kelvin", l.kelvin},
                          {"lumens", l.lumens},
                          {"active", l.active}});
    }
    root["lights"] = std::move(lgtArr);

    Json wcArr = Json::array();
    for (const auto &c : output.walkableCells) {
        wcArr.push_back({{"cx", c.cellX},
                         {"cy", c.cellY},
                         {"level", c.level},
                         {"x", hwGenRound3(c.worldX)},
                         {"y", hwGenRound3(c.worldY)},
                         {"deckZ", hwGenRound3(c.deckZ)},
                         {"groundZ", hwGenRound3(c.groundZ)},
                         {"slopeX", hwGenRound3(c.slopeX)},
                         {"slopeY", hwGenRound3(c.slopeY)},
                         {"surfaceKind", c.surfaceKind},
                         {"routeId", c.routeId},
                         {"vehiclePassable", c.vehiclePassable},
                         {"pawnPassable", c.pawnPassable},
                         {"isRampPortal", c.isRampPortal},
                         {"isUnderDeckCover", c.isUnderDeckCover}});
    }
    root["walkableCells"] = std::move(wcArr);

    // Deterministic stats (elapsedMs intentionally excluded for byte-identical determinism!).
    root["stats"] = {
        {"routeCount", output.stats.routeCount},
        {"pieceCount", output.stats.pieceCount},
        {"deckCount", output.stats.deckCount},
        {"rampCount", output.stats.rampCount},
        {"pierSingleCount", output.stats.pierSingleCount},
        {"pierHammerheadCount", output.stats.pierHammerheadCount},
        {"pierPortalCount", output.stats.pierPortalCount},
        {"pierBentCount", output.stats.pierBentCount},
        {"pierMaglevCount", output.stats.pierMaglevCount},
        {"abutmentCount", output.stats.abutmentCount},
        {"jointCount", output.stats.jointCount},
        {"noiseWallCount", output.stats.noiseWallCount},
        {"surfacePatchCount", output.stats.surfacePatchCount},
        {"propCount", output.stats.propCount},
        {"underDeckMarketBays", output.stats.underDeckMarketBays},
        {"underDeckShelterBays", output.stats.underDeckShelterBays},
        {"underDeckMaintenanceBays", output.stats.underDeckMaintenanceBays},
        {"decalCount", output.stats.decalCount},
        {"lightCount", output.stats.lightCount},
        {"walkableCellCount", output.stats.walkableCellCount},
        {"rampPortalCellCount", output.stats.rampPortalCellCount},
        {"uniqueLayerCount", output.stats.uniqueLayerCount},
        {"minStreetClearanceM", hwGenRound3(output.stats.minStreetClearanceM)},
        {"maxRampGrade", hwGenRound3(output.stats.maxRampGrade)},
        {"maxSuperelevation", hwGenRound3(output.stats.maxSuperelevation)},
        {"maxSingleVariantShare", hwGenRound3(output.stats.maxSingleVariantShare)},
    };
    return root;
}

Json highwayPiecesToAstraFixtures(const HighwayOutput &output) {
    // Matches astra_tcr INTERFACE.md linear fixture record:
    // [mesh, x, y, baseZ, tangentYaw, chainage, runningZ, leftOff, alongOff, extraYaw, pitch, scaleY, scaleZ, slope]
    Json byRoute = Json::object();
    for (const auto &p : output.pieces) {
        if (!byRoute.contains(p.routeId)) {
            byRoute[p.routeId] = Json::array();
        }
        byRoute[p.routeId].push_back({
            p.meshId,
            hwGenRound3(p.x),
            hwGenRound3(p.y),
            hwGenRound3(p.z),
            hwGenRound3(p.yawDeg),
            hwGenRound3(p.chainageM),
            hwGenRound3(p.z),
            0.0,
            0.0,
            0.0,
            hwGenRound3(p.pitchDeg),
            hwGenRound3(p.scaleY),
            hwGenRound3(p.scaleZ),
            hwGenRound3(p.slope),
        });
    }
    return byRoute;
}

}  // namespace colony::highways
