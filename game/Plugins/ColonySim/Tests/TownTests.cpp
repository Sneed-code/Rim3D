#include "ColonySim/Clock.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Towns.h"

#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// The town brain: towns plan AI phases T0 to T9 (docs/design/town-ai.md).

// Evaluates `cond` once (it may stamp a town), checks it and leaves the test case if it failed.
#define TOWN_REQUIRE(cond)              \
    do {                              \
        const bool requireOk_ = (cond); \
        CHECK(requireOk_);            \
        if (!requireOk_) {            \
            return;                   \
        }                             \
    } while (false)

namespace {

std::shared_ptr<const DefDatabase> townDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::string townLayoutText() {
    const Def* layout = townDefs()->find("TownLayouts", "modern_town_a");
    return layout != nullptr ? layout->json() : std::string();
}

// Seconds at a day and hour of the game clock.
int64_t townAt(int day, int hour) { return day * kSecondsPerDay + hour * kSecondsPerHour; }

// The trial town, live on the map at `hour` of day 1.
uint32_t townTrial(TownBrain& brain, int hour = 10, uint64_t seed = 7) {
    std::string error;
    TownSpec spec = brain.specFromLayout(townLayoutText(), seed, error);
    CHECK(error.empty());
    spec.faction = "OutlanderCivil";
    return brain.addTown(spec, townAt(1, hour));
}

int townCountRole(const Town& t, TownRole role) {
    return static_cast<int>(std::count_if(t.residents.begin(), t.residents.end(),
                                          [&](const TownResident& r) { return r.alive && r.role == role; }));
}

int townCountActivity(const Town& t, TownActivity a) {
    return static_cast<int>(std::count_if(t.residents.begin(), t.residents.end(),
                                          [&](const TownResident& r) { return r.alive && r.now.activity == a; }));
}

bool townHasEvent(const std::vector<TownEvent>& events, TownEventKind kind) {
    return std::any_of(events.begin(), events.end(), [&](const TownEvent& e) { return e.kind == kind; });
}

const TownSite* townSiteOf(const Town& t, TownSiteKind kind) {
    for (const TownSite& s : t.sites) {
        if (s.kind == kind) return &s;
    }
    return nullptr;
}

}  // namespace

TEST_CASE("town rules come from the colony's defs and TownRules") {
    TownBrain brain(townDefs());
    const TownRules& r = brain.rules();
    CHECK(r.foodPerDay == doctest::Approx(1.6));          // NeedRules
    CHECK(r.sleepFromHour == 22);                         // NeedRules schedule
    CHECK(r.joyFromHour == 19);                           // JoyRules
    CHECK(r.skillSpeedPerLevel == doctest::Approx(0.05)); // BillRules
    CHECK(r.townSellsAt == doctest::Approx(1.4));         // TradeRules
    CHECK(r.hostileAtOrBelow == -50);                     // FactionRules
    TOWN_REQUIRE(r.presets.count("18_cottage") == 1);
    CHECK(r.presets.at("18_cottage").beds == 2);
    CHECK(r.presets.at("13_gatehouse").kind == TownSiteKind::Gate);
    CHECK(r.roles.size() == 8);
    TOWN_REQUIRE(r.orders.count("modern_town_a") == 1);
    CHECK(r.orders.at("modern_town_a").front().recipe == "CookMealSimple");
}

TEST_CASE("T0: the trial town from its layout owns its sites, beds and things") {
    TownBrain brain(townDefs());
    const uint32_t id = townTrial(brain);
    const Town& t = *brain.town(id);
    int plots = 0, fields = 0, towers = 0, beds = 0;
    for (const TownSite& s : t.sites) {
        plots += s.preset.empty() ? 0 : 1;
        fields += s.kind == TownSiteKind::Field ? 1 : 0;
        towers += s.kind == TownSiteKind::Tower ? 1 : 0;
        beds += s.beds;
    }
    CHECK(plots == 21);
    CHECK(fields == 5);
    CHECK(towers == 4);
    CHECK(beds == 2 * 6 + 5 * 2 + 9 + 8);
    CHECK(t.alive() == 31);  // 80% of 39 beds
    CHECK(t.freeBeds() == 8);
    for (const TownResident& r : t.residents) {
        CHECK(r.bed != 0);  // everyone has a bed of the town's
    }
    CHECK(t.count("MealSimple") == 60);

    brain.claim(id, 1234);
    CHECK(brain.ownerOf(1234) == id);
    CHECK_FALSE(brain.colonyMayUse(1234));
    CHECK(brain.colonyMayUse(99));
    brain.release(1234);
    CHECK(brain.colonyMayUse(1234));
}

