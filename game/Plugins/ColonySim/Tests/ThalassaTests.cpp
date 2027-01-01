// The main story's seventh chapter, "the count of Thalassa" (docs/design/story.md "In the city"): the call, four ways past a queue of
// eleven months, the Count, and what the city does about somebody who brings company.
#include "ColonySim/CityGround.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Events.h"
#include "ColonySim/FastTravel.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/TalkSight.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define THALASSA_NEED(...)                                      \
    do {                                                        \
        const bool thalassaOk = static_cast<bool>(__VA_ARGS__); \
        CHECK(thalassaOk);                                      \
        if (!thalassaOk) {                                      \
            return;                                             \
        }                                                       \
    } while (0)

namespace {

constexpr const char* kSignature = "Story_Signature";

std::shared_ptr<const DefDatabase> thalassaDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct ThalassaGame {
    std::unique_ptr<Sim> sim;

    explicit ThalassaGame(int generator = World::kHomeGenerator) {
        SimSettings settings;
        settings.seed = 42;
        settings.mapSize = 64;
        settings.flatMap = true;
        settings.scenario = "Crashlanded";
        settings.world.enabled = true;
        settings.world.generator = generator;
        sim = std::make_unique<Sim>(settings, thalassaDefs());
        run(2);
        std::string error;
        begun = sim->quests().beginStory(kSignature, error);
        run(11);
    }
    bool begun = false;

    void run(int seconds) {
        for (int i = 0; i < seconds; ++i) {
            sim->step();
            for (const Event& e : sim->events()) {
                if (e.type == EventType::StoryScene) {
                    scenes.push_back(e.message);
                    // Each room has a place for the camera: nobody's face is hidden from it.
                    for (const char* const scene : {"palatine", "docks"}) {
                        if (const Sim* there = map(scene); there != nullptr && there->talkStaging().scene == e.message) {
                            CAPTURE(e.message);
                            CHECK(there->talkStaging().unsure == 0);
                        }
                    }
                }
            }
        }
    }
    std::vector<std::string> scenes;  // what was played, in turn
    bool played(const char* name) const { return std::find(scenes.begin(), scenes.end(), name) != scenes.end(); }
    void god(GodModeAction action, const std::string& text = "") {
        GodModeCommand c;
        c.action = action;
        c.recipe = text;
        sim->submit(c);
        run(1);
    }
    void quest(const char* action, const std::string& kind = "") {
        QuestCommand c;
        c.action = action;
        c.kind = kind;
        c.quest = chapter() != nullptr ? chapter()->id : 0;
        sim->submit(c);
        run(1);
    }
    Quest* chapter() {
        for (Quest& q : sim->quests().state().quests) {
            if (q.kind == kSignature) {
                return &q;
            }
        }
        return nullptr;
    }
    // The id of the step under way; "done" after the last.
    std::string step() {
        const Def* def = thalassaDefs()->find("Quests", kSignature);
        const Quest* q = chapter();
        if (q == nullptr || q->state != QuestState::Active) {
            return "done";
        }
        for (size_t i = 0; i < def->count("steps"); ++i) {
            if (i >= q->stepsDone.size() || q->stepsDone[i] == 0) {
                return def->text(("steps." + std::to_string(i) + ".id").c_str());
            }
        }
        return "done";
    }
    void hoursPass(int hours) {
        chapter()->stepAt -= hours * static_cast<int64_t>(kSecondsPerHour);
        run(11);
    }
    bool log(const char* name) const {
        const auto& logs = sim->quests().state().logs;
        return std::any_of(logs.begin(), logs.end(), [&](const FoundLog& l) { return l.name == name; });
    }
    int tile(const char* scene) const { return sim->storyCityTile(scene); }
    Sim* map(const char* scene) { return sim->otherMap(tile(scene)); }
    static Entity person(const Sim& map, const std::string& key) { return map.storyPerson(key); }
    static Entity her(const Sim& map) {
        for (const auto [pawn, who] : map.things().registry().view<const Colonist>().each()) {
            if (who.protagonist) {
                return pawn;
            }
        }
        return kNoEntity;
    }
    // Stands her before somebody, where there is ground for it, and out of their sight for a moment first if they aren't there yet.
    bool before(const char* scene, const char* key) {
        Sim* const there = map(scene);
        const Entity who = there != nullptr ? person(*there, key) : kNoEntity;
        const Entity she = there != nullptr ? her(*there) : kNoEntity;
        if (who == kNoEntity || she == kNoEntity) {
            return false;
        }
        entt::registry& reg = there->things().registry();
        const Position at = reg.get<Position>(who);
        float best = 1e9f;
        CellPos spot;
        for (int dy = -3; dy <= 3; ++dy) {
            for (int dx = -3; dx <= 3; ++dx) {
                const CellPos c{static_cast<int>(std::floor(at.x)) + dx, static_cast<int>(std::floor(at.y)) + dy, at.level};
                const float away = std::hypot(static_cast<float>(c.x) + 0.5f - at.x, static_cast<float>(c.y) + 0.5f - at.y);
                // Whoever comes in from the square has to be able to get to where she stands.
                if (away > 1.0f && away < best && away < kStoryTalkM && there->map().walkable(c) && there->mapRules().regions().canReach(there->city()->arrival, c)) {
                    best = away;
                    spot = c;
                }
            }
        }
        if (best > kStoryTalkM) {
            return false;
        }
        reg.get<Position>(she).x = static_cast<float>(spot.x) + 0.5f;
        reg.get<Position>(she).y = static_cast<float>(spot.y) + 0.5f;
        return true;
    }
    // Speaks to somebody the way the player does: F at them. False if it wasn't taken.
    bool speak(const char* scene, const char* key) {
        if (!before(scene, key)) {
            return false;
        }
        Sim* const there = map(scene);
        const Entity who = person(*there, key);
        const Entity she = her(*there);
        const HandsOnPlan plan = there->jobs().planHandsOn(she, who, CellPos{});
        INFO(plan.error);
        CHECK(plan.ok());
        HandsOnCommand c;
        c.pawn = she;
        c.thing = who;
        there->submit(c);
        run(12);
        return plan.ok();
    }
    void go(const char* scene) {
        god(GodModeAction::Travel, std::to_string(tile(scene)));
        run(16);
    }
    // To the counter of the petition hall, with the four ways before her.
    void toTheCounter() {
        god(GodModeAction::SafeOn);
        hoursPass(10);
        quest("advanceStep");
        run(11);
        go("palatine");
        run(16);
    }
};

// Somebody of the colony beside her, as if they had come along.
Entity thalassaFriend(Sim& map, Entity she) {
    const Position at = map.things().registry().get<Position>(she);
    for (int d = 1; d < 6; ++d) {
        const CellPos c{static_cast<int>(at.x) + d, static_cast<int>(at.y), at.level};
        if (map.map().walkable(c)) {
            const Entity made = map.things().spawn("Human", c);
            (void)map.things().registry().get_or_emplace<Colonist>(made);
            map.jobs().addWorker(made, {}, false);
            return made;
        }
    }
    return kNoEntity;
}

}  // namespace

