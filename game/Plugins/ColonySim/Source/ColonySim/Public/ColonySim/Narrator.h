#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Random.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class RaidSystem;
class StateHasher;
struct GameTime;
struct SpawnWish;

// The narrator, its incidents and threat points (task T1). See docs/design/narrator.md.
//
// A narrator (Orrin, Maren or Jinx: RimWorld's Cassandra, Phoebe and Randy) decides when something
// happens to the colony. Two clocks run (sneed 2026-12-23, docs/design/narrator.md "When things happen"): a hostile event about
// every two days and a friendly one about every day. When one is due, an incident of that side is drawn by weight among those
// that can happen now (earliest day passed, cooldown over, enough colonists, and something that can carry it out); how the
// categories weigh against each other is RimWorld's (`mtbDays`, `threatCycle`). While something is under way (an attack, a
// quest, the main character away: `setHold`) both clocks stand still; the time held builds up and is caught up afterwards at a
// faster tick, never more than `overhang` faster. A threat gets threat points: the colony's raid points (wealth and colonists by
// RimWorld's curves, RaidSystem::threatPoints) times the difficulty's threat scale and the narrator's
// points factor. Each incident that happens says so in a Letter event.
//
// An incident happens through its **worker**, registered by name. The raid (F6) is the first; the
// event tasks (T2, T3, C23) add theirs with `setWorker`. Incidents without one never come.
//
// The narrator is off until a SetNarratorCommand picks one (U20 does at game start; `simrun
// --narrator`), so tests and old saves don't get raids they never asked for.
//
// Unreal does not include this header: it reads the snapshot's `narrator` and the Letter events,
// and sends SetNarratorCommand and FireIncidentCommand.

// How a letter looks (RimWorld's letter colours): NarratorRules.letterKinds, in this order.
enum class LetterKind : uint8_t {
    ThreatBig,      // red: a raid, a manhunter pack
    NegativeEvent,  // orange: a disease, a blight
    NeutralEvent,   // grey-blue: a trader, an eclipse
    PositiveEvent,  // blue: a wanderer, a cargo pod
};

// Incident categories (D10's `category`), each rolled on its own.
enum class IncidentCategory : uint8_t {
    ThreatBig,
    ThreatSmall,
    Misc,
    FactionArrival,
    OrbitalVisitor,
    Disease,
    Monster,  // the things of docs/design/haunts.md: a pot of their own, so they never crowd out raids
};
inline constexpr int kIncidentCategoryCount = 7;

// One incident about to happen, handed to its worker.
struct IncidentFiring {
    std::string incident;  // Incidents defName
    float points = 0.0f;   // threat points for it; 0 for incidents without `points`
    bool forced = false;   // a FireIncidentCommand: timing rules were skipped
    // Filled in by the worker.
    std::string text;       // the letter's text, in plain words
    bool hasCell = false;   // where it happened, for the letter's jump-to button
    CellPos cell;
    uint32_t squad = 0;     // a raid's squad
    bool silent = false;    // it happened, and nobody is told (scouts, a raid that creeps in: docs/design/factions.md)
    std::string error;      // why it could not happen (the worker returned false)
};

// Carries an incident out. False, with `error`, if it can't happen now (no hostile faction, no way
// in); the narrator then tries another of the category. It must not fail half-done.
using IncidentWorker = std::function<bool(IncidentFiring&)>;
// Whether an incident could come this moment (its hours, its water). One that couldn't is left out of the draw altogether.
using IncidentReady = std::function<bool()>;

// The last time an incident happened, for its cooldown.
struct IncidentFired {
    std::string incident;  // Incidents defName
    int64_t at = 0;        // game second
};

