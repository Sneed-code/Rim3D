// The main story (docs/design/story.md): chapters, steps, places, logs, what follows, saves.
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace colony;

#define STORY_REQUIRE(...)     \
    do {                       \
        CHECK((__VA_ARGS__));  \
        if (!(__VA_ARGS__)) {  \
            return;            \
        }                      \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> storyDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> storySim(uint64_t seed = 11) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 128;
    settings.flatMap = true;
    settings.scenario = "CrashLanded";
    return std::make_unique<Sim>(settings, storyDefs());
}

// Places made of nothing: the tests say what happened there.
struct StoryPlaces {
    std::map<std::string, StorySiteState> made;
    std::map<std::string, StorySiteAsk> asked;
    int refuse = 0;  // how many asks to turn down first
    void attach(Sim& sim) {
        sim.quests().setSites(
            [this](const StorySiteAsk& ask, std::string& error) {
                if (refuse > 0) {
                    --refuse;
                    error = "no room";
                    return false;
                }
                asked[ask.key] = ask;
                StorySiteState site;
                site.home = ask.home;
                site.tile = ask.home ? 100 : 104;
                site.placed = ask.home;
                site.x = 40.0f;
                site.y = 50.0f;
                site.radius = 20.0f;
                for (const StorySiteAsk::Use& use : ask.uses) {
                    site.uses.push_back(use.id);
                }
                made.emplace(ask.key, site);
                return true;
            },
            [this](const std::string& key, StorySiteState& out) {
                const auto it = made.find(key);
                if (it == made.end()) {
                    return false;
                }
                out = it->second;
                return true;
            });
    }
};

void storyRun(Sim& sim, int seconds, std::vector<Event>* seen = nullptr) {
    for (int i = 0; i < seconds; ++i) {  // a step is a game second
        sim.step();
        if (seen != nullptr) {
            seen->insert(seen->end(), sim.events().begin(), sim.events().end());
        }
    }
}

int storySaw(const std::vector<Event>& seen, EventType type) {
    return static_cast<int>(std::count_if(seen.begin(), seen.end(), [&](const Event& e) { return e.type == type; }));
}

bool storyHasLog(const Sim& sim, const char* name) {
    const auto& logs = sim.quests().state().logs;
    return std::any_of(logs.begin(), logs.end(), [&](const FoundLog& log) { return log.name == name; });
}

Entity storyMainCharacter(const Sim& sim) {
    for (const auto [pawn, colonist] : sim.things().registry().view<const Colonist>().each()) {
        if (colonist.protagonist) {
            return pawn;
        }
    }
    return kNoEntity;
}

bool storyAdvance(Sim& sim) {
    std::string error;
    return sim.quests().advanceStory(error);
}

}  // namespace

TEST_CASE("story: the first chapter begins by itself, and only where the scenario has a story") {
    auto sim = storySim();
    STORY_REQUIRE(sim->setupErrors().empty());
    std::vector<Event> seen;
    storyRun(*sim, 2, &seen);
    const Quest* chapter = sim->quests().storyQuest();
    STORY_REQUIRE(chapter != nullptr);
    CHECK(chapter->kind == "Story_PlaceToStand");
    CHECK(storySaw(seen, EventType::Letter) >= 1);
    CHECK(storyHasLog(*sim, "Primer_ColdPrimer"));
    CHECK(sim->quests().storySteps(*chapter).size() == 3);  // any order: all three show
    // The story is never offered and takes no room from the everyday quests.
    const std::vector<std::string> offers = sim->quests().available();
    CHECK(std::none_of(offers.begin(), offers.end(), [](const std::string& kind) { return kind.rfind("Story_", 0) == 0; }));
    CHECK_FALSE(sim->quests().storyDone("Story_PlaceToStand"));

    SimSettings settings;
    settings.mapSize = 128;
    settings.flatMap = true;
    settings.scenario = "Crashlanded";
    Sim plain(settings, storyDefs());
    storyRun(plain, 2);
    CHECK(plain.quests().storyQuest() == nullptr);
    CHECK(plain.quests().state().quests.empty());
}

