// Skill effects (sneed 2026-12-15): every work skill is linear, 1 + 0.05 x level, so level 20 works twice as fast as level 0;
// yields, carrying, building prerequisites and meal buffs. See docs/design/skills.md "What a skill does".
#include "FuelTestHelper.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define SKFX_REQUIRE(...)                  \
    do {                                   \
        const bool skfxOk = (__VA_ARGS__); \
        CHECK(skfxOk);                     \
        if (!skfxOk) {                     \
            return;                        \
        }                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> skfxDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

Sim skfxSim() { return Sim(SimSettings{5, 48, 0, 0, true}, skfxDefs()); }

// A colonist with every work skill below at `level`, standing at `cell`.
Entity skfxPawn(Sim& sim, CellPos cell, int level) {
    sim.submit(SpawnThingCommand{"Human", cell, 1});
    sim.step();
    Entity pawn = kNoEntity;
    for (const Event& e : sim.events()) {
        if (e.type == EventType::ThingSpawned && e.cell == cell) {
            pawn = e.thing;
        }
    }
    if (pawn == kNoEntity) {
        return pawn;
    }
    Colonist colonist;
    for (const char* skill : {"Mining", "Plants", "Construction", "Cooking", "Crafting", "Animals"}) {
        colonist.skills.push_back(SkillRecord{skill, level, Passion::None, 0.0f, false});
    }
    sim.things().registry().emplace<Colonist>(pawn, std::move(colonist));
    return pawn;
}

}  // namespace

TEST_CASE("Skill effects: mining, plant work, building, digging, cooking and crafting go 1 + 5% a level: 20 is twice 0") {
    Sim sim = skfxSim();
    sim.stepMany(12 * kSecondsPerHour);  // midday: the light is the same for both
    const Entity novice = skfxPawn(sim, CellPos{20, 20, 0}, 0);
    const Entity master = skfxPawn(sim, CellPos{21, 20, 0}, 20);
    SKFX_REQUIRE(novice != kNoEntity && master != kNoEntity);
    const JobSystem& jobs = sim.jobs();
    CHECK(jobs.miningSpeed(master) / jobs.miningSpeed(novice) == doctest::Approx(2.0));
    CHECK(jobs.plantWorkSpeed(master) / jobs.plantWorkSpeed(novice) == doctest::Approx(2.0));
    CHECK(jobs.constructionSpeed(master) / jobs.constructionSpeed(novice) == doctest::Approx(2.0));
    CHECK(jobs.constructionSpeed(master, "Mining") / jobs.constructionSpeed(novice, "Mining") == doctest::Approx(2.0));  // digging
    CHECK(sim.construction().skillSpeed(novice) == doctest::Approx(1.0));
    CHECK(sim.construction().skillSpeed(master) == doctest::Approx(2.0));
    const BillSystem& bills = jobs.bills();
    for (const char* name : {"CookMealSimple", "MakeComponentIndustrial"}) {
        const Recipe* recipe = bills.recipe(sim.defs().idOf("Recipes", name));
        SKFX_REQUIRE(recipe != nullptr);
        CHECK(bills.workSpeed(novice, *recipe) == doctest::Approx(1.0));
        CHECK(bills.workSpeed(master, *recipe) == doctest::Approx(2.0));
    }
    // Yields: mining +2.5% a level, plants +5% a level.
    CHECK(jobs.yieldFactor(0) == doctest::Approx(1.0));
    CHECK(jobs.yieldFactor(20) == doctest::Approx(1.5));
    CHECK(jobs.yieldFactor(0, true) == doctest::Approx(1.0));
    CHECK(jobs.yieldFactor(20, true) == doctest::Approx(2.0));
}

TEST_CASE("Skill effects: each Mining level carries 2 kg more and takes 2% off the load's slowdown") {
    Sim sim = skfxSim();
    const Entity novice = skfxPawn(sim, CellPos{20, 20, 0}, 0);
    const Entity master = skfxPawn(sim, CellPos{21, 20, 0}, 20);
    SKFX_REQUIRE(novice != kNoEntity && master != kNoEntity);
    CHECK(sim.jobs().carryCapacity(master) - sim.jobs().carryCapacity(novice) == doctest::Approx(40.0));
    // The same full-ish load: the miner is slowed 40% less.
    sim.submit(SpawnThingCommand{"Steel", CellPos{20, 21, 0}, 75});
    sim.submit(SpawnThingCommand{"Steel", CellPos{21, 21, 0}, 75});
    sim.step();
    const auto carry = [&](Entity pawn, CellPos cell) {
        Entity steel = kNoEntity;
        sim.things().registry().view<const Thing, const Position>().each([&](Entity e, const Thing& thing, const Position& pos) {
            if (thing.def == sim.defs().idOf("Things", "Steel") && cellOf(pos) == cell) {
                steel = e;
            }
        });
        if (steel != kNoEntity) {
            sim.things().registry().emplace_or_replace<Carrying>(pawn, Carrying{steel});
        }
        return steel != kNoEntity;
    };
    SKFX_REQUIRE(carry(novice, CellPos{20, 21, 0}) && carry(master, CellPos{21, 21, 0}));
    const float slowNovice = 1.0f - sim.jobs().loadSpeedFactor(novice);
    const float slowMaster = 1.0f - sim.jobs().loadSpeedFactor(master);
    CHECK(slowNovice > 0.0f);
    CHECK(slowMaster < slowNovice);
}

