#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Newcomers.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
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

#define NEWCOMER_REQUIRE(...)                           \
    do {                                                \
        const bool ok = static_cast<bool>(__VA_ARGS__); \
        CHECK(ok);                                      \
        if (!ok) {                                      \
            return;                                     \
        }                                               \
    } while (false)

using namespace colony;

// People who walk up and ask to live with the colony (docs/design/newcomers.md).

namespace {

std::shared_ptr<const DefDatabase> newcomerDefs() {
    static std::shared_ptr<const DefDatabase> db;
    if (db == nullptr) {
        auto loaded = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *loaded, errors);
        db = loaded;
    }
    return db;
}

std::unique_ptr<Sim> newcomerSim(uint64_t seed) {
    SimSettings s;
    s.seed = seed;
    s.mapSize = 96;
    s.scenario = "Crashlanded";
    auto sim = std::make_unique<Sim>(s, newcomerDefs());
    sim->submit(SetNarratorCommand{"", ""});  // nothing by itself unless the test wants it
    sim->step();
    return sim;
}

const Quest* newcomerCome(Sim& sim, const std::string& kind) {
    uint32_t id = 0;
    std::string error;
    const bool came = sim.newcomers().come(kind, id, error);
    INFO(kind << ": " << error);
    CHECK(came);
    return came ? sim.quests().find(id) : nullptr;
}

void newcomerAnswer(Sim& sim, uint32_t id, const char* answer) {
    sim.submit(QuestCommand{answer, id, ""});
    sim.step();
}

void newcomerRun(Sim& sim, float hours) {
    for (int64_t left = static_cast<int64_t>(hours * static_cast<float>(kSecondsPerHour)); left > 0; --left) {
        sim.step();
    }
}

}  // namespace

TEST_CASE("newcomers: somebody asks, is taken in, and is one of the colony") {
    auto sim = newcomerSim(5);
    const entt::registry& reg = sim->things().registry();
    const int before = sim->newcomers().size();
    const Quest* quest = newcomerCome(*sim, "Newcomer_Joins");
    NEWCOMER_REQUIRE(quest != nullptr);
    const uint32_t id = quest->id;
    const std::vector<Entity> people = quest->people;
    NEWCOMER_REQUIRE(!people.empty());
    CHECK(reg.all_of<Visitor>(people[0]));  // waits near the camp, nobody's enemy
    CHECK(sim->newcomers().size() == before);
    const std::string text = sim->quests().offerText(*quest);
    INFO(text);
    CHECK(text.find('{') == std::string::npos);
    CHECK(text.find(reg.get<Colonist>(people[0]).nickName) != std::string::npos);
    Snapshot snap;
    sim->writeSnapshot(snap);
    const auto view = std::find_if(snap.quests.begin(), snap.quests.end(), [&](const QuestView& q) { return q.id == id; });
    NEWCOMER_REQUIRE(view != snap.quests.end());
    CHECK(view->newcomer);
    CHECK(view->text == text);
    CHECK_FALSE(view->main);

    newcomerAnswer(*sim, id, "accept");
    CHECK(sim->quests().find(id)->state == QuestState::Completed);
    for (const Entity who : people) {
        CHECK_FALSE(reg.all_of<Visitor>(who));
        CHECK_FALSE(reg.all_of<HouseGuest>(who));
        CHECK(reg.all_of<Worker, WorkSettings>(who));
        CHECK(sim->fighters().factionOf(who) == kPlayerFaction);
    }
    CHECK(sim->newcomers().size() == before + static_cast<int>(people.size()));
    // They take orders like everybody.
    sim->submit(DraftCommand{people[0], true});
    sim->step();
    CHECK((reg.all_of<Fighter>(people[0]) && reg.get<Fighter>(people[0]).drafted));
}

TEST_CASE("newcomers: turned away, or left without an answer, they walk on") {
    auto sim = newcomerSim(6);
    for (const bool answered : {true, false}) {
        const Quest* quest = newcomerCome(*sim, "Newcomer_Joins");
        NEWCOMER_REQUIRE(quest != nullptr);
        const uint32_t id = quest->id;
        const Entity who = quest->people.at(0);
        if (answered) {
            newcomerAnswer(*sim, id, "decline");
            CHECK(sim->quests().find(id)->state == QuestState::Declined);
        } else {
            newcomerRun(*sim, 24.5f);
            CHECK(sim->quests().find(id)->state == QuestState::Expired);
        }
        for (int i = 0; i < 6 * kSecondsPerHour && sim->things().spawned(who); ++i) {
            sim->step();
        }
        CHECK_FALSE(sim->things().spawned(who));
    }
}

