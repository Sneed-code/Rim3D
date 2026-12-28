// Built city roads and pavements (docs/design/roads.md, sneed 2026-12-15): the network and its junctions, the cells
// each zone takes, the floors planned for colonists, lanes, blasts and repair, saves.
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Roads.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define ROAD_REQUIRE(...)      \
    do {                       \
        CHECK(__VA_ARGS__);    \
        if (!(__VA_ARGS__)) {  \
            return;            \
        }                      \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> roadsDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

bool roadsFailed(const Sim& sim) {
    return std::any_of(sim.events().begin(), sim.events().end(), [](const Event& e) { return e.type == EventType::CommandFailed; });
}

RoadCommand roadPlan(const std::string& kind, std::vector<float> points) {
    RoadCommand c;
    c.action = RoadAction::Plan;
    c.kind = kind;
    c.points = std::move(points);
    return c;
}

// Lays every road cell's floor at once, as if colonists had built it.
void roadsLayAll(Sim& sim) {
    for (const int i : sim.roads().cells()) {
        const CellPos c = sim.map().cellAt(i);
        const Entity site = sim.construction().siteAt(c);
        if (site != kNoEntity) {
            std::string ignored;
            sim.construction().cancel(site, ignored);
        }
        DefId stuff;
        const DefId floor = sim.roads().floorWanted(c, &stuff);
        sim.floors().set(c, floor, stuff);
    }
}

}  // namespace

TEST_CASE("Roads: a street's cells are its 7 m carriageway with 2 m pavements, and colonists get its floors to lay") {
    Sim sim(SimSettings{11, 64, 0, 0, true}, roadsDefs());
    sim.submit(roadPlan("Street", {6.0f, 30.0f, 50.0f, 30.0f}));
    sim.step();
    ROAD_REQUIRE(!roadsFailed(sim));
    const Roads& roads = sim.roads();
    ROAD_REQUIRE(roads.segments().size() == 1);
    // A 7 m street lies on cell middles: y 30.5 +- 3.5 is cells 27..33, pavements 25..26 and 34..35.
    for (int y = 22; y <= 38; ++y) {
        const RoadZone z = roads.zoneAt(CellPos{28, y, 0});
        INFO("y " << y);
        if (y >= 27 && y <= 33) {
            CHECK(z == RoadZone::Carriageway);
        } else if ((y >= 25 && y <= 26) || (y >= 34 && y <= 35)) {
            CHECK(z == RoadZone::Pavement);
        } else {
            CHECK(z == RoadZone::None);
        }
    }
    // Floor plans: asphalt on the carriageway, paved tile on the pavement.
    const Entity carriage = sim.construction().siteAt(CellPos{28, 30, 0});
    const Entity walk = sim.construction().siteAt(CellPos{28, 25, 0});
    ROAD_REQUIRE(carriage != kNoEntity);
    ROAD_REQUIRE(walk != kNoEntity);
    CHECK(sim.construction().isFloorPlan(carriage));
    CHECK(roads.floorWanted(CellPos{28, 30, 0}) == sim.defs().idOf("Terrain", "RoadAsphalt"));
    CHECK(roads.floorWanted(CellPos{28, 25, 0}) == sim.defs().idOf("Terrain", "PavedTile"));
    CHECK_FALSE(roads.segments()[0].complete());
    // Built: the segment is complete.
    roadsLayAll(sim);
    sim.step();
    CHECK(sim.roads().segments()[0].complete());
    // Drawn as road now: the pavement stands a kerb over the ground, the carriageway on it.
    CHECK(sim.roads().drawnAsRoad(CellPos{28, 30, 0}));
    CHECK(sim.roads().raiseAt(CellPos{28, 25, 0}) == doctest::Approx(Roads::kKerbHeight));
    CHECK(sim.roads().raiseAt(CellPos{28, 30, 0}) == 0.0f);
    // Walking: the carriageway costs extra, the pavement nothing.
    CHECK(roads.walkCosts()[sim.map().index(CellPos{28, 30, 0})] == Roads::kCarriagewayCost);
    CHECK(roads.walkCosts()[sim.map().index(CellPos{28, 25, 0})] == 0);
}

