// What is drawn inside some buildings (InsideView.h, docs/design/lab-grave-art.md).

#include "ColonySim/Burials.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/InsideView.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// Exceptions are off, so doctest's REQUIRE can't be used: check, and leave the test on failure.
#define INS_REQUIRE(...)                  \
    do {                                   \
        const bool insOk = (__VA_ARGS__); \
        CHECK(insOk);                      \
        if (!insOk) {                      \
            return;                        \
        }                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> insDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

SimSettings insSettings() {
    SimSettings s;
    s.seed = 5;
    s.mapSize = 48;
    s.wildAnimals = 0;
    s.flatMap = true;
    s.checkpointEvery = 0;
    return s;
}

// The record the burial system keeps for a building, with this many in it.
Grave& insFill(Sim& sim, Entity building, int count) {
    Grave& g = sim.things().registry().get_or_emplace<Grave>(building);
    g.dead.assign(static_cast<size_t>(count), BuriedPerson{});
    return g;
}

int insCount(const std::vector<InsidePiece>& pieces, const std::string& start) {
    return static_cast<int>(std::count_if(pieces.begin(), pieces.end(), [&](const InsidePiece& p) { return p.mesh.compare(0, start.size(), start) == 0; }));
}

}  // namespace

TEST_CASE("Inside view: a body in the vat is drawn in four stages, where the vat's liquid is") {
    CHECK(vatStage(0.0) == 1);
    CHECK(vatStage(0.26) == 2);
    CHECK(vatStage(0.74) == 3);
    CHECK(vatStage(1.0) == 4);
    Sim sim(insSettings(), insDefs());
    const Entity north = sim.things().spawn("GrowthVat", CellPos{20, 20, 0});
    const Entity east = sim.things().spawn("GrowthVat", CellPos{30, 20, 0}, 1, Rot4::East);
    CHECK(insidePieces(sim).empty());
    entt::registry& reg = sim.things().registry();
    for (const Entity vat : {north, east}) {
        Facility& f = reg.get<Facility>(vat);
        f.mode = "MechBodyMedium";
        f.needed = 1000.0;
        f.progress = 600.0;
    }
    const std::vector<InsidePiece> pieces = insidePieces(sim);
    INS_REQUIRE(pieces.size() == 2);
    for (const InsidePiece& p : pieces) {
        CHECK(p.mesh == "VatBody_Medium_3");
        const Position& at = reg.get<Position>(p.building);
        CHECK(std::hypot(p.x - at.x, p.y - at.y) == doctest::Approx(0.285f));
        CHECK(p.z == doctest::Approx(0.45f));
        CHECK(p.scale == doctest::Approx(1.0f));
        CHECK(reg.get<Footprint>(p.building).rect().contains(CellPos{static_cast<int>(p.x), static_cast<int>(p.y), 0}));
    }
    CHECK(pieces[0].yaw == doctest::Approx(0.0f));
    CHECK(pieces[1].yaw == doctest::Approx(90.0f));
    CHECK(pieces[1].x < reg.get<Position>(east).x);  // turned as Unreal turns the vat itself
}

TEST_CASE("Inside view: wrapped bodies fill a mass grave layer by layer, and a closed one shows only earth") {
    Sim sim(insSettings(), insDefs());
    const Entity pit = sim.things().spawn("MassGrave", CellPos{20, 20, 0});
    const Position at = sim.things().registry().get<Position>(pit);
    CHECK(insidePieces(sim).empty());
    std::vector<InsidePiece> before;
    for (int count = 1; count <= 13; ++count) {
        insFill(sim, pit, count);
        const std::vector<InsidePiece> now = insidePieces(sim);
        CHECK(static_cast<int>(now.size()) == std::min(count, 12));
        for (size_t i = 0; i < before.size(); ++i) {  // those already there stay as they lie
            CHECK(now[i].mesh == before[i].mesh);
            CHECK(now[i].x == before[i].x);
            CHECK(now[i].yaw == before[i].yaw);
        }
        before = now;
    }
    for (size_t i = 0; i < before.size(); ++i) {
        CHECK(std::abs(before[i].x - at.x) <= 0.85f);
        CHECK(before[i].z < 0.5f);
        for (size_t k = 0; k < i; ++k) {
            const float apart = std::hypot(before[i].x - before[k].x, before[i].z - before[k].z);
            CHECK(apart > 0.25f);
        }
    }
    CHECK(insCount(before, "Shroud_A") < 12);
    insFill(sim, pit, 12).closed = true;
    const std::vector<InsidePiece> closed = insidePieces(sim);
    INS_REQUIRE(closed.size() == 1);
    CHECK(closed[0].mesh == "MassGraveFilled");
}

TEST_CASE("Inside view: up to four lie on a pyre, and burn with it; a grave of one's own shows nobody") {
    Sim sim(insSettings(), insDefs());
    const Entity pyre = sim.things().spawn("Pyre", CellPos{20, 20, 0});
    const Entity grave = sim.things().spawn("Grave", CellPos{30, 20, 0});
    insFill(sim, grave, 1);
    insFill(sim, pyre, 4);
    std::vector<InsidePiece> pieces = insidePieces(sim);
    CHECK(pieces.size() == 4);
    CHECK(insCount(pieces, "Shroud_") == 4);
    CHECK(std::all_of(pieces.begin(), pieces.end(), [&](const InsidePiece& p) { return p.building == pyre && p.mesh.find("Burnt") == std::string::npos; }));
    insFill(sim, pyre, 4).burning = true;
    pieces = insidePieces(sim);
    INS_REQUIRE(pieces.size() == 5);
    CHECK(pieces[0].mesh == "PyreBurning");
    CHECK(pieces[4].mesh.find("_Burnt") != std::string::npos);
}
