#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/Plants.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

const DefDatabase& outerTestDefs() {
    static std::unique_ptr<DefDatabase> db;
    if (db == nullptr) {
        db = std::make_unique<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
    }
    return *db;
}

const Map& outerTestMap() {
    static std::unique_ptr<Map> map;
    if (map == nullptr) {
        map = std::make_unique<Map>(MapSettings{256, 256, 42});
    }
    return *map;
}

// A land tile on world 42 with sea next to it, or -1.
int outerCoastTile(const World& world) {
    for (int i = 0; i < world.tileCount(); ++i) {
        const WorldTile& t = world.tile(i);
        if (t.water || t.biome == kNoBiome || world.tileY(i) < 10 || world.tileY(i) > world.height() - 10) {
            continue;
        }
        for (int dir = 0; dir < 8; dir += 2) {
            const int n = world.neighbour(i, dir);
            if (n >= 0 && world.tile(n).water) {
                return i;
            }
        }
    }
    return -1;
}

}  // namespace

TEST_CASE("the land outside the map meets the map's edge exactly") {
    const Map& map = outerTestMap();
    OuterLand land;
    land.setup(map, nullptr, nullptr, -1, 42);
    CHECK(land.ready());
    if (!(land.ready())) {
        return;
    }
    for (int y = 0; y < map.height(); y += 7) {
        const float drawn = map.groundHeight(0, y) + (map.terrain(0, y) == Terrain::Rock ? 4.0f : 0.0f);
        CHECK(std::fabs(land.at(-0.001, y).ground - drawn) < 0.05f);
        const float drawnE = map.groundHeight(map.width() - 1, y) + (map.terrain(map.width() - 1, y) == Terrain::Rock ? 4.0f : 0.0f);
        CHECK(std::fabs(land.at(map.width() + 0.001, y).ground - drawnE) < 0.05f);
    }
    // Right on the far sides' line it is that side's edge, not a corner's.
    for (int x = 0; x < map.width(); x += 9) {
        const float drawnS = map.groundHeight(x, map.height() - 1) + (map.terrain(x, map.height() - 1) == Terrain::Rock ? 4.0f : 0.0f);
        if (map.terrain(x, map.height() - 1) != Terrain::Water) {
            CHECK(std::fabs(land.at(x, map.height()).ground - drawnS) < 0.05f);
        }
    }
    // On the map it is the map's own ground.
    CHECK(land.at(10.5, 20.5).ground == doctest::Approx(map.groundHeight(10, 20) + (map.terrain(10, 20) == Terrain::Rock ? 4.0f : 0.0f)));
    CHECK(land.at(10.5, 20.5).outside == 0.0f);
    CHECK(land.at(-30.0, 10.0).outside == doctest::Approx(30.0f));
}

TEST_CASE("the land outside has no cliffs or seams, past the sides and past the corners") {
    const Map& map = outerTestMap();
    OuterLand land;
    land.setup(map, nullptr, nullptr, -1, 42);
    // Out from the middle of each side and from a corner, a metre at a time.
    const double starts[5][4] = {{-0.01, 128.0, -1.0, 0.0}, {256.01, 128.0, 1.0, 0.0}, {128.0, -0.01, 0.0, -1.0}, {128.0, 256.01, 0.0, 1.0},
                                 {-0.01, -0.01, -0.7071, -0.7071}};
    for (const auto& s : starts) {
        float prev = land.at(s[0], s[1]).ground;
        for (int step = 1; step < 3000; ++step) {
            const float h = land.at(s[0] + s[2] * step, s[1] + s[3] * step).ground;
            CHECK(std::fabs(h - prev) < 2.0f);
            prev = h;
        }
    }
    // Round a corner, across the line between the side's stretch and the corner's.
    float prev = land.at(-50.0, 40.0).ground;
    for (double y = 39.0; y > -60.0; y -= 1.0) {
        const float h = land.at(-50.0, y).ground;
        CHECK(std::fabs(h - prev) < 1.0f);
        prev = h;
    }
}

