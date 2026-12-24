// The scanned cliffs along natural walls (docs/design/natural-cliffs.md).
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/TerrainDress.h"
#include "ColonySim/TerrainRules.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <numbers>
#include <string>
#include <vector>

using namespace colony;

namespace {

const TerrainRules& cliffTestRules() {
    static const TerrainRules rules = [] {
        DefDatabase defs;
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, defs, errors);
        return TerrainRules::read(defs);
    }();
    return rules;
}

Map cliffTestMap(uint64_t seed, float coastDeg = std::numeric_limits<float>::quiet_NaN()) {
    MapSettings s{512, 512, seed};
    s.mountains = mapMountainShare(3);
    s.terrainRules = &cliffTestRules();
    s.coastDeg = coastDeg;
    s.coastShare = std::isnan(coastDeg) ? 0.0f : 0.25f;
    return Map(s);
}

bool cliffTestMass(const Map& m, int x, int y) {
    const CellPos c{x, y};
    return !m.onGround(c) || m.terrain(c) == Terrain::Rock || m.roof(c) == Roof::Thick;
}

std::map<int, const TerrainRules::CliffScan*> cliffTestScans() {
    std::map<int, const TerrainRules::CliffScan*> scans;
    for (const auto& s : cliffTestRules().cliffs.scans) {
        scans[s.kind] = &s;
    }
    return scans;
}

template <typename Fn>
void cliffTestEach(const TerrainDress& dress, Fn&& fn) {
    for (int cy = 0; cy < dress.chunksY(); ++cy) {
        for (int cx = 0; cx < dress.chunksX(); ++cx) {
            for (const TerrainPiece& p : dress.chunk(cx, cy)) {
                fn(p);
            }
        }
    }
}

// Points of a piece's front that stand over open dry ground, more than `in` metres out from the rock and lower than
// `clear` over the ground.
int cliffTestBlocks(const Map& m, const TerrainPiece& p, const TerrainRules::CliffScan& s, float in, float clear) {
    const TerrainRules::Cliffs& c = cliffTestRules().cliffs;
    const float rad = std::numbers::pi_v<float> / 180.0f;
    int hits = 0;
    for (int zi = 0; zi < c.frontNz; ++zi) {
        for (int xi = 0; xi < c.frontNx; ++xi) {
            const float front = s.front[static_cast<size_t>(zi * c.frontNx + xi)];
            if (front > 98.0f) {
                continue;
            }
            const float lx = ((static_cast<float>(xi) + 0.5f) / static_cast<float>(c.frontNx) - 0.5f) * s.w * p.sx * (p.flags & 1 ? -1.0f : 1.0f);
            const float ly = front * p.sy, lz = static_cast<float>(zi) / static_cast<float>(c.frontNz) * s.h * p.sz;
            const float y1 = ly * std::cos(p.leanDeg * rad) - lz * std::sin(p.leanDeg * rad);
            const float z = p.z + ly * std::sin(p.leanDeg * rad) + lz * std::cos(p.leanDeg * rad);
            const float x = p.x + lx * std::cos(p.yawDeg * rad) - y1 * std::sin(p.yawDeg * rad);
            const float y = p.y + lx * std::sin(p.yawDeg * rad) + y1 * std::cos(p.yawDeg * rad);
            const int cx = static_cast<int>(std::floor(x)), cy = static_cast<int>(std::floor(y));
            if (cliffTestMass(m, cx, cy) || m.terrain({cx, cy}) == Terrain::Water || z > m.groundHeight({cx, cy}) + clear) {
                continue;
            }
            const float u = x - static_cast<float>(cx), v = y - static_cast<float>(cy);
            const bool near = (cliffTestMass(m, cx - 1, cy) && u <= in) || (cliffTestMass(m, cx + 1, cy) && 1.0f - u <= in) ||
                              (cliffTestMass(m, cx, cy - 1) && v <= in) || (cliffTestMass(m, cx, cy + 1) && 1.0f - v <= in);
            hits += near ? 0 : 1;
        }
    }
    return hits;
}

}  // namespace