TEST_CASE("newcomers: every day adds one, and the chance grows with how many are missing") {
    auto sim = newcomerSim(7);
    NewcomerSystem& newcomers = sim->newcomers();
    CHECK(newcomers.wanted() == 1);
    CHECK(newcomers.chanceToday() == doctest::Approx(0.0f));  // large enough for its first day
    // A colony of one: the third day already finds it short of two.
    std::vector<Entity> people;
    for (const auto [e, person] : sim->things().registry().view<const Colonist>().each()) {
        if (sim->fighters().factionOf(e) == kPlayerFaction) {
            people.push_back(e);
        }
    }
    NEWCOMER_REQUIRE(people.size() > 1);
    for (size_t i = 1; i < people.size(); ++i) {
        sim->things().destroy(people[i]);
    }
    CHECK(newcomers.size() == 1);
    newcomerRun(*sim, 24.0f * 2.0f);
    CHECK(newcomers.wanted() == 3);
    const int missing = 3 - newcomers.size();
    NEWCOMER_REQUIRE(missing > 0);
    CHECK(newcomers.chanceToday() == doctest::Approx(std::min(0.9f, 0.35f + 0.08f * static_cast<float>(missing - 1))));
    sim->quests().tune({{"newcomers.cap", 2.0f}});
    CHECK(newcomers.wanted() == 2);
    // Nobody has come by themselves in a game where nothing does.
    CHECK(sim->quests().state().quests.size() <= 1);  // the story's
    // On the next day somebody does, when it is sure.
    sim->quests().tune({{"newcomers.chance", 3.0f}, {"kind.Newcomer_Hunted", 0.0f}, {"kind.Newcomer_Mate", 0.0f}, {"kind.Newcomer_Slavers", 0.0f}, {"kind.Newcomer_Pod", 0.0f}, {"events.hostileRate", 0.0f}, {"events.friendlyRate", 0.0f}});
    sim->submit(SetNarratorCommand{"Orrin", ""});
    bool came = false;
    for (int i = 0; i < kSecondsPerDay && !came; ++i) {
        sim->step();
        for (const Quest& quest : sim->quests().state().quests) {
            came = came || sim->quests().isNewcomer(quest);
        }
    }
    CHECK(came);
    const float hour = static_cast<float>(sim->time().seconds % kSecondsPerDay) / static_cast<float>(kSecondsPerHour);
    CHECK(hour >= 8.0f);
    CHECK(hour <= 21.0f);
}

TEST_CASE("newcomers: every race comes, each with its own story and its own body") {
    auto sim = newcomerSim(8);
    const entt::registry& reg = sim->things().registry();
    std::set<std::string> races;
    std::set<std::string> stories;
    int told = 0;
    for (int i = 0; i < 45; ++i) {
        const Quest* quest = newcomerCome(*sim, "Newcomer_Joins");
        NEWCOMER_REQUIRE(quest != nullptr);
        const std::string race = reg.get<PawnLooks>(quest->people.at(0)).lineage;
        const Def* lineage = sim->defs().find("Lineages", race);
        NEWCOMER_REQUIRE(lineage != nullptr);
        CHECK(sim->newcomers().race(*quest) == (race == "Baseline" ? "human" : lineage->label()));
        races.insert(race);
        stories.insert(sim->newcomers().state().told.back());
        ++told;
        newcomerAnswer(*sim, quest->id, "decline");
    }
    CHECK(races.size() >= 11);
    CHECK(stories.size() >= 30);  // those told least lately first
    CHECK(told == 45);
}

