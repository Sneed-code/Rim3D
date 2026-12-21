#include "ColonySim/Defs.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/TerrainDress.h"
#include "ColonySim/TerrainRules.h"

#include <doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

using namespace colony;

namespace {

const TerrainRules& terrainRulesTestData() {
    static const auto rules = [] {
        DefDatabase defs;
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, defs, errors);
        return TerrainRules::read(defs);
    }();
    return rules;
}

double terrainRulesFlat(const Map& m) {
    int dry = 0, flat = 0;
    for (int y = 0; y + 16 <= m.height(); y += 16) {
        for (int x = 0; x + 16 <= m.width(); x += 16) {
            float lo = m.groundHeight(x, y), hi = lo;
            bool water = false;
            for (int v = y; v < y + 16; ++v) {
                for (int u = x; u < x + 16; ++u) {
                    lo = std::min(lo, m.groundHeight(u, v));
                    hi = std::max(hi, m.groundHeight(u, v));
                    const auto t = m.terrain(u, v);
                    water |= t == Terrain::Water || t == Terrain::ShallowWater || t == Terrain::Marsh;
                }
            }
            if (!water) {
                ++dry;
                flat += hi - lo <= 1;
            }
        }
    }
    return 100.0 * flat / dry;
}

uint64_t terrainRulesHash(const TerrainDress& dress, const Map& map) {
    StateHasher h;
    for (int y = 0; y < dress.chunksY(); ++y) {
        for (int x = 0; x < dress.chunksX(); ++x) {
            for (const auto& p : dress.chunk(x, y)) {
                h.add(reinterpret_cast<const char*>(&p), sizeof(p));
            }
        }
    }
    for (int i = 0; i < map.width() * map.height(); ++i) {
        const auto v = dress.cover(map.cellAt(i));
        h.add(reinterpret_cast<const char*>(&v), sizeof(v));
        h.add(map.runoff(map.cellAt(i)));
    }
    return h.value();
}

float terrainRulesGrade(const Map& m, int x, int y) {
    return std::hypot(m.groundHeight(x + 1, y) - m.groundHeight(x - 1, y), m.groundHeight(x, y + 1) - m.groundHeight(x, y - 1)) / 2;
}

} // namespace

TEST_CASE("Terrain rules: dry plots, unchanged plain and hill grades at 1 km") {
    using Clock = std::chrono::steady_clock;
    const auto& r = terrainRulesTestData();
    CHECK(r.names.size() == 23);
    for (uint64_t seed : {42, 7, 1}) {
        CAPTURE(seed);
        MapSettings settings{1024, 1024, seed};
        settings.mountains = mapMountainShare(0);
        const auto t0 = Clock::now();
        const Map before(settings);
        const auto t1 = Clock::now();
        settings.terrainRules = &r;
        const Map after(settings);
        const auto t2 = Clock::now();
        TerrainDress dress;
        dress.build(after, r, seed);
        const auto t3 = Clock::now();
        const auto ms = [](auto elapsed) { return std::chrono::duration<double, std::milli>(elapsed).count(); };
        const double a = terrainRulesFlat(before), b = terrainRulesFlat(after);
        MESSAGE(seed << " flat " << a << " -> " << b << " generation ms " << ms(t1 - t0) << " -> " << ms(t2 - t1) << " dressing ms "
                     << ms(t3 - t2));
        CHECK(b >= a - 1);
        CHECK(ms(t2 - t1) - ms(t1 - t0) < 4500);
        CHECK(ms(t3 - t2) < 1600);
        CHECK(before.waterfalls().size() == after.waterfalls().size());
        int changed = 0, plain = 0, ranges = 0;
        float steepBefore = 0, steepAfter = 0;
        double bareFlat = 0, bareSteep = 0;
        int flats = 0, slopes = 0;
        for (int y = 1; y < 1023; ++y) {
            for (int x = 1; x < 1023; ++x) {
                const CellPos c{x, y};
                if (before.groundHeight(c) != after.groundHeight(c)) {
                    ++changed;
                    plain += !before.hillGround(c);
                }
                ranges += before.rockHeight(c) != after.rockHeight(c);
                if (before.hillGround(c) && before.groundWalkable(c)) {
                    steepBefore = std::max(steepBefore, terrainRulesGrade(before, x, y));
                    steepAfter = std::max(steepAfter, terrainRulesGrade(after, x, y));
                }
                if (!after.groundWalkable(c)) {
                    continue;
                }
                const float grade = terrainRulesGrade(after, x, y);
                if (grade < 0.1f) {
                    bareFlat += dress.cover(c).bareRock;
                    ++flats;
                }
                if (grade > 0.45f) {
                    bareSteep += dress.cover(c).bareRock;
                    ++slopes;
                }
            }
        }
        CHECK(changed > 1000);
        CHECK(plain == 0);
        CHECK(ranges > 1000);
        CHECK(steepAfter <= steepBefore + 0.0001f);
        CHECK(bareSteep / slopes > bareFlat / flats);
    }
}

