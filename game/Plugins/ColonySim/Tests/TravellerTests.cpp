#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Travellers.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#define TRAVELLER_REQUIRE(...)                          \
    do {                                                \
        const bool ok = static_cast<bool>(__VA_ARGS__); \
        CHECK(ok);                                      \
        if (!ok) {                                      \
            return;                                     \
        }                                               \
    } while (false)

using namespace colony;

// Somebody who walks up on the first day and asks for something (docs/design/travellers.md).

namespace {

std::shared_ptr<const DefDatabase> travellerDefs() {
    static std::shared_ptr<const DefDatabase> db;
    if (db == nullptr) {
        auto loaded = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *loaded, errors);
        db = loaded;
    }
    return db;
}

std::unique_ptr<Sim> travellerSim(uint64_t seed) {
    SimSettings s;
    s.seed = seed;
    s.mapSize = 96;
    s.scenario = "Crashlanded";
    return std::make_unique<Sim>(s, travellerDefs());
}

const Quest* travellerOffer(Sim& sim, const std::string& kind) {
    uint32_t id = 0;
    std::string error;
    const bool made = sim.quests().offerTraveller({kind}, id, error);
    INFO(error);
    CHECK(made);
    return made ? sim.quests().find(id) : nullptr;
}

// Runs until the quest is over or that many game hours have gone.
void travellerRun(Sim& sim, uint32_t id, float hours) {
    const int64_t until = sim.time().seconds + static_cast<int64_t>(hours * static_cast<float>(kSecondsPerHour));
    while (sim.time().seconds < until && sim.quests().find(id)->state == QuestState::Active) {
        sim.step();
    }
}

}  // namespace

TEST_CASE("travellers: a guest moves in, works, takes no orders, and leaves with their people") {
    auto sim = travellerSim(5);
    const Quest* quest = travellerOffer(*sim, "Traveller_Guest");
    TRAVELLER_REQUIRE(quest != nullptr);
    const uint32_t id = quest->id;
    const entt::registry& reg = sim->things().registry();
    const Entity guest = quest->people.at(0);
    CHECK((quest->faction == "ClanGentle" || quest->faction == "FrayCompact" || sim->defs().find("Factions", quest->faction)->flag("firstFriend")));
    CHECK(reg.all_of<Visitor>(guest));  // waits near the camp, nobody's enemy
    CHECK(sim->quests().offerText(*quest).find('{') == std::string::npos);
    CHECK_FALSE(sim->quests().isMain(*quest));
    const int people = sim->raids().colonistCount();
    const float before = sim->trade().goodwill(quest->faction);

    sim->submit(QuestCommand{"accept", id, ""});
    sim->step();
    quest = sim->quests().find(id);
    TRAVELLER_REQUIRE(quest->state == QuestState::Active);
    CHECK_FALSE(reg.all_of<Visitor>(guest));
    CHECK(reg.all_of<HouseGuest, Worker, WorkSettings>(guest));
    CHECK(sim->fighters().factionOf(guest) == kPlayerFaction);
    CHECK(sim->raids().colonistCount() == people);  // nobody to fight more raiders for
    // No orders, alone or in a group.
    sim->submit(DraftCommand{guest, true});
    sim->step();
    CHECK((!reg.all_of<Fighter>(guest) || !reg.get<Fighter>(guest).drafted));
    // Two days on their people come, with goods, and the guest goes with them.
    travellerRun(*sim, id, 49.0f);
    quest = sim->quests().find(id);
    CHECK(quest->state == QuestState::Completed);
    CHECK(sim->trade().goodwill(quest->faction) == doctest::Approx(before + 2.0f).epsilon(0.05));
    TRAVELLER_REQUIRE(reg.valid(guest) && reg.all_of<Visitor>(guest));
    const Visit* visit = sim->trade().find(reg.get<Visitor>(guest).visit);
    TRAVELLER_REQUIRE(visit != nullptr);
    CHECK(visit->kind == VisitKind::Caravan);
    CHECK(visit->members.size() >= 2);
    CHECK_FALSE(reg.all_of<HouseGuest>(guest));
    for (int i = 0; i < 30 * kSecondsPerHour && sim->things().spawned(guest); ++i) {
        sim->step();
    }
    CHECK_FALSE(sim->things().spawned(guest));
}

TEST_CASE("travellers: sent away, they walk on and nothing comes of it") {
    auto sim = travellerSim(6);
    const Quest* quest = travellerOffer(*sim, "Traveller_Hunted");
    TRAVELLER_REQUIRE(quest != nullptr);
    const uint32_t id = quest->id;
    const Entity guest = quest->people.at(0);
    const float before = sim->trade().goodwill(quest->faction);
    sim->submit(QuestCommand{"decline", id, ""});
    sim->step();
    CHECK(sim->quests().find(id)->state == QuestState::Declined);
    CHECK(sim->trade().goodwill(sim->quests().find(id)->faction) == doctest::Approx(before));
    for (int i = 0; i < 6 * kSecondsPerHour && sim->things().spawned(guest); ++i) {
        sim->step();
    }
    CHECK_FALSE(sim->things().spawned(guest));
    CHECK(sim->raids().state().squads.empty());
}