// Everything the narrator keeps between steps; saved as a whole (section "narrator").
struct NarratorState {
    std::string narrator;    // Narrators defName; empty: no narrator, nothing comes by itself
    std::string difficulty;  // Difficulties defName
    uint64_t rngState = 0;
    uint64_t rngIncrement = 0;
    int64_t checkedAt = -1;           // game second the clocks last ran
    double hostileLeft = -1.0;        // seconds until the next event of each side, at the ordinary tick; -1: not drawn yet
    double friendlyLeft = -1.0;
    double offerLeft = -1.0;          // the same for the next quest offer, which has a clock of its own
    double held = 0.0;                // seconds of events held off and not caught up yet
    int64_t quietUntil = 0;           // the last event still counts as under way until then
    int64_t restUntil = 0;            // nothing hostile before then: the breather after what held the events
    bool waiting = false;             // something held the events at the last check
    int64_t fightFrom = 0;            // since when creatures or machines have been fought at home, short lulls and all; 0: they aren't
    int64_t fightAt = 0;              // the last check that saw it
    std::vector<IncidentFired> fired; // by incident name
    uint32_t incidents = 0;           // incidents that happened so far
    float wealth = 0.0f;              // the colony's wealth and threat points at the last check
    float points = 0.0f;
};

// The numbers (NarratorRules, the Narrators and Difficulties defs).
struct NarratorRules {
    struct Point {
        float x, y;
    };
    std::string defaultNarrator = "Orrin";
    std::string defaultDifficulty = "StriveToSurvive";
    std::vector<Point> populationIntent{{0, 8.0f}, {1, 2.0f}, {5, 1.0f}, {9, 0.4f}, {12, 0.0f}, {20, -1.0f}};
    std::vector<Point> populationIntentByDay{{0, 0.0f}, {10, 1.0f}};
    float minIncidentChanceFactor = 0.05f;
    int checkSeconds = 1440;  // RimWorld's storyteller tick: every 1,000 ticks
    // When things happen (`pace`), sneed's own numbers; the player's settings multiply them (QuestTuning.h, "events.").
    float hostileDays = 2.0f;
    float friendlyDays = 1.0f;
    float offerDays = 1.5f;       // and a quest offer, beside those two
    float overhang = 0.5f;        // held-off events tick at most this much faster
    float buildUpDays = 2.0f;     // days held for that much
    float breatherHours = 8.0f;   // nothing hostile this soon after what held them
    float fightHoldHours = 36.0f;  // a fight that is no raid (monsters, packs, insects, machines) holds events this long at most
    float fightLullHours = 4.0f;   // this long without one, and the next counts from its own start
    float hostileHours = 4.0f;    // an event counts as under way at least this long
    float friendlyHours = 1.0f;
    float retryHours = 6.0f;      // nothing could happen: look again then
};

class COLONY_API NarratorSystem {
public:
    NarratorSystem(RaidSystem& raids, const DefDatabase& defs, const GameTime& time, uint64_t seed);
    ~NarratorSystem();
    NarratorSystem(const NarratorSystem&) = delete;
    NarratorSystem& operator=(const NarratorSystem&) = delete;

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // Developer option "Nobody turns hostile" (docs/design/dev-travel.md).
    void setPeace(bool on) { peace_ = on; }
    // Says whether a Factions defName is the colony's enemy by goodwill (C23), so a faction that is not a permanent enemy but has
    // fallen to -75 or less can raid too. Without it only permanent enemies raid.
    void setHostileCheck(std::function<bool(const std::string&)> isHostile) { hostile_ = std::move(isHostile); }
    // How likely a faction is picked for a raid today, times the usual (Customs.h: some keep days on which they stay home).
    void setRaidDays(std::function<float(const std::string&)> days) { raidDays_ = std::move(days); }
    // The colony's biome (Biomes defName): how often diseases come (`diseaseMtbDays`) and which (`diseases`), as in RimWorld.
    // Without one, or with one that doesn't say, they come at the narrator's own rate, whatever kind the incidents weigh.
    void setBiome(const std::string& biome);
    const NarratorRules& rules() const { return rules_; }