TEST_CASE("Terrain rules: small maps bypass shaping, cover and plant bias") {
    const auto& r = terrainRulesTestData();
    MapSettings s{191, 191, 42};
    const Map before(s);
    s.terrainRules = &r;
    const Map after(s);
    CHECK(before.contentHash() == after.contentHash());
    TerrainDress dress;
    dress.build(after, r, s.seed);
    CHECK(dress.habitat("Plant_Grass") == -1);
    CHECK(dress.chunk(0, 0).empty());
    CHECK(dress.cover({1, 1}) == CellCover{});
}

TEST_CASE("Terrain rules: generation, mining at a chunk seam, and a full rebuild agree") {
    const auto& r = terrainRulesTestData();
    MapSettings s{512, 512, 42};
    s.mountains = mapMountainShare(3);
    s.terrainRules = &r;
    Map m(s);
    const Map same(s);
    CHECK(m.contentHash() == same.contentHash());
    TerrainDress a, b;
    a.build(m, r, s.seed);
    b.build(same, r, s.seed);
    CHECK(terrainRulesHash(a, m) == terrainRulesHash(b, same));
    CellPos cut{};
    for (int x = 32; x < 512; x += 32) {
        for (int y = 1; y < 511; ++y) {
            if (m.terrain(x, y) == Terrain::Rock) {
                cut = {x, y};
            }
        }
    }
    CHECK(cut.x > 0);
    if (!cut.x) {
        return;
    }
    m.setTerrain(cut, Terrain::RoughStone);
    const auto start = std::chrono::steady_clock::now();
    a.refresh(m);
    const auto elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    a.refresh(m);
    b.build(m, r, s.seed);
    int rebuilt = 0;
    for (int y = 0; y < a.chunksY(); ++y) {
        for (int x = 0; x < a.chunksX(); ++x) {
            CHECK(a.chunk(x, y) == b.chunk(x, y));
            if (a.chunkVersion(x, y) > 1) {
                CHECK(a.chunkVersion(x, y) == 2);
                CHECK(std::abs(x - cut.x / 32) <= 1);
                CHECK(std::abs(y - cut.y / 32) <= 1);
                ++rebuilt;
            }
        }
    }
    CHECK(rebuilt >= 2);
    CHECK(elapsed < 8 * rebuilt);
    CHECK(terrainRulesHash(a, m) == terrainRulesHash(b, m));
}

