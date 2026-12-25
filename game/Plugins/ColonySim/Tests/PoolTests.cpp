// Swimming pools and swimming for fun (docs/design/pools.md).
#include "ColonySim/BuildPlanner.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Flood.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Oil.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Plants.h"
#include "ColonySim/PoolMoves.h"
#include "ColonySim/Pools.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Things.h"
#include "ColonySim/Weather.h"
#include "ColonySim/WorkMotions.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony;

#define POOL_REQUIRE(...)                                   \
    do {                                                    \
        const bool poolOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(poolOk, #__VA_ARGS__);                \
        if (!poolOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> poolDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        CHECK(errors.empty());
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A bare flat map, clear and warm.
struct PoolYard {
    std::unique_ptr<Sim> simPtr;
    Sim& sim;

    explicit PoolYard(int size = 64) : simPtr(std::make_unique<Sim>(SimSettings{7, size, 0, 0, true, "Human", "Steel", 0}, poolDefs())), sim(*simPtr) {
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                sim.plants().remove(CellPos{x, y, 0});
            }
        }
        sim.weather().force("Clear", 400.0);
        sim.setOutdoorOverride(24.0f);
        sim.stepMany(10 * 3600);  // ten in the morning
    }
    Entity put(const char* def, int x, int y, Rot4 rot = Rot4::North) { return sim.things().spawn(def, CellPos{x, y, 0}, 1, rot); }
    void dig(int x0, int y0, int w, int h) {
        for (int y = y0; y < y0 + h; ++y) {
            for (int x = x0; x < x0 + w; ++x) {
                put("PoolBasin", x, y);
            }
        }
        sim.pools().refresh();
    }
    void water(int x0, int y0, int x1, int y1) {
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                sim.editMap().setTerrain(CellPos{x, y, 0}, Terrain::Water);
            }
        }
    }
    const Pool& pool(int i = 0) { return sim.pools().all()[static_cast<size_t>(i)]; }
    void fill() {
        for (int i = 0; i < 4000 && !sim.pools().isFull(pool()); ++i) {
            sim.pools().pourIn(pool());
        }
        sim.stepMany(300);
    }
    Entity pawn(int x, int y, ScheduleKind kind = ScheduleKind::Joy) {
        const Entity p = sim.things().spawn("Human", CellPos{x, y, 0});
        sim.jobs().addWorker(p);
        for (int h = 0; h < 24; ++h) {
            sim.submit(SetScheduleCommand{p, h, kind});
        }
        sim.step();
        return p;
    }
    Position& at(Entity p) { return sim.things().registry().get<Position>(p); }
    const Job& job(Entity p) { return sim.things().registry().get<Worker>(p).job; }
    Swim* swim(Entity p) { return sim.things().registry().try_get<Swim>(p); }
    // Bored of everything but swimming, so that is what it does.
    void wantsSwim(Entity p) {
        Joy& joy = sim.things().registry().get<Joy>(p);
        joy.level = 0.1f;
        for (const RecreationKind& kind : sim.recreation().rules().kinds) {
            if (kind.defName != "Swimming") {
                joy.addTolerance(kind.defName, 0.9f, 1.0f);
            }
        }
    }
    template <typename F>
    bool runUntil(int limit, F done) {
        for (int i = 0; i < limit && !done(); ++i) {
            sim.step();
        }
        return done();
    }
};

bool poolThought(Sim& sim, Entity pawn, const char* def) {
    for (const ThoughtView& t : sim.mood().thoughts(pawn, sim.time().seconds)) {
        if (t.def == def) {
            return true;
        }
    }
    return false;
}

const ThingView* poolView(const Snapshot& s, Entity e) {
    for (const ThingView& t : s.things) {
        if (t.id == e) {
            return &t;
        }
    }
    return nullptr;
}

}  // namespace