TEST_CASE("travellers: an odd-coloured raptor, hunted together, and saved half way") {
    auto sim = travellerSim(7);
    const Quest* quest = travellerOffer(*sim, "Traveller_Raptor");
    TRAVELLER_REQUIRE(quest != nullptr);
    const uint32_t id = quest->id;
    std::string error;
    TRAVELLER_REQUIRE(sim->quests().accept(id, error));
    quest = sim->quests().find(id);
    TRAVELLER_REQUIRE(quest->people.size() == 2);
    const Entity guest = quest->people[0];
    const Entity raptor = quest->people[1];
    const QuestPrey coat = sim->things().registry().get<QuestPrey>(raptor);
    CHECK(std::max({coat.r, coat.g, coat.b}) > 1.8f);
    Snapshot shot;
    sim->writeSnapshot(shot);
    const auto view = std::find_if(shot.things.begin(), shot.things.end(), [&](const ThingView& v) { return v.id == raptor; });
    TRAVELLER_REQUIRE(view != shot.things.end());
    CHECK(view->animalLook.r == doctest::Approx(coat.r));
    const auto listed = std::find_if(shot.quests.begin(), shot.quests.end(), [&](const QuestView& v) { return v.id == id; });
    TRAVELLER_REQUIRE(listed != shot.quests.end());
    CHECK(listed->siteHome);
    CHECK(listed->steps.size() == 2);
    CHECK_FALSE(listed->main);

    // The guest does nothing about it until somebody hunts it.
    for (int i = 0; i < 30; ++i) {
        sim->step();
    }
    const auto after = [&] {
        const Fighter* f = sim->things().registry().try_get<Fighter>(guest);
        return f != nullptr && f->drafted && f->forcedTarget == raptor;
    };
    CHECK_FALSE(after());
    TRAVELLER_REQUIRE(sim->husbandry().markHunt(raptor, true, error));
    for (int i = 0; i < 10 && !after(); ++i) {
        sim->step();
    }
    CHECK(after());

    SaveLoadResult loaded = loadSim(saveSim(*sim), travellerDefs());
    INFO(loaded.error);
    TRAVELLER_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    CHECK(loaded.sim->things().registry().get<QuestPrey>(raptor).r == doctest::Approx(coat.r));
    CHECK(loaded.sim->things().registry().all_of<HouseGuest>(guest));

    const int64_t killed = sim->time().seconds;
    sim->health().kill(raptor, DeathCause::BloodLoss);
    travellerRun(*sim, id, 26.0f);
    CHECK(sim->quests().find(id)->state == QuestState::Completed);
    CHECK(sim->time().seconds - killed <= kSecondsPerDay + 60);  // a day after, not the two it could have taken
}

TEST_CASE("travellers: two raiders come after the third kind") {
    auto sim = travellerSim(8);
    const Quest* quest = travellerOffer(*sim, "Traveller_Hunted");
    TRAVELLER_REQUIRE(quest != nullptr);
    const uint32_t id = quest->id;
    std::string error;
    TRAVELLER_REQUIRE(sim->quests().accept(id, error));
    for (int i = 0; i < 3 * kSecondsPerHour && !sim->quests().find(id)->launched; ++i) {
        sim->step();
    }
    quest = sim->quests().find(id);
    CHECK(quest->launched);
    const auto& squads = sim->raids().state().squads;
    const auto squad = std::find_if(squads.begin(), squads.end(), [&](const Squad& s) { return s.id == quest->squad; });
    TRAVELLER_REQUIRE(squad != squads.end());
    CHECK(squad->started == 2);
    const std::vector<Entity> raiders = squad->members;
    for (const Entity raider : raiders) {
        sim->health().kill(raider, DeathCause::BloodLoss);
    }
    travellerRun(*sim, id, 26.0f);
    CHECK(sim->quests().find(id)->state == QuestState::Completed);
}

TEST_CASE("travellers: the first day's one waits while the main character is away, and comes once they are back") {
    auto sim = travellerSim(21);
    sim->submit(SetNarratorCommand{"Orrin", ""});
    bool away = true;
    sim->narrator().setHold([&away] { return away; });
    const auto fired = [&] { return sim->narrator().state().fired.size(); };
    while (sim->time().seconds < 18 * kSecondsPerHour) {
        sim->step();
    }
    CHECK(fired() == 0);
    away = false;
    for (int i = 0; i < kSecondsPerHour && fired() == 0; ++i) {
        sim->step();
    }
    TRAVELLER_REQUIRE(fired() == 1);
    CHECK(sim->narrator().state().fired[0].incident == "TravellerArrives");
}

TEST_CASE("travellers: one comes on the first day, one of three, and nothing else by chance before the third") {
    std::vector<std::string> kinds;
    for (uint64_t seed = 20; seed < 28; ++seed) {
        CAPTURE(seed);
        auto sim = travellerSim(seed);
        sim->submit(SetNarratorCommand{"Orrin", ""});
        while (sim->time().seconds < 16 * kSecondsPerHour) {
            sim->step();
        }
        std::vector<std::string> fired;
        for (const IncidentFired& f : sim->narrator().state().fired) {
            fired.push_back(f.incident);
        }
        CHECK(fired == std::vector<std::string>{"TravellerArrives"});
        for (const Quest& q : sim->quests().state().quests) {
            if (!q.people.empty()) {
                kinds.push_back(q.kind);
            }
        }
    }
    CHECK(kinds.size() == 8);
    std::sort(kinds.begin(), kinds.end());
    kinds.erase(std::unique(kinds.begin(), kinds.end()), kinds.end());
    CHECK(kinds.size() >= 2);  // drawn by chance
}
