// The great temple (docs/design/great-temple.md): a place drawn from the world's seed on a map of its own, with gates, seals, traps,
// guards who wait behind the gates, a guardian, and the white room at the end (TempleGen.h, ShipDeck.h, DrawnPlaces.cpp, Sites.h).
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Save.h"
#include "ColonySim/ShipDeck.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SiteGen.h"
#include "ColonySim/Sites.h"
#include "ColonySim/TempleGen.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony;

#define TEMPLE_NEED(...)                                      \
    do {                                                      \
        const bool templeOk = static_cast<bool>(__VA_ARGS__); \
        CHECK(templeOk);                                      \
        if (!templeOk) {                                      \
            return;                                           \
        }                                                     \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> templeDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

SimSettings templeColony(uint64_t seed) {
    SimSettings s;
    s.seed = seed;
    s.mapSize = 64;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    return s;
}

void templeOrder(Sim& sim, GodModeAction action, const std::string& tile = std::string()) {
    GodModeCommand c;
    c.action = action;
    c.recipe = tile;
    sim.submit(c);
    sim.step();
}

Entity templeHero(const Sim& map) {
    for (const auto [e, colonist, pos] : map.things().registry().view<const Colonist, const Position>().each()) {
        (void)pos;
        if (colonist.protagonist) {
            return e;
        }
    }
    return kNoEntity;
}

Site* templePart(Sim& map, const std::string& kind) {
    for (Site& s : map.sites().sitesForQuests()) {
        if (s.kind == kind) {
            return &s;
        }
    }
    return nullptr;
}

SiteUse* templeUse(Sim& map, const std::string& id) {
    for (Site& s : map.sites().sitesForQuests()) {
        for (SiteUse& u : s.uses) {
            if (u.id == id) {
                return &u;
            }
        }
    }
    return nullptr;
}

int templeStanding(const Sim& map, const Site& site) {
    int n = 0;
    for (const SiteGuard& g : site.guardList) {
        n += g.pawn != kNoEntity && map.things().registry().valid(g.pawn) ? 1 : 0;
    }
    return n;
}

void templePut(Sim& map, Entity pawn, CellPos c) {
    Position& at = map.things().registry().get<Position>(pawn);
    at.x = static_cast<float>(c.x) + 0.5f;
    at.y = static_cast<float>(c.y) + 0.5f;
}

void templeRun(Sim& colony, int steps) {
    for (int i = 0; i < steps; ++i) {
        colony.step();
    }
}

// Carries the main pawn before a thing and has it used, as the player's own hand would.
bool templeTouch(Sim& colony, Sim& map, const std::string& id) {
    const Entity hero = templeHero(map);
    SiteUse* use = templeUse(map, id);
    if (hero == kNoEntity || use == nullptr || !map.things().spawned(use->entity)) {
        return false;
    }
    const CellRect r = map.things().registry().get<Footprint>(use->entity).rect();
    static constexpr int kX[4] = {0, 1, 0, -1};
    static constexpr int kY[4] = {1, 0, -1, 0};
    const int d = static_cast<int>(use->rot);
    templePut(map, hero, CellPos{r.minX + r.sizeX / 2 + kX[d] * (r.sizeX / 2 + 1), r.minY + r.sizeY / 2 + kY[d] * (r.sizeY / 2 + 1), 0});
    if (!map.map().walkable(cellOf(map.things().registry().get<Position>(hero)))) {
        return false;
    }
    std::string error;
    const bool done = map.sites().use(hero, use->entity, error);
    INFO(error);
    CHECK(done);
    templeRun(colony, 10);
    return done;
}

}  // namespace

TEST_CASE("great temple: a different one for every seed, and every one can be finished") {
    std::set<std::string> seen;
    for (uint64_t seed = 1; seed <= 60; ++seed) {
        const std::string text = templePlanText(seed);
        std::string why;
        const bool sound = templePlanSound(text, why);
        INFO("seed " << seed << ": " << why);
        CHECK(sound);
        seen.insert(text);
    }
    CHECK(seen.size() == 60);
    CHECK(templePlanText(7) == templePlanText(7));
}

