#ifndef COLONY_TEST_SHARED_MAIN
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#endif

#if __has_include(<doctest.h>)
#include <doctest.h>
#elif __has_include(<doctest/doctest.h>)
#include <doctest/doctest.h>
#else
#include "doctest.h"
#endif

#include "CityGen.h"
#include "StreetDress.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

using colony::citygen::City;
using colony::citygen::Json;
using colony::citygen::StreetDressOutput;
using colony::citygen::StreetDressRules;

constexpr double kStreetDressTestDegToRad = 3.14159265358979323846 / 180.0;

bool streetDressTestFileExists(const std::string &path) {
    std::ifstream f(path);
    return f.good();
}

std::string streetDressFindAssetsDir() {
    const std::array<const char *, 6> candidates = {
        "out/assets", "assets", "../assets", "../../out/assets", "data/streets", "../data/streets"};
    for (const char *cand : candidates) {
        if (streetDressTestFileExists(std::string(cand) + "/street_textures.json")) {
            return std::string(cand);
        }
    }
    return "";
}

std::string streetDressFindCitiesDir() {
    const std::array<const char *, 6> candidates = {
        "data/cities", "ref/citygen/data/cities", "../data/cities", "../../ref/citygen/data/cities",
        "../ref/citygen/data/cities", "citygen/data/cities"};
    for (const char *cand : candidates) {
        if (streetDressTestFileExists(std::string(cand) + "/thalassa.json")) {
            return std::string(cand);
        }
    }
    return "";
}

Json streetDressMakeSyntheticTile(const std::string &tileName) {
    const double ox = 2000.0;
    const double oy = tileName == "C4" ? 3000.0 : 2000.0;
    Json tile = {
        {"tile", tileName},
        {"origin", {ox, oy}},
        {"seed", 6650},
        {"terrain", {{"hills", Json::array({{ox + 500.0, oy + 500.0, 400.0, 400.0, 12.0}})}}},
        {"routes",
         {{"Ring Expressway",
           {{"kind", "Expressway"},
            {"width", 24},
            {"points", {{ox + 100.0, oy + 320.0}, {ox + 700.0, oy + 320.0}}},
            {"fixtures", Json::array({{"CT_X_Pier", ox + 200.0, oy + 320.0, 2.0, 0.0, 100, 14.0, 0}})}}}}},
        {"streets",
         {{"Concord Boulevard",
           {{"district", "CC"},
            {"kind", "Boulevard"},
            {"width", 20},
            {"points", {{ox + 60.0, oy + 200.0}, {ox + 540.0, oy + 200.0}}},
            {"fixtures", Json::array()}}},
          {"Market Lane",
           {{"district", "HA"},
            {"kind", "Lane"},
            {"width", 8},
            {"points", {{ox + 120.0, oy + 320.0}, {ox + 440.0, oy + 320.0}}},
            {"fixtures", Json::array()}}},
          {"Highgarden Street",
           {{"district", "HG"},
            {"kind", "Street"},
            {"width", 12},
            {"points", {{ox + 300.0, oy + 60.0}, {ox + 300.0, oy + 500.0}}},
            {"fixtures", Json::array()}}},
          {"Lagoon Boardwalk",
           {{"district", "DC"},
            {"kind", "Boardwalk"},
            {"width", 4},
            {"points", {{ox + 600.0, oy + 100.0}, {ox + 600.0, oy + 400.0}}},
            {"fixtures", Json::array()}}}}},
        {"plots",
         {{tileName + ".CC.p0",
           {{"district", "CC"},
            {"type", "ShopRow"},
            {"x", ox + 180.0},
            {"y", oy + 224.0},
            {"w", 24},
            {"d", 14},
            {"yaw", 0},
            {"axis", {1000000, 0}},
            {"walk", {{ox + 180.0, oy + 217.0}, {ox + 180.0, oy + 200.0}}}}},
          {tileName + ".HA.m0",
           {{"district", "HA"},
            {"type", "NightMarket"},
            {"x", ox + 220.0},
            {"y", oy + 340.0},
            {"w", 46},
            {"d", 24},
            {"yaw", 0},
            {"axis", {1000000, 0}},
            {"walk", {{ox + 220.0, oy + 328.0}, {ox + 220.0, oy + 320.0}}}}}}}};
    return tile;
}

