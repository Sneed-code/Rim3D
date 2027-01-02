// Feasts, weddings, harvest suppers and holidays (docs/design/gatherings.md).
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Drugs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Gatherings.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony;

// Exceptions are off, so doctest's REQUIRE can't be used: check, and leave the test on failure.
#define GAT_REQUIRE(...)                  \
    do {                                   \
        const bool gatOk = (__VA_ARGS__); \
        CHECK(gatOk);                      \
        if (!gatOk) {                      \
            return;                        \
        }                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> gatDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// Six people, a table with chairs, twenty fine meals and some beer, from ten in the morning.
struct GatFixture {
    Sim sim;
    std::vector<Entity> people;
    Entity table = kNoEntity;

    explicit GatFixture(int count = 6, bool food = true) : sim(settings(), gatDefs()) {
        for (int y = 0; y < sim.map().height(); ++y) {
            for (int x = 0; x < sim.map().width(); ++x) {
                sim.plants().remove(CellPos{x, y, 0});
            }
        }
        sim.gatherings().rules().mishapChance = 0.0f;
        table = sim.things().spawn("Table2x2", CellPos{30, 30, 0});
        for (const CellPos c : {CellPos{29, 30, 0}, CellPos{29, 31, 0}, CellPos{32, 30, 0}, CellPos{32, 31, 0}}) {
            sim.things().spawn("DiningChair", c);
        }
        for (int i = 0; i < count; ++i) {
            people.push_back(person(CellPos{20 + 2 * i, 24, 0}, i));
        }
        if (food) {
            stock(20, 12);
        }
        const int64_t ten = 10 * kSecondsPerHour;
        sim.stepMany((ten - sim.time().seconds % kSecondsPerDay + kSecondsPerDay) % kSecondsPerDay);
    }
    static SimSettings settings() {
        SimSettings s;
        s.seed = 21;
        s.mapSize = 64;
        s.wildAnimals = 0;
        s.flatMap = true;
        s.checkpointEvery = 0;
        return s;
    }
    void stock(int meals, int beers) {
        for (int at = 0; meals > 0; ++at, meals -= 10) {
            sim.things().spawn("MealFine", CellPos{24 + at, 36, 0}, std::min(10, meals));
        }
        if (beers > 0) {
            sim.things().spawn("Beer", CellPos{24, 38, 0}, beers);
        }
    }
    entt::registry& reg() { return sim.things().registry(); }
    GatheringSystem& party() { return sim.gatherings(); }
    Entity person(CellPos cell, int i) {
        const Entity pawn = sim.things().spawn("Human", cell);
        sim.jobs().addWorker(pawn);
        reg().emplace_or_replace<PawnLooks>(pawn);  // without looks nobody plays a motion
        static const char* const names[] = {"Oda", "Bram", "Petra", "Joss", "Wilma", "Ferdy", "Agnes", "Milo"};
        Colonist c;
        c.firstName = names[static_cast<size_t>(i) % 8];
        c.lastName = "Sorrel";
        c.age = 28 + i;
        c.female = i % 2 == 0;
        c.skills.push_back(SkillRecord{"Social", 4 + i, Passion::None, 0.0f, false});
        c.skills.push_back(SkillRecord{"Artistic", i == 3 ? 9 : 0, Passion::None, 0.0f, false});
        c.skills.push_back(SkillRecord{"Plants", i == 1 ? 12 : 2, Passion::None, 0.0f, false});
        reg().emplace_or_replace<Colonist>(pawn, c);
        sim.step();
        Social& social = reg().get_or_emplace<Social>(pawn);
        social.nextTalk = sim.time().seconds + 1000 * kSecondsPerDay;
        social.nextLovin = social.nextTalk;
        return pawn;
    }
    void likes(Entity a, Entity b, float how) {
        const int64_t until = sim.time().seconds + 100 * kSecondsPerDay;
        reg().get<Social>(a).memories.push_back(OpinionMemory{b, "test", how, until});
        reg().get<Social>(b).memories.push_back(OpinionMemory{a, "test", how, until});
    }
    // Fed, rested and up.
    void fresh() {
        for (const Entity p : people) {
            if (Needs* needs = reg().valid(p) ? reg().try_get<Needs>(p) : nullptr) {
                needs->food = 0.7f;
                needs->rest = 1.0f;
            }
        }
    }
    bool order(GatheringCommand command) {
        sim.submit(std::move(command));
        sim.step();
        return std::none_of(sim.events().begin(), sim.events().end(), [](const Event& e) { return e.type == EventType::CommandFailed; });
    }
    template <typename F>
    bool runUntil(int64_t limit, F done) {
        for (int64_t i = 0; i < limit; ++i) {
            if (done()) {
                return true;
            }
            if (i % kSecondsPerHour == 0) {
                fresh();
            }
            sim.step();
        }
        return done();
    }
    bool until(GatherState state, int64_t limit = 2 * kSecondsPerDay) {
        return runUntil(limit, [&] { return party().current() != nullptr && party().current()->state == state; });
    }
    bool thought(Entity pawn, const std::string& def) {
        const std::vector<ThoughtView> all = sim.mood().thoughts(pawn, sim.time().seconds);
        return std::any_of(all.begin(), all.end(), [&](const ThoughtView& t) { return t.def == def; });
    }
};

const char* const kGatOutcomes[] = {"GatheringSour", "GatheringFlat", "GatheringGood", "GatheringGreat"};

}  // namespace

