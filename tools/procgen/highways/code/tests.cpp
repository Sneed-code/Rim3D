#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include "HighwayMesh.h"

#include <algorithm>
#include <array>

#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace {

using namespace colony::highways;

std::string hwGenTestAssetsDir() {
    const std::vector<std::string> cands = {
        "../assets", "out/assets", "/work/neon3/HW/out/assets"};
    for (const auto &c : cands) {
        std::ifstream f(c + "/highway_rules.json");
        if (f.good()) {
            return c;
        }
    }
    return "../assets";
}

std::string hwGenTestAstraTilesDir() {
    return "/work/neon3/_common/citygen_tcr/tools/citygen/astra_tcr/tiles";
}

HighwayRules hwGenLoadTestRules() {
    HighwayRules rules;
    const bool ok = rules.loadFromFolder(hwGenTestAssetsDir());
    REQUIRE(ok);
    return rules;
}

double hwGenTestDistPtSeg(Vec2 p, Vec2 a, Vec2 b) {
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    const double l2 = dx * dx + dy * dy;
    double t = 0.0;
    if (l2 > 1e-9) {
        t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / l2, 0.0, 1.0);
    }
    return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
}

}  // namespace

TEST_CASE("JSON rules, textures, and props validate completely") {
    const HighwayRules rules = hwGenLoadTestRules();
    REQUIRE(rules.textureLayers.size() >= 80U);
    REQUIRE(rules.variantGroups.size() >= 6U);
    REQUIRE(rules.props.size() >= 60U);
    REQUIRE(rules.clusters.size() >= 4U);

    // Every variantGroup layer must exist in textureLayers and have >= 6 scans!
    for (const auto &[gId, grp] : rules.variantGroups) {
        CAPTURE(gId);
        CHECK(grp.layers.size() >= 6U);
        for (const auto &lid : grp.layers) {
            CAPTURE(lid);
            CHECK(rules.textureLayers.contains(lid));
        }
    }

    // Every variantPool layer must exist in textureLayers.
    for (const auto &[pId, pool] : rules.variantPools) {
        CAPTURE(pId);
        CHECK(!pool.empty());
        for (const auto &lid : pool) {
            CAPTURE(lid);
            CHECK(rules.textureLayers.contains(lid));
        }
    }

    // Every cluster anchor and member must exist in props.
    for (const auto &[cId, cl] : rules.clusters) {
        CAPTURE(cId);
        CHECK(rules.props.contains(cl.anchorPropId));
        for (const auto &m : cl.members) {
            CAPTURE(m.propId);
            CHECK(rules.props.contains(m.propId));
        }
    }

    // Required CT_20 and CT_21 reused pieces exist in props catalog.
    for (const char *req : {"CT_X_Deck", "CT_X_Ramp", "CT_X_Pier", "CT_X_Joint", "CT_X_Gantry",
                            "CT_X_MagTrack", "CT_X_MagPier", "CT_X_MagPlatform", "CT_X_MagCanopy"}) {
        CAPTURE(req);
        REQUIRE(rules.props.contains(req));
        CHECK(rules.props.at(req).reused == true);
    }
}

TEST_CASE("Civil engineering curve radius and superelevation math") {
    const HighwayRules rules = hwGenLoadTestRules();
    const double r100 = computeMinCurveRadiusM(100.0, 0.06, 0.14);
    const double r35 = computeMinCurveRadiusM(35.0, 0.06, 0.14);
    CHECK(r100 > 350.0);
    CHECK(r100 < 450.0);
    CHECK(r35 > 35.0);
    CHECK(r35 < 60.0);

    const double supTight = computeSuperelevation(45.0, 1.0 / 45.0, rules.maxSuperelevation, rules.comfortLateralAccel);
    CHECK(supTight > 0.02);
    CHECK(supTight <= rules.maxSuperelevation + 1e-6);

    const double supStraight = computeSuperelevation(100.0, 0.0, rules.maxSuperelevation, rules.comfortLateralAccel);
    CHECK(supStraight == doctest::Approx(0.0));
}