TEST_CASE("Pools: dug at any size, sloping from a shallow to a deep end, with steps and a ladder") {
    PoolYard y;
    y.dig(20, 20, 4, 10);
    POOL_REQUIRE(y.sim.pools().all().size() == 1);
    const Pool& pool = y.pool();
    CHECK(pool.cells.size() == 40);
    CHECK_FALSE(pool.alongX);
    const Map& map = y.sim.map();
    const float ground = map.heightAt(30.5f, 25.5f, 0);
    CHECK(ground - map.heightAt(21.5f, 20.5f, 0) == doctest::Approx(1.1f).epsilon(0.01));
    CHECK(ground - map.heightAt(21.5f, 29.5f, 0) == doctest::Approx(2.3f).epsilon(0.01));
    // One smooth bottom: no step from cell to cell.
    for (float t = 20.05f; t < 29.9f; t += 0.05f) {
        CHECK(std::fabs(map.heightAt(21.5f, t, 0) - map.heightAt(21.5f, t + 0.05f, 0)) < 0.03f);
    }
    // The ground beside it stays, and the cells can be walked.
    CHECK(map.heightAt(19.5f, 25.5f, 0) == doctest::Approx(ground));
    CHECK(map.walkable(CellPos{21, 25, 0}));
    POOL_REQUIRE(pool.fits.size() == 2);
    CHECK(pool.fits[0].kind == PoolFitKind::Steps);
    CHECK(pool.fits[0].cell.y == 20);
    CHECK(pool.fits[1].kind == PoolFitKind::Ladder);
    CHECK(pool.fits[1].cell.y == 29);
    // Both turned round.
    std::string error;
    CHECK(y.sim.facilities().command(pool.anchor, "flip", kNoEntity, error));
    CHECK(ground - map.heightAt(21.5f, 20.5f, 0) == doctest::Approx(2.3f).epsilon(0.01));
    CHECK(y.pool().fits[0].cell.y == 29);
    // A second pool apart from it, and one cell that joins them.
    y.dig(26, 20, 4, 4);
    CHECK(y.sim.pools().all().size() == 2);
    y.dig(24, 21, 2, 1);
    CHECK(y.sim.pools().all().size() == 1);
    CHECK(y.pool().cells.size() == 58);
}

TEST_CASE("Pools: water finds one level, stays in, and goes with the pool") {
    PoolYard y;
    y.dig(20, 20, 4, 10);
    y.fill();
    y.sim.stepMany(900);
    const Pool& pool = y.pool();
    CHECK(y.sim.pools().isFull(pool));
    CHECK(y.sim.pools().waterM3(pool) == doctest::Approx(pool.fullM3).epsilon(0.02));
    CHECK(y.sim.pools().level(pool) == doctest::Approx(pool.full).epsilon(0.002));
    for (const CellPos c : pool.edge) {
        CHECK(y.sim.flood().depth(c) == doctest::Approx(0.0f));
    }
    CHECK_FALSE(y.sim.flood().openTo(pool.cells.front(), CellPos{19, 20, 0}));
    CHECK(y.sim.map().waterDepthAt(21.5f, 29.5f, 0) == doctest::Approx(2.18f).epsilon(0.02));
    // A game day: tiles soak nothing up, only the sun takes a little.
    const double before = y.sim.pools().waterM3(pool);
    y.sim.stepMany(7200);
    CHECK(y.sim.pools().waterM3(y.pool()) > before - 0.05);
    // Emptied through the drain.
    std::string error;
    CHECK(y.sim.facilities().command(pool.anchor, "empty", kNoEntity, error));
    CHECK(y.runUntil(4000, [&] { return y.sim.pools().waterM3(y.pool()) < 0.05; }));
    // Filled in: no hole, no water.
    CHECK(y.sim.facilities().command(y.pool().anchor, "empty", kNoEntity, error));
    y.fill();
    const float ground = y.sim.map().heightAt(30.5f, 25.5f, 0);
    for (int yy = 20; yy < 30; ++yy) {
        for (int x = 20; x < 24; ++x) {
            y.sim.things().destroy(y.sim.map().buildingAt(CellPos{x, yy, 0}));
        }
    }
    y.sim.stepMany(60);
    CHECK(y.sim.pools().all().empty());
    CHECK(y.sim.flood().totalM3() == doctest::Approx(0.0));
    CHECK(y.sim.map().heightAt(21.5f, 29.5f, 0) == doctest::Approx(ground));
}

