// Towns in the air (docs/design/sky-towns.md): the flying peoples' towns on flat-topped islands.
#include "ColonySim/Animals.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/Things.h"
#include "ColonySim/TownDress.h"
#include "ColonySim/TownGen.h"
#include "ColonySim/Towns.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define SKYTOWN_REQUIRE(cond)           \
    do {                                \
        const bool requireOk_ = (cond); \
        CHECK(requireOk_);              \
        if (!requireOk_) {              \
            return;                     \
        }                               \
    } while (false)

namespace {

struct SkyTownWant {
    const char* faction;
    const char* lineage;
    const char* wall;
    const char* middle;
    const char* prefix;
};
constexpr SkyTownWant kSkyTowns[] = {
    {"Pantiles", "Serpentrix", "TW_WallLime", "TW_CoilTower", "RT_Ser_"},
    {"WeatherOffice", "Buteos", "TW_WallShingle", "TW_WeatherMast", "RT_But_"},
};

std::shared_ptr<const DefDatabase> skyTownDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// The Debug page's scene: the full town over an ordinary map.
std::unique_ptr<Sim> skyTownSim(const char* style, uint64_t seed, const char* scenario = "") {
    SimSettings s;
    s.seed = seed;
    s.mapSize = 384;
    s.town = style;
    s.startSecond = 9 * kSecondsPerHour;
    s.scenario = scenario;
    return std::make_unique<Sim>(s, skyTownDefs());
}

const Town* skyTownOf(const Sim& sim) {
    return sim.towns() != nullptr && !sim.towns()->towns().empty() ? &sim.towns()->towns().front() : nullptr;
}

std::vector<CellPos> skyTownLandings(const Town& t) {
    std::vector<CellPos> out;
    for (const TownSite& s : t.sites) {
        if (s.kind == TownSiteKind::Landing) out.push_back(CellPos{t.mapX + s.x + s.w / 2, t.mapY + s.y + s.h / 2, t.mapLevel});
    }
    return out;
}

// Residents who are not on the island any more.
int skyTownFallen(const Sim& sim, const Town& t, int& alive) {
    const entt::registry& reg = sim.things().registry();
    int off = 0;
    alive = 0;
    for (const TownResident& r : t.residents) {
        const Entity e = static_cast<Entity>(r.pawn);
        if (!r.alive || r.pawn == 0 || !reg.valid(e) || !reg.all_of<Position>(e)) continue;
        ++alive;
        off += Map::footLevel(reg.get<Position>(e).level) == Map::kSkyLevel ? 0 : 1;
    }
    return off;
}

}  // namespace

TEST_CASE("towns in the air: the plans are round, have landing places instead of a wall and a gate, and about 60 buildings") {
    const DefDatabase& defs = *skyTownDefs();
    for (const SkyTownWant& w : kSkyTowns) {
        CHECK(townInTheAir(defs, w.faction));
        for (int tier = 0; tier < townTiers(defs, w.faction); ++tier) {
            for (uint64_t seed = 1; seed <= 12; ++seed) {
                INFO(std::string(w.faction), " ", tier, " ", seed);
                const TownPlan plan = planTown(defs, w.faction, tier, seed);
                std::string why;
                const bool sound = townPlanSound(defs, plan, why);
                INFO(why);
                CHECK(sound);
                CHECK(plan.island > 0.0f);
                CHECK(plan.island <= 95.0f);
                CHECK(plan.layout.find("\"landing_1\"") != std::string::npos);
                CHECK((plan.layout.find("\"landing_4\"") != std::string::npos) == (tier == 3));
                CHECK(plan.layout.find("\"field\"") == std::string::npos);
            }
        }
    }
    CHECK_FALSE(townInTheAir(defs, "SluiceBoard"));
}