TEST_CASE("Gatherings: a feast is called, the table is laid and hung by the colonists, held, and remembered") {
    GatFixture f;
    CHECK(f.party().whyNot("Feast").empty());
    GAT_REQUIRE(f.order(GatheringCommand{GatheringAction::Plan, 0, "Feast", "", kNoEntity, false}));
    GAT_REQUIRE(f.party().state().book.size() == 1);
    const uint32_t id = f.party().state().book.front().id;
    CHECK(f.party().state().book.front().startAt % kSecondsPerDay == 18 * kSecondsPerHour);
    CHECK(f.party().state().book.front().site == f.table);
    CHECK_FALSE(f.order(GatheringCommand{GatheringAction::Plan, 0, "Feast", "", kNoEntity, false}));  // one at a time
    CHECK_FALSE(f.party().holds());

    GAT_REQUIRE(f.until(GatherState::Preparing));
    GAT_REQUIRE(f.until(GatherState::Underway));
    const Gathering* g = f.party().current();
    CHECK(g->mealsWanted == 6);
    int meals = 0;
    for (const GatherFood& food : g->laid) {
        meals += food.def == "MealFine" ? food.count : 0;
    }
    CHECK(meals == 6);
    CHECK(g->polesUp == static_cast<int>(g->poles.size()));
    CHECK(g->poles.size() >= 4);
    CHECK(f.sim.homeBusy());
    CHECK(f.sim.eventsHeld());

    // Everybody has a place of their own, and gets there.
    std::set<GatherAct> acts;
    bool seated = false;
    bool pairs = false;
    bool music = false;
    int most = 0;
    GAT_REQUIRE(f.runUntil(6 * kSecondsPerHour, [&] {
        const Gathering* now = f.party().current();
        if (now == nullptr || now->state != GatherState::Underway) {
            return true;
        }
        if (now->act >= 0) {
            acts.insert(f.party().actNow());
        }
        std::set<std::pair<int, int>> cells;
        for (const GatherPlace& p : now->places) {
            cells.insert({p.cell.x, p.cell.y});
            seated = seated || (f.sim.map().buildingAt(p.cell) != kNoEntity && f.sim.jobs().atItsPlace(p.who));
            pairs = pairs || (p.with != kNoEntity && f.party().placeOf(p.with) != nullptr && f.party().placeOf(p.with)->with == p.who);
            music = music || p.role == GatherRole::Musician;
        }
        CHECK(cells.size() == now->places.size());
        most = std::max(most, static_cast<int>(now->came.size()));
        return false;
    }));
    CHECK(acts == std::set<GatherAct>{GatherAct::Eat, GatherAct::Dance, GatherAct::Mingle});
    CHECK(seated);
    CHECK(pairs);
    CHECK(music);
    CHECK(most == 6);

    GAT_REQUIRE(f.party().state().past.size() == 1);
    const PastGathering& past = f.party().state().past.back();
    CHECK(past.id == id);
    CHECK(past.people == 6);
    CHECK(past.outcome != GatherOutcome::None);
    CHECK_FALSE(past.lines.empty());
    CHECK_FALSE(f.party().holds());
    for (const Entity p : f.people) {
        CHECK(f.thought(p, kGatOutcomes[static_cast<int>(past.outcome) - 1]));
    }
    // Two hours and a half or so, not the whole night.
    CHECK(f.sim.time().hourOfDay() >= 20);
    CHECK(f.sim.time().hourOfDay() <= 21);
    // They are free again at once, and the next feast has to wait.
    f.sim.stepMany(200);
    CHECK(std::none_of(f.people.begin(), f.people.end(), [&](Entity p) { return f.reg().get<Worker>(p).job.type == JobType::Party; }));
    CHECK_FALSE(f.party().whyNot("Feast").empty());
    GAT_REQUIRE(f.runUntil(kSecondsPerDay, [&] { return f.party().state().book.empty(); }));
}

