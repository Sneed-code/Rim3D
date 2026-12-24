// Everything in the caves and in the insect lair breaks (sneed 2026-12-24, docs/design/insect-lair.md "Everything breaks"):
// walls are dug or blasted open, what the hive put there bursts, and nothing stays hanging where its rock was.

#include "ColonySim/Animals.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Health.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/LairLife.h"
#include "ColonySim/LairMesh.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Plants.h"
#include "ColonySim/ProcDress.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define BREAK_REQUIRE(...)                                   \
    do {                                                     \
        const bool breakOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(breakOk, #__VA_ARGS__);                \
        if (!breakOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

constexpr int kDown = Map::kDeepLevel;

std::shared_ptr<const DefDatabase> breakDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> breakSim(uint64_t seed = 42) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 512;
    settings.insectLair = true;
    settings.ruins = false;
    return std::make_unique<Sim>(settings, breakDefs());
}

CellPos breakCell(float x, float y, int level) { return CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level}; }

// A place where one can dig `deep` cells straight on from an open one: the open cell and the way.
struct BreakWay {
    CellPos from{-1, -1, kDown};
    int dx = 0, dy = 0;
    CellPos at(int i) const { return CellPos{from.x + dx * i, from.y + dy * i, from.level}; }
};

BreakWay breakWay(const Map& map, int deep) {
    const CellRect b = map.lair().bounds();
    for (int y = b.minY + 2; y < b.minY + b.sizeY - 2; ++y) {
        for (int x = b.minX + 2; x < b.minX + b.sizeX - 2; ++x) {
            BreakWay way;
            way.from = CellPos{x, y, kDown};
            if (!map.walkable(way.from) || map.lair().pastSeam(static_cast<float>(x), static_cast<float>(y)) < 12.0f) {
                continue;
            }
            for (const auto& [dx, dy] : {std::pair{1, 0}, std::pair{0, 1}, std::pair{-1, 0}, std::pair{0, -1}}) {
                way.dx = dx;
                way.dy = dy;
                bool good = true;
                for (int i = 1; i <= deep + 1 && good; ++i) {
                    good = map.canDigDeep(way.at(i));
                }
                if (good) {
                    return way;
                }
            }
        }
    }
    return {};
}

int breakCorners(const LairMesh& mesh, float x, float y, float zLow, float zHigh, float within) {
    int n = 0;
    for (const auto& p : mesh.position) {
        n += std::hypot(p[0] - x, p[1] - y) < within && p[2] > zLow && p[2] < zHigh ? 1 : 0;
    }
    return n;
}

CellRect breakBlock(const InsectLair& lair, CellPos c) {
    for (const CellRect& r : lairBlocks(lair)) {
        if (c.x >= r.minX && c.y >= r.minY && c.x < r.minX + r.sizeX && c.y < r.minY + r.sizeY) {
            return r;
        }
    }
    return {};
}

}  // namespace