TEST_CASE("T4: roles by skill and guard shifts") {
    TownBrain brain(townDefs());
    const Town& t = *brain.town(townTrial(brain));
    CHECK(townCountRole(t, TownRole::Leader) == 1);
    CHECK(townCountRole(t, TownRole::Trader) == 1);
    CHECK(townCountRole(t, TownRole::Doctor) >= 1);
    const int guards = townCountRole(t, TownRole::Guard);
    CHECK(guards >= 6);
    int night = 0;
    for (const TownResident& r : t.residents) {
        if (r.role == TownRole::Guard) night += r.shift;
    }
    CHECK(night == guards / 2);
    // The leader is the most social person in town.
    int bestSocial = 0, leaderSocial = -1;
    for (const TownResident& r : t.residents) {
        bestSocial = std::max(bestSocial, r.skill(TownSkill::Social));
        if (r.role == TownRole::Leader) leaderSocial = r.skill(TownSkill::Social);
    }
    CHECK(leaderSocial == bestSocial);
}

TEST_CASE("T1 and T4: the timetable") {
    TownBrain brain(townDefs());
    SUBCASE("10:00: day guards on their posts, the gate first; everyone else works") {
        const Town& t = *brain.town(townTrial(brain, 10));
        int atGate = 0;
        for (const TownResident& r : t.residents) {
            if (r.role == TownRole::Guard) {
                CHECK(r.now.activity == (r.shift == 0 ? TownActivity::GuardPost : TownActivity::Sleep));
                const TownSite* s = t.site(r.now.site);
                atGate += r.now.activity == TownActivity::GuardPost && s != nullptr && s->kind == TownSiteKind::Gate;
            } else {
                CHECK(r.now.activity == TownActivity::Work);
            }
        }
        CHECK(atGate == 2);
    }
    SUBCASE("20:00: recreation") {
        const Town& t = *brain.town(townTrial(brain, 20));
        CHECK(townCountActivity(t, TownActivity::Relax) >= t.alive() - townCountRole(t, TownRole::Guard));
    }
    SUBCASE("23:00: bed, night guards on duty") {
        const Town& t = *brain.town(townTrial(brain, 23));
        for (const TownResident& r : t.residents) {
            if (r.role == TownRole::Guard && r.shift == 1) {
                CHECK(r.now.activity == TownActivity::GuardPost);
            } else if (r.role != TownRole::Guard) {
                CHECK(r.now.activity == TownActivity::Sleep);
                CHECK(r.now.site == r.bed);
            }
        }
    }
}

TEST_CASE("T1 and T2: ten days away, the town feeds itself") {
    TownBrain brain(townDefs());
    const uint32_t id = townTrial(brain, 6);
    brain.catchUp(id, 10 * 24);
    const Town& t = *brain.town(id);
    CHECK(t.alive() >= 31);  // nobody starved, and maybe a newcomer
    for (const TownResident& r : t.residents) {
        CHECK(r.malnutrition == 0.0f);
        CHECK(r.food > 0.0f);
        CHECK(r.rest > 0.0f);
    }
    // Farmers sowed, crops grew and were harvested and hauled in; cooks kept the meals up.
    int sown = 0;
    for (const TownSite& s : t.sites) sown += s.sown();
    CHECK(sown > 500);
    CHECK(t.count("RawRice") + t.count("RawPotatoes") + t.count("RawCorn") > 0);
    CHECK(t.count("MealSimple") > 0);
    const std::vector<TownEvent> events = brain.takeEvents();
    CHECK_FALSE(townHasEvent(events, TownEventKind::Starving));
    CHECK_FALSE(townHasEvent(events, TownEventKind::ResidentDied));
}

TEST_CASE("T3: standing orders are made at their benches, and shortages become wants") {
    TownBrain brain(townDefs());
    const uint32_t id = townTrial(brain, 9);
    Town& t = *brain.town(id);
    t.stock["ComponentIndustrial"] = 2;  // the order keeps 10; steel and copper are there
    brain.catchUp(id, 4 * 24);
    CHECK(t.count("ComponentIndustrial") >= 10);
    CHECK(t.count("ComponentIndustrial") <= 11);
    // Out of copper: no more components; the trader wants copper.
    t.stock["ComponentIndustrial"] = 0;
    t.stock.erase("Copper");
    brain.catchUp(id, 24);
    CHECK(t.count("ComponentIndustrial") == 0);
    const auto wants = brain.wants(id);
    TOWN_REQUIRE(wants.count("Copper") == 1);
    CHECK(wants.at("Copper") >= 40);
}

