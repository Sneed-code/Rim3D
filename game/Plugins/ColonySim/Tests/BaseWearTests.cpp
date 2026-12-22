#include "ColonySim/BaseWear.h"
#include "ColonySim/BigBase.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/GroundSurface.h"
#include "ColonySim/Map.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <chrono>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// How bases age (docs/design/base-wear.md).

#define BASEWEAR_REQUIRE(...) \
    do {                      \
        CHECK((__VA_ARGS__)); \
        if (!(__VA_ARGS__)) { \
            return;           \
        }                     \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> baseWearTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> baseWearTestSim(int size = 48) {
    SimSettings settings;
    settings.seed = 7;
    settings.mapSize = size;
    settings.flatMap = true;
    return std::make_unique<Sim>(settings, baseWearTestDefs());
}

Entity baseWearPut(Sim& sim, const char* def, CellPos c, const char* stuff) {
    const Entity made = sim.things().spawn(def, c);
    if (made != kNoEntity && stuff != nullptr) {
        sim.things().registry().emplace_or_replace<BuiltOf>(made, BuiltOf{sim.defs().idOf("Things", stuff)});
    }
    return made;
}

// A wall of `stuff` from x0 to x1 at y, nothing else near.
void baseWearRow(Sim& sim, int x0, int x1, int y, const char* stuff) {
    for (int x = x0; x <= x1; ++x) {
        baseWearPut(sim, "Wall", CellPos{x, y, 0}, stuff);
    }
}

// Tropical weather: it rains a third of the time, 28 C.
void baseWearDays(BaseWear& wear, int days, float rain = 0.5f, float outdoorC = 28.0f) {
    for (int h = 0; h < days * 24; ++h) {
        wear.hour(h % 3 == 0 ? rain : 0.0f, outdoorC);
    }
}

}  // namespace

TEST_CASE("BaseWear: the rules are in the data") {
    CHECK(baseWearTestDefs()->find("Rules", "BaseWearRules") != nullptr);
    CHECK(baseWearTestDefs()->find("Rules", "BaseWearRules")->number("soot.Campfire", 0.0) > 0.0);
}

TEST_CASE("BaseWear: a new wall is clean, a season shows and years show more; dry weather is kinder") {
    auto sim = baseWearTestSim();
    auto dry = baseWearTestSim();
    baseWearRow(*sim, 20, 26, 20, "BlocksGranite");
    baseWearRow(*dry, 20, 26, 20, "BlocksGranite");
    const CellPos c{23, 20, 0};
    CHECK(sim->baseWear().marksAt(c) == nullptr);
    sim->baseWear().hour(0.0f, 28.0f);
    BASEWEAR_REQUIRE(sim->baseWear().marksAt(c) != nullptr);
    CHECK(sim->baseWear().marksAt(c)->stain < 0.01f);
    CHECK(sim->baseWear().marksAt(c)->moss == doctest::Approx(0.0f));

    baseWearDays(sim->baseWear(), 15);
    baseWearDays(dry->baseWear(), 15, 0.0f);
    const WearMarks season = *sim->baseWear().marksAt(c);
    CHECK(season.stain > 0.2f);
    CHECK(season.stain < 0.6f);
    CHECK(season.moss > 0.05f);
    CHECK(dry->baseWear().marksAt(c)->stain < season.stain * 0.6f);
    CHECK(dry->baseWear().marksAt(c)->moss == doctest::Approx(0.0f));

    baseWearDays(sim->baseWear(), 165);
    CHECK(sim->baseWear().marksAt(c)->stain > 0.85f);
    CHECK(sim->baseWear().marksAt(c)->moss > season.moss * 2.0f);
}