TEST_CASE("Pools: an open pipe valve fills one and stops when it is full") {
    PoolYard y;
    y.water(0, 10, 10, 20);
    y.put("WaterPump", 12, 16, Rot4::West);
    for (int x = 15; x < 25; ++x) {
        y.put("Pipe", x, 16);
    }
    const Entity valve = y.put("PipeValve", 25, 16);
    y.put("GeothermalGenerator", 40, 40);
    y.dig(26, 14, 3, 5);
    y.put("WoodFiredGenerator", 12, 20);
    for (int k = 18; k < 20; ++k) {
        y.put("PowerConduit", 12, k);
    }
    for (const auto e : y.sim.things().registry().view<Fuel>()) {
        y.sim.things().registry().get<Fuel>(e).amount = 1.0e6f;
    }
    y.sim.stepMany(5);
    std::string error;
    CHECK(y.sim.oil().command(valve, "open", error));
    CHECK(y.runUntil(6000, [&] { return y.sim.pools().isFull(y.pool()); }));
    y.sim.stepMany(1500);
    CHECK(y.sim.pools().isFull(y.pool()));
    CHECK(y.sim.pools().level(y.pool()) < y.pool().rim - 0.05f);
    for (const CellPos c : y.pool().edge) {
        CHECK(y.sim.flood().depth(c) < 0.001f);
    }
}

TEST_CASE("Pools: haulers carry water from a lake") {
    PoolYard y;
    y.water(0, 0, 8, 63);
    y.dig(16, 20, 2, 3);
    POOL_REQUIRE(y.pool().hasSource);
    CHECK(y.pool().source.x == 9);
    const Entity hauler = y.pawn(12, 20, ScheduleKind::Work);
    CHECK(y.runUntil(600, [&] { return y.job(hauler).type == JobType::FillPool; }));
    CHECK(y.runUntil(4000, [&] { return y.sim.pools().waterM3(y.pool()) >= 0.39; }));
    const double first = y.sim.pools().waterM3(y.pool());
    CHECK(y.runUntil(4000, [&] { return y.sim.pools().waterM3(y.pool()) >= first + 0.39; }));
    std::string error;
    CHECK(y.sim.facilities().command(y.pool().anchor, "hand", kNoEntity, error));
    y.sim.stepMany(1500);
    CHECK(y.job(hauler).type != JobType::FillPool);
    // Filled by other means, nobody carries.
    CHECK(y.sim.facilities().command(y.pool().anchor, "hand", kNoEntity, error));
    CHECK(y.sim.pools().wantsWater(y.pool()));
    y.fill();
    CHECK_FALSE(y.sim.pools().wantsWater(y.pool()));
}

TEST_CASE("Pools: a colonist swims lengths, rests, gets out and is the better for it") {
    PoolYard y;
    y.dig(20, 20, 5, 12);
    y.fill();
    const Entity p = y.pawn(17, 24);
    y.wantsSwim(p);
    POOL_REQUIRE(y.runUntil(3000, [&] { return y.swim(p) != nullptr; }));
    CHECK(y.job(p).thing == y.pool().anchor);
    std::set<SwimStroke> seen;
    float along = 0.0f;
    float left = 100.0f;
    float right = 0.0f;
    float fastest = 0.0f;
    bool worn = true;
    const Joy& joy = y.sim.things().registry().get<Joy>(p);
    const float joyBefore = joy.level;
    int steps = 0;
    while (y.swim(p) != nullptr && steps < 12000) {
        const Swim& s = *y.swim(p);
        const Position was = y.at(p);
        y.sim.step();
        ++steps;
        if (y.swim(p) == nullptr) {
            break;
        }
        const Position now = y.at(p);
        fastest = std::max(fastest, std::hypot(now.x - was.x, now.y - was.y));
        seen.insert(s.stroke);
        if (s.phase == SwimPhase::Water) {
            CHECK(y.sim.map().hasPool(cellOf(now)));
            left = std::min(left, now.y);
            right = std::max(right, now.y);
            // Its arms never reach into the tiles.
            CHECK(now.x > 20.3f);
            CHECK(now.x < 24.7f);
            CHECK(now.y > 20.6f);
            CHECK(now.y < 31.4f);
        }
        if (steps % 200 == 0) {
            Snapshot shot;
            y.sim.writeSnapshot(shot);
            const ThingView* v = poolView(shot, p);
            POOL_REQUIRE(v != nullptr);
            worn = worn && v->swimwear;
        }
        along += std::hypot(now.x - was.x, now.y - was.y);
    }
    CHECK(worn);
    CHECK(steps > 1500);
    CHECK(right - left > 6.0f);    // whole lengths
    CHECK(along > 25.0f);
    CHECK(fastest * 30.0f < 2.0f);  // m/s: a person, not a dolphin
    CHECK(seen.size() >= 4);
    CHECK(joy.level > joyBefore + 0.1f);
    CHECK_FALSE(y.sim.map().hasPool(cellOf(y.at(p))));  // out on the edge
    CHECK(poolThought(y.sim, p, "Swam"));
    CHECK(y.sim.things().registry().get<SwimFresh>(p).until > y.sim.time().seconds);
}

