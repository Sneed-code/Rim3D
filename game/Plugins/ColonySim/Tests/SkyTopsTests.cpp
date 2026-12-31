// Living on the floating rocks (sneed 2026-12-23, docs/design/sky-rocks.md): off the edge is a real fall, the trees up there
// are felled for wood, walls, floors and roofs stand on them, and whoever flies goes up to work alone; nobody else is asked.
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Falls.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Nests.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SkyDress.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/Things.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/WorkFlights.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define TOPS_REQUIRE(...)                                   \
    do {                                                    \
        const bool topsOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(topsOk, #__VA_ARGS__);                \
        if (!topsOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> topsDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A quiet rainforest map with rocks: the ones who nest up there are gone.
struct TopsStage {
    std::unique_ptr<Sim> sim;
    const Map* map = nullptr;

    TopsStage() {
        // Seed 20: warm, and its tops are within a flight of the ground, which not every map has.
        for (uint64_t seed = 20; seed < 32; ++seed) {
            SimSettings s{seed, 384, 0, 0, false};
            s.scenario = "TitleBackdrop";
            s.world.enabled = true;
            s.ruins = false;
            auto made = std::make_unique<Sim>(s, topsDefs());
            if (made->map().hasSkyLevel() && !made->map().skyRocks().nests().empty()) {
                sim = std::move(made);
                map = &sim->map();
                return;
            }
        }
    }

    Regions& ways() const { return const_cast<Map*>(map)->regions(); }
    entt::registry& reg() { return sim->things().registry(); }
    void step() {
        std::vector<Entity> flock;
        for (const Nest& nest : sim->nests().nests()) {
            flock.insert(flock.end(), nest.out.begin(), nest.out.end());
        }
        for (const Entity e : flock) {
            sim->things().destroy(e);
        }
        sim->step();
    }
    int until(int steps, const std::function<bool()>& done) {
        for (int i = 0; i < steps; ++i) {
            if (done()) {
                return i;
            }
            step();
        }
        return done() ? steps : -1;
    }

    Entity colonist(CellPos at, bool wings) {
        const Entity pawn = sim->things().spawn("Human", at);
        if (pawn == kNoEntity) {
            return pawn;
        }
        reg().emplace<Colonist>(pawn);
        sim->jobs().addWorker(pawn);
        if (wings) {
            reg().emplace_or_replace<PawnLooks>(pawn).female = true;
            sim->submit(SetLineageCommand{pawn, "Harpy"});
            sim->step();
            CHECK(sim->flight().canFly(pawn));
        }
        return pawn;
    }

    bool top(CellPos c) const { return map->inBounds(c) && map->walkable(c); }
    // The middle of an open square of a top, `half` cells each way, no steeper than `steep` metres from end to end.
    CellPos clearing(int half, float steep, bool ground = false) const {
        for (int y = half + 2; y < map->height() - half - 2; ++y) {
            for (int x = half + 2; x < map->width() - half - 2; ++x) {
                const CellPos mid{x, y, Map::kSkyLevel};
                if (!top(mid) || (ground && !map->walkable(CellPos{x, y, 0}))) {
                    continue;
                }
                float low = 1.0e9f;
                float high = -1.0e9f;
                bool open = true;
                for (int dy = -half; dy <= half && open; ++dy) {
                    for (int dx = -half; dx <= half && open; ++dx) {
                        const CellPos c{x + dx, y + dy, Map::kSkyLevel};
                        open = top(c) && map->obstacleDm(c) == 0;
                        if (open) {
                            low = std::min(low, map->groundHeight(c));
                            high = std::max(high, map->groundHeight(c));
                        }
                    }
                }
                if (open && high - low <= steep) {
                    return mid;
                }
            }
        }
        return CellPos{-1, -1, 0};
    }
    // Open dry ground within `most` metres of a point, and further off than `least`.
    CellPos ground(CellPos near, float least, float most) const {
        for (int r = static_cast<int>(least); r <= static_cast<int>(most); ++r) {
            for (int k = 0; k < 64; ++k) {
                const float a = 6.2831853f * static_cast<float>(k) / 64.0f;
                const CellPos c{near.x + static_cast<int>(std::lround(std::cos(a) * static_cast<float>(r))), near.y + static_cast<int>(std::lround(std::sin(a) * static_cast<float>(r))), 0};
                if (map->inBounds(c) && map->walkable(c) && map->obstacleDm(c) == 0 && map->roof(c) == Roof::None &&
                    map->waterDepthAt(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f) <= 0.0f && ways().groupCellCount(ways().groupAt(c)) > 200) {
                    return c;
                }
            }
        }
        return CellPos{-1, -1, 0};
    }
    // A tree on a big top that a shuttle can land near, and open ground for the craft and its people below.
    struct Errand {
        CellPos stem{-1, -1, 0};
        int tree = -1;
        CellPos home{-1, -1, 0};
        uint32_t craft = 0;
    };
    bool errand(const char* craft, Errand& out) {
        const std::vector<SkyTree>& trees = map->skyRocks().trees();
        for (size_t i = 0; i < trees.size(); ++i) {
            const CellPos c{static_cast<int>(trees[i].x), static_cast<int>(trees[i].y), Map::kSkyLevel};
            const CellPos b{c.x + 1, c.y, c.level};
            if (trees[i].kind != 1 || !sim->plants().has(c) || !top(b) || ways().groupCellCount(ways().groupAt(b)) <= 200) {
                continue;
            }
            if (out.craft == 0) {
                out.home = ground(c, 20.0f, 150.0f);
                if (out.home.x < 0) {
                    continue;
                }
                AircraftCommand spawn;
                spawn.action = AircraftAction::Spawn;
                spawn.def = craft;
                spawn.x = static_cast<float>(out.home.x) + 0.5f;
                spawn.y = static_cast<float>(out.home.y) + 0.5f;
                spawn.yaw = 0.7f;
                sim->submit(spawn);
                step();
                step();
                if (sim->aircraft().all().empty()) {
                    return false;
                }
                out.craft = sim->aircraft().all().front().id;
            }
            CellPos pad;
            CellPos back;
            if (sim->workFlights().padNear(*sim->aircraft().find(out.craft), b, pad) &&
                sim->workFlights().padNear(*sim->aircraft().find(out.craft), out.home, back)) {
                out.stem = c;
                out.tree = static_cast<int>(i);
                return true;
            }
        }
        return false;
    }
    void fell(CellPos stem) {
        DesignateCommand mark;
        mark.kind = DesignationKind::CutPlant;
        mark.treesOnly = true;
        mark.area = CellRect{stem.x, stem.y, 1, 1, stem.level};
        sim->submit(mark);
    }
    CellPos beside(CellPos c, int dx) const {
        for (int r = 2; r < 12; ++r) {
            const CellPos at{c.x + dx * r, c.y + (dx > 0 ? 1 : -1), c.level};
            if (map->inBounds(at) && map->walkable(at)) {
                return at;
            }
        }
        return c;
    }
    bool sat(Entity pawn) { return reg().all_of<Position>(pawn) && sim->workFlights().busy(pawn); }
    bool well(Entity pawn) { return reg().valid(pawn) && !sim->health().incapacitated(pawn); }
    int wood(int level) {
        int n = 0;
        const DefId log = sim->defs().idOf("Things", "WoodLog");
        for (const auto [e, thing, pos] : reg().view<const Thing, const Position>().each()) {
            n += thing.def == log && pos.level == level ? (reg().all_of<StackCount>(e) ? reg().get<StackCount>(e).count : 1) : 0;
        }
        return n;
    }
    std::unique_ptr<Sim> again() {
        SaveLoadResult back = loadSim(saveSim(*sim), topsDefs());
        CHECK_MESSAGE(back.sim != nullptr, back.error);
        if (back.sim != nullptr) {
            CHECK(back.sim->stateHash() == sim->stateHash());
        }
        return std::move(back.sim);
    }
};

}  // namespace

TEST_CASE("sky tops: running over the edge is a long fall that kills, walking stops at it") {
    TopsStage s;
    TOPS_REQUIRE(s.sim != nullptr);
    // A cell on a top with nothing but air for a good way to one side, over dry ground.
    CellPos edge{-1, -1, 0};
    int way = 1;
    for (int y = 4; y < s.map->height() - 4 && edge.x < 0; ++y) {
        for (int x = 24; x < s.map->width() - 24 && edge.x < 0; ++x) {
            const CellPos c{x, y, Map::kSkyLevel};
            for (const int dir : {1, -1}) {
                bool open = s.top(c) && s.top(CellPos{x - dir, y, c.level}) && s.top(CellPos{x - 2 * dir, y, c.level});
                for (int k = 1; k < 20 && open; ++k) {
                    open = s.map->terrain(CellPos{x + dir * k, y, c.level}) == Terrain::Air && s.map->terrain(x + dir * k, y) != Terrain::Rock &&
                           !s.sim->falls().softAt(static_cast<float>(x + dir * k) + 0.5f, static_cast<float>(y) + 0.5f, 0);
                }
                if (open) {
                    edge = c;
                    way = dir;
                }
            }
        }
    }
    TOPS_REQUIRE(edge.x >= 0);
    const CellPos start{edge.x - 2 * way, edge.y, edge.level};
    const auto go = [&](Entity pawn, float mps, int steps) {
        s.sim->submit(ControlPawnCommand{pawn});
        s.step();
        for (int i = 0; i < steps; ++i) {
            const Position& pos = s.reg().get<Position>(pawn);
            s.sim->submit(DirectMoveCommand{pawn, pos.x + static_cast<float>(way) * mps / 30.0f, pos.y});
            s.step();
        }
    };
    const Entity careful = s.colonist(start, false);
    go(careful, 1.4f, 200);
    CHECK(s.reg().get<Position>(careful).level == Map::kSkyLevel);
    CHECK_FALSE(s.reg().get<Health>(careful).dead);
    s.sim->things().destroy(careful);
    const Entity runner = s.colonist(start, false);
    const float up = s.map->groundHeight(start) - s.map->groundHeight(edge.x + 5 * way, edge.y);
    CHECK(up > 45.0f);
    go(runner, 5.0f, 30);
    CHECK(s.until(900, [&] { return !s.reg().valid(runner) || s.reg().get<Health>(runner).dead; }) >= 0);
    if (s.reg().valid(runner)) {
        CHECK(s.reg().get<Position>(runner).level == 0);
    }
}

TEST_CASE("sky tops: a vine swings only where it hangs free, and more the further it does") {
    TopsStage s;
    TOPS_REQUIRE(s.sim != nullptr);
    const SkyDressRules rules = SkyDressRules::read(*topsDefs());
    const SkyRocks& rocks = s.map->skyRocks();
    int swinging = 0;
    for (const SkyRock& rock : rocks.rocks()) {
        if (rock.kind != SkyRockKind::Isle) {
            continue;
        }
        const SkyDress dress = skyDress(rocks, rules, rock.id, [](float, float) { return -100.0f; });
        for (const SkyStrand& strand : dress.strands) {
            const std::vector<float> play = skyStrandPlay(rocks, strand);
            TOPS_REQUIRE(play.size() == strand.path.size());
            CHECK(play.front() < 0.05f);
            for (const float p : play) {
                CHECK((std::isfinite(p) && p >= 0.0f && p < 6.0f));
                swinging += p > 0.1f ? 1 : 0;
            }
        }
        break;
    }
    CHECK(swinging > 0);
}

TEST_CASE("sky tops: a tree up there is felled for its wood, its place is open after it, and a save keeps that") {
    TopsStage s;
    TOPS_REQUIRE(s.sim != nullptr);
    const std::vector<SkyTree>& trees = s.map->skyRocks().trees();
    CellPos stem{-1, -1, 0};
    CellPos side{};
    int number = -1;
    for (size_t i = 0; i < trees.size() && number < 0; ++i) {
        const CellPos c{static_cast<int>(trees[i].x), static_cast<int>(trees[i].y), Map::kSkyLevel};
        if (trees[i].kind != 1 || !s.sim->plants().has(c) || !s.sim->plants().topTreeStands(static_cast<int>(i))) {
            continue;
        }
        for (const auto& [dx, dy] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
            const CellPos b{c.x + dx, c.y + dy, c.level};
            if (s.top(b) && s.ways().groupCellCount(s.ways().groupAt(b)) > 60) {
                stem = c;
                side = b;
                number = static_cast<int>(i);
            }
        }
    }
    TOPS_REQUIRE(number >= 0);
    CHECK_FALSE(s.map->walkable(stem));
    CHECK(s.sim->plants().isTree(stem));
    const Entity pawn = s.colonist(side, false);
    DesignateCommand mark;
    mark.kind = DesignationKind::CutPlant;
    mark.treesOnly = true;
    mark.area = CellRect{stem.x, stem.y, 1, 1, stem.level};
    s.sim->submit(mark);
    s.step();
    CHECK(s.sim->designations().at(stem) == DesignationKind::CutPlant);
    CHECK(s.until(12000, [&] { return !s.sim->plants().topTreeStands(number); }) >= 0);
    CHECK(s.reg().valid(pawn));
    CHECK(s.map->walkable(stem));
    CHECK_FALSE(s.sim->plants().has(stem));
    CHECK(s.wood(Map::kSkyLevel) > 0);
    const std::unique_ptr<Sim> loaded = s.again();
    TOPS_REQUIRE(loaded != nullptr);
    CHECK_FALSE(loaded->plants().topTreeStands(number));
    CHECK(loaded->map().walkable(stem));
    for (int i = 0; i < 60; ++i) {
        s.sim->step();
        loaded->step();
    }
    CHECK(loaded->stateHash() == s.sim->stateHash());
}

TEST_CASE("sky tops: a house stands up there on ground made level, indoors, roofed, and a save keeps it") {
    TopsStage s;
    TOPS_REQUIRE(s.sim != nullptr);
    const CellPos mid = s.clearing(4, 1.6f);
    TOPS_REQUIRE(mid.x >= 0);
    const Entity pawn = s.colonist(CellPos{mid.x + 4, mid.y, mid.level}, false);
    for (int i = 0; i < 3; ++i) {
        const Entity logs = s.sim->things().spawn("WoodLog", CellPos{mid.x + 4, mid.y - 2 + i, mid.level});
        s.reg().get<StackCount>(logs).count = 75;
    }
    const auto plan = [&](const char* def, int dx, int dy) {
        PlaceBlueprintCommand c;
        c.def = def;
        c.stuff = "WoodLog";
        c.cell = CellPos{mid.x + dx, mid.y + dy, mid.level};
        s.sim->submit(c);
    };
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            if (std::abs(dx) == 2 || std::abs(dy) == 2) {
                plan(dx == 2 && dy == 0 ? "Door" : "Wall", dx, dy);
            }
        }
    }
    s.step();
    const auto built = [&] {
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                const Entity b = std::abs(dx) == 2 || std::abs(dy) == 2 ? s.map->buildingAt(CellPos{mid.x + dx, mid.y + dy, mid.level}) : pawn;
                if (b == kNoEntity) {
                    return false;
                }
            }
        }
        return true;
    };
    CHECK(s.until(20000, built) >= 0);
    TOPS_REQUIRE(built());
    CHECK(s.until(6000, [&] { return s.map->roof(mid) != Roof::None; }) >= 0);
    const RoomId room = s.sim->rooms().roomAt(mid);
    CHECK(room != kNoRoom);
    CHECK_FALSE(s.sim->rooms().room(room).outdoors());
    // Level under all of it, and no lower than the rock was.
    const float base = s.map->skyBase(mid);
    CHECK(std::isfinite(base));
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            const CellPos c{mid.x + dx, mid.y + dy, mid.level};
            CHECK(s.map->heightAt(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, c.level) == doctest::Approx(base).epsilon(0.0005));
            CHECK(s.map->skyCellTop(c) <= base + 0.01f);
        }
    }
    // A floor, laid as plans and by the dev command.
    std::string why;
    const DefId floor = s.sim->defs().idOf("Terrain", "WoodFloor");
    CHECK_MESSAGE(s.sim->construction().whyNotFloorPlan(floor, DefId{}, mid).empty(), s.sim->construction().whyNotFloorPlan(floor, DefId{}, mid));
    PlaceFloorCommand lay;
    lay.area = CellRect{mid.x - 1, mid.y - 1, 3, 3, mid.level};
    lay.floor = "WoodFloor";
    s.sim->submit(lay);
    s.step();
    CHECK(s.sim->floors().at(mid) == floor);
    CHECK(s.sim->floors().at(CellPos{mid.x, mid.y, 0}) != floor);
    const std::unique_ptr<Sim> loaded = s.again();
    TOPS_REQUIRE(loaded != nullptr);
    CHECK(loaded->map().skyBase(mid) == doctest::Approx(base));
    CHECK(loaded->floors().at(mid) == floor);
    for (int i = 0; i < 60; ++i) {
        s.sim->step();
        loaded->step();
    }
    CHECK(loaded->stateHash() == s.sim->stateHash());
}