TEST_CASE("BaseWear: moss likes shade and warmth, and stone and wood more than metal") {
    auto sim = baseWearTestSim();
    BaseWear& wear = sim->baseWear();
    // Two long walls three cells apart: the gap is shaded from the south, the far side of the south wall is not.
    baseWearRow(*sim, 10, 30, 20, "BlocksGranite");
    CHECK(wear.shadeAt(CellPos{20, 21, 0}) > wear.shadeAt(CellPos{20, 19, 0}) + 0.1f);
    baseWearRow(*sim, 10, 16, 30, "Steel");
    baseWearRow(*sim, 20, 26, 30, "BlocksGranite");
    baseWearRow(*sim, 30, 36, 30, "WoodLog");
    baseWearDays(wear, 60);
    const WearMarks* steel = wear.marksAt(CellPos{13, 30, 0});
    const WearMarks* stone = wear.marksAt(CellPos{23, 30, 0});
    const WearMarks* wood = wear.marksAt(CellPos{33, 30, 0});
    BASEWEAR_REQUIRE(steel != nullptr && stone != nullptr && wood != nullptr);
    CHECK(wear.stuffOf(sim->map().buildingAt(CellPos{13, 30, 0})) == WearStuff::Metal);
    CHECK(wear.stuffOf(sim->map().buildingAt(CellPos{33, 30, 0})) == WearStuff::Wood);
    CHECK(steel->moss < stone->moss * 0.4f);
    CHECK(steel->stain > stone->stain);
    CHECK(wood->moss > steel->moss);

    auto cold = baseWearTestSim();
    baseWearRow(*cold, 20, 26, 30, "BlocksGranite");
    baseWearDays(cold->baseWear(), 60, 0.5f, 2.0f);
    CHECK(cold->baseWear().marksAt(CellPos{23, 30, 0})->moss == doctest::Approx(0.0f));
}

TEST_CASE("BaseWear: inside walls stay clean of the weather, and roofs age") {
    auto sim = baseWearTestSim();
    // A 7 x 7 room with a wall across the middle; Rooms roofs it.
    for (int i = 10; i <= 16; ++i) {
        baseWearPut(*sim, "Wall", CellPos{i, 10, 0}, "BlocksGranite");
        baseWearPut(*sim, "Wall", CellPos{i, 16, 0}, "BlocksGranite");
        if (i > 10 && i < 16) {
            baseWearPut(*sim, "Wall", CellPos{10, i, 0}, "BlocksGranite");
            baseWearPut(*sim, "Wall", CellPos{16, i, 0}, "BlocksGranite");
            baseWearPut(*sim, "Wall", CellPos{i, 13, 0}, "BlocksGranite");
        }
    }
    for (int i = 0; i < 6000 && sim->map().roof(CellPos{13, 12, 0}) != Roof::Thin; ++i) {
        sim->step();
    }
    BASEWEAR_REQUIRE(sim->map().roof(CellPos{13, 12, 0}) == Roof::Thin);
    BaseWear& wear = sim->baseWear();
    baseWearDays(wear, 30);
    BASEWEAR_REQUIRE(wear.marksAt(CellPos{13, 13, 0}) != nullptr && wear.marksAt(CellPos{13, 10, 0}) != nullptr);
    CHECK(wear.marksAt(CellPos{13, 13, 0})->stain == doctest::Approx(0.0f));
    CHECK(wear.marksAt(CellPos{13, 10, 0})->stain > 0.3f);
    CHECK(wear.roofAgeAt(CellPos{13, 12, 0}) > 0.3f);
    CHECK(wear.dampAt(CellPos{13, 12, 0}) == doctest::Approx(0.0f));
    CHECK(wear.dampAt(CellPos{13, 18, 0}) > 0.0f);
}

