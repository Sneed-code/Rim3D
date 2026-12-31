// The one rule for the ground's shape between the grid corners (docs/design/smooth-ground.md).
#include "ColonySim/Defs.h"
#include "ColonySim/Floors.h"
#include "ColonySim/GroundCurve.h"
#include "ColonySim/Map.h"
#include "ColonySim/TerrainDress.h"
#include "ColonySim/TerrainRules.h"

#include <doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

using namespace colony;

namespace {

// A steep, pointed land: every corner up or down by a hash, up to 1 m.
void curveTestFill(Map& map) {
    for (int y = 0; y < map.height(); ++y) {
        for (int x = 0; x < map.width(); ++x) {
            const unsigned h = static_cast<unsigned>(x * 7349 + y * 9151 + x * y * 31) * 2654435761u;
            map.setGroundHeight(CellPos{x, y, 0}, 20.0f + static_cast<float>(h >> 24) / 255.0f);
        }
    }
}

MapSettings curveTestLand() {
    MapSettings s{48, 48, 5};
    s.flat = true;
    return s;
}

float curveTestFlat(const Map& map, float x, float y) {
    const int ix = static_cast<int>(x);
    const int iy = static_cast<int>(y);
    return groundFlat(map.groundHeight(ix, iy), map.groundHeight(ix + 1, iy), map.groundHeight(ix, iy + 1), map.groundHeight(ix + 1, iy + 1), x - static_cast<float>(ix),
                      y - static_cast<float>(iy));
}

// The sharpest fold met along a line: how much the slope changes from one step of 5 cm to the next.
float curveTestFold(const Map& map, float x0, float x1, float y) {
    const float step = 0.05f;
    float worst = 0.0f;
    for (float x = x0; x < x1; x += step) {
        const float before = (map.heightAt(x, y) - map.heightAt(x - step, y)) / step;
        const float after = (map.heightAt(x + step, y) - map.heightAt(x, y)) / step;
        worst = std::max(worst, std::fabs(after - before));
    }
    return worst;
}

}  // namespace

TEST_CASE("Ground curve: weights add up to one and flat ground stays exactly flat") {
    for (float t = 0.0f; t <= 1.0f; t += 0.1f) {
        const auto w = groundWeights(t);
        CHECK(w[0] + w[1] + w[2] + w[3] == doctest::Approx(1.0f).epsilon(1e-5));
        CHECK(std::min({w[0], w[1], w[2], w[3]}) >= 0.0f);
    }
    MapSettings s{32, 32, 1};
    s.flat = true;
    Map map(s);
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 32; ++x) {
            map.setGroundHeight(CellPos{x, y, 0}, 15.37f);
        }
    }
    for (float x = 0.0f; x < 31.0f; x += 0.37f) {
        CHECK(map.heightAt(x, 11.3f) == 15.37f);
    }
    CHECK(map.plainGround(CellPos{10, 10, 0}, 0.0001f));
}

TEST_CASE("Ground curve: open ground has no points or folds and never leaves the heights round it") {
    Map map(curveTestLand());
    curveTestFill(map);
    for (int row = 4; row < 44; row += 5) {
        const float y = static_cast<float>(row) + 0.3f;
        // Straight lines between corners would change the slope by up to 2 m a metre at once; the curve takes
        // the whole metre for it.
        CHECK(curveTestFold(map, 4.0f, 44.0f, y) < 0.4f);
    }
    for (float y = 3.1f; y < 44.0f; y += 1.7f) {
        for (float x = 3.1f; x < 44.0f; x += 0.7f) {
            float lo = 1.0e9f;
            float hi = -1.0e9f;
            for (int v = -1; v <= 2; ++v) {
                for (int u = -1; u <= 2; ++u) {
                    const float h = map.groundHeight(static_cast<int>(x) + u, static_cast<int>(y) + v);
                    lo = std::min(lo, h);
                    hi = std::max(hi, h);
                }
            }
            const float z = map.heightAt(x, y);
            CHECK(z >= lo - 1e-4f);
            CHECK(z <= hi + 1e-4f);
        }
    }
    CHECK_FALSE(map.plainGround(CellPos{20, 20, 0}, 0.01f));
}

TEST_CASE("Ground curve: firm ground keeps its corners and flat faces, and the land meets it without a step") {
    Map map(curveTestLand());
    curveTestFill(map);
    const CellPos c{20, 20, 0};
    CHECK(std::fabs(map.heightAt(20.0f, 20.0f) - map.groundHeight(20, 20)) > 0.001f);
    const size_t before = map.reshapedCorners().size();
    map.setFirm(c, Map::kFirmWorks, true);
    CHECK(map.firm(c));
    CHECK(map.reshapedCorners().size() > before);
    for (float fy = 0.0f; fy <= 1.0f; fy += 0.25f) {
        for (float fx = 0.0f; fx <= 1.0f; fx += 0.25f) {
            CHECK(map.heightAt(20.0f + fx, 20.0f + fy) == doctest::Approx(curveTestFlat(map, 20.0f + fx * 0.9999f, 20.0f + fy * 0.9999f)).epsilon(1e-4));
        }
    }
    // Across each of its edges the ground doesn't jump.
    for (float t = 0.0f; t <= 1.0f; t += 0.1f) {
        for (const auto& [x, y, dx, dy] : std::vector<std::array<float, 4>>{{20.0f, 20.0f + t, 1, 0}, {21.0f, 20.0f + t, 1, 0}, {20.0f + t, 20.0f, 0, 1}, {20.0f + t, 21.0f, 0, 1}}) {
            CHECK(std::fabs(map.heightAt(x - dx * 0.001f, y - dy * 0.001f) - map.heightAt(x + dx * 0.001f, y + dy * 0.001f)) < 0.01f);
        }
    }
    // Two reasons: it stays firm until both are gone.
    map.setFirm(c, Map::kFirmFloor, true);
    map.setFirm(c, Map::kFirmWorks, false);
    CHECK(map.firm(c));
    map.setFirm(c, Map::kFirmFloor, false);
    CHECK_FALSE(map.firm(c));
}