TEST_CASE("Roads: a road that ends on another's middle makes a T junction with kerbed corners and crossings") {
    Sim sim(SimSettings{12, 96, 0, 0, true}, roadsDefs());
    sim.submit(roadPlan("Street", {6.0f, 30.0f, 80.0f, 30.0f}));
    sim.step();
    sim.submit(roadPlan("Street", {40.0f, 31.0f, 40.0f, 80.0f}));
    sim.step();
    ROAD_REQUIRE(!roadsFailed(sim));
    const Roads& roads = sim.roads();
    int live = 0;
    for (const RoadSegment& s : roads.segments()) live += s.from >= 0 ? 1 : 0;
    CHECK(live == 3);  // the first road split in two at the junction
    const RoadNode* junction = nullptr;
    for (const RoadNode& n : roads.nodes()) {
        if (n.segments.size() == 3) junction = &n;
    }
    ROAD_REQUIRE(junction != nullptr);
    CHECK(junction->at.x == doctest::Approx(40.5f));
    CHECK(junction->at.y == doctest::Approx(30.5f));
    CHECK(junction->corners.size() == 3);
    CHECK(junction->area.size() >= 8);
    // The middle of the junction is carriageway; the two corners on the side road's side have a pavement curve.
    CHECK(roads.zoneAt(CellPos{40, 30, 0}) == RoadZone::Carriageway);
    CHECK(roads.nodeAt(CellPos{40, 30, 0}) == junction->id);
    // The far side of the main road (no side road there) is still straight pavement.
    CHECK(roads.zoneAt(CellPos{40, 25, 0}) == RoadZone::Pavement);
    // Each arm stops short of the corner (its trim) and has a zebra crossing just past it.
    for (const RoadSegment& s : roads.segments()) {
        if (s.from < 0) continue;
        const bool atStart = s.from == junction->id;
        CHECK((atStart ? s.trimStart : s.trimEnd) > 3.0f);
        CHECK(s.autoCrossings.size() == 1);
    }
    int crossings = 0;
    for (const int i : roads.cells()) crossings += roads.zoneAt(sim.map().cellAt(i)) == RoadZone::Crossing ? 1 : 0;
    CHECK(crossings >= 3 * 7 * 2);  // three arms, 7 m wide, about 3 m long
    // Walking across at a crossing costs nothing extra.
    for (const int i : roads.cells()) {
        if (roads.zoneAt(sim.map().cellAt(i)) == RoadZone::Crossing) CHECK(roads.walkCosts()[i] == 0);
    }
}

TEST_CASE("Roads: lanes keep to the right, and a drive follows the network") {
    Sim sim(SimSettings{13, 96, 0, 0, true}, roadsDefs());
    sim.submit(roadPlan("Avenue", {6.0f, 30.0f, 80.0f, 30.0f}));
    sim.step();
    sim.submit(roadPlan("Avenue", {40.0f, 30.0f, 40.0f, 80.0f}));
    sim.step();
    ROAD_REQUIRE(!roadsFailed(sim));
    const Roads& roads = sim.roads();
    // The avenue runs east (+x) from its first point: south of the line (right of east) goes east.
    const RoadLane south = roads.laneAt(RoadVec{20.0f, 28.0f});
    const RoadLane north = roads.laneAt(RoadVec{20.0f, 32.0f});
    ROAD_REQUIRE(south.segment >= 0);
    CHECK(south.heading.x > 0.9f);
    CHECK(north.heading.x < -0.9f);
    CHECK(south.speedKmh == doctest::Approx(60.0f));
    // Four lanes: two each way, the outer one further from the line.
    CHECK(roads.laneAt(RoadVec{20.0f, 29.0f}).lane == 0);
    CHECK(roads.laneAt(RoadVec{20.0f, 25.0f}).lane == 1);
    // From the west end to the north road: east along the avenue, then north, on the right.
    std::vector<RoadVec> drive;
    CHECK(roads.route(RoadVec{10.0f, 28.0f}, RoadVec{38.0f, 70.0f}, drive));
    ROAD_REQUIRE(drive.size() > 20);
    CHECK(drive.front().y < 30.0f);   // the eastbound side
    CHECK(drive.back().y > 60.0f);
    CHECK(drive.back().x > 40.0f);    // northbound is the east side of the north road
    CHECK_FALSE(roads.laneAt(RoadVec{20.0f, 40.0f}).segment >= 0);
}