TEST_CASE("everything breaks: a wall of the insect lair is dug into a passage one can walk and see") {
    const std::unique_ptr<Sim> sim = breakSim();
    const Map& map = sim->map();
    BREAK_REQUIRE(map.hasDeepLevel());
    const InsectLair& lair = map.lair();
    const BreakWay way = breakWay(map, 4);
    BREAK_REQUIRE(way.from.x >= 0);
    CHECK(sim->mineables().has(way.at(1)));
    CHECK(sim->mineables().hitPoints(way.at(1)) == 400);
    CHECK(!sim->mineables().hit(way.at(1), 100));  // four such blows
    CHECK(!map.walkable(way.at(1)));
    const CellRect block = breakBlock(lair, way.at(1));
    const uint32_t before = lair.blockVersion(block);
    for (int i = 1; i <= 4; ++i) {
        CAPTURE(i);
        CHECK(sim->mineables().hit(way.at(i), 400));
        CHECK(map.walkable(way.at(i)));
        CHECK(sim->mineables().has(way.at(i + 1)));  // the earth behind is a wall now, and can be dug in its turn
        CHECK(map.roof(way.at(i)) == Roof::Thick);
    }
    CHECK(lair.blockVersion(block) > before);
    CHECK(const_cast<Map&>(map).regions().canReach(way.from, way.at(4)));
    float last = map.heightAt(static_cast<float>(way.from.x) + 0.5f, static_cast<float>(way.from.y) + 0.5f, kDown);
    for (int i = 1; i <= 4; ++i) {
        CAPTURE(i);
        const float x = static_cast<float>(way.at(i).x) + 0.5f;
        const float y = static_cast<float>(way.at(i).y) + 0.5f;
        const float z = map.heightAt(x, y, kDown);
        CHECK(std::fabs(z - last) < 0.6f);  // no step in it
        last = z;
        CHECK(lair.in(x, y) > 0.3f);
        CHECK(lair.ceilingAt(x, y) - z > 1.9f);
        // What is drawn there: a floor and a ceiling, and nothing in between.
        const LairMesh mesh = lairMesh(lair, breakBlock(lair, way.at(i)), 0.4f);
        CHECK(breakCorners(mesh, x, y, z + 0.35f, z + 1.7f, 0.25f) == 0);
        CHECK(breakCorners(mesh, x, y, z - 0.35f, z + 0.35f, 0.5f) > 0);
        // And none of the hide is left hanging where the wall was.
        const LairGrowth grown = lairGrowth(lair, breakBlock(lair, way.at(i)), 0.26f);
        CHECK(breakCorners(grown.mesh, x, y, z + 0.35f, z + 1.7f, 0.25f) == 0);
    }
}

TEST_CASE("everything breaks: the way into the lair and the earth right under the ground hold") {
    const std::unique_ptr<Sim> sim = breakSim();
    const Map& map = sim->map();
    BREAK_REQUIRE(map.hasDeepLevel());
    const InsectLair& lair = map.lair();
    int kept = 0;
    for (const CellPos& s : lair.seam()) {
        for (int dy = -4; dy <= 4; ++dy) {
            for (int dx = -4; dx <= 4; ++dx) {
                const CellPos c{s.x + dx, s.y + dy, kDown};
                if (map.inBounds(c) && map.terrain(c) == Terrain::Rock) {
                    CHECK(!map.canDigDeep(c));
                    CHECK(!sim->mineables().has(c));
                    ++kept;
                }
            }
        }
    }
    CHECK(kept > 0);
}

TEST_CASE("everything breaks: eggs, bodies, combs, ribs, pods and strings burst, and their cells are free") {
    const std::unique_ptr<Sim> sim = breakSim();
    const Map& map = sim->map();
    BREAK_REQUIRE(map.hasDeepLevel());
    const InsectLair& lair = map.lair();
    const size_t pieces = lairPieces(lair).size();
    std::vector<bool> tried(16, false);
    size_t broken = 0;
    for (size_t i = 0; i < lair.props().size(); ++i) {
        const LairProp p = lair.props()[i];
        const bool stands = p.kind == LairPropKind::Mound || p.kind == LairPropKind::Column || p.kind == LairPropKind::Loot;
        if (stands || p.gone || tried[static_cast<size_t>(p.kind)]) {
            continue;
        }
        CAPTURE(lairPropName(p.kind));
        CellPos c = breakCell(p.x, p.y, kDown);
        if (!lair.floorCell(c.x, c.y)) {
            c = breakCell(p.x + p.nx * 0.9f, p.y + p.ny * 0.9f, kDown);
        }
        CHECK(sim->mineables().has(c));
        CHECK(sim->mineables().isStanding(sim->mineables().defAt(c)));
        if (!sim->mineables().hit(c, 1000)) {
            continue;
        }
        tried[static_cast<size_t>(p.kind)] = true;
        ++broken;
        CHECK(lair.props()[i].gone);
        for (int s = p.firstSolid; s < p.firstSolid + p.solidCount; ++s) {
            const CellPos at{lair.solids()[static_cast<size_t>(s)].first.x, lair.solids()[static_cast<size_t>(s)].first.y, kDown};
            CHECK(map.walkable(at));
            CHECK(map.obstacleDm(at) == 0);
        }
        CHECK(!sim->mineables().has(c));
    }
    CHECK(broken >= 7);
    CHECK(lairPieces(lair).size() <= pieces - broken);
    for (const LairPiece& q : lairPieces(lair)) {
        CHECK((q.prop < 0 || !lair.props()[static_cast<size_t>(q.prop)].gone));
    }
}

