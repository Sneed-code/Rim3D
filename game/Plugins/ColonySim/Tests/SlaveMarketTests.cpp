#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <variant>
#include <vector>

using namespace colony;

// Buying and selling people (docs/design/slave-market.md). Exceptions are off, so a failed need leaves the test.
#define MARKET_REQUIRE(...)    \
    do {                       \
        CHECK((__VA_ARGS__));  \
        if (!(__VA_ARGS__)) {  \
            return;            \
        }                      \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> marketDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A flat map with the market on it: the dealer, two guards and four stalls.
std::unique_ptr<Sim> marketSim(uint32_t& visit, int stalls = 4) {
    auto sim = std::make_unique<Sim>(SimSettings{7, 64, 0, 0, true}, marketDefs());
    SlaveMarketSpots spots;
    spots.dealer = CellPos{30, 30, 0};
    spots.guards = {CellPos{26, 30, 0}, CellPos{34, 30, 0}};
    for (int i = 0; i < stalls; ++i) {
        spots.stalls.push_back(CellPos{27 + 2 * i, 34, 0});
    }
    sim->trade().setMarketSpots(spots);
    std::string error;
    CHECK(sim->trade().startSlaveMarket("Concord", visit, error));
    CHECK(error == "");
    return sim;
}

const Visit* marketVisitOf(const Sim& sim, uint32_t id) {
    for (const Visit& v : sim.trade().state().visits) {
        if (v.id == id) {
            return &v;
        }
    }
    return nullptr;
}

Entity marketColonist(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.jobs().addWorker(pawn);
    std::string error;
    sim.fighters().setFaction(pawn, kPlayerFaction, error);
    return pawn;
}

bool marketFailed(const Sim& sim, uint64_t id, const std::string& why) {
    return std::any_of(sim.events().begin(), sim.events().end(), [&](const Event& e) {
        return e.type == EventType::CommandFailed && e.command == id && e.message.find(why) != std::string::npos;
    });
}

int marketMemories(const Sim& sim, Entity pawn, const std::string& def) {
    const Mood* mood = sim.things().registry().try_get<Mood>(pawn);
    int n = 0;
    for (size_t i = 0; mood != nullptr && i < mood->memories.size(); ++i) {
        n += mood->memories[i].def == def ? 1 : 0;
    }
    return n;
}

}  // namespace

TEST_CASE("the slave market has a dealer, guards and grown people for sale, who stay where they are put") {
    uint32_t id = 0;
    auto sim = marketSim(id);
    const Visit* visit = marketVisitOf(*sim, id);
    MARKET_REQUIRE(visit != nullptr);
    CHECK(sim->trade().marketVisit() == id);
    CHECK(visit->members.size() == 7);
    const std::vector<Entity> people = sim->trade().peopleForSale(*visit);
    MARKET_REQUIRE(people.size() == 4);
    for (int i = 0; i < 6 * 3600; ++i) {
        sim->step();
    }
    const entt::registry& reg = sim->things().registry();
    for (const Entity pawn : people) {
        CHECK(reg.get<Colonist>(pawn).age >= 18);
        CHECK(reg.get<Position>(pawn).y > 33.0f);
        CHECK(sim->fighters().factionOf(pawn) == visit->side);
    }
    const Position& dealer = reg.get<Position>(visit->trader);
    CHECK(std::hypot(dealer.x - 30.5f, dealer.y - 30.5f) < 1.5f);
}