TEST_CASE("Pools: several swim at once and keep apart, indoors too") {
    PoolYard y;
    for (int yy = 16; yy <= 34; ++yy) {
        for (int x = 16; x <= 30; ++x) {
            if (x == 16 || x == 30 || yy == 16 || yy == 34) {
                y.put(x == 16 && yy == 20 ? "Door" : "Wall", x, yy);
            }
        }
    }
    y.dig(20, 19, 7, 12);
    y.fill();
    std::vector<Entity> pawns;
    for (int i = 0; i < 4; ++i) {
        pawns.push_back(y.pawn(18, 18 + 2 * i));
        y.wantsSwim(pawns.back());
    }
    int together = 0;
    int close = 0;
    int looked = 0;
    for (int i = 0; i < 6000; ++i) {
        y.sim.step();
        std::vector<Position> wet;
        for (const Entity p : pawns) {
            if (const Swim* s = y.swim(p); s != nullptr && s->phase == SwimPhase::Water) {
                wet.push_back(y.at(p));
            }
        }
        together = std::max(together, static_cast<int>(wet.size()));
        for (size_t a = 0; a < wet.size(); ++a) {
            for (size_t b = a + 1; b < wet.size(); ++b) {
                ++looked;
                close += std::hypot(wet[a].x - wet[b].x, wet[a].y - wet[b].y) < 0.7f ? 1 : 0;
            }
        }
    }
    CHECK(together >= 3);
    CHECK(looked > 500);
    MESSAGE("too close in " << close << " of " << looked);
    CHECK(close * 50 <= looked);
}

TEST_CASE("Pools: off the bank of a lake by day, not by night, not in the cold") {
    PoolYard y;
    y.water(30, 0, 63, 63);
    const Entity p = y.pawn(24, 30);
    y.wantsSwim(p);
    const int hour = y.sim.time().hourOfDay();
    CHECK(hour >= 6);
    int dx = 0;
    int dy = 0;
    CHECK(y.sim.pools().shoreWay(CellPos{29, 30, 0}, dx, dy));
    CHECK(dx > 0);
    CHECK_FALSE(y.sim.pools().shoreWay(CellPos{26, 30, 0}, dx, dy));
    POOL_REQUIRE(y.runUntil(3000, [&] { return y.swim(p) != nullptr && y.swim(p)->phase == SwimPhase::Water; }));
    CHECK(y.job(p).thing == kNoEntity);
    CHECK(y.at(p).x > 30.0f);
    float furthest = 0.0f;
    CHECK(y.runUntil(9000, [&] {
        furthest = std::max(furthest, y.at(p).x);
        return y.swim(p) == nullptr;
    }));
    CHECK(furthest < 50.0f);
    CHECK(y.at(p).x < 30.0f);  // back on the bank
    CHECK(poolThought(y.sim, p, "Swam"));
}

TEST_CASE("Pools: water cools a body in the heat, and calls off a swim that has no water left") {
    PoolYard y;
    y.dig(20, 20, 4, 8);
    y.fill();
    const Entity p = y.pawn(18, 22);
    y.wantsSwim(p);
    POOL_REQUIRE(y.runUntil(3000, [&] { return y.swim(p) != nullptr && y.swim(p)->phase == SwimPhase::Water; }));
    y.sim.temperature().setOutdoor(45.0f);
    CHECK(y.sim.temperature().temperatureAt(cellOf(y.at(p))) > 40.0f);
    CHECK(y.sim.temperature().ambientOf(p) == doctest::Approx(26.0f));
    y.sim.temperature().setOutdoor(20.0f);
    CHECK(y.sim.temperature().ambientOf(p) < 26.0f);
    std::string error;
    CHECK(y.sim.facilities().command(y.pool().anchor, "empty", kNoEntity, error));
    CHECK(y.runUntil(1500, [&] { return y.swim(p) == nullptr; }));
}