TEST_CASE("Terrain rules: kit bounds and continuous courses on every open edge") {
    const auto& r = terrainRulesTestData();
    MapSettings settings{512, 512, 7};
    settings.mountains = mapMountainShare(3);
    settings.terrainRules = &r;
    const Map m(settings);
    TerrainDress dress;
    dress.build(m, r, settings.seed);
    const CellPos dirs[] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
    // Nominal contact planes include the foot, crown and spillway sill.
    constexpr float heights[] = {1,      1,     4,      4,     4,     8, 4, 4,      1.2f,   1.2f,   0.8f, 0.8f,
                                 0.315f, 0.59f, 1.325f, 0.58f, 0.58f, 4, 4, 0.405f, 0.338f, 0.436f, 0};
    constexpr float halfWidths[] = {0.215f, 0.3725f, 0.484f, 2, 2, 1, 1, 0.465f, 0.485f, 0.395f, 5};
    constexpr float halfDepths[] = {0.1745f, 0.315f, 0.4135f, 1.26f, 1.26f, 0.84f, 0.84f, 0.41f, 0.38f, 0.455f, 5};
    std::map<int, std::vector<TerrainPiece>> columns;
    int clipping = 0, behind = 0, unsupported = 0;
    double shaded = 0, sunny = 0;
    int south = 0, north = 0;
    int diagonal = 0, tilted = 0, corners = 0, lips = 0, eight = 0;
    for (int cy = 0; cy < dress.chunksY(); ++cy) {
        for (int cx = 0; cx < dress.chunksX(); ++cx) {
            for (const auto& p : dress.chunk(cx, cy)) {
                const int k = p.kind;
                const int side = static_cast<int>(std::round(p.yawDeg / 90)) % 4;
                const CellPos d = dirs[side];
                const float dx = static_cast<float>(d.x), dy = static_cast<float>(d.y);
                const CellPos c{static_cast<int>(p.x - dx * 0.25f), static_cast<int>(p.y - dy * 0.25f)};
                const bool face = k < 12 || (k >= 15 && k < 19);
                if (face) {
                    columns[m.index(c) * 4 + side].push_back(p);
                    diagonal += std::abs(p.yawDeg - static_cast<float>(side * 90)) > 15;
                    tilted += std::abs(p.leanDeg) >= 1 && std::abs(p.leanDeg) <= 3;
                    corners += k == 6 || k == 7;
                    lips += k == 10 || k == 11;
                    eight += k == 5;
                    if (!side) {
                        shaded += p.moss;
                        ++south;
                    }
                    if (side == 2) {
                        sunny += p.moss;
                        ++north;
                    }
                }
                if (k == 13 || k == 14) {
                    const int x = static_cast<int>(p.x), y = static_cast<int>(p.y);
                    if (p.x == std::floor(p.x) && p.y == std::floor(p.y)) {
                        float mean = 0;
                        for (int v : {y - 1, y}) {
                            for (int u : {x - 1, x}) {
                                unsupported += m.terrain(u, v) != Terrain::Rock;
                                mean += (m.groundHeight(u, v) + m.rockHeight({u, v})) / 4;
                            }
                        }
                        unsupported += p.z > mean - r.sink * p.sz + 0.0001f;
                    } else {
                        for (auto offset : dirs) {
                            CellPos adjacent{x + offset.x, y + offset.y};
                            unsupported += m.onGround(adjacent) && m.terrain(adjacent) != Terrain::Rock;
                        }
                    }
                }
                const float angle = p.yawDeg * std::numbers::pi_v<float> / 180;
                const float u = (k < 12 ? 0.5f : halfWidths[k - 12]) * p.sx;
                const float v = (k < 12 ? 0.9f : halfDepths[k - 12]) * p.sy;
                const float front = k < 12 ? -0.0462f * p.sy : face ? 0 : -v;
                float xlo = p.x, xhi = p.x, ylo = p.y, yhi = p.y;
                const float lean = p.leanDeg * std::numbers::pi_v<float> / 180;
                const float drift = -std::sin(lean) * heights[k] * p.sz;
                for (float a : {-u, u}) {
                    for (float b : {front, v + drift}) {
                        const float x = p.x + a * std::cos(angle) - b * std::sin(angle);
                        const float y = p.y + a * std::sin(angle) + b * std::cos(angle);
                        xlo = std::min(xlo, x);
                        xhi = std::max(xhi, x);
                        ylo = std::min(ylo, y);
                        yhi = std::max(yhi, y);
                        if (face) {
                            behind += (x - static_cast<float>(c.x) - 0.5f) * dx + (y - static_cast<float>(c.y) - 0.5f) * dy > 0.5001f;
                        }
                    }
                }
                for (int y = static_cast<int>(ylo + 0.0001f); y < static_cast<int>(std::ceil(yhi - 0.0001f)); ++y) {
                    for (int x = static_cast<int>(xlo + 0.0001f); x < static_cast<int>(std::ceil(xhi - 0.0001f)); ++x) {
                        if (m.onGround({x, y}) && m.groundWalkable({x, y})) {
                            clipping += p.z + p.sz * heights[k] > m.groundHeight(x, y) + 0.1501f;
                        }
                    }
                }
            }
        }
    }
    CHECK(diagonal > 0);
    CHECK(tilted > 0);
    CHECK(lips > 0);
    CHECK(corners > 0);
    CHECK(eight > 0);
    CHECK(behind == 0);
    CHECK(clipping == 0);
    CHECK(unsupported == 0);
    CHECK(shaded / south > sunny / north);
    int gaps = 0, repeats = 0, mixed = 0;
    for (int i = 0; i < m.width() * m.height(); ++i) {
        const auto c = m.cellAt(i);
        if (m.terrain(c) != Terrain::Rock) {
            continue;
        }
        for (int side = 0; side < 4; ++side) {
            const auto d = dirs[side];
            const CellPos n{c.x + d.x, c.y + d.y};
            if (!m.onGround(n) || m.terrain(n) == Terrain::Rock) {
                continue;
            }
            const auto& column = columns[4 * i + side];
            float z = m.groundHeight(n);
            const float top = m.groundHeight(c) + m.rockHeight(c);
            int last = -1;
            for (const auto& p : column) {
                const float height = heights[p.kind] * p.sz * std::cos(p.leanDeg * std::numbers::pi_v<float> / 180);
                mixed += p.leanDeg != column.front().leanDeg;
                const bool sill = p.kind == 15 || p.kind == 16;
                gaps += std::abs(p.z - (sill ? height : 0) - z) > 0.0001f;
                z = p.z + (sill ? 0 : height);
                repeats += last == p.kind;
                last = p.kind;
                mixed += p.flags != column.front().flags;
            }
            gaps += std::abs(z - top) > 0.0001f;
        }
    }
    CHECK(gaps == 0);
    CHECK(repeats == 0);
    CHECK(mixed == 0);
}