TEST_CASE("a person's price falls with wounds and lost sight, and rises with skill") {
    uint32_t id = 0;
    auto sim = marketSim(id);
    const Visit* visit = marketVisitOf(*sim, id);
    MARKET_REQUIRE(visit != nullptr);
    const std::vector<Entity> people = sim->trade().peopleForSale(*visit);
    MARKET_REQUIRE(!people.empty());
    entt::registry& reg = sim->things().registry();
    Colonist& person = reg.get<Colonist>(people[0]);
    person.traits.clear();
    for (SkillRecord& s : person.skills) {
        s.disabled = false;
        s.level = 0;
    }
    const float unskilled = sim->trade().personValue(people[0]);
    CHECK(unskilled == doctest::Approx(1750.0f * 0.2f).epsilon(0.02));
    for (SkillRecord& s : person.skills) {
        s.level = 20;
    }
    const float skilled = sim->trade().personValue(people[0]);
    CHECK(skilled == doctest::Approx(1750.0f * 3.0f).epsilon(0.02));
    // RimWorld's trade factors: bought dear, sold cheap, and a base's two per cent.
    const Entity negotiator = marketColonist(*sim, CellPos{30, 26, 0});
    CHECK(sim->trade().personPrice(people[0], true, *visit, negotiator) > skilled);
    CHECK(sim->trade().personPrice(people[0], false, *visit, negotiator) < skilled);
    Rng rng(5);
    const std::vector<std::string> labels = sim->health().partLabels(reg.get<Thing>(people[0]).def);
    const auto leg = std::find(labels.begin(), labels.end(), "left leg");
    MARKET_REQUIRE(leg != labels.end());
    sim->health().applyDamage(people[0], sim->health().damageTypeId("Blunt"), 25.0f, static_cast<int>(leg - labels.begin()), rng);
    sim->step();
    CHECK(sim->trade().personValue(people[0]) < skilled);
    CHECK(sim->trade().personValue(people[0]) >= 1750.0f * 0.1f);
}

TEST_CASE("the colony buys a person, who becomes its slave and works for it") {
    uint32_t id = 0;
    auto sim = marketSim(id);
    const Entity negotiator = marketColonist(*sim, CellPos{30, 26, 0});
    const Visit* visit = marketVisitOf(*sim, id);
    MARKET_REQUIRE(visit != nullptr);
    const Entity bought = sim->trade().peopleForSale(*visit).front();
    const uint64_t poor = sim->submit(TradePersonCommand{id, negotiator, bought, true});
    sim->step();
    CHECK(marketFailed(*sim, poor, "silver"));
    CHECK(!sim->prisoners().isSlave(bought));

    for (int i = 0; i < 20; ++i) {
        sim->things().spawn("Silver", CellPos{20 + i, 22, 0}, 500);
    }
    const int before = sim->trade().silverOnMap();
    const int purse = marketVisitOf(*sim, id)->silver;
    const int price = sim->trade().personPrice(bought, true, *marketVisitOf(*sim, id), negotiator);
    sim->submit(TradePersonCommand{id, negotiator, bought, true});
    sim->step();
    CHECK(sim->prisoners().isSlave(bought));
    CHECK(sim->fighters().factionOf(bought) == kPlayerFaction);
    CHECK(sim->trade().silverOnMap() == before - price);
    CHECK(marketVisitOf(*sim, id)->silver == purse + price);
    CHECK(sim->trade().peopleForSale(*marketVisitOf(*sim, id)).size() == 3);
    const entt::registry& reg = sim->things().registry();
    CHECK(reg.all_of<Worker, WorkSettings>(bought));
    CHECK(!reg.all_of<Visitor>(bought));
    CHECK(!reg.all_of<Fighter>(bought));
    for (int i = 0; i < 3600; ++i) {
        sim->step();
    }
    CHECK(sim->prisoners().isSlave(bought));

    // Nobody can be bought twice, nor a guard at all.
    const uint64_t twice = sim->submit(TradePersonCommand{id, negotiator, bought, true});
    const uint64_t dealer = sim->submit(TradePersonCommand{id, negotiator, marketVisitOf(*sim, id)->trader, true});
    sim->step();
    CHECK(marketFailed(*sim, twice, "isn't for sale"));
    CHECK(marketFailed(*sim, dealer, "isn't for sale"));
}

