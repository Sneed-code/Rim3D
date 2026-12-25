// The floating rocks (sneed 2026-12-23, docs/design/sky-rocks.md): made from the map's seed in the tropics, never lower
// than 50 m over the ground, with tops that are real ground to stand, mine and fight on, reached only by flying.

#include "ColonySim/Aircraft.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Nests.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SkyDress.h"
#include "ColonySim/SkyMesh.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define SKY_REQUIRE(...)                                   \
    do {                                                   \
        const bool skyOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(skyOk, #__VA_ARGS__);                \
        if (!skyOk) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> skyDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

const SkyRockRules& skyTestRules() {
    static const SkyRockRules rules = SkyRockRules::read(*skyDefs());
    return rules;
}

MapSettings skySettings(uint64_t seed, int size = 384) {
    MapSettings s{size, size, seed};
    s.skyRocks = 1.0f;
    s.skyRules = &skyTestRules();
    return s;
}

// One map with rocks for the tests that only look.
Map& skyMap() {
    static Map map(skySettings(5));
    return map;
}

float skyLand(const Map& map, float x, float y) {
    const CellPos c{std::clamp(static_cast<int>(x), 0, map.width() - 1), std::clamp(static_cast<int>(y), 0, map.height() - 1), 0};
    const float ground = std::max(map.groundHeight(c), map.waterTable());
    return map.terrain(c) == Terrain::Rock ? ground + map.rockHeight(c) : ground;
}

const SkyRock* skyMain(const Map& map) {
    for (const SkyRock& r : map.skyRocks().rocks()) {
        if (r.kind == SkyRockKind::Main) {
            return &r;
        }
    }
    return nullptr;
}

CellPos skyNestCell(const Map& map, size_t i = 0) {
    const SkyNest& n = map.skyRocks().nests()[i];
    return CellPos{static_cast<int>(n.x), static_cast<int>(n.y), Map::kSkyLevel};
}

// A sim in the rainforest whose map has rocks.
std::unique_ptr<Sim> skySim() {
    for (uint64_t seed = 3; seed < 12; ++seed) {
        SimSettings s{seed, 384, 0, 0, false};
        s.scenario = "TitleBackdrop";
        s.world.enabled = true;
        s.ruins = false;
        auto sim = std::make_unique<Sim>(s, skyDefs());
        if (sim->map().hasSkyLevel() && !sim->map().skyRocks().nests().empty()) {
            return sim;
        }
    }
    return nullptr;
}

}  // namespace

TEST_CASE("sky rocks: the same seed gives the same rocks, another seed others") {
    const Map a(skySettings(5));
    const Map b(skySettings(5));
    const Map c(skySettings(6));
    CHECK(a.skyRocks().contentHash() == b.skyRocks().contentHash());
    CHECK(a.contentHash() == b.contentHash());
    CHECK(a.skyRocks().contentHash() != c.skyRocks().contentHash());
}

TEST_CASE("sky rocks: only where the biome has them, and only on maps with room") {
    CHECK(skyDefs()->find("Biomes", "TropicalRainforest")->number("mapGen.skyRocks") > 0.5);
    CHECK(skyDefs()->find("Biomes", "TropicalSwamp")->number("mapGen.skyRocks") > 0.5);
    CHECK(skyDefs()->find("Biomes", "TemperateForest")->number("mapGen.skyRocks") == 0.0);
    CHECK(Map(MapSettings{384, 384, 5}).skyRocks().empty());
    CHECK_FALSE(Map(MapSettings{384, 384, 5}).hasSkyLevel());
    CHECK(Map(skySettings(5, 128)).skyRocks().empty());
    // The ground under them is the ground there would be without them.
    const Map bare(MapSettings{384, 384, 5});
    for (int y = 0; y < 384; y += 7) {
        for (int x = 0; x < 384; x += 7) {
            CHECK(bare.groundHeight({x, y, 0}) == skyMap().groundHeight({x, y, 0}));
        }
    }
}

TEST_CASE("sky rocks: one biggest, some smaller, many fragments, not hundreds, all at least 50 m up and none in another") {
    for (const uint64_t seed : {1u, 5u, 9u, 42u}) {
        const Map map(skySettings(seed));
        const SkyRocks& sky = map.skyRocks();
        CAPTURE(seed);
        const auto count = [&](SkyRockKind k) { return std::count_if(sky.rocks().begin(), sky.rocks().end(), [&](const SkyRock& r) { return r.kind == k; }); };
        CHECK(count(SkyRockKind::Main) == 1);
        CHECK(count(SkyRockKind::Isle) >= 2);
        CHECK(count(SkyRockKind::Fragment) >= 12);
        CHECK(sky.rocks().size() < 90);
        CHECK(sky.distant().size() >= 10);
        const SkyRock* big = skyMain(map);
        SKY_REQUIRE(big != nullptr);
        CHECK(big->walkable);
        for (const SkyRock& r : sky.rocks()) {
            CHECK(sky.rock(r.id).id == r.id);
            CHECK(r.topM > r.bottomM);
            CHECK((r.kind == SkyRockKind::Main || r.radiusM < big->radiusM));
            for (float dy = -1.0f; dy <= 1.0f; dy += 0.2f) {
                for (float dx = -1.0f; dx <= 1.0f; dx += 0.2f) {
                    if (dx * dx + dy * dy <= 1.0f) {
                        CHECK(r.bottomM - skyLand(map, r.x + dx * r.radiusM, r.y + dy * r.radiusM) >= 50.0f);
                    }
                }
            }
        }
        for (const SkyRock& r : sky.distant()) {
            CHECK(std::hypot(r.x - 192.0f, r.y - 192.0f) - r.radiusM > 600.0f);
        }
        // The steering spheres hold the rock: a point in a rock is in one of them.
        int in = 0;
        int covered = 0;
        for (int i = 0; i < 4000; ++i) {
            const float x = big->x + big->radiusM * (static_cast<float>(i % 20) / 10.0f - 0.95f);
            const float y = big->y + big->radiusM * (static_cast<float>(i / 20 % 20) / 10.0f - 0.95f);
            const float z = big->bottomM + (big->topM - big->bottomM) * (static_cast<float>(i / 400) + 0.5f) / 10.0f;
            if (sky.solidAt(x, y, z)) {
                ++in;
                covered += std::any_of(sky.lumps().begin(), sky.lumps().end(), [&](const SkyLump& l) { return (l.x - x) * (l.x - x) + (l.y - y) * (l.y - y) + (l.z - z) * (l.z - z) <= l.radius * l.radius; });
            }
        }
        CHECK(in > 200);
        CHECK(covered == in);
    }
}

TEST_CASE("sky rocks: the tops are ground of their own, with no way to them on foot") {
    Map& map = skyMap();
    SKY_REQUIRE(map.hasSkyLevel());
    SKY_REQUIRE(!map.skyRocks().nests().empty());
    int soil = 0;
    int edges = 0;
    for (int y = 1; y + 1 < map.height(); ++y) {
        for (int x = 1; x + 1 < map.width(); ++x) {
            const CellPos c{x, y, Map::kSkyLevel};
            if (map.terrain(c) == Terrain::Air) {
                CHECK_FALSE(map.walkable(c));
                continue;
            }
            ++soil;
            const float top = map.heightAt(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, Map::kSkyLevel);
            CHECK(top > skyLand(map, static_cast<float>(x), static_cast<float>(y)) + 50.0f);
            edges += map.terrain({x + 1, y, Map::kSkyLevel}) == Terrain::Air;
        }
    }
    CHECK(soil > 3000);
    CHECK(edges > 60);
    const CellPos up = skyNestCell(map);
    CHECK(map.walkable(up));
    CHECK_FALSE(map.openToSky(static_cast<float>(up.x) + 0.5f, static_cast<float>(up.y) + 0.5f));
    // A walk to the ground below never leaves the rock; one over the top does get there.
    for (int y = 10; y < map.height(); y += 60) {
        for (int x = 10; x < map.width(); x += 60) {
            CHECK_FALSE(map.regions().canReach(up, CellPos{x, y, 0}));
        }
    }
    const SkyNest& n = map.skyRocks().nests()[0];
    CHECK(map.regions().canReach(up, CellPos{up.x + static_cast<int>(n.radius) - 1, up.y, Map::kSkyLevel}));
}

TEST_CASE("sky rocks: nests are level, clear, apart, and on the walking surface") {
    for (const uint64_t seed : {1u, 5u, 9u, 42u}) {
        const Map map(skySettings(seed, 512));
        CAPTURE(seed);
        const SkyRock* big = skyMain(map);
        SKY_REQUIRE(big != nullptr);
        int onMain = 0;
        for (const SkyNest& n : map.skyRocks().nests()) {
            onMain += n.rock == big->id;
            CHECK(n.radius >= 2.4f);
            CHECK(std::fabs(n.z - map.heightAt(n.x, n.y, Map::kSkyLevel)) < 0.6f);
            const int r = static_cast<int>(n.radius);
            for (int dy = -r; dy <= r; ++dy) {
                for (int dx = -r; dx <= r; ++dx) {
                    if (dx * dx + dy * dy <= r * r) {
                        const CellPos c{static_cast<int>(n.x) + dx, static_cast<int>(n.y) + dy, Map::kSkyLevel};
                        CHECK(map.walkable(c));
                        CHECK(std::fabs(map.heightAt(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, Map::kSkyLevel) - n.z) < 2.6f);
                    }
                }
            }
        }
        CHECK(onMain >= 2);
    }
}

TEST_CASE("sky rocks: what stops a craft is what is stood on") {
    const Map& map = skyMap();
    const SkyRocks& sky = map.skyRocks();
    const SkyNest& n = sky.nests()[0];
    CHECK(sky.topAt(n.x, n.y, 1000.0f) == doctest::Approx(n.z).epsilon(0.01));
    CHECK_FALSE(sky.solidAt(n.x, n.y, n.z + 1.5f));
    CHECK(sky.solidAt(n.x, n.y, n.z - 2.0f));
    float at = 0.0f;
    CHECK(sky.hit(n.x, n.y, n.z + 40.0f, n.x, n.y, n.z - 10.0f, &at));
    CHECK(at == doctest::Approx(0.8f).epsilon(0.05));
    CHECK_FALSE(sky.hit(n.x, n.y, n.z + 40.0f, n.x + 5.0f, n.y, n.z + 20.0f));
    // The ground's own height is not the rock's.
    CHECK(map.heightAt(n.x, n.y) < n.z - 50.0f);
    CHECK(map.levelNear(n.x, n.y, n.z + 1.0f, 0) == Map::kSkyLevel);
    CHECK(map.levelNear(n.x, n.y, map.heightAt(n.x, n.y) + 1.0f, 0) == 0);
}

TEST_CASE("sky rocks: the drawn rock is closed and is the rock that is walked on") {
    const Map& map = skyMap();
    const SkyRocks& sky = map.skyRocks();
    for (const SkyRock& r : sky.rocks()) {
        if (r.id > 6) {
            break;
        }
        const SkyMesh mesh = skyRockMesh(sky, r.id, r.kind == SkyRockKind::Main ? 2.0f : std::max(0.3f, r.radiusM / 12.0f));
        SKY_REQUIRE(mesh.index.size() > 300);
        double volume = 0.0;
        for (size_t i = 0; i < mesh.index.size(); i += 3) {
            std::array<std::array<double, 3>, 3> p{};
            for (size_t k = 0; k < 3; ++k) {
                const auto& v = mesh.position[mesh.index[i + k]];
                p[k] = {static_cast<double>(v[0] - r.x), static_cast<double>(v[1] - r.y), static_cast<double>(v[2] - r.bottomM)};
            }
            volume += (p[0][0] * (p[1][1] * p[2][2] - p[1][2] * p[2][1]) - p[0][1] * (p[1][0] * p[2][2] - p[1][2] * p[2][0]) + p[0][2] * (p[1][0] * p[2][1] - p[1][1] * p[2][0])) / 6.0;
        }
        CHECK(volume > static_cast<double>(r.radiusM * r.radiusM * r.radiusM) * 0.2);
        for (const auto& v : mesh.position) {
            CHECK(std::hypot(v[0] - r.x, v[1] - r.y) < r.radiusM + 4.0f);
            CHECK(v[2] > r.bottomM - 4.0f);
        }
    }
}

TEST_CASE("sky rocks: what they wear is the same every time, sits on the rock, and hangs no lower than 50 m") {
    const Map& map = skyMap();
    const SkyRocks& sky = map.skyRocks();
    const SkyDressRules rules = SkyDressRules::read(*skyDefs());
    SKY_REQUIRE(rules.on);
    const auto land = [&](float x, float y) { return skyLand(map, x, y); };
    size_t strands = 0;
    for (const SkyRock& r : sky.rocks()) {
        if (r.kind == SkyRockKind::Main || r.id > 8) {
            continue;  // the biggest takes seconds
        }
        const SkyDress a = skyDress(sky, rules, r.id, land);
        const SkyDress b = skyDress(sky, rules, r.id, land);
        CHECK(a.scans.size() == b.scans.size());
        CHECK(a.plants.size() == b.plants.size());
        CHECK(a.scans.size() > 3);
        CHECK(a.plants.size() > 10);
        SKY_REQUIRE(!a.plants.empty());
        CHECK(a.plants.back().at == b.plants.back().at);
        for (const SkyPiece& p : a.scans) {
            CHECK(p.kind < rules.scans.size());
        }
        for (const SkyPiece& p : a.plants) {
            CHECK(p.kind < rules.plants.size());
            CHECK(p.model < rules.plants[p.kind].models);
        }
        strands += a.strands.size();
        for (const SkyStrand& s : a.strands) {
            CHECK(s.path.back()[2] > skyLand(map, s.path.back()[0], s.path.back()[1]) + 49.0f);
        }
    }
    CHECK(strands > 20);
}

TEST_CASE("sky rocks: a clearing shut in by trees up there is no room, and gets no roof") {
    auto sim = skySim();
    SKY_REQUIRE(sim != nullptr);
    sim->step();
    int rooms = 0;
    for (const Room& room : sim->rooms().rooms()) {
        if (room.bounds.level == Map::kSkyLevel) {
            ++rooms;
            CHECK(room.outdoors());
        }
    }
    CHECK(rooms > 0);
    for (const auto& mark : sim->rooms().roofMarks()) {
        CHECK(mark.first < static_cast<uint64_t>(sim->map().width()) * static_cast<uint64_t>(sim->map().height()) * Map::kLevels);
    }
}

TEST_CASE("sky rocks: every plant and ore they name exists") {
    const Def* plants = skyDefs()->find("Rules", "PlantModels");
    SKY_REQUIRE(plants != nullptr);
    const SkyDressRules rules = SkyDressRules::read(*skyDefs());
    for (const SkyDressRules::Plant& p : rules.plants) {
        CAPTURE(p.species);
        CAPTURE(p.age);
        CHECK(plants->count(("species." + p.species + ".ages." + p.age).c_str()) >= static_cast<size_t>(p.models));
    }
    for (const auto& ore : rules.ores) {
        CHECK(skyDefs()->find("Things", ore.first.c_str()) != nullptr);
    }
}

TEST_CASE("sky rocks: rare ore on the tops, marked, mined from the rock and kept in a save") {
    auto sim = skySim();
    SKY_REQUIRE(sim != nullptr);
    const std::vector<SkyOre>& ores = sim->map().skyRocks().ores();
    SKY_REQUIRE(ores.size() > 5);
    int uranium = 0;
    int loft = 0;
    for (const SkyOre& o : ores) {
        const CellPos c{o.cell.x, o.cell.y, Map::kSkyLevel};
        CHECK(sim->mineables().has(c));
        CHECK(sim->map().terrain(c) == Terrain::Rock);
        uranium += o.def == "Ore_Uranium";
        loft += o.def == "Ore_Loftiron";
        CHECK(sim->mineables().defAt(c) == sim->defs().idOf("Things", o.def.c_str()));
        CHECK_FALSE(sim->mineables().has({o.cell.x, o.cell.y, 0}) == (sim->map().terrain({o.cell.x, o.cell.y, 0}) != Terrain::Rock));
    }
    CHECK(uranium > 0);
    CHECK(loft > 0);
    CellPos ore{-1, -1, 0};
    CellPos beside{};
    for (const SkyOre& o : ores) {
        for (const auto& [dx, dy] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
            const CellPos side{o.cell.x + dx, o.cell.y + dy, Map::kSkyLevel};
            if (sim->map().walkable(side)) {
                ore = {o.cell.x, o.cell.y, Map::kSkyLevel};
                beside = side;
            }
        }
    }
    SKY_REQUIRE(ore.x >= 0);
    // A colonist put down beside it mines it; everybody on the ground can't reach it.
    const Entity pawn = sim->things().spawn("Human", beside);
    SKY_REQUIRE(pawn != kNoEntity);
    sim->things().registry().emplace<Colonist>(pawn);
    sim->jobs().addWorker(pawn);
    DesignateCommand mark;
    mark.kind = DesignationKind::Mine;
    mark.area = CellRect{ore.x, ore.y, 1, 1, ore.level};
    sim->submit(mark);
    sim->step();
    CHECK(sim->designations().at(ore) == DesignationKind::Mine);
    const int before = sim->mineables().hitPoints(ore);
    bool mined = false;
    for (int i = 0; i < 6000 && !mined; ++i) {
        std::vector<Entity> flock;  // nobody mines with the ones who nest up here about: they are gone in this test
        for (const Nest& nest : sim->nests().nests()) {
            flock.insert(flock.end(), nest.out.begin(), nest.out.end());
        }
        for (const Entity e : flock) {
            sim->things().destroy(e);
        }
        sim->step();
        mined = !sim->mineables().has(ore) || sim->mineables().hitPoints(ore) < before;
    }
    CHECK(mined);
    SaveLoadResult back = loadSim(saveSim(*sim), skyDefs());
    CHECK_MESSAGE(back.sim != nullptr, back.error);
    const std::unique_ptr<Sim> loaded = std::move(back.sim);
    SKY_REQUIRE(loaded != nullptr);
    CHECK(loaded->stateHash() == sim->stateHash());
    CHECK(loaded->map().skyRocks().contentHash() == sim->map().skyRocks().contentHash());
    CHECK(loaded->mineables().hitPoints(ore) == sim->mineables().hitPoints(ore));
    for (int i = 0; i < 60; ++i) {
        sim->step();
        loaded->step();
    }
    CHECK(loaded->stateHash() == sim->stateHash());
}

TEST_CASE("sky rocks: who stands on a top stays on it, and machines read the rock as the ground") {
    auto sim = skySim();
    SKY_REQUIRE(sim != nullptr);
    const SkyNest nest = sim->map().skyRocks().nests()[0];
    const Entity pawn = sim->things().spawn("Human", CellPos{static_cast<int>(nest.x), static_cast<int>(nest.y), Map::kSkyLevel});
    SKY_REQUIRE(pawn != kNoEntity);
    const Position& at = sim->things().registry().get<Position>(pawn);
    CHECK(at.level == Map::kSkyLevel);
    for (int i = 0; i < 300; ++i) {
        sim->step();
    }
    CHECK(sim->things().registry().get<Position>(pawn).level == Map::kSkyLevel);
    // Machines read the rock as the ground under them.
    AircraftCommand c;
    c.action = AircraftAction::Spawn;
    c.def = "Gunship_Kestrel";
    c.x = nest.x;
    c.y = nest.y;
    c.faction = 1;
    sim->submit(c);
    sim->step();
    for (const Aircraft& a : sim->aircraft().all()) {
        CHECK_FALSE(sim->map().skyRocks().solidAt(a.x, a.y, a.z + 1.0f));
    }
}

TEST_CASE("sky rocks: a rider flies up from the ground, is stopped by a rock's side, lands on its top and gets off there") {
    auto sim = skySim();
    SKY_REQUIRE(sim != nullptr);
    const SkyRocks& sky = sim->map().skyRocks();
    const SkyNest nest = sky.nests()[0];
    // Open ground clear of the rock over it.
    CellPos start{-1, -1, 0};
    const SkyRock* big = skyMain(sim->map());
    SKY_REQUIRE(big != nullptr);
    for (int y = 12; y < 372 && start.x < 0; y += 3) {
        for (int x = 12; x < 372 && start.x < 0; x += 3) {
            const CellPos c{x, y, 0};
            const float away = std::hypot(static_cast<float>(x) - big->x, static_cast<float>(y) - big->y);
            bool open = away > big->radiusM + 12.0f && away < big->radiusM + 70.0f;
            for (int dy = -5; dy <= 5 && open; ++dy) {
                for (int dx = -5; dx <= 5 && open; ++dx) {
                    open = sim->map().walkable({x + dx, y + dy, 0}) && sim->map().openToSky(static_cast<float>(x + dx), static_cast<float>(y + dy)) &&
                           std::fabs(sim->map().groundHeight({x + dx, y + dy, 0}) - sim->map().groundHeight(c)) < 1.5f;
                }
            }
            start = open ? c : start;
        }
    }
    SKY_REQUIRE(start.x >= 0);
    const Entity pawn = sim->things().spawn("Human", start);
    sim->things().registry().emplace<Colonist>(pawn);
    sim->jobs().addWorker(pawn);
    sim->submit(ControlPawnCommand{pawn});
    AircraftCommand c;
    c.action = AircraftAction::Spawn;
    c.def = "Drone_Skyrider";
    c.x = static_cast<float>(start.x) + 1.5f;
    c.y = static_cast<float>(start.y) + 0.5f;
    c.faction = 1;
    sim->submit(c);
    sim->step();
    SKY_REQUIRE(!sim->aircraft().all().empty());
    const uint32_t id = sim->aircraft().all().back().id;
    c = AircraftCommand{};
    c.action = AircraftAction::Mount;
    c.id = id;
    c.pawn = pawn;
    sim->submit(c);
    sim->step();
    const Aircraft* a = sim->aircraft().find(id);
    SKY_REQUIRE(a->rider == pawn);
    const auto fly = [&](float tx, float ty, float tz, int steps) {
        for (int i = 0; i < steps; ++i) {
            a = sim->aircraft().find(id);
            if (a == nullptr) {
                return;
            }
            const float dx = tx - a->x;
            const float dy = ty - a->y;
            const float d = std::max(1.0f, std::hypot(dx, dy));
            PilotCommand p;
            p.pawn = pawn;
            p.fx = dx / std::max(d, 12.0f);
            p.fy = dy / std::max(d, 12.0f);
            p.up = std::clamp((tz - a->z) * 0.3f, -1.0f, 1.0f);
            sim->submit(p);
            sim->step();
            a = sim->aircraft().find(id);
            if (a != nullptr) {
                CHECK_FALSE(sky.solidAt(a->x, a->y, a->z + 0.4f));  // the height the machine itself feels for rock at
            }
        }
    };
    // Straight at the middle of the rock from its side: it never gets in.
    const float mid = sky.beltM(big->id);
    fly(a->x, a->y, mid, 30 * 60);
    SKY_REQUIRE(a != nullptr);
    CHECK(a->z > mid - 15.0f);
    fly(big->x, big->y, mid, 30 * 15);
    SKY_REQUIRE(a != nullptr);
    CHECK(std::hypot(a->x - big->x, a->y - big->y) > 10.0f);
    // Away, up over it, and down on the nest place.
    fly(static_cast<float>(start.x), static_cast<float>(start.y), big->topM + 25.0f, 30 * 60);
    fly(nest.x, nest.y, big->topM + 25.0f, 30 * 40);
    fly(nest.x, nest.y, nest.z - 1.0f, 30 * 30);
    SKY_REQUIRE(a != nullptr);
    CHECK(std::fabs(a->z - nest.z) < 4.0f);
    c = AircraftCommand{};
    c.action = AircraftAction::Dismount;
    c.pawn = pawn;
    sim->submit(c);
    for (int i = 0; i < 30 * 15 && sim->aircraft().ridden(pawn) != nullptr; ++i) {
        sim->step();
    }
    CHECK(sim->aircraft().ridden(pawn) == nullptr);
    const Position at = sim->things().registry().get<Position>(pawn);
    CHECK(at.level == Map::kSkyLevel);
    CHECK(std::hypot(at.x - nest.x, at.y - nest.y) < 8.0f);
    // And off again: the machine stands there for the way home.
    a = sim->aircraft().find(id);
    SKY_REQUIRE(a != nullptr);
    CHECK(std::fabs(a->z - nest.z) < 3.0f);
    c = AircraftCommand{};
    c.action = AircraftAction::Mount;
    c.id = id;
    c.pawn = pawn;
    sim->submit(c);
    sim->step();
    CHECK(sim->aircraft().ridden(pawn) != nullptr);
}

TEST_CASE("sky rocks: water falls off the biggest, and roots tie rocks together") {
    const SkyRocks& sky = skyMap().skyRocks();
    CHECK(!sky.falls().empty());
    for (const SkyWater& f : sky.falls()) {
        CHECK(f.path.size() >= 2);
        CHECK(f.dropM > 5.0f);
        CHECK(std::hypot(f.nx, f.ny) == doctest::Approx(1.0f).epsilon(0.01));
        CHECK_FALSE(sky.solidAt(f.x + f.nx * 2.5f, f.y + f.ny * 2.5f, f.z - 1.0f));
    }
    CHECK(sky.roots().size() >= 3);
    for (const SkyRoot& r : sky.roots()) {
        CHECK(r.from != r.to);
        CHECK(r.radiusM > 0.0f);
    }
}