TEST_CASE("Ground curve: a dug pad is flat to its very edge, and the slope beside it is a curve") {
    Map map(curveTestLand());
    curveTestFill(map);
    std::vector<CellPos> pad;
    for (int y = 10; y < 16; ++y) {
        for (int x = 10; x < 16; ++x) {
            pad.push_back(CellPos{x, y, 0});
        }
    }
    map.levelCells(pad, 18.0f);
    for (float y = 10.0f; y <= 16.0f; y += 0.5f) {
        for (float x = 10.0f; x <= 16.0f; x += 0.5f) {
            CHECK(map.heightAt(x, y) == doctest::Approx(18.0f).epsilon(1e-5));
        }
    }
    CHECK(map.heightAt(16.3f, 13.0f) > 18.1f);  // the bank starts right at the pad's edge
    CHECK(curveTestFold(map, 18.0f, 40.0f, 13.0f) < 0.4f);
}

TEST_CASE("Ground curve: the map's edge keeps its corners, where the land outside joins it") {
    Map map(curveTestLand());
    curveTestFill(map);
    for (int k = 0; k < 48; ++k) {
        const float f = static_cast<float>(k);
        CHECK(map.landHeight(0.0f, f) == doctest::Approx(map.groundHeight(0, k)));
        CHECK(map.landHeight(f, 0.0f) == doctest::Approx(map.groundHeight(k, 0)));
        CHECK(map.landHeight(47.0f, f) == doctest::Approx(map.groundHeight(47, k)));
        CHECK(map.landHeight(f, 47.0f) == doctest::Approx(map.groundHeight(k, 47)));
    }
}

TEST_CASE("Ground curve: laid floors are firm, old dirt roads follow the land") {
    DefDatabase defs;
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(COLONY_DATA_DIR, defs, errors);
    Map map(curveTestLand());
    curveTestFill(map);
    Floors floors(map, defs);
    const CellPos a{12, 12, 0};
    const CellPos b{30, 30, 0};
    CHECK(floors.set(a, defs.idOf("Terrain", "Concrete")));
    CHECK(floors.set(b, defs.idOf("Terrain", "PackedDirt")));
    CHECK(map.firm(a));
    CHECK_FALSE(map.firm(b));
    CHECK(floors.set(a, DefId{}));
    CHECK_FALSE(map.firm(a));
}

TEST_CASE("Ground curve: the rock's drawn top is a curve too and stays on its straight edge") {
    Map map(curveTestLand());
    curveTestFill(map);
    for (int y = 20; y < 30; ++y) {
        for (int x = 20; x < 30; ++x) {
            map.setTerrain(CellPos{x, y, 0}, Terrain::Rock);
            map.setRockHeight(CellPos{x, y, 0}, 8.0f + static_cast<float>((x * 5 + y * 3) % 4));
        }
    }
    const TerrainDress plain;
    const float edge = 0.5f * (plain.rockCorner(map, 20, 24) + plain.rockCorner(map, 20, 25));
    CHECK(plain.rockTop(map, 20.0f, 24.5f) == doctest::Approx(edge).epsilon(1e-4));
    float worst = 0.0f;
    const float step = 0.05f;
    for (float x = 22.0f; x < 28.0f; x += step) {
        const float before = plain.rockTop(map, x, 25.3f) - plain.rockTop(map, x - step, 25.3f);
        const float after = plain.rockTop(map, x + step, 25.3f) - plain.rockTop(map, x, 25.3f);
        worst = std::max(worst, std::fabs(after - before) / step);
    }
    CHECK(worst < 0.3f);
}

TEST_CASE("Ground curve: a cliff keeps its foot and its lip") {
    MapSettings s{32, 32, 1};
    s.flat = true;
    Map map(s);
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 32; ++x) {
            map.setGroundHeight(CellPos{x, y, 0}, x < 16 ? 10.0f : 30.0f);
        }
    }
    CHECK(map.landHeight(15.0f, 12.5f) == 10.0f);
    CHECK(map.landHeight(14.0f, 12.5f) == 10.0f);
    CHECK(map.landHeight(16.0f, 12.5f) == 30.0f);
    CHECK(map.landHeight(15.5f, 12.5f) == doctest::Approx(20.0f));
    for (float x = 14.0f; x < 15.0f; x += 0.1f) {
        CHECK(map.landHeight(x, 12.5f) < 10.4f);  // a little rubble at the foot, never a ramp
    }
}