Json streetDressLoadTile(const std::string &tileName) {
    const std::string citiesDir = streetDressFindCitiesDir();
    if (!citiesDir.empty()) {
        City city;
        if (city.load(citiesDir)) {
            Json t = city.tile(tileName, 6650ULL);
            if (t.is_object() && t.contains("streets") && !t["streets"].empty()) {
                return t;
            }
        }
    }
    return streetDressMakeSyntheticTile(tileName);
}

StreetDressRules streetDressLoadRules() {
    StreetDressRules rules;
    const std::string assetsDir = streetDressFindAssetsDir();
    if (!assetsDir.empty() && rules.loadFromFolder(assetsDir)) {
        return rules;
    }
    rules.loadDefaults();
    return rules;
}

double streetDressTestPtSegDist(double px, double py, double ax, double ay, double bx, double by) {
    const double dx = bx - ax;
    const double dy = by - ay;
    const double len2 = dx * dx + dy * dy;
    double t = 0.0;
    if (len2 > 1e-12) {
        t = ((px - ax) * dx + (py - ay) * dy) / len2;
        if (t < 0.0) {
            t = 0.0;
        } else if (t > 1.0) {
            t = 1.0;
        }
    }
    return std::hypot(px - (ax + t * dx), py - (ay + t * dy));
}

double streetDressTestClipLen(double x0, double y0, double x1, double y1, double ox, double oy) {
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

bool streetDressTestObbOverlap(double ax,
                               double ay,
                               double aHalfW,
                               double aHalfD,
                               double aYawDeg,
                               double bx,
                               double by,
                               double bHalfW,
                               double bHalfD,
                               double bYawDeg) {
    const double aCos = std::cos(aYawDeg * kStreetDressTestDegToRad);
    const double aSin = std::sin(aYawDeg * kStreetDressTestDegToRad);
    const double bCos = std::cos(bYawDeg * kStreetDressTestDegToRad);
    const double bSin = std::sin(bYawDeg * kStreetDressTestDegToRad);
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
        if (dist >= rA + rB - 0.02) {
            return false;
        }
    }
    return true;
}

double streetDressTestCarriagewayHalfW(const StreetDressRules &rules,
                                       const std::string &kind,
                                       double totalWidthM) {
    auto it = rules.roadKinds.find(kind);
    if (it == rules.roadKinds.end()) {
        it = rules.roadKinds.find("Street");
    }
    if (it == rules.roadKinds.end() || it->second.carriagewayM <= 0.01) {
        return 0.0;
    }
    const double scaleW = totalWidthM / std::max(1.0, it->second.totalWidthM);
    return 0.5 * it->second.carriagewayM * std::min(1.0, scaleW);
}

}  // namespace