TEST_CASE("sky tops: whoever flies goes up for work alone and comes down again; nobody else is asked, and too far is left") {
    TopsStage s;
    TOPS_REQUIRE(s.sim != nullptr);
    // A tree on the biggest top.
    const std::vector<SkyTree>& trees = s.map->skyRocks().trees();
    CellPos stem{-1, -1, 0};
    int number = -1;
    for (size_t i = 0; i < trees.size() && number < 0; ++i) {
        const CellPos c{static_cast<int>(trees[i].x), static_cast<int>(trees[i].y), Map::kSkyLevel};
        const CellPos b{c.x + 1, c.y, c.level};
        if (trees[i].kind == 1 && s.sim->plants().has(c) && s.top(b) && s.ways().groupCellCount(s.ways().groupAt(b)) > 200) {
            stem = c;
            number = static_cast<int>(i);
        }
    }
    TOPS_REQUIRE(number >= 0);
    const CellPos home = s.ground(stem, 20.0f, 120.0f);
    TOPS_REQUIRE(home.x >= 0);
    DesignateCommand mark;
    mark.kind = DesignationKind::CutPlant;
    mark.treesOnly = true;
    mark.area = CellRect{stem.x, stem.y, 1, 1, stem.level};
    s.sim->submit(mark);
    const Entity walker = s.colonist(home, false);
    s.step();
    const int64_t failed = s.sim->stats().failedJobs;
    for (int i = 0; i < 1500; ++i) {
        s.step();
        const Job& job = s.reg().get<Worker>(walker).job;
        CHECK_FALSE((job.type == JobType::CutPlant && job.cell.level == Map::kSkyLevel));
    }
    CHECK(s.sim->plants().topTreeStands(number));
    CHECK(s.sim->stats().failedJobs == failed);
    CHECK(s.reg().get<Position>(walker).level == 0);
    // One with wings, on the same ground.
    const Entity flyer = s.colonist(home, true);
    bool up = false;
    CHECK(s.until(20000, [&] {
        up = up || s.sim->flight().aloft(flyer);
        return !s.sim->plants().topTreeStands(number);
    }) >= 0);
    CHECK(up);
    CHECK(s.reg().get<Position>(flyer).level == Map::kSkyLevel);
    CHECK(s.sim->stats().failedJobs == failed);
    // Food only on the ground: hungry, down she comes.
    const Entity meal = s.sim->things().spawn("MealSimple", home);
    TOPS_REQUIRE(meal != kNoEntity);
    // Work on the ground calls her down.
    const CellPos dig = s.ground(home, 3.0f, 60.0f);
    TOPS_REQUIRE(dig.x >= 0);
    s.sim->things().destroy(walker);
    s.sim->things().spawn("WoodLog", CellPos{home.x, home.y, 0});
    PlaceBlueprintCommand wall;
    wall.def = "Wall";
    wall.stuff = "WoodLog";
    wall.cell = dig;
    s.sim->submit(wall);
    CHECK(s.until(20000, [&] { return s.reg().get<Position>(flyer).level == 0 && !s.sim->flight().aloft(flyer); }) >= 0);
}

