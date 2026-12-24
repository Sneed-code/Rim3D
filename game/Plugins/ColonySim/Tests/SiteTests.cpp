#include "ColonySim/Animals.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Loot.h"
#include "ColonySim/Map.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SiteDress.h"
#include "ColonySim/SiteGen.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

// No exceptions here, so doctest's own REQUIRE is not to be had: note it and leave the test.
#define SITE_REQUIRE(...)       \
    do {                        \
        const bool ok = static_cast<bool>(__VA_ARGS__); \
        CHECK(ok);              \
        if (!ok) {              \
            return;             \
        }                       \
    } while (false)

using namespace colony;

// Places to explore (docs/design/explore-sites.md): crashed ships, bunkers, temples and hidden labs.

namespace {

std::shared_ptr<const DefDatabase> siteTestDefs() {
    static std::shared_ptr<const DefDatabase> db;
    if (db == nullptr) {
        auto loaded = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *loaded, errors);
        db = loaded;
    }
    return db;
}

const char* const kSiteTestKinds[4] = {"Bunker", "HiddenLab", "CrashedShip", "Temple"};

SimSettings siteTestSettings(uint64_t seed, int size = 256) {
    SimSettings s;
    s.seed = seed;
    s.mapSize = size;
    return s;
}

SiteAsk siteTestAsk(const std::string& kind, const std::string& guards = "None") {
    SiteAsk ask;
    ask.key = "test." + kind;
    ask.kind = kind;
    ask.guards = guards;
    ask.minDistanceM = 50.0f;
    ask.maxDistanceM = 110.0f;
    ask.items.push_back(SiteAsk::Item{"box", "SleeperShard", 1});
    ask.clues.push_back(SiteAsk::Clue{"first", "A note", "Read me first."});
    ask.clues.push_back(SiteAsk::Clue{"last", "Another", "Read me last."});
    return ask;
}

const Site* siteTestFind(const Sim& sim, const std::string& key) {
    for (const Site& s : sim.sites().sites()) {
        if (s.key == key) {
            return &s;
        }
    }
    return nullptr;
}

Entity siteTestPerson(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    Colonist who;
    std::string error;
    CHECK(generateColonist(sim.defs(), 7, false, who, error));
    sim.things().registry().emplace<Colonist>(pawn, std::move(who));
    return pawn;
}

void siteTestMove(Sim& sim, Entity pawn, CellPos cell) {
    Position& p = sim.things().registry().get<Position>(pawn);
    p.x = static_cast<float>(cell.x) + 0.5f;
    p.y = static_cast<float>(cell.y) + 0.5f;
    p.level = cell.level;
}

// Steps the sim with the pawn held where it is (nobody has told it to stay).
void siteTestHold(Sim& sim, Entity pawn, CellPos cell, int steps) {
    for (int i = 0; i < steps; ++i) {
        siteTestMove(sim, pawn, cell);
        sim.step();
    }
}

int siteTestEvents(const Sim& sim, EventType type, const std::string& message) {
    return static_cast<int>(std::count_if(sim.events().begin(), sim.events().end(), [&](const Event& e) { return e.type == type && e.message == message; }));
}

int siteTestStanding(const Sim& sim) {
    const auto posts = sim.things().registry().view<const SitePost>();
    return static_cast<int>(std::distance(posts.begin(), posts.end()));
}

}  // namespace

TEST_CASE("sites: the defs name only things there are") {
    const DefDatabase& defs = *siteTestDefs();
    SITE_REQUIRE(defs.idsOfKind("SiteKinds").size() == 4);
    const auto thing = [&](const std::string& name) {
        INFO(name);
        CHECK(defs.idOf("Things", name).valid());
    };
    for (const DefId id : defs.idsOfKind("SiteKinds")) {
        const Def& k = defs.get(id);
        INFO(k.defName());
        for (size_t i = 0; i < k.count("traps.things"); ++i) {
            thing(k.textAt("traps.things", i));
        }
        for (size_t i = 0; i < k.count("outside"); ++i) {
            thing(k.text(("outside." + std::to_string(i) + ".thing").c_str()));
        }
        std::set<std::string> wanted;
        for (const char* list : {"sideRooms.must", "sideRooms.may"}) {
            for (size_t i = 0; i < k.count(list); ++i) {
                wanted.insert(k.textAt(list, i));
            }
        }
        for (const std::string& role : wanted) {
            INFO(role);
            CHECK(k.has(("roles." + role).c_str()));
        }
        for (const std::string& role : k.keys("roles")) {
            for (size_t i = 0; i < k.count(("roles." + role + ".props").c_str()); ++i) {
                const std::string at = "roles." + role + ".props." + std::to_string(i);
                if (k.has((at + ".thing").c_str())) {
                    thing(k.text((at + ".thing").c_str()));
                }
                for (size_t t = 0; t < k.count((at + ".things").c_str()); ++t) {
                    thing(k.textAt((at + ".things").c_str(), t));
                }
            }
            for (size_t i = 0; i < k.count(("roles." + role + ".loot").c_str()); ++i) {
                CHECK(defs.find("LootTables", k.text(("roles." + role + ".loot." + std::to_string(i) + ".table").c_str())) != nullptr);
            }
        }
        for (const std::string& guards : k.keys("guards")) {
            INFO(guards);
            // Whoever may guard it, there is a tale to go with them.
            CHECK((guards == "None" || defs.find("Factions", guards) != nullptr));
            bool told = false;
            for (const DefId t : defs.idsOfKind("SiteTales")) {
                const Def& tale = defs.get(t);
                bool fits = tale.count("guards") == 0;
                for (size_t i = 0; i < tale.count("guards"); ++i) {
                    fits = fits || tale.textAt("guards", i) == guards;
                }
                told = told || (fits && tale.text("site") == k.defName());
            }
            CHECK(told);
        }
    }
    const Def* rules = defs.find("Rules", "SiteRules");
    SITE_REQUIRE(rules != nullptr);
    thing(rules->text("record"));
    for (const char* list : {"machines", "insects"}) {
        for (size_t i = 0; i < rules->count(list); ++i) {
            thing(rules->textAt(list, i));
        }
    }
    for (const std::string& side : rules->keys("people")) {
        CHECK(defs.find("Factions", side) != nullptr);
        for (size_t i = 0; i < rules->count(("people." + side).c_str()); ++i) {
            CHECK(defs.find("PawnKinds", rules->textAt(("people." + side).c_str(), i)) != nullptr);
        }
    }
}

