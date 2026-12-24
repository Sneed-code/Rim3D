#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Economy.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace colony;

// The living economy (docs/design/economy.md). The long runs are `simrun --economy N`.

#define ECO_REQUIRE(...)                                   \
    do {                                                   \
        const bool ecoOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                \
        CHECK(ecoOk);                                      \
        if (!ecoOk) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> ecoDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

const World& ecoWorld() {
    static const World world = World::generate(*ecoDefs(), 42);
    return world;
}

int ecoGood(const Economy& e, const std::string& id) {
    const std::vector<EconomyRules::Good>& goods = e.rules().goods;
    for (size_t i = 0; i < goods.size(); ++i) {
        if (goods[i].id == id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int ecoGoodOf(const Economy& e, const char* thing) {
    const Def* def = ecoDefs()->find("Things", thing);
    return def != nullptr ? e.goodOf(*def) : -1;
}

float ecoUsual(const Economy& e, int town, int good) {
    const float fill = e.fill(town, good);
    return fill > 0.0f ? e.state().towns[static_cast<size_t>(town)].shelves[static_cast<size_t>(good)].stock / fill : 0.0f;
}

SimSettings ecoSettings() {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 128;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    return s;
}

// A trade ship overhead, with what it takes to call one near `at`.
const Visit* ecoShip(Sim& sim, CellPos at) {
    sim.trade().setRunning([](Entity) { return true; });
    // The first free places round there.
    const auto place = [&](const char* def) {
        for (int i = 0; i < 200; ++i) {
            const CellPos cell{at.x - 9 + i % 20, at.y - 6 + i / 20, 0};
            if (sim.things().spawn(def, cell) != kNoEntity) {
                return true;
            }
        }
        return false;
    };
    CHECK(place("CommsConsole"));
    CHECK(place("OrbitalTradeBeacon"));
    uint32_t id = 0;
    std::string error;
    CHECK(sim.trade().startVisit("FrayCompact", VisitKind::Orbital, "BulkGoods", -1, id, error));
    CHECK(error == "");
    return sim.trade().find(id);
}

}  // namespace

TEST_CASE("Economy: things are sorted into the kinds of goods people would call them") {
    const Economy e(ecoWorld(), *ecoDefs(), 1, 0);
    ECO_REQUIRE(e.rules().present);
    const std::vector<std::pair<const char*, const char*>> known{{"Steel", "metal"}, {"WoodLog", "timber"}, {"Gold", "precious"}, {"Chemfuel", "fuel"},
        {"Plastic", "fuel"}, {"MealSimple", "food"}, {"RawRice", "food"}, {"Cloth", "cloth"}, {"MedicineIndustrial", "medicine"}, {"Beer", "drugs"},
        {"ComponentIndustrial", "parts"}, {"Gun_Revolver", "arms"}, {"BlocksGranite", "stone"}};
    for (const auto& [thing, good] : known) {
        if (ecoDefs()->find("Things", thing) != nullptr) {
            CHECK_MESSAGE(ecoGoodOf(e, thing) == ecoGood(e, good), thing);
        }
    }
    // Anything with a price has a kind.
    for (const DefId id : ecoDefs()->idsOfKind("Things")) {
        const int good = e.goodOf(ecoDefs()->get(id));
        CHECK(good >= 0);
        CHECK(good < static_cast<int>(e.rules().goods.size()));
    }
}

TEST_CASE("Economy: a full storehouse is cheap, an empty one dear, and the arrow says so with a reason") {
    Economy e(ecoWorld(), *ecoDefs(), 1, 0);
    ECO_REQUIRE(e.orbit() > 3);
    const int metal = ecoGood(e, "metal");
    const float usual = ecoUsual(e, 0, metal);
    ECO_REQUIRE(usual > 0.0f);
    const float before = e.factor(0, metal);
    e.dealt(0, metal, usual * 2.0f);
    const float flooded = e.factor(0, metal);
    CHECK(flooded < before);
    CHECK(e.arrow(0, metal) == -1);
    CHECK_FALSE(e.reason(0, metal).empty());
    e.dealt(0, metal, -usual * 50.0f);  // more than there is
    CHECK(e.fill(0, metal) >= 0.0f);
    CHECK(e.factor(0, metal) > 1.5f);
    CHECK(e.arrow(0, metal) == 1);
    CHECK_FALSE(e.reason(0, metal).empty());
    // What stands out most comes first.
    const std::vector<Economy::Tip> tips = e.tips(0, 3);
    ECO_REQUIRE(!tips.empty());
    CHECK(tips.size() <= 3);
    CHECK(std::any_of(tips.begin(), tips.end(), [&](const Economy::Tip& t) { return t.good == metal && t.arrow == 1; }));
}

TEST_CASE("Economy: buying and selling in one town earns nothing, in whatever steps") {
    Economy e(ecoWorld(), *ecoDefs(), 3, 0);
    for (int good = 0; good < static_cast<int>(e.rules().goods.size()); ++good) {
        const float worth = ecoUsual(e, 1, good) * 0.6f;
        // Selling in one go or in ten comes to the same.
        const double atOnce = static_cast<double>(e.factorOver(1, good, 0.0f, worth)) * static_cast<double>(worth);
        double inSteps = 0.0;
        for (int i = 0; i < 10; ++i) {
            const float part = worth / 10.0f;
            inSteps += static_cast<double>(e.factorOver(1, good, 0.0f, part)) * static_cast<double>(part);
            e.dealt(1, good, part);
        }
        CHECK(inSteps == doctest::Approx(atOnce).epsilon(0.003));
        // And buying it all back costs what it brought, before the trader's own share.
        const double back = static_cast<double>(e.factorOver(1, good, 0.0f, -worth)) * static_cast<double>(worth);
        CHECK(back == doctest::Approx(inSteps).epsilon(0.003));
        e.dealt(1, good, -worth);
    }
}

TEST_CASE("Economy: a flooded market comes back, and the same seed gives the same towns") {
    Economy a(ecoWorld(), *ecoDefs(), 5, 0);
    Economy b(ecoWorld(), *ecoDefs(), 5, 0);
    const int cloth = ecoGood(a, "cloth");
    const float usual = ecoUsual(a, 2, cloth);
    a.dealt(2, cloth, usual * 3.0f);
    const float low = a.factor(2, cloth);
    a.step(40, {}, false);
    CHECK(a.factor(2, cloth) > low);
    b.dealt(2, cloth, usual * 3.0f);
    for (int64_t day = 1; day <= 40; ++day) {
        b.step(day, {}, false);  // day by day or all at once
    }
    StateHasher ha;
    StateHasher hb;
    a.hashState(ha);
    b.hashState(hb);
    CHECK(ha.value() == hb.value());
    CHECK(a.state().day == 40);
}

TEST_CASE("Economy: a razed town trades no more, and nothing is sent to it") {
    Economy e(ecoWorld(), *ecoDefs(), 7, 0);
    const int tile = e.state().towns[0].tile;
    ECO_REQUIRE(e.townAt(tile) == 0);
    e.step(30, {tile}, false);
    CHECK(e.townAt(tile) == Economy::kNoTown);
    CHECK(e.townOf("", tile) != 0);
    CHECK(e.tips(0, 5).empty());
    for (const EconomyFreight& f : e.state().freight) {
        CHECK(f.from != 0);
        CHECK(f.to != 0);
    }
}

TEST_CASE("Economy: with the railway shut nothing leaves by train") {
    Economy e(ecoWorld(), *ecoDefs(), 7, 0);
    e.step(20, {}, true);
    CHECK(std::none_of(e.state().freight.begin(), e.state().freight.end(), [](const EconomyFreight& f) { return f.train; }));
}

TEST_CASE("Economy: the slider at nothing keeps every price as it always was, and further up moves them more") {
    Economy e(ecoWorld(), *ecoDefs(), 9, 0);
    float swing = 0.0f;
    e.setSwing([&swing] { return swing; });
    const int food = ecoGood(e, "food");
    e.dealt(0, food, -ecoUsual(e, 0, food));
    CHECK(e.factor(0, food) == doctest::Approx(1.0f));
    CHECK(e.factorOver(0, food, 0.0f, 500.0f) == doctest::Approx(1.0f));
    CHECK(e.arrow(0, food) == 0);
    CHECK(e.reason(0, food).empty());
    swing = 0.5f;
    const float half = e.factor(0, food);
    swing = 1.5f;
    CHECK(half > 1.0f);
    CHECK(e.factor(0, food) > half);
}

TEST_CASE("Economy: a colony trades at the town's prices, pays what the window says, and leaves its mark") {
    Sim sim(ecoSettings(), ecoDefs());
    ECO_REQUIRE(sim.economy() != nullptr);
    Entity negotiator = kNoEntity;
    CellPos at{32, 32, 0};
    for (const auto [e, colonist, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
        (void)colonist;
        negotiator = e;
        at = cellOf(pos);
        break;
    }
    ECO_REQUIRE(negotiator != kNoEntity);
    const Visit* ship = ecoShip(sim, at);
    ECO_REQUIRE(ship != nullptr);
    CHECK(sim.trade().townOf(*ship) == sim.economy()->orbit());
    const uint32_t id = ship->id;
    const Def& steel = *ecoDefs()->find("Things", "Steel");
    sim.things().spawn("Steel", at, 60);
    sim.stepMany(5);
    ship = sim.trade().find(id);
    ECO_REQUIRE(ship != nullptr);
    const int metal = sim.economy()->goodOf(steel);
    const float fillBefore = sim.economy()->fill(sim.economy()->orbit(), metal);
    const float improvement = sim.trade().improvementWith(*ship, negotiator);
    const std::vector<TradeLine> sell{TradeLine{"Steel", 60}};
    const TradeSystem::Quote quote = sim.trade().quote(*ship, improvement, {}, sell);
    ECO_REQUIRE(quote.sell.size() == 1);
    CHECK(quote.buyTotal == 0.0);
    // Selling pushes the price down, so all of it brings no more than the first one's price times the number.
    CHECK(quote.sellTotal <= static_cast<double>(sim.trade().priceNow(*ship, steel, false, improvement)) * 60.0 + 1e-3);
    const int traderSilver = ship->silver;
    std::string error;
    CHECK(sim.trade().trade(id, negotiator, {}, sell, error));
    CHECK(error == "");
    ship = sim.trade().find(id);
    ECO_REQUIRE(ship != nullptr);
    CHECK(traderSilver - ship->silver == static_cast<int>(std::floor(quote.sellTotal + 1e-4)));
    CHECK(sim.economy()->fill(sim.economy()->orbit(), metal) > fillBefore);

    // A saved game keeps the towns as they are, and both go on alike.
    SaveLoadResult result = loadSim(saveSim(sim), ecoDefs());
    CHECK(result.error == "");
    const std::unique_ptr<Sim>& loaded = result.sim;
    ECO_REQUIRE(loaded != nullptr);
    ECO_REQUIRE(loaded->economy() != nullptr);
    CHECK(loaded->stateHash() == sim.stateHash());
    CHECK(loaded->economy()->factor(3, metal) == sim.economy()->factor(3, metal));
    CHECK(loaded->economy()->state().news.size() == sim.economy()->state().news.size());
    const int64_t day = sim.time().day();
    sim.stepMany(static_cast<int>(kSecondsPerDay) + 5);
    loaded->stepMany(static_cast<int>(kSecondsPerDay) + 5);
    CHECK(sim.economy()->state().day == sim.time().day());
    CHECK(sim.time().day() > day);
    CHECK(loaded->stateHash() == sim.stateHash());
}

TEST_CASE("Economy: the best haggler still pays at least what they would get for the same thing") {
    Sim sim(SimSettings{7, 64, 0, 0, true}, ecoDefs());
    for (const DefId id : ecoDefs()->idsOfKind("Things")) {
        const Def& def = ecoDefs()->get(id);
        for (const float improvement : {-0.1f, 0.0f, 0.3f, 0.6f}) {
            const float buys = sim.trade().unitPrice(def, true, improvement);
            CHECK_MESSAGE(sim.trade().unitPrice(def, false, improvement) <= buys + 1e-3f, def.defName());
        }
    }
}