TEST_CASE("Byte-identical determinism for same seed") {
    const HighwayRules rules = hwGenLoadTestRules();
    const HighwaySceneInput scene = buildInterchangeShowcaseScene(InterchangeKind::PartialCloverleaf, rules, "HA");

    const HighwayOutput outA = generateHighways(scene, rules, 6650ULL, 20);
    const HighwayOutput outB = generateHighways(scene, rules, 6650ULL, 20);
    const std::string dumpA = highwayOutputToJson(outA).dump();
    const std::string dumpB = highwayOutputToJson(outB).dump();
    CHECK(dumpA == dumpB);

    // Different seed changes stochastic under-deck/surface variation.
    const HighwayOutput outC = generateHighways(scene, rules, 99999ULL, 20);
    const std::string dumpC = highwayOutputToJson(outC).dump();
    CHECK(dumpA != dumpC);
}

TEST_CASE("All 5 interchange topologies satisfy geometry, support, clearance, and ID invariants") {
    const HighwayRules rules = hwGenLoadTestRules();
    const std::vector<InterchangeKind> kinds = {
        InterchangeKind::Diamond,
        InterchangeKind::PartialCloverleaf,
        InterchangeKind::Trumpet,
        InterchangeKind::Stacked,
        InterchangeKind::Ringway,
    };

    for (const InterchangeKind kind : kinds) {
        CAPTURE(interchangeKindName(kind));
        const HighwaySceneInput scene = buildInterchangeShowcaseScene(kind, rules, "HA");
        const HighwayOutput out = generateHighways(scene, rules, 6650ULL, 20);

        CHECK(out.stats.routeCount >= 3);
        CHECK(out.stats.pieceCount > 50);
        CHECK(out.stats.deckCount > 20);
        CHECK(out.stats.rampCount > 10);
        CHECK(out.stats.walkableCellCount > 500);
        CHECK(out.stats.rampPortalCellCount > 0);
        CHECK(out.stats.maxRampGrade <= rules.maxRampGrade + 0.002);
        CHECK(out.stats.maxSuperelevation <= rules.maxSuperelevation + 0.002);

        if (out.stats.minStreetClearanceM < 500.0) {
            CHECK(out.stats.minStreetClearanceM >= rules.minVerticalClearanceM);
        }

        // Loop & curved interchanges must exhibit non-zero superelevation!
        if (kind == InterchangeKind::PartialCloverleaf || kind == InterchangeKind::Trumpet ||
            kind == InterchangeKind::Stacked || kind == InterchangeKind::Ringway) {
            CHECK(out.stats.maxSuperelevation > 0.01);
        }

        // Verify every piece has valid meshId, valid layerId, acyclic supportIndex, and no floating piers!
        for (const auto &p : out.pieces) {
            CAPTURE(p.meshId);
            CHECK(rules.props.contains(p.meshId));
            CHECK(rules.textureLayers.contains(p.primaryLayerId));
            if (p.supportIndex >= 0) {
                CHECK(p.supportIndex < p.index);
            }
            if (p.kind == PieceKind::Pier || p.kind == PieceKind::Abutment || p.kind == PieceKind::MagPier) {
                // Grounded piers & abutments must embed into terrain (never floating!) and rise above ground.
                CHECK(p.z <= p.groundZ + 0.01);
                CHECK(p.z + p.heightM > p.groundZ + 0.5);
            }
            // Non-portal pier stems must never block a ground street carriageway or building door!
            if ((p.kind == PieceKind::Pier || p.kind == PieceKind::MagPier) &&
                p.pierKind != PierKind::PortalFrame) {
                for (const auto &st : out.streets) {
                    for (std::size_t idx = 1U; idx < st.points.size(); ++idx) {
                        const double d = hwGenTestDistPtSeg(Vec2{p.x, p.y}, st.points[idx - 1U], st.points[idx]);
                        CHECK(d >= 0.5 * st.widthM);
                    }
                }
                for (const auto &b : out.buildings) {
                    if (b.hasDoor) {
                        const double dd = std::hypot(p.x - b.doorPos.x, p.y - b.doorPos.y);
                        CHECK(dd >= rules.pierDoorClearanceM);
                    }
                }
            }
        }

        // Verify every surface patch & decal layer exists in highway_textures.json.
        for (const auto &sp : out.surfaces) {
            CHECK(rules.textureLayers.contains(sp.primaryLayerId));
            CHECK(rules.textureLayers.contains(sp.secondaryLayerId));
        }
        for (const auto &dec : out.decals) {
            CHECK(rules.textureLayers.contains(dec.layerId));
        }

        // Verify every prop exists in highway_props.json and ground props never float or overlap!
        std::vector<HighwayPropInstance> groundProps;
        for (const auto &pr : out.props) {
            CAPTURE(pr.propId);
            CHECK(rules.props.contains(pr.propId));
            if (pr.category != "lighting" && pr.category != "overgrowth" && pr.category != "utility" &&
                pr.category != "sign" && pr.bayKind != "Drainage" && pr.z - pr.groundZ < 0.25) {
                CHECK(pr.z >= pr.groundZ - 0.15);
                // Must not sit inside street carriageway or building door!
                for (const auto &st : out.streets) {
                    for (std::size_t idx = 1U; idx < st.points.size(); ++idx) {
                        const double d = hwGenTestDistPtSeg(Vec2{pr.x, pr.y}, st.points[idx - 1U], st.points[idx]);
                        CHECK(d >= 0.5 * st.widthM);
                    }
                }
                for (const auto &b : out.buildings) {
                    if (b.hasDoor) {
                        CHECK(std::hypot(pr.x - b.doorPos.x, pr.y - b.doorPos.y) >= rules.doorKeepoutRadiusM);
                    }
                }
                groundProps.push_back(pr);
            }
        }

        // Check no ground prop overlaps another ground prop.
        for (std::size_t i = 0U; i < groundProps.size(); ++i) {
            for (std::size_t j = i + 1U; j < groundProps.size(); ++j) {
                const double rA = 0.40 * std::hypot(groundProps[i].sizeX, groundProps[i].sizeY);
                const double rB = 0.40 * std::hypot(groundProps[j].sizeX, groundProps[j].sizeY);
                const double d = std::hypot(groundProps[i].x - groundProps[j].x,
                                            groundProps[i].y - groundProps[j].y);
                CHECK(d >= 0.85 * (rA + rB));
            }
        }

        // Variety check: no single texture variant exceeds 25% of surfaces!
        CHECK(out.stats.uniqueLayerCount >= 8);
        CHECK(out.stats.maxSingleVariantShare <= 0.25);

        // Walkable cell validity.
        int coveredCells = 0;
        for (const auto &wc : out.walkableCells) {
            CHECK(std::isfinite(wc.deckZ));
            CHECK(std::hypot(wc.slopeX, wc.slopeY) <= rules.maxWalkableSlope + 0.01);
            if (wc.isUnderDeckCover) {
                ++coveredCells;
            }
        }
        CHECK(coveredCells > 50);

        std::cout << "[BUDGET " << interchangeKindName(kind) << "] pieces=" << out.stats.pieceCount
                  << " props=" << out.stats.propCount << " decals=" << out.stats.decalCount
                  << " lights=" << out.stats.lightCount << " walkCells=" << out.stats.walkableCellCount
                  << " layers=" << out.stats.uniqueLayerCount
                  << " maxVarShare=" << out.stats.maxSingleVariantShare
                  << " time=" << out.stats.elapsedMs << "ms\n";
        CHECK(out.stats.elapsedMs < rules.maxBuildTimeMs * 2.0);
    }
}

