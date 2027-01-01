#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Persona.h"
#include "ColonySim/QuestTuning.h"
#include "ColonySim/Travellers.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class LandingSystem;
class FighterSystem;
class HealthSystem;
class Map;
class NewcomerSystem;
class RaidSystem;
class Rng;
class StateHasher;
class Things;
struct GameTime;

// Quests (task Q1). See docs/design/quests.md.
//
// A quest is an offer from outside the colony: it says what is asked and what comes of it, waits a few days, and the player
// accepts or declines it (RimWorld's quest tab). Four kinds need no world travel (the others, errands, are in Errands.h): Refugees (people run to the colony with
// raiders behind them), Wanderer (one person asks to join), Stash (a cache of goods is dropped for the colony) and Defend (a
// raid is coming; beat it and be paid). The narrator offers quests through `QuestSystem::offer` / `offerRandom`, or the
// QuestCommand "offer".
//
// The main story (docs/design/story.md) is made of quests of the kind Story: a chain of chapters, each a list of steps
// (build something, grow food, reach a place, read what is there). A chapter begins by itself when the one before it is done,
// is never offered, declined or timed out, and doesn't count against the limits above. Unreal does not include this header: it reads `quests` from the snapshot and sends QuestCommand.

enum class QuestState : uint8_t {
    Offered,    // waiting for the player's answer
    Active,     // accepted and under way
    Completed,  // done; the reward was paid
    Failed,     // accepted, but it went wrong
    Declined,   // the player said no
    Expired,    // nobody answered in time
};

COLONY_API const char* questStateName(QuestState state);

// One quest, offered or finished. Every field is saved.
struct Quest {
    uint32_t id = 0;
    std::string kind;            // Quests defName
    QuestState state = QuestState::Offered;
    int64_t offeredAt = 0;       // game second
    int64_t expiresAt = 0;       // an unanswered offer lapses at this game second
    int64_t acceptedAt = 0;
    int64_t launchAt = 0;        // Refugees, Defend: when the raid starts
    int64_t deadline = 0;        // an active quest that is not done by this game second fails
    bool launched = false;       // the raid has been sent
    int count = 0;               // Refugees: how many people
    int effort = 0;              // 1 to 5: how much it asks of you, and so what experience it pays (QuestRules::efforts); 0 none
    float points = 0.0f;         // Refugees, Defend: the raid's points
    std::string faction;         // Refugees, Defend: the raiders' Factions defName
    uint32_t squad = 0;          // the raid squad that was sent (0 until launched)
    std::vector<Entity> people;  // Refugees: who came; Wanderer: who joined
    struct Reward {
        std::string thing;       // Things defName
        int count = 0;
    };
    std::vector<Reward> rewards;
    // Story: which of the def's `steps` are done (once done, they stay done), and when the newest one opened.
    std::vector<uint8_t> stepsDone;
    std::vector<int> stepsHave;  // how far each is, as last counted (counting looks at every building)
    int64_t stepAt = 0;
    // Under way at its place (docs/design/narrator.md "One thing at a time"): since when, when somebody was last there, and
    // whether the player said "Start now". No event comes on top of it.
    int64_t startedAt = 0;
    int64_t seenAt = 0;
    bool committed = false;
    Errand errand;  // a quest of the kind Errand (Errands.h, docs/design/world-quests.md): what was drawn for it
};

// Something written that the player has found (a StoryLogs def): a ship's log, or an entry of the Cold Primer.
struct FoundLog {
    std::string name;  // StoryLogs defName
    int64_t at = 0;    // game second
    bool read = false;
};