TEST_CASE("Roads: where two craters overlap a cell costs its walkers once, the same before and after loading") {
    const auto defs = roadsDefs();
    Sim sim(SimSettings{14, 64, 0, 0, true}, defs);
    sim.submit(roadPlan("Road", {6.0f, 30.0f, 56.0f, 30.0f}));
    sim.step();
    ROAD_REQUIRE(!roadsFailed(sim));
    roadsLayAll(sim);
    sim.step();
    sim.submit(ExplodeCommand{30.5f, 30.5f, 2.9f, 50.0f, "Bomb", 0.1f, ""});
    sim.step();
    sim.submit(ExplodeCommand{32.5f, 30.5f, 2.9f, 50.0f, "Bomb", 0.1f, ""});
    sim.step();
    const Roads& roads = sim.roads();
    ROAD_REQUIRE(roads.craters().size() == 2);
    const auto shared = sim.map().index(CellPos{31, 30, 0});
    CHECK(roads.walkCosts()[shared] == roads.walkCosts()[sim.map().index(CellPos{30, 30, 0})]);
    const SaveLoadResult loaded = loadSim(saveSim(sim), defs);
    ROAD_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->roads().walkCostLayer() == roads.walkCostLayer());
}

TEST_CASE("Roads: a net of roads that cut each other gives every cell to the same road after loading") {
    for (uint32_t seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        Sim sim(SimSettings{11, 96, 0, 0, true}, roadsDefs());
        uint32_t dice = seed;
        const auto roll = [&](int from, int to) {
            dice = dice * 1664525u + 1013904223u;
            return static_cast<float>(from + static_cast<int>((dice >> 8) % static_cast<uint32_t>(to - from + 1)));
        };
        const char* const kinds[] = {"Street", "Footpath", "Track"};
        for (int i = 0; i < 24; ++i) {
            RoadVec start{roll(10, 85), roll(10, 85)};
            if (i > 0 && i % 3 != 0) {  // on the middle of one that is there: that one is cut in two
                const std::vector<RoadSegment>& all = sim.roads().segments();
                const RoadSegment& on = all[static_cast<size_t>(roll(0, static_cast<int>(all.size()) - 1))];
                if (!on.line.empty()) {
                    start = on.line[on.line.size() / 2];
                }
            }
            sim.submit(roadPlan(kinds[i % 3], {start.x, start.y, roll(10, 85), roll(10, 85)}));
            sim.step();
        }
        CHECK(sim.roads().segments().size() > 24);
        SaveLoadResult loaded = loadSim(saveSim(sim), roadsDefs());
        ROAD_REQUIRE(loaded.sim != nullptr);
        int others = 0;
        for (int i = 0; i < 96 * 96; ++i) {
            const CellPos c = sim.map().cellAt(i);
            others += sim.roads().segmentAt(c) != loaded.sim->roads().segmentAt(c) || sim.roads().zoneAt(c) != loaded.sim->roads().zoneAt(c) ||
                              sim.roads().floorWanted(c) != loaded.sim->roads().floorWanted(c)
                          ? 1
                          : 0;
        }
        CHECK(others == 0);
    }
}