TEST_CASE("PortalFrame automatically straddles streets directly underneath pier stations") {
    const HighwayRules rules = hwGenLoadTestRules();
    HighwaySceneInput scene;
    scene.sceneId = "portal_test";
    scene.defaultDistrict = "CC";
    // Ground arterial running right along the elevated highway alignment!
    scene.streets.push_back(StreetSegmentInput{
        "Main_Under_Boulevard", "CC", "Boulevard", 16.0, {Vec2{-200.0, 0.0}, Vec2{200.0, 0.0}}});

    HighwayRouteInput rt;
    rt.id = "Elevated_Over_Boulevard";
    rt.district = "CC";
    rt.kind = RouteKind::Expressway;
    rt.widthM = 18.0;
    rt.nominalHeightM = 12.0;
    for (int s = -160; s <= 160; s += 4) {
        RouteStation st;
        st.x = static_cast<double>(s);
        st.y = 0.0;
        st.deckZ = 12.0;
        st.chainageM = static_cast<double>(s + 160);
        rt.stations.push_back(st);
    }
    scene.routes.push_back(rt);

    const HighwayOutput out = generateHighways(scene, rules, 42ULL, 20);
    CHECK(out.stats.pierPortalCount >= 4);
    CHECK(out.stats.pierHammerheadCount == 0);
    CHECK(out.stats.minStreetClearanceM >= rules.minVerticalClearanceM);
}

