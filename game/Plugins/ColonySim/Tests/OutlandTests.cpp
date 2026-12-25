#include "ColonySim/Caravans.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Regions.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Needs.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/Outland.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"
#include "ColonySim/Water.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// Out past the map's edge (docs/design/outland.md).

#define OUTLAND_REQUIRE(cond)                           \
    do {                                                \
        const bool outlandOk = static_cast<bool>(cond); \
        CHECK_MESSAGE(outlandOk, #cond);                \
        if (!outlandOk) {                               \
            return;                                     \
        }                                               \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> outlandDefs() {
    static std::shared_ptr<const DefDatabase> db;
    if (db == nullptr) {
        auto loaded = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *loaded, errors);
        db = loaded;
    }
    return db;
}

SimSettings outlandSettings(int size = 256) {
    SimSettings s;
    s.seed = 42;
    s.mapSize = size;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    return s;
}

Entity outlandColonist(Sim& sim) {
    std::vector<Entity> pawns;
    for (const auto [e, c, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
        (void)pos;
        if (!c.protagonist) {
            pawns.push_back(e);
        }
    }
    std::sort(pawns.begin(), pawns.end());
    return pawns.empty() ? kNoEntity : pawns.front();
}

bool outlandFailed(const Sim& sim, uint64_t id) {
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed && e.command == id) {
            return true;
        }
    }
    return false;
}

// An open point (no tree, no deep water) about `out` metres west of the map, near the middle row, with nothing in the way from the edge.
bool outlandOpenPoint(const Sim& sim, float out, float& x, float& y) {
    const Map& map = sim.map();
    for (int k = 0; k < 200; ++k) {
        x = -out - static_cast<float>(k % 10);
        y = static_cast<float>(map.height() / 2 + (k / 10) * 3) + 0.5f;
        bool open = true;
        for (float way = x; way < 6.0f && open; way += 0.5f) {
            open = swimmerFitsAt(map, way, y, kPawnRadius, 0);
        }
        if (open) {
            return true;
        }
    }
    return false;
}

const ThingView* outlandView(const Sim& sim, Entity pawn, Snapshot& snap) {
    sim.writeSnapshot(snap);
    return snap.find(pawn);
}

}  // namespace

TEST_CASE("outland: the land past the edge is attached on a big map and meets the edge") {
    Sim sim(outlandSettings(), outlandDefs());
    const Map& map = sim.map();
    OUTLAND_REQUIRE(sim.outerLand() != nullptr);
    CHECK(map.outerLand() == sim.outerLand());
    // Heights just outside the edge are close to the drawn edge's (no cliff where the map ends).
    int far = 0;
    for (int y = 10; y < map.height() - 10; y += 7) {
        // Rock is drawn as a block of its rockHeight on its ground (TerrainDraw.h); the land outside meets the drawn top.
        const float in = map.heightAt(0.0f, static_cast<float>(y)) + (map.terrain(0, y) == Terrain::Rock ? map.rockHeight(CellPos{0, y, 0}) : 0.0f);
        const float out = map.heightAt(-0.5f, static_cast<float>(y));
        if (std::fabs(in - out) > 1.0f) {
            ++far;
        }
    }
    CHECK(far <= 2);
    // Inside reach counts, past it doesn't.
    CHECK(map.inOuterReach(-10.0f, 50.0f));
    CHECK_FALSE(map.inOuterReach(10.0f, 50.0f));
    CHECK_FALSE(map.inOuterReach(-map.outerReach() - 5.0f, 50.0f));
    // Tree cells out there are solid for walkers.
    int trees = 0;
    int blocked = 0;
    for (int y = 0; y < map.height(); ++y) {
        for (int x = -40; x < 0; ++x) {
            if (sim.outerLand()->treeAt(x, y)) {
                ++trees;
                blocked += map.outsideOpen(x, y) ? 0 : 1;
            }
        }
    }
    CHECK(trees == blocked);
}

TEST_CASE("outland: no land past the edge on a small map") {
    Sim sim(outlandSettings(64), outlandDefs());
    CHECK(sim.outerLand() == nullptr);
    CHECK_FALSE(sim.map().inOuterReach(-5.0f, 10.0f));
    const Entity pawn = outlandColonist(sim);
    OUTLAND_REQUIRE(pawn != kNoEntity);
    const uint64_t id = sim.submit(OutingCommand{pawn, -10.0f, 10.0f});
    sim.step();
    CHECK(outlandFailed(sim, id));
}