TEST_CASE("Gatherings: without food a feast is put off, then given up") {
    GatFixture f(4, false);
    GAT_REQUIRE(f.order(GatheringCommand{GatheringAction::Plan, 0, "Feast", "", kNoEntity, false}));
    GAT_REQUIRE(f.runUntil(5 * kSecondsPerDay, [&] { return f.party().state().book.empty(); }));
    CHECK(f.party().state().past.empty());
    CHECK(f.party().state().lastAt == -1);  // it doesn't count
    CHECK(f.sim.time().day() == 2);
}

TEST_CASE("Gatherings: nobody sits down to a feast in a killing frost") {
    GatFixture f;
    GAT_REQUIRE(f.order(GatheringCommand{GatheringAction::Plan, 0, "Feast", "", kNoEntity, false}));
    GAT_REQUIRE(f.until(GatherState::Preparing));
    f.sim.setOutdoorOverride(-20.0f);
    const int64_t day = f.sim.time().day();
    bool held = false;
    GAT_REQUIRE(f.runUntil(kSecondsPerDay, [&] {
        held = held || (f.party().current() != nullptr && f.party().current()->state == GatherState::Underway);
        return held || f.party().state().book.empty() || f.party().state().book.front().startAt / kSecondsPerDay > day;
    }));
    CHECK_FALSE(held);
    CHECK(f.party().state().past.empty());
}

TEST_CASE("Gatherings: called off, the meals go back and the couple is married all the same") {
    GatFixture f;
    f.reg().get<Social>(f.people[0]).bonds.push_back(Bond{BondKind::Lover, f.people[1], 0});
    f.reg().get<Social>(f.people[1]).bonds.push_back(Bond{BondKind::Lover, f.people[0], 0});
    f.likes(f.people[0], f.people[1], 90.0f);
    std::string error;
    CHECK(f.party().engaged(f.people[0], f.people[1]));
    CHECK(f.party().engaged(f.people[1], f.people[0]));  // the same wedding
    GAT_REQUIRE(f.party().state().book.size() == 1);
    CHECK(f.sim.social().bondBetween(f.people[0], f.people[1])->kind == BondKind::Lover);
    GAT_REQUIRE(f.runUntil(2 * kSecondsPerDay, [&] {
        const Gathering* g = f.party().current();
        return g != nullptr && !g->laid.empty();
    }));
    const auto meals = [&] {
        int n = 0;
        for (const auto [e, thing, stack] : f.reg().view<const Thing, const StackCount>().each()) {
            n += gatDefs()->get(thing.def).defName() == "MealFine" ? stack.count : 0;
        }
        for (const Gathering& g : f.party().state().book) {
            for (const GatherFood& food : g.laid) {
                n += food.def == "MealFine" ? food.count : 0;
            }
        }
        return n;
    };
    const int before = meals();
    GAT_REQUIRE(f.party().callOff(f.party().state().book.front().id, error));
    CHECK(meals() == before);
    CHECK(f.sim.social().bondBetween(f.people[0], f.people[1])->kind == BondKind::Spouse);
    CHECK(f.thought(f.people[0], "GotMarried"));
}