TEST_CASE("Pools: a drafted swimmer drops its swim, and walkers go round the edge") {
    PoolYard y;
    y.dig(20, 10, 4, 12);
    y.fill();
    const Entity p = y.pawn(18, 12);
    y.wantsSwim(p);
    POOL_REQUIRE(y.runUntil(3000, [&] { return y.swim(p) != nullptr && y.swim(p)->phase == SwimPhase::Water; }));
    y.sim.jobs().interrupt(p, "called");
    CHECK(y.swim(p) == nullptr);
    std::vector<CellPos> path;
    const PathTicket ticket = y.sim.pathfinder().request(CellPos{16, 16, 0}, CellPos{28, 16, 0});
    y.sim.pathfinder().update(1000000);
    CHECK(y.sim.pathfinder().takePath(ticket, path));
    CHECK(path.size() > 4);
    for (const CellPos c : path) {
        CHECK_FALSE(y.sim.map().hasPool(c));
    }
}

TEST_CASE("Pools: a full pool whose ends are swapped keeps its water, level over the new bottom") {
    PoolYard y;
    y.dig(20, 20, 4, 10);
    y.fill();
    y.sim.stepMany(300);
    const double before = y.sim.pools().waterM3(y.pool());
    CHECK(y.sim.flood().depth(CellPos{21, 20, 0}) == doctest::Approx(0.98f).epsilon(0.03));
    std::string error;
    CHECK(y.sim.facilities().command(y.pool().anchor, "flip", kNoEntity, error));
    y.sim.stepMany(30);
    CHECK(y.sim.pools().waterM3(y.pool()) == doctest::Approx(before).epsilon(0.001));
    CHECK(y.sim.flood().depth(CellPos{21, 20, 0}) == doctest::Approx(2.18f).epsilon(0.02));
    CHECK(y.sim.flood().depth(CellPos{21, 29, 0}) == doctest::Approx(0.98f).epsilon(0.03));
}

TEST_CASE("Pools: a pool, its water and its swimmers survive a save") {
    PoolYard y;
    y.dig(20, 20, 5, 12);
    y.fill();
    const Entity p = y.pawn(17, 24);
    y.wantsSwim(p);
    POOL_REQUIRE(y.runUntil(3000, [&] { return y.swim(p) != nullptr && y.swim(p)->phase == SwimPhase::Water; }));
    std::string error;
    CHECK(y.sim.facilities().command(y.pool().anchor, "flip", kNoEntity, error));
    y.sim.stepMany(200);
    SaveLoadResult loaded = loadSim(saveSim(y.sim), poolDefs());
    INFO(loaded.error);
    const std::unique_ptr<Sim> back = std::move(loaded.sim);
    POOL_REQUIRE(back != nullptr);
    back->setOutdoorOverride(24.0f);
    CHECK(back->stateHash() == y.sim.stateHash());
    CHECK(back->pools().all().size() == 1);
    CHECK(back->pools().waterM3(back->pools().all()[0]) == doctest::Approx(y.sim.pools().waterM3(y.pool())));
    for (int i = 0; i < 3000; ++i) {
        back->step();
        y.sim.step();
    }
    CHECK(back->stateHash() == y.sim.stateHash());
}

TEST_CASE("Pools: planned by dragging, built by a colonist, and the panel says how full it is") {
    PoolYard y;
    const DefId basin = y.sim.defs().idOf("Things", "PoolBasin");
    POOL_REQUIRE(basin.valid());
    CHECK(y.sim.defs().get(basin).text("building.dragShape") == "Filled");
    const Entity builder = y.pawn(18, 18, ScheduleKind::Work);
    (void)builder;
    for (int i = 0; i < 2; ++i) {
        y.sim.things().spawn("BlocksGranite", CellPos{17, 17 + i, 0}, 40);
    }
    for (int x = 20; x < 22; ++x) {
        for (int yy = 20; yy < 22; ++yy) {
            y.sim.submit(PlaceBlueprintCommand{"PoolBasin", "BlocksGranite", CellPos{x, yy, 0}, Rot4::North});
        }
    }
    CHECK(y.runUntil(20000, [&] { return y.sim.pools().all().size() == 1 && y.pool().cells.size() == 4; }));
    const std::vector<std::string> lines = y.sim.facilities().lines(y.pool().anchor);
    CHECK(std::any_of(lines.begin(), lines.end(), [](const std::string& l) { return l.find("Water: 0 of") != std::string::npos; }));
    CHECK(y.sim.facilities().actions(y.pool().anchor).size() == 3);
}

