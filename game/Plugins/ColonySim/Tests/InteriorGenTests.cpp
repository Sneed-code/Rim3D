// Tests of the generator alone; how the game uses it is in ProcgenMapTests.cpp.
#include "ProcgenTestUtil.h"

#include <doctest.h>

#include "ColonySim/InteriorGen.h"

#include <array>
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
        const bool ok = db.loadFromFiles(COLONY_DATA_DIR "/defs/Rules/InteriorRules.json", COLONY_DATA_DIR "/../tools/procgen/interiors/data/interior_textures.json");
        CHECK_MESSAGE(ok, db.error.c_str());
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
                    // Light chairs are Standable like RimWorld's: nothing else goes on the cell, but people walk past.
                    const bool chair = p.propId == "DiningChair" || p.propId == "Stool" || p.propId == "BarStool";
                    blocked[static_cast<size_t>(cy * lg.width + cx)] = chair ? 2 : 1;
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
    if (blocked[static_cast<size_t>(lg.entryY * w + lg.entryX)] == 1) return vis;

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
            if (vis[idx] || blocked[idx] == 1) continue;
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
    CHECK(plan.valid);
    CHECK(!plan.rooms.empty());
    CHECK(!plan.levels.empty());

    const float storeyH = db.rules["grid"].value("storeyHeightM", 3.0f);
    const int dx4[4] = {1, -1, 0, 0};
    const int dy4[4] = {0, 0, 1, -1};

    for (size_t li = 0; li < plan.levels.size(); ++li) {
        const LevelGrid& lg = plan.levels[li];
        const int lv = lg.level;
        const int w = lg.width;
        const int d = lg.depth;
        CHECK(lg.entryX >= 0);
        CHECK(lg.entryY >= 0);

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
                        CHECK(cx >= 0);
                        CHECK(cy >= 0);
                        CHECK(cx < w);
                        CHECK(cy < d);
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
                    CHECK(p.interactX >= 0);
                    CHECK(p.interactY >= 0);
                    CHECK(p.interactX < w);
                    CHECK(p.interactY < d);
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
                CHECK(p.supportPieceId >= 0);
                CHECK(p.supportPieceId < static_cast<int>(plan.pieces.size()));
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

TEST_CASE("Interiors: Determinism: identical seed produces byte-identical JSON") {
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
    PROCGEN_REQUIRE(a.valid);
    PROCGEN_REQUIRE(b.valid);
    CHECK(toJsonString(a, db) == toJsonString(b, db));
}

TEST_CASE("Interiors: All 20 building types satisfy reachability, clearance, support, and ID invariants") {
    const RuleDatabase& db = interiorGenTestDb();
    std::vector<std::string> allTypes;
    for (auto it = db.rules["buildingTypes"].begin(); it != db.rules["buildingTypes"].end(); ++it) {
        allTypes.push_back(it.key());
    }
    PROCGEN_REQUIRE(allTypes.size() == 20);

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

TEST_CASE("Interiors: Wealth, state, era, and faction variants affect stats, filth, stock, and TC_18 usage") {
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

TEST_CASE("Interiors: Non-rectangular L-shaped cellMask footprint fills cleanly with full reachability") {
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

TEST_CASE("Interiors: Texture variety: no single scan exceeds 25% share across a large multi-building area") {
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
    PROCGEN_REQUIRE(totalRooms > 200);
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

TEST_CASE("Interiors: Thalassa astra_tcr plot integration: fills real plots from thalassa.json") {
    const RuleDatabase& db = interiorGenTestDb();
    const std::string thPath = COLONY_DATA_DIR "/../tools/citygen/astra_design/data/cities/thalassa.json";
    std::ifstream ifs(thPath);
    PROCGEN_REQUIRE_MESSAGE(ifs.is_open(), "Could not open Thalassa layout JSON");
    const Json th = Json::parse(ifs, nullptr, false);
    PROCGEN_REQUIRE(!th.is_discarded());
    PROCGEN_REQUIRE(th.contains("plots"));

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
    PROCGEN_REQUIRE(plotIds.size() >= 10);

    for (const std::string& pid : plotIds) {
        FootprintSpec sp{};
        PROCGEN_REQUIRE(footprintFromThalassaPlot(db, pid, th["plots"][pid], 2026ULL, sp));
        const InteriorPlan pl = generateInterior(db, sp);
        interiorGenValidatePlanInvariants(db, pl);
    }
    std::printf("Thalassa integration: filled and verified %zu distinct real plots cleanly.\n", plotIds.size());
}

TEST_CASE("Interiors: Performance budget: 200 buildings generated well within budget") {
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
        PROCGEN_REQUIRE(pl.valid);
        totalRooms += static_cast<int>(pl.rooms.size());
        totalPieces += static_cast<int>(pl.pieces.size());
    }
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    std::printf("Performance budget: 200 buildings -> %.2f ms total (%.3f ms/building), %d rooms, %d piece instances (avg %.1f/bldg)\n",
                ms, ms / 200.0, totalRooms, totalPieces, static_cast<double>(totalPieces) / 200.0);
    CHECK(ms < 5000.0);
}

TEST_CASE("Interiors: Homes follow a real plan: day rooms at the street, bedrooms at the back, one wet corner") {
    const RuleDatabase& db = interiorGenTestDb();
    std::set<std::string> shapes;
    int halls = 0;
    for (uint64_t s = 1; s <= 60; ++s) {
        FootprintSpec sp{};
        sp.seed = s;
        sp.width = 13 + static_cast<int>(s % 6);
        sp.depth = 12 + static_cast<int>(s % 4);
        const InteriorPlan pl = generateInterior(db, sp);
        interiorGenValidatePlanInvariants(db, pl);
        float dayY = 0.0f, nightY = 0.0f, kitchenX = -1.0f, bathX = -1.0f;
        int days = 0, nights = 0, day = 0, bath = 0;
        std::string shape;
        for (const RoomRecord& r : pl.rooms) {
            const float cy = static_cast<float>(r.minY + r.maxY) * 0.5f;
            const float cx = static_cast<float>(r.minX + r.maxX) * 0.5f;
            shape += r.roomType + std::to_string(r.minX) + "," + std::to_string(r.minY) + ";";
            if (r.roomType == "living" || r.roomType == "living_dining") day = std::max(day, r.cellCount);
            if (r.roomType == "living" || r.roomType == "living_dining" || r.roomType == "kitchen") {
                dayY += cy;
                ++days;
            }
            if (r.roomType == "bedroom" || r.roomType == "master_bedroom") {
                nightY += cy;
                ++nights;
                CHECK(r.cellCount >= 9);
                CHECK(r.doorIndices.size() == 1);  // nobody walks through a bedroom
            }
            if (r.roomType == "corridor") ++halls;
            if (r.roomType == "kitchen") kitchenX = cx;
            if (r.roomType == "bathroom") {
                bathX = cx;
                bath = r.cellCount;
            }
        }
        shapes.insert(shape);
        PROCGEN_REQUIRE(days > 0);
        PROCGEN_REQUIRE(nights > 0);
        CHECK(dayY / static_cast<float>(days) < nightY / static_cast<float>(nights));
        CHECK(std::fabs(kitchenX - bathX) <= 2.0f);  // shared plumbing wall
        CHECK(bath <= 15);
        CHECK(day > bath);
    }
    CHECK(halls == 60);
    std::printf("Homes: %zu different plans in 60\n", shapes.size());
    CHECK(shapes.size() >= 35);
}

TEST_CASE("Interiors: Kitchens and baths carry every fixture, and the mirror hangs over the basin") {
    const RuleDatabase& db = interiorGenTestDb();
    int kitchens = 0, fullKitchens = 0, baths = 0, fullBaths = 0, mirrors = 0, mirrorsRight = 0, bonded = 0;
    for (uint64_t s = 1; s <= 60; ++s) {
        FootprintSpec sp{};
        sp.seed = s * 11;
        sp.state = BuildingState::Tidy;
        const InteriorPlan pl = generateInterior(db, sp);
        for (const RoomRecord& r : pl.rooms) {
            std::map<std::string, std::vector<const PlacedPiece*>> by;
            for (const PlacedPiece& p : pl.pieces) {
                if (p.roomId == r.id) by[p.propId].push_back(&p);
            }
            if (r.roomType == "kitchen") {
                ++kitchens;
                const bool stove = by.count("ElectricStove") + by.count("FueledStove") > 0;
                if (stove && by.count("FT_P_Sink") && by.count("FT_P_Fridge") && by.count("KitchenCounter")) ++fullKitchens;
                for (const PlacedPiece* c : by["KitchenCounter"]) {
                    bool touch = false;
                    for (const PlacedPiece& q : pl.pieces) {
                        if (q.roomId != r.id || q.id == c->id || q.mount != MountMode::Floor) continue;
                        const int gx = std::max(q.cellX - (c->cellX + c->footprintW), c->cellX - (q.cellX + q.footprintW));
                        const int gy = std::max(q.cellY - (c->cellY + c->footprintD), c->cellY - (q.cellY + q.footprintD));
                        touch = touch || (gx <= 0 && gy <= 0);
                    }
                    if (touch) {
                        ++bonded;
                        break;
                    }
                }
            }
            if (r.roomType == "bathroom") {
                ++baths;
                if (by.count("FT_P_Toilet") && by.count("FT_P_Shower") && by.count("FT_P_Basin")) ++fullBaths;
                for (const PlacedPiece* m : by["WallMirror"]) {
                    ++mirrors;
                    for (const PlacedPiece* b : by["FT_P_Basin"]) {
                        if (b->cellX == m->cellX && b->cellY == m->cellY) ++mirrorsRight;
                    }
                }
            }
        }
    }
    std::printf("Fixtures: %d/%d full kitchens, %d with a joined worktop, %d/%d full baths, %d/%d mirrors over basins\n",
                fullKitchens, kitchens, bonded, fullBaths, baths, mirrorsRight, mirrors);
    CHECK(fullKitchens * 100 >= kitchens * 95);
    CHECK(bonded * 100 >= kitchens * 90);
    CHECK(fullBaths * 100 >= baths * 95);
    CHECK(mirrorsRight == mirrors);
}

TEST_CASE("Interiors: States read at a glance") {
    const RuleDatabase& db = interiorGenTestDb();
    const auto count = [&](BuildingState st) {
        std::array<int, 4> n{};  // toppled, ransacked, plants, lit lamps
        for (uint64_t s = 1; s <= 20; ++s) {
            FootprintSpec sp{};
            sp.seed = s;
            sp.state = st;
            const InteriorPlan pl = generateInterior(db, sp);
            interiorGenValidatePlanInvariants(db, pl);
            for (const PlacedPiece& p : pl.pieces) {
                n[0] += p.toppled;
                n[1] += p.ransacked;
                n[2] += db.props["props"][p.propId]["category"] == "overgrowth";
                if (p.ransacked) CHECK(p.storedItems.empty());
            }
            for (const LightPoint& l : pl.lights) n[3] += l.lit;
        }
        return n;
    };
    const auto tidy = count(BuildingState::Tidy);
    const auto gone = count(BuildingState::Abandoned);
    const auto loot = count(BuildingState::Looted);
    CHECK(tidy[0] + tidy[1] + tidy[2] == 0);
    CHECK(tidy[3] > 100);
    CHECK(loot[0] > 20);
    CHECK(loot[1] > 40);
    CHECK(gone[2] > 100);
    CHECK(gone[3] == 0);
}

TEST_CASE("Interiors: Every room has light points inside it with a sane colour and output") {
    const RuleDatabase& db = interiorGenTestDb();
    for (auto it = db.rules["buildingTypes"].begin(); it != db.rules["buildingTypes"].end(); ++it) {
        FootprintSpec sp{};
        sp.seed = 5;
        sp.buildingType = it.key();
        const InteriorPlan pl = generateInterior(db, sp);
        std::set<int> lit;
        for (const LightPoint& l : pl.lights) {
            const RoomRecord& r = pl.rooms[static_cast<size_t>(l.roomId)];
            CHECK(l.position.x > static_cast<float>(r.minX));
            CHECK(l.position.x < static_cast<float>(r.maxX + 1));
            CHECK(l.position.z > static_cast<float>(l.level) * 3.0f);
            CHECK(l.position.z < static_cast<float>(l.level + 1) * 3.0f);
            CHECK(l.kelvin >= 1500);
            CHECK(l.kelvin <= 7000);
            CHECK(l.lumens >= 100.0f);
            lit.insert(l.roomId);
        }
        CHECK(lit.size() == pl.rooms.size());
    }
}

TEST_CASE("Interiors: Ruin damage opens breaches, clears furniture around them and brings rubble in") {
    const RuleDatabase& db = interiorGenTestDb();
    FootprintSpec sp{};
    sp.seed = 21;
    sp.width = 16;
    sp.depth = 12;
    sp.state = BuildingState::Abandoned;
    const InteriorPlan whole = generateInterior(db, sp);
    sp.wallDamage.assign(16 * 12, 0);
    sp.roofOpen.assign(16 * 12, 0);
    for (int y = 0; y < 5; ++y) {
        for (int x = 0; x < 6; ++x) {
            sp.wallDamage[static_cast<size_t>(y * 16 + x)] = 220;
            sp.roofOpen[static_cast<size_t>(y * 16 + x)] = 1;
        }
    }
    const InteriorPlan hurt = generateInterior(db, sp);
    int breaches = 0, near0 = 0, near1 = 0, rubble = 0;
    for (CellKind c : hurt.levels[0].cells) breaches += c == CellKind::Breach;
    CHECK(breaches >= 8);
    const auto solid = [](const PlacedPiece& p) { return p.category != "ruin_clutter" && p.cellX < 6 && p.cellY < 5; };
    for (const PlacedPiece& p : whole.pieces) near0 += solid(p);
    for (const PlacedPiece& p : hurt.pieces) {
        near1 += solid(p);
        rubble += p.propId == "Clutter_Rubble" && p.cellX < 6 && p.cellY < 5;
        CHECK_FALSE((p.mount == MountMode::Ceiling && p.cellX < 6 && p.cellY < 5));
    }
    CHECK(near1 < near0);
    CHECK(rubble >= 3);
    float open = 0.0f;
    for (const RoomRecord& r : hurt.rooms) open = std::max(open, r.openToSky);
    CHECK(open > 0.3f);
}

TEST_CASE("Interiors: Setback towers use their own mask per level; landmarks split into joined wings") {
    const RuleDatabase& db = interiorGenTestDb();
    FootprintSpec sp{};
    sp.seed = 9;
    sp.buildingType = "office";
    sp.width = 18;
    sp.depth = 14;
    sp.storeys = 2;
    sp.levelMasks.resize(2);
    sp.levelMasks[1].assign(18 * 14, 0);
    for (int y = 0; y < 14; ++y) {
        for (int x = 0; x < 12; ++x) sp.levelMasks[1][static_cast<size_t>(y * 18 + x)] = 1;
    }
    const InteriorPlan pl = generateInterior(db, sp);
    interiorGenValidatePlanInvariants(db, pl);
    for (const PlacedPiece& p : pl.pieces) CHECK_FALSE((p.level == 1 && p.cellX >= 11));

    FootprintSpec big{};
    big.seed = 4;
    big.plotId = "palace";
    big.buildingType = "palace_court";
    big.width = 61;
    big.depth = 33;
    const std::vector<WingSpec> wings = splitIntoWings(big, 24, 18);
    PROCGEN_REQUIRE(wings.size() == 6);
    std::set<uint64_t> seeds;
    int farX = 0, farY = 0;
    for (const WingSpec& w : wings) {
        CHECK(w.spec.width <= 24);
        CHECK(w.spec.depth <= 18);
        farX = std::max(farX, w.offsetX + w.spec.width);
        farY = std::max(farY, w.offsetY + w.spec.depth);
        seeds.insert(w.spec.seed);
        interiorGenValidatePlanInvariants(db, generateInterior(db, w.spec));
    }
    CHECK(farX == 61);
    CHECK(farY == 33);
    CHECK(seeds.size() == 6);
}

TEST_CASE("Interiors: Dining tables get a set of chairs, not a single one") {
    const RuleDatabase& db = interiorGenTestDb();
    int tables = 0;
    int chairs = 0;
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        FootprintSpec spec;
        spec.buildingType = "family_house";
        spec.width = 17;
        spec.depth = 13;
        spec.seed = seed;
        const InteriorPlan plan = generateInterior(db, spec);
        for (const PlacedPiece& p : plan.pieces) {
            if (p.tag == "dining_table") ++tables;
            if (p.propId == "DiningChair") ++chairs;
        }
    }
    PROCGEN_REQUIRE(tables > 0);
    CHECK(chairs >= tables * 3);
}