TEST_CASE("towns in the air: the island is flat where the town stands, high over the land, and nobody can walk up or off") {
    for (const SkyTownWant& w : kSkyTowns) {
        INFO(std::string(w.faction));
        const std::unique_ptr<Sim> sim = skyTownSim(w.faction, 5);
        for (const std::string& e : sim->setupErrors()) {
            INFO(e);
            CHECK(false);
        }
        const Town* t = skyTownOf(*sim);
        SKYTOWN_REQUIRE(t != nullptr);
        CHECK(t->mapLevel == Map::kSkyLevel);
        const SkyRock* island = sim->map().skyRocks().townIsland();
        SKYTOWN_REQUIRE(island != nullptr);
        CHECK(island->bottomM > 40.0f);
        CHECK(island->plateauM >= static_cast<float>(t->mapW) * 0.5f);
        // Flat: nowhere more than half a metre from the middle's height, and never air.
        const Map& map = sim->map();
        const CellPos middle{static_cast<int>(island->x), static_cast<int>(island->y), Map::kSkyLevel};
        const float level = map.groundHeight(middle);
        int bad = 0;
        for (int y = t->mapY; y < t->mapY + t->mapH; ++y) {
            for (int x = t->mapX; x < t->mapX + t->mapW; ++x) {
                if (std::hypot(static_cast<float>(x) + 0.5f - island->x, static_cast<float>(y) + 0.5f - island->y) > static_cast<float>(t->mapW) * 0.5f - 1.0f) continue;
                const CellPos c{x, y, Map::kSkyLevel};
                bad += (map.groundWalkable(c) || map.buildingAt(c) != kNoEntity) && std::fabs(map.groundHeight(c) - level) < 0.5f ? 0 : 1;
            }
        }
        CHECK(bad == 0);
        const std::vector<CellPos> landings = skyTownLandings(*t);
        CHECK(landings.size() == 4);
        Regions& regions = const_cast<Map&>(sim->map()).regions();
        for (const CellPos& c : landings) {
            CHECK(map.walkable(c));
            CHECK(regions.canWalk(landings.front(), c));
            CHECK_FALSE(regions.canWalk(c, CellPos{4, 4, 0}));
            CHECK_FALSE(regions.canWalk(CellPos{4, 4, 0}, c));
        }
        // Built as its people build, lived in by them.
        std::map<std::string, int> count;
        int below = 0;  // nothing of the town's stands on the land under the island
        for (const auto [e, thing, owned] : sim->things().registry().view<const Thing, const TownOwned>().each()) {
            (void)owned;
            const Position* at = sim->things().registry().try_get<Position>(e);
            if (at != nullptr) below += Map::footLevel(at->level) == Map::kSkyLevel ? 0 : 1;
            ++count[sim->defs().get(thing.def).defName()];
        }
        CHECK(below == 0);
        CHECK(count[w.wall] > 700);
        CHECK(count[w.middle] == 1);
        CHECK(count["TP_RaisedBed"] > 3);
        const std::vector<SiteDressPiece> pieces = dressTown(*sim, *t);
        CHECK(std::count_if(pieces.begin(), pieces.end(), [&w](const SiteDressPiece& p) { return p.mesh.rfind(w.prefix, 0) == 0; }) > 1000);
        CHECK(std::count_if(pieces.begin(), pieces.end(), [&w](const SiteDressPiece& p) { return p.mesh.rfind(std::string(w.prefix) + "Landing_", 0) == 0; }) == 4);
        int alive = 0;
        CHECK(skyTownFallen(*sim, *t, alive) == 0);
        CHECK(alive >= 55);
        for (const TownResident& r : t->residents) {
            const PawnLooks* looks = sim->looksOf(static_cast<Entity>(r.pawn));
            SKYTOWN_REQUIRE(looks != nullptr);
            CHECK(looks->lineage == w.lineage);
        }
    }
}

TEST_CASE("towns in the air: people live and work up there, nobody falls off, and a loaded game goes on the same") {
    for (const SkyTownWant& w : kSkyTowns) {
        INFO(std::string(w.faction));
        const std::unique_ptr<Sim> sim = skyTownSim(w.faction, 5);
        const Town* t = skyTownOf(*sim);
        SKYTOWN_REQUIRE(t != nullptr);
        std::map<uint32_t, Position> before;
        const entt::registry& reg = sim->things().registry();
        for (const TownResident& r : t->residents) before[r.id] = reg.get<Position>(static_cast<Entity>(r.pawn));
        for (int i = 0; i < 1500; ++i) sim->step();
        t = skyTownOf(*sim);
        int alive = 0, moved = 0;
        CHECK(skyTownFallen(*sim, *t, alive) == 0);
        CHECK(alive == static_cast<int>(before.size()));
        for (const TownResident& r : t->residents) {
            const Position& p = reg.get<Position>(static_cast<Entity>(r.pawn));
            const Position& q = before[r.id];
            moved += std::hypot(p.x - q.x, p.y - q.y) > 3.0f ? 1 : 0;
        }
        CHECK(moved > alive / 2);
        SaveLoadResult loaded = loadSim(saveSim(*sim), skyTownDefs());
        INFO(loaded.error);
        SKYTOWN_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == sim->stateHash());
        CHECK(skyTownOf(*loaded.sim)->mapLevel == Map::kSkyLevel);
        for (int i = 0; i < 300; ++i) {
            sim->step();
            loaded.sim->step();
        }
        CHECK(loaded.sim->stateHash() == sim->stateHash());
    }
}