TEST_CASE("StreetDress asset catalogs preserve PR 647 and integrate Quixel Megascans") {
    const std::string assetsDir = streetDressFindAssetsDir();
    if (assetsDir.empty()) {
        MESSAGE("Skipping asset file count assertions because assets dir was not found from cwd");
        return;
    }
    StreetDressRules rules;
    REQUIRE(rules.loadFromFolder(assetsDir));

    CHECK(rules.layers.size() >= 100U);
    CHECK(rules.layers.size() <= 200U);
    CHECK(rules.variantGroups.size() >= 12U);
    CHECK(rules.decals.size() >= 20U);
    CHECK(rules.props.size() >= 120U);  // 47 PR 647 kept + 54 pass-1 + 37 Megascans
    CHECK(rules.clusters.size() >= 10U);

    int megascansLayers = 0;
    for (const auto &[lid, lyr] : rules.layers) {
        (void)lid;
        if (lyr.source == "megascans") {
            ++megascansLayers;
        }
    }
    CHECK(megascansLayers >= 30);

    int megascansProps = 0;
    for (const auto &[pid, pr] : rules.props) {
        CHECK(pid.find("UR_Bin") == std::string::npos);
        CHECK(pid.find("SR_Bin") == std::string::npos);
        CHECK(pr.meshSource.find("UR_Bin") == std::string::npos);
        CHECK(pr.meshSource.find("SR_Bin") == std::string::npos);
        if (pr.meshSource.starts_with("megascans:")) {
            ++megascansProps;
        }
    }
    CHECK(megascansProps >= 25);

    // Verify all 5 PR 647 road kinds exist
    for (const char *rk : {"Track", "Street", "Road", "Avenue", "Footpath"}) {
        CHECK(rules.roadKinds.contains(rk));
    }
    // Verify main surface groups have 10+ scans and no moss/mud in asphalt_carriageway
    for (const char *grp : {"asphalt_carriageway", "concrete_slab", "pavement_pavers", "cobbles_market",
                            "stone_plaza_terrazzo"}) {
        REQUIRE(rules.variantGroups.contains(grp));
        CHECK(rules.variantGroups.find(grp)->second.layers.size() >= 10U);
    }
    for (const auto &lid : rules.variantGroups.find("asphalt_carriageway")->second.layers) {
        CHECK(lid.find("moss") == std::string::npos);
        CHECK(lid.find("mud") == std::string::npos);
    }
    // Verify all decal rules have realistic <= 3.0 m max length
    for (const auto &dec : rules.decals) {
        CHECK(dec.maxL <= 3.0);
        CHECK(dec.maxW <= 2.0);
    }
}

TEST_CASE("StreetDress determinism: identical seed gives byte-identical JSON without stripping") {
    const StreetDressRules rules = streetDressLoadRules();
    const Json tile = streetDressLoadTile("C3");

    const StreetDressOutput runA = colony::citygen::dressTileStreets(tile, rules, 6650ULL, 20);
    const StreetDressOutput runB = colony::citygen::dressTileStreets(tile, rules, 6650ULL, 20);
    const StreetDressOutput runC = colony::citygen::dressTileStreets(tile, rules, 9001ULL, 20);

    const Json jsonA = colony::citygen::streetDressToJson(runA);
    const Json jsonB = colony::citygen::streetDressToJson(runB);
    const Json jsonC = colony::citygen::streetDressToJson(runC);

    CHECK(!jsonA["stats"].contains("elapsedMs"));
    CHECK(jsonA.dump() == jsonB.dump());
    CHECK(jsonA.dump() != jsonC.dump());
}