TEST_CASE("outland: a colonist sent out walks past the edge, waits, and comes back when told") {
    Sim sim(outlandSettings(), outlandDefs());
    sim.stepMany(5);
    const Entity pawn = outlandColonist(sim);
    OUTLAND_REQUIRE(pawn != kNoEntity);
    float tx = 0.0f;
    float ty = 0.0f;
    OUTLAND_REQUIRE(outlandOpenPoint(sim, 25.0f, tx, ty));
    const uint64_t id = sim.submit(OutingCommand{pawn, tx, ty});
    bool out = false;
    for (int i = 0; i < 9000 && !out; ++i) {
        sim.step();
        CHECK_FALSE(outlandFailed(sim, id));
        const Outing* o = sim.things().registry().try_get<Outing>(pawn);
        out = o != nullptr && o->leg == OutingLeg::Waiting;
    }
    OUTLAND_REQUIRE(out);
    // What it was doing on the map ended: a doctor sent out held its patient still for hours.
    CHECK(sim.things().registry().get<Worker>(pawn).job.type == JobType::None);
    const Position& pos = sim.things().registry().get<Position>(pawn);
    CHECK(OutlandSystem::offMap(sim.map(), pos.x, pos.y));
    CHECK(std::hypot(pos.x - tx, pos.y - ty) < 1.5f);
    Snapshot snap;
    const ThingView* view = outlandView(sim, pawn, snap);
    OUTLAND_REQUIRE(view != nullptr);
    CHECK(view->outside);
    CHECK(view->outing == static_cast<uint8_t>(OutingLeg::Waiting) + 1);
    CHECK(std::fabs(view->z - sim.map().heightAt(pos.x, pos.y)) < 0.01f);
    // It stands out there (no job pulls it home) for a while.
    sim.stepMany(300);
    CHECK(OutlandSystem::offMap(sim.map(), sim.things().registry().get<Position>(pawn).x, sim.things().registry().get<Position>(pawn).y));

    // Back to a cell near the middle.
    const CellPos home{sim.map().width() / 2, sim.map().height() / 2, 0};
    CellPos target = home;
    for (int r = 0; r < 20 && !sim.map().walkable(target); ++r) {
        target.x = home.x + r;
    }
    const uint64_t back = sim.submit(OutingCommand{pawn, static_cast<float>(target.x) + 0.5f, static_cast<float>(target.y) + 0.5f});
    bool done = false;
    for (int i = 0; i < 12000 && !done; ++i) {
        sim.step();
        CHECK_FALSE(outlandFailed(sim, back));
        done = !sim.things().registry().all_of<Outing>(pawn);
    }
    CHECK(done);
    const Position& after = sim.things().registry().get<Position>(pawn);
    CHECK_FALSE(OutlandSystem::offMap(sim.map(), after.x, after.y));
    CHECK(std::hypot(after.x - (static_cast<float>(target.x) + 0.5f), after.y - (static_cast<float>(target.y) + 0.5f)) < 2.0f);
}

TEST_CASE("outland: orders past the reach or onto a tree are refused") {
    Sim sim(outlandSettings(), outlandDefs());
    const Entity pawn = outlandColonist(sim);
    OUTLAND_REQUIRE(pawn != kNoEntity);
    const uint64_t tooFar = sim.submit(OutingCommand{pawn, -sim.map().outerReach() - 50.0f, 100.0f});
    int treeX = 0;
    int treeY = 0;
    bool found = false;
    for (int y = 0; y < sim.map().height() && !found; ++y) {
        for (int x = -60; x < -2 && !found; ++x) {
            if (sim.outerLand()->treeAt(x, y)) {
                treeX = x;
                treeY = y;
                found = true;
            }
        }
    }
    sim.step();
    CHECK(outlandFailed(sim, tooFar));
    if (found) {
        const uint64_t onTree = sim.submit(OutingCommand{pawn, static_cast<float>(treeX) + 0.5f, static_cast<float>(treeY) + 0.5f});
        sim.step();
        CHECK(outlandFailed(sim, onTree));
    }
}