TEST_CASE("story: a colony is counted: beds in bedrooms, storage under a roof, food growing") {
    auto sim = storySim();
    storyRun(*sim, 1);
    const Quest* chapter = sim->quests().storyQuest();
    STORY_REQUIRE(chapter != nullptr);
    CHECK(chapter->effort == 1);
    CHECK(sim->quests().xpOf(*chapter) == 5);
    Things& things = sim->things();
    const auto steps = [&] { return sim->quests().storySteps(*chapter); };
    CHECK(steps()[0].need == sim->raids().colonistCount());
    CHECK(steps()[1].need == 20);
    CHECK(steps()[2].need == 100);
    // A double bed outdoors is no bedroom.
    const Entity twin = things.spawn("DoubleBed", CellPos{30, 30, 0});
    STORY_REQUIRE(twin != kNoEntity);
    CreateStockpileCommand pile;
    pile.area = CellRect{44, 44, 6, 4, 0};
    sim->submit(pile);
    const auto again = [&] {
        storyRun(*sim, 11);  // counted every ten game seconds
        chapter = sim->quests().storyQuest();
        return chapter != nullptr;
    };
    STORY_REQUIRE(again());
    CHECK(steps()[0].have == 0);
    CHECK(steps()[1].have == 0);
    // Walls all round both, and a roof.
    const auto wallIn = [&](int x0, int y0, int x1, int y1) {
        for (int x = x0; x <= x1; ++x) {
            CHECK(things.spawn("Wall", CellPos{x, y0, 0}) != kNoEntity);
            CHECK(things.spawn("Wall", CellPos{x, y1, 0}) != kNoEntity);
        }
        for (int y = y0 + 1; y < y1; ++y) {
            CHECK(things.spawn("Wall", CellPos{x0, y, 0}) != kNoEntity);
            CHECK(things.spawn("Wall", CellPos{x1, y, 0}) != kNoEntity);
        }
    };
    wallIn(28, 28, 34, 35);
    wallIn(43, 43, 50, 48);
    sim->rooms().setInstantRoofs(true);  // in play, people build it
    sim->rooms().update();
    STORY_REQUIRE(again());
    CHECK(steps()[0].have == 2);  // two sleep in it
    CHECK_FALSE(steps()[0].done);
    CHECK(steps()[1].have == 20);
    CHECK(steps()[1].done);
    // Somebody else's bed doesn't count.
    things.registry().emplace_or_replace<Unowned>(twin);
    STORY_REQUIRE(again());
    CHECK(steps()[0].have == 0);
    CHECK(steps()[2].have == 0);
}

