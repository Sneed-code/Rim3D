#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#define DOCTEST_CONFIG_NO_EXCEPTIONS_BUT_WITH_ALL_ASSERTS
#include "doctest.h"

#include "InteriorGen.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <queue>
#include <set>
#include <string>
#include <vector>

namespace {

using namespace colony::interiors;

const RuleDatabase& interiorGenTestDb() {
    static RuleDatabase db;
    if (!db.loaded) {
        const bool ok = db.loadFromDirectory("../data");
        REQUIRE_MESSAGE(ok, db.error.c_str());
    }
    return db;
}

std::vector<uint8_t> interiorGenTestBuildBlocked(const InteriorPlan& plan, int level) {
    const LevelGrid& lg = plan.levels[static_cast<size_t>(level)];
    std::vector<uint8_t> blocked(static_cast<size_t>(lg.width * lg.depth), 0);
    for (const PlacedPiece& p : plan.pieces) {
        if (p.level != level) continue;
        if (p.mount != MountMode::Floor) continue;
        if (p.category == "ruin_clutter" || p.category == "access") continue;
        for (int dy = 0; dy < p.footprintD; ++dy) {
            for (int dx = 0; dx < p.footprintW; ++dx) {
                const int cx = p.cellX + dx;
                const int cy = p.cellY + dy;
                if (cx >= 0 && cy >= 0 && cx < lg.width && cy < lg.depth) {
                    blocked[static_cast<size_t>(cy * lg.width + cx)] = 1;
                }
            }
        }
    }
    return blocked;
}

std::vector<uint8_t> interiorGenTestReachableFromEntry(const InteriorPlan& plan, int level,
                                                        const std::vector<uint8_t>& blocked) {
    const LevelGrid& lg = plan.levels[static_cast<size_t>(level)];
    const int w = lg.width;
    const int d = lg.depth;
    std::vector<uint8_t> vis(static_cast<size_t>(w * d), 0);
    if (lg.entryX < 0 || lg.entryY < 0) return vis;
    if (blocked[static_cast<size_t>(lg.entryY * w + lg.entryX)]) return vis;

    std::queue<std::pair<int, int>> q;
    q.push({lg.entryX, lg.entryY});
    vis[static_cast<size_t>(lg.entryY * w + lg.entryX)] = 1;

    const int dx4[4] = {1, -1, 0, 0};
    const int dy4[4] = {0, 0, 1, -1};
    while (!q.empty()) {
        const auto [cx, cy] = q.front();
        q.pop();
        for (int k = 0; k < 4; ++k) {
            const int nx = cx + dx4[k];
            const int ny = cy + dy4[k];
            if (nx < 0 || ny < 0 || nx >= w || ny >= d) continue;
            const size_t idx = static_cast<size_t>(ny * w + nx);
            if (vis[idx] || blocked[idx]) continue;
            const CellKind ck = lg.cells[idx];
            if (ck == CellKind::Floor || ck == CellKind::Door || ck == CellKind::Stair) {
                vis[idx] = 1;
                q.push({nx, ny});
            }
        }
    }
    return vis;
}

void interiorGenValidatePlanInvariants(const RuleDatabase& db, const InteriorPlan& plan) {
    REQUIRE(plan.valid);
    REQUIRE(!plan.rooms.empty());
    REQUIRE(!plan.levels.empty());

    const float storeyH = db.rules["grid"].value("storeyHeightM", 3.0f);
    const int dx4[4] = {1, -1, 0, 0};
    const int dy4[4] = {0, 0, 1, -1};

    for (size_t li = 0; li < plan.levels.size(); ++li) {
        const LevelGrid& lg = plan.levels[li];
        const int lv = lg.level;
        const int w = lg.width;
        const int d = lg.depth;
        REQUIRE(lg.entryX >= 0);
        REQUIRE(lg.entryY >= 0);

        const std::vector<uint8_t> blocked = interiorGenTestBuildBlocked(plan, lv);
        const std::vector<uint8_t> vis = interiorGenTestReachableFromEntry(plan, lv, blocked);

        // 1. Every room on this level must be reachable from the level entrance.
        for (const RoomRecord& r : plan.rooms) {
            if (r.level != lv) continue;
            bool roomReached = false;
            for (int y = r.minY; y <= r.maxY && !roomReached; ++y) {
                for (int x = r.minX; x <= r.maxX; ++x) {
                    const size_t idx = static_cast<size_t>(y * w + x);
                    if (lg.roomIds[idx] == r.id && vis[idx]) {
                        roomReached = true;
                        break;
                    }
                }
            }
            CHECK_MESSAGE(roomReached, "Unreachable room " << r.roomType << " in " << plan.spec.buildingType);

            // Texture IDs must exist in interior_textures.json!
            CHECK(db.textures["variantGroups"].contains(r.floorSurface.groupId));
            CHECK(db.textures["layers"].contains(r.floorSurface.primaryLayerId));
            CHECK(db.textures["layers"].contains(r.floorSurface.secondaryLayerId));
            CHECK(db.textures["variantGroups"].contains(r.wallSurface.groupId));
            CHECK(db.textures["layers"].contains(r.wallSurface.primaryLayerId));
            CHECK(db.textures["layers"].contains(r.wallSurface.secondaryLayerId));
        }

        // 2. No door may be blocked on any walkable side.
        for (const OpeningRecord& op : plan.openings) {
            if (op.level != lv || op.isWindow) continue;
            for (int k = 0; k < 4; ++k) {
                const int nx = op.x + dx4[k];
                const int ny = op.y + dy4[k];
                if (nx < 0 || ny < 0 || nx >= w || ny >= d) continue;
                const size_t idx = static_cast<size_t>(ny * w + nx);
                if (lg.cells[idx] == CellKind::Floor) {
                    CHECK_MESSAGE(blocked[idx] == 0,
                                  "Door blocked at (" << op.x << "," << op.y << ") side (" << nx << "," << ny << ")");
                }
            }
        }

        // 3. No solid floor furniture overlaps; every piece inside its room; every piece supported;
        //    every interaction spot free & reachable!
        std::vector<int> occOwner(static_cast<size_t>(w * d), -1);
        for (const PlacedPiece& p : plan.pieces) {
            if (p.level != lv) continue;
            CHECK(db.props["props"].contains(p.propId));
            CHECK(p.roomId >= 0);
            CHECK(p.roomId < static_cast<int>(plan.rooms.size()));

            if (p.mount == MountMode::Floor) {
                CHECK(std::fabs(p.position.z - static_cast<float>(lv) * storeyH) < 0.01f);
                const bool checksOverlap = (p.category != "ruin_clutter");
                for (int dy = 0; dy < p.footprintD; ++dy) {
                    for (int dx = 0; dx < p.footprintW; ++dx) {
                        const int cx = p.cellX + dx;
                        const int cy = p.cellY + dy;
                        REQUIRE(cx >= 0);
                        REQUIRE(cy >= 0);
                        REQUIRE(cx < w);
                        REQUIRE(cy < d);
                        const size_t idx = static_cast<size_t>(cy * w + cx);
                        CHECK_MESSAGE(lg.roomIds[idx] == p.roomId,
                                      "Piece " << p.propId << " outside room " << p.roomId);
                        if (checksOverlap) {
                            CHECK_MESSAGE(occOwner[idx] == -1,
                                          "Overlap at (" << cx << "," << cy << ") between " << occOwner[idx] << " and " << p.id);
                            occOwner[idx] = p.id;
                        }
                    }
                }
                if (p.hasInteract) {
                    REQUIRE(p.interactX >= 0);
                    REQUIRE(p.interactY >= 0);
                    REQUIRE(p.interactX < w);
                    REQUIRE(p.interactY < d);
                    const size_t iidx = static_cast<size_t>(p.interactY * w + p.interactX);
                    CHECK_MESSAGE(lg.roomIds[iidx] == p.roomId,
                                  "Interaction spot outside room for " << p.propId);
                    CHECK_MESSAGE(blocked[iidx] == 0,
                                  "Interaction spot blocked for " << p.propId);
                    CHECK_MESSAGE(vis[iidx] == 1,
                                  "Interaction spot unreachable for " << p.propId << " in " << plan.spec.buildingType);
                }
                if (p.category == "seating") {
                    bool adjFree = false;
                    for (int dy = 0; dy < p.footprintD && !adjFree; ++dy) {
                        for (int dx = 0; dx < p.footprintW && !adjFree; ++dx) {
                            for (int k = 0; k < 4; ++k) {
                                const int ax = p.cellX + dx + dx4[k];
                                const int ay = p.cellY + dy + dy4[k];
                                if (ax >= 0 && ay >= 0 && ax < w && ay < d &&
                                    vis[static_cast<size_t>(ay * w + ax)] == 1) {
                                    adjFree = true;
                                    break;
                                }
                            }
                        }
                    }
                    CHECK_MESSAGE(adjFree, "Chair/seating unreachable: " << p.propId);
                }
            } else if (p.mount == MountMode::Rug) {
                CHECK(std::fabs(p.position.z - (static_cast<float>(lv) * storeyH + 0.005f)) < 0.01f);
                for (int dy = 0; dy < p.footprintD; ++dy) {
                    for (int dx = 0; dx < p.footprintW; ++dx) {
                        const size_t idx = static_cast<size_t>((p.cellY + dy) * w + (p.cellX + dx));
                        CHECK(lg.roomIds[idx] == p.roomId);
                    }
                }
            } else if (p.mount == MountMode::Ceiling) {
                const float expectedZ = static_cast<float>(lv + 1) * storeyH - p.sizeM.z;
                CHECK(std::fabs(p.position.z - expectedZ) < 0.02f);
                CHECK(lg.roomIds[static_cast<size_t>(p.cellY * w + p.cellX)] == p.roomId);
            } else if (p.mount == MountMode::Wall) {
                CHECK(p.position.z >= static_cast<float>(lv) * storeyH + 0.2f);
                CHECK(p.position.z <= static_cast<float>(lv + 1) * storeyH);
                CHECK(lg.roomIds[static_cast<size_t>(p.cellY * w + p.cellX)] == p.roomId);
            } else if (p.mount == MountMode::Tabletop) {
                REQUIRE(p.supportPieceId >= 0);
                REQUIRE(p.supportPieceId < static_cast<int>(plan.pieces.size()));
                const PlacedPiece& host = plan.pieces[static_cast<size_t>(p.supportPieceId)];
                CHECK(host.level == p.level);
                CHECK(host.roomId == p.roomId);
                CHECK(p.position.z > host.position.z + 0.30f);
                CHECK(std::fabs(p.position.x - host.position.x) <= host.sizeM.x * 0.55f);
                CHECK(std::fabs(p.position.y - host.position.y) <= host.sizeM.y * 0.55f);
            }

            for (const StoredStack& ss : p.storedItems) {
                CHECK(db.props["storedItems"].contains(ss.itemDefName));
                CHECK(ss.count > 0);
            }
        }
    }

    for (const WearDecalRecord& wd : plan.wearDecals) {
        CHECK(db.textures["wearDecals"].contains(wd.decalId));
    }
}

}  // namespace