TEST_CASE("outland: a colonist left out there walks home by itself, and a hungry one does too") {
    Sim sim(outlandSettings(), outlandDefs());
    sim.stepMany(5);
    const Entity pawn = outlandColonist(sim);
    OUTLAND_REQUIRE(pawn != kNoEntity);
    float tx = 0.0f;
    float ty = 0.0f;
    OUTLAND_REQUIRE(outlandOpenPoint(sim, 12.0f, tx, ty));
    // Put straight out there (as a loaded game or a let-go player's colonist would be): it walks home.
    Position& pos = sim.things().registry().get<Position>(pawn);
    pos.x = tx;
    pos.y = ty;
    bool home = false;
    for (int i = 0; i < 4000 && !home; ++i) {
        sim.step();
        const Position& p = sim.things().registry().get<Position>(pawn);
        home = !OutlandSystem::offMap(sim.map(), p.x, p.y) && !sim.things().registry().all_of<Outing>(pawn);
    }
    CHECK(home);

    // Sent out, then hungry: it turns for home.
    sim.submit(OutingCommand{pawn, tx, ty});
    bool waiting = false;
    for (int i = 0; i < 9000 && !waiting; ++i) {
        sim.step();
        const Outing* o = sim.things().registry().try_get<Outing>(pawn);
        waiting = o != nullptr && o->leg == OutingLeg::Waiting;
    }
    OUTLAND_REQUIRE(waiting);
    sim.things().registry().get<Needs>(pawn).food = 0.05f;
    sim.step();
    const Outing* o = sim.things().registry().try_get<Outing>(pawn);
    OUTLAND_REQUIRE(o != nullptr);
    CHECK(o->leg == OutingLeg::Home);
    CHECK(o->byItself);
}

// Soak, home map 500 seed 515 day 2: a colonist sent out had a breakdown there, stood still for ten hours and died of an infection.
TEST_CASE("outland: a colonist who has a mental break out there walks home first and has it there") {
    Sim sim(outlandSettings(), outlandDefs());
    sim.stepMany(5);
    const Entity pawn = outlandColonist(sim);
    OUTLAND_REQUIRE(pawn != kNoEntity);
    float tx = 0.0f;
    float ty = 0.0f;
    OUTLAND_REQUIRE(outlandOpenPoint(sim, 12.0f, tx, ty));
    sim.submit(OutingCommand{pawn, tx, ty});
    const entt::registry& reg = sim.things().registry();
    bool waiting = false;
    for (int i = 0; i < 9000 && !waiting; ++i) {
        sim.step();
        const Outing* o = reg.try_get<Outing>(pawn);
        waiting = o != nullptr && o->leg == OutingLeg::Waiting;
    }
    OUTLAND_REQUIRE(waiting);
    sim.submit(StartMentalBreakCommand{pawn, "WanderSad"});
    sim.step();
    OUTLAND_REQUIRE(reg.all_of<MentalBreaker>(pawn));
    OUTLAND_REQUIRE(reg.get<MentalBreaker>(pawn).active);
    bool home = false;
    for (int i = 0; i < 4000 && !home; ++i) {
        sim.step();
        const Position& p = reg.get<Position>(pawn);
        home = !OutlandSystem::offMap(sim.map(), p.x, p.y);
    }
    CHECK(home);
    CHECK(reg.get<MentalBreaker>(pawn).active);
    // On the map the break has it again: it wanders and stays there.
    sim.stepMany(300);
    const Position& p = reg.get<Position>(pawn);
    CHECK_FALSE(OutlandSystem::offMap(sim.map(), p.x, p.y));
    CHECK_FALSE(reg.all_of<Outing>(pawn));
}

