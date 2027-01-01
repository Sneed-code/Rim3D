// Fast travel between places the character has been to, and caravans in real time (sneed 2026-12-23, docs/design/fast-travel.md).
#include "ColonySim/Areas.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/FastTravel.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Solids.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>
#include <variant>
#include <vector>

using namespace colony;

#define FT_REQUIRE(...)                                   \
    do {                                                  \
        const bool ftOk = static_cast<bool>(__VA_ARGS__); \
        CHECK(ftOk);                                      \
        if (!ftOk) {                                      \
            return;                                       \
        }                                                 \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> ftDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

SimSettings ftSettings() {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 64;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    return s;
}

Entity ftHero(const Sim& sim) {
    for (const auto [e, c] : sim.things().registry().view<const Colonist>().each()) {
        if (c.protagonist && sim.things().spawned(e)) {
            return e;
        }
    }
    return kNoEntity;
}

CellPos ftCell(const Sim& sim, Entity e) { return cellOf(sim.things().registry().get<Position>(e)); }

std::string ftWhy(const Sim& sim) {
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed) {
            return e.message;
        }
    }
    return std::string();
}

// How the test's character gets to a place the first time.
void ftGoByDev(Sim& sim, int tile) {
    GodModeCommand c;
    c.action = GodModeAction::Travel;
    c.recipe = std::to_string(tile);
    sim.submit(c);
    sim.step();
}

std::string ftTravel(Sim& sim, uint32_t point) {
    sim.submit(TravelToPointCommand{point});
    sim.step();
    return ftWhy(sim);
}

int ftSettlement(const Sim& sim, bool hostile) {
    for (const WorldSettlement& s : sim.world()->settlements()) {
        if (sim.trade().hostile(s.faction) == hostile && sim.defs().find("Factions", s.faction)->count("pawnKinds") > 0 &&
            sim.world()->canVisit(s.tile)) {
            return s.tile;
        }
    }
    return -1;
}

int ftEmptyTile(const Sim& sim) {
    const World& w = *sim.world();
    for (int d = 0; d < 8; ++d) {
        const int tile = w.neighbour(w.startTile(), d);
        if (tile >= 0 && w.canVisit(tile) && w.tile(tile).settlement == kNoSettlement) {
            return tile;
        }
    }
    return -1;
}

// The corner of a 6 by 6 square of open ground with nothing on it, x -1 if there is none.
CellPos ftOpenSquare(const Sim& sim) {
    CellPos corner{-1, -1, 0};
    for (int y = 4; y < 50 && corner.x < 0; ++y) {
        for (int x = 4; x < 50 && corner.x < 0; ++x) {
            bool open = true;
            for (int dy = 0; dy < 6 && open; ++dy) {
                for (int dx = 0; dx < 6 && open; ++dx) {
                    const CellPos c{x + dx, y + dy, 0};
                    open = sim.map().walkable(c) && sim.map().buildingAt(c) == kNoEntity && sim.things().itemsAt(c).empty();
                }
            }
            corner = open ? CellPos{x, y, 0} : corner;
        }
    }
    return corner;
}

}  // namespace