TEST_CASE("Thalassa astra_tcr tile integration (B3, C3, C4) reuses CT_20/CT_21 and stays within budget") {
    const HighwayRules rules = hwGenLoadTestRules();
    const std::vector<std::string> tiles = {"B3", "C3", "C4"};

    for (const auto &tName : tiles) {
        const std::string path = hwGenTestAstraTilesDir() + "/" + tName + ".json";
        std::ifstream f(path);
        if (!f.good()) {
            continue;
        }
        const Json tileJson = Json::parse(f, nullptr, false);
        REQUIRE(tileJson.is_object());

        const HighwayOutput out = generateHighwaysForAstraTile(tileJson, rules, 6650ULL, 20);
        const HighwayOutput outRepeat = generateHighwaysForAstraTile(tileJson, rules, 6650ULL, 20);
        CHECK(highwayOutputToJson(out).dump() == highwayOutputToJson(outRepeat).dump());

        CHECK(out.stats.routeCount >= 3);
        CHECK(out.stats.pieceCount > 100);
        CHECK(out.stats.pieceCount <= rules.maxPiecesPerTile);
        CHECK(out.stats.propCount <= rules.maxPropsPerTile);
        CHECK(out.stats.decalCount <= rules.maxDecalsPerTile);
        CHECK(out.stats.lightCount <= rules.maxLightsPerTile);
        CHECK(out.stats.walkableCellCount <= rules.maxWalkableCellsPerTile);
        CHECK(out.stats.uniqueLayerCount >= 10);
        CHECK(out.stats.maxSingleVariantShare <= 0.25);

        bool sawDeck = false;
        bool sawRamp = false;
        bool sawPier = false;
        for (const auto &p : out.pieces) {
            if (p.meshId == "CT_X_Deck") {
                sawDeck = true;
            }
            if (p.meshId == "CT_X_Ramp") {
                sawRamp = true;
            }
            if (p.meshId == "CT_X_Pier" || p.meshId == "TC_Bent") {
                sawPier = true;
            }
        }
        CHECK(sawDeck);
        CHECK(sawRamp);
        CHECK(sawPier);

        // Verify astra_tcr fixture export structure.
        const Json fixtures = highwayPiecesToAstraFixtures(out);
        CHECK(fixtures.is_object());
        CHECK(!fixtures.empty());
        for (const auto &[rId, arr] : fixtures.items()) {
            (void)rId;
            CHECK(arr.is_array());
            if (!arr.empty()) {
                CHECK(arr[0].size() == 14U);
            }
        }

        std::cout << "[ASTRA TILE " << tName << "] routes=" << out.stats.routeCount
                  << " pieces=" << out.stats.pieceCount
                  << " piers(S/H/P/B/M)=" << out.stats.pierSingleCount << "/"
                  << out.stats.pierHammerheadCount << "/" << out.stats.pierPortalCount << "/"
                  << out.stats.pierBentCount << "/" << out.stats.pierMaglevCount
                  << " mktBays=" << out.stats.underDeckMarketBays
                  << " props=" << out.stats.propCount << " decals=" << out.stats.decalCount
                  << " walkCells=" << out.stats.walkableCellCount
                  << " layers=" << out.stats.uniqueLayerCount
                  << " maxVarShare=" << out.stats.maxSingleVariantShare
                  << " time=" << out.stats.elapsedMs << "ms\n";
    }
}