TEST_CASE("Determinism: identical seed produces byte-identical JSON") {
    const RuleDatabase& db = interiorGenTestDb();
    FootprintSpec spec{};
    spec.seed = 123456789ULL;
    spec.buildingType = "clinic";
    spec.width = 18;
    spec.depth = 14;
    spec.storeys = 2;
    spec.wealth = WealthTier::Rich;
    spec.era = EraKind::Concord;
    spec.state = BuildingState::Tidy;
    spec.faction = FactionStyle::Concord;

    const InteriorPlan a = generateInterior(db, spec);
    const InteriorPlan b = generateInterior(db, spec);
    REQUIRE(a.valid);
    REQUIRE(b.valid);
    CHECK(toJsonString(a, db) == toJsonString(b, db));
}

TEST_CASE("All 20 building types satisfy reachability, clearance, support, and ID invariants") {
    const RuleDatabase& db = interiorGenTestDb();
    std::vector<std::string> allTypes;
    for (auto it = db.rules["buildingTypes"].begin(); it != db.rules["buildingTypes"].end(); ++it) {
        allTypes.push_back(it.key());
    }
    REQUIRE(allTypes.size() == 20);

    std::printf("\n=== Counts per building type ===\n");
    for (size_t i = 0; i < allTypes.size(); ++i) {
        const std::string& bt = allTypes[i];
        const Json& btJson = db.rules["buildingTypes"][bt];
        FootprintSpec spec{};
        spec.seed = 1000ULL + i * 73ULL;
        spec.buildingType = bt;
        spec.width = btJson.value("defaultW", 14);
        spec.depth = btJson.value("defaultD", 12);
        spec.storeys = btJson.value("defaultStoreys", 1);
        spec.wealth = WealthTier::Middle;
        spec.era = EraKind::Reach;
        spec.state = BuildingState::LivedIn;

        const InteriorPlan plan = generateInterior(db, spec);
        interiorGenValidatePlanInvariants(db, plan);

        int stored = 0;
        int lights = 0;
        for (const PlacedPiece& p : plan.pieces) {
            stored += static_cast<int>(p.storedItems.size());
            if (p.category == "lighting") ++lights;
        }
        CHECK(lights >= static_cast<int>(plan.rooms.size()));
        std::printf("  %-16s %2dx%2dx%d  rooms=%2zu  openings=%2zu  pieces=%3zu  stored=%2d\n",
                    bt.c_str(), spec.width, spec.depth, spec.storeys,
                    plan.rooms.size(), plan.openings.size(), plan.pieces.size(), stored);
    }
}