TEST_CASE("story: from the base to the wreck, its logs, the scouts and the next chapter") {
    auto sim = storySim();
    StoryPlaces places;
    places.attach(*sim);
    sim->quests().prepareStory();
    // The wreck is there from the first day; the far half is not asked for before its chapter.
    STORY_REQUIRE(places.asked.count("story.long_mercy") == 1);
    CHECK(places.asked.count("story.cold_deck") == 0);
    CHECK(places.asked["story.long_mercy"].home);
    const auto& clues = places.asked["story.long_mercy"].clues;
    CHECK(std::count_if(clues.begin(), clues.end(), [](const StorySiteAsk::Clue& c) { return !c.extra; }) == 3);
    CHECK(std::count_if(clues.begin(), clues.end(), [](const StorySiteAsk::Clue& c) { return c.extra; }) == 12);
    STORY_REQUIRE(places.asked["story.long_mercy"].uses.size() == 1);
    CHECK(places.asked["story.long_mercy"].uses[0].thing == "ShipCore");
    CHECK_FALSE(places.asked["story.long_mercy"].clues[0].text.empty());
    std::vector<Event> seen;
    storyRun(*sim, 1, &seen);
    STORY_REQUIRE(storyAdvance(*sim));
    storyRun(*sim, 2, &seen);
    CHECK(sim->quests().storyDone("Story_PlaceToStand"));
    const Entity her = storyMainCharacter(*sim);
    STORY_REQUIRE(her != kNoEntity);
    STORY_REQUIRE(sim->talents().state(her) != nullptr);
    CHECK(sim->talents().state(her)->xp == 5);  // a quick quest (docs/design/difficulty.md)

    const Quest* chapter = sim->quests().storyQuest();
    STORY_REQUIRE(chapter != nullptr);
    CHECK(chapter->kind == "Story_LongMercy");
    CHECK(sim->quests().storySteps(*chapter).size() == 1);  // in order: only the walk shows
    Snapshot snapshot;
    sim->writeSnapshot(snapshot);
    const auto view = std::find_if(snapshot.quests.begin(), snapshot.quests.end(), [](const QuestView& q) { return q.chapter == 2; });
    STORY_REQUIRE(view != snapshot.quests.end());
    CHECK(view->siteHome);
    CHECK(view->siteX == doctest::Approx(40.0f));
    CHECK(view->siteName == "wreck of the Long Mercy");
    CHECK(snapshot.storyLogs.size() == 4);
    STORY_REQUIRE(!snapshot.talents.empty());
    CHECK(snapshot.talents[0].storyLocked.size() == 4);
    STORY_REQUIRE(snapshot.storyPlaces.size() == 1);
    CHECK(snapshot.storyPlaces[0].home);

    StorySiteState& wreck = places.made["story.long_mercy"];
    wreck.entered = true;
    wreck.cluesRead = {"Log_LongMercy_Manifest"};
    storyRun(*sim, 12, &seen);
    chapter = sim->quests().storyQuest();
    CHECK(sim->quests().storySteps(*chapter).size() == 2);
    CHECK(sim->quests().storySteps(*chapter)[1].have == 1);
    CHECK(storyHasLog(*sim, "Log_LongMercy_Manifest"));
    CHECK_FALSE(storyHasLog(*sim, "Log_LongMercy_Beacon"));
    wreck.cluesRead = {"Log_LongMercy_Manifest", "Log_LongMercy_Captain", "Log_LongMercy_Beacon"};
    storyRun(*sim, 12, &seen);
    CHECK(sim->quests().storyDone("Story_LongMercy"));
    CHECK(storySaw(seen, EventType::StoryLogFound) == 3 + 4);
    // Two talents wait for this chapter, two more for a later one (docs/design/talents.md "Story talents").
    sim->writeSnapshot(snapshot);
    STORY_REQUIRE(!snapshot.talents.empty());
    CHECK(snapshot.talents[0].storyLocked.size() == 2);

    // The voice in the wreck: until its chapter is done no talent can be learned; then there is a point, at level 1.
    chapter = sim->quests().storyQuest();
    STORY_REQUIRE(chapter != nullptr);
    CHECK(chapter->kind == "Story_ShipCore");
    CHECK(snapshot.talents[0].shut);
    CHECK(snapshot.talents[0].pointsFree == 0);
    std::string why;
    CHECK_FALSE(sim->talents().spend(her, "SteadyAim", why));
    CHECK(why == sim->talents().rules().lockedText);
    storyRun(*sim, 12, &seen);
    CHECK(sim->quests().storyQuest()->kind == "Story_ShipCore");
    wreck.cluesRead.push_back("Pad_LongMercy_Galley");  // a pad goes into the log book and moves nothing on
    wreck.used = {"core"};
    storyRun(*sim, 12, &seen);
    CHECK(storyHasLog(*sim, "Pad_LongMercy_Galley"));
    CHECK(storyHasLog(*sim, "Log_ShipCore"));
    CHECK(storySaw(seen, EventType::TalentPoint) == 1);
    sim->writeSnapshot(snapshot);
    CHECK_FALSE(snapshot.talents[0].shut);
    CHECK(snapshot.talents[0].level == 1);
    CHECK(snapshot.talents[0].pointsFree == 1);
    CHECK(sim->talents().spend(her, "SteadyAim", why));
    CHECK(sim->talents().pointsFree(her) == 0);
    {
        const SaveLoadResult kept = loadSim(saveSim(*sim), storyDefs());
        INFO(kept.error);
        STORY_REQUIRE(kept.sim != nullptr);
        CHECK(kept.sim->stateHash() == sim->stateHash());
        CHECK(kept.sim->talents().pointsFree(storyMainCharacter(*kept.sim)) == 0);
        CHECK_FALSE(kept.sim->talents().shut());
    }

    // What the beacon set off: the Vigil's scouts are on their way, and the next chapter points off the map.
    const auto& quests = sim->quests().state().quests;
    const auto scouts = std::find_if(quests.begin(), quests.end(), [](const Quest& q) { return q.kind == "Story_VigilScouts"; });
    STORY_REQUIRE(scouts != quests.end());
    CHECK(scouts->state == QuestState::Active);
    CHECK(scouts->faction == "Vigil");
    CHECK(scouts->points >= 90.0f);
    CHECK(sim->talents().state(her)->xp == 20);
    CHECK(scouts->launchAt >= sim->time().seconds + 47 * kSecondsPerHour);
    chapter = sim->quests().storyQuest();
    STORY_REQUIRE(chapter != nullptr);
    CHECK(chapter->kind == "Story_Stranger");  // StrangerTests.cpp
    STORY_REQUIRE(storyAdvance(*sim));
    storyRun(*sim, 2);
    chapter = sim->quests().storyQuest();
    STORY_REQUIRE(chapter != nullptr);
    CHECK(chapter->kind == "Story_ColdDeck");
    STORY_REQUIRE(places.asked.count("story.cold_deck") == 1);
    CHECK_FALSE(places.asked["story.cold_deck"].home);
    CHECK(places.asked["story.cold_deck"].threatPoints == doctest::Approx(sim->quests().questPointsFor(3)).epsilon(0.05));
    // An everyday quest can still be taken with the story and its scouts under way.
    uint32_t id = 0;
    std::string error;
    CHECK(sim->quests().offer("SupplyCache", id, error));
    CHECK(sim->quests().accept(id, error));
}

