// The main story's fourth chapter, "somebody who knows the ship" (docs/design/story.md): the call, the nine people, the village
// that comes up on the world map, its chief and the head, and the rule for the story's things.
#include "ColonySim/Caravans.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define STRANGER_REQUIRE(...)                                   \
    do {                                                        \
        const bool strangerOk = static_cast<bool>(__VA_ARGS__); \
        CHECK(strangerOk);                                      \
        if (!strangerOk) {                                      \
            return;                                             \
        }                                                       \
    } while (0)

namespace {

constexpr const char* kStranger = "Story_Stranger";

std::shared_ptr<const DefDatabase> strangerDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A colony on a real world, with the wreck made of nothing: the chapter under way, its first step open.
struct StrangerGame {
    std::unique_ptr<Sim> sim;
    StorySiteState wreck;
    std::vector<Event> seen;

    explicit StrangerGame(uint64_t seed = 42, int generator = 0) {
        SimSettings settings;
        settings.seed = seed;
        settings.mapSize = 96;
        settings.flatMap = true;
        settings.scenario = "CrashLanded";
        settings.world.enabled = true;
        if (generator != 0) {
            settings.world.generator = generator;
        }
        sim = std::make_unique<Sim>(settings, strangerDefs());
        wreck.home = wreck.placed = true;
        wreck.tile = sim->world()->startTile();
        wreck.x = wreck.y = 12.0f;
        wreck.radius = 4.0f;
        sites(*sim);
        sim->quests().prepareStory();
        run(1);
        for (int i = 0; i < 3; ++i) {
            quest("advanceStory");
            run(1);
        }
        quest("givePersona", "ShipPersona");
        run(11);
    }
    void sites(Sim& to) {
        to.quests().setSites([](const StorySiteAsk&, std::string&) { return true; },
                             [this](const std::string& key, StorySiteState& out) {
                                 out = wreck;
                                 return key == "story.long_mercy";
                             });
    }
    void run(int seconds) {
        for (int i = 0; i < seconds; ++i) {
            sim->step();
            seen.insert(seen.end(), sim->events().begin(), sim->events().end());
        }
    }
    void quest(const char* action, const char* kind = "", uint32_t id = 0) {
        QuestCommand c;
        c.action = action;
        c.kind = kind;
        c.quest = id;
        sim->submit(c);
        run(1);
    }
    void travel(int tile) {
        GodModeCommand c;
        c.action = GodModeAction::Travel;
        c.recipe = std::to_string(tile);
        sim->submit(c);
        run(1);
    }
    Quest* chapter() {
        for (Quest& q : sim->quests().state().quests) {
            if (q.kind == kStranger) {
                return &q;
            }
        }
        return nullptr;
    }
    int step() {
        const Quest* q = chapter();
        return q == nullptr ? -1 : static_cast<int>(std::count(q->stepsDone.begin(), q->stepsDone.end(), static_cast<uint8_t>(1)));
    }
    void hoursPass(int hours) {
        chapter()->stepAt -= hours * static_cast<int64_t>(kSecondsPerHour);
        run(11);
    }
    int saw(EventType type) const {
        return static_cast<int>(std::count_if(seen.begin(), seen.end(), [&](const Event& e) { return e.type == type; }));
    }
    bool log(const char* name) const {
        const auto& logs = sim->quests().state().logs;
        return std::any_of(logs.begin(), logs.end(), [&](const FoundLog& l) { return l.name == name; });
    }
    int people() const {
        int n = 0;
        for (const auto [pawn, person] : sim->things().registry().view<const Colonist>().each()) {
            (void)pawn;
            (void)person;
            ++n;
        }
        return n;
    }
    void join() {
        const Entity pawn = sim->things().spawn("Human", CellPos{30 + people(), 30, 0});
        (void)sim->things().registry().get_or_emplace<Colonist>(pawn);
    }
    // Straight to the village: it is asked for at the next look.
    void toVillage() {
        for (int i = 0; i < 4; ++i) {
            quest("advanceStep");
        }
        run(11);
    }
    int settled() const {
        int n = 0;
        for (const WorldSettlement& s : sim->world()->settlements()) {
            n += s.faction == "LowWater" ? 1 : 0;
        }
        return n;
    }
};

Entity strangerChief(const Sim& map) {
    for (const auto [pawn, chief] : map.things().registry().view<const StoryChief>().each()) {
        (void)chief;
        return pawn;
    }
    return kNoEntity;
}

Entity strangerHer(const Sim& map) {
    for (const auto [pawn, person] : map.things().registry().view<const Colonist>().each()) {
        if (person.protagonist) {
            return pawn;
        }
    }
    return kNoEntity;
}

}  // namespace