TEST_CASE("the land outside is the same every time, and the planet curves away") {
    const Map& map = outerTestMap();
    OuterLand a;
    OuterLand b;
    a.setup(map, nullptr, nullptr, -1, 7);
    b.setup(map, nullptr, nullptr, -1, 7);
    for (int i = 0; i < 50; ++i) {
        const double x = -5000.0 + i * 431.0;
        const double y = 9000.0 - i * 377.0;
        CHECK(a.at(x, y).ground == b.at(x, y).ground);
    }
    CHECK(a.curvatureDrop(100.0, 100.0) == 0.0);
    CHECK(a.curvatureDrop(-10000.0, 100.0) == doctest::Approx(10000.0 * 10000.0 / (2.0 * 6371000.0)));
    OuterLandSettings small;
    small.curvatureScale = 4.0;
    OuterLand c;
    c.setup(map, nullptr, nullptr, -1, 7, small);
    CHECK(c.curvatureDrop(-10000.0, 100.0) == doctest::Approx(4.0 * a.curvatureDrop(-10000.0, 100.0)));
    // Hills grow away from the map: the far land rolls more than the land next to it.
    double nearSpread = 0.0;
    double farSpread = 0.0;
    for (int i = 0; i < 200; ++i) {
        nearSpread += std::fabs(a.at(-100.0, i * 30.0).ground - a.plainHeight());
        farSpread += std::fabs(a.at(-8000.0, i * 300.0).ground - a.plainHeight());
    }
    CHECK(farSpread > nearSpread);
}

TEST_CASE("a coast tile's land has the sea beside it, toward the sea tile") {
    const World world = World::generate(outerTestDefs(), 42);
    const int tile = outerCoastTile(world);
    CHECK(tile >= 0);
    if (!(tile >= 0)) {
        return;
    }
    const Map& map = outerTestMap();
    OuterLand land;
    land.setup(map, nullptr, &world, tile, 42);
    CHECK(land.seaLevel() == land.seaLevel());
    if (!(land.seaLevel() == land.seaLevel())) {
        return;
    }
    CHECK(land.seaLevel() < land.plainHeight());
    // Find the sea direction and look along it for water at sea level.
    int seaDir = -1;
    for (int dir = 0; dir < 8 && seaDir < 0; dir += 2) {
        const int n = world.neighbour(tile, dir);
        if (n >= 0 && world.tile(n).water) {
            seaDir = dir;
        }
    }
    CHECK(seaDir >= 0);
    if (!(seaDir >= 0)) {
        return;
    }
    int wet = 0;
    for (int k = 1; k <= 40; ++k) {
        const double d = k * land.settings().tileSpanM * 0.05;
        const OuterLandPoint p = land.at(128.0 + World::kNeighbourDx[seaDir] * d, 128.0 + World::kNeighbourDy[seaDir] * d);
        if (p.hasWater() && p.waterLevel == land.seaLevel()) {
            ++wet;
            CHECK(p.ground < p.waterLevel);
            CHECK(p.trees == 0.0f);
        }
    }
    CHECK(wet > 5);
    // The map's own edge stays dry land at the map's height.
    const bool edgeDryOrMapWet = !land.at(-1.0, 128.0).hasWater() || map.waterSurface(CellPos{0, 128, 0}) == map.waterSurface(CellPos{0, 128, 0});
    CHECK(edgeDryOrMapWet);
}