TEST_CASE("story: one thing at a time: a quest at its place holds events, Start now commits, an attack comes first") {
    auto sim = storySim();
    StoryPlaces places;
    places.attach(*sim);
    sim->quests().prepareStory();
    storyRun(*sim, 1);
    STORY_REQUIRE(storyAdvance(*sim));
    storyRun(*sim, 2);
    StorySiteState& wreck = places.made["story.long_mercy"];
    wreck.x = wreck.y = 12.0f;  // well away from the camp
    wreck.radius = 4.0f;
    for (Quest& q : sim->quests().state().quests) {
        q.startedAt = q.seenAt = 0;
    }
    storyRun(*sim, 61);
    const Quest* chapter = sim->quests().storyQuest();
    STORY_REQUIRE(chapter != nullptr);
    const uint32_t id = chapter->id;
    CHECK(chapter->startedAt == 0);  // accepted, but nobody is there yet
    CHECK_FALSE(sim->eventsHeld());
    Snapshot snap;
    const auto view = [&]() -> const QuestView& {
        sim->writeSnapshot(snap);
        return *std::find_if(snap.quests.begin(), snap.quests.end(), [&](const QuestView& q) { return q.id == id; });
    };
    CHECK(view().canStart);
    CHECK_FALSE(view().started);

    // Somebody walks up: it is under way, until an hour after they left.
    const Entity her = storyMainCharacter(*sim);
    Position& pos = sim->things().registry().get<Position>(her);
    const Position before = pos;
    pos.x = 12.0f;
    pos.y = 28.0f;
    sim->stepQuestPlaces();
    std::string why;
    CHECK(sim->eventsHeld(&why));
    CHECK(why == "a quest is under way");
    CHECK(sim->homeBusy());
    CHECK(view().started);
    sim->things().registry().get<Position>(her) = before;
    storyRun(*sim, static_cast<int>(kSecondsPerHour) + 60);
    CHECK_FALSE(sim->eventsHeld());

    // While enemies are here nothing begins, and the button says why.
    std::string error;
    STORY_REQUIRE(sim->raids().startRaid("Pirate", 60.0f, -1, error));
    CHECK(sim->homeAttacked());
    CHECK(sim->eventsHeld(&why));
    CHECK(why == "enemies are at the colony");
    CHECK_FALSE(view().canStart);
    CHECK_FALSE(view().startWhy.empty());
    CHECK_FALSE(sim->startQuest(id, error));
    std::vector<Entity> raiders;
    for (const auto [e, raider] : sim->things().registry().view<const Raider>().each()) {
        (void)raider;
        raiders.push_back(e);
    }
    for (const Entity e : raiders) {
        sim->submit(DestroyThingCommand{e});
    }
    storyRun(*sim, 120);
    CHECK_FALSE(sim->homeAttacked());

    // "Start now" commits, wherever they are, and saves; but not for ever.
    sim->submit(QuestCommand{"start", id, ""});
    storyRun(*sim, 1);
    CHECK(sim->eventsHeld());
    CHECK(view().started);
    CHECK_FALSE(view().canStart);
    const SaveLoadResult loaded = loadSim(saveSim(*sim), storyDefs());
    STORY_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->quests().find(id)->committed);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    for (Quest& q : sim->quests().state().quests) {
        if (q.id == id) {
            q.startedAt -= 36 * kSecondsPerHour;
        }
    }
    CHECK_FALSE(sim->eventsHeld());
}

TEST_CASE("story: what was read before its chapter still counts, and a refused place is asked for again") {
    auto sim = storySim();
    StoryPlaces places;
    places.refuse = 2;
    places.attach(*sim);
    storyRun(*sim, 1);
    STORY_REQUIRE(storyAdvance(*sim));
    storyRun(*sim, 2);
    CHECK(sim->quests().storyQuest()->kind == "Story_LongMercy");
    CHECK(places.made.empty());
    storyRun(*sim, static_cast<int>(2 * kSecondsPerHour) + 5);
    STORY_REQUIRE(places.made.count("story.long_mercy") == 1);
    StorySiteState& wreck = places.made["story.long_mercy"];
    wreck.cluesRead = {"Log_LongMercy_Beacon", "Log_LongMercy_Captain", "Log_LongMercy_Manifest"};
    storyRun(*sim, 25);
    CHECK(sim->quests().storyDone("Story_LongMercy"));
}