TEST_CASE("everything breaks: what leaned on a wall falls when the wall is dug away") {
    const std::unique_ptr<Sim> sim = breakSim();
    const Map& map = sim->map();
    BREAK_REQUIRE(map.hasDeepLevel());
    const InsectLair& lair = map.lair();
    int fell = 0;
    for (size_t i = 0; i < lair.props().size() && fell < 6; ++i) {
        const LairProp p = lair.props()[i];
        if (p.gone || (p.nx == 0.0f && p.ny == 0.0f)) {
            continue;
        }
        // Dig out the wall behind it, three cells wide and three deep.
        bool dug = false;
        for (int back = 0; back <= 4; ++back) {
            for (int side = -2; side <= 2; ++side) {
                const float x = p.x - p.nx * static_cast<float>(back) * 0.8f - p.ny * static_cast<float>(side) * 0.8f;
                const float y = p.y - p.ny * static_cast<float>(back) * 0.8f + p.nx * static_cast<float>(side) * 0.8f;
                const CellPos c = breakCell(x, y, kDown);
                if (map.canDigDeep(c)) {
                    dug = sim->mineables().hit(c, 1000) || dug;
                }
            }
        }
        if (!dug || !lair.wallGone(i)) {
            continue;
        }
        CAPTURE(lairPropName(p.kind));
        CHECK(lair.props()[i].gone);
        ++fell;
    }
    CHECK(fell >= 3);
    std::vector<Event> events;
    sim->mineables().tellMined(events, CellPos{1, 1, 0}, sim->defs().idOf("Things", "Rock_Granite"));
    CHECK(events.size() >= 1 + static_cast<size_t>(fell));  // each of them is told of
}

TEST_CASE("everything breaks: a blast in the lair opens its wall, bursts what is near and tears the hide off") {
    const std::unique_ptr<Sim> sim = breakSim();
    const Map& map = sim->map();
    BREAK_REQUIRE(map.hasDeepLevel());
    const InsectLair& lair = map.lair();
    const BreakWay way = breakWay(map, 3);
    BREAK_REQUIRE(way.from.x >= 0);
    size_t gone = 0;
    for (int i = 0; i < 12; ++i) {
        Explosion blast;
        blast.x = static_cast<float>(way.from.x) + 0.5f;
        blast.y = static_cast<float>(way.from.y) + 0.5f;
        blast.level = kDown;
        blast.radius = 3.9f;
        blast.damage = 50.0f;
        blast.damageType = sim->defs().idOf("DamageTypes", "Bomb");
        sim->combat().explode(blast);
    }
    CHECK(map.walkable(way.at(1)));
    CHECK(lair.cutAt(static_cast<float>(way.from.x) + 0.5f, static_cast<float>(way.from.y) + 0.5f) > 0.9f);
    for (const LairProp& p : lair.props()) {
        const float away = std::hypot(p.x - static_cast<float>(way.from.x) - 0.5f, p.y - static_cast<float>(way.from.y) - 0.5f);
        gone += p.gone ? 1 : 0;
        if (away > 7.0f) {
            CHECK(!p.gone);
        }
    }
    MESSAGE("props gone: ", gone);
}