TEST_CASE("Fast travel: a visited town unlocks for good, the way home ends at the character's own bed") {
    Sim sim(ftSettings(), ftDefs());
    sim.stepMany(5);
    const Entity hero = ftHero(sim);
    FT_REQUIRE(hero != kNoEntity);
    const int town = ftSettlement(sim, false);
    FT_REQUIRE(town >= 0);
    CHECK(sim.fastTravel().points.empty());
    CHECK(ftTravel(sim, 1) == "you haven't been there");

    // A bed of its own in a walled corner of the map: it wakes the camera beside it, not behind the wall.
    const CellPos corner = ftOpenSquare(sim);
    FT_REQUIRE(corner.x >= 0);
    for (int i = 0; i < 6; ++i) {
        for (const CellPos c : {CellPos{corner.x + i, corner.y, 0}, CellPos{corner.x + i, corner.y + 5, 0}, CellPos{corner.x, corner.y + i, 0},
                                CellPos{corner.x + 5, corner.y + i, 0}}) {
            if (sim.map().buildingAt(c) == kNoEntity) {
                sim.things().spawn("Wall", c);
            }
        }
    }
    const Entity bed = sim.things().spawn("Bed", CellPos{corner.x + 1, corner.y + 1, 0});
    FT_REQUIRE(bed != kNoEntity);
    sim.submit(AssignBedCommand{bed, hero});
    sim.step();
    CHECK(ftWhy(sim) == "");
    FT_REQUIRE(sim.jobs().bedOf(hero) == bed);

    ftGoByDev(sim, town);
    FT_REQUIRE(sim.otherMap(town) != nullptr);
    bool told = false;
    for (int i = 0; i < 40; ++i) {
        sim.step();
        for (const Event& e : sim.events()) {
            told = told || (e.type == EventType::TravelPointFound && static_cast<int>(e.amount) == town);
        }
    }
    CHECK(told);
    FT_REQUIRE(sim.fastTravel().points.size() == 1);
    const TravelPoint point = sim.fastTravel().points.front();
    CHECK(point.kind == TravelPointKind::Town);
    CHECK(point.tile == town);
    CHECK(point.name == sim.placeName(town));

    // A save keeps it, and both games travel alike.
    SaveLoadResult loaded = loadSim(saveSim(sim), ftDefs());
    INFO(loaded.error);
    FT_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    for (Sim* game : {&sim, loaded.sim.get()}) {
        const int64_t before = game->time().seconds;
        CHECK(ftTravel(*game, kBasePoint) == "");
        CHECK(game->time().seconds - before <= 1);  // at once
        FT_REQUIRE(ftHero(*game) == hero);
        CHECK(game->controlledPawn() == hero);
        const CellPos at = ftCell(*game, hero);
        CHECK(at.x > corner.x);
        CHECK(at.x < corner.x + 5);
        CHECK(at.y > corner.y);
        CHECK(at.y < corner.y + 5);
        CHECK(game->map().buildingAt(at) == kNoEntity);
        CHECK(ftTravel(*game, kBasePoint) == "you are there already");

        // The dev travel's map goes; the town is unlocked all the same, and stays once fast travel went there.
        game->stepMany(DevOptions::kDropSteps + 2);
        CHECK(game->otherMap(town) == nullptr);
        CHECK(ftTravel(*game, point.id) == "");
        FT_REQUIRE(game->otherMap(town) != nullptr);
        FT_REQUIRE(ftHero(*game->otherMap(town)) != kNoEntity);
        CHECK(ftTravel(*game, kBasePoint) == "");
        game->stepMany(DevOptions::kDropSteps + 2);
        FT_REQUIRE(game->otherMap(town) != nullptr);

        // Everything in the town destroyed: one can still go there.
        Sim& there = *game->otherMap(town);
        std::vector<Entity> gone;
        for (const auto [e, thing] : there.things().registry().view<const Thing>().each()) {
            if (thing.category == ThingCategory::Building || thing.category == ThingCategory::Pawn) {
                gone.push_back(e);
            }
        }
        for (const Entity e : gone) {
            there.submit(DestroyThingCommand{e});
        }
        game->stepMany(3);
        CHECK(ftTravel(*game, point.id) == "");
        CHECK(ftHero(there) != kNoEntity);
        CHECK(game->fastTravel().points.size() == 1);
    }
    CHECK(loaded.sim->stateHash() == sim.stateHash());
}