TEST_CASE("Gatherings: an accepted proposal waits for the wedding, and the two are married at the vows") {
    GatFixture f;
    const Entity a = f.people[0];
    const Entity b = f.people[1];
    f.reg().get<Social>(a).bonds.push_back(Bond{BondKind::Lover, b, 0});
    f.reg().get<Social>(b).bonds.push_back(Bond{BondKind::Lover, a, 0});
    f.likes(a, b, 90.0f);
    std::string error;
    GAT_REQUIRE(f.sim.social().interact(a, b, "MarriageProposal", 1, error));
    CHECK(f.sim.social().bondBetween(a, b)->kind == BondKind::Lover);
    GAT_REQUIRE(f.party().state().book.size() == 1);
    CHECK_FALSE(f.sim.social().interact(b, a, "MarriageProposal", 1, error));  // asked and answered
    GAT_REQUIRE(f.until(GatherState::Underway, 3 * kSecondsPerDay));
    GAT_REQUIRE(f.runUntil(3 * kSecondsPerHour, [&] { return f.party().actNow() == GatherAct::Vows && f.party().current()->act == 0; }));
    CHECK(f.party().placeOf(a) != nullptr);
    CHECK(f.party().placeOf(a)->role == GatherRole::Couple);
    CHECK(f.party().placeOf(a)->with == b);
    GAT_REQUIRE(f.until(GatherState::Clearing));
    CHECK(f.sim.social().bondBetween(a, b)->kind == BondKind::Spouse);
    CHECK(f.sim.social().stats().weddings == 1);
    CHECK((f.thought(a, "WeddingParty") || f.thought(a, "WeddingPartyHarem")));
    CHECK(f.thought(f.people[2], "AttendedWedding"));
    CHECK_FALSE(f.thought(a, "AttendedWedding"));
}

TEST_CASE("Gatherings: cold feet at the vows end it, and them") {
    GatFixture f;
    const Entity a = f.people[0];
    const Entity b = f.people[1];
    f.reg().get<Social>(a).bonds.push_back(Bond{BondKind::Lover, b, 0});
    f.reg().get<Social>(b).bonds.push_back(Bond{BondKind::Lover, a, 0});
    f.party().rules().coldFeetBelow = 101.0f;
    f.party().rules().coldFeetChance = 1.0f;
    GAT_REQUIRE(f.party().engaged(a, b));
    GAT_REQUIRE(f.until(GatherState::Clearing, 3 * kSecondsPerDay));
    CHECK(f.sim.social().bondBetween(a, b)->kind == BondKind::ExLover);
    CHECK(f.sim.social().stats().weddings == 0);
    CHECK((f.thought(a, "LeftAtTheVows") || f.thought(b, "LeftAtTheVows")));
    CHECK((f.thought(a, "WalkedOut") || f.thought(b, "WalkedOut")));
    CHECK_FALSE(f.thought(f.people[2], "AttendedWedding"));
    CHECK(f.party().state().past.back().outcome == GatherOutcome::Sour);
}

TEST_CASE("Gatherings: enemies end it at once, and nothing is held while they are about") {
    GatFixture f;
    GAT_REQUIRE(f.order(GatheringCommand{GatheringAction::Now, 0, "Feast", "", kNoEntity, false}));
    GAT_REQUIRE(f.runUntil(2 * kSecondsPerHour, [&] { return f.party().current() != nullptr && f.party().current()->act >= 0; }));
    const Entity enemy = f.sim.things().spawn("Human", CellPos{4, 4, 0});
    f.reg().emplace_or_replace<Faction>(enemy, Faction{2});
    f.reg().emplace_or_replace<Fighter>(enemy);
    GAT_REQUIRE(f.runUntil(200, [&] { return f.party().current() == nullptr || f.party().current()->state == GatherState::Clearing; }));
    CHECK_FALSE(f.party().holds());
    CHECK(std::none_of(f.people.begin(), f.people.end(), [&](Entity p) {
        const Worker* w = f.reg().try_get<Worker>(p);
        return w != nullptr && w->job.type == JobType::Party;
    }));
    CHECK(f.party().state().past.back().outcome == GatherOutcome::None);
}