TEST_CASE("Terrain rules: rainforest plant choices change without changing soil or density") {
    DefDatabase defs;
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(COLONY_DATA_DIR, defs, errors);
    const auto& r = terrainRulesTestData();
    MapSettings settings{256, 256, 7};
    settings.terrainRules = &r;
    const Map m(settings);
    TerrainDress dress;
    dress.build(m, r, settings.seed);
    const Plants original(m, defs, settings.seed, "TropicalRainforest");
    const Plants biased(m, defs, settings.seed, "TropicalRainforest", &dress);
    int changed = 0, soil = 0, occupied = 0;
    int palmsBefore = 0, palmsAfter = 0;
    const auto palm = defs.idOf("Things", "Plant_TreePalm");
    for (int i = 0; i < m.width() * m.height(); ++i) {
        const auto c = m.cellAt(i);
        soil += original.fertility(c) != biased.fertility(c);
        occupied += original.has(c) != biased.has(c);
        if (original.has(c) && biased.has(c)) {
            changed += original.defAt(c) != biased.defAt(c);
            if (dress.cover(c).bareRock < 32) {
                palmsBefore += original.defAt(c) == palm;
                palmsAfter += biased.defAt(c) == palm;
            }
        }
    }
    CHECK(changed > 0);
    CHECK(soil == 0);
    CHECK(occupied == 0);
    CHECK(palmsAfter > palmsBefore);
}

