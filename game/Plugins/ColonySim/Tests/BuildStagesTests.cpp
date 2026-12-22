// Building in visible stages, and where the builders stand (docs/design/build-stages.md, construction.md "Builder spots").

#include "ColonySim/BuildStages.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/WallKit.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony;

#define STAGES_REQUIRE(...)    \
    do {                       \
        CHECK((__VA_ARGS__));  \
        if (!(__VA_ARGS__)) {  \
            return;            \
        }                      \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> stagesDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

Sim stagesSim() { return Sim(SimSettings{5, 48, 0, 0, true}, stagesDefs()); }

Entity stagesSpawn(Sim& sim, const std::string& def, CellPos cell, int count = 1) {
    sim.submit(SpawnThingCommand{def, cell, count});
    sim.step();
    for (const Event& e : sim.events()) {
        if (e.type == EventType::ThingSpawned && e.cell == cell && sim.defs().get(e.def).defName() == def) {
            return e.thing;
        }
    }
    return kNoEntity;
}

// A frame with everything delivered but no work done.
Entity stagesFrame(Sim& sim, const std::string& def, const std::string& stuff, CellPos cell) {
    if (def == "RoboticsFacility") {
        sim.submit(UnlockResearchCommand{"RoboticsBasic"});
        sim.step();
    }
    sim.submit(PlaceBlueprintCommand{def, stuff, cell, Rot4::North});
    sim.step();
    const Entity site = sim.construction().siteAt(cell);
    if (site != kNoEntity) {
        ConstructionSite& s = sim.things().registry().get<ConstructionSite>(site);
        for (MaterialCount& m : s.materials) {
            m.have = m.needed;
        }
        s.stage = ConstructionStage::Frame;
    }
    return site;
}

const Job& stagesJob(const Sim& sim, Entity pawn) { return sim.things().registry().get<Worker>(pawn).job; }

int stagesCount(const std::vector<stages::Placed>& pieces, stages::Piece piece) {
    return static_cast<int>(std::count_if(pieces.begin(), pieces.end(), [piece](const stages::Placed& p) { return p.piece == piece; }));
}

}  // namespace

TEST_CASE("Build stages: marks, then the frame, then the cover, and backwards when taken down") {
    using namespace stages;
    CHECK(lookOf(0.0f, 0.0f).stage == Stage::Marked);
    CHECK(lookOf(0.0f, 0.0f).pile == 0.0f);
    CHECK(lookOf(0.5f, 0.0f).pile == doctest::Approx(0.5f));
    CHECK(lookOf(1.0f, 0.0f).frame == 0.0f);
    CHECK(lookOf(1.0f, 0.01f).stage == Stage::Frame);
    CHECK(lookOf(1.0f, 0.01f).frame > 0.0f);
    CHECK(lookOf(1.0f, 0.6f).stage == Stage::Cover);
    CHECK(lookOf(1.0f, 0.6f).frame == 1.0f);
    CHECK(lookOf(1.0f, 0.999f).stage == Stage::Cover);
    CHECK(lookOf(1.0f, 1.0f).stage == Stage::Done);
    Look before = lookOf(1.0f, 0.001f);
    for (int i = 1; i <= 100; ++i) {
        const Look now = lookOf(1.0f, static_cast<float>(i) / 100.0f);
        CHECK(now.frame >= before.frame);
        CHECK(now.cover >= before.cover);
        CHECK(now.pile <= before.pile);
        CHECK(static_cast<int>(now.stage) >= static_cast<int>(before.stage));
        before = now;
    }
    CHECK(takenDownLook(0.0f).stage == Stage::Done);
    CHECK(takenDownLook(0.1f).stage == Stage::Cover);
    CHECK(takenDownLook(0.9f).stage == Stage::Frame);
    CHECK(takenDownLook(1.0f).stage == Stage::Frame);
    CHECK(takenDownLook(0.9f).pile > takenDownLook(0.1f).pile);
}