TEST_CASE("Wealth, state, era, and faction variants affect stats, filth, stock, and TC_18 usage") {
    const RuleDatabase& db = interiorGenTestDb();

    auto avgImp = [](const InteriorPlan& p) {
        float sum = 0.0f;
        for (const RoomRecord& r : p.rooms) sum += r.stats.impressiveness;
        return p.rooms.empty() ? 0.0f : sum / static_cast<float>(p.rooms.size());
    };
    auto totalStock = [](const InteriorPlan& p) {
        int n = 0;
        for (const PlacedPiece& pc : p.pieces) n += static_cast<int>(pc.storedItems.size());
        return n;
    };

    FootprintSpec poorSpec{};
    poorSpec.seed = 77;
    poorSpec.buildingType = "family_house";
    poorSpec.wealth = WealthTier::Poor;
    poorSpec.state = BuildingState::Tidy;

    FootprintSpec richSpec = poorSpec;
    richSpec.wealth = WealthTier::Rich;
    richSpec.era = EraKind::Concord;
    richSpec.faction = FactionStyle::Concord;

    const InteriorPlan poorPlan = generateInterior(db, poorSpec);
    const InteriorPlan richPlan = generateInterior(db, richSpec);
    interiorGenValidatePlanInvariants(db, poorPlan);
    interiorGenValidatePlanInvariants(db, richPlan);
    CHECK(avgImp(richPlan) > avgImp(poorPlan));

    // Tidy vs Looted (feeds ruins!)
    FootprintSpec tidyShop{};
    tidyShop.seed = 88;
    tidyShop.buildingType = "shop_general";
    tidyShop.wealth = WealthTier::Middle;
    tidyShop.state = BuildingState::Tidy;

    FootprintSpec lootedShop = tidyShop;
    lootedShop.state = BuildingState::Looted;

    const InteriorPlan tidyPlan = generateInterior(db, tidyShop);
    const InteriorPlan lootedPlan = generateInterior(db, lootedShop);
    interiorGenValidatePlanInvariants(db, tidyPlan);
    interiorGenValidatePlanInvariants(db, lootedPlan);
    CHECK(lootedPlan.filth.size() > tidyPlan.filth.size());
    CHECK(totalStock(lootedPlan) < totalStock(tidyPlan));

    // Verify all 6 TC_18 pieces appear in their respective building types
    std::set<std::string> seenTC18;
    const std::vector<std::pair<std::string, WealthTier>> tcTypes = {
        {"clinic", WealthTier::Rich},
        {"police_post", WealthTier::Middle},
        {"palace_court", WealthTier::Rich},
        {"office", WealthTier::Middle}
    };
    for (const auto& [bt, wt] : tcTypes) {
        FootprintSpec sp{};
        sp.seed = 303;
        sp.buildingType = bt;
        sp.width = 22;
        sp.depth = 16;
        sp.wealth = wt;
        sp.state = BuildingState::Tidy;
        const InteriorPlan pl = generateInterior(db, sp);
        interiorGenValidatePlanInvariants(db, pl);
        for (const PlacedPiece& pc : pl.pieces) {
            if (pc.propId.rfind("TC_", 0) == 0) {
                seenTC18.insert(pc.propId);
            }
        }
    }
    CHECK(seenTC18.count("TC_Exam") == 1);
    CHECK(seenTC18.count("TC_Dispensary") == 1);
    CHECK(seenTC18.count("TC_Evidence") == 1);
    CHECK(seenTC18.count("TC_ArmRack") == 1);
    CHECK(seenTC18.count("TC_Archive") == 1);
    CHECK(seenTC18.count("TC_BenchSeat") == 1);
}