TEST_CASE("the colony sells a slave, is paid, and its people think less of themselves") {
    uint32_t id = 0;
    auto sim = marketSim(id, 5);
    const Entity negotiator = marketColonist(*sim, CellPos{30, 26, 0});
    const Entity witness = marketColonist(*sim, CellPos{32, 26, 0});
    for (int i = 0; i < 20; ++i) {
        sim->things().spawn("Silver", CellPos{20 + i, 22, 0}, 500);
    }
    sim->things().registry().emplace_or_replace<Colonist>(witness);  // somebody with a mind of its own
    const Entity slave = sim->trade().peopleForSale(*marketVisitOf(*sim, id)).front();
    sim->submit(TradePersonCommand{id, negotiator, slave, true});
    sim->step();
    MARKET_REQUIRE(sim->prisoners().isSlave(slave));

    const uint64_t own = sim->submit(TradePersonCommand{id, negotiator, witness, false});
    sim->step();
    CHECK(marketFailed(*sim, own, "only the colony's prisoners and slaves"));

    const int before = sim->trade().silverOnMap();
    const int price = sim->trade().personPrice(slave, false, *marketVisitOf(*sim, id), negotiator);
    sim->submit(TradePersonCommand{id, negotiator, slave, false});
    sim->step();
    CHECK(!sim->prisoners().isSlave(slave));
    CHECK(sim->trade().silverOnMap() == before + price);
    CHECK(sim->fighters().factionOf(slave) == marketVisitOf(*sim, id)->side);
    CHECK(sim->trade().peopleForSale(*marketVisitOf(*sim, id)).size() == 5);
    sim->step();
    const entt::registry& reg = sim->things().registry();
    const Colonist* who = reg.try_get<Colonist>(witness);
    const bool cold = who != nullptr && std::any_of(who->traits.begin(), who->traits.end(), [](const TraitRecord& t) { return t.def == "Psychopath"; });
    CHECK(marketMemories(*sim, witness, "KnowSlaveSold") == (cold ? 0 : 1));
    // It walks to a free stall and waits there.
    for (int i = 0; i < 600; ++i) {
        sim->step();
    }
    CHECK(reg.get<Position>(slave).y > 33.0f);
}

TEST_CASE("the slave market comes back from a save, people, prices and all") {
    uint32_t id = 0;
    auto sim = marketSim(id);
    for (int i = 0; i < 100; ++i) {
        sim->step();
    }
    SaveLoadResult loaded = loadSim(saveSim(*sim), marketDefs());
    MARKET_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    CHECK(loaded.sim->trade().marketVisit() == id);
    const Visit* visit = marketVisitOf(*loaded.sim, id);
    MARKET_REQUIRE(visit != nullptr);
    CHECK(loaded.sim->trade().peopleForSale(*visit).size() == 4);
}

TEST_CASE("the market is shut to an enemy, and only traders who deal in people do") {
    uint32_t id = 0;
    auto sim = marketSim(id);
    Visit probe;
    probe.traderKind = "Slaver";
    probe.kind = VisitKind::Caravan;
    CHECK(sim->trade().dealsInPeople(probe, true));
    CHECK(sim->trade().dealsInPeople(probe, false));
    probe.kind = VisitKind::Orbital;
    CHECK(!sim->trade().dealsInPeople(probe, true));
    probe.kind = VisitKind::Caravan;
    probe.traderKind = "WarMerchant";
    CHECK(!sim->trade().dealsInPeople(probe, true));

    Sim other(SimSettings{7, 64, 0, 0, true}, marketDefs());
    SlaveMarketSpots spots;
    spots.dealer = CellPos{30, 30, 0};
    other.trade().setMarketSpots(spots);
    uint32_t none = 1;
    std::string error;
    CHECK(other.trade().startSlaveMarket("Pirate", none, error));
    CHECK(none == 0);
}

TEST_CASE("a bought or sold person keeps its place in a replay") {
    TradePersonCommand deal;
    deal.visit = 3;
    deal.negotiator = static_cast<Entity>(5u);
    deal.pawn = static_cast<Entity>(9u);
    deal.buy = false;
    deal.map = 1234;
    Replay replay;
    replay.settings = SimSettings{7, 64, 0, 0, true};
    replay.commands.push_back(LoggedCommand{10, deal});
    Replay back;
    std::string error;
    MARKET_REQUIRE(readReplay(writeReplay(replay), back, error));
    MARKET_REQUIRE(back.commands.size() == 1);
    const auto* d = std::get_if<TradePersonCommand>(&back.commands[0].command);
    MARKET_REQUIRE(d != nullptr);
    CHECK(d->visit == 3);
    CHECK(d->negotiator == deal.negotiator);
    CHECK(d->pawn == deal.pawn);
    CHECK(!d->buy);
    CHECK(d->map == 1234);
}