TEST_CASE("Build stages: every building in the data has a material and a shape, and dresses its site at every look") {
    const Sim sim = stagesSim();
    const DefDatabase& defs = sim.defs();
    int seen = 0;
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        if (!sim.construction().buildable(id)) {
            continue;
        }
        ++seen;
        stages::Subject s;
        s.kind = stages::kindOf(defs, sim.construction().mainMaterial(id, DefId{}));
        s.height = 2.6f;
        s.shape = stages::shapeOf(def, s.height);
        s.machine = stages::isMachine(def);
        s.sizeX = 3;
        s.sizeY = 2;
        for (int step = 0; step <= 20; ++step) {
            for (const stages::Placed& p : stages::dress(s, stages::lookOf(1.0f, static_cast<float>(step) / 20.0f))) {
                const bool sane = std::abs(p.x) < 5.0f && std::abs(p.y) < 5.0f && p.z >= 0.0f && p.sx > 0.0f && p.sy > 0.0f && p.sz > 0.0f;
                if (!sane) {
                    CHECK_MESSAGE(sane, def.defName());
                }
            }
        }
    }
    CHECK(seen > 200);
    const DefId wood = defs.idOf("Things", "WoodLog");
    const DefId granite = defs.idOf("Things", "BlocksGranite");
    STAGES_REQUIRE(wood.valid() && granite.valid());
    CHECK(stages::kindOf(defs, wood) == stages::Kind::Timber);
    CHECK(stages::kindOf(defs, granite) == stages::Kind::Masonry);
    CHECK(stages::kindOf(defs, sim.construction().mainMaterial(defs.idOf("Things", "FueledStove"), DefId{})) == stages::Kind::Steel);
}

TEST_CASE("Build stages: what stands round a wall, a machine, a roof and a small thing") {
    using namespace stages;
    Subject wall;
    wall.shape = Shape::Wall;
    wall.height = 3.0f;
    wall.arms = kEast | kWest;
    wall.freeSides = kNorth | kSouth;
    CHECK(stagesCount(dress(wall, lookOf(0.5f, 0.0f)), Piece::PileTimber) == 1);
    CHECK(stagesCount(dress(wall, lookOf(0.5f, 0.0f)), Piece::Stake) == 4);
    CHECK(stagesCount(dress(wall, lookOf(1.0f, 0.05f)), Piece::SillTimber) == 2);
    CHECK(stagesCount(dress(wall, lookOf(1.0f, 0.3f)), Piece::ArmTimber) == 2);
    CHECK(stagesCount(dress(wall, lookOf(1.0f, 0.3f)), Piece::Scaffold) == 0);
    CHECK(stagesCount(dress(wall, lookOf(1.0f, 0.7f)), Piece::Scaffold) == 1);
    CHECK(dress(wall, lookOf(1.0f, 1.0f)).empty());
    // Laid from a wall kit: the kit's studs are the frame.
    wall.ownFrame = true;
    CHECK(stagesCount(dress(wall, lookOf(1.0f, 0.3f)), Piece::ArmTimber) == 0);
    // Nothing is put where there is no room beside it.
    wall.freeSides = 0;
    CHECK(stagesCount(dress(wall, lookOf(1.0f, 0.7f)), Piece::Scaffold) == 0);

    Subject machine;
    machine.kind = Kind::Steel;
    machine.sizeX = 3;
    machine.sizeY = 2;
    machine.height = 2.8f;
    machine.machine = true;
    CHECK(stagesCount(dress(machine, lookOf(1.0f, 0.05f)), Piece::Base) == 6);
    CHECK(stagesCount(dress(machine, lookOf(1.0f, 0.05f)), Piece::PostSteel) == 0);
    CHECK(stagesCount(dress(machine, lookOf(1.0f, 0.34f)), Piece::PostSteel) >= 4);
    CHECK(stagesCount(dress(machine, lookOf(1.0f, 0.34f)), Piece::RailSteel) >= 4);
    CHECK(stagesCount(dress(machine, lookOf(1.0f, 0.8f)), Piece::Scaffold) == 3);
    CHECK(stagesCount(dress(machine, lookOf(1.0f, 0.8f)), Piece::CableCoil) == 1);

    Subject roof;
    roof.kind = Kind::Steel;
    roof.shape = Shape::Slab;
    roof.foot = 3.0f;
    const std::vector<Placed> joists = dress(roof, lookOf(1.0f, 0.3f));
    CHECK(stagesCount(joists, Piece::JoistSteel) == 1);
    CHECK(joists.size() == 1);  // no stakes or piles in the air

    Subject stool;
    stool.shape = Shape::Low;
    stool.height = 0.5f;
    CHECK(stagesCount(dress(stool, lookOf(1.0f, 0.3f)), Piece::PostTimber) == 0);

    CHECK_FALSE(leftovers(machine, 0.0f).empty());
    CHECK(leftovers(machine, 1.0f).empty());
    CHECK(leftovers(machine, 0.9f).front().sz < leftovers(machine, 0.1f).front().sz);
}