TEST_CASE("story: the real wreck lies on the home map, is read on foot, and the far half on the world") {
    for (const uint64_t seed : {uint64_t{42}, uint64_t{7}, uint64_t{1234}}) {
        CAPTURE(seed);
        SimSettings settings;
        settings.seed = seed;
        settings.mapSize = 512;
        settings.scenario = "CrashLanded";
        settings.world.enabled = true;
        Sim sim(settings, storyDefs());
        STORY_REQUIRE(sim.setupErrors().empty());
        // There before the first second, outside the landing and inside a short walk.
        const std::optional<SiteStatus> wreck = sim.siteByKey("story.long_mercy");
        STORY_REQUIRE(wreck.has_value());
        CHECK(wreck->mapExists);
        CHECK(wreck->kind == "CrashedShip");
        const float far = std::hypot(wreck->x - 256.0f, wreck->y - 256.0f);
        CHECK(far > 90.0f);
        CHECK(far < 260.0f);
        storyRun(sim, 1);
        Snapshot snapshot;
        sim.writeSnapshot(snapshot);
        STORY_REQUIRE(snapshot.storyPlaces.size() == 1);
        CHECK(snapshot.storyPlaces[0].home);
        CHECK(snapshot.storyPlaces[0].tile == sim.world()->startTile());
        STORY_REQUIRE(storyAdvance(sim));
        storyRun(sim, 2);
        STORY_REQUIRE(sim.quests().storyQuest() != nullptr);
        CHECK(sim.quests().storyQuest()->kind == "Story_LongMercy");

        // She can walk there, and reads each page where it lies.
        const Entity her = storyMainCharacter(sim);
        const auto& sites = sim.sites().sites();
        const auto site = std::find_if(sites.begin(), sites.end(), [](const Site& s) { return s.key == "story.long_mercy"; });
        STORY_REQUIRE(her != kNoEntity && site != sites.end());
        STORY_REQUIRE(site->clues.size() >= 3);
        const std::vector<SiteClue> clues = site->clues;
        storyRun(sim, 300);  // out of the pod
        CHECK(sim.regions().canReach(CellPos{256, 256, 0}, site->entrance));
        for (const SiteClue& clue : clues) {
            CHECK(sim.regions().canReach(site->entrance, clue.cell));
            // Put down there: a climb over a crate that she had begun by herself would carry on at the last place.
            sim.things().registry().remove<Traverse>(her);
            for (int i = 0; i < 12; ++i) {
                Position& at = sim.things().registry().get<Position>(her);
                at.x = static_cast<float>(clue.cell.x) + 0.5f;
                at.y = static_cast<float>(clue.cell.y) + 0.5f;
                sim.step();
            }
        }
        for (const SiteClue& clue : sim.sites().sites()[static_cast<size_t>(site - sites.begin())].clues) {
            INFO(clue.id << " at " << clue.cell.x << ", " << clue.cell.y);
            CHECK(clue.read);
        }
        storyRun(sim, 12);
        CHECK(sim.quests().storyDone("Story_LongMercy"));
        CHECK(storyHasLog(sim, "Log_LongMercy_Beacon"));
        for (const char* pad : {"Pad_LongMercy_Galley", "Pad_LongMercy_Key", "Pad_LongMercy_World"}) {
            CHECK(storyHasLog(sim, pad));
        }

        // The ship's core: she walks up to it, uses it once, and the chapter is done.
        CHECK(sim.quests().storyQuest()->kind == "Story_ShipCore");
        STORY_REQUIRE(site->uses.size() == 1);
        const Entity core = site->uses[0].entity;
        STORY_REQUIRE(sim.things().spawned(core));
        const CellRect stands = sim.things().registry().get<Footprint>(core).rect();
        CHECK(std::any_of(site->rooms.begin(), site->rooms.end(), [&](const SiteRoomInfo& r) {
            return r.role == "record" && stands.minX >= r.rect.minX && stands.minY >= r.rect.minY && stands.minX + stands.sizeX <= r.rect.minX + r.rect.sizeX &&
                   stands.minY + stands.sizeY <= r.rect.minY + r.rect.sizeY;
        }));
        ControlPawnCommand take;
        take.pawn = her;
        sim.submit(take);
        sim.step();
        std::vector<Event> seen;
        HandsOnCommand touch;
        touch.pawn = her;
        touch.thing = core;
        CHECK_FALSE(sim.jobs().planHandsOn(her, core, CellPos{}).ok());  // from the last page it is out of reach
        const int dx[4] = {0, 1, 0, -1};
        const int dy[4] = {1, 0, -1, 0};
        const int d = static_cast<int>(site->uses[0].rot);
        Position& at = sim.things().registry().get<Position>(her);
        at.x = static_cast<float>(stands.minX) + 1.0f + static_cast<float>(dx[d]) * 2.4f;
        at.y = static_cast<float>(stands.minY) + 1.0f + static_cast<float>(dy[d]) * 2.4f;
        const HandsOnPlan plan = sim.jobs().planHandsOn(her, core, CellPos{});
        INFO(plan.error);
        CHECK(plan.ok());
        CHECK(plan.kind == HandsOnKind::Use);
        CHECK(plan.label == "put your hand on the casing");
        sim.submit(touch);
        storyRun(sim, 1, &seen);
        STORY_REQUIRE(storySaw(seen, EventType::SiteThingUsed) == 1);
        CHECK(std::hypot(sim.things().registry().get<Position>(her).x - static_cast<float>(stands.minX) - 1.0f,
                         sim.things().registry().get<Position>(her).y - static_cast<float>(stands.minY) - 1.0f) == doctest::Approx(1.5f).epsilon(0.1));
        CHECK_FALSE(sim.jobs().planHandsOn(her, core, CellPos{}).ok());  // once only
        storyRun(sim, 12, &seen);
        CHECK(sim.quests().storyDone("Story_ShipCore"));
        CHECK(sim.talents().pointsFree(her) == 1);
        CHECK(sim.talents().level(her) == 1);
        std::string error;
        CHECK_FALSE(sim.construction().markDeconstruct(core, error));
        // A little later the empty housing stands there instead, and the persona has said hello.
        CHECK(sim.things().spawned(core));
        storyRun(sim, 90);
        CHECK_FALSE(sim.things().spawned(core));
        STORY_REQUIRE(sim.things().spawned(site->uses[0].entity));
        CHECK(sim.things().registry().get<Thing>(site->uses[0].entity).def == storyDefs()->idOf("Things", "ShipCoreEmpty"));
        CHECK_FALSE(sim.jobs().planHandsOn(her, site->uses[0].entity, CellPos{}).ok());
        STORY_REQUIRE(sim.quests().personaDef() != nullptr);
        CHECK(sim.quests().personaDef()->defName() == "ShipPersona");

        // The far half, once the stranger has had their say (StrangerTests.cpp): another tile, a few steps off, whose map is not
        // made before somebody goes.
        CHECK_FALSE(sim.siteByKey("story.cold_deck").has_value());
        STORY_REQUIRE(storyAdvance(sim));
        storyRun(sim, 12);
        const std::optional<SiteStatus> deck = sim.siteByKey("story.cold_deck");
        STORY_REQUIRE(deck.has_value());
        CHECK_FALSE(deck->mapExists);
        CHECK(deck->tile >= 0);
        CHECK(deck->tile != sim.world()->startTile());
        sim.writeSnapshot(snapshot);
        const auto view = std::find_if(snapshot.quests.begin(), snapshot.quests.end(), [](const QuestView& q) { return q.chapter == 5; });
        STORY_REQUIRE(view != snapshot.quests.end());
        CHECK(view->siteTile == deck->tile);
        CHECK_FALSE(view->siteHome);

        // All of it kept.
        const SaveLoadResult loaded = loadSim(saveSim(sim), storyDefs());
        INFO(loaded.error);
        STORY_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == sim.stateHash());
        CHECK(loaded.sim->quests().storyDone("Story_LongMercy"));
    }
}