// A place the story needs (the `sites` of a Story quest's def), as the quests ask the site system for it, and how it stands.
// The quests know places only through these two, by key, so they run without a site system too (tests).
struct StorySiteAsk {
    std::string key;     // the place's own name for good, "story.long_mercy"
    std::string kind;    // CrashedShip, Bunker, Temple, HiddenLab
    std::string label;
    std::string guards;  // Remnant, Pirate, Chitinid, None; empty for any
    float threatPoints = 0.0f;
    bool home = false;   // on the colony's own map, between minDistance and maxDistance metres from its middle
    float minDistance = 0.0f;
    float maxDistance = 0.0f;
    int minHops = 1;     // else on another world tile this many steps away
    int maxHops = 3;
    struct Item {
        std::string id;
        std::string thing;
        int count = 1;
    };
    struct Clue {
        std::string id;  // StoryLogs defName
        std::string title;
        std::string text;
        bool extra = false;  // no step needs it read
    };
    struct Use {
        std::string id;
        std::string thing;  // a Things def with `use`
        std::string room;   // the role of the room it stands in
    };
    std::vector<Item> items;
    std::vector<Clue> clues;
    std::vector<Use> uses;
    bool bare = false;  // nothing to take lies about in it
};

struct StorySiteState {
    int tile = -1;          // its world tile; -1 for a game with no world
    bool placed = false;    // x, y and radius are known (its map exists)
    float x = 0.0f;
    float y = 0.0f;
    float radius = 0.0f;
    bool home = false;      // it is on the colony's own map
    bool found = false;     // somebody has been near it
    bool entered = false;
    bool cleared = false;
    std::vector<std::string> cluesRead;
    std::vector<std::string> itemsTaken;
    std::vector<std::string> uses;  // things to use that stand there, and those that have been used
    std::vector<std::string> used;
};

// One step of a Story quest as the player sees it.
struct StoryStepView {
    std::string label;
    bool done = false;
    int have = 0;
    int need = 1;
};

// A village of the story that is not on the map until its chapter needs it (`village` of the Quests def): asked for by a step
// with the goal Reach, it comes up on the world map as a settlement of its faction. Saved.
struct StoryVillage {
    std::string quest;    // the Quests defName it belongs to
    std::string faction;  // Factions defName; its `chief` leads it
    std::string name;
    int tile = -1;        // its world tile; -1 in a game with no world (they only come to the colony then)
    int preferX = -1;     // this place on the world if it will do as well as another (`village.prefer`); not saved, it is only asked for once
    int preferY = -1;
    int64_t since = 0;    // game second
    bool entered = false;    // the player's people have been there
    bool chiefDead = false;
    bool headTaken = false;
    bool toldAway = false;   // the letter about the chief getting away from the colony has been sent
};

// How the village's chief stands, as the sim finds them on any of its maps.
struct StoryChiefState {
    bool known = false;    // somebody who is the chief is on a map, dead or alive
    bool dead = false;
    bool headTaken = false;
    bool lost = false;     // there is no body left to go to, or everybody has left the place where it lies
    bool gone = false;     // the village stands empty: the chief can't come back to it
};

// How a place or a person of the big city stands for a step there (goals Visit, Talk, Choose, Leave), as the sim finds it.
struct StoryCityState {
    bool exists = false;  // the world has the city, and the district
    bool done = false;    // the main character is there, or has spoken to them, or has left
    bool near = false;    // she stands before them
    int tile = -1;
    bool placed = false;  // x and y are known (its map is loaded)
    float x = 0.0f;
    float y = 0.0f;
};

// An answer a step with the goal Choose can be given.
struct StoryOption {
    std::string id;
    std::string label;
    std::string does;
    std::string whyNot;  // empty when it can be chosen now
    bool here = false;   // she stands before whoever asks
};

// Something of the story the player has for good (a QuestItems def). It is no thing on a map: it is never dropped, sold, stolen,
// burnt or put on a shelf, whatever happens to the one who carries it. That is the rule for all of them, so no quest can be
// broken by losing one.
struct QuestItem {
    std::string name;  // QuestItems defName
    int64_t at = 0;    // game second
};