namespace {

struct HwMeshTestTri {
    std::array<double, 9> v{};
    Vec3 normal;
    Vec3 centre;
};

std::vector<HwMeshTestTri> hwMeshTestTris(const DeckMesh &m) {
    std::vector<HwMeshTestTri> tris;
    for (std::size_t k = 0U; k + 2U < m.indices.size(); k += 3U) {
        HwMeshTestTri t;
        for (std::size_t c = 0U; c < 9U; ++c) {
            t.v[c] = static_cast<double>(m.positions[static_cast<std::size_t>(m.indices[k + c / 3U]) * 3U + c % 3U]);
        }
        const Vec3 e{t.v[3] - t.v[0], t.v[4] - t.v[1], t.v[5] - t.v[2]};
        const Vec3 f{t.v[6] - t.v[0], t.v[7] - t.v[1], t.v[8] - t.v[2]};
        t.normal = Vec3{e.y * f.z - e.z * f.y, e.z * f.x - e.x * f.z, e.x * f.y - e.y * f.x};
        t.centre = Vec3{(t.v[0] + t.v[3] + t.v[6]) / 3.0, (t.v[1] + t.v[4] + t.v[7]) / 3.0,
                        (t.v[2] + t.v[5] + t.v[8]) / 3.0};
        tris.push_back(t);
    }
    return tris;
}

}  // namespace

TEST_CASE("Bends lean inwards and ease into their banking") {
    const HighwayRules rules = hwGenLoadTestRules();
    int bends = 0;
    for (const InterchangeKind kind : {InterchangeKind::PartialCloverleaf, InterchangeKind::Trumpet, InterchangeKind::Stacked}) {
        const HighwayOutput out = generateHighways(buildInterchangeShowcaseScene(kind, rules, "HA"), rules, 6650ULL, 20);
        for (const HighwayRouteInput &rt : out.resolvedRoutes) {
            for (std::size_t k = 1U; k < rt.stations.size(); ++k) {
                const RouteStation &a = rt.stations[k - 1U];
                const RouteStation &b = rt.stations[k];
                const double ds = std::hypot(b.x - a.x, b.y - a.y);
                CHECK(std::abs(std::tan(b.rollDeg * 0.0174533) - std::tan(a.rollDeg * 0.0174533)) <=
                      rules.superelevationRatePerM * ds * 1.02 + 1e-6);
                // A left turn (positive curvature) needs its left edge low.
                if (std::abs(b.curvatureInvR) > 1.0 / 160.0 && std::abs(b.rollDeg) > 1.0) {
                    CHECK(b.rollDeg * b.curvatureInvR < 0.0);
                    ++bends;
                }
            }
        }
    }
    CHECK(bends > 20);
}