TEST_CASE("Build stages: a kit wall is laid studs first, then boards from the bottom, trims last") {
    using namespace wallkit;
    for (const Style style : {Style::Plank, Style::Steel, Style::Masonry, Style::Log}) {
        Spec spec;
        spec.style = style;
        spec.course = style == Style::Plank ? 0.2f : 0.25f;
        for (int& v : spec.variants) {
            v = 2;
        }
        const Query query = [](int x, int y) {
            CellSides sides;
            sides.kit = y == 0 && x >= 0 && x < 5;
            sides.side[1] = x < 4 ? Side::Kit : Side::Open;
            sides.side[3] = x > 0 ? Side::Kit : Side::Open;
            return sides;
        };
        Cell cell;
        cell.x = 2;
        const std::vector<Piece> all = layout(spec, cell, query);
        STAGES_REQUIRE(all.size() > 2);
        CHECK(laidSoFar(all, 0.0f).empty());
        CHECK(laidSoFar(all, 1.0f).size() == all.size());
        size_t before = 0;
        for (int i = 0; i <= 20; ++i) {
            const std::vector<Piece> now = laidSoFar(all, static_cast<float>(i) / 20.0f);
            CHECK(now.size() >= before);
            before = now.size();
            for (const Piece& p : now) {
                CHECK(p.attach < static_cast<int>(now.size()));
            }
        }
        const std::vector<Piece> framed = laidSoFar(all, stages::kFrameShare);
        for (const Piece& p : framed) {
            if (style == Style::Plank || style == Style::Steel) {
                CHECK((p.kind == Kind::Stud || p.kind == Kind::Plate || p.kind == Kind::Post || p.kind == Kind::Rail));
            }
        }
        if (style == Style::Steel) {
            // Half way the sheets have risen half way.
            int sheets = 0;
            for (const Piece& p : laidSoFar(all, 0.5f * (1.0f + stages::kFrameShare))) {
                if (p.kind == Kind::Sheet1 || p.kind == Kind::Sheet2 || p.kind == Kind::Sheet3) {
                    ++sheets;
                    CHECK(p.box.centre.z - p.box.half.z == doctest::Approx(0.0f).epsilon(0.05));
                    CHECK(p.box.centre.z + p.box.half.z == doctest::Approx(1.5f).epsilon(0.05));
                }
            }
            CHECK(sheets > 0);
        }
        if (style == Style::Plank || style == Style::Masonry) {
            float top = 0.0f;
            for (const Piece& p : laidSoFar(all, 0.6f)) {
                if (p.kind == Kind::Plank || p.kind == Kind::Block || p.kind == Kind::Half) {
                    top = std::max(top, p.box.centre.z);
                }
            }
            CHECK(top > 0.2f);
            CHECK(top < 2.5f);
        }
    }
}

TEST_CASE("Builder spots: one builder at a wall, more at a big machine, each at its own place, and they walk round it") {
    Sim sim = stagesSim();
    const std::vector<CellPos> starts = {{20, 20, 0}, {21, 20, 0}, {22, 20, 0}, {23, 20, 0}};
    std::vector<Entity> pawns;
    for (const CellPos at : starts) {
        pawns.push_back(stagesSpawn(sim, "Human", at));
        STAGES_REQUIRE(pawns.back() != kNoEntity);
    }
    const Entity wall = stagesFrame(sim, "Wall", "WoodLog", CellPos{12, 30, 0});
    STAGES_REQUIRE(wall != kNoEntity);
    // Once the first has taken it, the others look for work too and leave it to that one.
    int atWall = 0;
    for (int i = 0; i < 400 && sim.construction().siteAt(CellPos{12, 30, 0}) != kNoEntity; ++i) {
        sim.step();
        int now = 0;
        for (const Entity p : pawns) {
            now += stagesJob(sim, p).type == JobType::BuildFrame && stagesJob(sim, p).thing == wall ? 1 : 0;
        }
        atWall = std::max(atWall, now);
    }
    CHECK(atWall == 1);

    CHECK(sim.construction().builderSlots(CellRect{0, 0, 1, 1, 0}) == 1);
    CHECK(sim.construction().builderSlots(CellRect{0, 0, 3, 1, 0}) == 1);
    CHECK(sim.construction().builderSlots(CellRect{0, 0, 2, 2, 0}) == 2);
    CHECK(sim.construction().builderSlots(CellRect{0, 0, 5, 3, 0}) == 3);
    CHECK(sim.construction().builderSlots(CellRect{0, 0, 9, 9, 0}) == 4);

    // A 5 x 3 bench: up to three builders.
    const Entity bench = stagesFrame(sim, "RoboticsFacility", "", CellPos{26, 26, 0});
    STAGES_REQUIRE(bench != kNoEntity);
    const CellRect rect = sim.things().registry().get<ConstructionSite>(bench).rect();
    size_t most = 0;
    std::set<std::pair<int, int>> stood;
    bool moved = false;
    for (int i = 0; i < 20000 && sim.construction().siteAt(CellPos{26, 26, 0}) != kNoEntity; ++i) {
        sim.step();
        std::set<std::pair<int, int>> cells;
        size_t at = 0;
        for (const Entity p : pawns) {
            const Job& job = stagesJob(sim, p);
            if (job.type != JobType::BuildFrame || job.thing != bench) {
                continue;
            }
            ++at;
            cells.insert({job.cell.x, job.cell.y});
            stood.insert({job.cell.x, job.cell.y});
            const bool inside = job.cell.x >= rect.minX && job.cell.x < rect.minX + rect.sizeX && job.cell.y >= rect.minY && job.cell.y < rect.minY + rect.sizeY;
            CHECK_FALSE(inside);
        }
        CHECK(cells.size() == at);  // nobody shares a cell
        most = std::max(most, at);
        moved = moved || stood.size() > 3;
    }
    CHECK(sim.construction().siteAt(CellPos{26, 26, 0}) == kNoEntity);
    CHECK(sim.map().buildingAt(CellPos{26, 26, 0}) != kNoEntity);
    CHECK(most == 3);
    CHECK(moved);
    CHECK(sim.stats().failedJobs == 0);
}