TEST_CASE("story: the wreck is held by a few of the ship's own machines, half broken") {
    SimSettings settings;
    settings.seed = 42;
    settings.mapSize = 512;
    settings.scenario = "CrashLanded";
    settings.world.enabled = true;
    Sim sim(settings, storyDefs());
    STORY_REQUIRE(sim.setupErrors().empty());
    const Entity her = storyMainCharacter(sim);
    const auto site = [&]() -> const Site* {
        for (const Site& s : sim.sites().sites()) {
            if (s.key == "story.long_mercy") {
                return &s;
            }
        }
        return nullptr;
    };
    STORY_REQUIRE(her != kNoEntity && site() != nullptr);
    CHECK(site()->guards == "ShipSecurity");
    storyRun(sim, 120);  // out of the pod
    Position& at = sim.things().registry().get<Position>(her);
    at.x = static_cast<float>(site()->entrance.x) + 0.5f;
    at.y = static_cast<float>(site()->entrance.y) + 0.5f;
    for (int i = 0; i < 30 && !site()->awake; ++i) {
        sim.step();
    }
    STORY_REQUIRE(site()->awake);
    CHECK(site()->guardList.size() >= 1);
    CHECK(site()->guardList.size() <= 5);
    int standing = 0;
    for (const SiteGuard& guard : site()->guardList) {
        CHECK(guard.kind == "Mech_Militor");
        STORY_REQUIRE(guard.pawn != kNoEntity);
        standing += sim.health().incapacitated(guard.pawn) ? 0 : 1;
        CHECK_FALSE(sim.things().registry().get<Health>(guard.pawn).injuries.empty());
        CHECK(sim.fighters().factionOf(guard.pawn) != kPlayerFaction);
    }
    CHECK(standing == static_cast<int>(site()->guardList.size()));  // worn, not down
}