TEST_CASE("sky tops: what is too far for one breath is not offered to a flyer either") {
    TopsStage s;
    TOPS_REQUIRE(s.sim != nullptr);
    const CellPos mid = s.clearing(2, 3.0f);
    TOPS_REQUIRE(mid.x >= 0);
    const CellPos home = s.ground(mid, 20.0f, 150.0f);
    TOPS_REQUIRE(home.x >= 0);
    const Entity flyer = s.colonist(home, true);
    AirReach reach;
    TOPS_REQUIRE(s.sim->flight().airReach(flyer, reach));
    CHECK_FALSE(s.ways().canReach(home, mid));  // nobody asks: on foot
    CHECK(s.sim->jobs().wayOver(flyer, mid));
    CHECK_FALSE(s.ways().canReach(home, mid));
    CHECK(s.sim->flight().reachesBy(reach, home, mid));
    AirReach shorter = reach;
    shorter.mostM = 5.0f;
    CHECK_FALSE(s.sim->flight().reachesBy(shorter, home, mid));
    shorter = reach;
    shorter.breath = 0.01f;
    CHECK_FALSE(s.sim->flight().reachesBy(shorter, home, mid));
}

TEST_CASE("sky tops: with a free skyrider a colonist goes up to work alone, comes home, and leaves it where it stood") {
    TopsStage s;
    TOPS_REQUIRE(s.sim != nullptr);
    TopsStage::Errand job;
    TOPS_REQUIRE(s.errand("Drone_Skyrider", job));
    const Aircraft before = *s.sim->aircraft().find(job.craft);
    s.fell(job.stem);
    const Entity worker = s.colonist(s.beside(job.home, 1), false);
    s.step();
    const int64_t failed = s.sim->stats().failedJobs;
    CHECK(s.until(3000, [&] { return s.sat(worker); }) >= 0);
    CHECK(s.until(6000, [&] { return s.reg().get<Position>(worker).level == Map::kSkyLevel && !s.sat(worker); }) >= 0);
    CHECK(s.sim->workFlights().flown() == 1);
    CHECK(s.until(12000, [&] { return !s.sim->plants().topTreeStands(job.tree); }) >= 0);
    // Nothing left to do up there: home, and the machine back in its place.
    CHECK(s.until(20000, [&] { return s.reg().get<Position>(worker).level == 0 && !s.sat(worker); }) >= 0);
    const Aircraft* after = s.sim->aircraft().find(job.craft);
    TOPS_REQUIRE(after != nullptr);
    CHECK(std::fabs(after->x - before.x) < 1.5f);
    CHECK(std::fabs(after->y - before.y) < 1.5f);
    CHECK(after->hp == before.hp);
    CHECK(s.well(worker));
    CHECK(s.sim->stats().failedJobs == failed);
}