TEST_CASE("thalassa: a night's rest, the call, and a registrar who has a queue of eleven months") {
    ThalassaGame game;
    THALASSA_NEED(game.begun);
    CHECK(game.step() == "wait");
    game.run(600);
    CHECK(game.step() == "wait");  // hours, not at once
    game.hoursPass(10);
    CHECK(game.step() == "call");
    CHECK_FALSE(game.log("Call_Stranger_5"));
    game.quest("advanceStep");
    game.run(11);
    CHECK(game.step() == "palace");
    CHECK(game.log("Call_Stranger_5"));
    THALASSA_NEED(game.tile("palatine") >= 0);
    CHECK(game.tile("docks") >= 0);
    CHECK(game.tile("docks") != game.tile("palatine"));
    game.god(GodModeAction::SafeOn);
    game.go("palatine");
    game.run(16);
    CHECK(game.step() == "clerk");
    Sim* const city = game.map("palatine");
    THALASSA_NEED(city != nullptr);
    CHECK(city->city()->cast.size() >= 4);
    for (const char* const key : {"hobday", "nan", "malpas", "count"}) {
        CAPTURE(key);
        const Entity who = ThalassaGame::person(*city, key);
        THALASSA_NEED(who != kNoEntity);
        CrowdPlace place;
        CHECK(city->storyPlace(key, place));
        CHECK(city->map().roof(place.cell) != Roof::None);  // each in the room made for them, not out on the square
        CHECK(cellOf(city->things().registry().get<Position>(who)) == place.cell);
        CHECK(game.before("palatine", key));
    }
    const Colonist& count = city->things().registry().get<Colonist>(ThalassaGame::person(*city, "count"));
    CHECK(count.female);
    CHECK(count.age == 61);
    CHECK(count.lastName == "Drummond");

    // Only who the step is about has anything to say, and F on them says so.
    THALASSA_NEED(game.before("palatine", "nan"));
    CHECK_FALSE(city->jobs().planHandsOn(ThalassaGame::her(*city), ThalassaGame::person(*city, "nan"), CellPos{}).ok());
    Snapshot shown;
    city->writeSnapshot(shown);
    int waits = 0;
    for (const ThingView& v : shown.things) {
        waits += v.storyWaits ? 1 : 0;
    }
    CHECK(waits == 1);
    CHECK(game.speak("palatine", "hobday"));
    CHECK(game.step() == "choose");
    CHECK(game.log("Thalassa_Clerk"));

    // The colony's snapshot has the question, and where it is asked.
    game.sim->writeSnapshot(shown);
    const auto view = std::find_if(shown.quests.begin(), shown.quests.end(), [](const QuestView& q) { return q.kind == kSignature; });
    THALASSA_NEED(view != shown.quests.end());
    CHECK(view->options.size() == 4);
    CHECK(view->asksHere);
    CHECK_FALSE(view->now.empty());
    CHECK(view->sitePlaced);
    CHECK(view->siteTile == game.tile("palatine"));
    CHECK_FALSE(view->siteHome);

    // Nobody can hurt them, and she can't answer from the other end of the hall.
    Entity she = ThalassaGame::her(*city);
    city->things().registry().get<Position>(she) = Position{static_cast<float>(city->city()->arrival.x) + 0.5f, static_cast<float>(city->city()->arrival.y) + 0.5f, 0};
    game.run(1);
    game.quest("choose", "seal");
    CHECK(game.step() == "choose");

    // A save in the middle of it, people and all.
    const SaveLoadResult loaded = loadSim(saveSim(*game.sim), thalassaDefs());
    INFO(loaded.error);
    THALASSA_NEED(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == game.sim->stateHash());
    const Sim* const again = loaded.sim->otherMap(game.tile("palatine"));
    THALASSA_NEED(again != nullptr);
    CHECK(ThalassaGame::person(*again, "count") != kNoEntity);
}

