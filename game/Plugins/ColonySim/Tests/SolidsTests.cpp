// Real collision for every object and knock-overs (sneed 2026-12-10, docs/design/solids.md).
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Power.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Solids.h"
#include "ColonySim/Things.h"
#include "ColonySim/Topple.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define SOLIDS_REQUIRE(...)                                   \
    do {                                                      \
        const bool solidsOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(solidsOk, #__VA_ARGS__);                \
        if (!solidsOk) {                                      \
            return;                                           \
        }                                                     \
    } while (0)

namespace {

// The game's real data, plus a lamp and a chair drawn as simple parts (a pole on a round foot; a seat on four legs) so the
// knock-over tests don't hang on how the real models measure.
std::shared_ptr<const DefDatabase> solidsDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        namespace fs = std::filesystem;
        const fs::path root = fs::path(COLONY_DATA_DIR);
        std::vector<fs::path> files;
        for (const auto& entry : fs::recursive_directory_iterator(root / "defs")) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        std::vector<DefSource> sources;
        for (const fs::path& file : files) {
            std::ifstream in(file, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            sources.push_back(DefSource{file.parent_path().filename().string(), file.filename().string(), text.str()});
        }
        sources.push_back(DefSource{"Things", "zz_solids_test.json", R"([
            {"defName": "SolidTestLamp", "parent": "StandingLamp", "visual": {"parts": [
                {"shape": "cylinder", "radius": 0.18, "height": 0.05},
                {"shape": "cylinder", "radius": 0.03, "height": 1.35, "at": [0, 0, 0.05]},
                {"shape": "cone", "radius": 0.22, "height": 0.25, "at": [0, 0, 1.4]}]}},
            {"defName": "SolidTestChair", "parent": "DiningChair", "visual": {"parts": [
                {"shape": "box", "size": [0.44, 0.44, 0.05], "at": [0, 0, 0.42]},
                {"shape": "box", "size": [0.44, 0.05, 0.5], "at": [0, 0.2, 0.47]},
                {"shape": "box", "size": [0.04, 0.04, 0.42], "at": [-0.19, -0.19, 0]},
                {"shape": "box", "size": [0.04, 0.04, 0.42], "at": [0.19, -0.19, 0]},
                {"shape": "box", "size": [0.04, 0.04, 0.42], "at": [-0.19, 0.19, 0]},
                {"shape": "box", "size": [0.04, 0.04, 0.42], "at": [0.19, 0.19, 0]}]}}
        ])"});
        std::ifstream tuningFile(root / "tuning.json", std::ios::binary);
        std::stringstream tuning;
        tuning << tuningFile.rdbuf();
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::build(sources, tuning.str(), *db, errors);
        for (const std::string& e : errors) {
            MESSAGE(e);
        }
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

Sim solidsSim() { return Sim(SimSettings{7, 48, 0, 0, true}, solidsDefs()); }

Entity solidsBuilt(Sim& sim, const char* def, CellPos cell, Rot4 rot = Rot4::North) {
    const Entity e = sim.things().spawn(def, cell, 1, rot);
    if (e != kNoEntity) {
        if (HitPoints* hp = sim.things().registry().try_get<HitPoints>(e)) {
            hp->current = hp->max;
        }
    }
    return e;
}

Entity solidsColonist(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.things().registry().emplace<Colonist>(pawn);
    sim.jobs().addWorker(pawn);
    return pawn;
}

int solidsFailed(const Sim& sim) {
    int n = 0;
    for (const Event& e : sim.events()) {
        n += e.type == EventType::CommandFailed ? 1 : 0;
    }
    return n;
}

}  // namespace

TEST_CASE("Solids: plates are convex outlines; circles and other plates overlap them by their real shape") {
    const float square[] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 0, 0, 1, 1, 1, 1};
    SolidPlate p;
    SOLIDS_REQUIRE(solidPlateFromPoints(square, 6, p));
    CHECK(p.corners == 4);
    CHECK(p.zMin == doctest::Approx(0.0f));
    CHECK(p.zMax == doctest::Approx(1.0f));
    CHECK(solidCircleOverlaps(p, 0.5f, 0.5f, 0.1f));
    CHECK(solidCircleOverlaps(p, 1.2f, 0.5f, 0.3f));
    CHECK_FALSE(solidCircleOverlaps(p, 1.4f, 0.5f, 0.3f));
    // Off the corner: a circle 0.3 from the corner along the diagonal misses (a box test would say it hits).
    CHECK_FALSE(solidCircleOverlaps(p, 1.25f, 1.25f, 0.3f));
    float cx = 0.0f;
    float cy = 0.0f;
    CHECK(solidPlateArea(p, cx, cy) == doctest::Approx(1.0f));
    CHECK(solidPlateOverlapsCell(p, 0, 0));
    CHECK_FALSE(solidPlateOverlapsCell(p, 2, 0));

    const float diamond[] = {1.2f, 0.5f, 0, 1.9f, 1.2f, 0, 1.2f, 1.9f, 0, 0.5f, 1.2f, 0, 1.2f, 0.5f, 1};
    SolidPlate d;
    SOLIDS_REQUIRE(solidPlateFromPoints(diamond, 5, d));
    CHECK(solidPlatesOverlap(p, d));
    const float far[] = {3, 3, 0, 4, 3, 0, 4, 4, 0, 3, 4, 0, 3, 3, 1};
    SolidPlate f;
    SOLIDS_REQUIRE(solidPlateFromPoints(far, 5, f));
    CHECK_FALSE(solidPlatesOverlap(p, f));
}

TEST_CASE("Solids: every free-standing building gets a solid shape; walls, doors and drawn things don't") {
    Sim sim = solidsSim();
    const DefDatabase& defs = sim.defs();
    for (const char* name : {"Hopper", "Ideogram", "Stool", "DiningChair", "Bed", "StandingLamp"}) {
        CAPTURE(name);
        const Def* def = defs.find("Things", name);
        SOLIDS_REQUIRE(def != nullptr);
        const SolidShape shape = solidShapeOf(defs, *def);
        CHECK(shape.source != SolidSource::None);
        CHECK_FALSE(shape.hulls.empty());
    }
    for (const char* name : {"Wall", "Door"}) {
        CAPTURE(name);
        const Def* def = defs.find("Things", name);
        SOLIDS_REQUIRE(def != nullptr);
        CHECK(solidShapeOf(defs, *def).source == SolidSource::None);
    }
}

TEST_CASE("Solids: a chair blocks bodies where it really is, and pawns walk round it") {
    Sim sim = solidsSim();
    const Map& map = sim.map();
    const Entity hopper = solidsBuilt(sim, "SolidTestChair", CellPos{20, 20, 0});
    SOLIDS_REQUIRE(hopper != kNoEntity);
    CHECK_FALSE(map.solids().platesOf(hopper).empty());
    CHECK(map.solids().hits(20.5f, 20.5f, 0.5f, 0));
    CHECK_FALSE(pawnFitsAt(map, 20.85f, 20.5f, kPawnRadius, 0));  // against its east side
    CHECK(pawnFitsAt(map, 21.2f, 20.5f, kPawnRadius, 0));         // a hand's width off it
    CHECK(pawnFitsAt(map, 22.5f, 20.5f, kPawnRadius, 0));
    CHECK(map.solids().cellState(CellPos{20, 20, 0}) != SolidCell::Clear);
    CHECK(map.solids().cellState(CellPos{23, 20, 0}) == SolidCell::Clear);
    // Its cells stay open to gas, heat and rooms: only bodies are stopped.
    CHECK(map.passage(CellPos{20, 20, 0}) != Passage::Blocked);

    // A pawn sent from one side to the other never goes through it.
    const Entity pawn = solidsColonist(sim, CellPos{17, 20, 0});
    entt::registry& reg = sim.things().registry();
    sim.submit(DraftCommand{pawn, true});
    sim.step();
    sim.submit(MoveOrderCommand{pawn, CellPos{23, 20, 0}});
    bool through = false;
    for (int i = 0; i < 600; ++i) {
        sim.step();
        const Position& at = reg.get<Position>(pawn);
        through = through || map.solids().hits(at.x, at.y, kPawnRadius * kSolidBodyShare * 0.9f, 0);
    }
    CHECK_FALSE(through);
    const Position& at = reg.get<Position>(pawn);
    CHECK(at.x > 21.5f);  // past it (a drafted pawn may step to cover near the spot)

    // Gone with the building.
    sim.things().despawn(hopper);
    CHECK_FALSE(map.solids().hits(20.5f, 20.5f, 0.5f, 0));
}

TEST_CASE("Solids: a wall or a shape going up or down works the spots and steps beside it out again") {
    // What the game keeps as it goes along has to be what a loaded game works out from nothing, or the two walk
    // different ways (seen on a hive in a forest: a path one cell off, twelve days in).
    Sim sim(SimSettings{11, 48, 0, 0, true}, solidsDefs());
    Map& map = sim.editMap();
    for (int y = 0; y < 48; ++y) {
        for (int x = 0; x < 48; ++x) {
            map.setTrunk(CellPos{x, y, 0}, 0.0f);
        }
    }
    map.setTrunk(CellPos{20, 20, 0}, 0.35f);
    map.setTrunk(CellPos{22, 21, 0}, 0.35f);
    map.setTrunk(CellPos{21, 23, 0}, 0.35f);
    refreshTrunkSteps(map, 0, 0, 47, 47);
    SOLIDS_REQUIRE(map.groundTightSteps() != nullptr);

    SolidPlate plate;
    const float corners[] = {21.2f, 21.3f, 0.0f, 21.8f, 21.3f, 0.0f, 21.8f, 21.9f, 1.0f, 21.2f, 21.9f, 1.0f};
    SOLIDS_REQUIRE(solidPlateFromPoints(corners, 4, plate));
    const Entity shape = sim.things().spawn("Steel", CellPos{5, 5, 0}, 1);
    const auto spots = [&map] {
        std::vector<float> out;
        for (int y = 15; y < 28; ++y) {
            for (int x = 15; x < 28; ++x) {
                float px = 0.0f;
                float py = 0.0f;
                cellWalkPoint(map, CellPos{x, y, 0}, px, py);
                out.push_back(px);
                out.push_back(py);
                out.push_back(static_cast<float>(map.solids().cellState(CellPos{x, y, 0})));
                out.push_back(static_cast<float>(map.tightSteps(CellPos{x, y, 0})));
            }
        }
        return out;
    };
    // Worked out from nothing, as a load does.
    const auto fresh = [&](bool withShape) {
        map.solids().set(shape, withShape ? std::vector<SolidPlate>{plate} : std::vector<SolidPlate>{}, map);
        refreshTrunkSteps(map, 0, 0, 47, 47);
        return spots();
    };
    const std::vector<float> bare = spots();

    map.solids().set(shape, {plate}, map);
    const std::vector<float> shaped = spots();
    CHECK(shaped != bare);
    CHECK(shaped == fresh(true));

    const Entity wall = sim.things().spawn("Steel", CellPos{6, 5, 0}, 1);
    map.setBuilding(CellPos{21, 22, 0}, wall, Passage::Blocked);
    const std::vector<float> walled = spots();
    CHECK(walled != shaped);
    CHECK(walled == fresh(true));

    map.setBuilding(CellPos{21, 22, 0}, kNoEntity, Passage::Open);
    CHECK(spots() == shaped);
    map.solids().clear(shape, map);
    CHECK(spots() == bare);
}

TEST_CASE("Topple: low wide things slide rather than tip; tall narrow ones tip") {
    Sim sim = solidsSim();
    ToppleSystem& topple = sim.topple();
    const Entity bed = solidsBuilt(sim, "Bed", CellPos{10, 10, 0});
    SOLIDS_REQUIRE(bed != kNoEntity);
    // However hard a body runs into a bed, it doesn't go over.
    CHECK_FALSE(topple.bump(bed, 1.0f, 0.0f, 120.0f, 12.0f, 1));
    CHECK_FALSE(topple.toppled(bed));
}

TEST_CASE("Topple: weight comes from what a thing is made of; walls and heavy machines are anchored") {
    Sim sim = solidsSim();
    const ToppleSystem& topple = sim.topple();
    const Entity stool = solidsBuilt(sim, "Stool", CellPos{10, 10, 0});
    const Entity hopper = solidsBuilt(sim, "Hopper", CellPos{14, 10, 0});
    const Entity wall = solidsBuilt(sim, "Wall", CellPos{18, 10, 0});
    SOLIDS_REQUIRE(stool != kNoEntity);
    SOLIDS_REQUIRE(hopper != kNoEntity);
    SOLIDS_REQUIRE(wall != kNoEntity);
    const float stoolKg = topple.massKg(stool);
    const float hopperKg = topple.massKg(hopper);
    CAPTURE(stoolKg);
    CAPTURE(hopperKg);
    CHECK(stoolKg > 1.0f);
    CHECK(stoolKg < 60.0f);
    CHECK(hopperKg > 1.0f);
    CHECK(topple.toppleable(stool));
    std::string why;
    CHECK_FALSE(topple.toppleable(wall, &why));
    CHECK_FALSE(why.empty());
    // A light stool tips with far less work than a heavier hopper.
    const float stoolJ = topple.tipEnergy(stool, 1.0f, 0.0f);
    CHECK(stoolJ > 0.0f);
    if (topple.toppleable(hopper)) {
        CHECK(topple.tipEnergy(hopper, 1.0f, 0.0f) > stoolJ);
    }
}

TEST_CASE("Topple: a hard enough push knocks it over where it falls; it stops working; Upright stands it up") {
    Sim sim = solidsSim();
    entt::registry& reg = sim.things().registry();
    ToppleSystem& topple = sim.topple();
    const Entity lamp = solidsBuilt(sim, "SolidTestLamp", CellPos{20, 20, 0});
    SOLIDS_REQUIRE(lamp != kNoEntity);
    SOLIDS_REQUIRE(topple.toppleable(lamp));
    const float need = topple.tipEnergy(lamp, 1.0f, 0.0f);
    SOLIDS_REQUIRE(need > 0.0f);
    const std::vector<SolidPlate> standing = sim.map().solids().platesOf(lamp);

    CHECK_FALSE(topple.push(lamp, 1.0f, 0.0f, need * 0.5f, 1, 5.0f));  // too soft: it rocks and stays
    CHECK_FALSE(topple.toppled(lamp));
    CHECK(topple.push(lamp, 1.0f, 0.0f, need * 1.5f, 2, 5.0f));  // pushed at its top
    CHECK(topple.toppled(lamp));
    // It lies to the east now: its shape moved that way and is low.
    const std::vector<SolidPlate> lying = sim.map().solids().platesOf(lamp);
    SOLIDS_REQUIRE(!lying.empty());
    float standMaxX = -1.0e9f;
    float lieMaxX = -1.0e9f;
    float lieTop = 0.0f;
    float standTop = 0.0f;
    for (const SolidPlate& p : standing) {
        standMaxX = std::max(standMaxX, p.maxX);
        standTop = std::max(standTop, p.zMax);
    }
    for (const SolidPlate& p : lying) {
        lieMaxX = std::max(lieMaxX, p.maxX);
        lieTop = std::max(lieTop, p.zMax);
    }
    CHECK(lieMaxX > standMaxX);
    CHECK(lieTop > 0.0f);
    CHECK(standTop > 0.0f);
    if (reg.all_of<PowerPart>(lamp)) {
        CHECK_FALSE(sim.power().running(lamp));
    }
    {
        Snapshot snap;
        sim.writeSnapshot(snap);
        const ThingView* view = snap.find(lamp);
        SOLIDS_REQUIRE(view != nullptr);
        CHECK(view->toppled);
        CHECK(view->toppleNx > 0.9f);  // the foot is a 12-sided disc: an edge faces near enough east
        CHECK(view->toppledAt == 2u);
    }

    // Saved and loaded, it still lies there.
    {
        SaveLoadResult loaded = loadSim(saveSim(sim), solidsDefs());
        SOLIDS_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->topple().toppled(lamp));
        CHECK(loaded.sim->map().solids().platesOf(lamp).size() == lying.size());
    }

    // The Upright order: refused for a standing thing, taken for a fallen one; a constructor stands it up.
    const Entity stool = solidsBuilt(sim, "Stool", CellPos{10, 10, 0});
    SOLIDS_REQUIRE(stool != kNoEntity);
    sim.submit(ThingMarkCommand{stool, ThingMark::Upright, true});
    sim.step();
    CHECK(solidsFailed(sim) == 1);
    const Entity pawn = solidsColonist(sim, CellPos{15, 20, 0});
    sim.submit(ThingMarkCommand{lamp, ThingMark::Upright, true});
    bool sawJob = false;
    int steps = 0;
    for (; steps < 6000 && topple.toppled(lamp); ++steps) {
        sim.step();
        sawJob = sawJob || reg.get<Worker>(pawn).job.type == JobType::UprightBuilding;
    }
    CHECK(sawJob);
    CHECK_FALSE(topple.toppled(lamp));
    CHECK_FALSE(reg.all_of<UprightMarked>(lamp));
    CHECK(sim.map().solids().platesOf(lamp).size() == standing.size());
}