TEST_CASE("stranger: the machine's idea, the call, a long quiet, and a voice that wants nine people first") {
    StrangerGame game;
    STRANGER_REQUIRE(game.chapter() != nullptr);
    CHECK(game.sim->quests().storyQuest()->kind == kStranger);
    CHECK(game.step() == 0);
    // Nobody has thought of the radio yet, so it does nothing for her.
    game.wreck.used = {"radio"};
    game.run(12);
    CHECK(game.step() == 0);
    game.quest("ask", "radio");
    game.run(11);
    CHECK(game.step() >= 1);
    game.run(11);
    CHECK(game.step() == 2);
    // "A while later": not at once, and not next week.
    game.hoursPass(7);
    CHECK(game.step() == 2);
    CHECK_FALSE(game.log("Call_Stranger_1"));
    game.hoursPass(13);
    CHECK(game.step() == 3);
    CHECK(game.log("Call_Stranger_1"));

    STRANGER_REQUIRE(game.people() < 9);
    while (game.people() < 8) {
        game.join();
    }
    game.hoursPass(4);
    CHECK(game.step() == 3);
    CHECK(game.sim->quests().storySteps(*game.chapter()).back().have == 8);
    CHECK(game.sim->quests().storySteps(*game.chapter()).back().need == 9);
    CHECK(game.settled() == 0);
    CHECK(game.sim->quests().village(kStranger) == nullptr);
    game.join();
    game.run(11);
    CHECK(game.step() == 4);
    CHECK(game.log("Call_Stranger_2"));
    // One fewer afterwards changes nothing: the mission is given.
    game.run(11);
    const StoryVillage* village = game.sim->quests().village(kStranger);
    STRANGER_REQUIRE(village != nullptr && village->tile >= 0);
    game.sim->things().destroy(strangerHer(*game.sim) == kNoEntity ? kNoEntity : [&] {
        for (const auto [pawn, person] : game.sim->things().registry().view<const Colonist>().each()) {
            if (!person.protagonist) {
                return pawn;
            }
        }
        return Entity{kNoEntity};
    }());
    game.run(11);
    CHECK(game.step() == 4);
    CHECK(game.settled() == 1);
}

TEST_CASE("stranger: a colony that has nine already still waits for the voice to call back") {
    StrangerGame game;
    while (game.people() < 10) {
        game.join();
    }
    for (int i = 0; i < 3; ++i) {
        game.quest("advanceStep");
    }
    game.run(30);
    CHECK(game.step() == 3);
    game.hoursPass(3);
    CHECK(game.step() == 4);
}