TEST_CASE("Gatherings: each holiday comes round once a year, a day's notice ahead") {
    GatFixture f;
    std::vector<std::pair<int, const GatherKind*>> ahead = f.party().holidaysAhead();
    GAT_REQUIRE(ahead.size() == 3);
    CHECK(ahead[0].second->defName == "BucketDay");
    CHECK(ahead[0].first == 22);
    CHECK(ahead[1].second->defName == "CountNight");
    CHECK(ahead[2].second->defName == "DentDay");
    CHECK(ahead[2].first == 60);
    // Every one of them runs from beginning to end, with its own acts and thoughts.
    for (const auto& [kind, mark] : {std::pair<std::string, std::string>{"BucketDay", "Soaked"}, {"CountNight", ""}, {"DentDay", "BestDent"}, {"HarvestSupper", "HonouredAtSupper"}}) {
        CAPTURE(kind);
        const size_t before = f.party().state().past.size();
        GAT_REQUIRE(f.order(GatheringCommand{GatheringAction::Now, 0, kind, "", kNoEntity, false}));
        GAT_REQUIRE(f.runUntil(6 * kSecondsPerHour, [&] { return f.party().state().past.size() > before; }));
        CHECK(f.party().state().past.back().kind == kind);
        CHECK(f.party().state().past.back().outcome != GatherOutcome::None);
        if (!mark.empty()) {
            CHECK(std::any_of(f.people.begin(), f.people.end(), [&](Entity p) { return f.thought(p, mark); }));
        }
        f.reg().get<Needs>(f.people[0]).rest = 1.0f;
    }
}

TEST_CASE("Gatherings: a holiday goes in the book the day before, unless the player has switched them off") {
    for (const bool on : {true, false}) {
        CAPTURE(on);
        GatFixture f(4);
        GAT_REQUIRE(f.order(GatheringCommand{GatheringAction::Option, 0, "holidays", "", kNoEntity, on}));
        const int64_t eve = 21 * kSecondsPerDay + 9 * kSecondsPerHour;
        // Straight to the day before, as a save from then would be.
        GAT_REQUIRE(f.sim.time().seconds < eve);
        const_cast<GameTime&>(f.sim.time()).seconds = eve;
        f.sim.stepMany(2 * kSecondsPerHour);
        CHECK(f.party().state().book.size() == (on ? 1 : 0));
        if (on) {
            CHECK(f.party().state().book.front().kind == "BucketDay");
            CHECK(f.party().state().book.front().startAt == 22 * kSecondsPerDay + 14 * kSecondsPerHour);
        }
    }
}

TEST_CASE("Gatherings: guests are asked, come, are fed and think better of us; or worse") {
    GatFixture f;
    f.stock(10, 6);
    std::vector<std::string> friends = f.party().friendsToAsk();
    if (friends.empty()) {
        std::string ignored;
        for (const DefId id : gatDefs()->idsOfKind("Factions")) {
            const Def& d = gatDefs()->get(id);
            if (d.flag("canVisit") && !f.sim.trade().hostile(d.defName())) {
                f.sim.trade().adjustGoodwill(d.defName(), 40.0f, ignored);
                break;
            }
        }
        friends = f.party().friendsToAsk();
    }
    GAT_REQUIRE(!friends.empty());
    GAT_REQUIRE(f.order(GatheringCommand{GatheringAction::Plan, 0, "Feast", friends.front(), kNoEntity, false}));
    const float before = f.sim.trade().goodwill(friends.front());
    // Only a good evening, for the test.
    f.party().rules().weights[0] = f.party().rules().weights[1] = f.party().rules().weights[3] = 0.0f;
    GAT_REQUIRE(f.runUntil(kSecondsPerDay, [&] { return f.party().current() != nullptr && f.party().current()->visit != 0; }));
    CHECK(f.party().holds());  // nothing else is sent once they are on their way in
    const uint32_t visit = f.party().current()->visit;
    GAT_REQUIRE(f.until(GatherState::Underway));
    bool guestPlaced = false;
    GAT_REQUIRE(f.runUntil(6 * kSecondsPerHour, [&] {
        const Gathering* g = f.party().current();
        for (const GatherPlace& p : g->places) {
            guestPlaced = guestPlaced || (f.reg().valid(p.who) && f.reg().all_of<Visitor>(p.who) && g->act >= 0);
        }
        return g->state == GatherState::Clearing;
    }));
    CHECK(guestPlaced);
    CHECK(f.sim.trade().goodwill(friends.front()) > before);
    CHECK(f.party().state().past.back().guests > 0);
    CHECK(f.party().state().past.back().faction == friends.front());
    // And they go home.
    GAT_REQUIRE(f.runUntil(8 * kSecondsPerHour, [&] { return f.sim.trade().find(visit) == nullptr; }));
}

