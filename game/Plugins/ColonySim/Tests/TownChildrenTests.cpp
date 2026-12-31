// The city's children (docs/design/town-children.md): few, in daily life, and out of reach of everything that acts on pawns.
#include "ColonySim/CityGround.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"
#include "ColonySim/TownChildren.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <type_traits>
#include <vector>

using namespace colony;

#define KIDS_NEED(...)                                     \
    do {                                                   \
        const bool kidsOk = static_cast<bool>(__VA_ARGS__); \
        CHECK(kidsOk);                                     \
        if (!kidsOk) {                                     \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> kidsDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A colony with its developer trip to the city made.
struct KidsTown {
    Sim colony;
    int tile = -1;
    Sim* map = nullptr;

    static SimSettings settings() {
        SimSettings s;
        s.seed = 42;
        s.mapSize = 64;
        s.scenario = "Crashlanded";
        s.world.enabled = true;
        return s;
    }
    void order(GodModeAction action, const std::string& text = std::string()) {
        GodModeCommand c;
        c.action = action;
        c.recipe = text;
        colony.submit(c);
        colony.step();
    }
    KidsTown() : colony(settings(), kidsDefs()) {
        if (colony.world() == nullptr) {
            return;
        }
        // The game begins at midnight; half past eight, a morning's sleep skipped, is when children are about.
        const_cast<GameTime&>(colony.time()).seconds += 8 * kSecondsPerHour + kSecondsPerHour / 2;
        tile = cityTile(*colony.world(), *kidsDefs());
        order(GodModeAction::SafeOn);
        order(GodModeAction::PeaceOn);
        order(GodModeAction::Travel, std::to_string(tile));
        map = colony.otherMap(tile);
    }
};

}  // namespace

// What the class can touch is decided by its signature: it gets the things and the trade system to read only.
static_assert(std::is_constructible_v<TownChildren, const Things&, Map&, const TradeSystem&, const DefDatabase&, const GameTime&, uint64_t>);

TEST_CASE("Town children: a few of them live in Thalassa, walk about, and never go where they shouldn't") {
    KidsTown town;
    KIDS_NEED(town.map != nullptr);
    KIDS_NEED(town.map->townChildren() != nullptr);
    CHECK(town.colony.townChildren() == nullptr);  // the colony has none
    const TownChildren& kids = *town.map->townChildren();
    MESSAGE(town.map->city()->doors.size() << " doors, " << kids.children().size() << " children");
    KIDS_NEED(kids.children().size() == 4);
    std::set<ChildDoing> seen;
    double walked = 0.0;
    int walls = 0;
    int astray = 0;
    int jumps = 0;
    int close = 0;
    int beside = 0;
    std::vector<TownChild> before = kids.children();
    Snapshot snap;
    // Which of the things they do comes first is chance: on until one has played too, three times as long at most.
    for (int i = 0; i < 24000 || (i < 72000 && seen.count(ChildDoing::Play) == 0); ++i) {
        town.colony.step();
        for (size_t k = 0; k < before.size(); ++k) {
            const TownChild& c = kids.children()[k];
            seen.insert(c.doing);
            if (c.doing != ChildDoing::Indoors) {
                const double d = std::hypot(c.x - before[k].x, c.y - before[k].y);
                walked += d;
                jumps += d > 0.16 ? 1 : 0;
                walls += town.map->map().walkable(CellPos{static_cast<int>(c.x), static_cast<int>(c.y), 0}) ? 0 : 1;
                astray += kids.offLimits(c.x, c.y) ? 1 : 0;
                if (c.doing == ChildDoing::WithAdult && town.map->things().spawned(c.adult)) {
                    const Position& at = town.map->things().registry().get<Position>(c.adult);
                    const float far = std::hypot(at.x - c.x, at.y - c.y);
                    beside += far < 1.6f ? 1 : 0;
                    close += far < 0.3f ? 1 : 0;
                }
            }
            before[k] = c;
        }
        if (i % 600 == 0) {
            town.map->writeSnapshot(snap);
            CHECK(snap.children.size() <= 4);
        }
    }
    MESSAGE("walked " << walked << " m, " << beside << " steps beside a grown-up, " << close << " too close, " << walls << " in walls, " << astray << " astray, hour "
                      << town.map->time().hourOfDay());
    CHECK(walked > 100.0);
    CHECK(beside > 300);
    CHECK(close < beside / 20);
    CHECK(walls == 0);
    CHECK(astray < 60);
    CHECK(jumps == 0);
    CHECK(seen.count(ChildDoing::WithAdult) == 1);
    CHECK(seen.count(ChildDoing::Play) == 1);
}

TEST_CASE("Town children: home for the night, and indoors at once when something happens") {
    KidsTown town;
    KIDS_NEED(town.map != nullptr);
    const DefDatabase& defs = *kidsDefs();
    GameTime time;
    time.seconds = 10 * kSecondsPerHour;
    TownChildren kids(town.map->things(), const_cast<Map&>(town.map->map()), town.map->trade(), defs, time, 5);
    kids.setCity(*town.map->city());
    KIDS_NEED(!kids.children().empty());
    const auto outside = [&] {
        size_t n = 0;
        for (const TownChild& c : kids.children()) {
            n += c.doing != ChildDoing::Indoors ? 1 : 0;
        }
        return n;
    };
    std::vector<Event> events;
    const auto run = [&](int steps) {
        for (int i = 0; i < steps; ++i) {
            kids.step(events, 0);
            events.clear();
            ++time.steps;
        }
    };
    CHECK(outside() == 0);
    run(1300);
    CHECK(outside() == kids.children().size());

    // A shot near one of them: all run for a door, and stay in while it goes on.
    Event shot;
    shot.type = EventType::ShotFired;
    for (const TownChild& c : kids.children()) {
        shot.x = c.x + 20.0f;
        shot.y = c.y;
    }
    events.push_back(shot);
    run(1);
    for (const TownChild& c : kids.children()) {
        CHECK((c.doing == ChildDoing::Shelter || c.doing == ChildDoing::Indoors));  // one at its own door is in at once
        CHECK(c.adult == kNoEntity);
    }
    run(40 * 30);
    CHECK(outside() == 0);
    std::vector<TownChildView> seen;
    kids.view(seen);
    CHECK(seen.empty());
    for (int i = 0; i < 6; ++i) {
        events.push_back(shot);
        run(60 * 30);
        CHECK(outside() == 0);
    }
    size_t out = 0;
    for (int i = 0; i < 40 && out == 0; ++i) {  // each has its own time to come out, and goes in again between
        run(10 * 30);
        out = outside();
    }
    CHECK(out > 0);  // quiet again

    // Evening: everybody in, and nobody out before morning.
    time.seconds = 19 * kSecondsPerHour;
    run(150 * 30);
    CHECK(outside() == 0);
    run(300 * 30);
    CHECK(outside() == 0);
}

TEST_CASE("Town children: no pawn, so nothing that acts on pawns can reach one, and the game never notices them") {
    KidsTown town;
    KIDS_NEED(town.map != nullptr);
    town.colony.stepMany(1500);
    Snapshot snap;
    town.map->writeSnapshot(snap);
    KIDS_NEED(!snap.children.empty());
    // Every person there is, is grown up.
    int people = 0;
    for (const Sim* sim : {static_cast<const Sim*>(&town.colony), static_cast<const Sim*>(town.map)}) {
        for (const auto [e, who] : sim->things().registry().view<const Colonist>().each()) {
            (void)e;
            CHECK(who.age >= kAdultAge);
            ++people;
        }
    }
    CHECK(people > 60);
    // Nobody for sale, no guest and no fighter stands where a child does: no thing of the game is one.
    for (const Visit& v : town.map->trade().state().visits) {
        for (const Entity m : v.members) {
            const Colonist* who = town.map->things().registry().try_get<Colonist>(m);
            KIDS_NEED(who != nullptr);
            CHECK(who->age >= kAdultAge);
        }
    }
    // They leave no trace in the state: two runs of which one is saved and loaded, which sends the children indoors, stay the same.
    const SaveLoadResult loaded = loadSim(saveSim(town.colony), kidsDefs());
    INFO(loaded.error);
    KIDS_NEED(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == town.colony.stateHash());
    for (int i = 0; i < 900; ++i) {
        town.colony.step();
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == town.colony.stateHash());
}

TEST_CASE("Adults only: no pawn is ever made or loaded under 18, and no rule can say otherwise") {
    const DefDatabase& defs = *kidsDefs();
    std::string error;
    for (const int asked : {1, 8, 17}) {
        ColonistGenOptions options;
        options.age = asked;
        Colonist made;
        KIDS_NEED(generateColonist(defs, 7, false, made, error, options));
        CHECK(made.age == kAdultAge);
    }
    for (uint64_t seed = 1; seed <= 200; ++seed) {
        Colonist made;
        KIDS_NEED(generateColonist(defs, seed, false, made, error));
        CHECK(made.age >= kAdultAge);
    }

    // A tampered record: shut out of everything between people while it is there, an adult again once the game is loaded.
    SimSettings s = KidsTown::settings();
    s.world.enabled = false;
    Sim sim(s, kidsDefs());
    entt::registry& reg = const_cast<entt::registry&>(sim.things().registry());
    std::vector<Entity> all;
    for (const auto [e, who] : reg.view<Colonist>().each()) {
        (void)who;
        all.push_back(e);
    }
    KIDS_NEED(all.size() >= 2);
    const Entity young = all[0];
    const Entity other = all[1];
    reg.get<Colonist>(young).age = 12;
    CHECK_FALSE(sim.social().romanceAllowed(young, other));
    CHECK_FALSE(sim.social().romanceAllowed(other, young));
    CHECK_FALSE(sim.social().freeAdult(young));
    CHECK(sim.social().libido(young) < 0.0f);
    CHECK_FALSE(sim.social().interact(other, young, "RomanceAttempt", 1, error));
    const SaveLoadResult loaded = loadSim(saveSim(sim), kidsDefs());
    INFO(loaded.error);
    KIDS_NEED(loaded.sim != nullptr);
    for (const auto [e, who] : loaded.sim->things().registry().view<const Colonist>().each()) {
        (void)e;
        CHECK(who.age >= kAdultAge);
    }
}