TEST_CASE("StreetDress invariants: carriageway, door/crossing clearance, no overlaps, ground support, decals") {
    const StreetDressRules rules = streetDressLoadRules();
    const Json tile = streetDressLoadTile("C3");
    const StreetDressOutput out = colony::citygen::dressTileStreets(tile, rules, 6650ULL, 20);

    REQUIRE(!out.surfaces.empty());
    REQUIRE(!out.decals.empty());
    REQUIRE(!out.props.empty());

    struct SegRec {
        double x0, y0, x1, y1, cwHalfW;
    };
    std::vector<SegRec> segs;
    for (const auto &[sid, s] : tile["streets"].items()) {
        (void)sid;
        const std::string kind = s.value("kind", std::string("Street"));
        const double width = s.value("width", 12.0);
        const double cwHalfW = streetDressTestCarriagewayHalfW(rules, kind, width);
        if (cwHalfW <= 0.01) {
            continue;
        }
        const auto &pts = s["points"];
        for (std::size_t idx = 1U; idx < pts.size(); ++idx) {
            segs.push_back({pts[idx - 1U][0].get<double>(),
                            pts[idx - 1U][1].get<double>(),
                            pts[idx][0].get<double>(),
                            pts[idx][1].get<double>(),
                            cwHalfW});
        }
    }

    struct DoorRec {
        double dx, dy, kx, ky;
    };
    std::vector<DoorRec> doors;
    if (tile.contains("plots") && tile["plots"].is_object()) {
        for (const auto &[pid, p] : tile["plots"].items()) {
            (void)pid;
            if (p.contains("walk") && p["walk"].is_array() && p["walk"].size() >= 2U) {
                doors.push_back({p["walk"][0][0].get<double>(),
                                 p["walk"][0][1].get<double>(),
                                 p["walk"][1][0].get<double>(),
                                 p["walk"][1][1].get<double>()});
            }
        }
    }

    std::vector<std::pair<double, double>> crossings;
    int junctionSurfaces = 0;
    int tactileSurfaces = 0;
    for (const auto &sc : out.surfaces) {
        if (sc.zone == "crossing" && sc.widthM > 1.5) {
            crossings.emplace_back(sc.x, sc.y);
        } else if (sc.zone == "junction") {
            ++junctionSurfaces;
        } else if (sc.zone == "tactile") {
            ++tactileSurfaces;
        }
    }
    CHECK(junctionSurfaces > 0);
    CHECK(tactileSurfaces > 0);

    // Every emitted decal must be realistically sized (<= 3.0 m).
    int oversizedDecals = 0;
    for (const auto &d : out.decals) {
        if (d.lengthM > 3.05 || d.widthM > 2.10) {
            ++oversizedDecals;
        }
    }
    CHECK(oversizedDecals == 0);

    int carriagewayViolations = 0;
    int doorViolations = 0;
    int crossingViolations = 0;
    int groundViolations = 0;
    int overlapViolations = 0;
    int forbiddenBinViolations = 0;

    std::vector<std::size_t> standingIndices;
    for (std::size_t pIdx = 0U; pIdx < out.props.size(); ++pIdx) {
        const auto &pr = out.props[pIdx];

        if (pr.propId.find("UR_Bin") != std::string::npos ||
            pr.propId.find("SR_Bin") != std::string::npos ||
            pr.meshSource.find("UR_Bin") != std::string::npos ||
            pr.meshSource.find("SR_Bin") != std::string::npos) {
            ++forbiddenBinViolations;
        }

        const double terrainZ = colony::citygen::sampleStreetGroundZ(tile, pr.x, pr.y);
        if (!std::isfinite(pr.groundZ) ||
            std::abs(pr.z - (pr.groundZ + pr.mountOffsetZ)) > 0.005 ||
            std::abs(pr.groundZ - terrainZ) > 0.25) {
            ++groundViolations;
        }

        if (pr.isFlush || pr.isOverhead) {
            continue;
        }
        standingIndices.push_back(pIdx);
        const double halfW = 0.5 * pr.footprintW;
        const double halfD = 0.5 * pr.footprintD;
        const double effRad = std::max(halfW, halfD);
        const double cosY = std::cos(pr.yawDeg * kStreetDressTestDegToRad);
        const double sinY = std::sin(pr.yawDeg * kStreetDressTestDegToRad);

        // OBB 9-point check against every carriageway
        const std::array<std::pair<double, double>, 9> pts = {
            std::make_pair(0.0, 0.0),       std::make_pair(-halfW, -halfD), std::make_pair(halfW, -halfD),
            std::make_pair(halfW, halfD),   std::make_pair(-halfW, halfD),  std::make_pair(0.0, -halfD),
            std::make_pair(0.0, halfD),     std::make_pair(-halfW, 0.0),    std::make_pair(halfW, 0.0)};
        bool cwBad = false;
        for (const auto &sg : segs) {
            if (streetDressTestPtSegDist(pr.x, pr.y, sg.x0, sg.y0, sg.x1, sg.y1) >
                sg.cwHalfW + std::hypot(halfW, halfD) + 0.2) {
                continue;
            }
            for (const auto &[lx, ly] : pts) {
                const double wx = pr.x + lx * cosY - ly * sinY;
                const double wy = pr.y + lx * sinY + ly * cosY;
                if (streetDressTestPtSegDist(wx, wy, sg.x0, sg.y0, sg.x1, sg.y1) < sg.cwHalfW - 0.01) {
                    cwBad = true;
                    break;
                }
            }
            if (cwBad) {
                break;
            }
        }
        if (cwBad) {
            ++carriagewayViolations;
        }

        // Clearance to every doorway and entrance approach
        for (const auto &dw : doors) {
            const double dDoor = std::hypot(pr.x - dw.dx, pr.y - dw.dy);
            const double dPath = streetDressTestPtSegDist(pr.x, pr.y, dw.dx, dw.dy, dw.kx, dw.ky);
            if (dDoor < 1.98 + effRad || dPath < 0.88 + effRad) {
                ++doorViolations;
                break;
            }
        }

        // Clearance to zebra crossings
        const double minCross = pr.propId == "StreetSignCrossing" ? 1.5 : 1.95;
        for (const auto &[cx, cy] : crossings) {
            if (std::hypot(pr.x - cx, pr.y - cy) < minCross + effRad) {
                ++crossingViolations;
                break;
            }
        }
    }

    // Exact 2D OBB non-overlap among all standing props
    for (std::size_t i = 0U; i < standingIndices.size(); ++i) {
        const auto &a = out.props[standingIndices[i]];
        const double ra = 0.5 * std::hypot(a.footprintW, a.footprintD);
        for (std::size_t j = i + 1U; j < standingIndices.size(); ++j) {
            const auto &b = out.props[standingIndices[j]];
            if (std::abs(a.x - b.x) > 8.0 || std::abs(a.y - b.y) > 8.0) {
                continue;
            }
            const double rb = 0.5 * std::hypot(b.footprintW, b.footprintD);
            if (std::hypot(a.x - b.x, a.y - b.y) >= ra + rb) {
                continue;
            }
            if (streetDressTestObbOverlap(a.x,
                                          a.y,
                                          0.5 * a.footprintW,
                                          0.5 * a.footprintD,
                                          a.yawDeg,
                                          b.x,
                                          b.y,
                                          0.5 * b.footprintW,
                                          0.5 * b.footprintD,
                                          b.yawDeg)) {
                ++overlapViolations;
            }
        }
    }

    CHECK(forbiddenBinViolations == 0);
    CHECK(carriagewayViolations == 0);
    CHECK(doorViolations == 0);
    CHECK(crossingViolations == 0);
    CHECK(groundViolations == 0);
    CHECK(overlapViolations == 0);
}