TEST_CASE("everything breaks: shots burst an egg clutch and chip a wall") {
    const std::unique_ptr<Sim> sim = breakSim();
    const Map& map = sim->map();
    BREAK_REQUIRE(map.hasDeepLevel());
    const InsectLair& lair = map.lair();
    Rng rng(5);
    int shotUp = 0;
    for (size_t i = 0; i < lair.props().size() && shotUp < 2; ++i) {
        const LairProp p = lair.props()[i];
        if (p.kind != LairPropKind::Eggs || p.gone || p.solidCount == 0) {
            continue;
        }
        const CellPos at{lair.solids()[static_cast<size_t>(p.firstSolid)].first.x, lair.solids()[static_cast<size_t>(p.firstSolid)].first.y, kDown};
        CellPos from{-1, -1, kDown};
        for (const auto& [dx, dy] : {std::pair{1, 0}, std::pair{0, 1}, std::pair{-1, 0}, std::pair{0, -1}}) {
            bool open = true;
            for (int k = 1; k <= 3 && open; ++k) {
                const CellPos c{at.x + dx * k, at.y + dy * k, kDown};
                open = map.walkable(c) && map.obstacleDm(c) == 0;
            }
            if (open) {
                from = CellPos{at.x + dx * 3, at.y + dy * 3, kDown};
                break;
            }
        }
        if (from.x < 0) {
            continue;
        }
        const Entity who = sim->things().spawn("Human", from);
        (void)sim->things().registry().get_or_emplace<Colonist>(who);
        const Entity gun = sim->things().spawn("Gun_AssaultRifle", from);
        CHECK(sim->combat().equip(who, gun));
        for (int shot = 0; shot < 60 && !lair.props()[i].gone; ++shot) {
            sim->combat().fire(who, static_cast<float>(at.x) + 0.5f, static_cast<float>(at.y) + 0.5f,
                               map.heightAt(static_cast<float>(at.x) + 0.5f, static_cast<float>(at.y) + 0.5f, kDown) + 0.15f, 0.0f, rng);
            for (int s = 0; s < 3; ++s) {
                sim->step();
            }
        }
        CHECK(lair.props()[i].gone);
        ++shotUp;
    }
    CHECK(shotUp > 0);
}

TEST_CASE("everything breaks: rock on the ground takes a blast, and the rock behind it is safe") {
    SimSettings settings;
    settings.seed = 5;
    settings.mapSize = 64;
    settings.flatMap = true;
    Sim sim(settings, breakDefs());
    const DefId granite = sim.defs().idOf("Things", "Rock_Granite");
    for (int x = 30; x < 34; ++x) {
        for (int y = 26; y < 36; ++y) {
            CHECK(sim.mineables().place(CellPos{x, y, 0}, granite));
        }
    }
    const int full = sim.mineables().maxHitPoints(granite);
    sim.submit(ExplodeCommand{29.0f, 30.5f, 3.9f, 50.0f, "Bomb", 0.1f, ""});
    sim.step();
    const int hurt = sim.mineables().hitPoints(CellPos{30, 30, 0});
    CHECK(hurt < full);
    CHECK(hurt > 0);
    CHECK(sim.mineables().hitPoints(CellPos{32, 30, 0}) == full);
    for (int i = 0; i < 40; ++i) {
        sim.submit(ExplodeCommand{29.0f, 30.5f, 3.9f, 50.0f, "Bomb", 0.1f, ""});
        sim.step();
    }
    CHECK(!sim.mineables().has(CellPos{30, 30, 0}));
    CHECK(sim.map().walkable(CellPos{30, 30, 0}));
}