// Everything the quests keep between steps; saved as a whole (Save.cpp).
struct QuestSystemState {
    std::vector<Quest> quests;  // in id order, finished ones included (the newest `historyKept` of them)
    uint32_t next = 1;
    bool storyBegun = false;     // the story's first chapter has started (or was found to be missing)
    std::vector<FoundLog> logs;  // in the order they were found
    std::vector<QuestItem> items;       // in the order they were got
    std::vector<StoryVillage> villages;
    PersonaState persona;        // the ship's persona, once the player has it (Persona.h)
    // What the errands leave behind: raids and jobs still to come, and the names of the places they asked for.
    std::vector<ErrandRaid> errandRaids;
    std::vector<ErrandDue> errandsDue;
    std::vector<ErrandPlace> errandPlaces;
    std::vector<QuestTune> tuning;  // what the player changed in the tuning menu (QuestTuning.h), tidy
};

// The numbers (QuestRules in data/defs/Rules/QuestRules.json). All ours: RimWorld's quests are far more varied.
struct COLONY_API QuestRules {
    bool present = false;
    int maxOffered = 6;             // offers waiting at one time
    int maxActive = 3;              // accepted quests under way at one time
    int historyKept = 20;           // finished quests kept in the list
    int rewardSpread = 6;           // cells round the colony's middle a reward may land in
    int deliverySearch = 800;       // cells looked at for room for a delivery
    int edgeDepth = 2;              // cells in from the map edge people walk in at
    // The steps of effort (docs/design/difficulty.md), 1 first.
    struct Effort {
        std::string label;     // "hard"
        std::string who;       // who to bring
        int least = 0;         // and how many that is, you counted; 0 when it doesn't say
        int most = 0;
        int xp = 0;            // for the main character when it is done
        float enemies = 1.0f;  // times RaidSystem::questPoints
        int fromDay = 0;       // no side quest of this effort is offered sooner
    };
    std::vector<Effort> efforts;
    float pointsRoll = 0.15f;       // enemies come this much more or less than that, by chance
    static QuestRules read(const DefDatabase& defs);
};

class COLONY_API QuestSystem {
public:
    // Makes a colonist (a whole person, working for the player) at a cell; kNoEntity if it can't.
    using JoinMaker = std::function<Entity(CellPos cell, uint64_t seed)>;

    QuestSystem(Things& things, Map& map, RaidSystem& raids, FighterSystem& fighters, HealthSystem& health, const DefDatabase& defs,
                const GameTime& time, Rng& rng);

    const QuestRules& rules() const { return rules_; }
    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // Quests whose people or goods come by shuttle (`shuttle` in the def: a craft, or a faction's own).
    void setLanding(LandingSystem* landing) { landing_ = landing; }
    void shuttleLanded(uint32_t quest, CellPos inside, CellPos door, int people);
    void shuttleLost(uint32_t quest);
    // What a faction thinks of the colony (Relation as a number): 0 hostile, 1 neutral, 2 ally.
    void setRelation(std::function<int(const std::string&)> relation) { relation_ = std::move(relation); }
    void setJoinMaker(JoinMaker maker) { joinMaker_ = std::move(maker); }
    // Is a Research project done? For kinds with `needsResearch` (never offered without this).
    void setResearchDone(std::function<bool(const std::string&)> done) { researchDone_ = std::move(done); }
    const QuestSystemState& state() const { return state_; }
    QuestSystemState& state() { return state_; }

    const Quest* find(uint32_t id) const;
    int count(QuestState state) const;

    // The quest kinds the colony could be offered now (earliest day, enough colonists, room in the lists, its `needsResearch`
    // done and none of its `notWhileOwned` things on the map), by Quests defName.
    std::vector<std::string> available() const;
    // The incident hooks for the narrator: make an offer of this kind / of a kind chosen by weight. False, with the reason in
    // plain words, when none can be made. `id` is the new quest's number.
    bool offer(const std::string& kind, uint32_t& id, std::string& error);
    bool offerRandom(uint32_t& id, std::string& error);
    // The tuning menu's "Offer one now": whatever the day, the size of the colony and how many wait.
    bool offerNow(const std::string& kind, uint32_t& id, std::string& error);