TEST_CASE("Swept decks are one continuous road that opens where ramps merge") {
    const HighwayRules rules = hwGenLoadTestRules();
    for (const InterchangeKind kind : {InterchangeKind::Diamond, InterchangeKind::PartialCloverleaf, InterchangeKind::Trumpet,
                                       InterchangeKind::Stacked, InterchangeKind::Ringway}) {
        CAPTURE(interchangeKindName(kind));
        const HighwayOutput out = generateHighways(buildInterchangeShowcaseScene(kind, rules, "HA"), rules, 6650ULL, 20);
        const std::vector<RouteMesh> meshes = buildRouteMeshes(out, rules);
        REQUIRE(!meshes.empty());
        int upsideDown = 0;
        int blocked = 0;
        int bad = 0;
        std::size_t total = 0U;
        for (const RouteMesh &m : meshes) {
            CHECK(m.part(DeckMeshRole::Asphalt).triangleCount() > 0U);
            for (const DeckMesh &part : m.parts) {
                total += part.triangleCount();
                for (const float v : part.positions) bad += std::isfinite(v) ? 0 : 1;
            }
            for (const DeckMeshRole up : {DeckMeshRole::Asphalt, DeckMeshRole::Paint, DeckMeshRole::Steel}) {
                for (const HwMeshTestTri &t : hwMeshTestTris(m.part(up))) upsideDown += t.normal.z > 0.0 ? 0 : 1;
            }
            double soffit = 0.0;
            for (const HwMeshTestTri &t : hwMeshTestTris(m.part(DeckMeshRole::Concrete))) soffit += t.normal.z;
            CHECK(soffit < 0.0);  // the girder's skin faces down and out
            double tops = 0.0;
            for (const HwMeshTestTri &t : hwMeshTestTris(m.part(DeckMeshRole::Barrier))) {
                tops += t.normal.z;
                for (const HighwayRouteInput &rt : out.resolvedRoutes) {
                    if (rt.id != m.routeId && rt.kind != RouteKind::Maglev &&
                        pointOnDeck(rt, t.centre.x, t.centre.y, t.centre.z - 0.4, 1.6)) {
                        ++blocked;
                    }
                }
            }
            CHECK(tops > 0.0);
        }
        CHECK(bad == 0);
        CHECK(upsideDown == 0);
        CHECK(blocked == 0);
        CHECK(total < 120000U);
    }
}

TEST_CASE("Lanes give traffic both directions, in driving order") {
    const HighwayRules rules = hwGenLoadTestRules();
    const HighwayOutput out =
        generateHighways(buildInterchangeShowcaseScene(InterchangeKind::Diamond, rules, "HA"), rules, 6650ULL, 20);
    int forward = 0;
    int back = 0;
    for (const HighwayLane &lane : buildLanes(out, rules)) {
        REQUIRE(lane.points.size() >= 2U);
        (lane.forward ? forward : back) += 1;
        bool onRoad = false;
        for (const HighwayRouteInput &rt : out.resolvedRoutes) {
            const Vec3 &mid = lane.points[lane.points.size() / 2U];
            onRoad = onRoad || (rt.id == lane.routeId && pointOnDeck(rt, mid.x, mid.y, mid.z, 1.0));
        }
        CHECK(onRoad);
    }
    CHECK(forward > back);  // ramps are one way
    CHECK(back >= 2);
}

TEST_CASE("Losing a pier drops the two spans it carried and nothing further") {
    const HighwayRules rules = hwGenLoadTestRules();
    const HighwayOutput out =
        generateHighways(buildInterchangeShowcaseScene(InterchangeKind::Diamond, rules, "HA"), rules, 6650ULL, 20);
    int tried = 0;
    for (const HighwayPieceInstance &p : out.pieces) {
        if (p.kind != PieceKind::Pier) continue;
        ++tried;
        const std::vector<int> down = collapseWithPier(out, p.index);
        CHECK(std::find(down.begin(), down.end(), p.index) != down.end());
        CHECK(down.size() > 1U);
        for (const int i : down) {
            const HighwayPieceInstance &q = out.pieces[static_cast<std::size_t>(i)];
            CHECK(q.routeId == p.routeId);
            CHECK(std::abs(q.chainageM - p.chainageM) <= 48.0);
        }
    }
    CHECK(tried > 5);
    CHECK(collapseWithPier(out, -1).empty());
}

TEST_CASE("Night markets are rows of stalls, not lone tables") {
    const HighwayRules rules = hwGenLoadTestRules();
    const HighwayOutput out =
        generateHighways(buildInterchangeShowcaseScene(InterchangeKind::Diamond, rules, "HA"), rules, 6650ULL, 20);
    int stalls = 0;
    for (const HighwayPropInstance &p : out.props) {
        if (p.bayKind == "NightMarket" &&
            (p.propId == "UR_Counter" || p.propId == "CT_P_NoodleBar" || p.propId == "CT_P_FoodCart")) {
            ++stalls;
        }
    }
    REQUIRE(out.stats.underDeckMarketBays > 0);
    CHECK(stalls >= out.stats.underDeckMarketBays * 6);
}
