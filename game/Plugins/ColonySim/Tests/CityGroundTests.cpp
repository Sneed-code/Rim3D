// The big city as ground one can walk on (docs/design/city-district-rules.md "On a tile's map", CityGround.h).
#include "ColonySim/CityGround.h"
#include "ColonySim/CityLife.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Solids.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <chrono>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define CITY_NEED(...)                                     \
    do {                                                   \
        const bool cityOk = static_cast<bool>(__VA_ARGS__); \
        CHECK(cityOk);                                     \
        if (!cityOk) {                                     \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> cityDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

SimSettings cityColony(uint64_t seed) {
    SimSettings s;
    s.seed = seed;
    s.mapSize = 64;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    return s;
}

void cityOrder(Sim& sim, GodModeAction action, const std::string& tile = std::string()) {
    GodModeCommand c;
    c.action = action;
    c.recipe = tile;
    sim.submit(c);
    sim.step();
}

Entity cityHero(const Sim& map) {
    for (const auto [e, colonist, pos] : map.things().registry().view<const Colonist, const Position>().each()) {
        (void)pos;
        if (colonist.protagonist) {
            return e;
        }
    }
    return kNoEntity;
}

const Visit* cityPeople(const Sim& map) {
    for (const Visit& v : map.trade().state().visits) {
        if (v.kind == VisitKind::Settlement) {
            return &v;
        }
    }
    return nullptr;
}

const std::vector<std::string>& cityScenes() {
    static const std::vector<std::string> scenes = [] {
        const CityRules rules = CityRules::read(*cityDefs());
        std::vector<std::string> all{rules.scene};
        for (const CityRules::District& d : rules.districts) {
            all.push_back(d.scene);
        }
        return all;
    }();
    return scenes;
}

// The races of those who live on a city map, by Lineages defName.
std::map<std::string, int> cityRacesSeen(const Sim& map) {
    std::map<std::string, int> seen;
    for (const Visit& v : map.trade().state().visits) {
        for (const Entity m : v.members) {
            if (v.kind == VisitKind::Settlement) {
                ++seen[map.things().registry().get<PawnLooks>(m).lineage];
            }
        }
    }
    return seen;
}

}  // namespace

TEST_CASE("the city is mostly human, each district in its own measure, and every other race lives somewhere in it") {
    const CityRules rules = CityRules::read(*cityDefs());
    std::map<std::string, double> humans;
    std::map<std::string, int> others;
    double mean = 0.0;
    for (const std::string& scene : cityScenes()) {
        CAPTURE(scene);
        const CityRules::Races races = cityRaces(*cityDefs(), scene);
        int plain = 0;
        constexpr int kDrawn = 20000;
        for (int i = 0; i < kDrawn; ++i) {
            const std::string& race = cityRace(races, splitMix64(static_cast<uint64_t>(i)));
            plain += race == "Baseline" ? 1 : 0;
            others[race] += race == "Baseline" ? 0 : 1;
        }
        humans[scene] = static_cast<double>(plain) / kDrawn;
        CHECK(humans[scene] == doctest::Approx(races.human).epsilon(0.03));
        CHECK(humans[scene] > 0.6);
        mean += humans[scene] / static_cast<double>(cityScenes().size());
    }
    MESSAGE(mean * 100.0 << " % of the whole city are human");
    CHECK(mean > 0.75);
    CHECK(mean < 0.8);
    CHECK(humans["docks"] < mean);
    CHECK(humans["palatine"] > mean + 0.1);
    for (const DefId id : cityDefs()->idsOfKind("Lineages")) {
        const std::string& race = cityDefs()->get(id).defName();
        CAPTURE(race);
        CHECK((race == "Baseline" || others[race] > 0));
    }
}

TEST_CASE("a race made later lives in the city by itself, and a weight of 0 keeps one out") {
    DefDatabase defs;
    std::vector<std::string> errors;
    const std::string lineages = R"([{"defName": "Baseline"}, {"defName": "Drow"}, {"defName": "Brandnew"}, {"defName": "Recluse"}])";
    const std::string rules = R"([{"defName": "CityRules", "scene": "a", "races": {"human": 0.5, "weights": {"Recluse": 0}, "moreByDistrict": {"b": {"Drow": 3}}}}])";
    CITY_NEED(DefDatabase::build({{"Lineages", "l", lineages}, {"Rules", "r", rules}}, "", defs, errors));
    const CityRules::Races a = cityRaces(defs, "a");
    CITY_NEED(a.others.size() == 2);
    CHECK(a.others[1].lineage == "Brandnew");
    CHECK(a.others[1].weight == doctest::Approx(1.0));
    CHECK(cityRaces(defs, "b").others[0].weight == doctest::Approx(3.0));
    DefDatabase none;
    CHECK(cityRace(cityRaces(none, "a"), 7) == "Baseline");  // without the rule everybody is human
}

TEST_CASE("every world has one town that is the big city, on the coast, and no enemy's") {
    for (const uint64_t seed : {1u, 42u, 77u, 1234u}) {
        const World world = World::generate(*cityDefs(), seed);
        const int tile = cityTile(world, *cityDefs());
        CITY_NEED(tile >= 0);
        CHECK(world.canVisit(tile));
        const WorldSettlement& town = world.settlements()[static_cast<size_t>(world.tile(tile).settlement)];
        CHECK_FALSE(cityDefs()->find("Factions", town.faction)->flag("permanentEnemy"));
        bool coast = false;
        for (int dir = 0; dir < 8; ++dir) {
            const int n = world.neighbour(tile, dir);
            coast = coast || (n >= 0 && world.tile(n).water);
        }
        CHECK(coast);
        MESSAGE("seed " << seed << ": " << town.faction << ", " << world.biomeName(world.tile(tile)));
    }
    CHECK(cityTile(World::generate(*cityDefs(), 42), DefDatabase()) == -1);
}

TEST_CASE("the district becomes ground to walk on: open square, solid buildings, places for people") {
    MapSettings settings;
    const int side = CityRules::read(*cityDefs()).mapSize;
    settings.width = side;
    settings.height = side;
    settings.flat = true;
    Map map(settings);
    CityGround city;
    std::string error;
    const auto start = std::chrono::steady_clock::now();
    CITY_NEED(stampCity(*cityDefs(), map, city, error));
    MESSAGE("stamped in " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() << " ms, " << city.shapes << " shapes, "
                          << city.blockedCells << " cells blocked, " << city.places.size() << " places");
    CHECK(city.shapes > 1000);
    CHECK(city.blockedCells > side * side / 5);
    CHECK(city.blockedCells < side * side * 4 / 5);

    // The way in: 45 m straight on over the square from where one arrives.
    Regions& regions = map.regions();
    const float a = city.arrivalYaw * 3.14159265f / 180.0f;
    const CellPos far{city.arrival.x + static_cast<int>(std::lround(45.0f * std::cos(a))), city.arrival.y + static_cast<int>(std::lround(45.0f * std::sin(a))), 0};
    CHECK(regions.canReach(city.arrival, far));

    // Nobody's place is in a wall, and there are plenty near the square.
    int near = 0;
    std::map<std::string, int> actions;
    for (const CrowdPlace& p : city.places) {
        CHECK(map.walkable(p.cell));
        CHECK(regions.canReach(city.arrival, p.cell));
        near += std::hypot(p.cell.x - city.arrival.x, p.cell.y - city.arrival.y) < 80.0 ? 1 : 0;
        ++actions[p.action];
    }
    CHECK(near > 100);
    CHECK(actions["walk"] > 0);

    // All open ground hangs together: nobody can land in a courtyard with no way out.
    int open = 0;
    int reached = 0;
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            const CellPos c{x, y, 0};
            if (map.walkable(c)) {
                ++open;
                reached += regions.canReach(city.arrival, c) ? 1 : 0;
            }
        }
    }
    MESSAGE(reached << " of " << open << " open cells can be reached, " << near << " places near the square");
    CHECK(reached == open);
    CHECK(open > side * side / 2);

    // The slave market: a dealer, four guards and ten stalls, each on ground of its own that one can walk to.
    CITY_NEED(city.arena.present());  // the stadium's bouts (docs/design/arena.md)
    CHECK(city.arena.waiting.size() == 4);
    CHECK(regions.canReach(city.arrival, city.arena.centre));
    CITY_NEED(city.hasMarket);
    CHECK(city.market.guards.size() == 4);
    CHECK(city.market.stalls.size() == 10);
    CHECK(regions.canReach(city.arrival, city.market.dealer));
    CHECK(std::hypot(city.market.dealer.x - city.arrival.x, city.market.dealer.y - city.arrival.y) < 150.0);
    for (const std::vector<CellPos>* spots : {&city.market.guards, &city.market.stalls}) {
        for (const CellPos& c : *spots) {
            CHECK(map.walkable(c));
            CHECK(regions.canReach(city.market.dealer, c));
            CHECK(std::hypot(c.x - city.market.dealer.x, c.y - city.market.dealer.y) < 20.0);
        }
    }

    // The same again, cell for cell.
    Map twin(settings);
    CityGround second;
    CITY_NEED(stampCity(*cityDefs(), twin, second, error));
    int different = 0;
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            const CellPos c{x, y, 0};
            different += map.walkable(c) != twin.walkable(c) || map.solids().cellState(c) != twin.solids().cellState(c) ? 1 : 0;
        }
    }
    CHECK(different == 0);
}