TEST_CASE("sky tops: a craft that isn't for work is left alone") {
    TopsStage s;
    TOPS_REQUIRE(s.sim != nullptr);
    TopsStage::Errand job;
    TOPS_REQUIRE(s.errand("Drone_Skyrider", job));
    AircraftCommand off;
    off.action = AircraftAction::WorkUse;
    off.id = job.craft;
    off.yaw = 0.0f;
    s.sim->submit(off);
    s.fell(job.stem);
    const Entity worker = s.colonist(s.beside(job.home, 1), false);
    CHECK_FALSE(s.until(2500, [&] { return s.sat(worker); }) >= 0);
    CHECK(s.sim->plants().topTreeStands(job.tree));
    CHECK(s.sim->stats().failedJobs == 0);
    off.yaw = 1.0f;
    s.sim->submit(off);
    CHECK(s.until(4000, [&] { return s.sat(worker); }) >= 0);
}

TEST_CASE("sky tops: a craft with a dry tank is left alone until it is filled") {
    TopsStage s;
    TOPS_REQUIRE(s.sim != nullptr);
    TopsStage::Errand job;
    TOPS_REQUIRE(s.errand("Drone_Skyrider", job));
    Aircraft* craft = const_cast<Aircraft*>(s.sim->aircraft().find(job.craft));
    TOPS_REQUIRE(s.sim->aircraft().burnsFuel(*craft));
    craft->fuel = 0.0f;
    s.fell(job.stem);
    const Entity worker = s.colonist(s.beside(job.home, 1), false);
    CHECK_FALSE(s.until(2500, [&] { return s.sat(worker); }) >= 0);
    CHECK(s.sim->workFlights().flown() == 0);
    CHECK(s.sim->stats().failedJobs == 0);
    const_cast<AircraftSystem&>(s.sim->aircraft()).addFuel(job.craft, 1.0e6f);
    CHECK(s.until(4000, [&] { return s.sat(worker); }) >= 0);
    CHECK(s.until(6000, [&] { return s.reg().get<Position>(worker).level == Map::kSkyLevel && !s.sat(worker); }) >= 0);
}