TEST_CASE("sites: a quest's own thing stands against a wall of its room with clear floor before it") {
    const DefDatabase& defs = *siteTestDefs();
    const Def* kind = defs.find("SiteKinds", "CrashedShip");
    SITE_REQUIRE(kind != nullptr);
    SitePlanWants wants;
    wants.uses.push_back(SitePlanWants::Use{"ordo", "OrdoHistoria", "record"});
    wants.extraClues = 9;
    size_t extra = 0;
    for (uint64_t seed = 0; seed < 150; ++seed) {
        CAPTURE(seed);
        const SitePlan plan = makeSitePlan(defs, *kind, seed, wants);
        SITE_REQUIRE(!plan.rooms.empty());
        std::string why;
        CHECK(sitePlanSound(plan, why));
        CHECK(std::count_if(plan.rooms.begin(), plan.rooms.end(), [](const SiteRoom& r) { return r.role == "record"; }) == 1);
        CHECK(plan.extra.size() >= 7);
        extra += plan.extra.size();
        const auto shown = std::find_if(plan.props.begin(), plan.props.end(), [](const SiteProp& p) { return p.use == "ordo"; });
        SITE_REQUIRE(shown != plan.props.end());
        CHECK(shown->def == "OrdoHistoria");
        const int d = static_cast<int>(shown->rot);
        for (int far = 1; far <= kSiteUseClear; ++far) {
            for (int side = 0; side < 2; ++side) {
                const int x = d == 1 ? shown->cell.x + 1 + far : d == 3 ? shown->cell.x - far : shown->cell.x + side;
                const int y = d == 0 ? shown->cell.y + 1 + far : d == 2 ? shown->cell.y - far : shown->cell.y + side;
                CHECK(plan.at(x, y) == SiteCell::Floor);
                CHECK(std::none_of(plan.props.begin(), plan.props.end(), [&](const SiteProp& p) {
                    return !p.overhead && x >= p.cell.x && x < p.cell.x + p.sizeX && y >= p.cell.y && y < p.cell.y + p.sizeY;
                }));
            }
        }
        const int backX = d == 1 ? shown->cell.x - 1 : d == 3 ? shown->cell.x + 2 : shown->cell.x;
        const int backY = d == 0 ? shown->cell.y - 1 : d == 2 ? shown->cell.y + 2 : shown->cell.y;
        CHECK(plan.at(backX, backY) == SiteCell::Wall);
        CHECK(std::none_of(plan.props.begin(), plan.props.end(), [&](const SiteProp& p) {  // no lamps in there
            const auto room = std::find_if(plan.rooms.begin(), plan.rooms.end(), [](const SiteRoom& r) { return r.role == "record"; });
            return p.overhead && p.cell.x >= room->rect.minX && p.cell.y >= room->rect.minY && p.cell.x < room->rect.minX + room->rect.sizeX &&
                   p.cell.y < room->rect.minY + room->rect.sizeY;
        }));
    }
    MESSAGE("places for a pad, of 9 wanted: " << static_cast<double>(extra) / 150.0);
}

TEST_CASE("sites: a thousand plans, every one can be walked into, all through, and out again") {
    const DefDatabase& defs = *siteTestDefs();
    for (const char* name : kSiteTestKinds) {
        const Def* kind = defs.find("SiteKinds", name);
        SITE_REQUIRE(kind != nullptr);
        std::set<std::string> shapes;
        std::map<std::string, int> roles;
        int traps = 0;
        int loot = 0;
        for (uint64_t seed = 0; seed < 250; ++seed) {
            INFO(std::string(name));
            CAPTURE(seed);
            const SitePlan plan = makeSitePlan(defs, *kind, seed);
            SITE_REQUIRE(!plan.rooms.empty());
            std::string why;
            const bool sound = sitePlanSound(plan, why);
            INFO(why);
            SITE_REQUIRE(sound);
            CHECK(plan.rooms.size() >= 5);
            CHECK(plan.props.size() >= 12);
            CHECK(plan.clues.size() >= 3);
            CHECK(plan.loot.size() >= 2);
            CHECK(plan.posts.size() >= 3);
            // The deepest room is the last, and what a quest hides lies in it.
            for (const CellPos& c : plan.deep) {
                const CellRect& r = plan.rooms.back().rect;
                CHECK((c.x >= r.minX && c.y >= r.minY && c.x < r.minX + r.sizeX && c.y < r.minY + r.sizeY));
            }
            std::string shape = std::to_string(plan.width) + "x" + std::to_string(plan.height);
            for (const SiteRoom& r : plan.rooms) {
                shape += "/" + r.role + std::to_string(r.rect.minX) + "," + std::to_string(r.rect.minY);
                ++roles[r.role];
            }
            shapes.insert(shape);
            for (const SiteProp& p : plan.props) {
                traps += p.trap ? 1 : 0;
            }
            loot += static_cast<int>(plan.loot.size());
            // The same seed draws the same plan.
            const SitePlan again = makeSitePlan(defs, *kind, seed);
            SITE_REQUIRE(again.cells == plan.cells);
            SITE_REQUIRE(again.props.size() == plan.props.size());
        }
        MESSAGE(std::string(name) << ": " << shapes.size() << " different layouts of 250, " << roles.size() << " kinds of room, " << traps << " traps, " << loot
                     << " caches");
        CHECK(shapes.size() >= 245);
        CHECK(roles.size() >= 7);
        CHECK(traps > 100);
    }
}