TEST_CASE("Pools: in over the edge or by the ladder, and out again, by the recorded moves") {
    PoolYard y;
    y.dig(20, 20, 5, 12);
    y.fill();
    const Pool& pool = y.pool();
    const auto ladder = std::find_if(pool.fits.begin(), pool.fits.end(), [](const PoolFit& f) { return f.kind == PoolFitKind::Ladder; });
    POOL_REQUIRE(ladder != pool.fits.end());
    const CellPos atLadder{ladder->cell.x - ladder->intoX, ladder->cell.y - ladder->intoY, 0};
    CHECK(y.sim.pools().moves().moves.size() == 4);
    struct Case {
        CellPos stand;
        SwimStroke in;
        SwimStroke out;
    };
    for (const Case& c : {Case{atLadder, SwimStroke::LadderIn, SwimStroke::LadderOut}, Case{CellPos{19, 28, 0}, SwimStroke::SitIn, SwimStroke::PullOut}}) {
        const Entity p = y.pawn(c.stand.x, c.stand.y, ScheduleKind::Work);
        y.sim.things().registry().get<Worker>(p).job = Job{};
        PoolSystem& pools = y.sim.pools();
        // Played by hand: what the job does each step, without the wait for it to be chosen.
        if (c.in == SwimStroke::SitIn) {
            pools.setGirth([](Entity) { return 2.0f; });
        }
        Position& at = y.at(p);
        at.x = static_cast<float>(c.stand.x) + 0.5f;
        at.y = static_cast<float>(c.stand.y) + 0.5f;
        POOL_REQUIRE(pools.begin(p, &pool, y.sim.time().steps));
        CHECK(y.swim(p)->move == c.in);
        std::set<SwimStroke> seen;
        bool outside = false;
        float jump = 0.0f;
        int64_t step = y.sim.time().steps;
        const auto play = [&](bool done) {
            const bool on = pools.swim(p, &pool, ++step, done);
            Swim& s = *y.swim(p);
            const float left = std::hypot(s.toX - at.x, s.toY - at.y);
            const float pace = swimIsMove(s.stroke) ? std::min(s.pace, left) : s.phase == SwimPhase::Change ? 0.0f : std::min(0.04f, left);
            jump = std::max(jump, pace);
            if (left > 1.0e-5f) {
                at.x += (s.toX - at.x) / left * pace;
                at.y += (s.toY - at.y) / left * pace;
            }
            seen.insert(s.stroke);
            return on;
        };
        for (int i = 0; i < 1000 && y.swim(p)->phase != SwimPhase::Water; ++i) {
            CHECK(play(false));
        }
        CHECK(seen.count(c.in) == 1);
        CHECK(y.swim(p)->phase == SwimPhase::Water);
        CHECK(pools.poolAt(cellOf(at)) == &pool);
        for (int i = 0; i < 3000 && !outside; ++i) {
            outside = !play(true);
        }
        CHECK(outside);
        CHECK(seen.count(c.out) == 1);
        CHECK_FALSE(y.sim.map().hasPool(cellOf(at)));
        CHECK(jump < 0.06f);  // under 2 m/s: carried along, never thrown
        y.sim.things().registry().remove<Swim>(p);
        pools.setGirth([](Entity) { return 0.0f; });
        at.x = 40.5f;
        at.y = 40.5f;
    }
}