TEST_CASE("T5: trade from real stock") {
    TownBrain brain(townDefs());
    const uint32_t id = townTrial(brain);
    Town& t = *brain.town(id);
    // Only what is over its orders' keep is for sale: 60 meals, keeps 40.
    int meals = 0;
    for (const TownOffer& o : brain.offers(id)) {
        if (o.thing == "MealSimple") meals = o.count;
        CHECK(o.thing != "Silver");
    }
    CHECK(meals == 20);
    CHECK(brain.buyPrice("MealSimple") == 21);  // 15 x 1.4
    int silver = 100;
    CHECK(brain.buyFromTown(id, "MealSimple", 10, silver) == 4);  // 4 x 21 = 84
    CHECK(silver == 16);
    CHECK(t.count("MealSimple") == 56);
    CHECK(t.count("Silver") == 2500 + 84);
    // Selling: the town pays from its own silver.
    silver = 0;
    t.stock["Silver"] = 50;
    CHECK(brain.sellPrice("Steel") == 1);
    CHECK(brain.sellToTown(id, "Steel", 80, silver) == 50);
    CHECK(silver == 50);
    CHECK(t.count("Silver") == 0);
    // A hostile town does not trade.
    brain.reportAttackByColony(id);
    CHECK(brain.offers(id).empty());
}

TEST_CASE("T6: the alarm") {
    TownBrain brain(townDefs());
    const uint32_t id = townTrial(brain, 10);
    brain.setLive(id, true, townAt(1, 10));
    brain.takeEvents();
    brain.reportHostiles(id, 5);
    const Town& t = *brain.town(id);
    CHECK(t.alarm == TownAlarm::Alarm);
    for (const TownResident& r : t.residents) {
        if (r.role == TownRole::Guard) {
            CHECK(r.now.activity == TownActivity::Defend);  // night shift too
        } else {
            CHECK(r.now.activity == TownActivity::Shelter);
            const TownSite* s = t.site(r.now.site);
            TOWN_REQUIRE(s != nullptr);
            if (r.role == TownRole::Doctor) {
                CHECK(s->kind == TownSiteKind::Clinic);
            } else {
                CHECK((s->kind == TownSiteKind::Seat || s->kind == TownSiteKind::Housing || s->kind == TownSiteKind::Barracks));
            }
        }
    }
    std::vector<TownEvent> events = brain.takeEvents();
    CHECK(townHasEvent(events, TownEventKind::AlarmRaised));
    CHECK_FALSE(t.hostile);  // raiders, not the colony
    // Hostiles still seen: the alarm stays; then quiet for alarmClearHours: all clear.
    brain.advance(townAt(1, 11));
    brain.reportHostiles(id, 1);
    brain.advance(townAt(1, 12));
    CHECK(t.alarm == TownAlarm::Alarm);
    brain.advance(townAt(1, 14));
    CHECK(t.alarm == TownAlarm::Calm);
    events = brain.takeEvents();
    CHECK(townHasEvent(events, TownEventKind::AllClear));
    CHECK(townHasEvent(events, TownEventKind::Bell));  // noon
    // The colony attacking the town turns its faction hostile.
    brain.reportAttackByColony(id);
    events = brain.takeEvents();
    CHECK(t.hostile);
    TOWN_REQUIRE(townHasEvent(events, TownEventKind::TurnedHostile));
    for (const TownEvent& e : events) {
        if (e.kind == TownEventKind::TurnedHostile) CHECK(e.amount == -50);
    }
}

TEST_CASE("T6: guards fill the gate first when guards fall") {
    TownBrain brain(townDefs());
    const uint32_t id = townTrial(brain, 10);
    Town& t = *brain.town(id);
    brain.reportHostiles(id, 3);
    std::vector<uint32_t> guards;
    for (const TownResident& r : t.residents) {
        if (r.role == TownRole::Guard) guards.push_back(r.id);
    }
    // Kill guards one by one (others get made guards to keep the minimum); the gate is always manned.
    for (size_t i = 0; i + 2 < guards.size(); ++i) {
        brain.reportDeath(id, guards[i]);
    }
    int atGate = 0;
    for (const TownResident& r : t.residents) {
        const TownSite* s = t.site(r.now.site);
        atGate += r.alive && r.now.activity == TownActivity::Defend && s != nullptr && s->kind == TownSiteKind::Gate;
    }
    CHECK(atGate == 2);
}