TEST_CASE("sites: on many maps, in and out on foot, all the loot within reach, and the same after a load") {
    int placed = 0;
    int dug = 0;
    int items = 0;
    for (uint64_t seed = 1; seed <= 24; ++seed) {
        const std::string kind = kSiteTestKinds[seed % 4];
        CAPTURE(seed);
        CAPTURE(kind);
        SimSettings settings = siteTestSettings(seed * 977);
        settings.world.enabled = seed % 2 == 0;  // half on real world tiles: hills, rivers, coasts
        if (settings.world.enabled) {
            settings.scenario = "Crashlanded";
        }
        Sim sim(settings, siteTestDefs());
        SITE_REQUIRE(sim.setupErrors().empty());
        std::string error;
        SiteAsk ask = siteTestAsk(kind);
        ask.tile = sim.world() != nullptr ? sim.world()->startTile() : -1;
        const bool made = sim.askSite(ask, error);
        INFO(error);
        SITE_REQUIRE(made);
        ++placed;
        const Site* site = siteTestFind(sim, "test." + kind);
        SITE_REQUIRE(site != nullptr);
        Map& map = sim.mapRules();
        Regions& regions = map.regions();
        dug += map.roof(site->deep) == Roof::Thick ? 1 : 0;
        CHECK(sim.sites().blocked(site->deep.x, site->deep.y));

        // From the open land near the map's middle or edge to the way in.
        SITE_REQUIRE(map.walkable(site->entrance));
        std::map<uint32_t, int> groups;
        for (int y = 2; y < map.height(); y += 7) {
            for (int x = 2; x < map.width(); x += 7) {
                if (map.walkable(CellPos{x, y, 0})) {
                    ++groups[regions.groupAt(CellPos{x, y, 0})];
                }
            }
        }
        const auto big = std::max_element(groups.begin(), groups.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
        CHECK(regions.groupAt(site->entrance) == big->first);

        // Somebody comes: the loot is put out, and all of it can be walked to and back from.
        const Entity pawn = siteTestPerson(sim, site->entrance);
        siteTestHold(sim, pawn, site->entrance, 6);
        site = siteTestFind(sim, "test." + kind);
        SITE_REQUIRE(site->stocked);
        const entt::registry& reg = sim.things().registry();
        int stock = 0;
        for (const auto [e, tag, pos] : reg.view<const SiteStock, const Position>().each()) {
            ++stock;
            CHECK(regions.canReach(site->entrance, cellOf(pos)));
            CHECK(regions.canReach(cellOf(pos), site->entrance));
            CHECK(map.buildingAt(cellOf(pos)) == kNoEntity);
        }
        items += stock;
        CHECK(stock >= 2);
        for (const SiteClue& c : site->clues) {
            CHECK(regions.canReach(site->entrance, c.cell));
        }
        for (const CellPos& c : site->posts) {
            CHECK(regions.canReach(site->entrance, c));
        }

        // Kept in a save, to the last trap.
        SaveLoadResult loaded = loadSim(saveSim(sim), siteTestDefs());
        INFO(loaded.error);
        Sim* back = loaded.sim.get();
        SITE_REQUIRE(back != nullptr);
        CHECK(back->stateHash() == sim.stateHash());
        for (int i = 0; i < 60; ++i) {
            sim.step();
            back->step();
        }
        CHECK(back->stateHash() == sim.stateHash());
    }
    MESSAGE(placed << " sites, " << dug << " dug into rock, " << items << " stacks of loot");
    CHECK(dug >= 1);
}

TEST_CASE("sites: somebody walks through one: entered, clues read, the find taken, cleared") {
    Sim sim(siteTestSettings(11), siteTestDefs());
    std::string error;
    const SiteAsk ask = siteTestAsk("CrashedShip");
    const bool made = sim.askSite(ask, error);
    INFO(error);
    SITE_REQUIRE(made);
    // Asking again is no second ship.
    CHECK(sim.askSite(ask, error));
    CHECK(std::count_if(sim.sites().sites().begin(), sim.sites().sites().end(), [&](const Site& s) { return s.key == ask.key; }) == 1);
    CHECK(!sim.siteByKey("no such key").has_value());
    std::optional<SiteStatus> now = sim.siteByKey(ask.key);
    SITE_REQUIRE(now.has_value());
    CHECK(now->mapExists);
    CHECK(now->radiusM > 10.0f);
    CHECK(!now->entered);
    const float far = std::hypot(now->x - 128.0f, now->y - 128.0f);
    CHECK(far > 40.0f);

    const Site* site = siteTestFind(sim, ask.key);
    SITE_REQUIRE(site != nullptr);
    CHECK(!site->stocked);  // nothing is put out before somebody comes
    const float wealth = sim.raids().colonyWealth();
    const Entity pawn = siteTestPerson(sim, site->entrance);
    siteTestHold(sim, pawn, site->entrance, 6);
    CHECK(site->stocked);
    // What lies in there is nobody's yet; the walker themselves is worth something, not the loot.
    const float stocked = sim.raids().colonyWealth();
    siteTestHold(sim, pawn, site->entrance, 6);
    CHECK(sim.raids().colonyWealth() == doctest::Approx(stocked).epsilon(0.01));
    CHECK(stocked >= wealth);

    std::map<std::string, int> seen;
    const auto stand = [&](CellPos cell) {
        for (int i = 0; i < 6; ++i) {
            siteTestMove(sim, pawn, cell);
            sim.step();
            seen["entered"] += siteTestEvents(sim, EventType::SiteEntered, ask.key);
            seen["first"] += siteTestEvents(sim, EventType::SiteClueRead, ask.key + "/first");
            seen["last"] += siteTestEvents(sim, EventType::SiteClueRead, ask.key + "/last");
            seen["box"] += siteTestEvents(sim, EventType::SiteItemTaken, ask.key + "/box");
            seen["cleared"] += siteTestEvents(sim, EventType::SiteCleared, ask.key);
        }
    };
    const std::vector<SiteClue> clues = site->clues;
    for (const SiteClue& c : clues) {
        stand(c.cell);
    }
    CHECK(seen["entered"] == 1);
    CHECK(seen["first"] == 1);
    CHECK(seen["last"] == 1);
    CHECK(seen["box"] == 0);
    stand(site->deep);
    CHECK(seen["cleared"] == 1);
    // The find: burnt with nobody by it turns up again, carried off it is taken.
    CellPos box = site->items.front().cell;
    siteTestMove(sim, pawn, site->entrance);
    sim.things().destroy(site->items.front().item);
    siteTestHold(sim, pawn, site->entrance, 6);
    CHECK(!site->items.front().taken);
    const Entity item = site->items.front().item;
    SITE_REQUIRE(sim.things().registry().valid(item));
    siteTestMove(sim, item, CellPos{box.x + 40, box.y, 0});
    stand(box);
    CHECK(seen["box"] == 1);
    now = sim.siteByKey(ask.key);
    CHECK(now->entered);
    CHECK(now->cleared);
    CHECK(now->cluesRead.size() == 2);
    CHECK(now->itemsTaken == std::vector<std::string>{"box"});
}

TEST_CASE("sites: nobody runs for shelter into a place that hasn't been cleared") {
    // A colony with no houses yet ran into the nearest ruin at every alarm, and its guards shot them one by one (soak,
    // 100 people, seed 7 day 1).
    Sim sim(siteTestSettings(5), siteTestDefs());
    std::string error;
    const bool made = sim.askSite(siteTestAsk("Bunker"), error);
    INFO(error);
    SITE_REQUIRE(made);
    const Site* site = siteTestFind(sim, "test.Bunker");
    SITE_REQUIRE(site != nullptr);
    entt::registry& reg = sim.things().registry();
    for (const bool cleared : {false, true}) {
        INFO(cleared);
        for (Site& s : sim.sites().sitesForQuests()) {
            s.cleared = cleared;
        }
        const Entity pawn = siteTestPerson(sim, site->entrance);
        sim.jobs().addWorker(pawn, {});
        sim.submit(SoundAlarmCommand{true});
        for (int i = 0; i < 60 && !reg.all_of<Fighter>(pawn); ++i) {
            sim.step();
        }
        const Fighter* f = reg.try_get<Fighter>(pawn);
        CHECK(f != nullptr);
        if (f != nullptr) {
            CHECK(f->mode == FightMode::Shelter);
            CHECK((site->rect.contains(f->goal) && sim.rooms().indoors(f->goal)) == cleared);  // cleared, its roof is as good as any
        }
        sim.submit(SoundAlarmCommand{false});
        sim.step();
        sim.things().destroy(pawn);
    }
}

TEST_CASE("sites: nobody goes to warm up in a place that hasn't been cleared") {
    // A cold colonist went back into a temple full of guards again and again, for its warmth (soak, 384 seed 7 day 1).
    Sim sim(siteTestSettings(5), siteTestDefs());
    std::string error;
    const bool made = sim.askSite(siteTestAsk("Bunker"), error);
    INFO(error);
    SITE_REQUIRE(made);
    const Site* site = siteTestFind(sim, "test.Bunker");
    SITE_REQUIRE(site != nullptr);
    sim.setOutdoorOverride(-15.0f);
    sim.step();  // finds the rooms
    std::vector<RoomTemperature> warm;
    for (const Room& room : sim.rooms().rooms()) {
        if (room.enclosed() && !room.outdoors() && site->rect.contains(room.anchor)) {
            warm.push_back(RoomTemperature{room.anchor, 21.0f});
        }
    }
    SITE_REQUIRE(!warm.empty());
    for (const bool cleared : {false, true}) {
        INFO(cleared);
        for (Site& s : sim.sites().sitesForQuests()) {
            s.cleared = cleared;
        }
        const Entity pawn = siteTestPerson(sim, site->entrance);
        sim.jobs().addWorker(pawn, {});
        bool went = false;
        for (int i = 0; i < 90; ++i) {
            sim.temperature().restore(warm);
            sim.step();
            const Job& job = sim.things().registry().get<Worker>(pawn).job;
            went = went || ((job.type == JobType::SeekShelter || job.type == JobType::SeekWarmth) && site->rect.contains(job.cell));
        }
        CHECK(went == cleared);
        sim.things().destroy(pawn);
    }
}

TEST_CASE("sites: guards stand at their posts while somebody is near, and are put away when nobody is") {
    for (const char* guards : {"Remnant", "Pirate", "Chitinid"}) {
        INFO(std::string(guards));
        Sim sim(siteTestSettings(5), siteTestDefs());
        SiteAsk ask = siteTestAsk("Bunker", guards);
        ask.points = 400.0f;
        std::string error;
        const bool made = sim.askSite(ask, error);
        INFO(error);
        SITE_REQUIRE(made);
        const Site* site = siteTestFind(sim, ask.key);
        SITE_REQUIRE(site != nullptr);
        CHECK(site->guards == guards);
        const Entity pawn = siteTestPerson(sim, CellPos{128, 128, 0});
        // 30 m off the sheet: near enough to wake it, too far for anybody in there to see.
        const CellPos near{site->rect.minX < 128 ? site->rect.minX + site->rect.sizeX + 30 : site->rect.minX - 30, site->rect.minY + site->rect.sizeY / 2, 0};
        const CellPos away{site->rect.minX < 128 ? 250 : 5, site->rect.minY < 128 ? 250 : 5, 0};
        siteTestHold(sim, pawn, near, 6);
        const int there = static_cast<int>(site->guardList.size());
        CHECK(there >= 1);
        Regions& regions = sim.regions();
        for (const SiteGuard& g : site->guardList) {
            INFO(g.kind);
            CHECK(!g.gone);
            CHECK(regions.canReach(site->entrance, g.cell));
        }
        if (std::string(guards) != "Chitinid") {
            CHECK(siteTestStanding(sim) == there);
            siteTestHold(sim, pawn, away, 11);
            CHECK(!site->awake);
            CHECK(siteTestStanding(sim) == 0);
            siteTestHold(sim, pawn, near, 6);
            CHECK(siteTestStanding(sim) == there);
        }
        // With the guards dead and the deepest room seen, the place is cleared, and not before.
        siteTestHold(sim, pawn, near, 1);
        CHECK(!site->cleared);
        const std::vector<SiteGuard> list = site->guardList;
        for (const SiteGuard& g : list) {
            sim.things().destroy(g.pawn);
        }
        siteTestHold(sim, pawn, site->deep, 6);
        CHECK(site->cleared);
    }
}

TEST_CASE("sites: guards roused at their old place call up the people near them, not the colony") {
    // One colonist in the sight of a far temple's guards kept nearly the whole colony on its line for a day (soak, 384 seed 7 day 1).
    Sim sim(siteTestSettings(5), siteTestDefs());
    SiteAsk ask = siteTestAsk("Bunker", "Remnant");
    ask.points = 400.0f;
    std::string error;
    const bool made = sim.askSite(ask, error);
    INFO(error);
    SITE_REQUIRE(made);
    const Site* site = siteTestFind(sim, ask.key);
    SITE_REQUIRE(site != nullptr);
    entt::registry& reg = sim.things().registry();
    const CellPos near{site->rect.minX < 128 ? site->rect.minX + site->rect.sizeX + 30 : site->rect.minX - 30, site->rect.minY + site->rect.sizeY / 2, 0};
    const CellPos away{site->rect.minX < 128 ? 250 : 5, site->rect.minY < 128 ? 250 : 5, 0};
    const Entity scout = siteTestPerson(sim, near);
    const Entity home = siteTestPerson(sim, CellPos{128, 128, 0});
    SITE_REQUIRE(home != kNoEntity);
    sim.jobs().addWorker(scout, {});
    sim.jobs().addWorker(home, {});
    siteTestHold(sim, scout, near, 6);
    SITE_REQUIRE(!site->guardList.empty());
    const Entity guard = site->guardList.front().pawn;
    SITE_REQUIRE(reg.valid(guard));
    // The guard has seen somebody and stands 12 m from the scout; nobody gets hurt meanwhile.
    const CellPos post{near.x, near.y + 12, 0};
    const auto stand = [&](CellPos homeAt, int steps) {
        for (int i = 0; i < steps; ++i) {
            for (const Entity e : {scout, home}) {
                reg.get<Health>(e) = Health{};
                sim.health().refresh(e);
            }
            reg.get_or_emplace<Fighter>(guard).alert = Alert::Alerted;
            siteTestMove(sim, guard, post);
            siteTestMove(sim, scout, near);
            siteTestMove(sim, home, homeAt);
            sim.step();
        }
    };
    const auto called = [&](Entity e) {
        const Fighter* f = reg.try_get<Fighter>(e);
        return f != nullptr && f->defending;
    };
    stand(away, 60);
    CHECK(sim.raids().state().alarm);
    CHECK(called(scout));
    CHECK_FALSE(called(home));
    // One that comes near the colony's people is their business.
    stand(CellPos{near.x, near.y - 20, 0}, 60);
    CHECK(called(home));
    stand(away, 60);
    CHECK_FALSE(called(home));
    // And when the player sounds the alarm, everybody comes.
    sim.submit(SoundAlarmCommand{true});
    stand(away, 60);
    CHECK(called(home));
}

TEST_CASE("sites: hidden traps catch whoever does not see them, and those who look long enough do") {
    int traps = 0;
    int sprung = 0;
    int spotted = 0;
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        for (const bool look : {false, true}) {
            Sim sim(siteTestSettings(seed), siteTestDefs());
            std::string error;
            const SiteAsk ask = siteTestAsk("Temple");
            SITE_REQUIRE(sim.askSite(ask, error));
            const Site* site = siteTestFind(sim, ask.key);
            const Entity pawn = siteTestPerson(sim, site->entrance);
            const entt::registry& reg = sim.things().registry();
            Entity trap = kNoEntity;
            for (const auto [e, rig, t, pos] : reg.view<const Rigged, const Trap, const Position>().each()) {
                trap = trap == kNoEntity || e < trap ? e : trap;
            }
            if (trap == kNoEntity) {
                continue;
            }
            ++traps;
            const CellPos cell = cellOf(reg.get<Position>(trap));
            Snapshot view;
            sim.writeSnapshot(view);
            CHECK(view.find(trap) == nullptr);  // not drawn before somebody has seen it
            if (look) {
                // Two metres off, in the open: seen before long.
                CellPos beside = cell;
                for (const CellPos c : {CellPos{cell.x + 2, cell.y, 0}, CellPos{cell.x - 2, cell.y, 0}, CellPos{cell.x, cell.y + 2, 0}, CellPos{cell.x, cell.y - 2, 0}}) {
                    if (sim.map().walkable(c) && sim.map().walkable(CellPos{(c.x + cell.x) / 2, (c.y + cell.y) / 2, 0})) {
                        beside = c;
                    }
                }
                siteTestHold(sim, pawn, beside, 300);
                const bool seen = reg.valid(trap) && reg.get<Rigged>(trap).spotted;
                spotted += seen ? 1 : 0;
                sim.writeSnapshot(view);
                CHECK((view.find(trap) != nullptr) == seen);
            } else {
                for (int i = 0; i < 40 && !(!reg.valid(trap) || reg.get<Trap>(trap).sprung); ++i) {
                    siteTestMove(sim, pawn, CellPos{cell.x, cell.y - 1, 0});
                    sim.step();
                    siteTestMove(sim, pawn, cell);
                    sim.step();
                }
                sprung += !reg.valid(trap) || reg.get<Trap>(trap).sprung ? 1 : 0;
            }
        }
    }
    MESSAGE(traps << " traps, " << sprung << " sprung, " << spotted << " spotted");
    CHECK(traps >= 4);
    CHECK(sprung >= 2);
    CHECK(spotted >= 1);
}