TEST_CASE("BaseWear: feet wear floors and paths, and scuff doors") {
    auto sim = baseWearTestSim();
    BaseWear& wear = sim->baseWear();
    baseWearPut(*sim, "Door", CellPos{20, 20, 0}, "WoodLog");
    baseWearPut(*sim, "Wall", CellPos{19, 20, 0}, "WoodLog");
    baseWearPut(*sim, "Wall", CellPos{21, 20, 0}, "WoodLog");
    baseWearPut(*sim, "Wall", CellPos{25, 20, 0}, "WoodLog");
    const CellPos paved{20, 21, 0};
    sim->floors().set(paved, sim->defs().idOf("Terrain", "WoodFloor"));
    BASEWEAR_REQUIRE(sim->floors().at(paved).valid());
    const CellPos dirt{20, 19, 0};
    BASEWEAR_REQUIRE(wear.softGround(dirt));
    CHECK_FALSE(wear.softGround(paved));
    for (int i = 0; i < 40; ++i) {
        wear.passed(dirt);
        wear.passed(CellPos{20, 20, 0});
        wear.passed(paved);
    }
    CHECK(wear.groundAt(dirt).tread > 0.9f);
    CHECK(wear.groundAt(paved).tread > 0.0f);
    CHECK(wear.groundAt(paved).tread < 0.1f);
    BASEWEAR_REQUIRE(wear.marksAt(CellPos{20, 20, 0}) != nullptr && wear.marksAt(CellPos{19, 20, 0}) != nullptr);
    CHECK(wear.marksAt(CellPos{20, 20, 0})->touch > wear.marksAt(CellPos{19, 20, 0})->touch);
    CHECK(wear.marksAt(CellPos{19, 20, 0})->touch > 0.0f);
    CHECK(wear.marksAt(CellPos{25, 20, 0}) == nullptr);

    std::vector<float> paths;
    wear.writePaths(paths);
    BASEWEAR_REQUIRE(paths.size() == 48u * 48u);
    CHECK(paths[static_cast<size_t>(sim->map().index(dirt))] > 0.9f);
    CHECK(paths[static_cast<size_t>(sim->map().index(paved))] == doctest::Approx(0.0f));
    // The wet ground draws them.
    GroundSurface surface;
    surface.resetFrom(sim->map(), &sim->floors(), 1);
    surface.setWear(paths);
    CHECK(surface.wear(20, 19) > 0.9f);
    CHECK(surface.wornCells() >= 1);

    baseWearDays(wear, 8, 0.0f);
    CHECK(wear.groundAt(dirt).tread == doctest::Approx(0.0f));
    CHECK(wear.groundAt(paved).tread > 0.0f);  // a floor doesn't grow back
}

TEST_CASE("BaseWear: pawns that move leave the marks as the sim steps") {
    auto sim = baseWearTestSim();
    const Entity pawn = sim->things().spawn("Human", CellPos{10, 24, 0});
    BASEWEAR_REQUIRE(pawn != kNoEntity);
    BaseWear& wear = sim->baseWear();
    wear.step(1, 0.0f, 20.0f);
    CHECK(wear.groundAt(CellPos{10, 24, 0}).tread == doctest::Approx(0.0f));
    sim->things().registry().get<Position>(pawn).x += 1.0f;
    wear.step(2, 0.0f, 20.0f);
    CHECK(wear.groundAt(CellPos{11, 24, 0}).tread == doctest::Approx(wear.numbers().groundTread));
    wear.step(3, 0.0f, 20.0f);
    CHECK(wear.groundAt(CellPos{11, 24, 0}).tread == doctest::Approx(wear.numbers().groundTread));
}

TEST_CASE("BaseWear: flames blacken what is beside them") {
    auto sim = baseWearTestSim();
    BaseWear& wear = sim->baseWear();
    baseWearRow(*sim, 20, 30, 21, "BlocksGranite");
    const Entity camp = sim->things().spawn("Campfire", CellPos{22, 20, 0});
    BASEWEAR_REQUIRE(camp != kNoEntity && sim->things().registry().all_of<Fuel>(camp));
    sim->things().registry().get<Fuel>(camp).amount = 0.0f;
    baseWearDays(wear, 5, 0.0f);
    CHECK(wear.marksAt(CellPos{22, 21, 0})->soot == doctest::Approx(0.0f));
    sim->things().registry().get<Fuel>(camp).amount = 20.0f;
    baseWearDays(wear, 15, 0.0f);
    CHECK(wear.marksAt(CellPos{22, 21, 0})->soot > 0.3f);
    CHECK(wear.marksAt(CellPos{22, 21, 0})->soot <= 0.75f);
    CHECK(wear.marksAt(CellPos{28, 21, 0})->soot == doctest::Approx(0.0f));

    baseWearRow(*sim, 10, 12, 10, "WoodLog");
    baseWearPut(*sim, "Wall", CellPos{16, 10, 0}, "WoodLog");
    if (sim->fire().ignite(CellPos{11, 10, 0}, 1.0f, true)) {
        for (int m = 1; m <= 10; ++m) {
            wear.step(m * 60, 0.0f, 20.0f);
        }
        CHECK(wear.marksAt(CellPos{11, 10, 0})->soot > 0.1f);
        CHECK(wear.marksAt(CellPos{16, 10, 0}) == nullptr);
    }
}

