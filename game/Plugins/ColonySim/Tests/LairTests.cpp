// The great insect lair (sneed 2026-12-23, docs/design/insect-lair.md): a hole in the ground a walk from where one lands,
// and an ant colony's spread of tunnels and chambers under it, full of insects, with a queen.

#include "ColonySim/Animals.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "../Source/ColonySim/Private/MovementSystem.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/LairLife.h"
#include "ColonySim/LairMesh.h"
#include "ColonySim/Map.h"
#include "ColonySim/Monsters.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Soundscape.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define LAIR_REQUIRE(...)                                   \
    do {                                                    \
        const bool lairOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(lairOk, #__VA_ARGS__);                \
        if (!lairOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

constexpr int kDeep = Map::kDeepLevel;

std::shared_ptr<const DefDatabase> lairDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

MapSettings lairMapSettings(uint64_t seed, int size = 512) {
    static const LairRules rules = LairRules::read(*lairDefs());
    MapSettings s{size, size, seed};
    s.lairRules = &rules;
    return s;
}

std::unique_ptr<Sim> lairSim(uint64_t seed = 42) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 512;
    settings.insectLair = true;
    settings.ruins = false;
    return std::make_unique<Sim>(settings, lairDefs());
}

CellPos lairCell(const LairRoom& r) {
    return CellPos{static_cast<int>(std::floor(r.x)), static_cast<int>(std::floor(r.y)), kDeep};
}

// The free cell of a level nearest to a place.
CellPos lairFree(const Map& map, CellPos at) {
    for (int r = 0; r < 12; ++r) {
        for (int y = -r; y <= r; ++y) {
            for (int x = -r; x <= r; ++x) {
                const CellPos c{at.x + x, at.y + y, at.level};
                if (std::max(std::abs(x), std::abs(y)) == r && map.inBounds(c) && map.walkable(c) && map.obstacleDm(c) == 0) {
                    return c;
                }
            }
        }
    }
    return at;
}

Entity lairPerson(Sim& sim, CellPos at, const char* weapon = nullptr) {
    const Entity e = sim.things().spawn("Human", at);
    (void)sim.things().registry().get_or_emplace<Colonist>(e);
    if (weapon != nullptr) {
        const Entity gun = sim.things().spawn(weapon, at);
        CHECK(sim.combat().equip(e, gun));
    }
    return e;
}

// Keeps somebody where they are and unhurt.
void lairPin(Sim& sim, Entity e) {
    entt::registry& reg = sim.things().registry();
    reg.emplace_or_replace<Stunned>(e, Stunned{5});
    reg.replace<Health>(e, Health{});
    sim.health().refresh(e);
}

void lairRun(Sim& sim, int steps) {
    for (int i = 0; i < steps; ++i) {
        sim.step();
    }
}

bool lairToldOf(const Sim& sim, EventType type) {
    return std::any_of(sim.events().begin(), sim.events().end(), [&](const Event& e) { return e.type == type && e.message == LairSystem::kKey; });
}

}  // namespace

TEST_CASE("the insect lair: a hole and an ant colony under every map that asks for one") {
    for (const uint64_t seed : {1ull, 7ull, 42ull, 99ull}) {
        CAPTURE(seed);
        Map map(lairMapSettings(seed));
        LAIR_REQUIRE(map.hasDeepLevel());
        const InsectLair& lair = map.lair();
        CHECK(lair.rooms().size() >= 20);
        CHECK(lair.rooms().size() <= 30);
        const CellPos hole = lair.entrance();
        LAIR_REQUIRE(map.walkable(hole));
        // Down in the hole it is a good way under the land round it.
        CHECK(map.groundHeight(CellPos{hole.x - lair.mouthDx() * 18, hole.y - lair.mouthDy() * 18, 0}) - map.groundHeight(hole) > 3.5f);
        // Every chamber can be reached on foot from the ground beside the hole.
        const CellPos rim = lairFree(map, CellPos{hole.x - lair.mouthDx() * 13, hole.y - lair.mouthDy() * 13, 0});
        for (const LairRoom& r : lair.rooms()) {
            CAPTURE(lairRoomName(r.kind));
            CHECK(map.regions().canReach(rim, lairFree(map, lairCell(r))));
        }
        CHECK(lair.queenRoom().steps >= 3);
        int floors = 0;
        const CellRect b = lair.bounds();
        for (int y = b.minY; y < b.minY + b.sizeY; ++y) {
            for (int x = b.minX; x < b.minX + b.sizeX; ++x) {
                const CellPos c{x, y, kDeep};
                if (!map.inBounds(c) || !map.walkable(c)) {
                    continue;
                }
                ++floors;
                const float mx = static_cast<float>(x) + 0.5f;
                const float my = static_cast<float>(y) + 0.5f;
                CHECK(lair.ceilingAt(mx, my) - lair.floorAt(mx, my) > 1.8f);
                if (!lair.onSeam(x, y)) {  // (there the ground is the hole's own floor)
                    const CellPos over{x, y, 0};
                    CHECK(map.groundHeight(over) + (map.terrain(over) == Terrain::Rock ? map.rockHeight(over) : 0.0f) - lair.ceilingAt(mx, my) > 0.3f);
                }
                CHECK(map.roof(c) == Roof::Thick);
            }
        }
        CHECK(floors > 2500);
        // What stands in it fills its cells.
        CHECK(!lair.solids().empty());
        for (const auto& [at, tall] : lair.solids()) {
            CHECK(!map.walkable(CellPos{at.x, at.y, kDeep}));
            CHECK(tall > 0);
        }
        const Map again(lairMapSettings(seed));
        CHECK(again.contentHash() == map.contentHash());
    }
    MapSettings plain{512, 512, 42};
    CHECK(!Map(plain).hasDeepLevel());
}

TEST_CASE("the insect lair: its hole goes where the start map wants it") {
    MapSettings s = lairMapSettings(42);
    s.lairAt = CellPos{256, 90, 0};
    const Map map(s);
    LAIR_REQUIRE(map.hasDeepLevel());
    CHECK(map.lair().entrance().x == 256);
    CHECK(map.lair().entrance().y == 90);
}

TEST_CASE("the insect lair: down there one hears a cave, not the forest above it") {
    const std::unique_ptr<Sim> sim = lairSim();
    LAIR_REQUIRE(sim->map().hasDeepLevel());
    const InsectLair& lair = sim->map().lair();
    const LairRoom& hall = lair.queenRoom();
    const CellPos in = lairFree(sim->map(), lairCell(hall));
    const float x = static_cast<float>(in.x) + 0.5f;
    const float y = static_cast<float>(in.y) + 0.5f;
    const float ears = lair.floorAt(x, y) + 1.7f;
    const float above = sim->map().heightAt(x, y) + 1.7f;
    CHECK(lair.under(x, y, ears));
    CHECK(!lair.under(x, y, above));
    CHECK(!lair.under(-20.0f, -20.0f, ears));
    Snapshot snap;
    sim->writeSnapshot(snap);
    CHECK(sampleSoundscape(*sim, snap, x, y, ears).value(SoundscapeInput::Cave) == doctest::Approx(1.0f));
    CHECK(sampleSoundscape(*sim, snap, x, y, above).value(SoundscapeInput::Cave) == doctest::Approx(0.0f));
}

TEST_CASE("the insect lair: one walks down the hole and up again") {
    const std::unique_ptr<Sim> sim = lairSim();
    Map& map = const_cast<Map&>(sim->map());  // the test walks somebody without the sim's own steps
    LAIR_REQUIRE(map.hasDeepLevel());
    const InsectLair& lair = map.lair();
    const CellPos hole = lair.entrance();
    const CellPos rim = lairFree(map, CellPos{hole.x - lair.mouthDx() * 13, hole.y - lair.mouthDy() * 13, 0});
    CHECK(!sim->plants().has(hole));
    const LairRoom& gate = lair.rooms().front();
    LAIR_REQUIRE(gate.kind == LairRoomKind::Gate);
    const CellPos inside = lairFree(map, lairCell(gate));
    Pathfinder finder(map);
    const auto walk = [&](Entity e, CellPos to) {
        entt::registry& reg = sim->things().registry();
        const PathTicket t = finder.request(cellOf(reg.get<Position>(e)), to);
        for (int i = 0; i < 400 && finder.status(t) == PathStatus::Queued; ++i) {
            finder.update();
        }
        std::vector<CellPos> path;
        CHECK(finder.takePath(t, path));
        CHECK(!path.empty());
        MovementSystem mover;
        Mover& m = reg.get<Mover>(e);
        const Position p = reg.get<Position>(e);
        m.walkTo(p.x, p.y, path);
        float jump = 0.0f;
        float last = map.heightAt(p.x, p.y, p.level);
        for (int i = 0; i < 6000 && !m.arrived(); ++i) {
            mover.step(reg, map);
            const Position q = reg.get<Position>(e);
            const float z = map.heightAt(q.x, q.y, q.level);
            jump = std::max(jump, std::fabs(z - last));
            last = z;
        }
        CHECK(m.arrived());
        CHECK(jump < 0.35f);  // no step or drop where the ground ends and the lair begins
        CHECK(cellOf(reg.get<Position>(e)).level == to.level);
    };
    // (A creature of no side, moved here without the sim's own steps.)
    const Entity e = sim->things().spawn("Human", rim);
    LAIR_REQUIRE(e != kNoEntity);
    walk(e, inside);
    walk(e, rim);
}

TEST_CASE("the insect lair: one sees into it through its mouth only") {
    Map map(lairMapSettings(42));
    LAIR_REQUIRE(map.hasDeepLevel());
    const InsectLair& lair = map.lair();
    const CellPos hole = lair.entrance();
    const LairRoom& hall = lair.queenRoom();
    const CellPos under = lairFree(map, lairCell(hall));
    // Straight over the queen's hall: earth between.
    CHECK(!map.cover().lineOfSight(Viewpoint::at(CellPos{under.x, under.y, 0}), Viewpoint::at(under)));
    // From the bottom of the hole into the first of the tunnel.
    CellPos in{hole.x, hole.y, kDeep};
    for (int i = 0; i < 20 && !map.walkable(in); ++i) {
        in.x += lair.mouthDx();
        in.y += lair.mouthDy();
    }
    LAIR_REQUIRE(map.walkable(in));
    CHECK(map.cover().lineOfSight(Viewpoint::at(hole), Viewpoint::at(in)));
    CHECK(map.cover().lineOfSight(Viewpoint::at(in), Viewpoint::at(hole)));
    // As sound goes: down through the mouth, not through the earth.
    const float x = static_cast<float>(under.x) + 0.5f;
    const float y = static_cast<float>(under.y) + 0.5f;
    CHECK(map.apart(x, y, 0, x, y, kDeep) > 60.0f);
    CHECK(map.apart(x, y, kDeep, x, y, kDeep) == 0.0f);
}

TEST_CASE("the insect lair: a shot that starts or ends right at the mouth comes to an end") {
    const std::unique_ptr<Sim> sim = lairSim();
    const Map& map = sim->map();
    LAIR_REQUIRE(map.hasDeepLevel());
    const InsectLair& lair = map.lair();
    LAIR_REQUIRE(!lair.seam().empty());
    // Lines along the way in, from a hair before the edge of the two levels (and a hair past it) to some way beyond.
    const CellPos hole = lair.entrance();
    const float dx = static_cast<float>(lair.mouthDx());
    const float dy = static_cast<float>(lair.mouthDy());
    float x = static_cast<float>(hole.x) + 0.5f;
    float y = static_cast<float>(hole.y) + 0.5f;
    x -= dx * lair.pastSeam(x, y);
    y -= dy * lair.pastSeam(x, y);
    const float z = map.groundHeight(hole) + 1.4f;
    int through = 0;
    for (const float side : {0.0f, 0.31f, -0.47f}) {
        for (int hair = -40; hair <= 40; ++hair) {
            const float off = static_cast<float>(hair) * 1.9e-6f * (1.0f + std::fabs(x) * 0.01f);
            const float ax = x + dx * off + dy * side;
            const float ay = y + dy * off + dx * side;
            for (const float reach : {-3.0f, 0.02f, 0.7f, 3.0f}) {
                for (const int level : {0, kDeep}) {
                    const TraceHit hit = sim->combat().trace(ax, ay, z, ax + dx * reach, ay + dy * reach, z, level, kNoEntity, CellPos{-1, -1, 0}, false);
                    CHECK(hit.t >= 0.0f);
                    CHECK(hit.t <= 1.0f);
                    ++through;
                }
            }
        }
    }
    CHECK(through > 1000);
}

TEST_CASE("the insect lair: it fills when somebody comes, guards itself, and ends with its queen") {
    const std::unique_ptr<Sim> sim = lairSim();
    LairSystem& life = sim->lair();
    LAIR_REQUIRE(life.there());
    const InsectLair& lair = sim->map().lair();
    entt::registry& reg = sim->things().registry();
    lairRun(*sim, 5);
    CHECK(!life.state().filled);
    for (const Entity hive : sim->monsters().hives()) {
        CHECK(reg.get<Position>(hive).level != kDeep);
    }
    LAIR_REQUIRE(sim->siteByKey(LairSystem::kKey).has_value());
    CHECK(!sim->siteByKey(LairSystem::kKey)->found);

    // Somebody finds the hole.
    const CellPos hole = lair.entrance();
    const Entity who = lairPerson(*sim, lairFree(sim->map(), CellPos{hole.x - lair.mouthDx() * 20, hole.y - lair.mouthDy() * 20, 0}));
    for (int i = 0; i < 6; ++i) {
        lairPin(*sim, who);
        lairRun(*sim, 1);
    }
    CHECK(life.state().found);
    LAIR_REQUIRE(life.state().filled);
    CHECK(life.nestsLeft() == life.nestsAtStart());
    CHECK(life.nestsLeft() >= 8);
    const int garrison = static_cast<int>(life.state().brood.size());
    CHECK(garrison >= life.rules().insectsMin);
    CHECK(garrison <= life.rules().insectsMost);
    LAIR_REQUIRE(life.queen() != kNoEntity);
    CHECK(std::hypot(reg.get<Position>(life.queen()).x - lair.queenRoom().x, reg.get<Position>(life.queen()).y - lair.queenRoom().y) < 2.0f);
    CHECK(lair.roomAt(reg.get<Position>(life.queen()).x, reg.get<Position>(life.queen()).y) == lair.queenRoom().id);
    for (const Entity e : life.state().brood) {
        CHECK(reg.get<Position>(e).level == kDeep);
        CHECK(reg.get<Animal>(e).temper == AnimalTemper::Calm);
    }
    CHECK(!sim->siteByKey(LairSystem::kKey)->entered);

    // The nests down there are no danger to those who walk on the ground above them.
    Entity deepNest = kNoEntity;
    const std::vector<Entity> hives = sim->monsters().hives();
    for (const Entity hive : hives) {
        const Position& at = reg.get<Position>(hive);
        const bool alone = std::none_of(hives.begin(), hives.end(), [&](Entity other) {
            const Position& o = reg.get<Position>(other);
            return o.level != kDeep && std::hypot(o.x - at.x, o.y - at.y) < 10.0f;
        });
        deepNest = at.level == kDeep && alone ? hive : deepNest;
    }
    LAIR_REQUIRE(deepNest != kNoEntity);
    const Position nest = reg.get<Position>(deepNest);
    CHECK(sim->raids().dangerNear(nest, 5.0f));
    CHECK(!sim->raids().dangerNear(Position{nest.x, nest.y, 0}, 5.0f));

    // Left alone they stay down there.
    for (int i = 0; i < 1200; ++i) {
        if (i % 4 == 0) {
            lairPin(*sim, who);
        }
        lairRun(*sim, 1);
    }
    int outside = 0;
    for (const Entity e : life.state().brood) {
        outside += reg.get<Position>(e).level != kDeep ? 1 : 0;
    }
    CHECK(outside == 0);

    // In the gate chamber: those near come for whoever it is.
    const CellPos gate = lairFree(sim->map(), lairCell(lair.rooms().front()));
    Position& p = reg.get<Position>(who);
    p.x = static_cast<float>(gate.x) + 0.5f;
    p.y = static_cast<float>(gate.y) + 0.5f;
    p.level = kDeep;
    bool entered = false;
    int angry = 0;
    float nearest = 1.0e9f;
    for (int i = 0; i < 400; ++i) {
        lairPin(*sim, who);
        lairRun(*sim, 1);
        entered = entered || lairToldOf(*sim, EventType::SiteEntered);
        int now = 0;
        for (const Entity e : life.state().brood) {
            const Position& q = reg.get<Position>(e);
            now += reg.get<Animal>(e).temper == AnimalTemper::Manhunter ? 1 : 0;
            nearest = q.level == p.level ? std::min(nearest, std::hypot(q.x - p.x, q.y - p.y)) : nearest;
        }
        angry = std::max(angry, now);
    }
    CHECK(entered);
    CHECK(angry >= 1);
    CHECK(angry < garrison);  // not the whole nest at once
    CHECK(nearest < 2.6f);

    // With her it ends.
    CHECK(sim->siteByKey(LairSystem::kKey)->entered);
    CHECK(!sim->siteByKey(LairSystem::kKey)->cleared);
    reg.get<Health>(life.queen()).dead = true;
    bool cleared = false;
    for (int i = 0; i < 4 && !cleared; ++i) {
        lairPin(*sim, who);
        lairRun(*sim, 1);
        cleared = lairToldOf(*sim, EventType::SiteCleared);
    }
    CHECK(cleared);
    CHECK(sim->siteByKey(LairSystem::kKey)->cleared);
}

TEST_CASE("the insect lair: an insect follows somebody out of the hole") {
    const std::unique_ptr<Sim> sim = lairSim(7);
    LairSystem& life = sim->lair();
    LAIR_REQUIRE(life.there());
    const InsectLair& lair = sim->map().lair();
    entt::registry& reg = sim->things().registry();
    const CellPos hole = lair.entrance();
    const Entity who = lairPerson(*sim, lairFree(sim->map(), CellPos{hole.x - lair.mouthDx() * 14, hole.y - lair.mouthDy() * 14, 0}));
    life.fill();
    LAIR_REQUIRE(!life.state().brood.empty());
    // The one nearest to the mouth.
    Entity near = kNoEntity;
    float best = 1.0e9f;
    for (const Entity e : life.state().brood) {
        const Position& q = reg.get<Position>(e);
        const float d = std::hypot(q.x - static_cast<float>(hole.x), q.y - static_cast<float>(hole.y));
        if (d < best) {
            best = d;
            near = e;
        }
    }
    lairRun(*sim, 5);
    CHECK(sim->animals().enrage(near, AnimalTemper::Manhunter, who));
    bool out = false;
    float gap = 1.0e9f;
    for (int i = 0; i < 1500 && gap > 2.6f; ++i) {
        lairPin(*sim, who);
        lairRun(*sim, 1);
        const Position& q = reg.get<Position>(near);
        const Position& p = reg.get<Position>(who);
        out = out || q.level == 0;
        gap = q.level == p.level ? std::hypot(q.x - p.x, q.y - p.y) : 1.0e9f;
    }
    CHECK(out);
    CHECK(gap <= 2.6f);
    // Somebody a little too far out is let go of, and not gone for again, however near the insect is: it went to and fro between
    // the two every few seconds, and the colony's alarm with it, all night (soak, 500 seed 504 day 2).
    const CellPos beyond = lairFree(sim->map(), CellPos{hole.x - lair.mouthDx() * 48, hole.y - lair.mouthDy() * 48, 0});
    const CellPos close = lairFree(sim->map(), CellPos{hole.x - lair.mouthDx() * 40, hole.y - lair.mouthDy() * 40, 0});
    int angry = 0;
    for (int i = 0; i < 200; ++i) {
        reg.get<Position>(who) = Position{static_cast<float>(beyond.x) + 0.5f, static_cast<float>(beyond.y) + 0.5f, 0};
        reg.get<Position>(near) = Position{static_cast<float>(close.x) + 0.5f, static_cast<float>(close.y) + 0.5f, 0};
        lairPin(*sim, who);
        lairRun(*sim, 1);
        angry += i >= 60 && reg.get<Animal>(near).temper != AnimalTemper::Calm ? 1 : 0;
    }
    CHECK(angry == 0);
    // They leave: it goes home.
    Position& p = reg.get<Position>(who);
    const CellPos far = lairFree(sim->map(), CellPos{hole.x - lair.mouthDx() * 100, hole.y - lair.mouthDy() * 100, 0});
    p.x = static_cast<float>(far.x) + 0.5f;
    p.y = static_cast<float>(far.y) + 0.5f;
    for (int i = 0; i < 4000 && reg.get<Position>(near).level != kDeep; ++i) {
        if (i % 4 == 0) {
            lairPin(*sim, who);
        }
        lairRun(*sim, 1);
    }
    CAPTURE(static_cast<int>(reg.get<Animal>(near).temper));
    CAPTURE(static_cast<int>(reg.get<Animal>(near).mode));
    CAPTURE(sim->things().spawned(near));
    CAPTURE(reg.get<Health>(near).dead);
    CAPTURE(reg.get<Position>(near).x - static_cast<float>(hole.x));
    CAPTURE(reg.get<Position>(near).y - static_cast<float>(hole.y));
    CHECK(reg.get<Position>(near).level == kDeep);
}

TEST_CASE("the insect lair: saved and loaded with everybody in it") {
    const std::unique_ptr<Sim> sim = lairSim();
    LAIR_REQUIRE(sim->lair().there());
    const InsectLair& lair = sim->map().lair();
    const CellPos hole = lair.entrance();
    (void)lairPerson(*sim, lairFree(sim->map(), CellPos{hole.x - lair.mouthDx() * 20, hole.y - lair.mouthDy() * 20, 0}));
    lairRun(*sim, 40);
    LAIR_REQUIRE(sim->lair().state().filled);
    SaveLoadResult result = loadSim(saveSim(*sim), lairDefs());
    CAPTURE(result.error);
    LAIR_REQUIRE(result.sim != nullptr);
    const std::unique_ptr<Sim> loaded = std::move(result.sim);
    CHECK(loaded->map().hasDeepLevel());
    CHECK(loaded->lair().state() == sim->lair().state());
    CHECK(loaded->stateHash() == sim->stateHash());
    lairRun(*sim, 120);
    lairRun(*loaded, 120);
    CHECK(loaded->stateHash() == sim->stateHash());
}

namespace {

// Metres to the nearest corner of a mesh.
float lairTestNear(const LairMesh& mesh, float x, float y, float z) {
    float best = 1.0e9f;
    for (const auto& p : mesh.position) {
        best = std::min(best, (p[0] - x) * (p[0] - x) + (p[1] - y) * (p[1] - y) + (p[2] - z) * (p[2] - z));
    }
    return std::sqrt(best);
}

}  // namespace

TEST_CASE("the insect lair: what the hive grows covers its walls and stays out of a walker's way") {
    const Map map(lairMapSettings(42));
    const InsectLair& lair = map.lair();
    LAIR_REQUIRE(!lair.empty());
    size_t corners = 0;
    size_t skin = 0;
    size_t films = 0;
    int inTheWay = 0;
    float ceilings = 0.0f;
    for (const CellRect& block : lairBlocks(lair)) {
        const LairGrowth grown = lairGrowth(lair, block, 0.35f);
        const size_t count = grown.mesh.position.size();
        LAIR_REQUIRE(grown.mesh.normal.size() == count);
        LAIR_REQUIRE(grown.thick.size() == count);
        LAIR_REQUIRE(grown.rope.size() == count);
        LAIR_REQUIRE(grown.wet.size() == count);
        corners += count;
        films += grown.film.size() / 3;
        skin += lairMesh(lair, block, 0.35f).position.size();
        for (const uint32_t i : grown.mesh.index) {
            LAIR_REQUIRE(i < count);
        }
        for (size_t i = 0; i < count; ++i) {
            const auto& p = grown.mesh.position[i];
            const float up = p[2] - lair.floorAt(p[0], p[1]);
            // From shin to head, a hand's breadth in from the wall.
            inTheWay += lair.in(p[0], p[1]) > 0.42f && up > 0.35f && up < 1.6f ? 1 : 0;
            ceilings = std::max(ceilings, up);
        }
    }
    CHECK(corners > skin / 3);
    CHECK(films > 1000);
    CHECK(inTheWay == 0);
    CHECK(ceilings > 5.0f);
    // The same lair grows the same.
    const CellRect first = lairBlocks(lair)[2];
    const LairGrowth a = lairGrowth(lair, first, 0.35f);
    const LairGrowth b = lairGrowth(lair, first, 0.35f);
    CHECK(a.mesh.position == b.mesh.position);
    CHECK(a.wet == b.wet);
}

TEST_CASE("the insect lair: the boulders round its mouth sit in the earth, and the way in is open") {
    const Map map(lairMapSettings(42));
    const InsectLair& lair = map.lair();
    LAIR_REQUIRE(!lair.empty());
    const LairMesh lid = lairMouthLid(map);
    LAIR_REQUIRE(lid.index.size() > 300);
    const std::vector<LairPiece> rocks = lairMouthRocks(map);
    CHECK(rocks.size() >= 12);
    for (const LairPiece& q : rocks) {
        CHECK(lairTestNear(lid, q.x, q.y, q.z) < 0.35f * q.scale);  // its middle under the surface, not a boulder's width off it
    }
    // A body's width up the middle of the way in: no earth and no stone.
    for (const CellPos& c : lair.seam()) {
        const float x = static_cast<float>(c.x) + 0.5f;
        const float y = static_cast<float>(c.y) + 0.5f;
        const float floor = lair.floorAt(x, y);
        for (const auto& p : lid.position) {
            const bool inside = std::abs(p[0] - x) < 0.3f && std::abs(p[1] - y) < 0.3f && p[2] > floor + 0.15f && p[2] < floor + 2.0f;
            CHECK(!inside);
        }
        for (const LairPiece& q : rocks) {
            const float r = 0.5f * q.scale + 0.2f;
            const bool inside = std::abs(q.x - x) < r && std::abs(q.y - y) < r && q.z - 0.5f * q.scaleUp < floor + 1.9f;
            CHECK(!inside);
        }
    }
}

TEST_CASE("the insect lair: sacs of cold light hang on the walls over people's heads") {
    const Map map(lairMapSettings(42));
    const InsectLair& lair = map.lair();
    LAIR_REQUIRE(!lair.empty());
    int sacs = 0;
    for (const LairPiece& q : lairPieces(lair)) {
        if (!q.cold) {
            continue;
        }
        ++sacs;
        CHECK(q.kind == LairPropKind::Glow);
        CHECK(q.name.rfind("LK_sac_", 0) == 0);
        CHECK(lair.in(q.x, q.y) < 0.35f);
        CHECK(q.z > lair.floorAt(q.x, q.y) + 2.0f);
    }
    CHECK(sacs >= 20);
}