TEST_CASE("sites: a big home map has one of its own from the start; one asked for elsewhere waits on its tile") {
    SimSettings settings = siteTestSettings(77, 384);
    settings.scenario = "Crashlanded";
    settings.world.enabled = true;
    Sim sim(settings, siteTestDefs());
    CHECK(sim.setupErrors().empty());
    MESSAGE("own sites on the home map: " << sim.sites().sites().size());
    SITE_REQUIRE(sim.sites().sites().size() == 1);
    // Its shelves are not the colony's stores and its rooms not the colony's home: nobody carries steel over there.
    for (int i = 0; i < 5; ++i) {
        sim.step();
    }
    const entt::registry& reg = sim.things().registry();
    int nobodys = 0;
    for (const Entity e : reg.view<Position, Unowned>()) {
        const Position& pos = reg.get<Position>(e);
        if (sim.sites().blocked(cellOf(pos).x, cellOf(pos).y)) {
            ++nobodys;
            CHECK(sim.jobs().storageBuildingAt(cellOf(pos)) == kNoEntity);
            CHECK(!sim.fire().home(cellOf(pos)));
        }
    }
    CHECK(nobodys > 50);
    for (const Entity b : sim.jobs().storageBuildings()) {
        CHECK(!reg.all_of<Unowned>(b));
    }
    std::string error;
    SiteAsk ask = siteTestAsk("CrashedShip", "Remnant");
    ask.key = "story.cold_deck";
    const bool made = sim.askSite(ask, error);
    INFO(error);
    SITE_REQUIRE(made);
    const std::optional<SiteStatus> there = sim.siteByKey(ask.key);
    SITE_REQUIRE(there.has_value());
    CHECK(there->tile >= 0);
    CHECK(there->tile != sim.world()->startTile());
    CHECK(!there->mapExists);
    // A wrong ask says what is wrong with it.
    ask.key = "bad";
    ask.kind = "Castle";
    CHECK(!sim.askSite(ask, error));
    CHECK(!error.empty());
    // The promise is kept in a save.
    SaveLoadResult loaded = loadSim(saveSim(sim), siteTestDefs());
    INFO(loaded.error);
    SITE_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->siteByKey("story.cold_deck")->tile == there->tile);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
}