TEST_CASE("a river leaving the map runs on past the edge") {
    // A map big enough to have a river (192 m or more), edge to edge.
    const Map map(MapSettings{512, 512, 42});
    OuterLand land;
    land.setup(map, nullptr, nullptr, -1, 42);
    int found = 0;
    int ran = 0;
    int flowing = 0;
    int farRan = 0;
    for (int u = 0; u < 512; u += 3) {
        const struct { int cx, cy; double ox, oy; } edges[4] = {{u, 0, u + 0.5, -15.0}, {511, u, 527.0, u + 0.5}, {u, 511, u + 0.5, 527.0}, {0, u, -15.0, u + 0.5}};
        for (const auto& e : edges) {
            const Terrain t = map.terrain(e.cx, e.cy);
            // A river (water that flows) runs on as a river, not as a short lake: still there 120 m out.
            float vx = 0.0f;
            float vy = 0.0f;
            map.flowAt(CellPos{e.cx, e.cy, 0}, vx, vy);
            if (vx != 0.0f || vy != 0.0f) {
                ++flowing;
                bool far = false;
                for (int k = -90; k <= 90 && !far; ++k) {
                    const bool alongX = e.cy == 0 || e.cy == 511;
                    const double out = e.cy == 0 || e.cx == 0 ? -120.0 : 632.0;
                    far = land.at(alongX ? e.ox + k : out, alongX ? out : e.oy + k).hasWater();
                }
                farRan += far ? 1 : 0;
                // And it is a river, not a wet film over its bed: somewhere across it, 60 m out, it is 0.8 m deep.
                float deepest = 0.0f;
                for (int k = -90; k <= 90; ++k) {
                    const bool alongX = e.cy == 0 || e.cy == 511;
                    const double out = e.cy == 0 || e.cx == 0 ? -60.0 : 572.0;
                    const OuterLandPoint p = land.at(alongX ? e.ox + k : out, alongX ? out : e.oy + k);
                    if (p.hasWater()) {
                        deepest = std::max(deepest, p.waterLevel - p.ground);
                    }
                }
                CHECK(deepest > 0.8f);
                // Its banks say where its water line is, for a coarse drawing.
                const bool alongX = e.cy == 0 || e.cy == 511;
                const OuterLandPoint bank = land.at(alongX ? e.ox : (e.cx == 0 ? -60.0 : 572.0), alongX ? (e.cy == 0 ? -60.0 : 572.0) : e.oy);
                CHECK(bank.shore < 200.0f);
            }
            if (t != Terrain::Water) {
                continue;
            }
            ++found;
            // Somewhere close to the line out from a deep water edge cell, there is water.
            bool wet = false;
            for (int k = -40; k <= 40 && !wet; k += 2) {
                const bool alongX = e.cy == 0 || e.cy == 511;
                wet = land.at(e.ox + (alongX ? k : 0), e.oy + (alongX ? 0 : k)).hasWater();
            }
            ran += wet ? 1 : 0;
            // Out along the river, dry ground right beside the water is not below its surface (no dry hollow, no lip).
            for (int k = 3; k <= 150; k += 7) {
                for (int a = -40; a <= 40; ++a) {
                    const bool alongX = e.cy == 0 || e.cy == 511;
                    const double out = e.cy == 0 || e.cx == 0 ? -k : k;
                    const double px = alongX ? e.ox + a : (e.cx == 0 ? 0.0 : 512.0) + out;
                    const double py = alongX ? (e.cy == 0 ? 0.0 : 512.0) + out : e.oy + a;
                    const OuterLandPoint dry = land.at(px, py);
                    const OuterLandPoint next = land.at(px + (alongX ? 1.0 : 0.0), py + (alongX ? 0.0 : 1.0));
                    if (!dry.hasWater() && next.hasWater()) {
                        CHECK(dry.ground > next.waterLevel - 0.2f);
                    }
                }
            }
        }
    }
    CHECK(found > 0);
    if (!(found > 0)) {
        return;
    }
    CHECK(ran == found);
    CHECK(flowing > 0);
    CHECK(farRan == flowing);
}