TEST_CASE("Fast travel: with no bed one comes home to the middle of the Home area, on free ground") {
    Sim sim(ftSettings(), ftDefs());
    sim.stepMany(5);
    const Entity hero = ftHero(sim);
    const int wild = ftEmptyTile(sim);
    FT_REQUIRE(hero != kNoEntity);
    FT_REQUIRE(wild >= 0);
    // The colony's first walls, off to one side.
    int sumX = 0;
    int sumY = 0;
    int walls = 0;
    const CellPos corner = ftOpenSquare(sim);
    FT_REQUIRE(corner.x >= 0);
    for (int y = corner.y; y < corner.y + 4; ++y) {
        for (int x = corner.x; x < corner.x + 4; ++x) {
            if (sim.map().buildingAt(CellPos{x, y, 0}) == kNoEntity && sim.things().spawn("Wall", CellPos{x, y, 0}) != kNoEntity) {
                sumX += x;
                sumY += y;
                ++walls;
            }
        }
    }
    FT_REQUIRE(walls > 4);
    ftGoByDev(sim, wild);
    sim.stepMany(20);
    for (const TravelPoint& p : sim.fastTravel().points) {
        CHECK(p.kind == TravelPointKind::Site);  // bare land is no point, a place to explore on it is
    }
    CHECK(ftTravel(sim, kBasePoint) == "");
    FT_REQUIRE(ftHero(sim) == hero);
    const CellPos at = ftCell(sim, hero);
    CHECK(sim.map().walkable(at));
    CHECK(sim.map().buildingAt(at) == kNoEntity);
    CHECK(std::abs(at.x - sumX / walls) <= 14);
    CHECK(std::abs(at.y - sumY / walls) <= 14);
    CHECK(sim.controlledPawn() == hero);
}

TEST_CASE("Fast travel is refused in a fight and for a while after, and works again when it is over") {
    Sim sim(ftSettings(), ftDefs());
    sim.stepMany(5);
    const int town = ftSettlement(sim, false);
    FT_REQUIRE(town >= 0);
    ftGoByDev(sim, town);
    sim.stepMany(20);
    Sim* map = sim.otherMap(town);
    FT_REQUIRE(map != nullptr);
    FT_REQUIRE(!sim.fastTravel().points.empty());
    const Entity hero = ftHero(*map);
    FT_REQUIRE(hero != kNoEntity);
    CHECK(sim.fastTravelProblem(kBasePoint) == "");

    // Hurt a moment ago.
    DamagePawnCommand blow;
    blow.pawn = hero;
    blow.damageType = "Bullet";
    blow.amount = 3.0f;
    map->submit(blow);
    sim.step();
    CHECK(ftTravel(sim, kBasePoint) == "you were fighting a moment ago");
    CHECK(ftHero(*map) == hero);
    CHECK(map->controlledPawn() == hero);
    // The wound still bleeds, but that is no fight.
    sim.stepMany(static_cast<int>(sim.fastTravelRules().calmSeconds) * kStepsPerRealSecondAt1x + 1);
    CHECK(sim.fastTravelProblem(kBasePoint) == "");

    // An enemy raid walks in at home while the character is there.
    CHECK(ftTravel(sim, kBasePoint) == "");
    sim.submit(StartRaidCommand{"Pirate", 300.0f, 3});
    bool refused = false;
    for (int i = 0; i < 9000 && !refused; ++i) {
        sim.step();
        const std::string why = sim.fastTravelProblem(sim.fastTravel().points.front().id);
        refused = why == "enemies are close" || why == "someone is attacking you";
    }
    CHECK(refused);
}

TEST_CASE("Fast travel: a place to explore on a map is a point of its own") {
    Sim sim(ftSettings(), ftDefs());
    sim.stepMany(5);
    const int wild = ftEmptyTile(sim);
    FT_REQUIRE(wild >= 0);
    SiteAsk ask;
    ask.key = "test:point";
    ask.kind = "HiddenLab";
    ask.tile = wild;
    ask.guards = "None";
    std::string error;
    const bool asked = sim.askSite(ask, error);
    INFO(error);
    FT_REQUIRE(asked);
    ftGoByDev(sim, wild);
    Sim* map = sim.otherMap(wild);
    FT_REQUIRE(map != nullptr);
    const bool built = !map->sites().sites().empty();
    FT_REQUIRE(built);
    const Site& site = map->sites().sites().front();
    // Into its deepest room, as if it had walked.
    const Entity hero = ftHero(*map);
    Position& pos = map->things().registry().get<Position>(hero);
    pos.x = static_cast<float>(site.deep.x) + 0.5f;
    pos.y = static_cast<float>(site.deep.y) + 0.5f;
    sim.stepMany(90);
    const auto& points = sim.fastTravel().points;
    const auto found = std::find_if(points.begin(), points.end(), [](const TravelPoint& p) { return p.kind == TravelPointKind::Site; });
    FT_REQUIRE(found != points.end());
    CHECK(found->tile == wild);
    CHECK(found->cell == site.entrance);
    CHECK(found->name == "hidden laboratory");
}