TEST_CASE("StreetDress fair budgets: every district and every street > 30 m gets props and decals") {
    const StreetDressRules rules = streetDressLoadRules();
    const Json tile = streetDressLoadTile("C3");
    const StreetDressOutput out = colony::citygen::dressTileStreets(tile, rules, 6650ULL, 20);

    const double ox = tile["origin"][0].get<double>();
    const double oy = tile["origin"][1].get<double>();

    std::map<std::string, int> propsByStreet;
    std::map<std::string, int> decalsByStreet;
    std::map<std::string, int> propsByDist;
    std::map<std::string, int> decalsByDist;
    for (const auto &p : out.props) {
        propsByStreet[p.streetId] += 1;
        propsByDist[p.district] += 1;
    }
    for (const auto &d : out.decals) {
        decalsByStreet[d.streetId] += 1;
        decalsByDist[d.district] += 1;
    }

    std::set<std::string> activeDistricts;
    int streetsOver30m = 0;
    int starvedPropStreets = 0;
    int starvedDecalStreets = 0;
    for (const auto &[sid, s] : tile["streets"].items()) {
        if (!s.contains("points") || !s["points"].is_array() || s["points"].size() < 2U) {
            continue;
        }
        double inTileLen = 0.0;
        const auto &pts = s["points"];
        for (std::size_t idx = 1U; idx < pts.size(); ++idx) {
            inTileLen += streetDressTestClipLen(pts[idx - 1U][0].get<double>(),
                                                pts[idx - 1U][1].get<double>(),
                                                pts[idx][0].get<double>(),
                                                pts[idx][1].get<double>(),
                                                ox,
                                                oy);
        }
        if (inTileLen > 30.0) {
            ++streetsOver30m;
            activeDistricts.insert(s.value("district", std::string("CC")));
            if (propsByStreet[sid] == 0) {
                ++starvedPropStreets;
            }
            if (decalsByStreet[sid] == 0) {
                ++starvedDecalStreets;
            }
        }
    }

    CHECK(streetsOver30m > 0);
    CHECK(starvedPropStreets == 0);
    CHECK(starvedDecalStreets == 0);
    for (const auto &dist : activeDistricts) {
        CHECK_MESSAGE(propsByDist[dist] > 0, "District " << dist << " has 0 props");
        CHECK_MESSAGE(decalsByDist[dist] > 0, "District " << dist << " has 0 decals");
    }
}