TEST_CASE("Roads: a bomb leaves a crater that takes the floor up; repair lays it again and leaves a patch") {
    Sim sim(SimSettings{14, 64, 0, 0, true}, roadsDefs());
    sim.submit(roadPlan("Road", {6.0f, 30.0f, 56.0f, 30.0f}));
    sim.step();
    ROAD_REQUIRE(!roadsFailed(sim));
    roadsLayAll(sim);
    sim.step();
    const CellPos mid{30, 30, 0};
    CHECK(sim.floors().at(mid).valid());
    // A shell (radius 2.9): a 3 cell crater.
    sim.submit(ExplodeCommand{30.5f, 30.5f, 2.9f, 50.0f, "Bomb", 0.1f, ""});
    sim.step();
    const Roads& roads = sim.roads();
    ROAD_REQUIRE(roads.craters().size() == 1);
    CHECK(roads.craters()[0].size == 3);
    CHECK(roads.crateredAt(mid));
    CHECK(roads.crateredAt(CellPos{31, 31, 0}));
    CHECK_FALSE(roads.crateredAt(CellPos{33, 30, 0}));
    CHECK_FALSE(sim.floors().at(mid).valid());
    CHECK(roads.scorchAt(CellPos{32, 30, 0}) > 0);
    CHECK(roads.wearAt(CellPos{33, 30, 0}) > 0);
    CHECK(roads.walkCosts()[sim.map().index(mid)] > Roads::kCarriagewayCost);
    // Repair is on: the crater's cells are planned again.
    const Entity plan = sim.construction().siteAt(mid);
    ROAD_REQUIRE(plan != kNoEntity);
    CHECK(sim.construction().isFloorPlan(plan));
    // Laid again: the crater is gone, the cells show a patch, walking is as before.
    roadsLayAll(sim);
    sim.step();
    CHECK(roads.craters().empty());
    CHECK_FALSE(roads.crateredAt(mid));
    CHECK(roads.patchedAt(mid));
    CHECK(roads.walkCosts()[sim.map().index(mid)] == Roads::kCarriagewayCost);
    // A fire burst scorches but never craters.
    sim.submit(ExplodeCommand{15.5f, 30.5f, 2.9f, 10.0f, "Flame", 0.1f, ""});
    sim.step();
    CHECK(roads.craters().empty());
}

TEST_CASE("Roads: a broken cell that already has the floor a new road wants is whole at once, not only after loading") {
    Sim sim(SimSettings{14, 64, 0, 0, true}, roadsDefs());
    sim.submit(roadPlan("Road", {6.0f, 30.0f, 56.0f, 30.0f}));
    sim.step();
    roadsLayAll(sim);
    sim.submit(ExplodeCommand{30.5f, 30.5f, 2.9f, 50.0f, "Bomb", 0.1f, ""});
    sim.step();
    const CellPos mid{30, 30, 0};
    ROAD_REQUIRE(sim.roads().crateredAt(mid));
    if (const Entity plan = sim.construction().siteAt(mid); plan != kNoEntity) {
        std::string ignored;
        sim.construction().cancel(plan, ignored);
    }
    const DefId paved = sim.defs().idOf("Terrain", "PavedTile");
    sim.floors().set(mid, paved);  // not what this road wants
    sim.step();
    CHECK(sim.roads().crateredAt(mid));
    RoadCommand remove;
    remove.action = RoadAction::Remove;
    remove.segment = 0;
    sim.submit(remove);
    sim.submit(roadPlan("Footpath", {6.0f, 30.5f, 56.0f, 30.5f}));
    sim.step();
    ROAD_REQUIRE(sim.roads().floorWanted(mid) == paved);
    ROAD_REQUIRE(sim.floors().at(mid) == paved);
    CHECK_FALSE(sim.roads().crateredAt(mid));
    SaveLoadResult loaded = loadSim(saveSim(sim), roadsDefs());
    ROAD_REQUIRE(loaded.sim != nullptr);
    sim.stepMany(5);
    loaded.sim->stepMany(5);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
}

