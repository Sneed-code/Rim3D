// The imperial ship's inside as ground one can walk on and fight through (docs/design/imperial-ship.md "Aboard", ShipDeck.h).
#include "ColonySim/Apparel.h"
#include "ColonySim/ShipDeck.h"

#include "ColonySim/CityGround.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Lights.h"
#include "ColonySim/Map.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SiteGen.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Solids.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define DECK_NEED(...)                                      \
    do {                                                    \
        const bool deckOk = static_cast<bool>(__VA_ARGS__); \
        CHECK(deckOk);                                      \
        if (!deckOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> deckDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

SimSettings deckColony(uint64_t seed) {
    SimSettings s;
    s.seed = seed;
    s.mapSize = 64;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    return s;
}

void deckOrder(Sim& sim, GodModeAction action, const std::string& tile = std::string()) {
    GodModeCommand c;
    c.action = action;
    c.recipe = tile;
    sim.submit(c);
    sim.step();
}

Entity deckHero(const Sim& map) {
    for (const auto [e, colonist, pos] : map.things().registry().view<const Colonist, const Position>().each()) {
        (void)pos;
        if (colonist.protagonist) {
            return e;
        }
    }
    return kNoEntity;
}

// A colony with its main pawn aboard; the ship's map, or null.
Sim* deckAboard(Sim& colony, bool peace) {
    const int tile = colony.world() != nullptr ? shipDeckTile(*colony.world(), *deckDefs()) : -1;
    if (tile < 0) {
        return nullptr;
    }
    deckOrder(colony, GodModeAction::SafeOn);
    if (peace) {
        deckOrder(colony, GodModeAction::PeaceOn);
    }
    deckOrder(colony, GodModeAction::Travel, std::to_string(tile));
    return colony.otherMap(tile);
}

}  // namespace

TEST_CASE("ship deck: every world has the ship over open water beside the big city") {
    for (const uint64_t seed : {1u, 42u, 77u, 1234u}) {
        const World world = World::generate(*deckDefs(), seed);
        const int tile = shipDeckTile(world, *deckDefs());
        DECK_NEED(tile >= 0);
        CHECK(world.tile(tile).water);
        CHECK_FALSE(world.canVisit(tile));  // nobody walks there, so the tile is the ship's alone
        const int city = cityTile(world, *deckDefs());
        bool beside = false;
        for (int dir = 0; dir < 8; ++dir) {
            beside = beside || world.neighbour(city, dir) == tile;
        }
        CHECK(beside);
    }
    CHECK(shipDeckTile(World::generate(*deckDefs(), 42), DefDatabase()) == -1);
}

TEST_CASE("ship deck: one can walk from the hangar into every room, through its doors only") {
    MapSettings settings;
    settings.width = shipDeckMapSize(*deckDefs());
    settings.height = settings.width;
    settings.flat = true;
    DECK_NEED(settings.width > 0);
    Map map(settings);
    ShipDeck deck;
    std::string error;
    const auto start = std::chrono::steady_clock::now();
    const bool stamped = stampShipDeck(*deckDefs(), map, deck, error);
    INFO(error);
    DECK_NEED(stamped);
    MESSAGE("stamped in " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() << " ms, " << deck.shapes << " shapes, "
                          << deck.openCells << " open cells");
    CHECK(deck.rooms.size() == 8);
    CHECK(deck.doors.size() == 14);
    CHECK(deck.posts.size() >= 10);
    CHECK(deck.rooms.front().role == "hangar");
    CHECK(deck.rooms.back().role == "bridge");

    Regions& regions = map.regions();
    for (const ShipDeckRoom& room : deck.rooms) {
        INFO(room.name);
        int open = 0;
        for (int y = room.rect.minY; y < room.rect.minY + room.rect.sizeY; ++y) {
            for (int x = room.rect.minX; x < room.rect.minX + room.rect.sizeX; ++x) {
                open += map.walkable(CellPos{x, y, 0}) && regions.canReach(deck.arrival, CellPos{x, y, 0}) ? 1 : 0;
            }
        }
        CHECK(open * 4 > room.rect.sizeX * room.rect.sizeY);  // more than a quarter of it is free to stand on
    }

    // With the doors walled up every room is shut: no gap in a wall anywhere.
    for (const ShipDeckDoor& d : deck.doors) {
        map.setBuilding(d.cell, kNoEntity, Passage::Blocked, 30);
    }
    int halves = 0;
    for (const ShipDeckRoom& room : deck.rooms) {
        INFO(room.name);
        if (room.role == "hangar") {
            continue;
        }
        bool in = false;
        for (int y = room.rect.minY; y < room.rect.minY + room.rect.sizeY; ++y) {
            for (int x = room.rect.minX; x < room.rect.minX + room.rect.sizeX; ++x) {
                const bool hangar = x >= deck.rooms.front().rect.minX && x < deck.rooms.front().rect.minX + deck.rooms.front().rect.sizeX;
                in = in || (map.walkable(CellPos{x, y, 0}) && !hangar && map.regions().canReach(deck.arrival, CellPos{x, y, 0}));
            }
        }
        CHECK_FALSE(in);
        ++halves;
    }
    CHECK(halves == 7);
}

TEST_CASE("ship deck: aboard by developer travel, roofed and lit, and the same after a save") {
    Sim colony(deckColony(42), deckDefs());
    Sim* map = deckAboard(colony, true);
    DECK_NEED(map != nullptr);
    DECK_NEED(map->shipDeck() != nullptr);
    const int tile = shipDeckTile(*colony.world(), *deckDefs());
    CHECK(colony.placeName(tile) == "Concord cruiser");
    CHECK(map->plants().count() == 0);
    const Entity hero = deckHero(*map);
    DECK_NEED(hero != kNoEntity);
    const CellPos at = cellOf(map->things().registry().get<Position>(hero));
    CHECK(std::hypot(at.x - map->shipDeck()->arrival.x, at.y - map->shipDeck()->arrival.y) < 3.0);

    // No rain and no night in here.
    int open = 0;
    int dark = 0;
    int bare = 0;
    for (int y = 0; y < map->map().height(); ++y) {
        for (int x = 0; x < map->map().width(); ++x) {
            const CellPos c{x, y, 0};
            if (map->map().walkable(c)) {
                ++open;
                dark += map->lights().lightAt(c) < 0.7f ? 1 : 0;
                bare += map->map().roof(c) == Roof::None ? 1 : 0;
            }
        }
    }
    CHECK(open == map->shipDeck()->openCells);
    CHECK(dark == 0);
    CHECK(bare == 0);

    for (int i = 0; i < 300; ++i) {
        colony.step();
    }
    DECK_NEED(map->sites().sites().size() == 1);
    CHECK(map->sites().sites().front().entered);
    CHECK(map->sites().sites().front().guardList.size() >= 8);

    const SaveLoadResult loaded = loadSim(saveSim(colony), deckDefs());
    INFO(loaded.error);
    DECK_NEED(loaded.sim != nullptr);
    const Sim* again = loaded.sim->otherMap(tile);
    DECK_NEED(again != nullptr);
    DECK_NEED(again->shipDeck() != nullptr);
    CHECK(again->shipDeck()->openCells == map->shipDeck()->openCells);
    CHECK(again->stateHash() == map->stateHash());
    for (int i = 0; i < 600; ++i) {
        colony.step();
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == colony.stateHash());

    // Home again by the same way.
    deckOrder(colony, GodModeAction::Travel, std::to_string(colony.world()->startTile()));
    CHECK(deckHero(colony) != kNoEntity);
}

// The crew are the Concord's best (docs/design/factions.md), so nobody goes in a shirt: a dozen riflemen in marine armour go from the hangar to the bridge the way a player would send them: the next room only once the last is quiet.
TEST_CASE("ship deck: a squad fights its way from the hangar to the bridge, and the ship is then theirs to walk") {
    Sim colony(deckColony(42), deckDefs());
    Sim* map = deckAboard(colony, false);
    DECK_NEED(map != nullptr);
    DECK_NEED(map->shipDeck() != nullptr);
    const ShipDeck& deck = *map->shipDeck();
    std::vector<Entity> squad;
    for (int y = deck.arrival.y - 3; y <= deck.arrival.y + 3 && squad.size() < 12; ++y) {
        for (int x = deck.arrival.x - 2; x <= deck.arrival.x + 2 && squad.size() < 12; ++x) {
            const CellPos c{x, y, 0};
            if (!map->map().walkable(c) || !map->regions().canReach(deck.arrival, c)) {
                continue;
            }
            const Entity p = map->things().spawn("Human", c);
            Colonist who;
            std::string error;
            CHECK(generateColonist(map->defs(), 100 + squad.size(), false, who, error));
            for (SkillRecord& k : who.skills) {
                k.level = k.def == "Shooting" ? 14 : k.level;
            }
            map->things().registry().emplace_or_replace<Colonist>(p, std::move(who));
            map->combat().equip(p, map->things().make(map->defs().idOf("Things", "Gun_ChargeRifle")));
            for (const char* const armour : {"Apparel_MarineArmor", "Apparel_MarineHelmet"}) {
                const DefId def = map->defs().idOf("Things", armour);
                const Entity item = map->apparel().make(def, map->defs().get(def).flag("stuffRequired") ? map->defs().idOf("Things", "Steel") : DefId{}, 2, c);
                std::string why;
                CHECK(map->apparel().putOn(p, item, why));
            }
            map->submit(DraftCommand{p, true});
            squad.push_back(p);
        }
    }
    DECK_NEED(squad.size() == 12);
    DECK_NEED(!map->sites().sites().empty());
    colony.step();

    const auto alive = [&]() {
        std::vector<Entity> out;
        for (const Entity e : squad) {
            if (map->things().registry().valid(e) && !map->health().incapacitated(e)) {
                out.push_back(e);
            }
        }
        return out;
    };
    const auto standing = [&]() {
        int n = 0;
        for (const Site& s : map->sites().sites()) {
            for (const SiteGuard& g : s.guardList) {
                n += !g.gone && map->things().registry().valid(g.pawn) && !map->health().incapacitated(g.pawn) ? 1 : 0;
            }
        }
        return n;
    };
    for (int i = 0; i < 10; ++i) {
        colony.step();
    }
    const int guards = standing();
    CHECK(guards >= 8);

    // The free spots nearest a room's first post, or its middle.
    bool cleared = false;
    int took = 0;
    for (const ShipDeckRoom& room : deck.rooms) {
        std::vector<CellPos> spots;
        const CellPos middle{room.rect.minX + room.rect.sizeX / 2, room.rect.minY + room.rect.sizeY / 2, 0};
        for (int y = room.rect.minY; y < room.rect.minY + room.rect.sizeY; ++y) {
            for (int x = room.rect.minX; x < room.rect.minX + room.rect.sizeX; ++x) {
                if (map->map().walkable(CellPos{x, y, 0}) && map->regions().canReach(deck.arrival, CellPos{x, y, 0})) {
                    spots.push_back(CellPos{x, y, 0});
                }
            }
        }
        std::stable_sort(spots.begin(), spots.end(), [&](CellPos a, CellPos b) {
            return std::hypot(a.x - middle.x, a.y - middle.y) < std::hypot(b.x - middle.x, b.y - middle.y);
        });
        DECK_NEED(spots.size() >= squad.size());
        size_t next = 0;
        for (const Entity e : alive()) {
            map->submit(MoveOrderCommand{e, spots[next++]});
        }
        // Until somebody stands in the room and nobody has fired at anybody for a while; two minutes at most.
        int inside = 0;
        for (int i = 0; i < 120 && !cleared; ++i, ++took) {
            colony.step();
            cleared = cleared || map->sites().sites().front().cleared;
        }
        for (const Entity e : alive()) {
            const Position& p = map->things().registry().get<Position>(e);
            inside += p.x >= room.rect.minX && p.x < room.rect.minX + room.rect.sizeX && p.y >= room.rect.minY && p.y < room.rect.minY + room.rect.sizeY ? 1 : 0;
        }
        MESSAGE(room.name << ": " << alive().size() << " of the squad up, " << inside << " of them in it, guards standing " << standing() << " of " << guards);
    }
    // Whoever still holds a corner is gone after, one at a time; then to the bridge. Each order is two minutes, and the last
    // guards may stand at opposite ends of the ship: room for a few walks across it.
    for (int round = 0; round < 40 && !cleared && !alive().empty(); ++round) {
        const Site& site = map->sites().sites().front();
        CellPos to = site.deep;
        for (const SiteGuard& g : site.guardList) {
            if (!g.gone && map->things().registry().valid(g.pawn) && !map->health().incapacitated(g.pawn)) {
                to = cellOf(map->things().registry().get<Position>(g.pawn));
                break;
            }
        }
        for (const Entity e : alive()) {
            map->submit(MoveOrderCommand{e, to});
        }
        for (int i = 0; i < 120 && !cleared; ++i, ++took) {
            colony.step();
            cleared = cleared || map->sites().sites().front().cleared;
        }
    }
    MESSAGE("cleared after " << took << " s with " << alive().size() << " of 12 up, guards standing " << standing());
    CHECK(standing() < guards);
    CHECK(cleared);
    CHECK_FALSE(alive().empty());
}