TEST_CASE("newcomers: the stories are whole") {
    const auto defs = newcomerDefs();
    const Def* rules = defs->find("Rules", "NewcomerRules");
    NEWCOMER_REQUIRE(rules != nullptr);
    std::set<std::string> joins;
    std::set<std::string> hunted;
    for (const DefId id : defs->idsOfKind("NewcomerTales")) {
        const Def& tale = defs->get(id);
        INFO(tale.defName());
        const std::string what = tale.text("case");
        CHECK_FALSE(tale.label().empty());
        CHECK_FALSE(tale.text("said").empty());
        if (what != "Slavers") {
            CHECK(tale.text("scene").find("{name}") != std::string::npos);
            CHECK_FALSE(tale.text("accepted").empty());
            CHECK_FALSE(tale.text("declined").empty());
            CHECK(defs->find("Lineages", tale.text("lineage")) != nullptr);
        }
        if (what == "Hunted") {
            CHECK(tale.text("said").find("{foe}") != std::string::npos);  // the player is told who comes after them
        }
        if (what == "Joins" && tale.integer("people", 1) == 1) {
            joins.insert(tale.text("lineage"));
        }
        if (what == "Hunted") {
            hunted.insert(tale.text("lineage"));
        }
    }
    for (size_t i = 0; i < rules->count("races"); ++i) {
        const std::string at = "races." + std::to_string(i);
        const std::string race = rules->text((at + ".lineage").c_str());
        INFO(race);
        CHECK(joins.count(race) == 1);
        CHECK((rules->count((at + ".strong").c_str()) > 0) == (hunted.count(race) == 1));
    }
}

TEST_CASE("newcomers: a strong one who is chased brings the attack along") {
    auto sim = newcomerSim(9);
    const entt::registry& reg = sim->things().registry();
    const Quest* quest = newcomerCome(*sim, "Newcomer_Hunted");
    NEWCOMER_REQUIRE(quest != nullptr);
    const uint32_t id = quest->id;
    const Entity who = quest->people.at(0);
    const Def* foe = sim->defs().find("Factions", quest->faction);
    NEWCOMER_REQUIRE(foe != nullptr);
    CHECK(sim->quests().offerText(*quest).find(foe->label()) != std::string::npos);
    CHECK(quest->points >= 35.0f);
    const Colonist& person = reg.get<Colonist>(who);
    CHECK(std::find(person.disabledWorkTags.begin(), person.disabledWorkTags.end(), "Violent") == person.disabledWorkTags.end());
    newcomerAnswer(*sim, id, "accept");
    CHECK(sim->quests().find(id)->state == QuestState::Active);
    CHECK(sim->fighters().factionOf(who) == kPlayerFaction);
    CHECK(sim->raids().state().squads.empty());
    for (int i = 0; i < 4 * kSecondsPerHour && !sim->quests().find(id)->launched; ++i) {
        sim->step();
    }
    quest = sim->quests().find(id);
    CHECK(quest->launched);
    CHECK(std::any_of(sim->raids().state().squads.begin(), sim->raids().state().squads.end(), [&](const Squad& s) { return s.id == quest->squad; }));
    for (int i = 0; i < 30 * kSecondsPerHour && sim->quests().find(id)->state == QuestState::Active; ++i) {
        sim->step();
    }
    CHECK(sim->quests().find(id)->state != QuestState::Active);

    // Sent away, the trouble goes with them.
    auto other = newcomerSim(10);
    quest = newcomerCome(*other, "Newcomer_Hunted");
    NEWCOMER_REQUIRE(quest != nullptr);
    newcomerAnswer(*other, quest->id, "decline");
    newcomerRun(*other, 5.0f);
    CHECK(other->raids().state().squads.empty());
}