TEST_CASE("sites: a caravan finds the asked place on the next tile, and the colony hears of what happens there") {
    SimSettings settings = siteTestSettings(42, 64);
    settings.scenario = "Crashlanded";
    settings.world.enabled = true;
    Sim sim(settings, siteTestDefs());
    const World& world = *sim.world();
    int tile = -1;
    for (int d = 0; d < 8 && tile < 0; ++d) {
        const int n = world.neighbour(world.startTile(), d);
        if (n >= 0 && world.canVisit(n) && world.tile(n).settlement == kNoSettlement && !sim.caravans().findPath(world.startTile(), n, 0).empty()) {
            tile = n;
        }
    }
    SITE_REQUIRE(tile >= 0);
    SiteAsk ask = siteTestAsk("Bunker");
    ask.tile = tile;
    std::string error;
    const bool made = sim.askSite(ask, error);
    INFO(error);
    SITE_REQUIRE(made);
    CaravanCommand form;
    form.action = "Form";
    form.tile = tile;
    Entity meals = kNoEntity;
    int most = 0;
    for (const auto [e, thing, pos, stack] : sim.things().registry().view<const Thing, const Position, const StackCount>().each()) {
        (void)pos;
        if (sim.defs().get(thing.def).defName() == "MealSurvivalPack" && stack.count > most) {
            most = stack.count;
            meals = e;
        }
    }
    form.items = {meals};
    for (const auto [e, c, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
        (void)pos;
        if (!c.protagonist && form.pawns.size() < 2) {
            form.pawns.push_back(e);
        }
    }
    sim.submit(form);
    for (int i = 0; i < 3 * kSecondsPerDay && sim.otherMap(tile) == nullptr; ++i) {
        sim.step();
        if (!sim.caravans().caravans().empty() &&
            std::any_of(sim.events().begin(), sim.events().end(), [](const Event& e) { return e.type == EventType::CaravanArrived; })) {
            CaravanCommand visit;
            visit.action = "Visit";
            visit.caravan = sim.caravans().caravans().front().id;
            sim.submit(visit);
        }
    }
    Sim* map = sim.otherMap(tile);
    SITE_REQUIRE(map != nullptr);
    std::optional<SiteStatus> there = sim.siteByKey(ask.key);
    CHECK(there->mapExists);
    const Site* site = siteTestFind(*map, ask.key);
    SITE_REQUIRE(site != nullptr);
    Entity visitor = kNoEntity;
    for (const auto [e, c, pos] : map->things().registry().view<const Colonist, const Position>().each()) {
        (void)c;
        (void)pos;
        visitor = visitor == kNoEntity || e < visitor ? e : visitor;
    }
    SITE_REQUIRE(visitor != kNoEntity);
    // They walk in over the land outside the map first.
    for (int i = 0; i < 1200 && !map->map().walkable(cellOf(map->things().registry().get<Position>(visitor))); ++i) {
        sim.step();
    }
    CHECK(map->regions().canReach(cellOf(map->things().registry().get<Position>(visitor)), site->entrance));
    int entered = 0;
    int read = 0;
    const std::vector<SiteClue> clues = site->clues;
    for (const SiteClue& c : clues) {
        for (int i = 0; i < 40; ++i) {
            siteTestMove(*map, visitor, c.cell);
            sim.step();
            entered += siteTestEvents(sim, EventType::SiteEntered, ask.key);
            read += siteTestEvents(sim, EventType::SiteClueRead, ask.key + "/first");
        }
    }
    CHECK(entered == 1);
    CHECK(read == 1);
    there = sim.siteByKey(ask.key);
    CHECK(there->entered);
    CHECK(there->cluesRead.size() == 2);
    SaveLoadResult loaded = loadSim(saveSim(sim), siteTestDefs());
    INFO(loaded.error);
    SITE_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->siteByKey(ask.key)->cluesRead.size() == 2);
}

