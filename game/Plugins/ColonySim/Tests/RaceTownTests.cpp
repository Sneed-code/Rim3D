#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/TownDress.h"
#include "ColonySim/TownGen.h"
#include "ColonySim/Towns.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony;

// The races' own peoples and towns (docs/design/race-towns.md).

#define RACETOWN_REQUIRE(cond)          \
    do {                                \
        const bool requireOk_ = (cond); \
        CHECK(requireOk_);              \
        if (!requireOk_) {              \
            return;                     \
        }                               \
    } while (false)

namespace {

struct RaceTownWant {
    const char* faction;
    const char* lineage;
    const char* wall;
    const char* rampart;
    const char* middle;  // what stands in the middle of its town
    const char* prefix;  // of its own building pieces
};

const std::vector<RaceTownWant>& raceTownWants() {
    static const std::vector<RaceTownWant> wants = {
        {"ThirdShift", "Drow", "TW_WallRubble", "TW_RampartRubble", "TW_Headframe", "RT_Drow_"},
        {"NinthDock", "Orcoid", "TW_WallLogs", "TW_RampartLogs", "TW_DockCrane", "RT_Orc_"},
        {"Stokehold", "Emberkin", "TW_WallBrick", "TW_RampartBrick", "TW_BottleKiln", "RT_Imp_"},
        {"Ropewalk", "CatStrain", "TW_WallPlank", "TW_Palisade", "TW_ShipMast", "RT_Cat_"},
        {"Gamekeepers", "PantherKin", "TW_WallFramed", "TW_RampartPark", "TW_HighSeat", "RT_Panther_"},
        {"OverlandPost", "WolfKin", "TW_WallBoards", "TW_Palisade", "TW_PostStand", "RT_Wolf_"},
        {"SixpennyFair", "FoxKin", "TW_WallShow", "TW_RampartShow", "TW_AuctionStand", "RT_Fox_"},
        {"SluiceBoard", "LizardKin", "TW_WallSilt", "TW_RampartDyke", "TW_SluiceGate", "RT_Lizard_"},
    };
    return wants;
}

std::shared_ptr<const DefDatabase> raceTownDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

SimSettings raceTownSettings(int size) {
    SimSettings s;
    s.seed = 11;
    s.mapSize = size;
    s.flatMap = true;
    s.startSecond = 9 * kSecondsPerHour;
    return s;
}

int raceTownPresets(const TownPlan& plan) {
    int houses = 0;
    for (size_t at = plan.layout.find("\"preset\""); at != std::string::npos; at = plan.layout.find("\"preset\"", at + 1)) {
        houses += plan.layout.compare(at, 17, "\"preset\":\"tp_lean") == 0 ? 0 : 1;  // a lean-to is part of a house
    }
    return houses;
}

}  // namespace

TEST_CASE("race towns: every people has its race, its town's look, relations that can go either way and ways to raid") {
    const DefDatabase& defs = *raceTownDefs();
    for (const RaceTownWant& w : raceTownWants()) {
        INFO(std::string(w.faction));
        const Def* f = defs.find("Factions", w.faction);
        RACETOWN_REQUIRE(f != nullptr);
        CHECK(f->text("lineage") == w.lineage);
        CHECK(defs.find("Lineages", w.lineage) != nullptr);
        CHECK(defs.find("Customs", w.faction) != nullptr);
        CHECK(townStyleOf(defs, w.faction) == w.faction);
        CHECK_FALSE(f->flag("permanentEnemy"));
        CHECK(f->numberAt("startingGoodwill", 0, 0.0) <= 0.0);
        CHECK(f->has("goals"));
        CHECK(f->count("homes.names") >= static_cast<size_t>(f->numberAt("homes.count", 1, 99.0)));
        CHECK(troopLineage(defs, w.faction, nullptr) == w.lineage);
    }
    CHECK(troopLineage(defs, "FreeHold", nullptr).empty());
}

TEST_CASE("race towns: on every world each people has one town of about 60 buildings near enough to visit, and outposts") {
    for (const uint64_t seed : {uint64_t{42}, uint64_t{7}, uint64_t{0}}) {  // 0: the home world, which has a start everybody knows
        SimSettings s;
        s.seed = seed != 0 ? seed : 42;
        s.mapSize = 64;
        s.scenario = "Crashlanded";
        s.world.enabled = true;
        if (seed == 0) {
            s.world.generator = World::kHomeGenerator;
        }
        const Sim colony(s, raceTownDefs());
        RACETOWN_REQUIRE(colony.world() != nullptr);
        const World& world = *colony.world();
        std::set<std::string> names;
        std::set<int> tiles;
        std::map<std::string, std::vector<int>> places;
        for (size_t i = 0; i < world.settlements().size(); ++i) {
            const WorldSettlement& t = world.settlements()[i];
            CHECK(names.insert(t.name).second);
            CHECK(tiles.insert(t.tile).second);
            places[t.faction].push_back(static_cast<int>(i));
        }
        for (const RaceTownWant& w : raceTownWants()) {
            INFO(seed, " ", std::string(w.faction));
            const std::vector<int>& own = places[w.faction];
            CHECK(own.size() >= 3);
            CHECK(own.size() <= 4);
            RACETOWN_REQUIRE(!own.empty());
            const int tile = world.settlements()[static_cast<size_t>(own[0])].tile;
            CHECK((world.homeTile() >= 0) == (seed == 0));
            const int across = std::abs(tile % world.width() - world.homeTile() % world.width());
            CHECK((seed != 0 || std::min(across, world.width() - across) <= 40));
            CHECK((seed != 0 || std::abs(tile / world.width() - world.homeTile() / world.width()) <= 40));
            CHECK(world.tile(tile).road != RoadKind::None);  // roads lead there
        }
    }
}