TEST_CASE("newcomers: a harpy finds a man, and a week later more of them ask") {
    auto sim = newcomerSim(11);
    entt::registry& reg = sim->things().registry();
    const Quest* quest = newcomerCome(*sim, "Newcomer_Mate");
    NEWCOMER_REQUIRE(quest != nullptr);
    const Entity harpy = quest->people.at(0);
    CHECK(reg.get<PawnLooks>(harpy).lineage == "Harpy");
    CHECK(reg.get<Colonist>(harpy).female);
    CHECK(reg.get<Colonist>(harpy).age >= 18);
    newcomerAnswer(*sim, quest->id, "accept");
    CHECK(sim->newcomers().seeking(harpy));
    Entity man = kNoEntity;
    for (const auto [e, person, social] : reg.view<const Colonist, const Social>().each()) {
        if (!person.female && sim->fighters().factionOf(e) == kPlayerFaction) {
            man = e;
        }
    }
    if (man == kNoEntity) {
        for (int i = 0; i < 20 && man == kNoEntity; ++i) {
            const Quest* more = newcomerCome(*sim, "Newcomer_Joins");
            NEWCOMER_REQUIRE(more != nullptr);
            const Entity who = more->people.at(0);
            const bool male = !reg.get<Colonist>(who).female;
            newcomerAnswer(*sim, more->id, male ? "accept" : "decline");
            man = male ? who : kNoEntity;
        }
        newcomerRun(*sim, 0.1f);
    }
    NEWCOMER_REQUIRE(man != kNoEntity && reg.all_of<Social>(man) && reg.all_of<Social>(harpy));
    reg.get<Social>(harpy).bonds.push_back(Bond{BondKind::Lover, man, sim->time().seconds});
    reg.get<Social>(man).bonds.push_back(Bond{BondKind::Lover, harpy, sim->time().seconds});
    newcomerRun(*sim, 0.1f);
    CHECK_FALSE(sim->newcomers().seeking(harpy));
    NEWCOMER_REQUIRE(sim->newcomers().state().seekers.size() == 1);
    CHECK(sim->newcomers().state().seekers[0].dueAt - sim->time().seconds > 6 * kSecondsPerDay);

    // Saved and loaded in the middle of it, it goes on the same.
    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult loaded = loadSim(bytes, newcomerDefs());
    INFO(loaded.error);
    NEWCOMER_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->newcomers().state().seekers.size() == 1);
    CHECK(loaded.sim->newcomers().state().told == sim->newcomers().state().told);
    CHECK(loaded.sim->newcomers().state().tales.size() == sim->newcomers().state().tales.size());

    sim->newcomers().state().seekers[0].dueAt = sim->time().seconds;  // not the whole week here
    sim->quests().tune({{"newcomers.chance", 0.0f}, {"events.hostileRate", 0.0f}, {"events.friendlyRate", 0.0f}});
    // A colony of two, so that the third day already has room for one more.
    std::vector<Entity> others;
    for (const auto [e, person] : reg.view<const Colonist>().each()) {
        if (e != man && e != harpy && sim->fighters().factionOf(e) == kPlayerFaction) {
            others.push_back(e);
        }
    }
    for (const Entity e : others) {
        sim->things().destroy(e);
    }
    CHECK(sim->newcomers().size() == 2);
    bool kin = false;
    sim->submit(SetNarratorCommand{"Orrin", ""});
    for (int64_t i = 0; i < 4 * kSecondsPerDay && !kin; ++i) {
        sim->step();
        for (const Quest& q : sim->quests().state().quests) {
            kin = kin || q.kind == "Newcomer_Kin";
        }
    }
    CHECK(kin);
}

TEST_CASE("newcomers: passing slavers sell up to three people, cheap") {
    auto sim = newcomerSim(12);
    const entt::registry& reg = sim->things().registry();
    uint32_t id = 0;
    std::string error;
    const bool came = sim->newcomers().come("Newcomer_Slavers", id, error);
    INFO(error);
    NEWCOMER_REQUIRE(came);
    CHECK(id == 0);  // nothing to answer
    NEWCOMER_REQUIRE(sim->trade().state().visits.size() == 1);
    const Visit& visit = sim->trade().state().visits[0];
    CHECK(visit.traderKind == "PassingSlaver");
    int slaves = 0;
    Entity negotiator = kNoEntity;
    for (const auto [e, person] : reg.view<const Colonist>().each()) {
        negotiator = sim->fighters().factionOf(e) == kPlayerFaction ? e : negotiator;
    }
    Visit dear = visit;
    dear.traderKind = "Slaver";
    for (const auto [e, visitor] : reg.view<const Visitor>().each()) {
        if (visitor.role != VisitorRole::Slave) {
            continue;
        }
        ++slaves;
        const int cheap = sim->trade().personPrice(e, true, visit, negotiator);
        CHECK(static_cast<float>(cheap) == doctest::Approx(0.45f * static_cast<float>(sim->trade().personPrice(e, true, dear, negotiator))).epsilon(0.03));
    }
    CHECK(slaves >= 1);
    CHECK(slaves <= 3);
}

TEST_CASE("newcomers: they don't use up the places for quests") {
    auto sim = newcomerSim(13);
    sim->quests().tune({{"offers.maxWaiting", 1.0f}, {"offers.maxActive", 1.0f}});
    NEWCOMER_REQUIRE(newcomerCome(*sim, "Newcomer_Joins") != nullptr);
    uint32_t id = 0;
    std::string error;
    CHECK(sim->quests().offer("WandererAsks", id, error));
}

TEST_CASE("newcomers: the same seed brings the same people") {
    uint64_t hashes[2] = {};
    for (uint64_t& hash : hashes) {
        auto sim = newcomerSim(14);
        NEWCOMER_REQUIRE(newcomerCome(*sim, "Newcomer_Joins") != nullptr);
        newcomerRun(*sim, 1.0f);
        hash = sim->stateHash();
    }
    CHECK(hashes[0] == hashes[1]);
}