TEST_CASE("Pools: a move over the edge is drawn at the edge by the sim's own clock, and survives a save") {
    PoolYard y;
    y.dig(20, 20, 5, 12);
    y.fill();
    const Entity p = y.pawn(17, 26);
    y.sim.things().registry().get_or_emplace<PawnLooks>(p).height = 1.0f;
    y.wantsSwim(p);
    std::set<SwimStroke> seen;
    bool drawn = false;
    bool saved = false;
    float last = -1.0f;
    POOL_REQUIRE(y.runUntil(3000, [&] { return y.swim(p) != nullptr; }));
    for (int i = 0; i < 14000 && y.swim(p) != nullptr; ++i) {
        const Swim was = *y.swim(p);
        if (swimIsMove(was.stroke)) {
            seen.insert(was.stroke);
            Snapshot shot;
            y.sim.writeSnapshot(shot);
            const ThingView* v = poolView(shot, p);
            POOL_REQUIRE(v != nullptr);
            POOL_REQUIRE(v->motion >= 0);
            const MotionView& m = shot.motions[static_cast<size_t>(v->motion)];
            drawn = true;
            CHECK(m.placed);
            CHECK(m.x == doctest::Approx(was.edgeX));
            CHECK(m.y == doctest::Approx(was.edgeY));
            CHECK(std::fabs(m.faceX) + std::fabs(m.faceY) == doctest::Approx(1.0f));
            CHECK((m.sync >= last || m.sync == 0.0f));
            last = m.sync;
            if (!saved && m.sync > 1.0f) {
                saved = true;
                SaveLoadResult loaded = loadSim(saveSim(y.sim), poolDefs());
                INFO(loaded.error);
                const std::unique_ptr<Sim> back = std::move(loaded.sim);
                POOL_REQUIRE(back != nullptr);
                back->setOutdoorOverride(24.0f);
                CHECK(back->stateHash() == y.sim.stateHash());
                for (int k = 0; k < 400; ++k) {
                    back->step();
                    y.sim.step();
                }
                CHECK(back->stateHash() == y.sim.stateHash());
                last = -1.0f;
                continue;
            }
        }
        y.sim.step();
    }
    CHECK(drawn);
    CHECK(saved);
    CHECK(seen.size() >= 1);
}

TEST_CASE("Pools: hands and feet belong on the edge and the ladder, for every size") {
    const PoolMoveBook book = PoolMoveBook::read(*poolDefs());
    POOL_REQUIRE(book.moves.size() == 4);
    for (const PoolMove& m : book.moves) {
        const MotionBook motions = MotionBook::read(*poolDefs());
        const WorkMotion* played = motions.during(swimStrokeName(m.stroke));
        POOL_REQUIRE(played != nullptr);
        CHECK(motions.takes[static_cast<size_t>(played->main)].name == m.clip);
        CHECK(motions.takes[static_cast<size_t>(played->main)].seconds == doctest::Approx(m.seconds));
        CHECK(m.startOutM * m.endOutM < 0.0f);  // from one side of the edge to the other
        CHECK((m.startOutM > 0.0f) == m.into);
        bool held = false;
        for (double t = 0.0; t < static_cast<double>(m.seconds); t += 0.05) {
            for (const double size : {0.85, 1.0, 1.1}) {
                const poolmove::Contacts c = poolmove::contacts(m, t, size);
                for (int s = 0; s < 2; ++s) {
                    poolmove::Hand hand = c.hand[s];
                    CHECK(hand.weight >= 0.0);
                    CHECK(hand.weight <= 1.0);
                    if (hand.weight > 0.99) {
                        held = true;
                        // On the stone, or on a rail (half a metre apart, 17 cm off the wall).
                        CHECK(hand.wrist.z > (m.ladder ? -0.1 : 0.05));
                        CHECK(hand.wrist.z < (m.ladder ? 1.0 : 0.35));
                        if (m.ladder) {
                            CHECK(std::fabs(std::fabs(hand.wrist.x) - 0.25) < 0.06);
                        }
                    }
                    // Within easy reach the hand goes round the rail as it should, or no further off than a wrist bends.
                    poolmove::Hand close = hand;
                    poolmove::settle(m, close, arm::sub(hand.wrist, arm::mul(hand.fingers, 0.35)), 0.27, 0.25, size);
                    CHECK(close.weight == doctest::Approx(hand.weight));
                    CHECK(arm::dot(close.fingers, hand.fingers) > (m.ladder ? 0.8 : 0.4));
                    // An arm that is too short lets go; it is never pulled out straight.
                    const arm::V3 shoulder = arm::add(hand.wrist, arm::V3{0.0, 0.3, 0.6});
                    poolmove::settle(m, hand, shoulder, 0.27, 0.25, size);
                    CHECK(hand.weight == doctest::Approx(0.0));
                    if (m.ladder && c.foot[s].weight > 0.99 && c.foot[s].ankle.y < 0.0) {
                        CHECK(c.foot[s].ankle.z > 0.0);  // out on the stones: over them
                    }
                }
            }
        }
        CHECK(held);
    }
    CHECK(poolmove::ladderFits(0.0));
    CHECK_FALSE(poolmove::ladderFits(2.0));
}