TEST_CASE("Skill effects: a building with a Construction prerequisite waits for a builder good enough; basic ones don't") {
    Sim sim = skfxSim();
    const Construction& c = sim.construction();
    CHECK(c.skillNeeded(sim.defs().idOf("Things", "SolarGenerator")) == 6);
    CHECK(c.skillNeeded(sim.defs().idOf("Things", "HospitalBed")) == 8);
    CHECK(c.skillNeeded(sim.defs().idOf("Things", "Wall")) == 0);
    const Entity novice = skfxPawn(sim, CellPos{20, 20, 0}, 0);
    const Entity builder = skfxPawn(sim, CellPos{21, 20, 0}, 6);
    SKFX_REQUIRE(novice != kNoEntity && builder != kNoEntity);
    CHECK_FALSE(c.skilledEnough(novice, sim.defs().idOf("Things", "SolarGenerator")));
    CHECK(c.skilledEnough(novice, sim.defs().idOf("Things", "Wall")));
    CHECK(c.skilledEnough(builder, sim.defs().idOf("Things", "SolarGenerator")));
}

TEST_CASE("Skill effects: fine and lavish meals need Cooking 5 and 10 and three and eight times a simple meal's food") {
    Sim sim = skfxSim();
    const BillSystem& bills = sim.jobs().bills();
    const Recipe* simple = bills.recipe(sim.defs().idOf("Recipes", "CookMealSimple"));
    const Recipe* fine = bills.recipe(sim.defs().idOf("Recipes", "CookMealFine"));
    const Recipe* lavish = bills.recipe(sim.defs().idOf("Recipes", "CookMealLavish"));
    SKFX_REQUIRE(simple != nullptr && fine != nullptr && lavish != nullptr);
    const auto food = [](const Recipe& r) {
        double total = 0.0;
        for (const RecipeIngredient& i : r.ingredients) {
            total += i.byNutrition ? i.amount : 0.0;
        }
        return total;
    };
    CHECK(fine->minSkill == 5);
    CHECK(lavish->minSkill == 10);
    CHECK(food(*fine) == doctest::Approx(3.0 * food(*simple)));
    CHECK(food(*lavish) == doctest::Approx(8.0 * food(*simple)));
}

TEST_CASE("Skill effects: a fine meal is +3 mood and 20% faster healing for a day, a lavish one +5 and 35%; another adds a day") {
    Sim sim = skfxSim();
    const Entity pawn = skfxPawn(sim, CellPos{20, 20, 0}, 0);
    SKFX_REQUIRE(pawn != kNoEntity);
    entt::registry& reg = sim.things().registry();
    if (!reg.all_of<Mood>(pawn)) {
        reg.emplace<Mood>(pawn);
    }
    const int64_t now = sim.time().seconds;
    CHECK(sim.health().mealHealFactor(pawn, now) == doctest::Approx(1.0));
    sim.mood().remember(pawn, "AteFineMeal", now);
    CHECK(sim.health().mealHealFactor(pawn, now) == doctest::Approx(1.2));
    const auto expiresOf = [&](const char* name) {
        for (const Memory& m : reg.get<Mood>(pawn).memories) {
            if (m.def == name) {
                return m.expires;
            }
        }
        return int64_t{-1};
    };
    CHECK(expiresOf("AteFineMeal") == now + kSecondsPerDay);
    sim.mood().remember(pawn, "AteFineMeal", now);  // a second fine meal: two days left
    CHECK(expiresOf("AteFineMeal") == now + 2 * kSecondsPerDay);
    sim.mood().remember(pawn, "AteLavishMeal", now);
    CHECK(sim.health().mealHealFactor(pawn, now) == doctest::Approx(1.35));  // the best one counts
    CHECK(sim.health().mealHealFactor(pawn, now + kSecondsPerDay + 1) == doctest::Approx(1.2));  // the lavish one faded
    CHECK(sim.health().mealHealFactor(pawn, now + 2 * kSecondsPerDay + 1) == doctest::Approx(1.0));
    const DefId fineThought = sim.defs().idOf("Thoughts", "AteFineMeal");
    const DefId lavishThought = sim.defs().idOf("Thoughts", "AteLavishMeal");
    CHECK(sim.defs().get(fineThought).number("moodOffset") == doctest::Approx(3.0));
    CHECK(sim.defs().get(lavishThought).number("moodOffset") == doctest::Approx(5.0));
}

TEST_CASE("Skill effects: a finished \"do X times\" bill stays, done, and can be ordered again") {
    Sim sim = skfxSim();
    sim.submit(SpawnThingCommand{"ElectricStove", CellPos{15, 15, 0}, 1});
    sim.step();
    Entity stove = kNoEntity;
    for (const Event& e : sim.events()) {
        if (e.type == EventType::ThingSpawned && sim.defs().get(e.def).defName() == "ElectricStove") {
            stove = e.thing;
        }
    }
    SKFX_REQUIRE(stove != kNoEntity);
    BillSystem& bills = sim.jobs().bills();
    std::string error;
    const uint32_t id = bills.addBill(stove, "CookMealSimple", BillMode::Count, 2, error);
    SKFX_REQUIRE(id != 0);
    CHECK_FALSE(bills.iterationDone(stove, id));
    CHECK(bills.iterationDone(stove, id));  // the last one: done
    const Bill* bill = bills.find(stove, id);
    SKFX_REQUIRE(bill != nullptr);
    CHECK(bill->count == 0);
    CHECK(bill->ordered == 2);
    CHECK_FALSE(bills.shouldDo(*bill));
    CHECK_FALSE(bills.iterationDone(stove, id));  // a done bill stays done
    SKFX_REQUIRE(bills.setBill(stove, id, BillMode::Count, bill->ordered, false, error));
    CHECK(bills.find(stove, id)->count == 2);
    CHECK(bills.shouldDo(*bills.find(stove, id)));
    Snapshot snap;
    sim.writeSnapshot(snap);
    const ThingView* view = snap.find(stove);
    SKFX_REQUIRE(view != nullptr && view->billCount == 1);
    CHECK(snap.bills[view->firstBill].ordered == 2);
}