TEST_CASE("race towns: they stand on the map in their own walls round their own landmark, and are lived in by their race") {
    for (const RaceTownWant& w : raceTownWants()) {
        INFO(std::string(w.faction));
        Sim sim(raceTownSettings(176), raceTownDefs());
        const TownPlan plan = planTown(*raceTownDefs(), w.faction, 0, 5);
        uint32_t id = 0;
        std::string error;
        const bool stands = sim.stampTown(plan.layout, w.faction, CellPos{20, 20, 0}, 5, id, error);
        INFO(error);
        RACETOWN_REQUIRE(stands);
        std::map<std::string, int> count;
        for (const auto [e, thing, owned] : sim.things().registry().view<const Thing, const TownOwned>().each()) {
            (void)e;
            (void)owned;
            ++count[sim.defs().get(thing.def).defName()];
        }
        CHECK(count[w.wall] > 50);  // two houses or more; the others are of other stuff
        CHECK(count[w.rampart] > 100);
        CHECK(count[w.middle] >= 1);
        const Town& town = *sim.towns()->town(id);
        const std::vector<SiteDressPiece> pieces = dressTown(sim, town);
        CHECK(std::count_if(pieces.begin(), pieces.end(), [&w](const SiteDressPiece& p) { return p.mesh.rfind(w.prefix, 0) == 0; }) > 40);
        int people = 0, wrong = 0;
        for (const TownResident& r : town.residents) {
            const PawnLooks* looks = sim.looksOf(static_cast<Entity>(r.pawn));
            RACETOWN_REQUIRE(looks != nullptr);
            ++people;
            wrong += looks->lineage == w.lineage ? 0 : 1;
        }
        CHECK(people >= 10);
        CHECK(wrong == 0);
    }
}

TEST_CASE("race towns: the full town of each has 60 buildings") {
    const DefDatabase& defs = *raceTownDefs();
    for (const RaceTownWant& w : raceTownWants()) {
        INFO(std::string(w.faction));
        const TownPlan plan = planTown(defs, w.faction, townTiers(defs, w.faction) - 1, 3);
        std::string why;
        const bool sound = townPlanSound(defs, plan, why);
        INFO(why);
        CHECK(sound);
        CHECK(raceTownPresets(plan) >= 58);
        CHECK(raceTownPresets(plan) <= 64);
    }
}

TEST_CASE("race towns: raiders and caravans of a people are of its race") {
    for (const RaceTownWant& w : raceTownWants()) {
        INFO(std::string(w.faction));
        SimSettings s = raceTownSettings(96);
        s.scenario = "Crashlanded";
        Sim sim(s, raceTownDefs());
        std::string error;
        uint32_t id = 0;
        sim.trade().adjustGoodwill(w.faction, 100.0f, error);  // whatever the seed rolled: on good terms today
        sim.trade().adjustGoodwill(w.faction, 100.0f, error);
        const bool came = sim.trade().startVisit(w.faction, VisitKind::Caravan, "", 0, id, error);
        INFO(error);
        CHECK(came);
        const Visit* visit = sim.trade().find(id);
        RACETOWN_REQUIRE(visit != nullptr);
        for (const Entity member : visit->members) {
            if (const PawnLooks* looks = sim.looksOf(member)) {
                CHECK(looks->lineage == w.lineage);
            }
        }
        const bool raid = sim.raids().startRaid(w.faction, 500.0f, 0, RaidStrategy::Assault, -1.0f, error);
        INFO(error);
        CHECK(raid);
        int raiders = 0;
        for (const auto [pawn, raider] : sim.things().registry().view<const Raider>().each()) {
            (void)raider;
            const PawnLooks* looks = sim.looksOf(pawn);
            if (looks == nullptr) {
                continue;  // an animal they brought
            }
            ++raiders;
            CHECK(looks->lineage == w.lineage);
        }
        CHECK(raiders >= 2);
    }
}

TEST_CASE("race towns: a small race is small to hit, a tall one tall") {
    const DefDatabase& defs = *raceTownDefs();
    for (const char* race : {"Emberkin", "Delver", "Orcoid", "Drow", "CatStrain"}) {
        const Def* def = defs.find("Lineages", race);
        RACETOWN_REQUIRE(def != nullptr);
        for (const bool female : {false, true}) {
            INFO(std::string(race), " ", female);
            const float size = static_cast<float>(def->numberAt("visual.size", female ? 0 : 1, 1.0));
            PawnLooks person;
            std::string error;
            CHECK(generateLooks(defs, 77, female, "Baseline", person, error));
            const float human = person.height;
            CHECK(setLineage(defs, race, person, error));
            CHECK(person.height == doctest::Approx(human * size).epsilon(0.001));
            CHECK(setLineage(defs, "Baseline", person, error));  // and back
            CHECK(person.height == doctest::Approx(human).epsilon(0.001));
        }
    }
    CHECK(defs.find("Lineages", "Emberkin")->numberAt("visual.size", 1, 1.0) < 0.9);
    CHECK(defs.find("Lineages", "Delver")->numberAt("visual.size", 1, 1.0) < 0.9);
}