TEST_CASE("everything breaks: what a cave grew goes with the rock it grew on") {
    SimSettings settings;
    settings.seed = 5;
    settings.mapSize = 64;
    settings.flatMap = true;
    Sim sim(settings, breakDefs());
    Map& map = const_cast<Map&>(sim.map());
    const DefId granite = sim.defs().idOf("Things", "Rock_Granite");
    const CellPos rock{20, 20, 0};
    const CellPos floor{21, 20, 0};
    const CellPos column{24, 20, 0};
    CHECK(sim.mineables().place(rock, granite));
    map.setThickRoof(floor, true);
    map.setThickRoof(column, true);
    map.setStandingSolid(column, 0.4f);
    sim.mineables().placeColumn(column, sim.defs());
    CHECK(sim.mineables().has(column));
    ProcDress dress;
    dress.start(64, 64);
    const auto piece = [&](const char* name, ProcPiece::Hold hold, CellPos at, int holder) {
        ProcPiece p;
        p.kind = dress.kind(name, "");
        p.hold = hold;
        p.holder = holder;
        p.x = static_cast<float>(at.x) + 0.5f;
        p.y = static_cast<float>(at.y) + 0.5f;
        dress.add(p);
    };
    piece("wall", ProcPiece::Hold::Rock, floor, map.index(rock));
    piece("spike", ProcPiece::Hold::Cave, floor, -1);
    piece("column", ProcPiece::Hold::Column, column, -1);
    const auto shown = [&](const char* name) {
        dress.refreshAll(map, sim.plants(), sim.floors());
        for (const ProcPiece& p : dress.chunk(0, 0)) {
            if (dress.kindNames()[p.kind] == name) {
                return true;
            }
        }
        return false;
    };
    CHECK(shown("wall"));
    CHECK(shown("spike"));
    CHECK(shown("column"));
    CHECK(sim.mineables().hit(column, 1000));
    CHECK(!shown("column"));
    CHECK(shown("wall"));
    map.addScar(floor, 60);
    CHECK(shown("spike"));
    map.addScar(floor, 100);
    CHECK(!shown("spike"));
    CHECK(shown("wall"));
    CHECK(sim.mineables().hit(rock, 100000));
    CHECK(!shown("wall"));
}

TEST_CASE("everything breaks: a dug, shot and blasted lair comes back from a save as it was") {
    const std::unique_ptr<Sim> sim = breakSim();
    const Map& map = sim->map();
    BREAK_REQUIRE(map.hasDeepLevel());
    const BreakWay way = breakWay(map, 5);
    BREAK_REQUIRE(way.from.x >= 0);
    for (int i = 1; i <= 5; ++i) {
        CHECK(sim->mineables().hit(way.at(i), 400));
    }
    CHECK(!sim->mineables().hit(way.at(6), 90));
    Explosion blast;
    const LairRoom& den = map.lair().rooms()[3];
    blast.x = den.x;
    blast.y = den.y;
    blast.level = kDown;
    blast.radius = 5.9f;
    blast.damage = 90.0f;
    blast.damageType = sim->defs().idOf("DamageTypes", "Bomb");
    sim->combat().explode(blast);
    sim->step();
    SaveLoadResult result = loadSim(saveSim(*sim), breakDefs());
    CAPTURE(result.error);
    BREAK_REQUIRE(result.sim != nullptr);
    const Map& again = result.sim->map();
    CHECK(result.sim->mineables().hash() == sim->mineables().hash());
    CHECK(again.lair().contentHash() == map.lair().contentHash());
    CHECK(result.sim->stateHash() == sim->stateHash());
    CHECK(again.scars() == map.scars());
    for (int i = 1; i <= 5; ++i) {
        CHECK(again.walkable(way.at(i)));
        CHECK(again.roof(way.at(i)) == Roof::Thick);
    }
    CHECK(result.sim->mineables().hitPoints(way.at(6)) == 310);
    const CellRect block = breakBlock(map.lair(), way.at(3));
    CHECK(lairMesh(map.lair(), block, 0.8f).position == lairMesh(again.lair(), block, 0.8f).position);
    CHECK(lairPieces(map.lair()).size() == lairPieces(again.lair()).size());
    for (int i = 0; i < 60; ++i) {
        sim->step();
        result.sim->step();
    }
    CHECK(result.sim->stateHash() == sim->stateHash());
}