TEST_CASE("Roads: Repair digs up badly cracked cells to lay again; Remove takes the road away") {
    Sim sim(SimSettings{15, 64, 0, 0, true}, roadsDefs());
    sim.submit(roadPlan("Street", {6.0f, 30.0f, 56.0f, 30.0f}));
    sim.step();
    roadsLayAll(sim);
    // Repair off: the crater stays.
    RoadCommand off;
    off.action = RoadAction::AutoRepair;
    off.segment = 0;
    off.on = false;
    sim.submit(off);
    sim.submit(ExplodeCommand{20.5f, 30.5f, 1.9f, 50.0f, "Bomb", 0.1f, ""});
    sim.step();
    ROAD_REQUIRE(sim.roads().craters().size() == 1);
    CHECK(sim.construction().siteAt(CellPos{20, 30, 0}) == kNoEntity);
    // Repair: the crater and the cracked cells round it are planned.
    RoadCommand repair;
    repair.action = RoadAction::Repair;
    repair.segment = 0;
    sim.submit(repair);
    sim.step();
    CHECK_FALSE(roadsFailed(sim));
    CHECK(sim.construction().siteAt(CellPos{20, 30, 0}) != kNoEntity);
    CHECK(sim.construction().siteAt(CellPos{21, 30, 0}) != kNoEntity);  // cracked, dug up
    roadsLayAll(sim);
    sim.step();
    CHECK(sim.roads().craters().empty());
    CHECK(sim.roads().wearAt(CellPos{21, 30, 0}) == 0);
    // Remove: no road cells left, the laid floors marked to be taken up.
    RoadCommand remove;
    remove.action = RoadAction::Remove;
    remove.segment = 0;
    sim.submit(remove);
    sim.step();
    CHECK_FALSE(roadsFailed(sim));
    CHECK_FALSE(sim.roads().any());
    CHECK(sim.roads().zoneAt(CellPos{20, 30, 0}) == RoadZone::None);
}

TEST_CASE("Roads: bad plans fail in plain words") {
    Sim sim(SimSettings{16, 64, 0, 0, true}, roadsDefs());
    sim.submit(roadPlan("Motorway", {6.0f, 30.0f, 56.0f, 30.0f}));
    sim.step();
    CHECK(roadsFailed(sim));
    sim.submit(roadPlan("Street", {6.0f, 30.0f, 7.0f, 30.0f}));
    sim.step();
    CHECK(roadsFailed(sim));
    RoadCommand pav = roadPlan("Street", {6.0f, 30.0f, 56.0f, 30.0f});
    pav.surface = "Slabs";  // a pavement surface on the carriageway
    sim.submit(pav);
    sim.step();
    CHECK(roadsFailed(sim));
    sim.submit(roadPlan("Street", {6.0f, 30.0f, 90.0f, 30.0f}));
    sim.step();
    CHECK(roadsFailed(sim));
    CHECK_FALSE(sim.roads().any());
}

TEST_CASE("Roads: curves, dead ends and footpaths; the network survives a save") {
    const auto defs = roadsDefs();
    Sim sim(SimSettings{17, 96, 0, 0, true}, defs);
    sim.submit(roadPlan("Road", {10.0f, 10.0f, 40.0f, 14.0f, 60.0f, 40.0f, 62.0f, 80.0f}));
    sim.step();
    sim.submit(roadPlan("Footpath", {20.0f, 60.0f, 50.0f, 62.0f}));
    sim.step();
    ROAD_REQUIRE(!roadsFailed(sim));
    const Roads& roads = sim.roads();
    const RoadSegment& curve = roads.segments()[0];
    CHECK(curve.line.size() > 100);
    CHECK(curve.length() > 80.0f);
    // The curve passes through the points dragged.
    CHECK(curve.line[static_cast<size_t>(curve.controlLine[1])].x == doctest::Approx(40.0f));
    // A dead end is rounded: a turning head behind its last point.
    const RoadNode* end = roads.node(curve.from);
    ROAD_REQUIRE(end != nullptr);
    CHECK(end->corners.size() == 1);
    CHECK(end->corners[0].kerb.size() > 4);
    // A footpath is pavement all the way, free to walk.
    CHECK(roads.zoneAt(CellPos{35, 60, 0}) == RoadZone::Pavement);
    CHECK(roads.walkCosts()[sim.map().index(CellPos{35, 60, 0})] == 0);
    sim.submit(ExplodeCommand{40.5f, 13.5f, 1.9f, 50.0f, "Bomb", 0.1f, ""});
    sim.step();

    const std::vector<uint8_t> bytes = saveSim(sim);
    SaveLoadResult loaded = loadSim(bytes, defs);
    ROAD_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    CHECK(loaded.sim->roads().segments().size() == roads.segments().size());
    CHECK(loaded.sim->roads().craters().size() == roads.craters().size());
    CHECK(loaded.sim->roads().cells() == roads.cells());
    for (int i = 0; i < 30; ++i) {
        sim.step();
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == sim.stateHash());
}