TEST_CASE("Cliffs: scans dress the natural walls and keep the ground people walk on clear, inland and on the coast") {
    const auto scans = cliffTestScans();
    CHECK_FALSE(scans.empty());
    for (const float coast : {std::numeric_limits<float>::quiet_NaN(), 90.0f}) {
        for (const uint64_t seed : {7, 42}) {
            CAPTURE(seed);
            CAPTURE(coast);
            const Map m = cliffTestMap(seed, coast);
            TerrainDress dress;
            dress.build(m, cliffTestRules(), seed);
            CHECK(dress.naturalCliffs());
            if (!(dress.naturalCliffs())) {
                return;
            }
            const auto& rocks = cliffTestRules().cliffs.rocks;
            const auto rock = std::find_if(rocks.begin(), rocks.end(), [&](const auto& r) { return r.first == dress.rockName(); });
            CHECK(rock != rocks.end());
            if (!(rock != rocks.end())) {
                return;
            }
            int cliffs = 0, blocking = 0, strange = 0, broken = 0;
            cliffTestEach(dress, [&](const TerrainPiece& p) {
                broken += std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) && p.sx > 0.0f ? 0 : 1;
                const auto it = scans.find(p.kind);
                if (it == scans.end()) {
                    return;
                }
                const int index = static_cast<int>(it->second - cliffTestRules().cliffs.scans.data());
                const auto& talus = cliffTestRules().cliffs.talus;
                const bool loose = std::find(talus.begin(), talus.end(), index) != talus.end();
                // One rock a map: a wall's scans are all of the family the map drew.
                strange += loose || std::find(rock->second.begin(), rock->second.end(), index) != rock->second.end() ? 0 : 1;
                cliffs += loose ? 0 : 1;
                blocking += cliffTestBlocks(m, p, *it->second, 0.35f, 2.2f);
            });
            CHECK(cliffs > 200);
            CHECK(blocking == 0);
            CHECK(strange == 0);
            CHECK(broken == 0);
        }
    }
}

TEST_CASE("Cliffs: the drawn rock comes down to the ground along every natural wall and never sinks under it") {
    const Map m = cliffTestMap(7);
    TerrainDress dress;
    dress.build(m, cliffTestRules(), 7);
    int corners = 0, high = 0, under = 0;
    for (int y = 1; y < 512; ++y) {
        for (int x = 1; x < 512; ++x) {
            const float skin = dress.rockSkin(x, y);
            const int mass = cliffTestMass(m, x, y) + cliffTestMass(m, x - 1, y) + cliffTestMass(m, x, y - 1) + cliffTestMass(m, x - 1, y - 1);
            CHECK_MESSAGE(std::isnan(skin) == (mass == 0), "corner ", x, " ", y);
            if (mass == 0) {
                continue;
            }
            const float ground = m.landHeight(static_cast<float>(x), static_cast<float>(y));
            under += skin < ground - 0.01f ? 1 : 0;
            bool fall = false;
            for (const Waterfall& f : m.waterfalls()) {
                fall |= std::hypot(static_cast<float>(x) - f.x, static_cast<float>(y) - f.y) < 12.0f;
            }
            if (mass < 4 && !fall) {
                ++corners;
                high += skin > ground + 0.05f ? 1 : 0;
            }
        }
    }
    CHECK(corners > 500);
    CHECK(high == 0);
    CHECK(under == 0);
}