TEST_CASE("thalassa: every way past the queue leads to the Count, and she gives away what she knows") {
    for (const char* const way : {"wait", "bribe", "widow", "seal"}) {
        CAPTURE(way);
        ThalassaGame game;
        THALASSA_NEED(game.begun);
        std::vector<std::string> kept;  // what one can go back to
        game.sim->setSaveKeeper([&](const Sim&, const std::string& text) { kept.push_back(text); });
        game.toTheCounter();
        THALASSA_NEED(game.step() == "clerk");
        THALASSA_NEED(game.speak("palatine", "hobday"));
        THALASSA_NEED(game.step() == "choose");
        const std::string chosen = way;
        game.run(12);  // she thinks it over: the game is kept meanwhile
        if (chosen == "bribe") {
            const int had = game.sim->trade().silverOnMap();
            if (had >= 400) {  // spend it first: what one hasn't got can't be given
                std::string error;
                CHECK(game.sim->trade().paySilver(had - 399, error));
            }
            game.quest("choose", "bribe");
            CHECK(game.step() == "choose");
            const Entity more = game.sim->things().spawn("Silver", CellPos{20, 20, 0});
            game.sim->things().registry().get<StackCount>(more).count = 300;
            const int have = game.sim->trade().silverOnMap();
            game.quest("choose", "bribe");
            CHECK(game.sim->trade().silverOnMap() == have - 400);
        } else {
            game.quest("choose", way);
        }
        game.run(11);
        if (chosen == "wait") {
            CHECK(game.step() == "bench");
            game.hoursPass(12);
            CHECK(game.step() == "called");
            CHECK(game.speak("palatine", "hobday"));
            CHECK(game.log("Thalassa_Waited"));
        } else if (chosen == "widow") {
            CHECK(game.step() == "nan");
            CHECK(game.speak("palatine", "nan"));
            CHECK(game.step() == "docks");
            game.go("docks");
            game.run(16);
            CHECK(game.step() == "morgue");
            CHECK(game.speak("docks", "skeel"));
            CHECK(game.step() == "nanpaid");
            game.go("palatine");
            CHECK(game.speak("palatine", "nan"));
            CHECK(game.log("Thalassa_NanPaid"));
        }
        CHECK(game.step() == "search");
        // Only this way's own steps are in the list.
        const auto steps = game.sim->quests().storySteps(*game.chapter());
        CHECK(steps.size() < thalassaDefs()->find("Quests", kSignature)->count("steps"));
        CHECK(game.speak("palatine", "malpas"));
        CHECK(game.step() == "count");
        CHECK(game.speak("palatine", "count"));
        CHECK(game.step() == "answer");
        game.before("palatine", "count");
        game.quest("choose", "first");
        game.run(11);
        CHECK(game.log("Thalassa_First"));
        CHECK_FALSE(game.log("Thalassa_Truth"));
        CHECK(game.step() == "drink");
        CHECK(game.speak("palatine", "count"));
        CHECK(game.step() == "things");
        const auto& items = game.sim->quests().state().items;
        CHECK(std::any_of(items.begin(), items.end(), [](const auto& i) { return i.name == "TallySheet213"; }));
        CHECK(game.speak("palatine", "malpas"));
        CHECK(game.step() == "leave");
        for (const char* const key : {"hobday", "malpas", "count"}) {
            CAPTURE(key);
            const Sim& city = *game.map("palatine");
            CrowdPlace place;
            CHECK(city.storyPlace(key, place));
            CHECK(cellOf(city.things().registry().get<Position>(ThalassaGame::person(city, key))) == place.cell);
        }
        game.god(GodModeAction::Travel, std::to_string(game.sim->world()->startTile()));
        game.run(16);
        CHECK(game.step() == "done");
        CHECK(game.chapter()->state == QuestState::Completed);
        for (const char* const text : {"before you answer the registrar", "before you go in to the Count"}) {
            CAPTURE(text);
            CHECK(std::count(kept.begin(), kept.end(), std::string(text)) == 1);
        }
        // Every talk was a scene with the person themselves, and nobody left their place for it.
        for (const char* const scene : {"Thalassa_Clerk", "Thalassa_Search", "Thalassa_Count_1", "Thalassa_First", "Thalassa_Count_2", "Thalassa_Leaving"}) {
            CAPTURE(scene);
            CHECK(game.played(scene));
        }
        CHECK(game.played("Thalassa_Morgue") == (chosen == "widow"));
        CHECK(game.sim->trade().goodwill("Concord") == doctest::Approx(0.0f));
    }
}