TEST_CASE("Gatherings: each thing that can go wrong does, once, and is written down") {
    for (const std::string key : {"brawl", "badpot", "table", "cups"}) {
        CAPTURE(key);
        GatFixture f;
        f.likes(f.people[2], f.people[3], -90.0f);
        f.party().rules().mishapChance = 1.0f;
        for (GatherMishap& m : f.party().rules().mishaps) {
            m.weight = m.key == key ? 1.0f : 0.0f;
        }
        GAT_REQUIRE(f.order(GatheringCommand{GatheringAction::Now, 0, "Feast", "", kNoEntity, false}));
        bool sick = false;
        GAT_REQUIRE(f.runUntil(6 * kSecondsPerHour, [&] {
            sick = sick || std::any_of(f.people.begin(), f.people.end(), [&](Entity p) {
                return f.sim.health().diseaseSeverity(p, f.sim.health().diseaseId("FoodPoisoning")) > 0.0f;
            });
            return !f.party().state().past.empty();
        }));
        CHECK(sick == (key == "badpot"));
        CHECK(f.party().state().book.front().mishap == key);
        CHECK(f.party().state().past.back().lines.size() >= 3);
    }
}

TEST_CASE("Gatherings: a save in the middle of any of it runs on the same, and so does a replay") {
    GatFixture f;
    const auto same = [&](int steps) {
        const std::vector<uint8_t> bytes = saveSim(f.sim);
        SaveLoadResult loaded = loadSim(bytes, gatDefs());
        CHECK(loaded.error.empty());
        if (loaded.sim == nullptr) {
            return false;
        }
        loaded.sim->gatherings().rules() = f.party().rules();
        CHECK(loaded.sim->stateHash() == f.sim.stateHash());
        f.sim.stepMany(steps);
        loaded.sim->stepMany(steps);
        CHECK(loaded.sim->stateHash() == f.sim.stateHash());
        CHECK(loaded.sim->gatherings().state().past.size() == f.party().state().past.size());
        return true;
    };
    GAT_REQUIRE(f.order(GatheringCommand{GatheringAction::Plan, 0, "Feast", "", kNoEntity, false}));
    GAT_REQUIRE(same(1000));
    GAT_REQUIRE(f.runUntil(kSecondsPerDay, [&] { return f.party().current() != nullptr && !f.party().current()->laid.empty(); }));
    GAT_REQUIRE(same(1000));
    // With a meal in somebody's hands.
    GAT_REQUIRE(f.until(GatherState::Underway));
    GAT_REQUIRE(same(1500));
    GAT_REQUIRE(f.runUntil(6 * kSecondsPerHour, [&] { return f.party().actNow() == GatherAct::Dance; }));
    GAT_REQUIRE(same(3000));
    GAT_REQUIRE(same(8000));
    CHECK(f.party().state().past.size() == 1);
}