    // The tuning menu (QuestTuning.h): its knobs, a knob's value now, and all of what the player set at once.
    const QuestTuning& tuning() const { return tuning_; }
    float tuned(const std::string& key, float fallback = 1.0f) const { return tuning_.value(state_.tuning, key, fallback); }
    void tune(const std::vector<QuestTune>& set) { state_.tuning = tuning_.tidy(set); }

    // The player's answers. False, with a reason, if the quest isn't an open offer or can't be carried out now.
    bool accept(uint32_t id, std::string& error);
    bool decline(uint32_t id, std::string& error);
    // Dev tools: said yes to, with the raid it warns of coming at once; and gone from the list as if it had never been.
    bool startNow(uint32_t id, std::string& error);
    void dropQuest(uint32_t id);
    // An errand's choice, and giving one up (Errands.h).
    bool choose(uint32_t id, const std::string& option, std::string& error);
    bool abandon(uint32_t id, std::string& error);
    // Something is under way at home, so a raid that belongs to a quest waits (Sim::homeBusy).
    void setBusy(std::function<bool()> busy) { busy_ = std::move(busy); }
    bool holdLaunch(Quest& quest) const;  // it waits: moved a little later, and with it the deadline
    // Without it no quest of the kind Errand is offered.
    void setErrands(ErrandSystem* errands) { errands_ = errands; }
    // Without it nobody walks up to the colony with a quest of the kind Traveller.
    void setTravellers(TravellerSystem* travellers) { travellers_ = travellers; }
    void setNewcomers(NewcomerSystem* newcomers) { newcomers_ = newcomers; }
    // Somebody who asks to live with the colony (Newcomers.h). They have no part in the limits on quests.
    bool isNewcomer(const Quest& quest) const;
    // Somebody comes to the colony with one of these quests, drawn by chance (Travellers.h); any of the kind when it is empty.
    bool offerTraveller(const std::vector<std::string>& kinds, uint32_t& id, std::string& error);
    // Part of the main line of the story, not a side quest (sneed 2026-12-23: the list shows them apart).
    bool isMain(const Quest& quest) const;
    // What the offer says, and what the quest is called.
    std::string offerText(const Quest& quest) const;
    std::string titleOf(const Quest& quest) const;
    // What the quest pays the main character when it is done, and its step of effort (nullptr for none).
    int xpOf(const Quest& quest) const;
    const QuestRules::Effort* effortOf(const Quest& quest) const;
    // What the player is told before going (sneed 2027-01-01): alone, with a friend or with a squad, how many that is, and a sentence more.
    // From the quest's effort, unless its def says so itself (`party`, `advice`).
    struct Advice {
        std::string who;
        int least = 0;
        int most = 0;
        std::string text;
    };
    Advice adviceOf(const Quest& quest) const;
    // Raid points for a quest of this step of effort now: the main character's level, the colony, the day and the player's
    // settings are all in it. Whoever guards something a quest is about is sized with this.
    float questPointsFor(int effort) const;
    // The name of a place of the story by its key; empty when it is none.
    std::string storyPlaceName(const std::string& key) const;

    // ---- The main story (Story.cpp) -------------------------------------------------------------