TEST_CASE("outland: somebody set down right against a tree out there gets away from it and comes home") {
    // One stood 11 cm from a trunk, 2 m from home, until it starved (soak, jungle 384 seed 603 day 4).
    Sim sim(outlandSettings(), outlandDefs());
    sim.stepMany(5);
    const Entity pawn = outlandColonist(sim);
    OUTLAND_REQUIRE(pawn != kNoEntity);
    // A tree a few metres out, with open ground about it.
    const Map& map = sim.map();
    CellPos tree{-1, -1, 0};
    for (int y = -3; y >= -9 && tree.x < 0; --y) {
        for (int x = 20; x < map.width() - 20 && tree.x < 0; ++x) {
            bool alone = !map.outsideOpen(x, y);
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    alone = alone && ((dx == 0 && dy == 0) || map.outsideOpen(x + dx, y + dy));
                }
            }
            if (alone) {
                tree = CellPos{x, y, 0};
            }
        }
    }
    OUTLAND_REQUIRE(tree.x >= 0);
    const float x = static_cast<float>(tree.x);
    const float y = static_cast<float>(tree.y);
    const Position spots[] = {{x - 0.1f, y + 0.3f, 0}, {x + 1.1f, y + 0.3f, 0}, {x + 0.5f, y - 0.1f, 0}, {x + 0.5f, y + 1.1f, 0}, {x + 0.5f, y + 0.5f, 0}};
    for (const Position& spot : spots) {
        CAPTURE(spot.x - x);
        CAPTURE(spot.y - y);
        sim.things().registry().get<Position>(pawn) = spot;
        bool home = false;
        for (int i = 0; i < 2000 && !home; ++i) {
            sim.step();
            const Position& p = sim.things().registry().get<Position>(pawn);
            home = !OutlandSystem::offMap(map, p.x, p.y) && !sim.things().registry().all_of<Outing>(pawn);
        }
        CHECK(home);
    }
}

TEST_CASE("outland: walking home past a corner of rock goes round it, at a walk") {
    // Two systems moved whoever was out there: it went at twice its pace, and coasted into the rock for good (soak, jungle 384 seed 604).
    Sim sim(outlandSettings(), outlandDefs());
    sim.stepMany(5);
    const Entity pawn = outlandColonist(sim);
    OUTLAND_REQUIRE(pawn != kNoEntity);
    Map& map = const_cast<Map&>(sim.map());
    const int w = map.width();
    // The whole north side is rock, so the way in is round one of the corners.
    for (int y = 0; y < 12; ++y) {
        for (int x = 0; x < w; ++x) {
            map.setTerrain(CellPos{x, y, 0}, Terrain::Rock);
        }
    }
    entt::registry& reg = sim.things().registry();
    int tried = 0;
    for (const int fromCorner : {3, 6, 9, 12, 15}) {
        for (const bool east : {false, true}) {
            const int x = east ? w - 1 - fromCorner : fromCorner;
            if (!map.outsideOpen(x, -2)) {
                continue;
            }
            CAPTURE(x);
            ++tried;
            reg.get<Position>(pawn) = Position{static_cast<float>(x) + 0.5f, -1.5f, 0};
            bool home = false;
            bool inRock = false;
            float fastest = 0.0f;
            for (int i = 0; i < 3000 && !home; ++i) {
                const Position before = reg.get<Position>(pawn);
                sim.step();
                const Position& p = reg.get<Position>(pawn);
                const CellPos c{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), 0};
                const bool out = OutlandSystem::offMap(map, p.x, p.y);
                inRock = inRock || (!out && !map.walkable(c));
                if (out) {
                    fastest = std::max(fastest, std::hypot(p.x - before.x, p.y - before.y));
                }
                home = !out && !reg.all_of<Outing>(pawn);
            }
            CHECK(home);
            CHECK_FALSE(inRock);
            CHECK(fastest <= reg.get<Mover>(pawn).metresPerStep * 1.05f);
        }
    }
    CHECK(tried > 0);
}

TEST_CASE("outland: the player's colonist walks across the edge, and a save with it out there loads") {
    Sim sim(outlandSettings(), outlandDefs());
    sim.stepMany(5);
    const Entity pawn = outlandColonist(sim);
    OUTLAND_REQUIRE(pawn != kNoEntity);
    // Find a walkable west edge cell with open land beyond it.
    const Map& map = sim.map();
    CellPos start{-1, -1, 0};
    for (int y = 5; y < map.height() - 5 && start.x < 0; ++y) {
        bool clear = map.walkable(CellPos{0, y, 0}) && map.walkable(CellPos{1, y, 0});
        for (int x = -12; x < 0 && clear; ++x) {
            clear = map.outsideOpen(x, y);  // the row it walks out along
        }
        if (clear) {
            start = CellPos{1, y, 0};
        }
    }
    OUTLAND_REQUIRE(start.x >= 0);
    sim.submit(ControlPawnCommand{pawn});
    sim.step();
    Position& pos = sim.things().registry().get<Position>(pawn);
    pos.x = 1.5f;
    pos.y = static_cast<float>(start.y) + 0.5f;
    for (int i = 0; i < 60; ++i) {
        const Position& p = sim.things().registry().get<Position>(pawn);
        sim.submit(DirectMoveCommand{pawn, p.x - 0.15f, p.y});
        sim.step();
    }
    const Position& walked = sim.things().registry().get<Position>(pawn);
    CHECK(walked.x < -5.0f);
    CHECK_FALSE(sim.things().registry().all_of<Outing>(pawn));  // the player walks it, not the outland system

    const std::vector<uint8_t> bytes = saveSim(sim);
    SaveLoadResult loaded = loadSim(bytes, outlandDefs());
    OUTLAND_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.error.empty());
    const Position* again = loaded.sim->things().registry().try_get<Position>(pawn);
    OUTLAND_REQUIRE(again != nullptr);
    CHECK(again->x == doctest::Approx(walked.x));
    CHECK(loaded.sim->stateHash() == sim.stateHash());
}