TEST_CASE("T7: away mode catches up when the player comes back, the same every run") {
    auto run = [] {
        TownBrain brain(townDefs());
        const uint32_t id = townTrial(brain, 8, 99);
        brain.advance(townAt(6, 8));  // away: nothing happens yet
        CHECK(brain.town(id)->hour == townAt(1, 8) / kSecondsPerHour);
        brain.setLive(id, true, townAt(6, 8));
        CHECK(brain.town(id)->hour == townAt(6, 8) / kSecondsPerHour);
        return brain.saveText();
    };
    const std::string a = run();
    const std::string b = run();
    CHECK(a == b);
    CHECK(a.find("\"live\": true") != std::string::npos);
}

TEST_CASE("T7: live, real pawns do the work; background people are worked out by the brain") {
    TownBrain brain(townDefs());
    const uint32_t id = townTrial(brain, 8);
    Town& t = *brain.town(id);
    t.residents[0].background = true;
    brain.setLive(id, true, townAt(1, 8));
    const float food1 = t.residents[1].food;
    const float food0 = t.residents[0].food;
    brain.advance(townAt(1, 12));
    CHECK(t.residents[1].food == food1);  // the pawn on the map eats for itself
    CHECK(t.residents[0].food < food0);
}

TEST_CASE("T8: deaths, roles refilled, newcomers and ruin") {
    TownBrain brain(townDefs());
    const uint32_t id = townTrial(brain, 10);
    Town& t = *brain.town(id);
    uint32_t leader = 0;
    for (const TownResident& r : t.residents) {
        if (r.role == TownRole::Leader) leader = r.id;
    }
    brain.takeEvents();
    brain.reportDeath(id, leader);
    CHECK(townCountRole(t, TownRole::Leader) == 1);
    std::vector<TownEvent> events = brain.takeEvents();
    CHECK(townHasEvent(events, TownEventKind::ResidentDied));
    CHECK(townHasEvent(events, TownEventKind::RoleChanged));
    // Newcomers every 2 to 3 days while beds are empty.
    const int before = t.alive();
    brain.catchUp(id, 7 * 24);
    CHECK(t.alive() >= before + 2);
    CHECK(t.alive() <= before + 4);
    // Everyone dead: ruins.
    for (const TownResident& r : std::vector<TownResident>(t.residents)) {
        brain.reportDeath(id, r.id);
    }
    CHECK(t.ruined);
    events = brain.takeEvents();
    CHECK(townHasEvent(events, TownEventKind::TownRuined));
    brain.catchUp(id, 10 * 24);
    CHECK(t.alive() == 0);  // ruins stay empty
}

TEST_CASE("T1: no food, people starve") {
    TownBrain brain(townDefs());
    const uint32_t id = townTrial(brain, 10);
    Town& t = *brain.town(id);
    t.stock.clear();
    for (TownSite& s : t.sites) {
        s.plant.clear();
        s.cells = 0;
    }
    brain.catchUp(id, 6 * 24);
    CHECK(townHasEvent(brain.takeEvents(), TownEventKind::Starving));
    brain.catchUp(id, 4 * 24);
    CHECK(t.ruined);
}

TEST_CASE("T2: doctors tend the injured, who then heal") {
    TownBrain brain(townDefs());
    const uint32_t id = townTrial(brain, 9);
    Town& t = *brain.town(id);
    uint32_t hurt = 0;
    for (const TownResident& r : t.residents) {
        if (r.role == TownRole::Farmer) hurt = r.id;
    }
    brain.reportInjury(id, hurt, 0.5f);
    const int medicine = t.count("MedicineIndustrial") + t.count("MedicineHerbal");
    brain.catchUp(id, 2);
    TownResident* r = t.resident(hurt);
    CHECK(r->tended);
    CHECK(t.count("MedicineIndustrial") + t.count("MedicineHerbal") == medicine - 1);
    brain.catchUp(id, 24);
    CHECK(r->injury < 0.05f);
}

TEST_CASE("T2: fires pull the nearest people off their work") {
    TownBrain brain(townDefs());
    const uint32_t id = townTrial(brain, 10);
    Town& t = *brain.town(id);
    const uint32_t mess = townSiteOf(t, TownSiteKind::Mess)->id;
    brain.reportFire(id, mess, true);
    CHECK(townCountActivity(t, TownActivity::Firefight) == brain.rules().firefighters);
    brain.catchUp(id, 1);
    CHECK_FALSE(t.site(mess)->burning);
}