    using SiteMaker = std::function<bool(const StorySiteAsk& ask, std::string& error)>;     // asking twice for one key is fine
    using SiteReader = std::function<bool(const std::string& key, StorySiteState& out)>;    // false: no such place yet
    using HomeCounter = std::function<int(const std::string& what)>;                        // "Crops", "Bedrooms", "Storage", "People": how much of it the colony has
    // Puts a village on the world map that many steps from home; its tile, or -1 when there is no room (or no world).
    using VillageMaker = std::function<int(const StoryVillage& village, int minHops, int maxHops)>;
    using ChiefReader = std::function<StoryChiefState(const StoryVillage& village)>;
    using VillageReader = std::function<bool(const StoryVillage& village)>;                 // the player's people are there now
    void setVillages(VillageMaker maker, VillageReader reader, ChiefReader chief) {
        villageMaker_ = std::move(maker);
        villageReader_ = std::move(reader);
        chiefReader_ = std::move(chief);
    }
    // `goal` of a step in the city, the key of somebody there (Talk, Choose) and the scene of a district (Visit, or where they are).
    using CityReader = std::function<StoryCityState(const std::string& goal, const std::string& who, const std::string& scene)>;
    using SilverTaker = std::function<bool(int count, bool really)>;  // whether the colony can pay it; `really`: and does
    void setCity(CityReader reader, SilverTaker silver) {
        cityReader_ = std::move(reader);
        silverTaker_ = std::move(silver);
    }
    // Plays a talk scene (docs/design/scenes.md "Talks") with that person of the city; false when it can't be played now: then the words
    // are only heard.
    using Talker = std::function<bool(const std::string& scene, const std::string& who)>;
    void setTalk(Talker talker) { talker_ = std::move(talker); }
    // Whether the step under way is about that person, and which goal it has ("Talk", "Choose"); empty when it isn't.
    std::string wantsPerson(const std::string& who) const;
    // What the step under way can be answered with; empty when it asks nothing. `asks`: the question.
    std::vector<StoryOption> storyOptions(const Quest& quest, std::string& asks) const;
    // The `cast` of the chapter under way that is wanted in the city by now: indices in its def.
    std::vector<size_t> castNow(const Quest& quest, const Def& def) const;
    // Said once by somebody in the city whatever step is under way (StoryCity.cpp): in the log book, and heard.
    void sayLog(const std::string& name) { giveLog(name); }
    void tell(const std::string& kind, const std::string& text, bool bad);
    // What the chapter keeps about itself, by name; empty when there is nothing.
    std::string note(const Quest& quest, const std::string& name) const;
    void setNote(const std::string& kind, const std::string& name, const std::string& value);
    // A step with the goal Fight: what comes is sent (true once it is on its way), and whether it is over.
    using FightSender = std::function<bool(const Quest& quest, const Def& def, const std::string& path)>;
    using FightReader = std::function<bool(const Quest& quest, const Def& def, const std::string& path)>;
    void setFights(FightSender sender, FightReader over) { fightSender_ = std::move(sender); fightOver_ = std::move(over); }
    // A step with the goal Return: everybody is fetched home; true once they are.
    void setReturner(std::function<bool(const Quest& quest, const Def& def)> returner) { returner_ = std::move(returner); }
    // The step under way that can't be taken back (`checkpoint` in the def), with what the player reads beside it; -1 for none.
    int checkpointStep(const Quest& quest, std::string& text) const;
    using XpGiver = std::function<void(int64_t amount)>;                                    // to the main character
    void setSites(SiteMaker maker, SiteReader reader) { siteMaker_ = std::move(maker); siteReader_ = std::move(reader); }
    void setHomeCounter(HomeCounter counter) { homeCounter_ = std::move(counter); }
    void setXpGiver(XpGiver giver) { xpGiver_ = std::move(giver); }
    using PointGiver = std::function<void(int count)>;                                      // talent points, to her as well
    void setPointGiver(PointGiver giver) { pointGiver_ = std::move(giver); }
    bool hasStory() const { return !story_.empty(); }
    // Why something at a place can't be used yet, for a thing a `Use` step of the story is about; empty when it can.
    std::string whyNotUse(const std::string& site, const std::string& use) const;
    // The scenario's first chapter (a Quests defName; empty for no story). It begins on the first step of the clock, also in
    // a save from before there was a story.
    void setStory(std::string first);
    // While a new game is set up: asks for the places marked `fromStart`, so they are there from the first day.
    void prepareStory();
    // Starts a chapter now (dev and tests). False, with a reason, if it is not one or has been started before.
    bool beginStory(const std::string& kind, std::string& error);
    // Marks every step of the chapter under way as done (dev and smoke tests).
    bool advanceStory(std::string& error);
    // The same for only the step under way, with all that comes of it.
    bool advanceStep(std::string& error);
    // The village of the chapter with that Quests defName; nullptr before it is there.
    const StoryVillage* village(const std::string& kind) const;
    // The faction's chief is still about, as far as the story knows, and a village of theirs exists.
    bool chiefAlive(const std::string& faction) const;
    // The head of that faction's chief is what a step under way wants, or will want.
    bool headWanted(const std::string& faction) const;
    // The player has it. `giveItem` twice for the same one does nothing.
    bool hasItem(const std::string& name) const;
    void giveItem(const std::string& name);
    // The player takes the call a step with the goal Scene waits for: the Scenes def to play. False, with a reason, if none does.
    bool takeCall(uint32_t id, std::string& scene, std::string& error);
    // The scene the quest's current step waits for the player to begin, and what the button says; empty for none.
    std::string sceneOf(const Quest& quest, std::string& label) const;
    // The chapter with this Quests defName is finished: what talents and later chapters ask.
    bool storyDone(const std::string& kind) const;
    // The chapter under way; nullptr when there is none.
    const Quest* storyQuest() const;
    // Which step that is, by its `id` (-1: none of that name); the one under way for an empty name (-1: all are done).
    int stepNamed(const Quest& quest, const Def& def, const std::string& id) const;
    // The steps of a Story quest the player can see now: all of them, or up to the first unfinished one when they are in order.
    std::vector<StoryStepView> storySteps(const Quest& quest) const;
    // The place its current step is about; false when it has none (or it is not known yet).
    bool storySite(const Quest& quest, StorySiteState& out, std::string& label) const;
    // Every place of the story that exists by now, whichever chapter is open (the wreck smokes from the first day).
    struct StoryPlace {
        std::string key;
        std::string label;
        StorySiteState state;
    };
    std::vector<StoryPlace> storyPlaces() const;
    // The player has opened a found log.
    bool readLog(const std::string& name, std::string& error);

