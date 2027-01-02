#include "ColonySim/Apparel.h"
#include "ColonySim/Burials.h"
#include "ColonySim/Caller.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Customs.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony;

// What factions believe (docs/design/customs.md), and the Party Line with the thing that rings (docs/design/party-line.md).

#define CUST_REQUIRE(...)                                   \
    do {                                                    \
        const bool custOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                 \
        CHECK(custOk);                                      \
        if (!custOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> custDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        for (const std::string& e : errors) {
            MESSAGE(e);
        }
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A flat map with the usual three colonists. `day` of the year, `hour` of that day.
std::unique_ptr<Sim> custSim(int day, int hour, bool people = true, uint64_t seed = 7) {
    SimSettings s;
    s.seed = seed;
    s.mapSize = 128;
    s.flatMap = true;
    s.startSecond = day * kSecondsPerDay + hour * kSecondsPerHour;
    if (people) {
        s.scenario = "Crashlanded";
    }
    return std::make_unique<Sim>(s, custDefs());
}

std::vector<Entity> custPeople(Sim& sim) {
    std::vector<Entity> out;
    for (const auto [pawn, colonist, worker] : sim.things().registry().view<const Colonist, const Worker>().each()) {
        if (!colonist.protagonist && sim.fighters().factionOf(pawn) == kPlayerFaction) {
            out.push_back(pawn);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

int custLetters(const std::vector<Event>& events, const DefDatabase& defs, const char* def, std::string* text = nullptr) {
    int n = 0;
    for (const Event& e : events) {
        if (e.type == EventType::Letter && e.def == defs.idOf("Letters", def)) {
            ++n;
            if (text != nullptr) {
                *text = e.message;
            }
        }
    }
    return n;
}

// Steps, counting the letters of one kind on the way.
int custRun(Sim& sim, int seconds, const char* def = "", std::string* text = nullptr) {
    int n = 0;
    for (int i = 0; i < seconds; ++i) {
        sim.step();
        n += custLetters(sim.events(), sim.defs(), def, text);
    }
    return n;
}

DefId custHediff(const Sim& sim, const char* name) { return sim.defs().idOf("Hediffs", name); }

float custLine(Sim& sim, Entity pawn) { return sim.health().environmentSeverity(pawn, custHediff(sim, "OnTheLine")); }

// An ear taken off and wax and stitches put in its place, as a doctor does it.
bool custSeal(Sim& sim, Entity pawn) {
    const std::vector<std::string> labels = sim.health().partLabels(sim.things().registry().get<Thing>(pawn).def);
    const auto it = std::find_if(labels.begin(), labels.end(), [](const std::string& l) { return l == "left ear"; });
    const int part = it == labels.end() ? -1 : static_cast<int>(it - labels.begin());
    return part >= 0 && sim.health().removePart(pawn, part, 0.5f) && sim.health().installPart(pawn, part, custHediff(sim, "SealedEar"), 0.5f);
}

}  // namespace

TEST_CASE("Customs: every faction has a creed of its own, and everything it names exists") {
    const DefDatabase& defs = *custDefs();
    std::set<std::string> creeds;
    std::set<int> days;
    CHECK(defs.idsOfKind("Customs").size() >= 16);
    for (const DefId id : defs.idsOfKind("Customs")) {
        INFO(defs.get(id).defName());
        CHECK(defs.find("Factions", defs.get(id).defName()) != nullptr);
        const FactionCustoms c = readCustoms(defs.get(id));
        CHECK(!c.creed.empty());
        CHECK(creeds.insert(c.creed).second);
        CHECK(!c.habits.empty());
        for (const CustomHoliday& h : c.holidays) {
            CHECK(h.day >= 0);
            CHECK(h.day < 60);
            CHECK(days.insert(h.day).second);  // no two on one day
            for (const int ours : {0, 22, 44}) {
                CHECK(h.day != ours);  // the colony's own (gatherings.md)
            }
            for (const CustomWear& w : h.dress) {
                CHECK(defs.find("Things", w.thing) != nullptr);
            }
        }
        for (const CustomWear& w : c.dress) {
            CHECK(defs.find("Things", w.thing) != nullptr);
        }
        for (const auto& [thing, count] : c.brings) {
            CHECK(defs.find("Things", thing) != nullptr);
        }
    }
}

TEST_CASE("Customs: a gift is worth what they make of it, more on their holiday, and some gifts insult") {
    auto sim = custSim(5, 9, false);
    const Def& steel = *sim->defs().find("Things", "Steel");
    const Def& flake = *sim->defs().find("Things", "Flake");
    const Def& wood = *sim->defs().find("Things", "WoodLog");
    std::string say;
    CHECK(sim->customs().giftWorth("ValeWardens", steel, {}, 100.0, &say) == doctest::Approx(150.0));
    CHECK(!say.empty());
    CHECK(sim->customs().giftWorth("ValeWardens", flake, {}, 100.0) == doctest::Approx(-200.0));
    CHECK(sim->customs().giftWorth("ValeWardens", wood, {}, 100.0) == doctest::Approx(100.0));
    CHECK(sim->customs().giftWorth("NoSuchFaction", steel, {}, 100.0) == doctest::Approx(100.0));
    auto day = custSim(15, 9, false);  // Lead Day
    CHECK(day->customs().giftWorth("ValeWardens", steel, {}, 100.0) == doctest::Approx(300.0));
    CHECK(day->customs().giftWorth("ValeWardens", flake, {}, 100.0) == doctest::Approx(-200.0));  // an insult is no worse for the day

    // Given to them for real: goodwill falls, and they say so.
    uint32_t id = 0;
    std::string error;
    const bool came = sim->trade().startVisit("ValeWardens", VisitKind::Caravan, "", 0, id, error);
    INFO(error);
    CUST_REQUIRE(came);
    for (int i = 0; i < 4; ++i) {
        sim->things().spawn("Flake", CellPos{60 + i, 60, 0}, 50);
    }
    const float before = sim->trade().goodwill("ValeWardens");
    CUST_REQUIRE(sim->trade().gift(id, {TradeLine{"Flake", 100}}, error));
    CHECK(sim->trade().goodwill("ValeWardens") < before);
    CHECK(custLetters(sim->events(), sim->defs(), "CustomsGift", &say) == 1);
    CHECK(say.find("tipped the whole bottle") != std::string::npos);
}

TEST_CASE("Customs: caravans bring their own goods and dress their own way") {
    auto sim = custSim(15, 9, false);
    uint32_t id = 0;
    std::string error;
    CUST_REQUIRE(sim->trade().startVisit("ValeWardens", VisitKind::Caravan, "", 0, id, error));
    const Visit* v = sim->trade().find(id);
    CUST_REQUIRE(v != nullptr);
    CHECK(std::any_of(v->stock.begin(), v->stock.end(), [](const TradeLine& l) { return l.thing == "WoolSheep" && l.count >= 25; }));
    int hats = 0;
    const DefId hat = sim->defs().idOf("Things", "Apparel_Tuque");
    for (const Entity m : v->members) {
        const Gear* gear = sim->things().registry().try_get<Gear>(m);
        CUST_REQUIRE(gear != nullptr);
        hats += std::any_of(gear->apparel.begin(), gear->apparel.end(), [&](Entity a) { return sim->things().registry().get<Thing>(a).def == hat; }) ? 1 : 0;
    }
    CHECK(hats == static_cast<int>(v->members.size()));  // it is Lead Day: every one of them
}

TEST_CASE("Customs: guests look round, say what they think once, and their word counts") {
    auto sim = custSim(5, 9, false);
    uint32_t id = 0;
    std::string error;
    CUST_REQUIRE(sim->trade().startVisit("ValeWardens", VisitKind::Visitors, "", 2, id, error));
    // A stone raised for somebody pleases them; nothing here offends.
    const Visit* v = sim->trade().find(id);
    CUST_REQUIRE(v != nullptr);
    CUST_REQUIRE(sim->things().spawn("Sarcophagus", CellPos{v->spot.x + 3, v->spot.y + 3, 0}) != kNoEntity);
    const float before = sim->trade().goodwill("ValeWardens");
    std::string text;
    int said = 0;
    for (int i = 0; i < 6 * kSecondsPerHour && said == 0; ++i) {
        sim->step();
        said += custLetters(sim->events(), sim->defs(), "CustomsRemark", &text);
    }
    CHECK(said == 1);
    CHECK(text.find("raised a stone") != std::string::npos);
    CHECK(sim->trade().goodwill("ValeWardens") > before);
    CHECK(custRun(*sim, kSecondsPerHour, "CustomsRemark") == 0);
}

TEST_CASE("Customs: a guest who dies here is done right by, their way") {
    auto sim = custSim(5, 9, false);
    uint32_t id = 0;
    std::string error;
    CUST_REQUIRE(sim->trade().startVisit("ValeWardens", VisitKind::Visitors, "", 2, id, error));
    sim->stepMany(30);
    const Visit* v = sim->trade().find(id);
    CUST_REQUIRE(v != nullptr && !v->members.empty());
    const Entity guest = v->members.front();
    sim->customs().guestDied(guest, "ValeWardens");
    CHECK(sim->customs().state().dead.size() == 1);
    sim->customs().guestDied(guest, "ValeWardens");
    CHECK(sim->customs().state().dead.size() == 1);  // told once
    const Entity pit = sim->things().spawn("Pyre", CellPos{30, 30, 0});
    const Entity grave = sim->things().spawn("Grave", CellPos{40, 30, 0});
    CUST_REQUIRE(grave != kNoEntity);
    const float before = sim->trade().goodwill("ValeWardens");
    if (pit != kNoEntity) {
        CustomsState kept = sim->customs().state();
        sim->customs().buried(pit, guest);  // burned: not their way
        CHECK(sim->trade().goodwill("ValeWardens") == doctest::Approx(before));
        sim->customs().restore(kept);
    }
    sim->customs().buried(grave, guest);
    CHECK(sim->trade().goodwill("ValeWardens") > before);
    CHECK(sim->customs().state().dead.empty());
}

TEST_CASE("Party Line: a call is remembered, a sealed ear hears none, and a faint one fades") {
    auto sim = custSim(3, 22);
    const std::vector<Entity> people = custPeople(*sim);
    CUST_REQUIRE(people.size() >= 2);
    std::string error;
    CUST_REQUIRE(sim->caller().call(people[0], error));
    CHECK(custLine(*sim, people[0]) == doctest::Approx(0.25f));
    CHECK(custLetters(sim->events(), sim->defs(), "PartyLineCall") == 1);
    CUST_REQUIRE(custSeal(*sim, people[1]));
    CHECK(sim->caller().deaf(people[1]));
    CHECK_FALSE(sim->caller().call(people[1], error));
    CHECK(custLine(*sim, people[1]) == 0.0f);
    sim->stepMany(kSecondsPerHour * 6);
    CHECK(custLine(*sim, people[0]) < 0.25f);  // one call wears off by itself
}

TEST_CASE("Party Line: kept up, it feeds itself, is told in stages, takes a name, and in the end they walk out") {
    auto sim = custSim(3, 6);
    const std::vector<Entity> people = custPeople(*sim);
    CUST_REQUIRE(people.size() >= 2);
    const Entity one = people[0];
    std::string error;
    CUST_REQUIRE(sim->caller().call(one, error));
    sim->health().setEnvironmentSeverity(one, custHediff(*sim, "OnTheLine"), 0.6f);
    std::string text;
    CHECK(custRun(*sim, kSecondsPerHour + 60, "PartyLineStage", &text) == 1);  // two stages at once: only the worse is told
    CHECK(text.find('{') == std::string::npos);
    const float before = custLine(*sim, one);
    sim->stepMany(kSecondsPerHour * 3);
    CHECK(custLine(*sim, one) > before);

    // Sealing the ear ends it.
    auto sealed = custSim(3, 6);
    const std::vector<Entity> others = custPeople(*sealed);
    CUST_REQUIRE(sealed->caller().call(others[0], error));
    sealed->health().setEnvironmentSeverity(others[0], custHediff(*sealed, "OnTheLine"), 0.9f);
    CUST_REQUIRE(custSeal(*sealed, others[0]));
    sealed->stepMany(kSecondsPerHour + 60);
    CHECK(custLine(*sealed, others[0]) == 0.0f);

    // At the end of it, in the night, they go.
    auto last = custSim(3, 22);
    const std::vector<Entity> gone = custPeople(*last);
    CUST_REQUIRE(last->caller().call(gone[0], error));
    last->health().setEnvironmentSeverity(gone[0], custHediff(*last, "OnTheLine"), 1.0f);
    const float door = last->caller().door();
    bool left = false;
    for (int h = 0; h < 6 && !left; ++h) {
        last->stepMany(kSecondsPerHour);
        const std::vector<Entity> still = custPeople(*last);
        left = std::find(still.begin(), still.end(), gone[0]) == still.end();
    }
    CHECK(left);
    CHECK(last->caller().door() > door + 0.04f);  // more hands for the door
}

TEST_CASE("Party Line: whoever they carry off may come home, clean, fed, a stranger to everybody, and on the line") {
    bool back = false;
    for (uint64_t seed = 1; seed <= 8 && !back; ++seed) {
        auto sim = custSim(3, 9, true, seed);
        const std::vector<Entity> people = custPeople(*sim);
        CUST_REQUIRE(!people.empty());
        sim->stepMany(61);
        const float door = sim->caller().door();
        const bool comes = sim->caller().take("PartyLine", people[0]);
        CHECK(sim->caller().door() == doctest::Approx(door + 0.04f).epsilon(0.02));
        CHECK_FALSE(sim->caller().take("Pirate", people[0]));
        if (!comes) {
            continue;
        }
        back = true;
        CHECK(sim->caller().holds(people[0]));
        CHECK_FALSE(sim->things().spawned(people[0]));
        // The game is saved while they are away.
        SaveLoadResult loaded = loadSim(saveSim(*sim), custDefs());
        CUST_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == sim->stateHash());
        CHECK(loaded.sim->caller().holds(people[0]));
        CallerState soon = sim->caller().state();
        soon.taken.front().backAt = sim->time().seconds + kSecondsPerHour;
        sim->caller().restore(soon);
        std::string text;
        int home = 0;
        for (int h = 0; h < 48 && home == 0; ++h) {
            home += custRun(*sim, kSecondsPerHour, "PartyLineBack", &text);
        }
        CHECK(home == 1);
        CUST_REQUIRE(sim->things().spawned(people[0]));
        CHECK_FALSE(sim->caller().holds(people[0]));
        CHECK(sim->fighters().factionOf(people[0]) == kPlayerFaction);
        CHECK(custLine(*sim, people[0]) > 0.8f);
        const Gear* gear = sim->things().registry().try_get<Gear>(people[0]);
        CUST_REQUIRE(gear != nullptr);
        CHECK(gear->apparel.size() == 2);
    }
    CHECK(back);
}

TEST_CASE("Party Line: the door sets how strong their operators are, and it can be pulled down") {
    auto sim = custSim(3, 9, false);
    sim->stepMany(61);
    CHECK(sim->caller().doorPower() == 1);
    for (const auto& [door, power] : std::vector<std::pair<float, int>>{{0.35f, 2}, {0.7f, 3}}) {
        CallerState s = sim->caller().state();
        s.door = door;
        sim->caller().restore(s);
        CHECK(sim->caller().doorPower() == power);
    }
    const Entity door = sim->things().spawn("TW_LineDoor", CellPos{60, 60, 0});
    CUST_REQUIRE(door != kNoEntity);
    sim->stepMany(61);
    CHECK(sim->caller().door() > 0.6f);
    sim->things().destroy(door);
    CHECK(custRun(*sim, 61, "PartyLineDoor") == 1);
    CHECK(sim->caller().door() < 0.05f);
    CHECK(sim->caller().doorPower() == 1);
}

TEST_CASE("Party Line: an operator holds, cuts and fetches; nobody learns that, and wax keeps it out") {
    auto sim = custSim(3, 9, false);
    const Entity op = sim->things().spawn("Human", CellPos{40, 40, 0});
    const Entity target = sim->things().spawn("Human", CellPos{52, 40, 0});
    std::string error;
    CUST_REQUIRE(sim->resonance().attune(op, 3, error));
    const Attunement* a = sim->resonance().attunement(op);
    CUST_REQUIRE(a != nullptr);
    for (const DefId p : a->powers) {
        CHECK_FALSE(sim->defs().get(p).flag("granted"));  // never picked at random
    }
    CHECK_FALSE(sim->resonance().learn(op, sim->defs().idOf("Powers", "HoldPlease"), error));
    entt::registry& reg = sim->things().registry();
    Attunement given = *a;
    given.powers = {sim->defs().idOf("Powers", "HoldPlease"), sim->defs().idOf("Powers", "LineCut"), sim->defs().idOf("Powers", "PutThrough")};
    std::sort(given.powers.begin(), given.powers.end(), [](DefId l, DefId r) { return l.value < r.value; });
    given.focus = 1.0f;
    reg.replace<Attunement>(op, given);
    CUST_REQUIRE(sim->resonance().cast(op, sim->defs().idOf("Powers", "HoldPlease"), target, CellPos{}, false, error));
    sim->stepMany(25);
    CUST_REQUIRE(reg.all_of<Stunned>(target));
    CHECK(reg.get<Stunned>(target).stepsLeft > 90);
    sim->stepMany(200);
    // Fetching people waits until the door is far enough.
    CHECK_FALSE(sim->resonance().cast(op, sim->defs().idOf("Powers", "PutThrough"), target, CellPos{}, false, error));
    CallerState built = sim->caller().state();
    built.door = 0.7f;
    sim->caller().restore(built);
    sim->stepMany(61);
    INFO(error);
    CUST_REQUIRE(sim->resonance().cast(op, sim->defs().idOf("Powers", "PutThrough"), target, CellPos{}, false, error));
    sim->stepMany(40);
    const Position& there = reg.get<Position>(target);
    CHECK(std::hypot(there.x - reg.get<Position>(op).x, there.y - reg.get<Position>(op).y) < 3.0f);
    sim->stepMany(100);
    CUST_REQUIRE(custSeal(*sim, target));
    CHECK_FALSE(sim->resonance().cast(op, sim->defs().idOf("Powers", "HoldPlease"), target, CellPos{}, false, error));
}

TEST_CASE("Party Line: they live in a few places off the roads, the first with the door in the middle") {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 64;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    Sim colony(s, custDefs());
    CUST_REQUIRE(colony.world() != nullptr);
    std::vector<int> tiles;
    std::set<std::string> names;
    for (const WorldSettlement& w : colony.world()->settlements()) {
        if (w.faction == "PartyLine") {
            tiles.push_back(w.tile);
            CHECK(names.insert(w.name).second);
        }
    }
    CHECK(tiles.size() >= 1);
    CHECK(tiles.size() <= 4);
}

TEST_CASE("Party Line: a Guess follows their biggest raids only, by itself, very fast, and goes when they are gone") {
    const auto guessIn = [](Sim& sim) {
        Entity out = kNoEntity;
        int n = 0;
        for (const auto [e, thing, health] : sim.things().registry().view<const Thing, const Health>().each()) {
            if (thing.def == sim.defs().idOf("Things", "PartyGuess") && !health.dead) {
                out = e;
                ++n;
            }
        }
        CHECK(n <= 1);
        return out;
    };
    std::string error;
    {
        auto small = custSim(3, 23);
        CUST_REQUIRE(small->raids().startRaid("PartyLine", 1400.0f, 0, RaidStrategy::Assault, -1.0f, error));
        small->stepMany(1200);
        CHECK(guessIn(*small) == kNoEntity);
    }
    auto sim = custSim(3, 23);
    CUST_REQUIRE(sim->raids().startRaid("PartyLine", 1600.0f, 0, RaidStrategy::Assault, -1.0f, error));
    sim->stepMany(600);
    CHECK(guessIn(*sim) == kNoEntity);  // behind the others
    Entity guess = kNoEntity;
    entt::registry& reg = sim->things().registry();
    float fastest = 0.0f;
    bool struck = false;
    for (int i = 0; i < 2400; ++i) {
        const Position was = guess != kNoEntity ? reg.get<Position>(guess) : Position{};
        sim->step();
        if (guess != kNoEntity && !sim->things().spawned(guess)) {
            break;  // shot, or gone already
        }
        if (guess == kNoEntity) {
            guess = guessIn(*sim);
            if (guess != kNoEntity) {
                CHECK(sim->fighters().factionOf(guess) == sim->raids().factionId("PartyLine"));
                CHECK_FALSE(reg.all_of<Raider>(guess));
            }
            continue;
        }
        const Position& at = reg.get<Position>(guess);
        fastest = std::max(fastest, std::hypot(at.x - was.x, at.y - was.y));
        for (const Event& e : sim->events()) {
            struck = struck || (e.type == EventType::MeleeHit && e.thing == guess);
        }
    }
    CUST_REQUIRE(guess != kNoEntity);
    CHECK(fastest > 0.33f);  // 10 m a real second and more
    CHECK(struck);
    // The raid is over: it leaves the map.
    std::vector<Entity> people;
    for (const auto [e, raider] : reg.view<const Raider>().each()) {
        people.push_back(e);
    }
    for (const Entity e : people) {
        sim->things().destroy(e);
    }
    sim->stepMany(1500);
    CHECK(guessIn(*sim) == kNoEntity);
}

TEST_CASE("Party Line: calls and customs run the same after a save") {
    auto sim = custSim(3, 22);
    const std::vector<Entity> people = custPeople(*sim);
    CUST_REQUIRE(!people.empty());
    std::string error;
    CUST_REQUIRE(sim->caller().call(people[0], error));
    sim->health().setEnvironmentSeverity(people[0], custHediff(*sim, "OnTheLine"), 0.85f);  // from now on it rings the others
    sim->stepMany(600);
    SaveLoadResult loaded = loadSim(saveSim(*sim), custDefs());
    INFO(loaded.error);
    CUST_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    for (int i = 0; i < 6; ++i) {
        sim->stepMany(kSecondsPerHour / 2);
        loaded.sim->stepMany(kSecondsPerHour / 2);
        CUST_REQUIRE(loaded.sim->stateHash() == sim->stateHash());
    }
}