TEST_CASE("sky tops: two share the shuttle up and home, and a save on the way plays on the same") {
    TopsStage s;
    TOPS_REQUIRE(s.sim != nullptr);
    TopsStage::Errand job;
    TOPS_REQUIRE(s.errand("Shuttle_Flyer", job));
    // Two trees near each other, one for each.
    CellPos other{-1, -1, 0};
    const Regions& ways = s.ways();
    for (const SkyTree& tree : s.map->skyRocks().trees()) {
        const CellPos c{static_cast<int>(tree.x), static_cast<int>(tree.y), Map::kSkyLevel};
        const CellPos b{c.x + 1, c.y, c.level};
        if (tree.kind == 1 && s.sim->plants().has(c) && !(c == job.stem) && s.top(b) &&
            const_cast<Regions&>(ways).canWalk(b, CellPos{job.stem.x + 1, job.stem.y, c.level})) {
            other = c;
            break;
        }
    }
    TOPS_REQUIRE(other.x >= 0);
    s.fell(job.stem);
    s.fell(other);
    const Entity one = s.colonist(s.beside(job.home, 1), false);
    const Entity two = s.colonist(s.beside(job.home, -1), false);
    CHECK(s.until(4000, [&] { return s.sat(one) && s.sat(two); }) >= 0);
    CHECK(s.until(4000, [&] {
        const Aircraft* a = s.sim->aircraft().find(job.craft);
        return a->phase == AircraftPhase::Flying && a->z > s.map->heightAt(a->x, a->y) + 30.0f;
    }) >= 0);
    const std::unique_ptr<Sim> back = s.again();
    TOPS_REQUIRE(back != nullptr);
    for (int i = 0; i < 300; ++i) {
        s.sim->step();
        back->step();
    }
    CHECK(back->stateHash() == s.sim->stateHash());
    CHECK(s.until(6000, [&] { return s.reg().get<Position>(one).level == Map::kSkyLevel && s.reg().get<Position>(two).level == Map::kSkyLevel && !s.sat(one) && !s.sat(two); }) >= 0);
    CHECK(s.sim->workFlights().flown() == 1);
    CHECK(s.until(20000, [&] { return !s.sim->plants().has(job.stem) && !s.sim->plants().has(other); }) >= 0);
    CHECK(s.until(20000, [&] { return s.reg().get<Position>(one).level == 0 && s.reg().get<Position>(two).level == 0 && !s.sat(one) && !s.sat(two); }) >= 0);
    CHECK(s.sim->workFlights().flown() == 2);  // one trip home for both
    CHECK(s.well(one));
    CHECK(s.well(two));
}