TEST_CASE("Non-rectangular L-shaped cellMask footprint fills cleanly with full reachability") {
    const RuleDatabase& db = interiorGenTestDb();
    FootprintSpec spec{};
    spec.seed = 909;
    spec.buildingType = "family_house";
    spec.width = 16;
    spec.depth = 14;
    spec.storeys = 1;
    spec.cellMask.assign(static_cast<size_t>(spec.width * spec.depth), 1);
    // Cut out top-right 6x5 notch (L-shaped villa)
    for (int y = 9; y < 14; ++y) {
        for (int x = 10; x < 16; ++x) {
            spec.cellMask[static_cast<size_t>(y * spec.width + x)] = 0;
        }
    }
    const InteriorPlan plan = generateInterior(db, spec);
    interiorGenValidatePlanInvariants(db, plan);
    // Ensure zero pieces or floors exist inside the cutout notch!
    for (const PlacedPiece& p : plan.pieces) {
        CHECK(!(p.cellX >= 10 && p.cellY >= 9));
    }
}

TEST_CASE("Texture variety: no single scan exceeds 25% share across a large multi-building area") {
    const RuleDatabase& db = interiorGenTestDb();
    std::map<std::string, int> floorCounts;
    std::map<std::string, int> wallCounts;
    int totalRooms = 0;

    for (uint64_t s = 1; s <= 40; ++s) {
        FootprintSpec sp{};
        sp.seed = s * 97ULL;
        sp.buildingType = (s % 2 == 0) ? "hotel" : "family_house";
        sp.width = 18;
        sp.depth = 14;
        sp.storeys = 2;
        sp.wealth = WealthTier::Middle;
        const InteriorPlan pl = generateInterior(db, sp);
        for (const RoomRecord& r : pl.rooms) {
            ++floorCounts[r.floorSurface.primaryLayerId];
            ++wallCounts[r.wallSurface.primaryLayerId];
            ++totalRooms;
        }
    }
    REQUIRE(totalRooms > 200);
    int maxFloor = 0;
    for (const auto& kv : floorCounts) maxFloor = std::max(maxFloor, kv.second);
    int maxWall = 0;
    for (const auto& kv : wallCounts) maxWall = std::max(maxWall, kv.second);

    const double floorShare = static_cast<double>(maxFloor) / static_cast<double>(totalRooms);
    const double wallShare = static_cast<double>(maxWall) / static_cast<double>(totalRooms);
    std::printf("\nTexture variety (%d rooms): %zu floor scans (max share %.1f%%), %zu wall scans (max share %.1f%%)\n",
                totalRooms, floorCounts.size(), floorShare * 100.0, wallCounts.size(), wallShare * 100.0);
    CHECK(floorShare <= 0.25);
    CHECK(wallShare <= 0.25);
}