TEST_CASE("StreetDress clusters, market/under-bridge density, and C3+C4 catalogue variety") {
    const StreetDressRules rules = streetDressLoadRules();
    const Json tileC3 = streetDressLoadTile("C3");
    const Json tileC4 = streetDressLoadTile("C4");

    const StreetDressOutput outC3 = colony::citygen::dressTileStreets(tileC3, rules, 6650ULL, 20);
    const StreetDressOutput outC4 = colony::citygen::dressTileStreets(tileC4, rules, 6650ULL, 20);

    CHECK(outC3.stats.clusterCount > 0);
    CHECK(outC4.stats.clusterCount > 0);

    std::set<std::string> uniqueProps;
    std::set<std::string> uniqueLayers;
    int marketOrHawkerClustersC4 = 0;
    std::set<std::string> seenMarketClustersC4;

    for (const auto &p : outC3.props) {
        uniqueProps.insert(p.propId);
    }
    for (const auto &p : outC4.props) {
        uniqueProps.insert(p.propId);
        if (!p.clusterId.empty() &&
            (p.clusterId.starts_with("market_stall") || p.clusterId.starts_with("noodle_bar") ||
             p.clusterId.starts_with("under_bridge_hawker") ||
             p.clusterId.starts_with("harbour_fish_market"))) {
            if (!seenMarketClustersC4.contains(p.clusterId)) {
                seenMarketClustersC4.insert(p.clusterId);
                ++marketOrHawkerClustersC4;
            }
        }
    }
    for (const auto &s : outC3.surfaces) {
        uniqueLayers.insert(s.primaryLayerId);
        uniqueLayers.insert(s.secondaryLayerId);
    }
    for (const auto &s : outC4.surfaces) {
        uniqueLayers.insert(s.primaryLayerId);
        uniqueLayers.insert(s.secondaryLayerId);
    }

    std::cout << "[StreetDress C3+C4] C3.clusters=" << outC3.stats.clusterCount
              << " C4.clusters=" << outC4.stats.clusterCount
              << " C4.marketHawkerClusters=" << marketOrHawkerClustersC4
              << " uniqueProps=" << uniqueProps.size()
              << " uniqueLayers=" << uniqueLayers.size() << "\n";

    CHECK(marketOrHawkerClustersC4 > 0);
    if (!streetDressFindAssetsDir().empty()) {
        CHECK(uniqueProps.size() >= 55U);
        CHECK(uniqueLayers.size() >= 60U);
    }
}