TEST_CASE("Terrain cover matches a whole-map tent filter including chunk seams") {
    const auto& rules = terrainRulesTestData();
    MapSettings s{199, 203, 42};
    s.terrainRules = &rules;
    Map m(s);
    m.setTerrain({32, 32}, Terrain::Rock);
    m.setTerrain({31, 31}, Terrain::ShallowWater);
    auto unfiltered = rules;
    unfiltered.blurRadius = 0;
    TerrainDress raw, smooth;
    raw.build(m, unfiltered, s.seed);
    smooth.build(m, rules, s.seed);
    using Channels = std::array<uint8_t, 6>;
    int errors = 0;
    const int radius = rules.blurRadius;
    CHECK(radius >= 1);
    for (int y = radius; y < m.height() - radius; ++y) {
        for (int x = radius; x < m.width() - radius; ++x) {
            std::array<int, 6> sum{};
            int weight = 0;
            for (int v = -radius; v <= radius; ++v) {
                for (int u = -radius; u <= radius; ++u) {
                    const int k = (radius + 1 - std::abs(u)) * (radius + 1 - std::abs(v));
                    const auto value = std::bit_cast<Channels>(raw.cover({x + u, y + v}));
                    weight += k;
                    for (size_t j = 0; j < sum.size(); ++j) {
                        sum[j] += k * value[j];
                    }
                }
            }
            const auto value = std::bit_cast<Channels>(smooth.cover({x, y}));
            for (size_t j = 0; j < sum.size(); ++j) {
                errors += (sum[j] + weight / 2) / weight != value[j];
            }
        }
    }
    CHECK(errors == 0);
}

TEST_CASE("Terrain dress reads are passive and pregame, step and save restore publish edits") {
    auto defs = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(COLONY_DATA_DIR, *defs, errors);
    SimSettings settings;
    settings.mapSize = 256;
    settings.seed = 42;
    Sim sim(settings, defs);
    const Sim& view = sim;
    const auto rocks = sim.mineables().records();
    CHECK(rocks.size() >= 2);
    if (rocks.size() < 2) {
        return;
    }
    for (int n = 0; n < 2; ++n) {
        const auto c = sim.map().cellAt(rocks[n].cell);
        const int x = c.x / TerrainDress::kChunk, y = c.y / TerrainDress::kChunk;
        const auto version = view.terrainDress().chunkVersion(x, y);
        CHECK(sim.mineables().hit(c, rocks[n].hitPoints));
        CHECK(view.terrainDress().chunkVersion(x, y) == version);
        if (!n) {
            CHECK(sim.applyPregameCommands());
        } else {
            sim.step();
        }
        CHECK(view.terrainDress().chunkVersion(x, y) == version + 1);
    }
    const auto saved = saveSim(sim);
    const auto restored = loadSim(saved, defs);
    INFO(restored.error);
    CHECK(restored.sim != nullptr);
    if (restored.sim) {
        CHECK(terrainRulesHash(view.terrainDress(), view.map()) == terrainRulesHash(restored.sim->terrainDress(), restored.sim->map()));
    }
}

TEST_CASE("Terrain diagonal wall spans chunk seams with both returns and staggered courses") {
    const auto& rules = terrainRulesTestData();
    Map m({192, 192, 7, true});
    // Sawtooth footprint. One left return and one right crease per stair,
    // plus the three remaining outer corners of the triangle.
    constexpr int side = 32;
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x <= y; ++x) {
            const CellPos cell{48 + x, 48 + y};
            m.setTerrain(cell, Terrain::Rock);
            m.setRockHeight(cell, 24);
        }
    }
    TerrainDress dress;
    dress.build(m, rules, m.seed());
    int convex = 0, concave = 0, lips = 0, diagonals = 0;
    std::vector<float> seams;
    for (int cy = 0; cy < dress.chunksY(); ++cy) {
        for (int cx = 0; cx < dress.chunksX(); ++cx) {
            for (const auto& piece : dress.chunk(cx, cy)) {
                convex += piece.kind == 6;
                concave += piece.kind == 7;
                lips += piece.kind == 10 || piece.kind == 11;
                if (piece.kind == 8 || piece.kind == 9) {
                    diagonals += std::abs(piece.yawDeg - 45) < 1;
                }
                if (piece.kind < 6 && piece.z > 1.2f && piece.z < 12) {
                    seams.push_back(piece.z);
                }
            }
        }
    }
    CHECK(convex == side + 3);
    CHECK(concave == side - 1);
    CHECK(lips == side * 4);
    CHECK(diagonals >= (side - 4) * 2);
    std::sort(seams.begin(), seams.end());
    CHECK(std::unique(seams.begin(), seams.end()) - seams.begin() > side);
}