TEST_CASE("outland: a caravan that only steps from side to side at the water's edge leaves from there") {
    Sim sim(outlandSettings(), outlandDefs());
    sim.stepMany(5);
    // Deep water past the edge, as the walker finds it: a way to the side every time, never one further out.
    entt::registry& reg = sim.things().registry();
    int side = 1;
    int steps = 0;
    sim.caravans().setOutside(
        [&](Entity pawn, float tx, float ty) {
            Position& pos = reg.get<Position>(pawn);
            const float dx = tx - pos.x;
            const float dy = ty - pos.y;
            const float d = std::max(0.01f, std::sqrt(dx * dx + dy * dy));
            side = -side;
            ++steps;
            pos.x += (-dy * 0.1f * static_cast<float>(side) + dx * 0.01f * static_cast<float>(side)) / d;
            pos.y += (dx * 0.1f * static_cast<float>(side) + dy * 0.01f * static_cast<float>(side)) / d;
            return true;
        },
        [](float, float) { return false; });
    int tile = -1;
    for (int d = 0; d < 8 && tile < 0; ++d) {
        const int t = sim.world()->neighbour(sim.world()->startTile(), d);
        tile = t >= 0 && sim.world()->canVisit(t) && !sim.caravans().findPath(sim.world()->startTile(), t, 0).empty() ? t : -1;
    }
    OUTLAND_REQUIRE(tile >= 0);
    CaravanCommand form;
    form.action = "Form";
    form.tile = tile;
    for (const auto [e, c] : reg.view<const Colonist>().each()) {
        if (!c.protagonist && sim.things().spawned(e) && form.pawns.empty()) {
            form.pawns.push_back(e);
        }
    }
    const uint64_t formed = sim.submit(form);
    bool departed = false;
    for (int i = 0; i < 6 * 3600 && !departed; ++i) {
        sim.step();
        OUTLAND_REQUIRE(!outlandFailed(sim, formed));
        for (const Event& e : sim.events()) {
            departed = departed || e.type == EventType::CaravanDeparted;
        }
    }
    CHECK(departed);
    CHECK(steps > 20);
    CHECK(steps < 300);
}