TEST_CASE("T9: destroyed buildings are rebuilt, the town hall first") {
    TownBrain brain(townDefs());
    const uint32_t id = townTrial(brain, 6);
    Town& t = *brain.town(id);
    const uint32_t hall = townSiteOf(t, TownSiteKind::Seat)->id;
    uint32_t cottage = 0;
    for (const TownSite& s : t.sites) {
        if (s.preset == "18_cottage") cottage = s.id;
    }
    t.stock["BlocksGranite"] = 1000;
    t.stock["Steel"] = 2000;
    brain.reportSiteDamage(id, hall, 0.0f, true);
    brain.reportSiteDamage(id, cottage, 0.0f, true);
    CHECK(t.freeBeds() == 0);  // 10 beds gone
    brain.catchUp(id, 2);
    CHECK(t.site(hall)->materialsIn);
    CHECK_FALSE(t.site(cottage)->materialsIn);
    CHECK(t.count("BlocksGranite") == 100);
    brain.catchUp(id, 8 * 24);
    CHECK_FALSE(t.site(hall)->destroyed);
    CHECK_FALSE(t.site(cottage)->destroyed);
    CHECK(t.site(hall)->beds == 8);
    const std::vector<TownEvent> events = brain.takeEvents();
    int rebuilt = 0;
    for (const TownEvent& e : events) {
        if (e.kind == TownEventKind::SiteRebuilt) ++rebuilt;
    }
    CHECK(rebuilt == 2);
}

TEST_CASE("T9: a full, well-fed town grows onto its yards") {
    TownBrain brain(townDefs());
    std::string error;
    TownSpec spec = brain.specFromLayout(townLayoutText(), 7, error);
    spec.residents = 39;  // every bed taken
    const uint32_t id = brain.addTown(spec, townAt(1, 6));
    Town& t = *brain.town(id);
    TOWN_REQUIRE(t.freeBeds() == 0);
    const TownSite* yard = townSiteOf(t, TownSiteKind::Yard);
    TOWN_REQUIRE(yard != nullptr);
    const uint32_t yardId = yard->id;
    t.stock["MealSimple"] = 3000;
    t.stock["Steel"] = 2000;
    t.stock["WoodLog"] = 2000;
    brain.catchUp(id, static_cast<int64_t>((brain.rules().growAfterFullDays + 3) * 24));
    CHECK(t.site(yardId)->preset == brain.rules().growPreset);
    CHECK_FALSE(t.site(yardId)->destroyed);
    CHECK(t.site(yardId)->beds == 2);
    CHECK(townHasEvent(brain.takeEvents(), TownEventKind::TownGrew));
}

TEST_CASE("towns save and load") {
    TownBrain brain(townDefs());
    const uint32_t id = townTrial(brain, 10);
    brain.claim(id, 0xFFFFFFFF00000001ull);
    brain.reportInjury(id, 3, 0.3f);
    brain.catchUp(id, 30);
    const std::string text = brain.saveText();
    TownBrain loaded(townDefs());
    std::string error;
    TOWN_REQUIRE(loaded.loadText(text, error));
    CHECK(loaded.saveText() == text);
    CHECK(loaded.ownerOf(0xFFFFFFFF00000001ull) == id);
    // And both go on the same.
    brain.catchUp(id, 48);
    loaded.catchUp(id, 48);
    CHECK(loaded.saveText() == brain.saveText());
    CHECK_FALSE(loaded.loadText("{}", error));
}

TEST_CASE("a city's worth of people runs fast") {
    TownBrain brain(townDefs());
    std::string error;
    TownSpec spec = brain.specFromLayout(townLayoutText(), 5, error);
    // Twenty towns' worth of buildings: about 600 people.
    const std::vector<TownSite> one = spec.sites;
    for (int i = 1; i < 20; ++i) {
        for (TownSite s : one) {
            s.x += 300 * (i % 5);
            s.y += 300 * (i / 5);
            spec.sites.push_back(s);
        }
    }
    const uint32_t id = brain.addTown(spec, townAt(1, 6));
    CHECK(brain.town(id)->alive() > 500);
    const auto start = std::chrono::steady_clock::now();
    brain.catchUp(id, 5 * 24);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    CHECK(brain.town(id)->alive() > 500);
    CHECK(seconds < 20.0);
    MESSAGE("600 people, 5 days: " << seconds << " s");
}