TEST_CASE("thalassa: who comes with company is told, then shot at, and only the dead cost anything") {
    ThalassaGame game;
    THALASSA_NEED(game.begun);
    game.toTheCounter();
    Sim* const city = game.map("palatine");
    THALASSA_NEED(city != nullptr);
    const Entity she = ThalassaGame::her(*city);
    THALASSA_NEED(she != kNoEntity);
    game.run(200);
    CHECK_FALSE(game.log("Thalassa_Warning"));  // alone: nobody minds
    const Entity other = thalassaFriend(*city, she);
    THALASSA_NEED(other != kNoEntity);
    std::string error;
    CHECK((city->fighters().factionOf(other) == kPlayerFaction || city->fighters().setFaction(other, kPlayerFaction, error)));
    // The travel panel says it beforehand, of every point in the city: only to her who has somebody of her party with her.
    const auto warned = [&] {
        int points = 0;
        int words = 0;
        for (const TravelPoint& p : game.sim->fastTravel().points) {
            if (p.tile >= 0 && cityDistrictAt(*game.sim->world(), *thalassaDefs(), p.tile).any()) {
                ++points;
                words += game.sim->fastTravelWarning(p.id).empty() ? 0 : 1;
            }
        }
        CHECK(points > 0);
        return points > 0 && words == points;
    };
    CHECK_FALSE(warned());
    PartyCommand join;
    join.action = PartyAction::Join;
    join.pawns = {other};
    join.map = game.tile("palatine");
    game.sim->submit(join);
    game.run(31);
    CHECK(warned());
    CHECK(game.log("Thalassa_Warning"));
    CHECK_FALSE(city->trade().hostile("Concord"));
    game.run(600);
    CHECK_FALSE(city->trade().hostile("Concord"));  // time to send them out
    game.run(360);
    CHECK(game.log("Thalassa_Shooting"));
    CHECK(city->trade().hostile("Concord"));
    CHECK_FALSE(game.sim->trade().hostile("Concord"));  // on that map only
    CHECK(game.sim->trade().goodwill("Concord") == doctest::Approx(0.0f));

    // One of theirs dies: one point. Another: one more.
    int killed = 0;
    std::vector<Entity> theirs;
    for (const auto [e, v] : city->things().registry().view<const Visitor>().each()) {
        (void)v;
        if (city->trade().factionOf(e) == "Concord" && !city->things().registry().all_of<StoryPerson>(e) && !city->things().registry().get<Health>(e).dead) {
            theirs.push_back(e);
        }
    }
    std::sort(theirs.begin(), theirs.end());
    THALASSA_NEED(theirs.size() >= 2);
    for (size_t i = 0; i < 2; ++i) {
        for (int hits = 0; hits < 40 && !city->things().registry().get<Health>(theirs[i]).dead; ++hits) {
            city->submit(DamagePawnCommand{theirs[i], "Bullet", 60.0f, -1});
            game.run(1);
        }
        CHECK(city->things().registry().get<Health>(theirs[i]).dead);
        ++killed;
        CHECK(game.sim->trade().goodwill("Concord") == doctest::Approx(static_cast<float>(-killed)));
    }
    // The story's own people take no harm, and say nothing meanwhile.
    CHECK_FALSE(city->health().incapacitated(ThalassaGame::person(*city, "hobday")));

    // The company leaves: after a while it is over, and the registrar has a counter again.
    city->things().destroy(other);
    game.run(930);
    CHECK_FALSE(city->trade().hostile("Concord"));
    CHECK(game.log("Thalassa_Peace"));
    CHECK(game.speak("palatine", "hobday"));
    CHECK(game.step() == "choose");
}