TEST_CASE("outland: a caravan's colonists walk out over the land before they leave, and walk in when they come home") {
    Sim sim(outlandSettings(), outlandDefs());
    sim.stepMany(5);
    const World& world = *sim.world();
    int tile = -1;
    for (int d = 0; d < 8 && tile < 0; ++d) {
        const int t = world.neighbour(world.startTile(), d);
        if (t >= 0 && world.canVisit(t) && !sim.caravans().findPath(world.startTile(), t, 0).empty()) {
            tile = t;
        }
    }
    OUTLAND_REQUIRE(tile >= 0);
    std::vector<Entity> pawns;
    for (const auto [e, c] : sim.things().registry().view<const Colonist>().each()) {
        if (!c.protagonist && sim.things().spawned(e)) {
            pawns.push_back(e);
        }
    }
    std::sort(pawns.begin(), pawns.end());
    pawns.resize(std::min<size_t>(pawns.size(), 2));
    OUTLAND_REQUIRE(pawns.size() == 2);
    CaravanCommand form;
    form.action = "Form";
    form.pawns = pawns;
    form.tile = tile;
    const uint64_t formed = sim.submit(form);
    // They walk to the exit, then on past the edge; still in the caravan, still on screen, until far enough out.
    const float walkOut = sim.caravans().rules().walkOutM;
    float farthest = 0.0f;
    bool departed = false;
    bool seenOutside = false;
    for (int i = 0; i < 6 * 3600 && !departed; ++i) {
        sim.step();
        OUTLAND_REQUIRE(!outlandFailed(sim, formed));
        for (const Entity pawn : pawns) {
            if (!sim.things().spawned(pawn)) {
                continue;
            }
            const Position& pos = sim.things().registry().get<Position>(pawn);
            if (OutlandSystem::offMap(sim.map(), pos.x, pos.y)) {
                seenOutside = true;
                const float w = static_cast<float>(sim.map().width());
                const float h = static_cast<float>(sim.map().height());
                const float past = std::max({-pos.x, -pos.y, pos.x - w, pos.y - h});
                farthest = std::max(farthest, past);
                CHECK(sim.things().registry().all_of<CaravanMember>(pawn));
            }
        }
        for (const Event& e : sim.events()) {
            departed = departed || e.type == EventType::CaravanDeparted;
        }
    }
    OUTLAND_REQUIRE(departed);
    CHECK(seenOutside);
    CHECK(farthest > walkOut * 0.8f);
    for (const Entity pawn : pawns) {
        CHECK_FALSE(sim.things().spawned(pawn));
    }

    // Sent straight home: they are put down out on the land past the edge and walk in by themselves.
    CaravanCommand home;
    home.action = "Move";
    home.caravan = sim.caravans().caravans().front().id;
    home.tile = world.startTile();
    sim.submit(home);
    sim.step();
    CHECK(sim.caravans().caravans().empty());
    int outside = 0;
    for (const Entity pawn : pawns) {
        OUTLAND_REQUIRE(sim.things().spawned(pawn));
        const Position& pos = sim.things().registry().get<Position>(pawn);
        outside += OutlandSystem::offMap(sim.map(), pos.x, pos.y) ? 1 : 0;
    }
    CHECK(outside == 2);
    bool allIn = false;
    for (int i = 0; i < 4000 && !allIn; ++i) {
        sim.step();
        allIn = true;
        for (const Entity pawn : pawns) {
            const Position& pos = sim.things().registry().get<Position>(pawn);
            allIn = allIn && !OutlandSystem::offMap(sim.map(), pos.x, pos.y);
        }
    }
    CHECK(allIn);
}

TEST_CASE("outland: a save while a caravan walks out past the edge loads to the same game") {
    Sim sim(outlandSettings(), outlandDefs());
    sim.stepMany(5);
    const World& world = *sim.world();
    int tile = -1;
    for (int d = 0; d < 8 && tile < 0; ++d) {
        const int t = world.neighbour(world.startTile(), d);
        if (t >= 0 && world.canVisit(t) && !sim.caravans().findPath(world.startTile(), t, 0).empty()) {
            tile = t;
        }
    }
    OUTLAND_REQUIRE(tile >= 0);
    const Entity pawn = outlandColonist(sim);
    OUTLAND_REQUIRE(pawn != kNoEntity);
    CaravanCommand form;
    form.action = "Form";
    form.pawns = {pawn};
    form.tile = tile;
    sim.submit(form);
    bool out = false;
    for (int i = 0; i < 6 * 3600 && !out; ++i) {
        sim.step();
        const Position& pos = sim.things().registry().get<Position>(pawn);
        out = sim.things().spawned(pawn) && OutlandSystem::offMap(sim.map(), pos.x, pos.y);
    }
    OUTLAND_REQUIRE(out);
    sim.stepMany(40);
    SaveLoadResult loaded = loadSim(saveSim(sim), outlandDefs());
    INFO(loaded.error);
    OUTLAND_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    loaded.sim->stepMany(300);
    sim.stepMany(300);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
}