    // Something is under way that no event may come on top of (Sim::eventsHeld).
    void setHold(std::function<bool()> hold) { hold_ = std::move(hold); }
    // Something that is no raid is being fought at home (Sim::homeFought). `fightHolds`: and it has not gone on for too long.
    void setFight(std::function<bool()> fight) { fight_ = std::move(fight); }
    bool fightHolds() const;
    // The player's settings: "events.hostileRate", "events.friendlyRate", "events.overhang", "events.breatherHours" and
    // "incident.<defName>", each with what it is when untouched.
    void setTuning(std::function<float(const std::string&, float)> tuning) { tuning_ = std::move(tuning); }
    // The last event is not over yet, as far as the clock knows (raids and quests are the Sim's to say).
    bool eventFresh() const { return now() < state_.quietUntil; }

    // The worker that carries out an incident (replaces any before it). The raid's is built in.
    void setWorker(const std::string& incident, IncidentWorker worker);
    void setReady(const std::string& incident, IncidentReady ready);
    // When and how often quest offers come, as the player tuned it (QuestTuning.h).
    struct Pace {
        float earliestDay = 0.0f;
        float cooldownDays = 0.0f;
        float baseChance = 1.0f;
    };
    // An offer that falls due waits while this is true (an attack on the colony). Nothing else holds offers: they are only word from outside.
    void setOfferHold(std::function<bool()> hold) { offerHold_ = std::move(hold); }
    void setQuestPace(std::function<Pace()> pace) { questPace_ = std::move(pace); }
    bool hasWorker(const std::string& incident) const;

    // Commands. False, with a reason in plain words, when they can't be done.
    // Picks the narrator ("" turns it off) and the difficulty ("" keeps it, or the default).
    bool setNarrator(const std::string& narrator, const std::string& difficulty, std::string& error);
    // Makes an incident happen now, whatever its timing (`points` 0: the colony's threat points).
    bool fire(const std::string& incident, float points, std::string& error);
    // What the developer menu asked of the event being made right now, or null (SpawnWish.h).
    const SpawnWish* wish() const;
    // The points it would come with now if nobody says (0 for an incident without), Jinx's random factor not included.
    float usualPoints(const std::string& incident) const;

    // The clock has just advanced: on every incident check, runs the two clocks and makes what is due happen.
    void step();
    // Holds the narrator back: everything it planned or remembers moves `seconds` later, as if the time had not
    // passed (a night skip or fast travel, P5). Threats due in the skipped time come after it, not all at once.
    void postpone(int64_t seconds);

    // The colony's threat points now for the difficulty and narrator (Jinx's random factor not
    // included), between RaidRules' minimum and maximum.
    float threatPoints() const;
    // How much the population pushes incidents marked `populationScaled` (wanderers, survivors).
    float populationFactor() const;
    // The chance weight of an incident now, 0 if it can't happen (timing, colonists, no worker).
    float weight(const std::string& incident) const;

    NarratorState state() const;
    DefId narratorDef() const;
    DefId difficultyDef() const;
    // Game second the next hostile (friendly) event is due if nothing holds it, -1 if none.
    int64_t nextThreatAt() const {
        const int64_t due = dueAt(state_.hostileLeft, "events.hostileRate");
        return due >= 0 && due < state_.restUntil ? state_.restUntil : due;
    }
    int64_t nextFriendlyAt() const { return dueAt(state_.friendlyLeft, "events.friendlyRate"); }
    // How much faster the clocks tick now than they would, 0 to `overhang`.
    float buildUp() const;

    // After loading a save. False if it names a narrator, difficulty or incident the defs don't have.
    bool restore(NarratorState state, std::string& error);
    void hashState(StateHasher& h) const;