TEST_CASE("BaseWear: repairs, cleaning and rebuilding take the marks off") {
    auto sim = baseWearTestSim();
    BaseWear& wear = sim->baseWear();
    baseWearRow(*sim, 20, 26, 20, "BlocksGranite");
    baseWearDays(wear, 60);
    const CellPos c{23, 20, 0};
    const float before = wear.marksAt(c)->stain;
    wear.mended(sim->map().buildingAt(c), 100, 400, false);
    const float half = wear.marksAt(c)->stain;
    CHECK(half < before * 0.5f);
    wear.mended(sim->map().buildingAt(c), 1, 400, true);
    CHECK(wear.marksAt(c)->stain < half * 0.5f);
    CHECK(wear.marksAt(CellPos{24, 20, 0})->stain == doctest::Approx(before).epsilon(0.1));

    for (int i = 0; i < 400; ++i) {
        wear.passed(CellPos{21, 19, 0});
    }
    const float touched = wear.marksAt(CellPos{21, 20, 0})->touch;
    CHECK(touched > 0.01f);
    wear.cleaned(CellPos{21, 19, 0});
    CHECK(wear.marksAt(CellPos{21, 20, 0})->touch < touched);

    sim->things().destroy(sim->map().buildingAt(CellPos{25, 20, 0}));
    CHECK(wear.marksAt(CellPos{25, 20, 0}) == nullptr);
    baseWearPut(*sim, "Wall", CellPos{25, 20, 0}, "BlocksGranite");
    wear.hour(0.0f, 20.0f);
    BASEWEAR_REQUIRE(wear.marksAt(CellPos{25, 20, 0}) != nullptr);
    CHECK(wear.marksAt(CellPos{25, 20, 0})->stain < 0.01f);
}

TEST_CASE("BaseWear: ruins were old before anyone came") {
    auto sim = baseWearTestSim();
    baseWearRow(*sim, 20, 24, 20, "BlocksGranite");
    sim->things().registry().emplace<Unowned>(sim->map().buildingAt(CellPos{22, 20, 0}));
    sim->baseWear().hour(0.0f, 20.0f);
    CHECK(sim->baseWear().marksAt(CellPos{22, 20, 0})->stain > 0.3f);
    CHECK(sim->baseWear().marksAt(CellPos{22, 20, 0})->moss > 0.1f);
    CHECK(sim->baseWear().marksAt(CellPos{21, 20, 0})->stain < 0.1f);
}

TEST_CASE("BaseWear: the texels carry the marks on past the end of a wall") {
    auto sim = baseWearTestSim();
    BaseWear& wear = sim->baseWear();
    std::vector<uint8_t> pieces;
    std::vector<uint8_t> ground;
    CHECK(wear.writeTexels(0, pieces, ground));
    CHECK_FALSE(wear.writeTexels(1, pieces, ground));
    baseWearRow(*sim, 20, 24, 20, "BlocksGranite");
    baseWearDays(wear, 30);
    BASEWEAR_REQUIRE(wear.writeTexels(0, pieces, ground));
    const auto at = [&](const std::vector<uint8_t>& t, int x, int y, int channel) {
        return static_cast<int>(t[static_cast<size_t>(sim->map().index(CellPos{x, y, 0})) * 4 + static_cast<size_t>(channel)]);
    };
    CHECK(at(pieces, 22, 20, 2) > 60);
    CHECK(at(pieces, 25, 20, 2) == doctest::Approx(at(pieces, 24, 20, 2)).epsilon(0.05));
    CHECK(at(pieces, 22, 24, 2) == 0);
    CHECK(at(ground, 22, 21, 1) > 0);
    CHECK(at(ground, 22, 20, 1) == 0);
    CHECK(at(ground, 22, 24, 1) == 0);
}

TEST_CASE("BaseWear: the materials know what each cell is made of from the start") {
    auto sim = baseWearTestSim();
    baseWearRow(*sim, 10, 12, 20, "BlocksGranite");
    baseWearRow(*sim, 13, 15, 20, "Steel");
    baseWearRow(*sim, 16, 18, 20, "WoodLog");
    baseWearPut(*sim, "Campfire", CellPos{30, 30, 0}, nullptr);
    sim->floors().set(CellPos{20, 21, 0}, sim->defs().idOf("Terrain", "WoodFloor"));
    sim->floors().set(CellPos{21, 21, 0}, sim->defs().idOf("Terrain", "StoneTile"), sim->defs().idOf("Things", "BlocksGranite"));
    std::vector<uint8_t> kinds;
    CHECK_FALSE(sim->baseWear().writeKinds(1, kinds));
    BASEWEAR_REQUIRE(sim->baseWear().writeKinds(0, kinds));
    const auto at = [&](int x, int y) { return static_cast<int>(kinds[static_cast<size_t>(sim->map().index(CellPos{x, y, 0}))]); };
    CHECK(at(11, 20) == 2);
    CHECK(at(14, 20) == 3);
    CHECK(at(17, 20) == 1);
    CHECK(at(30, 30) == 4);
    CHECK(at(20, 21) == 8);
    CHECK(at(21, 21) == 16);
    CHECK(at(5, 5) == 0);
}