TEST_CASE("Roads: the roads smoke's block, bomb and repair work in the sim (game/Source/Rim3D/SmokeTestRoads.cpp)") {
    // Same map (256 flat), plans, blast and repair as the Unreal smoke, so its PC run only has the drawing left to prove.
    Sim sim(SimSettings{42, 256, 0, 0, true}, roadsDefs());
    const float x0 = 148.0f;
    const float y0 = 148.0f;
    const auto plan = [&sim](const char* kind, std::vector<float> points) {
        sim.submit(roadPlan(kind, std::move(points)));
        sim.step();
    };
    plan("Avenue", {x0, y0, x0 + 80.0f, y0});
    plan("Street", {x0 + 30.0f, y0 + 1.0f, x0 + 30.0f, y0 + 70.0f});
    plan("Road", {x0 + 5.0f, y0 + 40.0f, x0 + 70.0f, y0 + 40.0f});
    plan("Street", {x0 + 70.0f, y0 + 40.0f, x0 + 78.0f, y0 + 55.0f, x0 + 72.0f, y0 + 75.0f});
    plan("Track", {x0 + 5.0f, y0 + 40.0f, x0 + 2.0f, y0 + 70.0f});
    plan("Footpath", {x0 + 40.0f, y0 + 50.0f, x0 + 60.0f, y0 + 62.0f});
    ROAD_REQUIRE(!roadsFailed(sim));
    roadsLayAll(sim);
    for (int i = 0; i < 3; ++i) sim.step();
    int live = 0;
    int complete = 0;
    for (const RoadSegment& s : sim.roads().segments()) {
        live += s.from >= 0 ? 1 : 0;
        complete += s.from >= 0 && s.complete() ? 1 : 0;
    }
    CHECK(live >= 6);
    CHECK(complete == live);
    const CellPos crater{static_cast<int>(x0 + 30.0f), static_cast<int>(y0 + 22.0f), 0};
    RoadCommand off;
    off.action = RoadAction::AutoRepair;
    off.segment = sim.roads().segmentAt(crater);
    off.on = false;
    CHECK(off.segment >= 0);
    sim.submit(off);
    ExplodeCommand blast;
    blast.x = crater.x + 0.5f;
    blast.y = crater.y + 0.5f;
    blast.radius = 3.5f;
    blast.damage = 60.0f;
    sim.submit(blast);
    sim.step();
    sim.step();
    ROAD_REQUIRE(!sim.roads().craters().empty());
    // Speed 1 for a few seconds while the picture is taken: the crater stays.
    for (int i = 0; i < 30; ++i) sim.step();
    CHECK_FALSE(sim.roads().craters().empty());
    RoadCommand repair;
    repair.action = RoadAction::Repair;
    repair.segment = sim.roads().segmentAt(CellPos{crater.x, crater.y - 6, 0});
    CHECK(repair.segment == off.segment);
    sim.submit(repair);
    sim.step();
    roadsLayAll(sim);
    sim.step();
    sim.step();
    CHECK(sim.roads().craters().empty());
}

TEST_CASE("Roads: every kind has a surface; a kind with no pavement of its own reads as none, never as a wild def") {
    Sim sim(SimSettings{5, 64, 0, 0, true}, roadsDefs());
    bool none = false;
    for (const RoadKindInfo& kind : sim.roads().kinds()) {
        CHECK(sim.roads().defaultSurface(kind.def).valid());
        const DefId pavement = sim.roads().defaultPavement(kind.def);
        none = none || !pavement.valid();
        CHECK(sim.defs().get(pavement).defName().empty() == !pavement.valid());
    }
    CHECK(none);  // the track
    CHECK(sim.defs().get(DefId{}).defName().empty());
    CHECK_FALSE(sim.defs().get(DefId{}).has("label"));
    CHECK(sim.defs().get(DefId{}).number("size", 3.0) == 3.0);
}