TEST_CASE("sky tops: with the craft gone a colonist up there waits, stays alive, and the player is told once; then one comes for it") {
    TopsStage s;
    TOPS_REQUIRE(s.sim != nullptr);
    TopsStage::Errand job;
    TOPS_REQUIRE(s.errand("Drone_Skyrider", job));
    AircraftCommand gone;
    gone.action = AircraftAction::Remove;
    gone.id = job.craft;
    s.sim->submit(gone);
    s.step();
    const Entity alone = s.colonist(CellPos{job.stem.x + 1, job.stem.y, job.stem.level}, false);
    int told = 0;
    for (int i = 0; i < 9000; ++i) {
        s.step();
        for (const Event& e : s.sim->events()) {
            told += e.type == EventType::ColonistStranded && e.thing == alone ? 1 : 0;
        }
    }
    CHECK(told == 1);
    CHECK(s.reg().get<Position>(alone).level == Map::kSkyLevel);
    CHECK(s.well(alone));
    CHECK(s.reg().all_of<Stranded>(alone));
    AircraftCommand spawn;
    spawn.action = AircraftAction::Spawn;
    spawn.def = "Drone_Skyrider";
    spawn.x = static_cast<float>(job.home.x) + 0.5f;
    spawn.y = static_cast<float>(job.home.y) + 0.5f;
    s.sim->submit(spawn);
    CHECK(s.until(20000, [&] { return s.reg().get<Position>(alone).level == 0 && !s.sat(alone); }) >= 0);
    CHECK(s.well(alone));
    s.until(200, [] { return false; });
    CHECK_FALSE(s.reg().all_of<Stranded>(alone));
}