TEST_CASE("towns in the air: who comes on foot stays below, and nothing breaks when the colony's people are up there") {
    const std::unique_ptr<Sim> sim = skyTownSim("Pantiles", 5, "Crashlanded");
    const Town* t = skyTownOf(*sim);
    SKYTOWN_REQUIRE(t != nullptr);
    const entt::registry& reg = sim->things().registry();
    std::vector<Entity> before;
    int own = 0;
    for (const auto [e, f, pos] : reg.view<const Fighter, const Position>().each()) {
        (void)f;
        (void)pos;
        before.push_back(e);
    }
    for (const auto [e, c, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)c;
        if (std::none_of(t->residents.begin(), t->residents.end(), [e = e](const TownResident& r) { return static_cast<Entity>(r.pawn) == e; })) {
            ++own;
            CHECK(Map::footLevel(pos.level) == Map::kSkyLevel);  // the scene starts on a landing place
        }
    }
    CHECK(own > 0);
    std::string error;
    uint32_t id = 0;
    const bool came = sim->trade().startVisit("SluiceBoard", VisitKind::Caravan, "", 0, id, error);
    INFO(error);
    CHECK((came || sim->trade().relation("SluiceBoard") == Relation::Hostile));
    sim->submit(StartRaidCommand{"Pirate", 300.0f, 1});         // nobody of them can get up: they don't come, and nothing breaks
    sim->submit(StartRaidCommand{"WeatherOffice", 300.0f, 1});  // these fly
    int strangers = 0;
    int up = 0;  // seen on the island or in the air on the way
    for (int i = 0; i < 1200; ++i) {
        sim->step();
        if (i % 20 != 0) continue;
        int here = 0;
        for (const auto [e, f, pos] : reg.view<const Fighter, const Position>().each()) {
            (void)f;
            if (std::find(before.begin(), before.end(), e) != before.end() || reg.all_of<Animal>(e)) continue;
            ++here;
            const bool high = Map::footLevel(pos.level) == Map::kSkyLevel || sim->flight().aloft(e);
            CHECK((!high || sim->flight().canFly(e)));
            up += high ? 1 : 0;
        }
        strangers = std::max(strangers, here);
    }
    CHECK(strangers > 0);
    CHECK(up > 0);
    // They have wings: one of them may be out over the edge, and may come back. Nobody lies under it.
    for (const TownResident& r : skyTownOf(*sim)->residents) {
        const Entity e = static_cast<Entity>(r.pawn);
        if (!r.alive || !reg.valid(e) || !reg.all_of<Position>(e)) continue;
        CHECK((Map::footLevel(reg.get<Position>(e).level) == Map::kSkyLevel || sim->flight().canFly(e)));
    }
}

TEST_CASE("towns in the air: no road leads there") {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 64;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    const Sim colony(s, skyTownDefs());
    SKYTOWN_REQUIRE(colony.world() != nullptr);
    const World& world = *colony.world();
    std::map<std::string, int> towns;
    for (const WorldSettlement& t : world.settlements()) {
        if (!townInTheAir(*skyTownDefs(), townStyleOf(*skyTownDefs(), t.faction))) continue;
        ++towns[t.faction];
        int ways = 0;  // one may pass under the rock, none ends there
        for (const WorldRoad& r : world.roads()) ways += r.tileA == t.tile || r.tileB == t.tile ? 1 : 0;
        CHECK(ways != 1);
    }
    CHECK(towns["Pantiles"] >= 2);
    CHECK(towns["WeatherOffice"] >= 2);
}