TEST_CASE("Thalassa astra_tcr plot integration: fills real plots from thalassa.json") {
    const RuleDatabase& db = interiorGenTestDb();
    const std::string thPath = "/work/neon3/_common/citygen_tcr/tools/citygen/astra_tcr/data/cities/thalassa.json";
    std::ifstream ifs(thPath);
    REQUIRE_MESSAGE(ifs.is_open(), "Could not open Thalassa layout JSON");
    const Json th = Json::parse(ifs, nullptr, false);
    REQUIRE(!th.is_discarded());
    REQUIRE(th.contains("plots"));

    // Pick 10 varied plots across landmarks and districts
    std::vector<std::string> plotIds;
    std::set<std::string> seenTypes;
    for (auto it = th["plots"].begin(); it != th["plots"].end(); ++it) {
        const std::string t = it.value().value("type", std::string(""));
        if (!t.empty() && db.rules["thalassaPlotMapping"].contains(t) && !seenTypes.count(t)) {
            seenTypes.insert(t);
            plotIds.push_back(it.key());
            if (plotIds.size() >= 12) break;
        }
    }
    REQUIRE(plotIds.size() >= 10);

    for (const std::string& pid : plotIds) {
        FootprintSpec sp{};
        REQUIRE(footprintFromThalassaPlot(db, pid, th["plots"][pid], 2026ULL, sp));
        const InteriorPlan pl = generateInterior(db, sp);
        interiorGenValidatePlanInvariants(db, pl);
    }
    std::printf("Thalassa integration: filled and verified %zu distinct real plots cleanly.\n", plotIds.size());
}

TEST_CASE("Performance budget: 200 buildings generated well within budget") {
    const RuleDatabase& db = interiorGenTestDb();
    std::vector<std::string> types;
    for (auto it = db.rules["buildingTypes"].begin(); it != db.rules["buildingTypes"].end(); ++it) {
        types.push_back(it.key());
    }

    int totalRooms = 0;
    int totalPieces = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 200; ++i) {
        FootprintSpec sp{};
        sp.seed = 50000ULL + static_cast<uint64_t>(i);
        sp.buildingType = types[static_cast<size_t>(i) % types.size()];
        sp.wealth = static_cast<WealthTier>(i % 3);
        sp.state = static_cast<BuildingState>(i % 4);
        const InteriorPlan pl = generateInterior(db, sp);
        REQUIRE(pl.valid);
        totalRooms += static_cast<int>(pl.rooms.size());
        totalPieces += static_cast<int>(pl.pieces.size());
    }
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    std::printf("Performance budget: 200 buildings -> %.2f ms total (%.3f ms/building), %d rooms, %d piece instances (avg %.1f/bldg)\n",
                ms, ms / 200.0, totalRooms, totalPieces, static_cast<double>(totalPieces) / 200.0);
    CHECK(ms < 5000.0);
}