TEST_CASE("great temple: the plan becomes ground one can walk on, down to the tombs and up again") {
    for (const uint64_t seed : {1u, 2u, 3u, 11u, 42u, 77u}) {
        MapSettings settings;
        settings.width = shipDeckMapSize(*templeDefs(), kTempleDeck);
        settings.height = settings.width;
        settings.flat = true;
        TEMPLE_NEED(settings.width == kTempleMapSize);
        Map map(settings);
        ShipDeck deck;
        std::string error;
        const bool stamped = stampShipDeck(*templeDefs(), map, deck, error, kTempleDeck, seed);
        INFO("seed " << seed << ": " << error);
        TEMPLE_NEED(stamped);
        CHECK(deck.gates.size() == 4);
        CHECK(deck.uses.size() == 6);
        CHECK(deck.traps.size() >= 3);
        for (int tier = 0; tier < 5; ++tier) {
            CHECK_FALSE(shipDeckSite(deck, map, tier).rooms.empty());
        }
        for (const ShipDeckRoom& r : deck.rooms) {
            bool reached = false;
            for (int y = r.rect.minY; y < r.rect.minY + r.rect.sizeY && !reached; ++y) {
                for (int x = r.rect.minX; x < r.rect.minX + r.rect.sizeX && !reached; ++x) {
                    reached = map.walkable(CellPos{x, y, 0}) && map.regions().canReach(deck.arrival, CellPos{x, y, 0});
                }
            }
            INFO(r.name);
            CHECK(reached);
        }
        // The hall lies level, the last guardian's hall ten metres down, the white room twelve.
        const auto depth = [&](const char* role) {
            for (const ShipDeckRoom& r : deck.rooms) {
                if (r.role == role) {
                    return map.groundHeight(CellPos{r.rect.minX + r.rect.sizeX / 2, r.rect.minY + r.rect.sizeY / 2, 0});
                }
            }
            return 1.0f;
        };
        CHECK(depth("hall") == doctest::Approx(0.0f));
        CHECK(depth("guardian") == doctest::Approx(-10.0f));
        CHECK(depth("white") == doctest::Approx(-12.0f));
    }
}