TEST_CASE("BaseWear: marks are saved and go on the same after a load") {
    auto sim = baseWearTestSim();
    baseWearRow(*sim, 20, 26, 20, "BlocksGranite");
    sim->things().spawn("Human", CellPos{10, 24, 0});
    baseWearDays(sim->baseWear(), 20);
    sim->baseWear().passed(CellPos{23, 19, 0});
    sim->baseWear().step(1, 0.0f, 20.0f);
    SaveLoadResult result = loadSim(saveSim(*sim), baseWearTestDefs());
    Sim* loaded = result.sim.get();
    BASEWEAR_REQUIRE(loaded != nullptr);
    CHECK(loaded->stateHash() == sim->stateHash());
    BASEWEAR_REQUIRE(loaded->baseWear().marksAt(CellPos{23, 20, 0}) != nullptr);
    CHECK(loaded->baseWear().marksAt(CellPos{23, 20, 0})->stain == doctest::Approx(sim->baseWear().marksAt(CellPos{23, 20, 0})->stain));
    CHECK(loaded->baseWear().groundAt(CellPos{23, 19, 0}).tread > 0.0f);
    for (int i = 0; i < 300; ++i) {
        sim->step();
        loaded->step();
    }
    CHECK(loaded->stateHash() == sim->stateHash());

    std::string error;
    BaseWearState bad = sim->baseWear().state();
    bad.pieces.front().key = -1;
    CHECK_FALSE(sim->baseWear().restore(bad, error));
}

TEST_CASE("BaseWear: a floor that burnt and was taken up doesn't spoil the save") {
    // The path under it grew over to less than nothing for as long as the soot was there, and the save was refused (soak,
    // tropical swamp 256 seed 6 day 5).
    auto sim = baseWearTestSim();
    BaseWear& wear = sim->baseWear();
    const CellPos c{20, 21, 0};
    sim->floors().set(c, sim->defs().idOf("Terrain", "WoodFloor"));
    BASEWEAR_REQUIRE(sim->floors().at(c).valid());
    const bool lit = sim->fire().ignite(c, 1.0f, true);
    BASEWEAR_REQUIRE(lit);
    for (int m = 1; m <= 10; ++m) {
        wear.step(m * 60, 0.0f, 20.0f);
    }
    sim->floors().set(c, DefId{});
    BASEWEAR_REQUIRE(wear.softGround(c));
    BASEWEAR_REQUIRE(wear.groundAt(c).soot > 0.1f);
    baseWearDays(wear, 1, 0.0f);
    CHECK(wear.groundAt(c).tread >= 0.0f);
    const SaveLoadResult loaded = loadSim(saveSim(*sim), baseWearTestDefs());
    CHECK(loaded.error == "");
    CHECK(loaded.sim != nullptr);
}

TEST_CASE("BaseWear: a hundred-room base ages without being felt") {
    auto sim = baseWearTestSim(128);
    BigBaseSpec spec;
    spec.corner = CellPos{8, 8, 0};
    setUpBigBase(*sim, spec);
    BaseWear& wear = sim->baseWear();
    wear.hour(0.5f, 28.0f);
    CHECK(wear.pieceCount() > 1500);
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 10; ++i) {
        wear.hour(0.5f, 28.0f);
    }
    const double hourMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 10.0;
    std::vector<uint8_t> pieces;
    std::vector<uint8_t> ground;
    const auto writeStart = std::chrono::steady_clock::now();
    wear.writeTexels(0, pieces, ground);
    const double writeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - writeStart).count();
    MESSAGE("an hour's wear " << hourMs << " ms, its texture " << writeMs << " ms, " << wear.pieceCount() << " cells");
    CHECK(hourMs < 100.0);  // it is a few ms once a game hour; generous for a busy CI machine
}