TEST_CASE("sky tops: somebody flies the shuttle up for one who is stranded and brings them home") {
    TopsStage s;
    TOPS_REQUIRE(s.sim != nullptr);
    TopsStage::Errand job;
    TOPS_REQUIRE(s.errand("Shuttle_Flyer", job));
    const Entity alone = s.colonist(CellPos{job.stem.x + 1, job.stem.y, job.stem.level}, false);
    const Entity pilot = s.colonist(s.beside(job.home, 1), false);
    const Entity idler = s.colonist(s.beside(job.home, -1), false);
    int most = 0;
    CHECK(s.until(20000, [&] {
        most = std::max(most, static_cast<int>(s.sat(pilot)) + static_cast<int>(s.sat(idler)));
        return s.sat(alone);
    }) >= 0);
    CHECK(most == 1);  // only one of the two goes
    CHECK(s.until(20000, [&] { return s.reg().get<Position>(alone).level == 0 && !s.sat(alone) && !s.sat(pilot) && !s.sat(idler) && s.reg().get<Position>(pilot).level == 0; }) >= 0);
    CHECK(s.well(alone));
    CHECK(s.well(pilot));
    CHECK(s.reg().get<Position>(idler).level == 0);
    CHECK(s.sim->workFlights().flown() == 2);  // one went, once
}