TEST_CASE("great temple: seals, gates, guards who wait behind them, the guardian, the white room and the way back") {
    Sim colony(templeColony(42), templeDefs());
    TEMPLE_NEED(colony.world() != nullptr);
    const int tile = templeDeckTile(*colony.world(), *templeDefs());
    TEMPLE_NEED(tile >= 0);
    CHECK(tile != shipDeckTile(*colony.world(), *templeDefs()));
    CHECK(tile != starshipDeckTile(*colony.world(), *templeDefs()));
    templeOrder(colony, GodModeAction::SafeOn);
    templeOrder(colony, GodModeAction::PeaceOn);
    templeOrder(colony, GodModeAction::Travel, std::to_string(tile));
    Sim* map = colony.otherMap(tile);
    TEMPLE_NEED(map != nullptr);
    TEMPLE_NEED(map->shipDeck() != nullptr);
    CHECK(colony.placeName(tile) == "the great temple");
    TEMPLE_NEED(map->sites().sites().size() == 5);
    const Entity hero = templeHero(*map);
    TEMPLE_NEED(hero != kNoEntity);
    templeRun(colony, 20);

    const auto middle = [&](const char* role) {
        for (const ShipDeckRoom& r : map->shipDeck()->rooms) {
            if (r.role == role) {
                return CellPos{r.rect.minX + r.rect.sizeX / 2, r.rect.minY + r.rect.sizeY / 2, 0};
            }
        }
        return CellPos{};
    };
    const auto open = [&](const char* gate) { return map->sites().gateOpen(gate); };
    const auto reach = [&](const char* role) { return map->regions().canReach(map->shipDeck()->arrival, middle(role)); };

    // By the door: the hall's guards are at their posts, everybody deeper isn't there yet, and all gates are shut.
    CHECK(templeStanding(*map, *templePart(*map, "TempleHall")) > 0);
    CHECK(templeStanding(*map, *templePart(*map, "TempleWings")) == 0);
    CHECK(templeStanding(*map, *templePart(*map, "TempleTombs")) == 0);
    for (const char* const gate : {"great", "deep", "white", "back"}) {
        INFO(gate);
        CHECK_FALSE(open(gate));
    }
    CHECK_FALSE(reach("stair"));
    CHECK_FALSE(reach("guardian"));
    CHECK_FALSE(reach("white"));

    CHECK(templeTouch(colony, *map, "seal_west"));
    CHECK(templeStanding(*map, *templePart(*map, "TempleWings")) > 0);
    CHECK_FALSE(open("great"));  // one of two
    CHECK(templeTouch(colony, *map, "seal_east"));
    CHECK(open("great"));
    CHECK(reach("stair"));
    CHECK_FALSE(reach("guardian"));

    // Down in the tombs somebody wakes; the bronze gate wants the third seal.
    CHECK(templeTouch(colony, *map, "seal_deep"));
    CHECK(templeStanding(*map, *templePart(*map, "TempleTombs")) > 0);
    CHECK(open("deep"));
    CHECK(reach("guardian"));
    CHECK_FALSE(reach("white"));

    // Half way through, saved and loaded: the same place, the same gates.
    {
        const SaveLoadResult loaded = loadSim(saveSim(colony), templeDefs());
        INFO(loaded.error);
        TEMPLE_NEED(loaded.sim != nullptr);
        Sim* again = loaded.sim->otherMap(tile);
        TEMPLE_NEED(again != nullptr);
        CHECK(again->stateHash() == map->stateHash());
        CHECK(again->sites().gateOpen("great"));
        CHECK_FALSE(again->sites().gateOpen("white"));
        for (int i = 0; i < 60; ++i) {
            loaded.sim->step();
            colony.step();
        }
        CHECK(loaded.sim->stateHash() == colony.stateHash());
    }

    // The guardian is in the last hall; its end opens the white door.
    templePut(*map, hero, middle("guardian"));
    templeRun(colony, 10);
    Site* eye = templePart(*map, "TempleEye");
    TEMPLE_NEED(!eye->guardList.empty());
    CHECK(eye->guardList.front().boss);
    CHECK(eye->guardList.front().kind == "OnlookerOld");
    TEMPLE_NEED(eye->guardList.front().pawn != kNoEntity);
    CHECK(templeStanding(*map, *templePart(*map, "TempleWhite")) == 0);
    map->things().destroy(eye->guardList.front().pawn);
    templeRun(colony, 10);
    CHECK(open("white"));
    const CellPos cradle = middle("white");  // the cradle fills the middle itself
    CHECK(map->regions().canReach(map->shipDeck()->arrival, CellPos{cradle.x, cradle.y - 5, 0}));

    CHECK(templeTouch(colony, *map, "cradle"));
    CHECK(templePart(*map, "TempleWhite")->entered);
    CHECK_FALSE(open("back"));
    CHECK(templeTouch(colony, *map, "way_out"));
    CHECK(open("back"));

    // Out by the door one came in by: without a door outside, home.
    CHECK(templeTouch(colony, *map, "way_back"));
    CHECK(templeHero(*map) == kNoEntity);
    CHECK(templeHero(colony) != kNoEntity);
}