    // Whether anything comes by itself in this game.
    bool running() const { return narrator() != nullptr; }

private:
    struct Incident {
        DefId def;
        std::string name;
        std::string label;
        IncidentCategory category = IncidentCategory::Misc;
        LetterKind letter = LetterKind::NeutralEvent;
        float baseChance = 1.0f;
        float earliestDay = 0.0f;
        float cooldownDays = 0.0f;
        int minColonists = 0;
        bool hasPoints = false;
        float pointsFactor = 1.0f;
        float pointsMax = 0.0f;  // 0: no cap of its own
        float pointsLeast = 0.0f;  // a monster's `minPoints`: a smaller colony isn't worth its while
        bool populationScaled = false;
    };
    struct Narrator {
        DefId def;
        std::string name;
        float firstThreatDay = 0.0f;   // no big threat sooner
        // RimWorld's mean days between; a big threat's of a narrator with a cycle is the cycle's. Only how they compare counts.
        float mtbDays[kIncidentCategoryCount] = {0, 0, 0, 0, 0, 0, 0};  // 0: never
        float hostilePace = 1.0f;      // times the days between
        float friendlyPace = 1.0f;
        float spread = 0.25f;          // each wait is this much longer or shorter, by chance
        float pointsFactor = 1.0f;
        bool randomPoints = false;
        float randomPointsMin = 1.0f;
        float randomPointsMax = 1.0f;
        float minChanceFactor = 0.05f;
    };

    const Narrator* narrator() const;
    float threatScale() const;
    float diseaseFrequency() const;
    float baseWeight(const Incident& incident) const;
    const Incident* incident(const std::string& name) const;
    bool canHappen(const Incident& incident) const;
    // `points`: the colony's threat points now. False for a monster whose hour it isn't or that finds the colony too small.
    bool ready(const Incident& incident, float points) const;
    int64_t lastFired(const std::string& name) const;
    static bool isHostile(const Incident& incident);
    // How often a category comes for this narrator, colony and difficulty: once in so many days, as a rate.
    float categoryRate(const Narrator& narrator, IncidentCategory category) const;
    // Picks a hostile or a friendly incident by weight and makes it happen; false if none could.
    bool fireSide(const Narrator& narrator, bool hostile);
    double drawWait(const Narrator& narrator, bool hostile);
    double drawDays(const Narrator& n, float days);
    int64_t dueAt(double left, const char* rate) const;
    float tuned(const std::string& key, float usual) const { return tuning_ ? tuning_(key, usual) : usual; }
    bool happen(const Incident& incident, float points, bool forced, std::string& error);
    float pointsFor(const Incident& incident, float points, bool roll);
    void applyAdaptation();
    void checkIncidents();
    void watchFight();
    void checkOffer(const Narrator& n);
    bool raidWorker(IncidentFiring& firing);
    bool livesHere(const Def& faction) const;
    bool checkFirstRaid();
    bool firstDaysQuiet();
    bool firstRaidWorker(IncidentFiring& firing);
    int64_t now() const;
    float day() const;

    RaidSystem& raids_;
    const DefDatabase& defs_;
    const GameTime& time_;
    NarratorRules rules_;
    const Def* biome_ = nullptr;
    float diseaseMtbDays_ = 0.0f;  // the biome's, for the diseases the game has; 0: the narrator's own
    std::vector<Incident> incidents_;  // in def order
    std::function<Pace()> questPace_;
    Pace paceOf(const Incident& inc) const;
    std::vector<Narrator> narrators_;  // in def order
    std::vector<std::pair<std::string, IncidentWorker>> workers_;
    std::vector<std::pair<std::string, IncidentReady>> ready_;
    float minPoints_ = 35.0f;
    float maxPoints_ = 10000.0f;
    Rng rng_;
    NarratorState state_;  // the random stream in it is only filled in by state()
    std::vector<Event>* events_ = nullptr;
    bool peace_ = false;
    std::function<bool(const std::string&)> hostile_;
    std::function<float(const std::string&)> raidDays_;
    std::function<bool()> hold_;
    std::function<bool()> fight_;
    std::function<bool()> offerHold_;
    std::function<float(const std::string&, float)> tuning_;
};

COLONY_API const char* letterKindName(LetterKind kind);
COLONY_API const char* incidentCategoryName(IncidentCategory category);

}  // namespace colony