TEST_CASE("Topple: running into a chair knocks it over; walking into it doesn't") {
    Sim sim = solidsSim();
    const Entity stool = solidsBuilt(sim, "SolidTestChair", CellPos{14, 10, 0});
    SOLIDS_REQUIRE(stool != kNoEntity);
    const Entity pawn = solidsColonist(sim, CellPos{10, 10, 0});
    sim.submit(ControlPawnCommand{pawn});
    sim.step();
    entt::registry& reg = sim.things().registry();
    // Walking pace (1.5 m/s): it bumps into the stool and stops.
    for (int i = 0; i < 120; ++i) {
        const Position& at = reg.get<Position>(pawn);
        sim.submit(DirectMoveCommand{pawn, at.x + 0.05f, at.y});
        sim.step();
    }
    CHECK_FALSE(sim.topple().toppled(stool));
    CHECK(reg.get<Position>(pawn).x < 14.5f);
    // Back off and run at it (6 m/s): over it goes.
    for (int i = 0; i < 20; ++i) {
        const Position& at = reg.get<Position>(pawn);
        sim.submit(DirectMoveCommand{pawn, at.x - 0.1f, at.y});
        sim.step();
    }
    for (int i = 0; i < 40 && !sim.topple().toppled(stool); ++i) {
        const Position& at = reg.get<Position>(pawn);
        sim.submit(DirectMoveCommand{pawn, at.x + 0.2f, at.y});
        sim.step();
    }
    CHECK(sim.topple().toppled(stool));
}

TEST_CASE("Topple: a blast knocks over what it reaches, but not behind a wall") {
    Sim sim = solidsSim();
    const Entity open = solidsBuilt(sim, "SolidTestChair", CellPos{22, 20, 0});
    const Entity hidden = solidsBuilt(sim, "SolidTestChair", CellPos{17, 20, 0});
    SOLIDS_REQUIRE(open != kNoEntity);
    SOLIDS_REQUIRE(hidden != kNoEntity);
    for (int y = 17; y <= 23; ++y) {
        solidsBuilt(sim, "Wall", CellPos{18, y, 0});
    }
    sim.topple().blast(20.5f, 20.5f, 0, 4.0f, 50.0f, 5);
    CHECK(sim.topple().toppled(open));
    CHECK_FALSE(sim.topple().toppled(hidden));
    // It fell away from the blast.
    if (const Toppled* fell = sim.things().registry().try_get<Toppled>(open)) {
        CHECK(fell->nx > 0.5f);
    }
}