TEST_CASE("great temple: the story's sixth chapter, from the old temple outside to a hand in the cradle") {
    Sim colony(templeColony(7), templeDefs());
    TEMPLE_NEED(colony.world() != nullptr);
    templeRun(colony, 2);
    std::string error;
    const bool begun = colony.quests().beginStory("Story_OpenEye", error);
    INFO(error);
    TEMPLE_NEED(begun);
    templeRun(colony, 70);
    const auto find = [&]() -> const Quest* {
        for (const Quest& q : colony.quests().state().quests) {
            if (q.kind == "Story_OpenEye") {
                return &q;
            }
        }
        return nullptr;
    };
    const auto stepsDone = [&] {
        const Quest* q = find();
        int n = 0;
        if (q != nullptr) {
            for (const auto& s : colony.quests().storySteps(*q)) {
                n += s.done ? 1 : 0;
            }
        }
        return n;
    };
    TEMPLE_NEED(find() != nullptr);
    CHECK(colony.quests().storyQuest() != nullptr);
    CHECK(stepsDone() == 0);
    templeOrder(colony, GodModeAction::SafeOn);
    templeOrder(colony, GodModeAction::PeaceOn);

    // The small temple stands on a tile not far off, with a door in it that is too big for it.
    const auto outside = colony.siteByKey("story.old_temple");
    TEMPLE_NEED(outside.has_value());
    TEMPLE_NEED(outside->tile >= 0);
    CHECK(outside->tile != colony.world()->startTile());
    templeOrder(colony, GodModeAction::Travel, std::to_string(outside->tile));
    Sim* shrine = colony.otherMap(outside->tile);
    TEMPLE_NEED(shrine != nullptr);
    templeRun(colony, 5);
    SiteUse* door = templeUse(*shrine, "great_door");
    TEMPLE_NEED(door != nullptr);
    TEMPLE_NEED(shrine->things().spawned(door->entity));
    templePut(*shrine, templeHero(*shrine), CellPos{door->cell.x, door->cell.y, 0});
    templeRun(colony, 70);  // somebody is there: the first step
    CHECK(stepsDone() == 1);
    CHECK(templeTouch(colony, *shrine, "great_door"));

    // Through it: inside, on the temple's own map, whose rooms carry the quest's names.
    const int inside = templeDeckTile(*colony.world(), *templeDefs());
    Sim* map = colony.otherMap(inside);
    TEMPLE_NEED(map != nullptr);
    TEMPLE_NEED(templeHero(*map) != kNoEntity);
    CHECK(templePart(*map, "TempleWhite")->key == "story.temple_white");
    templeRun(colony, 70);
    CHECK(stepsDone() >= 2);
    CHECK(templeTouch(colony, *map, "seal_west"));
    CHECK(templeTouch(colony, *map, "seal_east"));
    CHECK(templeTouch(colony, *map, "seal_deep"));
    templeRun(colony, 70);
    CHECK(stepsDone() >= 3);
    CellPos white;
    for (const ShipDeckRoom& r : map->shipDeck()->rooms) {
        if (r.role == "guardian") {
            templePut(*map, templeHero(*map), CellPos{r.rect.minX + r.rect.sizeX / 2, r.rect.minY + r.rect.sizeY / 2, 0});
        }
        if (r.role == "white") {
            white = CellPos{r.rect.minX + r.rect.sizeX / 2, r.rect.minY + r.rect.sizeY / 2 - 5, 0};
        }
    }
    templeRun(colony, 70);
    CHECK(stepsDone() >= 4);
    Site* eye = templePart(*map, "TempleEye");
    TEMPLE_NEED(!eye->guardList.empty() && eye->guardList.front().pawn != kNoEntity);
    map->things().destroy(eye->guardList.front().pawn);
    templeRun(colony, 10);
    templePut(*map, templeHero(*map), white);
    templeRun(colony, 70);
    CHECK(stepsDone() >= 5);
    CHECK(templeTouch(colony, *map, "cradle"));
    templeRun(colony, 70);
    CHECK(colony.quests().storyDone("Story_OpenEye"));

    // And out again, to the door outside.
    CHECK(templeTouch(colony, *map, "way_back"));
    shrine = colony.otherMap(outside->tile);
    const bool there = shrine != nullptr && templeHero(*shrine) != kNoEntity;
    CHECK(there);
}