TEST_CASE("Cliffs: a dug tunnel is walled with the map's rock and nothing reaches into it") {
    Map m = cliffTestMap(7);
    TerrainDress dress;
    dress.build(m, cliffTestRules(), 7);
    // A west-facing wall with 14 m of rock behind it.
    CellPos mouth{-1, -1};
    for (int y = 40; y < 470 && mouth.x < 0; ++y) {
        for (int x = 40; x < 470 && mouth.x < 0; ++x) {
            bool good = m.terrain(x - 1, y) == Terrain::Soil && m.roof(CellPos{x - 1, y}) != Roof::Thick;
            for (int k = 0; k < 14 && good; ++k) {
                good = m.terrain(x + k, y) == Terrain::Rock && m.terrain(x + k, y + 1) == Terrain::Rock;
            }
            if (good) {
                mouth = {x, y};
            }
        }
    }
    CHECK(mouth.x > 0);
    if (!(mouth.x > 0)) {
        return;
    }
    for (int k = 0; k < 10; ++k) {
        m.setTerrain(CellPos{mouth.x + k, mouth.y}, Terrain::RoughStone);
        m.setTerrain(CellPos{mouth.x + k, mouth.y + 1}, Terrain::RoughStone);
    }
    dress.refresh(m);
    const auto scans = cliffTestScans();
    const float rad = std::numbers::pi_v<float> / 180.0f;
    int inside = 0, north = 0, south = 0, kit = 0;
    cliffTestEach(dress, [&](const TerrainPiece& p) {
        const auto it = scans.find(p.kind);
        kit += cliffTestRules().names[p.kind].rfind("Cliff_Face_", 0) == 0 || cliffTestRules().names[p.kind].rfind("Fall_", 0) == 0 ? 1 : 0;
        if (it != scans.end() && p.x > static_cast<float>(mouth.x) && p.x < static_cast<float>(mouth.x + 10)) {
            north += std::abs(p.y - static_cast<float>(mouth.y)) < 0.5f ? 1 : 0;
            south += std::abs(p.y - static_cast<float>(mouth.y + 2)) < 0.5f ? 1 : 0;
        }
        const float back = it == scans.end() ? 0.0f : it->second->back * p.sy;
        const float half = it == scans.end() ? 0.0f : 0.5f * it->second->w * p.sx;
        if (it == scans.end() && cliffTestRules().names[p.kind].rfind("CliffPlant_", 0) != 0) {
            return;
        }
        for (float lx = -half; lx <= half; lx += 0.5f) {
            for (float ly = 0.0f; ly <= back; ly += 0.5f) {
                const float x = p.x + lx * std::cos(p.yawDeg * rad) - ly * std::sin(p.yawDeg * rad);
                const float y = p.y + lx * std::sin(p.yawDeg * rad) + ly * std::cos(p.yawDeg * rad);
                const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y))};
                if (c.x < mouth.x || c.x >= mouth.x + 10 || c.y < mouth.y || c.y > mouth.y + 1) {
                    continue;
                }
                // Its own walls stand a hand into it at most.
                const float wall = std::min({y - static_cast<float>(mouth.y), static_cast<float>(mouth.y + 2) - y, static_cast<float>(mouth.x + 10) - x, x - static_cast<float>(mouth.x)});
                inside += p.z < m.groundHeight(c) + 3.5f && wall > 0.35f ? 1 : 0;
            }
        }
    });
    CHECK(inside == 0);
    CHECK(kit == 0);  // no old rock beside the new
    CHECK(north >= 2);
    CHECK(south >= 2);
    // The same as dressing the dug map from the start.
    TerrainDress fresh;
    fresh.build(m, cliffTestRules(), 7);
    for (int cy = 0; cy < dress.chunksY(); ++cy) {
        for (int cx = 0; cx < dress.chunksX(); ++cx) {
            CHECK(dress.chunk(cx, cy) == fresh.chunk(cx, cy));
        }
    }
}

TEST_CASE("Cliffs: scanned rock stands behind every waterfall, and few steep spots stay bare") {
    const auto scans = cliffTestScans();
    int falls = 0;
    for (const uint64_t seed : {7, 42}) {
        CAPTURE(seed);
        const Map m = cliffTestMap(seed);
        TerrainDress dress;
        dress.build(m, cliffTestRules(), seed);
        for (const Waterfall& f : m.waterfalls()) {
            ++falls;
            float top = -1.0e9f, low = 1.0e9f;
            cliffTestEach(dress, [&](const TerrainPiece& p) {
                const auto it = scans.find(p.kind);
                if (it != scans.end() && std::hypot(p.x - f.x, p.y - f.y) < 1.5f) {
                    low = std::min(low, p.z);
                    top = std::max(top, p.z + it->second->h * p.sz);
                }
            });
            CHECK(low < f.bottomM);
            CHECK(top > f.topM - 0.6f);
        }
    }
    CHECK(falls > 0);
}

TEST_CASE("Cliffs: plants on the rock thin out with the biome and stop where nothing grows") {
    const Map m = cliffTestMap(42);
    const auto count = [&](float green) {
        TerrainDress dress;
        dress.build(m, cliffTestRules(), 42, green);
        int n = 0;
        cliffTestEach(dress, [&](const TerrainPiece& p) { n += cliffTestRules().names[p.kind].rfind("CliffPlant_", 0) == 0 ? 1 : 0; });
        return n;
    };
    const int jungle = count(1.0f), dry = count(0.24f), ice = count(0.0f);
    CHECK(jungle > 300);
    CHECK(dry < jungle / 2);
    CHECK(ice == 0);
}