    // ---- The ship's persona (Persona.cpp, docs/design/persona.md) ---------------------------------

    // The player has it from now on. False when there is one already or no such Personas def.
    bool givePersona(const std::string& name);
    // Its def; nullptr before it is found.
    const Def* personaDef() const;
    // What it can be asked now (topic ids, in the def's order): what has been asked once is on the page to read again.
    std::vector<std::string> personaTopics() const;
    // The player picks a topic. False, with a reason, if it isn't open. A topic with `starts` begins that quest.
    bool askPersona(const std::string& topic, std::string& error);
    // Its page has been looked at: nothing on it is new any more.
    void heardPersona();
    // Something it can comment on has happened (Sim::personaHears): "raid", "death"...
    void personaNews(const std::string& what);
    // Its words on what to do next, and the quest they are about (0 for none).
    std::string personaNext(uint32_t& quest) const;
    // A project the colony learns at once (a quest's `teaches`).
    void setTeacher(std::function<void(const std::string&)> teacher) { teacher_ = std::move(teacher); }

    // Runs once a step: offers lapse, raids are sent when their time comes, active quests are checked for success or failure.
    void step();

    void hashState(StateHasher& h) const;

private:
    friend class ErrandSystem;  // runs the quests of the kind Errand with the same tools
    friend class TravellerSystem;  // and those of the kind Traveller
    friend class NewcomerSystem;   // and those of the kind Newcomer
    int64_t now() const;
    Quest* findMutable(uint32_t id);
    void emit(EventType type, const Quest& quest, const char* message) const;
    void finish(Quest& quest, QuestState state, const char* message);
    void trim();
    CellPos colonyCentre() const;
    bool wantedNow(const Def& def) const;
    bool nearbyCells(CellPos around, size_t wanted, std::vector<CellPos>& out) const;
    bool edgeCells(size_t wanted, std::vector<CellPos>& out) const;
    bool offerKind(const std::string& kind, const ErrandDue* again, uint32_t& id, std::string& error);
    int maxOffered() const;
    float effortEnemies(int effort) const;
    // A step within the def's `effort` that is due by now, and the raid points that go with one.
    int rollEffort(const Def& def);
    float rollPoints(int effort);
    float pointsFor(int effort, float roll) const;
    void foundPlaces();
    void beginNext();
    void gatherLogs();
    bool makeOffer(const Def& def, const ErrandDue* again, uint32_t& id, std::string& error);
    bool pay(const Quest& quest);
    bool payAt(const Quest& quest, CellPos at);
    bool launchRaid(Quest& quest);
    bool alive(Entity pawn) const;
    bool peopleArrive(Quest& quest, int count);
    bool isStory(const Quest& quest) const;
    bool isTraveller(const Quest& quest) const;
    int countOrdinary(QuestState state) const;
    bool askSites(const Def& def, bool onlyFromStart) const;
    void giveLogs(const Def& def, const char* list, bool played = false);
    void giveLog(const std::string& name, bool played = false);  // `played`: a scene says it, so nobody reads it out again
    bool playTalk(const Def& def, const std::string& scenePath, size_t step);
    int stepHave(const Def& def, size_t step) const;
    int stepNeed(const Def& def, size_t step) const;
    void stepStory(Quest& quest);
    void completeStep(Quest& quest, const Def& def, size_t step);
    void stepVillage(Quest& quest, const Def& def, size_t step);
    StoryVillage* villageOf(const std::string& kind);
    int currentStep(const Quest& quest, const Def& def) const;
    bool stepOpen(const Quest& quest, const Def& def, size_t step) const;  // false for one of a way that wasn't chosen
    void passSteps(Quest& quest, const Def& def) const;                    // those count as done
    bool chooseStory(Quest& quest, const std::string& option, std::string& error);
    StoryCityState cityState(const Def& def, size_t step) const;
    void stepPersona();
    bool personaMet(const std::string& when) const;
    bool personaOpen(const Def& def, const char* list, size_t i) const;
    void personaSays(const Def& def, const std::string& id, bool heard);
    void finishStory(uint32_t id);
    void startFollowUp(const std::string& kind);
    void letter(const Def& def, const std::string& text, int kind, const Quest* quest);