TEST_CASE("stranger: the village comes up near home, on any world, and is there again after loading") {
    for (const uint64_t seed : {uint64_t{42}, uint64_t{7}, uint64_t{1234}, uint64_t{5}}) {
        CAPTURE(seed);
        StrangerGame game(seed);
        const size_t before = game.sim->world()->settlements().size();
        CHECK(game.settled() == 0);
        game.toVillage();
        STRANGER_REQUIRE(game.settled() == 1);
        CHECK(game.sim->world()->settlements().size() == before + 1);
        const StoryVillage village = *game.sim->quests().village(kStranger);
        CHECK(village.name == "Bask");
        CHECK(game.sim->world()->canVisit(village.tile));
        const std::vector<int> way = game.sim->caravans().findPath(game.sim->world()->startTile(), village.tile, 0);
        CHECK(!way.empty());
        CHECK(way.size() <= 5);
        // Three days, and the panel points there.
        const Quest& chapter = *game.chapter();
        CHECK(chapter.deadline - game.sim->time().seconds > 71 * static_cast<int64_t>(kSecondsPerHour));
        CHECK(chapter.deadline - game.sim->time().seconds <= 72 * static_cast<int64_t>(kSecondsPerHour));
        Snapshot snapshot;
        game.sim->writeSnapshot(snapshot);
        const auto view = std::find_if(snapshot.quests.begin(), snapshot.quests.end(), [](const QuestView& q) { return q.chapter == 4; });
        STRANGER_REQUIRE(view != snapshot.quests.end());
        CHECK(view->siteName == "Bask");

        const SaveLoadResult loaded = loadSim(saveSim(*game.sim), strangerDefs());
        INFO(loaded.error);
        STRANGER_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == game.sim->stateHash());
        const auto& settlements = loaded.sim->world()->settlements();
        CHECK(std::any_of(settlements.begin(), settlements.end(), [&](const WorldSettlement& s) { return s.tile == village.tile && s.name == "Bask"; }));
    }
}

TEST_CASE("stranger: on our own world the village stands on the tile kept for it") {
    StrangerGame game(42, World::kHomeGenerator);
    game.toVillage();
    const StoryVillage* village = game.sim->quests().village(kStranger);
    STRANGER_REQUIRE(village != nullptr);
    CHECK(village->tile == game.sim->world()->index(76, 30));  // `village.prefer`
}

TEST_CASE("stranger: into the village, the chief falls, the head is taken, the call is answered") {
    StrangerGame game;
    game.toVillage();
    STRANGER_REQUIRE(game.step() == 4);
    const int tile = game.sim->quests().village(kStranger)->tile;
    game.travel(tile);
    Sim* there = game.sim->otherMap(tile);
    STRANGER_REQUIRE(there != nullptr);
    game.run(12);
    CHECK(game.step() == 5);
    CHECK(game.chapter()->deadline == 0);
    CHECK(game.chapter()->launchAt == 0);
    // Tribal lizard-kin, grown up, with one who leads them.
    const Entity chief = strangerChief(*there);
    STRANGER_REQUIRE(chief != kNoEntity);
    CHECK(there->things().registry().get<Colonist>(chief).nickName == "Longnoon");
    int villagers = 0;
    for (const auto [pawn, person] : there->things().registry().view<const Colonist>().each()) {
        if (there->fighters().factionOf(pawn) == kPlayerFaction) {
            continue;
        }
        ++villagers;
        const PawnLooks* looks = there->looksOf(pawn);
        STRANGER_REQUIRE(looks != nullptr);
        CHECK(looks->lineage == "LizardKin");
        CHECK(person.age >= 18);
    }
    CHECK(villagers >= 6);

    // The save knows who they are.
    {
        const SaveLoadResult loaded = loadSim(saveSim(*game.sim), strangerDefs());
        INFO(loaded.error);
        STRANGER_REQUIRE(loaded.sim != nullptr && loaded.sim->otherMap(tile) != nullptr);
        CHECK(loaded.sim->stateHash() == game.sim->stateHash());
        CHECK(strangerChief(*loaded.sim->otherMap(tile)) != kNoEntity);
    }

    Snapshot snapshot;
    CHECK(there->health().kill(chief, DeathCause::BloodLoss));
    game.run(12);
    CHECK(game.step() == 6);
    CHECK_FALSE(game.sim->quests().hasItem("LongnoonHead"));
    there->writeSnapshot(snapshot);
    const auto body = std::find_if(snapshot.things.begin(), snapshot.things.end(), [&](const ThingView& t) { return t.id == chief; });
    STRANGER_REQUIRE(body != snapshot.things.end());
    CHECK(body->questBody);

    // She walks up and takes it.
    std::vector<Entity> rest;
    for (const auto [pawn, person] : there->things().registry().view<const Colonist>().each()) {
        (void)person;
        if (pawn != chief && there->fighters().factionOf(pawn) != kPlayerFaction) {
            rest.push_back(pawn);
        }
    }
    for (const Entity pawn : rest) {
        there->things().destroy(pawn);
    }
    const Entity her = strangerHer(*there);
    STRANGER_REQUIRE(her != kNoEntity);
    const Position lies = there->things().registry().get<Position>(chief);
    there->things().registry().patch<Position>(her, [&](Position& p) {
        p.x = lies.x + 0.6f;
        p.y = lies.y;
        p.level = lies.level;
    });
    there->submit(ControlPawnCommand{her});
    game.run(1);
    there->submit(HandsOnCommand{her, HandsOnMode::Work, chief, cellOf(lies)});
    game.run(12);
    CHECK(game.sim->quests().hasItem("LongnoonHead"));
    CHECK(there->things().registry().get<StoryChief>(chief).headTaken);
    CHECK(game.step() == 7);
    CHECK(game.log("Call_Stranger_3"));

    // The call waits as long as she likes; then the scene plays, once.
    std::string label;
    CHECK(game.sim->quests().sceneOf(*game.chapter(), label) == "TheChip");
    CHECK(label == "Answer the call");
    CHECK(game.saw(EventType::StoryScene) == 0);
    const size_t before = game.seen.size();
    game.quest("scene", "", game.chapter()->id);
    int played = 0;
    for (size_t i = before; i < game.seen.size(); ++i) {
        const Event& e = game.seen[i];
        played += e.type == EventType::StoryScene && e.message == "TheChip" && e.thing == her ? 1 : 0;
    }
    CHECK(played == 1);
    game.run(12);
    CHECK(game.sim->quests().storyDone(kStranger));
    CHECK(game.sim->quests().hasItem("LongnoonChip"));
    CHECK_FALSE(game.sim->quests().hasItem("LongnoonHead"));
    CHECK(game.log("Call_Stranger_4"));
    CHECK(game.sim->quests().storyQuest()->kind == "Story_ColdDeck");
    const int failed = game.saw(EventType::CommandFailed);
    game.quest("scene", "", game.chapter()->id);  // too late
    CHECK(game.saw(EventType::CommandFailed) == failed + 1);
    game.sim->writeSnapshot(snapshot);
    CHECK(snapshot.questItems.size() == 1);
}