// Soak, jungle 400 seed 1029 day 1: a colonist walked home into five open cells at the map's edge with rock all round, and starved there.
TEST_CASE("outland: nobody walks home into a pocket in the rock at the edge, and a hungry one in it goes out and round") {
    for (const bool inside : {false, true}) {
        CAPTURE(inside);
        Sim sim(outlandSettings(), outlandDefs());
        sim.stepMany(5);
        const Entity pawn = outlandColonist(sim);
        OUTLAND_REQUIRE(pawn != kNoEntity);
        float tx = 0.0f;
        float ty = 0.0f;
        OUTLAND_REQUIRE(outlandOpenPoint(sim, 6.0f, tx, ty));
        const int row = static_cast<int>(ty);
        for (int y = row - 3; y <= row + 3; ++y) {
            for (int x = 0; x < 4; ++x) {
                if (x == 3 || y == row - 3 || y == row + 3) {
                    sim.editMap().setTerrain(CellPos{x, y, 0}, Terrain::Rock);
                }
            }
        }
        Entity other = kNoEntity;
        for (const auto [e, c, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
            other = e != pawn ? e : other;
        }
        OUTLAND_REQUIRE(other != kNoEntity);
        const auto reachesTheRest = [&] {
            const Position& a = sim.things().registry().get<Position>(pawn);
            return !OutlandSystem::offMap(sim.map(), a.x, a.y) && sim.editMap().regions().canReach(cellOf(a), cellOf(sim.things().registry().get<Position>(other)));
        };
        Position& pos = sim.things().registry().get<Position>(pawn);
        pos.x = inside ? 1.5f : tx;
        pos.y = ty;
        if (inside) {
            CHECK_FALSE(reachesTheRest());
            sim.things().registry().get<Needs>(pawn).food = 0.05f;
        }
        bool home = false;
        for (int i = 0; i < 6000 && !home; ++i) {
            sim.step();
            home = reachesTheRest() && !sim.things().registry().all_of<Outing>(pawn);
        }
        CHECK(home);
    }
}

TEST_CASE("outland: somebody sent past a side that is all rock leaves by another side and goes round, not back over the map") {
    // From the edge cell it went in a straight line to where it was sent, right back across the map, and stood before the rock there until
    // it starved (soak, tundra 300 seed 1159 day 2).
    Sim sim(outlandSettings(), outlandDefs());
    sim.stepMany(5);
    const Entity pawn = outlandColonist(sim);
    OUTLAND_REQUIRE(pawn != kNoEntity);
    float wx = 0.0f;
    float wy = 0.0f;
    OUTLAND_REQUIRE(outlandOpenPoint(sim, 6.0f, wx, wy));
    const int row = static_cast<int>(wy);
    const int w = sim.map().width();
    // Rock along the north, the east and the south, and in the west as far as the open row.
    for (int y = 0; y < w; ++y) {
        for (int x = 0; x < w; ++x) {
            if (y < 12 || y >= w - 2 || x >= w - 2 || (y < row && x < 40)) {
                sim.editMap().setTerrain(CellPos{x, y, 0}, Terrain::Rock);
            }
        }
    }
    float tx = 0.0f;
    const float ty = -9.5f;
    for (int x = 200; x < 250 && tx <= 0.0f; ++x) {
        tx = swimmerFitsAt(sim.map(), static_cast<float>(x) + 0.5f, ty, kPawnRadius, 0) ? static_cast<float>(x) + 0.5f : 0.0f;
    }
    OUTLAND_REQUIRE(tx > 0.0f);
    entt::registry& reg = sim.things().registry();
    reg.get<Position>(pawn) = Position{5.5f, wy, 0};
    reg.get<Needs>(pawn).food = 1.0f;
    reg.get<Needs>(pawn).rest = 1.0f;
    const uint64_t id = sim.submit(OutingCommand{pawn, tx, ty});
    sim.step();
    OUTLAND_REQUIRE(!outlandFailed(sim, id));
    bool there = false;
    bool deep = false;  // back over the map
    for (int i = 0; i < 8000 && !there; ++i) {
        sim.step();
        const Position& p = reg.get<Position>(pawn);
        const bool off = OutlandSystem::offMap(sim.map(), p.x, p.y);
        deep = deep || (!off && p.x > 20.0f);
        there = off && std::hypot(p.x - tx, p.y - ty) < 3.0f;
    }
    CHECK(there);
    CHECK_FALSE(deep);

    // Starving on the way out it turns round, wherever it is.
    sim.submit(OutingCommand{pawn, wx, wy});
    sim.stepMany(200);
    reg.get<Needs>(pawn).food = 0.0f;
    sim.step();
    const Outing* o = reg.try_get<Outing>(pawn);
    OUTLAND_REQUIRE(o != nullptr);
    CHECK(o->leg == OutingLeg::Home);
}
