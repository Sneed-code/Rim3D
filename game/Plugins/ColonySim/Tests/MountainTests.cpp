// Mountain ranges, cliffs, waterfalls and the distant ranges on the horizon (docs/design/mountains.md).
#include "ColonySim/Map.h"
#include "ColonySim/OuterLand.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

using namespace colony;

namespace {

MapSettings mtnSettings(uint64_t seed, float mountains, float river = 1.0f) {
    MapSettings s{512, 512, seed};
    s.mountains = mountains;
    s.river = river;
    return s;
}

bool mtnRange(const Map& map, int x, int y) {
    const CellPos c{x, y, 0};
    return map.terrain(c) == Terrain::Rock && map.rockHeight(c) > Map::kRockBlockM + 0.01f;
}

// A rock cell with open ground beside it (not rock, not out of the map).
bool mtnFoot(const Map& map, int x, int y) {
    if (map.terrain(CellPos{x, y, 0}) != Terrain::Rock) {
        return false;
    }
    static constexpr int kDirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (const auto& d : kDirs) {
        const CellPos n{x + d[0], y + d[1], 0};
        if (map.inBounds(n) && map.terrain(n) != Terrain::Rock) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("Mountains: a world map gets ranges over about the share its hilliness asks, none without") {
    for (uint64_t seed : {42u, 7u}) {
        CAPTURE(seed);
        const Map none(mtnSettings(seed, 0.0f));
        const Map few(mtnSettings(seed, mapMountainShare(0)));
        const Map many(mtnSettings(seed, mapMountainShare(3)));
        const auto share = [](const Map& map) {
            int n = 0;
            for (int y = 0; y < map.height(); ++y) {
                for (int x = 0; x < map.width(); ++x) {
                    n += mtnRange(map, x, y) ? 1 : 0;
                }
            }
            return static_cast<double>(n) / (map.width() * map.height());
        };
        const double sNone = share(none);
        const double sFew = share(few);
        const double sMany = share(many);
        MESSAGE("seed " << seed << ": ranges " << 100.0 * sFew << "% (flat tile), " << 100.0 * sMany << "% (mountainous)");
        CHECK(sNone == 0.0);
        CHECK(sFew >= 0.03);  // 5% asked; rivers cut valleys through some of it
        CHECK(sFew <= 0.07);
        CHECK(sMany >= 0.11);  // 15% asked
        CHECK(sMany <= 0.17);
        CHECK(none.waterfalls().empty());
    }
    CHECK(mapMountainShare(0) == doctest::Approx(0.05f));
    CHECK(mapMountainShare(3) == doctest::Approx(0.15f));
}

TEST_CASE("Mountains: the middle, where colonies land, stays clear of them") {
    for (uint64_t seed : {1u, 42u, 7u}) {
        CAPTURE(seed);
        const Map map(mtnSettings(seed, 0.15f));
        int near = 0;
        for (int y = 0; y < map.height(); ++y) {
            for (int x = 0; x < map.width(); ++x) {
                if (std::hypot(x - 256.0, y - 256.0) < 170.0 && mtnRange(map, x, y)) {
                    ++near;
                }
            }
        }
        CHECK(near == 0);
    }
}

TEST_CASE("Mountains: the rock rises tall inside a range, and only a few stretches of its foot are sheer cliffs") {
    int cliffs = 0;
    int feet = 0;
    float tallest = 0.0f;
    for (uint64_t seed : {1u, 42u, 7u}) {
        const Map map(mtnSettings(seed, 0.15f));
        for (int y = 1; y < map.height() - 1; ++y) {
            for (int x = 1; x < map.width() - 1; ++x) {
                if (!mtnRange(map, x, y)) {
                    continue;
                }
                const float h = map.rockHeight(CellPos{x, y, 0});
                tallest = std::max(tallest, h);
                if (mtnFoot(map, x, y)) {
                    ++feet;
                    cliffs += h >= 20.0f ? 1 : 0;
                }
            }
        }
    }
    MESSAGE("tallest rock " << tallest << " m, cliff feet " << cliffs << " of " << feet);
    CHECK(tallest >= 70.0f);
    CHECK(cliffs > 0);
    CHECK(cliffs * 100 <= feet * 20);  // sparse: most of a range's foot climbs as a slope
    // A slope's foot is low: most foot cells are under 8 m.
    CHECK(feet > 200);
}

TEST_CASE("Mountains: the rock climbs no faster than its slope away from the cliffs, so the ranges read as mountains") {
    const Map map(mtnSettings(42, 0.15f));
    int pairs = 0;
    int jumps = 0;
    for (int y = 1; y < map.height() - 1; ++y) {
        for (int x = 1; x < map.width() - 2; ++x) {
            if (!mtnRange(map, x, y) || !mtnRange(map, x + 1, y)) {
                continue;
            }
            const float a = map.groundHeight(x, y) + map.rockHeight(CellPos{x, y, 0});
            const float b = map.groundHeight(x + 1, y) + map.rockHeight(CellPos{x + 1, y, 0});
            ++pairs;
            jumps += std::fabs(a - b) > 6.0f ? 1 : 0;
        }
    }
    MESSAGE("steps over 6 m between rock cells: " << jumps << " of " << pairs);
    CHECK(pairs > 1000);
    CHECK(jumps * 100 <= pairs * 2);
}

TEST_CASE("Mountains: waterfalls fall off tall faces into a pool of real water, none in a dry biome") {
    int falls = 0;
    for (uint64_t seed : {1u, 2u, 3u, 42u, 7u}) {
        CAPTURE(seed);
        const Map map(mtnSettings(seed, 0.15f));
        CHECK(map.waterfalls().size() <= 3u);
        for (const Waterfall& w : map.waterfalls()) {
            ++falls;
            CHECK(w.topM - w.bottomM >= 10.0f);
            CHECK(w.bottomM == doctest::Approx(map.waterTable()));
            CHECK(std::fabs(w.nx) + std::fabs(w.ny) == doctest::Approx(1.0f));
            CHECK(w.widthM >= 1.5f);
            // The pool's middle is water at the table, and the cell behind the lip is the range's rock.
            const CellPos pool{static_cast<int>(w.poolX), static_cast<int>(w.poolY), 0};
            CHECK(map.terrain(pool) == Terrain::Water);
            CHECK(map.waterSurface(pool) == doctest::Approx(map.waterTable()));
            const CellPos lip{static_cast<int>(std::floor(w.x - 0.5f * w.nx)), static_cast<int>(std::floor(w.y - 0.5f * w.ny)), 0};
            CHECK(map.terrain(lip) == Terrain::Rock);
            // The stream runs down to the lip.
            CHECK(!w.path.empty());
            CHECK(w.path.back()[0] == doctest::Approx(w.x));
            CHECK(w.path.back()[1] == doctest::Approx(w.y));
            CHECK(w.path.front()[2] >= w.path.back()[2] - 0.01f);
            // The pool's water moves away from the fall.
            float vx = 0.0f;
            float vy = 0.0f;
            map.flowAt(pool, vx, vy);
            CHECK(vx * w.nx + vy * w.ny > 0.0f);
            for (const Waterfall& o : map.waterfalls()) {
                if (&o != &w) {
                    CHECK(std::hypot(o.x - w.x, o.y - w.y) >= 90.0f);
                }
            }
        }
        const Map dry(mtnSettings(seed, 0.15f, 0.0f));
        CHECK(dry.waterfalls().empty());
    }
    MESSAGE(falls << " waterfalls on 5 mountainous maps");
    CHECK(falls >= 4);
}

TEST_CASE("Mountains: the same seed makes the same ranges, rock heights and waterfalls") {
    const Map a(mtnSettings(42, 0.11f));
    const Map b(mtnSettings(42, 0.11f));
    CHECK(a.contentHash() == b.contentHash());
    CHECK(a.waterfalls().size() == b.waterfalls().size());
    for (size_t i = 0; i < a.waterfalls().size(); ++i) {
        CHECK(a.waterfalls()[i].x == b.waterfalls()[i].x);
        CHECK(a.waterfalls()[i].topM == b.waterfalls()[i].topM);
    }
    const Map c(mtnSettings(43, 0.11f));
    CHECK(a.contentHash() != c.contentHash());
}

TEST_CASE("Mountains: a mined-out cell keeps the mountain over it, and hand-set rock never sinks under a block") {
    Map map(MapSettings{32, 32, 1, true});
    const CellPos c{5, 5, 0};
    CHECK(map.rockHeight(c) == doctest::Approx(Map::kRockBlockM));
    map.setTerrain(c, Terrain::Rock);
    map.setThickRoof(c, true);
    map.setRockHeight(c, 50.0f);
    CHECK(map.rockHeight(c) == doctest::Approx(50.0f));
    map.setTerrain(c, Terrain::Soil);  // mined
    CHECK(map.roof(c) == Roof::Thick);
    CHECK(map.rockHeight(c) == doctest::Approx(50.0f));
    map.setRockHeight(c, 1.0f);
    CHECK(map.rockHeight(c) == doctest::Approx(Map::kRockBlockM));
}

TEST_CASE("Mountains: a range at the map's edge goes on past it") {
    const Map map(mtnSettings(42, 0.15f));
    const MapGenField field = map.genField();
    CHECK(field.valid());
    if (!field.valid()) {
        return;
    }
    int edgeRange = 0;
    int goesOn = 0;
    const int w = map.width();
    const int h = map.height();
    const auto look = [&](int x, int y, double ox, double oy) {
        if (!mtnRange(map, x, y)) {
            return;
        }
        ++edgeRange;
        goesOn += field.at(ox, oy).mountainM > Map::kRockBlockM ? 1 : 0;
    };
    for (int i = 0; i < w; ++i) {
        look(i, 0, i + 0.5, -3.0);
        look(i, h - 1, i + 0.5, h + 3.0);
    }
    for (int i = 0; i < h; ++i) {
        look(0, i, -3.0, i + 0.5);
        look(w - 1, i, w + 3.0, i + 0.5);
    }
    MESSAGE(goesOn << " of " << edgeRange << " edge cells of a range go on past the edge");
    CHECK(edgeRange > 20);
    CHECK(goesOn * 100 >= edgeRange * 80);
}

TEST_CASE("Mountains: distant ranges stand about a kilometre high on the horizon") {
    const Map map(mtnSettings(42, 0.05f));
    OuterLand land;
    land.setup(map, nullptr, nullptr, -1, 42, OuterLandSettings{});
    float highest = 0.0f;
    float nearHighest = 0.0f;
    for (int a = 0; a < 720; ++a) {
        const double t = a * 3.14159265358979 / 360.0;
        for (double r = 20000.0; r <= 80000.0; r += 500.0) {
            highest = std::max(highest, land.at(256.0 + r * std::cos(t), 256.0 + r * std::sin(t)).ground);
        }
        nearHighest = std::max(nearHighest, land.at(256.0 + 1500.0 * std::cos(t), 256.0 + 1500.0 * std::sin(t)).ground);
    }
    MESSAGE("highest ground 20-80 km out " << highest << " m; 1.5 km out " << nearHighest << " m");
    CHECK(highest >= 700.0f);
    CHECK(highest <= 2000.0f);
    CHECK(nearHighest <= 250.0f);  // near the map the land is still the map's own country
}