TEST_CASE("story: the insects' hole becomes a quest once somebody has found it") {
    auto sim = storySim();
    StoryPlaces places;
    places.attach(*sim);
    storyRun(*sim, 61);
    const auto lair = [&]() -> const Quest* {
        for (const Quest& q : sim->quests().state().quests) {
            if (q.kind == "Place_InsectLair") {
                return &q;
            }
        }
        return nullptr;
    };
    CHECK(lair() == nullptr);
    CHECK(places.asked.count("lair.home") == 0);  // the map makes it, nobody asks for it
    StorySiteState hole;
    hole.home = hole.placed = true;
    places.made["lair.home"] = hole;
    storyRun(*sim, 61);
    CHECK(lair() == nullptr);
    places.made["lair.home"].found = true;
    storyRun(*sim, 61);
    STORY_REQUIRE(lair() != nullptr);
    CHECK(lair()->effort == 4);
    CHECK(sim->quests().xpOf(*lair()) == 40);
    CHECK(sim->quests().storyQuest()->kind == "Story_PlaceToStand");  // the story goes on beside it
    places.made["lair.home"].entered = true;
    places.made["lair.home"].cleared = true;
    storyRun(*sim, 80);
    CHECK(sim->quests().storyDone("Place_InsectLair"));
    CHECK(sim->talents().state(storyMainCharacter(*sim))->xp == 40);
}

TEST_CASE("story: the scouts can really be sent, by the story alone") {
    auto sim = storySim();
    std::string error;
    CHECK(sim->raids().startRaid("Vigil", 270.0f, -1, error));
    CHECK(error.empty());
    CHECK(sim->raids().state().squads.size() == 1);
    CHECK_FALSE(sim->defs().find("Factions", "Vigil")->flag("canRaid", true));  // the narrator never picks them
    Snapshot snapshot;
    sim->writeSnapshot(snapshot);
    CHECK(std::none_of(snapshot.goodwill.begin(), snapshot.goodwill.end(), [](const GoodwillView& g) { return g.faction == "Vigil"; }));
    // They hold no town on any world.
    const World world = World::generate(*storyDefs(), 42, 60, 30);
    CHECK(std::none_of(world.settlements().begin(), world.settlements().end(), [](const WorldSettlement& s) { return s.faction == "Vigil"; }));
}

TEST_CASE("story: saves keep the chapter, its steps and the logs; the commands work") {
    auto sim = storySim();
    StoryPlaces places;
    places.attach(*sim);
    storyRun(*sim, 1);
    QuestCommand command;
    command.action = "advanceStory";
    sim->submit(command);
    storyRun(*sim, 3);
    places.made["story.long_mercy"].entered = true;
    storyRun(*sim, 12);
    command.action = "readLog";
    command.kind = "Primer_Hush";
    sim->submit(command);
    command.kind = "Log_ColdDeck_Orders";  // not found yet: refused
    sim->submit(command);
    storyRun(*sim, 1);
    const SaveLoadResult result = loadSim(saveSim(*sim), storyDefs());
    STORY_REQUIRE(result.sim != nullptr);
    const std::unique_ptr<Sim>& loaded = result.sim;
    CHECK(loaded->stateHash() == sim->stateHash());
    const Quest* chapter = loaded->quests().storyQuest();
    STORY_REQUIRE(chapter != nullptr);
    CHECK(chapter->kind == "Story_LongMercy");
    CHECK(chapter->stepsDone == std::vector<uint8_t>{1, 0});
    for (const FoundLog& log : loaded->quests().state().logs) {
        CHECK(log.read == (log.name == "Primer_Hush"));
    }
    // It does not begin again after loading.
    storyRun(*loaded, 2);
    CHECK(std::count_if(loaded->quests().state().quests.begin(), loaded->quests().state().quests.end(),
                        [](const Quest& q) { return q.kind == "Story_PlaceToStand"; }) == 1);
}