TEST_CASE("sites: worn machines stand where the whole ones would, and change nothing else in a plan") {
    const DefDatabase& defs = *siteTestDefs();
    int swapped = 0;
    int whole = 0;
    for (const DefId id : defs.idsOfKind("SiteKinds")) {
        const Def& kind = defs.get(id);
        INFO(kind.defName());
        std::map<std::string, std::string> fresh;  // the worn building, and what it stands in for
        for (const std::string& from : kind.keys("worn")) {
            const Def* a = defs.find("Things", from);
            SITE_REQUIRE(a != nullptr);
            for (size_t i = 0; i < kind.count(("worn." + from).c_str()); ++i) {
                const std::string to = kind.textAt(("worn." + from).c_str(), i);
                INFO(to);
                const Def* b = defs.find("Things", to);
                SITE_REQUIRE(b != nullptr);
                CHECK(a->numberAt("size", 0, 1.0) == b->numberAt("size", 0, 1.0));
                CHECK(a->numberAt("size", 1, 1.0) == b->numberAt("size", 1, 1.0));
                // Found, never built.
                CHECK(b->text("designationCategory").empty());
                fresh[to] = from;
            }
        }
        for (uint64_t seed = 0; seed < 60; ++seed) {
            CAPTURE(seed);
            const SitePlan plan = makeSitePlan(defs, kind, seed);
            const SitePlan again = makeSitePlan(defs, kind, seed);
            SITE_REQUIRE(plan.props.size() == again.props.size());
            for (size_t i = 0; i < plan.props.size(); ++i) {
                CHECK(plan.props[i].def == again.props[i].def);
                swapped += fresh.count(plan.props[i].def) > 0 ? 1 : 0;
                whole += kind.count(("worn." + plan.props[i].def).c_str()) > 0 ? 1 : 0;
            }
        }
    }
    MESSAGE(swapped << " worn machines, " << whole << " whole ones");
    CHECK(swapped > 50);
    CHECK(whole > 50);
}