TEST_CASE("Fast travel: every district of the city has its landmarks, each with clear ground before it") {
    const CityRules rules = CityRules::read(*ftDefs());
    std::vector<std::string> scenes{rules.scene};
    for (const CityRules::District& d : rules.districts) {
        scenes.push_back(d.scene);
    }
    const Def* def = ftDefs()->find("Rules", "CityLandmarks");
    FT_REQUIRE(def != nullptr);
    size_t asked = 0;
    for (const std::string& scene : scenes) {
        INFO(scene);
        MapSettings settings;
        settings.width = rules.mapSize;
        settings.height = rules.mapSize;
        settings.flat = true;
        Map map(settings);
        CityGround city;
        std::string error;
        const bool stamped = stampCity(*ftDefs(), map, city, error, scene);
        INFO(error);
        FT_REQUIRE(stamped);
        size_t here = 0;
        for (size_t i = 0; i < def->count("landmarks"); ++i) {
            here += def->text(("landmarks." + std::to_string(i) + ".scene").c_str()) == scene ? 1 : 0;
        }
        asked += here;
        CHECK(here > 0);
        CHECK(city.landmarks.size() == here);
        for (const CityLandmark& mark : city.landmarks) {
            INFO(mark.name);
            const float off = mark.distance(static_cast<float>(mark.cell.x) + 0.5f, static_cast<float>(mark.cell.y) + 0.5f);
            MESSAGE(scene << ": " << mark.name << " at " << mark.cell.x << "," << mark.cell.y << ", " << off << " m from its ground");
            CHECK(off < 20.0f);  // near enough to see what one came to
            CHECK(map.regions().canReach(city.arrival, mark.cell));
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const CellPos c{mark.cell.x + dx, mark.cell.y + dy, 0};
                    CHECK(map.walkable(c));
                    CHECK(map.solids().cellState(c) == SolidCell::Clear);
                }
            }
        }
    }
    CHECK(asked == def->count("landmarks"));
}

TEST_CASE("Fast travel: Thalassa's station opens only once the character has got there, and one arrives before it") {
    Sim sim(ftSettings(), ftDefs());
    sim.stepMany(5);
    const Entity hero = ftHero(sim);
    const int tile = cityTile(*sim.world(), sim.defs());
    FT_REQUIRE(hero != kNoEntity);
    FT_REQUIRE(tile >= 0);
    ftGoByDev(sim, tile);
    Sim* map = sim.otherMap(tile);
    FT_REQUIRE(map != nullptr);
    FT_REQUIRE(map->city() != nullptr);
    sim.stepMany(20);
    const auto station = [&](const Sim& game) {
        const auto& all = game.fastTravel().points;
        const auto at = std::find_if(all.begin(), all.end(), [](const TravelPoint& p) { return p.key == "station"; });
        return at == all.end() ? 0u : at->id;
    };
    for (const TravelPoint& p : sim.fastTravel().points) {
        CHECK(p.kind == TravelPointKind::Landmark);  // the city as a whole is no point
    }
    CHECK(station(sim) == 0);
    const auto& marks = map->city()->landmarks;
    const auto mark = std::find_if(marks.begin(), marks.end(), [](const CityLandmark& m) { return m.id == "station"; });
    FT_REQUIRE(mark != marks.end());
    // On foot to its side wall.
    const Entity there = ftHero(*map);
    FT_REQUIRE(there != kNoEntity);
    Position& pos = map->things().registry().get<Position>(there);
    pos.x = static_cast<float>(mark->cell.x) + 8.5f;
    pos.y = static_cast<float>(mark->cell.y) + 0.5f;
    sim.stepMany(20);
    const uint32_t id = station(sim);
    FT_REQUIRE(id != 0);
    CHECK(sim.fastTravel().points.back().name == "Thalassa Station");
    sim.stepMany(200);  // only once
    CHECK(std::count_if(sim.fastTravel().points.begin(), sim.fastTravel().points.end(), [](const TravelPoint& p) { return p.key == "station"; }) == 1);
    CHECK(ftTravel(sim, kBasePoint) == "");
    FT_REQUIRE(ftHero(sim) == hero);

    SaveLoadResult loaded = loadSim(saveSim(sim), ftDefs());
    INFO(loaded.error);
    FT_REQUIRE(loaded.sim != nullptr);
    FT_REQUIRE(station(*loaded.sim) == id);
    CHECK(ftTravel(*loaded.sim, id) == "");
    Sim* city = loaded.sim->otherMap(tile);
    FT_REQUIRE(city != nullptr);
    const Entity back = ftHero(*city);
    FT_REQUIRE(back != kNoEntity);
    const CellPos at = ftCell(*city, back);
    CHECK(std::abs(at.x - mark->cell.x) <= 1);
    CHECK(std::abs(at.y - mark->cell.y) <= 1);
    CHECK(city->controlledPawn() == back);
}