TEST_CASE("Builder spots: the last piece of a wall is built from outside the space it closes") {
    Sim sim = stagesSim();
    // A 5 x 5 ring of walls round (20..22, 20..22) with a gap at (21, 23), and the builder inside.
    const auto spawnWall = [&sim](int x, int y) { CHECK(stagesSpawn(sim, "Wall", CellPos{x, y, 0}) != kNoEntity); };
    for (int i = 19; i <= 23; ++i) {
        spawnWall(i, 19);
        if (i != 21) {
            spawnWall(i, 23);
        }
        if (i > 19 && i < 23) {
            spawnWall(19, i);
            spawnWall(23, i);
        }
    }
    const Entity pawn = stagesSpawn(sim, "Human", CellPos{21, 21, 0});
    STAGES_REQUIRE(pawn != kNoEntity);
    const Entity last = stagesFrame(sim, "Wall", "WoodLog", CellPos{21, 23, 0});
    STAGES_REQUIRE(last != kNoEntity);
    for (int i = 0; i < 3000 && sim.construction().siteAt(CellPos{21, 23, 0}) != kNoEntity; ++i) {
        sim.step();
    }
    CHECK(sim.map().passage(CellPos{21, 23, 0}) == Passage::Blocked);
    const Position at = sim.things().registry().get<Position>(pawn);
    CHECK(at.y > 23.0f);
}

TEST_CASE("Builder spots: a save with several builders at one frame loads back the same") {
    Sim sim = stagesSim();
    for (int x = 20; x < 23; ++x) {
        STAGES_REQUIRE(stagesSpawn(sim, "Human", CellPos{x, 20, 0}) != kNoEntity);
    }
    STAGES_REQUIRE(stagesFrame(sim, "RoboticsFacility", "", CellPos{26, 26, 0}) != kNoEntity);
    for (int i = 0; i < 200; ++i) {
        sim.step();
    }
    SaveLoadResult loaded = loadSim(saveSim(sim), stagesDefs());
    STAGES_REQUIRE(loaded.sim != nullptr);
    for (int i = 0; i < 1500; ++i) {
        sim.step();
        loaded.sim->step();
    }
    CHECK(sim.stateHash() == loaded.sim->stateHash());
}

TEST_CASE("Build stages: the snapshot tells how far a building is taken down") {
    Sim sim = stagesSim();
    const Entity wall = stagesSpawn(sim, "Wall", CellPos{24, 24, 0});
    STAGES_REQUIRE(wall != kNoEntity);
    STAGES_REQUIRE(stagesSpawn(sim, "Human", CellPos{22, 24, 0}) != kNoEntity);
    sim.submit(DeconstructCommand{wall});
    float most = 0.0f;
    for (int i = 0; i < 2000 && sim.map().buildingAt(CellPos{24, 24, 0}) != kNoEntity; ++i) {
        sim.step();
        Snapshot shot;
        sim.writeSnapshot(shot);
        if (const ThingView* view = shot.find(wall)) {
            CHECK(view->takenDown >= most);
            most = view->takenDown;
        }
    }
    CHECK(most > 0.8f);
}