TEST_CASE("sites: dirt and litter lie by rule: on the floor, not in doorways, and one wall down changes only what is beside it") {
    const DefDatabase& defs = *siteTestDefs();
    for (const char* name : kSiteTestKinds) {
        INFO(std::string(name));
        const Def* kind = defs.find("SiteKinds", name);
        SITE_REQUIRE(kind != nullptr);
        const SitePlan plan = makeSitePlan(defs, *kind, 11);
        std::map<std::pair<int, int>, std::string> taken;
        for (const SiteProp& p : plan.props) {
            for (int y = 0; y < p.sizeY && !p.overhead; ++y) {
                for (int x = 0; x < p.sizeX; ++x) {
                    taken[{p.cell.x + x, p.cell.y + y}] = p.def;
                }
            }
        }
        const std::vector<uint8_t> sky = siteOpenSky(plan);
        CellPos gone{-1, -1, 0};
        SiteDressSight sight;
        sight.roofed = [&](int x, int y) { return sky[static_cast<size_t>(y * plan.width + x)] == 0; };
        sight.cell = [&](int x, int y) {
            if (x == gone.x && y == gone.y) {
                return SiteDressCell::Outside;
            }
            switch (plan.at(x, y)) {
                case SiteCell::Wall: return SiteDressCell::Wall;
                case SiteCell::Door: return SiteDressCell::Door;
                case SiteCell::Floor: return taken.count({x, y}) > 0 ? SiteDressCell::Taken : SiteDressCell::Floor;
                default: return SiteDressCell::Outside;
            }
        };
        sight.thing = [&](int x, int y) {
            const auto it = taken.find({x, y});
            return it != taken.end() ? it->second : std::string();
        };
        const CellRect area{0, 0, plan.width, plan.height};
        const auto keys = [&](uint64_t seed) {
            std::multiset<std::string> out;
            for (const SiteDressPiece& p : dressSite(defs, name, area, seed, sight)) {
                out.insert(std::to_string(p.x) + " " + std::to_string(p.y) + " " + std::to_string(p.z) + " " + std::to_string(p.yaw) + " " + std::to_string(p.scale) + " " + p.mesh);
            }
            return out;
        };
        std::vector<SiteDressPiece> pieces = dressSite(defs, name, area, 5, sight);
        const size_t all = pieces.size();
        // The building parts have a test of their own.
        pieces.erase(std::remove_if(pieces.begin(), pieces.end(), [](const SiteDressPiece& p) { return p.mesh.rfind("ST_", 0) == 0; }), pieces.end());
        const int floors = static_cast<int>(std::count(plan.cells.begin(), plan.cells.end(), SiteCell::Floor));
        CHECK(static_cast<int>(pieces.size()) > floors / 2);
        CHECK(static_cast<int>(pieces.size()) < floors * 4);
        std::set<std::string> meshes;
        for (const SiteDressPiece& p : pieces) {
            meshes.insert(p.mesh);
            const CellPos c{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), 0};
            // Middles are on the floor, or at the face of the wall beside it; never in a doorway.
            CHECK((plan.at(c.x, c.y) == SiteCell::Floor || plan.at(c.x, c.y) == SiteCell::Wall));
            CHECK((p.z >= 0.0f && p.z < 3.0f));
            CHECK((p.scale > 0.3f && p.scale < 2.5f));
        }
        CHECK(meshes.size() >= 12);
        CHECK(meshes.size() <= 40);  // one draw call each
        const std::multiset<std::string> before = keys(5);
        CHECK(before.size() == all);
        CHECK(before == keys(5));
        CHECK(before != keys(6));

        // Take down a wall with floor on one side of it.
        for (int y = 1; y < plan.height - 1 && gone.x < 0; ++y) {
            for (int x = 1; x < plan.width - 1 && gone.x < 0; ++x) {
                if (plan.at(x, y) == SiteCell::Wall && plan.at(x + 1, y) == SiteCell::Floor) {
                    gone = CellPos{x, y, 0};
                }
            }
        }
        SITE_REQUIRE(gone.x >= 0);
        const std::multiset<std::string> after = keys(5);
        std::vector<std::string> changed;
        std::set_symmetric_difference(before.begin(), before.end(), after.begin(), after.end(), std::back_inserter(changed));
        CHECK(!changed.empty());
        for (const std::string& piece : changed) {
            INFO(piece);
            if (piece.find("ST_") != std::string::npos) {
                continue;  // a whole run of pipes may go, or a room's roof
            }
            const size_t space = piece.find(' ');
            CHECK(std::abs(std::stof(piece) - (static_cast<float>(gone.x) + 0.5f)) < 2.1f);
            CHECK(std::abs(std::stof(piece.substr(space + 1)) - (static_cast<float>(gone.y) + 0.5f)) < 2.1f);
        }
    }
}

TEST_CASE("sites: a place on a map is dressed from the map as it stands, and a load dresses it the same") {
    Sim sim(siteTestSettings(4242), siteTestDefs());
    std::string error;
    SITE_REQUIRE(sim.askSite(siteTestAsk("HiddenLab"), error));
    const Site* site = siteTestFind(sim, "test.HiddenLab");
    SITE_REQUIRE(site != nullptr);
    const uint64_t hash = sim.stateHash();
    const std::vector<SiteDressPiece> pieces = dressSite(sim, *site);
    CHECK(pieces.size() > 300);
    CHECK(sim.stateHash() == hash);  // only looks
    for (const SiteDressPiece& p : pieces) {
        const CellPos c{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), 0};
        const Entity e = sim.map().buildingAt(c);
        const Thing* thing = e != kNoEntity ? sim.things().registry().try_get<Thing>(e) : nullptr;
        CHECK((p.overhead || thing == nullptr || sim.defs().get(thing->def).text("thingClass") != "Building_Door"));
    }
    SaveLoadResult loaded = loadSim(saveSim(sim), siteTestDefs());
    SITE_REQUIRE(loaded.sim != nullptr);
    const Site* kept = siteTestFind(*loaded.sim, "test.HiddenLab");
    SITE_REQUIRE(kept != nullptr);
    const std::vector<SiteDressPiece> again = dressSite(*loaded.sim, *kept);
    SITE_REQUIRE(again.size() == pieces.size());
    bool same = true;
    for (size_t i = 0; i < again.size(); ++i) {
        same = same && again[i].mesh == pieces[i].mesh && again[i].x == pieces[i].x && again[i].y == pieces[i].y && again[i].yaw == pieces[i].yaw;
    }
    CHECK(same);
}