TEST_CASE("stranger: three days gone, the village comes to the colony with its chief, and the head can be won there") {
    StrangerGame game;
    game.toVillage();
    STRANGER_REQUIRE(game.step() == 4);
    game.chapter()->launchAt = game.sim->time().seconds + 5;
    game.run(40);
    CHECK(game.chapter()->launched);
    CHECK(game.step() == 5);
    const Entity chief = strangerChief(*game.sim);
    STRANGER_REQUIRE(chief != kNoEntity);
    int raiders = 0;
    int chiefs = 0;
    for (const Squad& squad : game.sim->raids().state().squads) {
        if (squad.id == game.chapter()->squad) {
            raiders = static_cast<int>(squad.members.size());
            chiefs = static_cast<int>(std::count(squad.members.begin(), squad.members.end(), chief));
        }
    }
    CHECK(raiders >= 4);
    CHECK(chiefs == 1);
    // There is one Longnoon: not another at home while this one is here.
    CHECK_FALSE(game.sim->quests().village(kStranger)->chiefDead);
    const int tile = game.sim->quests().village(kStranger)->tile;
    game.travel(tile);
    Sim* there = game.sim->otherMap(tile);
    STRANGER_REQUIRE(there != nullptr);
    game.run(12);
    CHECK(strangerChief(*there) == kNoEntity);
    CHECK(game.sim->health().kill(chief, DeathCause::BloodLoss));
    game.run(12);
    CHECK(game.step() == 6);
    // Nothing of the body is left: she has the head all the same.
    game.sim->things().destroy(chief);
    game.run(12);
    CHECK(game.step() == 7);
    CHECK(game.sim->quests().hasItem("LongnoonHead"));
}