TEST_CASE("developer travel to Thalassa lands on the square, among its people, and it stays after a save") {
    Sim colony(cityColony(42), cityDefs());
    CITY_NEED(colony.world() != nullptr);
    const int tile = cityTile(*colony.world(), *cityDefs());
    CITY_NEED(tile >= 0);
    CHECK(colony.placeName(tile) == "Thalassa");
    cityOrder(colony, GodModeAction::SafeOn);
    cityOrder(colony, GodModeAction::PeaceOn);
    cityOrder(colony, GodModeAction::Travel, std::to_string(tile));
    Sim* map = colony.otherMap(tile);
    CITY_NEED(map != nullptr);
    CITY_NEED(map->city() != nullptr);
    CHECK(map->map().width() == CityRules::read(*cityDefs()).mapSize);
    CHECK(map->plants().count() == 0);
    const Entity hero = cityHero(*map);
    CITY_NEED(hero != kNoEntity);
    const CellPos at = cellOf(map->things().registry().get<Position>(hero));
    CHECK(std::hypot(at.x - map->city()->arrival.x, at.y - map->city()->arrival.y) < 8.0);
    const Visit* people = cityPeople(*map);
    CITY_NEED(people != nullptr);
    CHECK(people->phase == VisitPhase::Staying);
    const size_t everybody = 60 + static_cast<size_t>(map->cityLife().rules().workers);  // in the streets, and in the open rooms
    CHECK(people->members.size() == everybody);
    // Mostly humans, and others among them: in the streets and rooms, at the market, in the garrison.
    const std::map<std::string, int> races = cityRacesSeen(*map);
    int residents = 0;
    for (const auto& [race, n] : races) {
        (void)race;
        residents += n;
    }
    const double human = static_cast<double>(races.count("Baseline") > 0 ? races.at("Baseline") : 0) / residents;
    MESSAGE(human * 100.0 << " % of " << residents << " people here are human, with " << races.size() - 1 << " other races");
    CHECK(human > 0.6);
    CHECK(human < 0.88);
    CHECK(races.size() >= 6);

    // The slave market is open: ten people in their stalls, a dealer who sells them to the colony on this map.
    const uint32_t market = map->trade().marketVisit();
    CITY_NEED(market != 0);
    const Visit* stalls = map->trade().find(market);
    CITY_NEED(stalls != nullptr);
    CHECK(stalls->trader != kNoEntity);
    CHECK(map->trade().peopleForSale(*stalls).size() == 10);
    CHECK(stalls->members.size() == 15);
    const Entity bought = map->trade().peopleForSale(*stalls).front();
    map->things().spawn("Silver", at, 500);
    for (int i = 1; i < 20; ++i) {
        map->things().spawn("Silver", CellPos{at.x + i % 5, at.y + i / 5, 0}, 500);
    }
    colony.submit(TradePersonCommand{market, hero, bought, true, tile});
    colony.step();
    CHECK(map->prisoners().isSlave(bought));
    CHECK(map->trade().peopleForSale(*map->trade().find(market)).size() == 9);
    people = cityPeople(*map);

    // An hour of town life: they walk about, nobody ends up inside a wall, nobody is lost.
    std::map<Entity, CellPos> before;
    for (const Entity m : people->members) {
        before[m] = cellOf(map->things().registry().get<Position>(m));
    }
    const auto start = std::chrono::steady_clock::now();
    double worst = 0.0;
    for (int i = 0; i < 3600; ++i) {
        const auto one = std::chrono::steady_clock::now();
        colony.step();
        worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - one).count());
    }
    MESSAGE("3600 steps in " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() << " ms, worst " << worst << " ms");
    people = cityPeople(*map);
    CITY_NEED(people != nullptr);
    const size_t keepers = std::min(map->city()->stalls.size(), static_cast<size_t>(map->cityLife().rules().keepers));  // of other races' stalls
    CHECK(people->members.size() == everybody + keepers);
    int moved = 0;
    int inside = 0;
    for (const Entity m : people->members) {
        const CellPos c = cellOf(map->things().registry().get<Position>(m));
        moved += c.x != before[m].x || c.y != before[m].y ? 1 : 0;
        inside += map->map().walkable(c) ? 0 : 1;
    }
    MESSAGE(moved << " of the town are somewhere else, " << inside << " inside a wall");
    CHECK(moved > 40);
    CHECK(inside == 0);

    // The colonist climbs from the square to the highest place in town: the terrace on top of the stadium's stands.
    CellPos high = at;
    for (int y = 0; y < map->map().height(); ++y) {
        for (int x = 0; x < map->map().width(); ++x) {
            const CellPos c{x, y, 0};
            if (map->map().walkable(c) && map->regions().canReach(at, c) &&
                map->map().heightAt(x + 0.5f, y + 0.5f, 0) > map->map().heightAt(high.x + 0.5f, high.y + 0.5f, 0) + 0.01f) {
                high = c;
            }
        }
    }
    // The player steers it by hand after such a trip; let go of it, it walks by itself.
    colony.submit(MapCommand{tile, commandToText(ControlPawnCommand{kNoEntity})});
    colony.submit(MapCommand{tile, commandToText(DraftCommand{hero})});
    colony.stepMany(2);
    colony.submit(MapCommand{tile, commandToText(MoveOrderCommand{hero, high})});
    colony.stepMany(2);
    int climb = 0;
    CellPos now = at;
    for (; climb < 6000 && std::abs(now.x - high.x) + std::abs(now.y - high.y) > 1; ++climb) {
        colony.step();
        now = cellOf(map->things().registry().get<Position>(hero));
    }
    const float up = map->map().heightAt(now.x + 0.5f, now.y + 0.5f, 0) - map->map().groundHeight(at);
    MESSAGE("the climb took " << climb << " at " << now.x << "," << now.y << " s and ended " << up << " m up");
    CHECK(up > 9.5f);

    // Saved and loaded, the town stands as it stood.
    const SaveLoadResult loaded = loadSim(saveSim(colony), cityDefs());
    INFO(loaded.error);
    CITY_NEED(loaded.sim != nullptr);
    const Sim* again = loaded.sim->otherMap(tile);
    CITY_NEED(again != nullptr);
    CITY_NEED(again->city() != nullptr);
    CHECK(again->city()->blockedCells == map->city()->blockedCells);
    CHECK(again->stateHash() == map->stateHash());
    for (int i = 0; i < 600; ++i) {
        colony.step();
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == colony.stateHash());
}