    Things& things_;
    Map& map_;
    RaidSystem& raids_;
    FighterSystem& fighters_;
    HealthSystem& health_;
    const DefDatabase& defs_;
    const GameTime& time_;
    Rng& rng_;
    QuestRules rules_;
    QuestTuning tuning_;
    QuestSystemState state_;
    JoinMaker joinMaker_;
    LandingSystem* landing_ = nullptr;
    TravellerSystem* travellers_ = nullptr;
    NewcomerSystem* newcomers_ = nullptr;
    std::function<int(const std::string&)> relation_;
    // Sends the quest's shuttle with that many people; false when it can't land or the def has none.
    bool sendShuttle(const Quest& quest, const Def& def, int people);
    std::function<bool(const std::string&)> researchDone_;
    std::string story_;
    std::vector<std::pair<std::string, std::string>> storyPlaceNames_;  // key, label of every chapter's places
    SiteMaker siteMaker_;
    SiteReader siteReader_;
    HomeCounter homeCounter_;
    VillageMaker villageMaker_;
    VillageReader villageReader_;
    ChiefReader chiefReader_;
    CityReader cityReader_;
    SilverTaker silverTaker_;
    Talker talker_;
    FightSender fightSender_;
    FightReader fightOver_;
    std::function<bool(const Quest&, const Def&)> returner_;
    XpGiver xpGiver_;
    PointGiver pointGiver_;
    std::function<void(const std::string&)> teacher_;
    ErrandSystem* errands_ = nullptr;
    std::function<bool()> busy_;
    std::vector<Event>* events_ = nullptr;
};

}  // namespace colony