TEST_CASE("thalassa: only the chapter minds company, and a world without the city has no such chapter") {
    {
        ThalassaGame game;
        THALASSA_NEED(game.begun);
        CHECK(game.sim->companyWarning(game.tile("palatine")) != "");
        CHECK(game.sim->companyWarning(game.sim->world()->startTile()).empty());
        // Told by the travel panel: the words aren't said again when she gets there.
        game.sim->companyTold();
        CHECK(game.sim->quests().note(*game.chapter(), "company") == "told");
        game.chapter()->state = QuestState::Completed;
        CHECK(game.sim->companyWarning(game.tile("palatine")).empty());
        // Nobody can go there by fast travel who hasn't been there.
        for (const TravelPoint& p : game.sim->fastTravel().points) {
            CHECK_FALSE(cityDistrictAt(*game.sim->world(), *thalassaDefs(), p.tile).any());
        }
    }
    SimSettings settings;
    settings.seed = 42;
    settings.mapSize = 64;
    settings.flatMap = true;
    settings.scenario = "Crashlanded";
    Sim bare(settings, thalassaDefs());
    bare.step();
    std::string error;
    CHECK(bare.quests().beginStory("Story_OpenEye", error));
    QuestCommand over;
    over.action = "advanceStory";
    bare.submit(over);
    for (int i = 0; i < 40; ++i) {
        bare.step();
    }
    const auto& quests = bare.quests().state().quests;
    CHECK(std::none_of(quests.begin(), quests.end(), [](const Quest& q) { return q.kind == kSignature; }));
}

TEST_CASE("thalassa: a chapter that isn't finished never begins by itself") {
    SimSettings settings;
    settings.seed = 42;
    settings.mapSize = 64;
    settings.flatMap = true;
    settings.scenario = "Crashlanded";
    settings.world.enabled = true;
    settings.world.generator = World::kHomeGenerator;
    Sim sim(settings, thalassaDefs());
    sim.step();
    std::string error;
    CHECK(sim.quests().beginStory("Story_OpenEye", error));
    QuestCommand over;
    over.action = "advanceStory";
    sim.submit(over);
    for (int i = 0; i < 40; ++i) {
        sim.step();
    }
    CHECK(sim.quests().storyDone("Story_OpenEye"));
    const auto& quests = sim.quests().state().quests;
    const bool begun = std::any_of(quests.begin(), quests.end(), [](const Quest& q) { return q.kind == kSignature; });
    CHECK(begun != thalassaDefs()->find("Quests", kSignature)->flag("held"));
}