TEST_CASE("stranger: a chief who gets away from the colony is back in the village") {
    StrangerGame game;
    game.toVillage();
    game.chapter()->launchAt = game.sim->time().seconds + 5;
    game.run(40);
    const Entity chief = strangerChief(*game.sim);
    STRANGER_REQUIRE(chief != kNoEntity);
    // They all leave.
    for (const Squad& squad : std::vector<Squad>(game.sim->raids().state().squads)) {
        for (const Entity pawn : squad.members) {
            game.sim->things().destroy(pawn);
        }
    }
    game.run(120);
    CHECK(game.step() == 5);
    CHECK(game.sim->quests().village(kStranger)->toldAway);
    CHECK_FALSE(game.sim->quests().village(kStranger)->chiefDead);
    const int tile = game.sim->quests().village(kStranger)->tile;
    game.travel(tile);
    game.run(12);
    const Sim* there = game.sim->otherMap(tile);
    STRANGER_REQUIRE(there != nullptr);
    CHECK(strangerChief(*there) != kNoEntity);
    CHECK(game.step() == 5);
}

TEST_CASE("stranger: the body is left behind in the village: the head is hers all the same") {
    StrangerGame game;
    game.toVillage();
    const int tile = game.sim->quests().village(kStranger)->tile;
    game.travel(tile);
    game.run(12);
    Sim* there = game.sim->otherMap(tile);
    STRANGER_REQUIRE(there != nullptr);
    const Entity chief = strangerChief(*there);
    STRANGER_REQUIRE(chief != kNoEntity);
    CHECK(there->health().kill(chief, DeathCause::BloodLoss));
    game.run(1);
    game.travel(game.sim->world()->startTile());
    game.run(24);
    CHECK(game.sim->quests().hasItem("LongnoonHead"));
    CHECK(game.step() == 7);
}

TEST_CASE("stranger: a thing of the story can't be lost: whoever had it, whatever happened to them") {
    StrangerGame game;
    game.sim->quests().giveItem("LongnoonHead");
    game.sim->quests().giveItem("LongnoonHead");
    game.sim->quests().giveItem("NoSuchThing");
    CHECK(game.sim->quests().state().items.size() == 1);
    const size_t before = [&] {
        size_t n = 0;
        for (const Entity e : game.sim->things().registry().view<const Colonist>()) {
            (void)e;
            ++n;
        }
        return n;
    }();
    CHECK(before > 0);
    const Entity her = strangerHer(*game.sim);
    STRANGER_REQUIRE(her != kNoEntity);
    CHECK(game.sim->health().kill(her, DeathCause::BloodLoss));
    game.run(60);
    CHECK(game.sim->quests().hasItem("LongnoonHead"));
    const SaveLoadResult loaded = loadSim(saveSim(*game.sim), strangerDefs());
    STRANGER_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->quests().hasItem("LongnoonHead"));
    // Every one in the data says what it is and what it looks like, and is no thing somebody could pick up or sell.
    int count = 0;
    for (const DefId id : strangerDefs()->idsOfKind("QuestItems")) {
        const Def& def = strangerDefs()->get(id);
        INFO(def.defName());
        ++count;
        CHECK_FALSE(def.text("label").empty());
        CHECK_FALSE(def.text("text").empty());
        CHECK(strangerDefs()->find("Things", def.defName()) == nullptr);
    }
    CHECK(count >= 2);
}

TEST_CASE("stranger: nothing written gives the voice a name, a side, or away whether it is a man or a woman") {
    // "He", "she" and the like in what the machine, the narrator or the voice says about somebody else is looked at by hand;
    // these are the words that may stand nowhere in this chapter's calls.
    for (const DefId id : strangerDefs()->idsOfKind("StoryLogs")) {
        const Def& def = strangerDefs()->get(id);
        if (def.defName().rfind("Call_Stranger_", 0) != 0) {
            continue;
        }
        INFO(def.defName());
        const std::string text = " " + def.text("text") + " ";
        for (const char* word : {" he ", " him ", " his ", " woman", " man ", " sir", " madam", "Vigil", "Concord"}) {
            CAPTURE(word);
            CHECK(text.find(word) == std::string::npos);
        }
        CHECK(def.text("kind") == "call");
    }
}