TEST_CASE("everything breaks: somebody on the ground takes a mining mark down in the lair") {
    const std::unique_ptr<Sim> sim = breakSim();
    const Map& map = sim->map();
    BREAK_REQUIRE(map.hasDeepLevel());
    const InsectLair& lair = map.lair();
    const LairRoom& gate = lair.rooms().front();
    // A wall of the guards' chamber.
    CellPos wall{-1, -1, kDown};
    for (int r = 1; r < 20 && wall.x < 0; ++r) {
        for (const auto& [dx, dy] : {std::pair{1, 0}, std::pair{0, 1}, std::pair{-1, 0}, std::pair{0, -1}}) {
            const CellPos c{static_cast<int>(gate.x) + dx * r, static_cast<int>(gate.y) + dy * r, kDown};
            if (map.canDigDeep(c) && map.walkable(CellPos{c.x - dx, c.y - dy, kDown})) {
                wall = c;
                break;
            }
        }
    }
    BREAK_REQUIRE(wall.x >= 0);
    const CellPos hole = lair.entrance();
    const Entity who = sim->things().spawn("Human", hole);
    (void)sim->things().registry().get_or_emplace<Colonist>(who);
    sim->jobs().addWorker(who);
    sim->submit(DesignateCommand{CellRect{wall.x, wall.y, 1, 1, kDown}, DesignationKind::Mine});
    bool down = false;
    for (int i = 0; i < 6000 && !map.walkable(wall); ++i) {
        // Nobody disturbs the digger.
        entt::registry& reg = sim->things().registry();
        std::vector<Entity> brood;
        for (const Entity e : reg.view<Animal>()) {
            brood.push_back(e);
        }
        for (const Entity e : brood) {
            sim->things().despawn(e);
        }
        sim->step();
        down = down || reg.get<Position>(who).level == kDown;
    }
    CHECK(down);
    CHECK(map.walkable(wall));
}

TEST_CASE("the insect lair: what lies about underfoot lies on its floor, clear of what stands there, and out of a walker's way") {
    const Map map = [] {
        static const LairRules rules = LairRules::read(*breakDefs());
        MapSettings s{512, 512, 42};
        s.lairRules = &rules;
        return Map(s);
    }();
    const InsectLair& lair = map.lair();
    BREAK_REQUIRE(!lair.empty());
    std::map<std::string, int> kinds;
    size_t all = 0;
    for (const CellRect& block : lairBlocks(lair)) {
        const std::vector<LairPiece> litter = lairLitter(lair, block);
        all += litter.size();
        for (const LairPiece& q : litter) {
            const std::string what = q.name.substr(3, q.name.size() - 5);
            CAPTURE(what);
            ++kinds[what];
            CHECK(lair.in(q.x, q.y) > 0.05f);
            if (what == "hair") {
                CHECK(q.z - 0.62f * q.scaleUp > lair.floorAt(q.x, q.y) + 1.85f);
                CHECK(q.z >= lair.ceilingAt(q.x, q.y));
                continue;
            }
            CHECK(std::fabs(q.z - lair.floorAt(q.x, q.y)) < 0.01f);
            const CellPos under = breakCell(q.x, q.y, kDown);
            CHECK((map.terrain(under) == Terrain::Rock || map.obstacleDm(under) == 0));  // (a heap's back stands in the wall)
        }
    }
    CHECK(kinds.size() == 6);
    for (const auto& [what, n] : kinds) {
        MESSAGE(what, ": ", n);
        CHECK(n >= 25);
    }
    CHECK(all < 2500);
}

TEST_CASE("everything breaks: a wall one cell thick between two dug galleries is still drawn") {
    const std::unique_ptr<Sim> sim = breakSim();
    const Map& map = sim->map();
    BREAK_REQUIRE(map.hasDeepLevel());
    const InsectLair& lair = map.lair();
    const BreakWay way = breakWay(map, 5);
    BREAK_REQUIRE(way.from.x >= 0);
    // The middle column of a cell is earth from the floor up when nothing is open there.
    const auto drawnOpen = [&](CellPos c) {
        const float x = static_cast<float>(c.x) + 0.5f;
        const float y = static_cast<float>(c.y) + 0.5f;
        return lairOpenAt(lair, x, y, lair.floorAt(x, y) + 1.3f);
    };
    BREAK_REQUIRE(sim->mineables().hit(way.at(1), 1000));
    CHECK(drawnOpen(way.at(1)));
    BREAK_REQUIRE(sim->mineables().hit(way.at(3), 1000));
    CHECK(drawnOpen(way.at(3)));
    CHECK(!map.walkable(way.at(2)));
    CHECK(!drawnOpen(way.at(2)));
}