TEST_CASE("Gatherings: the picture has the poles, the plates and what everybody does") {
    GatFixture f;
    Snapshot shot;
    f.sim.writeSnapshot(shot);
    CHECK(shot.gathering.id == 0);
    GAT_REQUIRE(f.order(GatheringCommand{GatheringAction::Now, 0, "Feast", "", kNoEntity, false}));
    GAT_REQUIRE(f.runUntil(2 * kSecondsPerHour, [&] { return f.party().current() != nullptr && f.party().current()->act == 0; }));
    f.sim.stepMany(300);
    f.sim.writeSnapshot(shot);
    CHECK(shot.gathering.id != 0);
    CHECK(shot.gathering.underway);
    CHECK(shot.gathering.poles.size() >= 4);
    CHECK(shot.gathering.poles.front().next == 1);
    CHECK(shot.gathering.plates.size() >= 6);
    const auto playing = [&](const char* motion) {
        const DefId def = gatDefs()->idOf("Motions", motion);
        return std::count_if(shot.motions.begin(), shot.motions.end(), [&](const MotionView& m) { return m.def == def; });
    };
    CHECK(playing("PartyEatSeated") >= 3);
    CHECK(playing("PartyEatOnFeet") >= 1);
    GAT_REQUIRE(f.runUntil(6 * kSecondsPerHour, [&] { return f.party().actNow() == GatherAct::Dance; }));
    f.sim.stepMany(300);
    f.sim.writeSnapshot(shot);
    CHECK(playing("PartyMusic") == 1);
    CHECK(playing("PartyDancePair") >= 2);
    CHECK(playing("PartyDancePair") + playing("PartyDance") + playing("PartyDanceTwist") + playing("PartyDanceKick") + playing("PartyCheer") >= 4);
    GAT_REQUIRE(f.runUntil(6 * kSecondsPerHour, [&] { return f.party().actNow() == GatherAct::Mingle && f.party().current()->act == 2; }));
    f.sim.stepMany(300);
    f.sim.writeSnapshot(shot);
    CHECK(playing("PartyChat") >= 2);
}

TEST_CASE("Gatherings: at a dance without a chair someone plays the flute on their feet, one juggles, and a couple dances close every second tune") {
    GatFixture f(8);
    std::vector<Entity> chairs;
    for (const Entity e : f.reg().view<Position>()) {
        const Thing* t = f.reg().try_get<Thing>(e);
        if (t != nullptr && f.sim.defs().get(t->def).defName() == "DiningChair") chairs.push_back(e);
    }
    for (const Entity e : chairs) f.sim.things().destroy(e);
    f.reg().get<Social>(f.people[4]).bonds.push_back(Bond{BondKind::Lover, f.people[5], 0});
    f.reg().get<Social>(f.people[5]).bonds.push_back(Bond{BondKind::Lover, f.people[4], 0});
    f.likes(f.people[4], f.people[5], 60.0f);
    for (const int i : {1, 2}) {
        for (SkillRecord& skill : f.reg().get<Colonist>(f.people[static_cast<size_t>(i)]).skills) {
            if (skill.def == "Artistic") skill.level = 5;
        }
    }
    GAT_REQUIRE(f.order(GatheringCommand{GatheringAction::Now, 0, "Feast", "", kNoEntity, false}));
    GAT_REQUIRE(f.runUntil(12 * kSecondsPerHour, [&] { return f.party().actNow() == GatherAct::Dance; }));
    f.sim.stepMany(300);
    Snapshot shot;
    int flute = 0, juggles = 0, slow = 0, quick = 0, samples = 0, wrong = 0;
    for (int i = 0; i < 24 && f.party().actNow() == GatherAct::Dance; ++i) {
        f.sim.stepMany(120);
        f.sim.writeSnapshot(shot);
        ++samples;
        for (const ThingView& v : shot.things) {
            if (v.motion < 0) continue;
            const MotionView& m = shot.motions[static_cast<size_t>(v.motion)];
            const std::string name = f.sim.defs().get(m.def).defName();
            flute += name == "PartyFlute";
            juggles += name == "PartyJuggle";
            const bool couple = v.id == f.people[4] || v.id == f.people[5];
            slow += name == "SlowDance";
            quick += name == "PartyDancePair" && couple;
            wrong += name == "SlowDance" && !couple;
        }
    }
    CAPTURE(samples);
    CHECK(flute > 0);
    CHECK(juggles > 0);
    CHECK(slow > 1);
    CHECK(quick > 1);
    CHECK(wrong == 0);
}