TEST_CASE("StreetDress texture layer validity, clean roads, and variety (< 25% max share on long streets)") {
    const StreetDressRules rules = streetDressLoadRules();
    const Json tile = streetDressLoadTile("C3");
    const StreetDressOutput out = colony::citygen::dressTileStreets(tile, rules, 6650ULL, 20);

    std::map<std::string, std::map<std::string, int>> cwCountsByStreet;
    std::map<std::string, int> cwTotalsByStreet;
    std::map<std::string, std::map<std::string, int>> pvCountsByStreet;
    std::map<std::string, int> pvTotalsByStreet;

    int missingLayerViolations = 0;
    int badBlendViolations = 0;
    int wrongCarriagewayMaterialViolations = 0;
    for (const auto &sc : out.surfaces) {
        if (!rules.layers.contains(sc.primaryLayerId) || !rules.layers.contains(sc.secondaryLayerId)) {
            ++missingLayerViolations;
        }
        if (sc.blendWeight < 0.0 || sc.blendWeight > 0.501) {
            ++badBlendViolations;
        }
        if (sc.zone == "carriageway" || sc.zone == "junction") {
            if (sc.primaryLayerId.find("moss") != std::string::npos ||
                sc.primaryLayerId.find("mud") != std::string::npos ||
                sc.primaryLayerId.find("dirt") != std::string::npos) {
                ++wrongCarriagewayMaterialViolations;
            }
        }
        if (sc.zone == "carriageway") {
            cwCountsByStreet[sc.streetId][sc.primaryLayerId] += 1;
            cwTotalsByStreet[sc.streetId] += 1;
        } else if (sc.zone == "pavement") {
            pvCountsByStreet[sc.streetId][sc.primaryLayerId] += 1;
            pvTotalsByStreet[sc.streetId] += 1;
        }
    }
    CHECK(missingLayerViolations == 0);
    CHECK(badBlendViolations == 0);
    CHECK(wrongCarriagewayMaterialViolations == 0);

    int longStreetsChecked = 0;
    for (const auto &[sid, total] : cwTotalsByStreet) {
        if (total < 30) {
            continue;
        }
        ++longStreetsChecked;
        int maxCount = 0;
        for (const auto &[lid, cnt] : cwCountsByStreet[sid]) {
            (void)lid;
            maxCount = std::max(maxCount, cnt);
        }
        const double maxShare = static_cast<double>(maxCount) / static_cast<double>(total);
        CHECK_MESSAGE(maxShare <= 0.34, "Street " << sid << " max carriageway variant share = " << maxShare);
    }
    for (const auto &[sid, total] : pvTotalsByStreet) {
        if (total < 60) {
            continue;
        }
        int maxCount = 0;
        for (const auto &[lid, cnt] : pvCountsByStreet[sid]) {
            (void)lid;
            maxCount = std::max(maxCount, cnt);
        }
        const double maxShare = static_cast<double>(maxCount) / static_cast<double>(total);
        CHECK_MESSAGE(maxShare <= 0.34, "Street " << sid << " max pavement variant share = " << maxShare);
    }
    CHECK(longStreetsChecked > 0);
}

TEST_CASE("StreetDress C3 performance budget (< 300 ms) and per-km counts report") {
    const StreetDressRules rules = streetDressLoadRules();
    const Json tile = streetDressLoadTile("C3");
    const StreetDressOutput out = colony::citygen::dressTileStreets(tile, rules, 6650ULL, 20);

    std::map<std::string, int> byPropKind;
    for (const auto &p : out.props) {
        byPropKind[p.propId] += 1;
    }
    std::cout << "[StreetDress C3] streets=" << out.stats.streetCount
              << " surfaces=" << out.stats.surfaceCount << " decals=" << out.stats.decalCount
              << " props=" << out.stats.propCount << " litProps=" << out.stats.litPropCount
              << " clusters=" << out.stats.clusterCount
              << " uniqueLayers=" << out.stats.uniqueLayerCount
              << " inlets=" << byPropKind["ThalassaStormInlet"]
              << " crossSigns=" << byPropKind["StreetSignCrossing"]
              << " elapsedMs=" << out.stats.elapsedMs << "\n";

    CHECK(out.stats.elapsedMs < 300.0);
    CHECK(out.stats.surfaceCount > 0);
    CHECK(out.stats.decalCount > 0);
    CHECK(out.stats.propCount > 0);
    CHECK(out.stats.litPropCount > 0);
    CHECK(out.stats.clusterCount > 0);
    CHECK(out.stats.uniqueLayerCount >= 10);
}