TEST_CASE("sites: pipes, beams, ceilings, lamps and a ship's skin keep to the walls' own cells or over people's heads") {
    const DefDatabase& defs = *siteTestDefs();
    int lamps = 0;
    int lit = 0;
    for (const char* name : kSiteTestKinds) {
        INFO(std::string(name));
        const Def* kind = defs.find("SiteKinds", name);
        SITE_REQUIRE(kind != nullptr);
        std::set<std::string> meshes;
        for (uint64_t seed = 0; seed < 12; ++seed) {
            CAPTURE(seed);
            const SitePlan plan = makeSitePlan(defs, *kind, seed);
            const std::vector<uint8_t> sky = siteOpenSky(plan);
            for (const SiteProp& p : plan.props) {
                if (!p.overhead) {
                    continue;
                }
                ++lamps;
                const Def* def = defs.find("Things", p.def);
                SITE_REQUIRE(def != nullptr);
                lit += def->number("glower.radius") > 0.0 ? 1 : 0;
                CHECK(def->flag("building.hangsFromCeiling"));
                CHECK(def->text("passability") == "Standable");
                CHECK(plan.at(p.cell.x, p.cell.y) == SiteCell::Floor);
                CHECK(sky[static_cast<size_t>(p.cell.y * plan.width + p.cell.x)] == 0);
            }
            SiteDressSight sight;
            sight.cell = [&](int x, int y) {
                switch (plan.at(x, y)) {
                    case SiteCell::Wall: return SiteDressCell::Wall;
                    case SiteCell::Door: return SiteDressCell::Door;
                    case SiteCell::Floor: return SiteDressCell::Floor;
                    default: return SiteDressCell::Outside;
                }
            };
            sight.thing = [](int, int) { return std::string(); };
            sight.roofed = [&](int x, int y) { return sky[static_cast<size_t>(y * plan.width + x)] == 0; };
            std::map<std::pair<int, int>, int> ceilings;
            std::map<std::pair<int, int>, int> skins;
            for (const SiteDressPiece& p : dressSite(defs, name, CellRect{0, 0, plan.width, plan.height}, seed, sight)) {
                if (p.mesh.rfind("ST_", 0) != 0) {
                    CHECK(!p.overhead);
                    continue;
                }
                INFO(p.mesh);
                meshes.insert(p.mesh);
                CHECK(p.z == 0.0f);  // modelled at their own height
                const std::pair<int, int> c{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y))};
                const bool onWall = p.mesh.rfind("ST_Pipes", 0) == 0 || p.mesh.rfind("ST_Kick", 0) == 0 || p.mesh.rfind("ST_HullSide", 0) == 0 || p.mesh.rfind("ST_HullTorn", 0) == 0 ||
                                    p.mesh.rfind("ST_HullCorner", 0) == 0 || p.mesh.rfind("ST_HullInner", 0) == 0;
                CHECK(p.overhead != (onWall || p.mesh == "ST_HullDoor"));
                if (onWall) {  // these reach the floor or stand out from the wall: at the face of a wall, inside its cell
                    CHECK(plan.at(c.first, c.second) == SiteCell::Wall);
                }
                if (p.mesh == "ST_HullDoor") {
                    CHECK(plan.at(c.first, c.second) == SiteCell::Door);
                }
                if (p.mesh.rfind("ST_Beam", 0) == 0 && p.mesh.find("_End") != std::string::npos) {
                    CHECK(plan.at(c.first, c.second) == SiteCell::Wall);  // so its post never stands in a doorway
                }
                if (p.mesh.rfind("ST_Ceil", 0) == 0) {
                    ++ceilings[c];
                }
                if (p.mesh.rfind("ST_HullTop", 0) == 0 || p.mesh == "ST_HullEdge") {
                    ++skins[c];
                    CHECK(plan.at(c.first, c.second) != SiteCell::Outside);
                }
            }
            for (int y = 0; y < plan.height; ++y) {
                for (int x = 0; x < plan.width; ++x) {
                    if (plan.at(x, y) == SiteCell::Floor && sight.roofed(x, y)) {
                        CHECK(ceilings[{x, y}] == 1);  // no plain roof to be seen from inside
                    }
                    CHECK(ceilings[{x, y}] <= 1);
                    CHECK(skins[{x, y}] <= 1);
                }
            }
        }
        // Every piece the rules name is a model the update makes; and what a base asks for by style alone comes too.
        CHECK(meshes.size() >= 5);
    }
    CHECK(lamps > 100);
    CHECK(lit > lamps / 3);
    CHECK(lit < lamps);
}

TEST_CASE("sites: a style can dress any room, and pipes end where the wall does") {
    const DefDatabase& defs = *siteTestDefs();
    // A room of 6 x 4 with a door in its north wall and one wall sticking in from the south.
    const std::vector<std::string> room{"########", "#......#", "#......#", "#......#", "#...#..#", "####D###"};
    SiteDressSight sight;
    sight.cell = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= 8 || y >= 6) {
            return SiteDressCell::Outside;
        }
        const char c = room[static_cast<size_t>(5 - y)][static_cast<size_t>(x)];
        return c == '#' ? SiteDressCell::Wall : c == 'D' ? SiteDressCell::Door : SiteDressCell::Floor;
    };
    sight.thing = [](int, int) { return std::string(); };
    sight.roofed = [](int, int) { return true; };
    const auto count = [&](const std::vector<SiteDressPiece>& list, const std::string& mesh) {
        return std::count_if(list.begin(), list.end(), [&](const SiteDressPiece& p) { return p.mesh.rfind(mesh, 0) == 0; });
    };
    int pipes = 0;
    for (uint64_t seed = 0; seed < 40; ++seed) {
        const std::vector<SiteDressPiece> run = dressSite(defs, "PipesHeavy", CellRect{0, 0, 8, 6}, seed, sight);
        CHECK(count(run, "ST_PipesHeavy_End_L") == count(run, "ST_PipesHeavy_End_R"));
        pipes += static_cast<int>(run.size());
        for (const SiteDressPiece& p : run) {
            CHECK(sight.cell(static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y))) == SiteDressCell::Wall);
        }
    }
    CHECK(pipes > 100);
    const std::vector<SiteDressPiece> beams = dressSite(defs, "BeamsRust", CellRect{0, 0, 8, 6}, 3, sight);
    CHECK(count(beams, "ST_BeamRust_End") >= 2);
    CHECK(count(beams, "ST_BeamRust_End") % 2 == 0);
    CHECK(dressSite(defs, "NoSuchStyle", CellRect{0, 0, 8, 6}, 3, sight).empty());
}