TEST_CASE("trees outside the map stand apart, by the same rule every time, as thick as the woods say") {
    const Map& map = outerTestMap();
    OuterLand land;
    land.setup(map, nullptr, nullptr, -1, 3);
    CHECK(!land.treeAt(10, 10));  // the map's own plants are the sim's
    std::vector<std::pair<int, int>> trees;
    for (int y = -300; y < -100; ++y) {
        for (int x = -300; x < 0; ++x) {
            uint32_t v1 = 0;
            uint32_t v2 = 0;
            const bool t1 = land.treeAt(x, y, &v1);
            CHECK(t1 == land.treeAt(x, y, &v2));
            if (t1) {
                CHECK(v1 == v2);
                trees.emplace_back(x, y);
            }
        }
    }
    // Without plants given, the edge has no woods: no trees at all.
    CHECK(trees.empty());

    // A rainforest's plants: the land outside is wooded about as thickly as the map's edge, trees 3 m apart or more.
    const Plants plants(map, outerTestDefs(), 42, "TropicalRainforest");
    int edgeTrees = 0;
    int edgeCells = 0;
    for (int y = 0; y < map.height(); ++y) {
        for (int x = 0; x < 12; ++x) {
            edgeTrees += plants.isTree(CellPos{x, y, 0}) ? 1 : 0;
            ++edgeCells;
        }
    }
    OuterLand wooded;
    wooded.setup(map, &plants, nullptr, -1, 3);
    trees.clear();
    int cells = 0;
    for (int y = 20; y < 236; ++y) {
        for (int x = -60; x < -6; ++x) {
            ++cells;
            if (wooded.treeAt(x, y)) {
                trees.emplace_back(x, y);
            }
        }
    }
    const double edgeShare = static_cast<double>(edgeTrees) / edgeCells;
    const double outShare = static_cast<double>(trees.size()) / cells;
    CHECK(edgeTrees > 0);
    CHECK(outShare > std::min(edgeShare, 1.0 / 9.0) * 0.4);
    CHECK(outShare < edgeShare * 2.0 + 0.01);
    for (size_t i = 0; i < trees.size(); ++i) {
        for (size_t j = i + 1; j < trees.size() && j < i + 40; ++j) {
            const int dx = trees[i].first - trees[j].first;
            const int dy = trees[i].second - trees[j].second;
            CHECK(dx * dx + dy * dy >= OuterLand::kTreeBlock * OuterLand::kTreeBlock);
        }
    }
}

TEST_CASE("regions: the map's own generated country goes on past the edge") {
    const Map& map = outerTestMap();
    const MapGenField field = map.genField();
    CHECK(field.valid());
    if (!field.valid()) {
        return;
    }
    // On the map the field gives what the map was generated with (rivers and wetlands aside).
    int same = 0;
    int samples = 0;
    for (int y = 3; y < map.height(); y += 11) {
        for (int x = 5; x < map.width(); x += 13) {
            ++samples;
            same += std::fabs(field.at(x, y).ground - map.groundHeight(x, y)) < 0.01f ? 1 : 0;
        }
    }
    CHECK(same > samples * 7 / 10);

    // Outside it is the same kind of land: plain, hills with bare rock tops, some lakes, and the same every time.
    OuterLand land;
    land.setup(map, nullptr, nullptr, -1, 42);
    int rock = 0;
    int hills = 0;
    int lakes = 0;
    int count = 0;
    for (int y = -3000; y < 3000; y += 37) {
        for (int x = -3000; x < -400; x += 41) {
            const OuterLandPoint p = land.at(x, y);
            ++count;
            rock += p.rock > 0.5f ? 1 : 0;
            hills += p.ground > land.plainHeight() + 6.0f ? 1 : 0;
            lakes += p.hasWater() ? 1 : 0;
            CHECK(p.ground == land.at(x, y).ground);
        }
    }
    MESSAGE("regions: ", count, " samples, rock ", rock, ", hills ", hills, ", lakes ", lakes);
    CHECK(hills > 0);
    CHECK(rock > 0);
    CHECK(rock < count / 3);
    CHECK(hills < count * 2 / 3);
}