TEST_CASE("Fast travel: the command in replays") {
    const std::string text = commandToText(TravelToPointCommand{7});
    Command back;
    std::string error;
    const bool read = commandFromText(text, back, error);
    INFO(error);
    CHECK(read);
    const TravelToPointCommand* travel = std::get_if<TravelToPointCommand>(&back);
    FT_REQUIRE(travel != nullptr);
    CHECK(travel->point == 7);
}

TEST_CASE("Caravans go in real time: a kilometre at walking pace, as fast with a long day, and by the tile's width") {
    // On easy ground, fully loaded, a 1 km tile is walked at about a person's own pace.
    const CaravanRules rules = CaravanRules::read(*ftDefs());
    CHECK(rules.tileScale == doctest::Approx(1.0));
    const double realSeconds = rimWorldTicksToSeconds(rules.ticksPerTile) * rules.tileScale / kStepsPerRealSecondAt1x;
    CHECK(1000.0 / realSeconds > 4.0);
    CHECK(1000.0 / realSeconds < 5.5);

    // The same trip in steps (real time) with the shortest and the longest day.
    std::vector<int64_t> took;
    for (const int minutes : {kBaseDayMinutes, kMaxDayMinutes}) {
        SimSettings s = ftSettings();
        s.dayMinutes = minutes;
        s.startSecond = 8 * kSecondsPerHour;  // in the morning, so no camp for the night comes in between
        Sim sim(s, ftDefs());
        sim.stepMany(5);
        const int tile = ftEmptyTile(sim);
        FT_REQUIRE(tile >= 0);
        CaravanCommand form;
        form.action = "Form";
        form.tile = tile;
        for (const auto [e, c] : sim.things().registry().view<const Colonist>().each()) {
            if (!c.protagonist && form.pawns.empty()) {
                form.pawns.push_back(e);
            }
        }
        sim.submit(form);
        int64_t left = -1;
        int64_t there = -1;
        double planned = 0.0;
        for (int i = 0; i < 200000 && there < 0; ++i) {
            sim.step();
            for (const Event& e : sim.events()) {
                if (e.type == EventType::CaravanDeparted) {
                    left = sim.time().steps;
                    const Caravan& c = sim.caravans().caravans().front();
                    planned = sim.caravans().travelSeconds(c.tile, tile, sim.caravans().speedFactor(c));
                }
                there = e.type == EventType::CaravanArrived ? sim.time().steps : there;
            }
        }
        FT_REQUIRE(left >= 0);
        FT_REQUIRE(there >= 0);
        took.push_back(there - left);
        // The time shown to the player is the time it takes.
        CHECK(static_cast<double>(there - left) == doctest::Approx(planned * minutes / kBaseDayMinutes).epsilon(0.02));
    }
    CHECK(static_cast<double>(took[1]) == doctest::Approx(static_cast<double>(took[0])).epsilon(0.02));
}