TEST_CASE("story: every chapter's data holds together") {
    const DefDatabase& defs = *storyDefs();
    int chapters = 0;
    for (const DefId id : defs.idsOfKind("Quests")) {
        const Def& def = defs.get(id);
        if (def.text("questType") != "Story") {
            continue;
        }
        ++chapters;
        INFO(def.defName());
        CHECK(def.flag("story"));
        CHECK((def.integer("chapter", 0) > 0 || def.flag("side")));  // the insects' hole is no chapter
        CHECK(def.count("steps") > 0);
        for (size_t i = 0; i < def.count("steps"); ++i) {
            const std::string base = "steps." + std::to_string(i) + ".";
            const std::string goal = def.text((base + "goal").c_str());
            const bool counted = goal == "Build" || goal == "Crops" || goal == "Bedrooms" || goal == "Storage" || goal == "People" || goal == "Ask" ||
                                 goal == "Wait" || goal == "Reach" || goal == "Kill" || goal == "Head" || goal == "Scene" ||
                                 goal == "Visit" || goal == "Talk" || goal == "Choose" || goal == "Leave" || goal == "Return" ||
                                 goal == "Seize" || goal == "Carry" || goal == "Deliver";  // needs no place of its own
            CHECK((counted || goal == "Enter" || goal == "Read" || goal == "Clear" || goal == "Use" || goal == "Fight"));
            const std::string site = def.text((base + "site").c_str());
            bool known = site.empty() && counted;
            for (size_t n = 0; n < def.count("sites"); ++n) {
                known = known || def.text(("sites." + std::to_string(n) + ".key").c_str()) == site;
            }
            CHECK(known);
            // Who is spoken to in the city is one of the chapter's people, and `if` names an answer that can be given before it.
            const std::string who = def.text((base + "who").c_str());
            bool person = who.empty() && goal != "Talk" && goal != "Choose";
            for (size_t n = 0; n < def.count("cast"); ++n) {
                person = person || def.text(("cast." + std::to_string(n) + ".key").c_str()) == who;
            }
            CHECK(person);
            const std::string only = def.text((base + "if").c_str());
            bool given = only.empty();
            for (size_t n = 0; n < i; ++n) {
                const std::string list = "steps." + std::to_string(n) + ".options";
                for (size_t o = 0; o < def.count(list.c_str()); ++o) {
                    given = given || def.text((list + "." + std::to_string(o) + ".id").c_str()) == only;
                }
            }
            CHECK(given);
            if (goal == "Fight") {
                CHECK(def.integer((base + "fight.holes").c_str(), 0) >= 1);
                CHECK(storyDefs()->find("Rifts", def.text((base + "fight.rift").c_str())) != nullptr);
                CHECK(storyDefs()->find("Factions", def.text((base + "fight.side").c_str())) != nullptr);
            }
            if (goal == "Seize" || goal == "Carry" || goal == "Deliver") {  // somebody brought out of a building: the chapter's `mission` says how
                const std::string key = goal == "Seize" ? "mission.seize" : goal == "Carry" ? "mission.carry" : "mission.deliver";
                CHECK(def.text(key.c_str()) == def.text((base + "id").c_str()));
                CHECK(def.text("mission.prisoner") == who);
                CHECK(storyDefs()->find("Factions", def.text("mission.faction").c_str()) != nullptr);
                CHECK(storyDefs()->find("Things", def.text("mission.car.thing").c_str()) != nullptr);
                CHECK(def.count("mission.guards") > 0);
            }
            if (def.flag((base + "checkpoint").c_str())) {
                CHECK_FALSE(def.text((base + "checkpointText").c_str()).empty());
            }
        }
    }
    CHECK(chapters >= 4);
}

TEST_CASE("story: the machine says it is too early, and stands there again if it is ever lost") {
    SimSettings settings;
    settings.seed = 42;
    settings.mapSize = 512;
    settings.scenario = "CrashLanded";
    settings.world.enabled = true;
    Sim sim(settings, storyDefs());
    STORY_REQUIRE(sim.setupErrors().empty());
    storyRun(sim, 120);
    const auto& sites = sim.sites().sites();
    const auto site = std::find_if(sites.begin(), sites.end(), [](const Site& s) { return s.key == "story.long_mercy"; });
    STORY_REQUIRE(site != sites.end() && site->uses.size() == 1);
    const Entity her = storyMainCharacter(sim);
    std::string label;
    std::string error;
    CHECK(sim.sites().usable(her, site->uses[0].entity, label, error));
    CHECK(error == "it has no power: find out what happened to the ship first");
    CHECK_FALSE(sim.sites().use(her, site->uses[0].entity, error));
    CHECK_FALSE(sim.sites().usable(her, her, label, error));
    const Entity first = site->uses[0].entity;
    sim.things().destroy(first);
    storyRun(sim, 60);
    CHECK(site->uses[0].entity != first);
    CHECK(sim.things().spawned(site->uses[0].entity));
}

TEST_CASE("story: a save from before the machine was in the wreck gets it, and the chapter it belongs to") {
    auto sim = storySim();
    StoryPlaces places;
    places.attach(*sim);
    sim->quests().prepareStory();
    storyRun(*sim, 1);
    for (int i = 0; i < 2; ++i) {
        STORY_REQUIRE(storyAdvance(*sim));
        storyRun(*sim, 11);
    }
    // As it was when the cold deck came straight after the ship.
    QuestSystemState state = sim->quests().state();
    std::erase_if(state.quests, [](const Quest& q) { return q.kind == "Story_ShipCore"; });
    sim->quests().state() = state;
    CHECK(sim->talents().shut());
    storyRun(*sim, 61);
    const auto& quests = sim->quests().state().quests;
    CHECK(std::any_of(quests.begin(), quests.end(), [](const Quest& q) { return q.kind == "Story_ShipCore" && q.state == QuestState::Active; }));
}
