#include "ColonySim/GroundSurface.h"
#include "ColonySim/Map.h"

#include <doctest.h>

#include <vector>

using namespace colony;

namespace {

// A flat 20 x 20 field with a dip (10 cm unless said) at (10, 10); no bumps, so only the dip holds water.
GroundSurface groundSurfaceField(SurfaceKind kind = SurfaceKind::Soil, float dipM = 0.1f) {
    GroundSurfaceTuning tuning;
    tuning.microReliefM = 0.0f;
    GroundSurface surface(tuning);
    std::vector<float> ground(400, 1.0f);
    ground[10 * 20 + 10] = 1.0f - dipM;
    std::vector<SurfaceKind> kinds(400, kind);
    surface.reset(20, 20, ground, kinds, {}, 7);
    return surface;
}

}  // namespace

TEST_CASE("GroundSurface: rain fills a hollow, flat ground holds no puddle") {
    GroundSurface s = groundSurfaceField();
    CHECK(s.capacityMm(10, 10) > 80.0f);
    CHECK(s.capacityMm(3, 3) == doctest::Approx(0.0f));
    CHECK_FALSE(s.active());
    // Two game hours of rain (rainRate 0.5).
    for (int i = 0; i < 120; ++i) {
        s.step(60.0f, 0.5f, 26.0f);
    }
    CHECK(s.waterMm(10, 10) > 20.0f);
    CHECK(s.puddle(10, 10) > 0.2f);
    CHECK(s.puddle(3, 3) == doctest::Approx(0.0f));
    CHECK(s.active());
}

TEST_CASE("GroundSurface: puddles dry after the rain, faster on sand than on mud") {
    // A 3 cm dip and an hour of plain rain: none of them full to the brim.
    GroundSurface soil = groundSurfaceField(SurfaceKind::Soil, 0.03f);
    GroundSurface mud = groundSurfaceField(SurfaceKind::Mud, 0.03f);
    GroundSurface sand = groundSurfaceField(SurfaceKind::Sand, 0.03f);
    for (int i = 0; i < 60; ++i) {
        soil.step(60.0f, 0.5f, 26.0f);
        mud.step(60.0f, 0.5f, 26.0f);
        sand.step(60.0f, 0.5f, 26.0f);
    }
    CHECK(mud.waterMm(10, 10) > soil.waterMm(10, 10));
    CHECK(soil.waterMm(10, 10) > sand.waterMm(10, 10));
    // Twelve dry hours: soil and sand are dry again, mud still holds water.
    for (int i = 0; i < 720; ++i) {
        soil.step(60.0f, 0.0f, 26.0f);
        mud.step(60.0f, 0.0f, 26.0f);
        sand.step(60.0f, 0.0f, 26.0f);
    }
    CHECK(soil.waterMm(10, 10) == doctest::Approx(0.0f));
    CHECK(sand.waterMm(10, 10) == doctest::Approx(0.0f));
    CHECK(mud.waterMm(10, 10) > 1.0f);
    CHECK(soil.wetCells() == 0);
}

TEST_CASE("GroundSurface: no rain gets under a roof") {
    GroundSurface s = groundSurfaceField();
    s.setCovered(10, 10, true);
    for (int i = 0; i < 120; ++i) {
        s.step(60.0f, 1.0f, 26.0f);
    }
    CHECK(s.waterMm(10, 10) == doctest::Approx(0.0f));
}

TEST_CASE("GroundSurface: walking wears a track that holds water in its ruts and grows back") {
    GroundSurface s = groundSurfaceField();
    for (int i = 0; i < 40; ++i) {
        s.footstep(5.5f, 5.5f);
    }
    CHECK(s.wear(5, 5) > 0.9f);
    CHECK(s.capacityMm(5, 5) > 25.0f);
    CHECK(s.wornCells() == 1);
    for (int i = 0; i < 180; ++i) {
        s.step(60.0f, 0.5f, 26.0f);
    }
    CHECK(s.puddle(5, 5) > 0.1f);
    // Ten dry game days: the track has grown over.
    for (int day = 0; day < 10; ++day) {
        for (int i = 0; i < 24; ++i) {
            s.step(3600.0f, 0.0f, 26.0f);
        }
    }
    CHECK(s.wear(5, 5) == doctest::Approx(0.0f));
    CHECK(s.wornCells() == 0);
    CHECK_FALSE(s.active());
}

TEST_CASE("GroundSurface: walls and open water never hold puddles or tracks") {
    GroundSurface s = groundSurfaceField();
    s.setKind(10, 10, SurfaceKind::None);
    s.footstep(10.2f, 10.2f);
    for (int i = 0; i < 120; ++i) {
        s.step(60.0f, 1.0f, 26.0f);
    }
    CHECK(s.waterMm(10, 10) == doctest::Approx(0.0f));
    CHECK(s.wear(10, 10) == doctest::Approx(0.0f));
    // Rough stone and laid floors hold puddles but take no tracks.
    s.setKind(4, 4, SurfaceKind::Hard);
    s.footstep(4.5f, 4.5f);
    CHECK(s.wear(4, 4) == doctest::Approx(0.0f));
}

TEST_CASE("GroundSurface: texels carry puddle, wear, own mud and damp") {
    GroundSurface s = groundSurfaceField(SurfaceKind::Mud);
    for (int i = 0; i < 20; ++i) {
        s.footstep(2.5f, 2.5f);
    }
    for (int i = 0; i < 180; ++i) {
        s.step(60.0f, 1.0f, 26.0f);
    }
    std::vector<uint8_t> texels(20 * 20 * 4);
    s.writeTexels(texels.data(), 0, 20);
    const uint8_t* hollow = &texels[(10 * 20 + 10) * 4];
    CHECK(hollow[0] == 255);  // B: the ground is mud
    CHECK(hollow[2] > 50);    // R: puddle
    CHECK(hollow[3] > 200);   // A: damp
    const uint8_t* track = &texels[(2 * 20 + 2) * 4];
    CHECK(track[1] > 120);    // G: worn
}

TEST_CASE("GroundSurface: bumps scatter puddles over flat ground, the same for the same seed") {
    GroundSurfaceTuning tuning;
    std::vector<float> ground(64 * 64, 0.0f);
    std::vector<SurfaceKind> kinds(64 * 64, SurfaceKind::Soil);
    GroundSurface a(tuning);
    GroundSurface b(tuning);
    a.reset(64, 64, ground, kinds, {}, 42);
    b.reset(64, 64, ground, kinds, {}, 42);
    int holding = 0;
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            CHECK(a.capacityMm(x, y) == b.capacityMm(x, y));
            holding += a.capacityMm(x, y) > 5.0f ? 1 : 0;
        }
    }
    // Some of the field, not all of it.
    CHECK(holding > 64 * 64 / 10);
    CHECK(holding < 64 * 64 * 7 / 10);
}

TEST_CASE("GroundSurface: reads kinds and roofs from a map") {
    MapSettings settings;
    settings.width = 16;
    settings.height = 16;
    settings.flat = true;
    Map map(settings);
    map.setTerrain(CellPos{3, 3, 0}, Terrain::Mud);
    map.setTerrain(CellPos{4, 3, 0}, Terrain::Water);
    GroundSurface s;
    s.resetFrom(map, nullptr, 1);
    CHECK(s.kind(3, 3) == SurfaceKind::Mud);
    CHECK(s.kind(4, 3) == SurfaceKind::None);
    CHECK(s.width() == 16);
}
