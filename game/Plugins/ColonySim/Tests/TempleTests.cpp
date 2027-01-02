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
#include "ColonySim/PlayerParty.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Rifts.h"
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

// Somebody of the colony's, there beside the main character.
Entity templeFriend(Sim& map, CellPos at) {
    const Entity e = map.things().spawn("Human", at);
    (void)map.things().registry().get_or_emplace<Colonist>(e);
    return e;
}

int templeOfSide(Sim& map, const char* side) {
    int n = 0;
    for (const auto [e, thing, health] : map.things().registry().view<const Thing, const Health>().each()) {
        n += thing.category == ThingCategory::Pawn && !health.dead && map.fighters().factionOf(e) == map.raids().factionId(side) ? 1 : 0;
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

TEST_CASE("great temple: the story's sixth chapter, from the old temple outside to everybody home again") {
    Sim colony(templeColony(7), templeDefs());
    TEMPLE_NEED(colony.world() != nullptr);
    std::vector<std::string> kept;
    colony.setSaveKeeper([&](const Sim& sim, const std::string& text) {
        kept.push_back(text);
        CHECK(saveSim(sim).size() > 1000);
    });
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
    CHECK(kept.size() == 1);
    CHECK(kept.back() == "before the bronze door");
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
    CHECK(templeUse(*map, "cradle")->again == false);
    CHECK(kept.size() == 2);
    CHECK(kept.back() == "before the mould");
    // The data can't be had before the mould has lit up.
    CHECK(templeTouch(colony, *map, "cradle"));
    CHECK(stepsDone() == 6);
    CHECK_FALSE(colony.quests().storyDone("Story_OpenEye"));

    // The ground opens near her, and insectoids climb out until it is over.
    templeRun(colony, 20);
    CHECK(map->rifts().all().size() == 3);
    for (const Rift& r : map->rifts().all()) {
        CHECK(r.def == "HiveBreach");
    }
    int most = 0;
    for (int i2 = 0; i2 < 40 && !map->rifts().all().empty(); ++i2) {
        templeRun(colony, 60);
        most = std::max(most, templeOfSide(*map, "Chitinid"));
    }
    MESSAGE("insectoids at once: " << most);
    CHECK(most >= 6);
    CHECK(most <= 30);
    CHECK(stepsDone() == 6);  // they still stand
    {
        SiteUse* mould = templeUse(*map, "cradle");
        std::string why;
        CHECK_FALSE(map->sites().use(templeHero(*map), mould->entity, why));
        CHECK_FALSE(why.empty());
    }
    std::vector<Entity> brood;
    for (const auto [e, thing, health] : map->things().registry().view<const Thing, const Health>().each()) {
        (void)health;
        if (thing.category == ThingCategory::Pawn && map->fighters().factionOf(e) == map->raids().factionId("Chitinid")) {
            brood.push_back(e);
        }
    }
    for (const Entity e : brood) {
        map->things().destroy(e);
    }
    templeRun(colony, 70);
    CHECK(stepsDone() == 7);

    // Three came along: one can't walk any more and one is dead.
    const CellPos by = cellOf(map->things().registry().get<Position>(templeHero(*map)));
    const Entity well = templeFriend(*map, CellPos{by.x + 1, by.y, 0});
    const Entity hurt = templeFriend(*map, CellPos{by.x + 2, by.y, 0});
    const Entity dead = templeFriend(*map, CellPos{by.x - 2, by.y, 0});
    templeRun(colony, 2);
    CHECK(well != kNoEntity);
    PartyMember& follower = map->things().registry().emplace<PartyMember>(well);  // one of the party, told to wait: comes home all the same
    follower.in = true;
    follower.order = PartyOrder::Wait;
    follower.to = by;
    Rng dice(5);
    const DefId gun = templeDefs()->idOf("DamageTypes", "Bullet");
    for (int shot = 0; shot < 200 && !map->things().registry().get<Health>(dead).dead; ++shot) {
        map->health().applyDamage(dead, gun, 20.0f, 0, dice);
        colony.step();
    }
    CHECK(map->things().registry().get<Health>(dead).dead);
    map->things().registry().get<Health>(hurt).bloodLoss = 0.7f;
    templeRun(colony, 2);
    CHECK(map->health().incapacitated(hurt));
    const auto people = [&](const Sim& where, int& lying, int& gone) {
        int n = 0;
        lying = gone = 0;
        for (const auto [e, colonist, health, pos] : where.things().registry().view<const Colonist, const Health, const Position>().each()) {
            (void)colonist;
            (void)pos;
            ++n;
            gone += health.dead ? 1 : 0;
            lying += !health.dead && where.health().incapacitated(e) ? 1 : 0;
        }
        return n;
    };
    int lyingBefore = 0;
    int deadBefore = 0;
    const int before = people(colony, lyingBefore, deadBefore);

    // Her hand in it once more: the data, and with that the way home begins.
    CHECK(templeTouch(colony, *map, "cradle"));
    CHECK(colony.quests().hasItem("MouldTelemetry"));
    templeRun(colony, 70);
    CHECK(stepsDone() == 8);
    CHECK_FALSE(colony.quests().storyDone("Story_OpenEye"));
    TEMPLE_NEED(colony.homeReturn() != nullptr);
    CHECK(templeHero(*map) != kNoEntity);

    // Saved and loaded while the picture goes black: it goes on the same.
    const FastTravelRules& rules = colony.fastTravelRules();
    while (colony.homeReturn() != nullptr && colony.homeReturn()->step < rules.returnWait + 10) {
        colony.step();
    }
    CHECK(rules.darkAt(0) == 0.0f);
    CHECK(rules.darkAt(rules.returnWait + rules.returnFade) == 1.0f);
    {
        const SaveLoadResult loaded = loadSim(saveSim(colony), templeDefs());
        INFO(loaded.error);
        TEMPLE_NEED(loaded.sim != nullptr);
        TEMPLE_NEED(loaded.sim->homeReturn() != nullptr);
        for (int i3 = 0; i3 < 150; ++i3) {
            loaded.sim->step();
            colony.step();
        }
        CHECK(loaded.sim->stateHash() == colony.stateHash());
        CHECK(templeHero(*loaded.sim) != kNoEntity);
    }
    TEMPLE_NEED(colony.homeReturn() != nullptr);  // still dark, and they are home
    CHECK(colony.homeReturn()->walked == 2);
    CHECK(colony.homeReturn()->carried == 1);
    CHECK(colony.homeReturn()->dead == 1);
    int lying = 0;
    int gone = 0;
    CHECK(people(colony, lying, gone) == before + 4);
    CHECK(lying == lyingBefore + 1);
    CHECK(gone == deadBefore + 1);
    CHECK(colony.controlledPawn() == templeHero(colony));
    int members = 0;
    for (const auto [e, member] : colony.things().registry().view<const PartyMember>().each()) {
        const Position& at = colony.things().registry().get<Position>(e);
        members += member.in && std::hypot(static_cast<float>(member.post.x) - at.x, static_cast<float>(member.post.y) - at.y) < 12.0f ? 1 : 0;  // it waits at home now
    }
    CHECK(members == 1);
    // Nobody on top of anybody.
    std::vector<Position> spots;
    for (const auto [e, colonist, pos] : colony.things().registry().view<const Colonist, const Position>().each()) {
        (void)e;
        (void)colonist;
        for (const Position& p : spots) {
            CHECK(std::hypot(p.x - pos.x, p.y - pos.y) > 0.5f);
        }
        spots.push_back(pos);
    }
    templeRun(colony, 400);
    CHECK(colony.homeReturn() == nullptr);
    CHECK(colony.quests().storyDone("Story_OpenEye"));
}

TEST_CASE("great temple: nothing in it can be carried home") {
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        CHECK(templePlanText(seed).find("\"loot\"") == std::string::npos);
    }
    for (const char* const kind : {"TempleHall", "TempleWings", "TempleTombs", "TempleEye", "TempleWhite"}) {
        const Def* def = templeDefs()->find("PlaceKinds", kind);
        TEMPLE_NEED(def != nullptr);
        CHECK(def->flag("bare"));
    }
}

TEST_CASE("quests: a checkpoint before you say yes to a fight, and the numbers that say who should come") {
    Sim colony(templeColony(7), templeDefs());
    templeRun(colony, 2);
    std::vector<std::string> kept;
    std::vector<uint8_t> save;
    colony.setSaveKeeper([&](const Sim& sim, const std::string& text) {
        kept.push_back(text);
        save = saveSim(sim);
    });
    std::string error;
    int fights = 0;
    for (const char* const kind : {"SupplyCache", "ConcordDeserters"}) {
        const Def* def = templeDefs()->find("Quests", kind);
        uint32_t id = 0;
        if (def == nullptr || !colony.quests().offerNow(kind, id, error)) {
            MESSAGE(std::string(kind) << " not offered: " << error);
            continue;
        }
        const auto find = [&](Sim& sim) { return std::find_if(sim.quests().state().quests.begin(), sim.quests().state().quests.end(), [&](const Quest& q) { return q.id == id; }); };
        const bool hard = find(colony)->points > 0.0f || find(colony)->effort >= 2;
        const size_t before = kept.size();
        QuestCommand yes;
        yes.action = "accept";
        yes.quest = id;
        colony.submit(yes);
        colony.step();
        CHECK(find(colony)->state != QuestState::Offered);
        CHECK(kept.size() == before + (hard ? 1 : 0));
        if (!hard) {
            continue;
        }
        ++fights;
        CHECK(kept.back().starts_with("before you said yes to"));
        // Loaded, the question is open again.
        const SaveLoadResult loaded = loadSim(save, templeDefs());
        INFO(loaded.error);
        TEMPLE_NEED(loaded.sim != nullptr);
        loaded.sim->step();
        CHECK(find(*loaded.sim)->state == QuestState::Offered);
    }
    CHECK(fights >= 1);

    for (const DefId id : templeDefs()->idsOfKind("Quests")) {
        const Def& def = templeDefs()->get(id);
        Quest quest;
        quest.kind = def.defName();
        quest.effort = static_cast<int>(def.integer("effort", 0));
        const QuestSystem::Advice advice = colony.quests().adviceOf(quest);
        INFO(def.defName());
        CHECK(advice.least <= advice.most);
        if (quest.effort > 0) {
            CHECK_FALSE(advice.who.empty());
            CHECK(advice.least >= 1);
        }
        if (quest.kind == "Story_OpenEye") {
            CHECK(advice.least == 5);
            CHECK(advice.most == 8);
            CHECK_FALSE(advice.text.empty());
        }
    }
}
