#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class Def;
class DefDatabase;
class Sim;
class StateHasher;
struct Event;
struct GatheringCommand;
struct GatheringView;

// Feasts, weddings, the harvest supper and the colony's own yearly holidays (sneed 2026-12-24, docs/design/gatherings.md).
//
// One at a time. A day or a few hours ahead it goes in the book and the player gets a letter; they can call it off or put it
// off. Some hours before, the colonists carry meals and drink to the table and hang bunting on poles. Then everybody who is
// awake and free comes, and it runs through its acts: eating, vows, a dance. How it went depends on the food, who came, the
// place, the music and the weather, and one thing may go wrong. Nothing is held while anything else is going on, and nothing
// else is sent while one is held (Sim::homeBusy).
//
// What there is to hold is data: data/defs/Gatherings. The numbers are Rules/GatheringRules.json.

enum class GatherState : uint8_t {
    Planned,    // in the book
    Preparing,  // the table is laid, bunting goes up
    Underway,
    Clearing,   // over; the poles come down when its time is up
};
COLONY_API const char* gatherStateName(GatherState state);

// What everybody does for a while. The names are the data's, and the Motions defs' `acts`.
enum class GatherAct : uint8_t { Eat, Vows, Names, Dance, Throw, Splash, Mingle };
COLONY_API const char* gatherActName(GatherAct act);
COLONY_API bool gatherActFromName(const std::string& name, GatherAct& out);

enum class GatherRole : uint8_t {
    Guest,     // does what the act says
    Watcher,   // stands round and looks on
    Speaker,   // reads the names, marries the couple
    Couple,    // the two who marry
    Musician,  // plays on a chair, or the flute on its feet
    Juggler,   // three balls in the air, for the others to look at
};

enum class GatherOutcome : uint8_t { None, Sour, Flat, Good, Great };
COLONY_API const char* gatherOutcomeName(GatherOutcome outcome);

// Who stands where in this act.
struct GatherPlace {
    Entity who = kNoEntity;
    CellPos cell;
    float faceX = 0.0f;  // unit, map; 0, 0 where the chair decides
    float faceY = 0.0f;
    GatherRole role = GatherRole::Guest;
    Entity with = kNoEntity;  // the other one of a pair
    bool lead = false;
};

struct GatherFood {
    std::string def;  // Things
    int count = 0;
    bool human = false;  // cooked from people
};

struct Gathering {
    uint32_t id = 0;
    std::string kind;   // Gatherings defName
    std::string title;  // what the letters and the window call it
    GatherState state = GatherState::Planned;
    int64_t startAt = 0;
    int64_t until = 0;     // Underway: when the act ends; Clearing: when it is all gone
    int act = -1;          // index into the def's acts, -1 while they gather
    int delays = 0;        // days it was put off by trouble
    Entity a = kNoEntity;  // the couple
    Entity b = kNoEntity;
    Entity speaker = kNoEntity;  // who reads, marries or is honoured
    std::string guests;    // the faction asked, by defName; empty for none
    uint32_t visit = 0;    // their visit, once they are on the map
    Entity site = kNoEntity;  // the table or campfire
    CellPos floor;            // the open ground beside it
    std::vector<CellPos> poles;
    int polesUp = 0;
    int mealsWanted = 0;
    int drinksWanted = 0;
    std::vector<GatherFood> laid;
    int served = 0;        // meals eaten
    int hungry = 0;        // who found nothing left
    float taste = 0.0f;    // sum over meals eaten, 0 to 1 each
    int drunk = 0;         // drinks taken
    int wet = 0;           // act minutes spent out in the rain
    int music = 0;         // act minutes with music
    bool fed = false;      // the meal of this act has been eaten
    bool toasted = false;  // the player raised a cup
    std::vector<Entity> came;  // colonists, by id
    std::vector<GatherPlace> places;
    std::string mishap;    // GatheringRules `mishaps` key; empty for none
    std::vector<std::string> lines;  // what will be written down
};

// A line of the book.
struct PastGathering {
    uint32_t id = 0;
    std::string title;
    std::string kind;
    int64_t at = 0;
    GatherOutcome outcome = GatherOutcome::None;  // None: it never came to it
    int people = 0;
    int guests = 0;
    std::string faction;
    std::vector<std::string> lines;
};

struct GatheringState {
    uint32_t next = 1;
    std::vector<Gathering> book;  // by startAt, then id; only the first can be past Planned
    std::vector<PastGathering> past;  // the newest last
    // What the player wants held without being asked each time.
    bool holidays = true;
    bool weddings = true;
    bool harvest = true;
    bool guests = true;       // friends are asked to weddings, harvest suppers and holidays
    int64_t lastAt = -1;      // when the last one ended
    int64_t lastHarvest = -1;
    int picked = 0;           // crops brought in since the last harvest supper
    int lastHoliday = -1;     // day() the last holiday was put in the book for
    static constexpr size_t kPastKept = 40;
};

struct GatherActDef {
    GatherAct act = GatherAct::Mingle;
    int minutes = 30;
    std::string says;  // the letter-size line as it begins; {who} {other} {speaker}
};

struct GatherKind {
    std::string defName;
    std::string label;
    std::string when;    // "call", "wedding", "harvest", "holiday"
    std::string notice;  // the letter
    std::string about;   // the window
    int day = -1;        // holiday: day of the year, 0 to 59
    int startHour = 18;
    int minPeople = 3;
    float drinksEach = 1.0f;
    bool foodNeeded = true;
    std::vector<GatherActDef> acts;
};

struct GatherMishap {
    std::string key;
    float weight = 1.0f;
    float quality = 0.0f;
    std::string says;
};

// Numbers: data/defs/Rules/GatheringRules.json says where each comes from.
struct COLONY_API GatheringRules {
    bool present = false;
    int prepareHours = 6;
    int guestHours = 3;          // guests set off to arrive this long before
    int latestStartHour = 21;    // after this it is put off to the next day
    int giveUpDays = 2;
    int feastGapDays = 5;        // after any gathering
    int clearHours = 8;
    int gatherMinutes = 25;      // the walk there, before the first act
    int harvestGapDays = 20;
    int harvestPicked = 60;      // crops picked before a supper is held...
    int harvestPerPerson = 10;   // ...or this many each, whichever is more
    int larderPerPerson = 1;     // meals a gathering nobody asked for leaves in store for each
    float reachM = 120.0f;
    int mostPeople = 60;
    float hangSeconds = 90.0f;   // one pole
    float laySeconds = 20.0f;
    float joyPerHour = 0.4f;
    int polesWanted = 6;
    // Shares of the quality, adding up to 1.
    float foodShare = 0.35f, cameShare = 0.2f, placeShare = 0.2f, musicShare = 0.15f, drinkShare = 0.1f;
    float toastBonus = 0.1f, guestBonus = 0.05f, rainLoss = 0.25f;
    float weights[4] = {5.0f, 15.0f, 60.0f, 20.0f};  // Sour, Flat, Good, Great
    float mishapChance = 0.25f;
    std::vector<GatherMishap> mishaps;
    float coldFeetBelow = 55.0f;  // opinion of the other
    float coldFeetChance = 0.25f;
    float togetherOpinion = 6.0f, togetherDays = 20.0f;
    float peaceOpinion = 25.0f, peaceDays = 40.0f, peaceChance = 0.4f;
    float guestGoodwill[4] = {-4.0f, 0.0f, 3.0f, 6.0f};
    float insultGoodwill = -4.0f;
    float ownHolidayGoodwill = 4.0f;  // guests who are fed on a day their own people keep
    float inviteFrom = 10.0f;    // the least goodwill of those who come when asked
    std::vector<std::pair<std::string, int>> gifts;  // Things, how many

    static GatheringRules read(const DefDatabase& defs);
};

class COLONY_API GatheringSystem {
public:
    explicit GatheringSystem(Sim& sim);

    const GatheringRules& rules() const { return rules_; }
    GatheringRules& rules() { return rules_; }
    const std::vector<GatherKind>& kinds() const { return kinds_; }
    const GatherKind* kindOf(const std::string& defName) const;
    const GatheringState& state() const { return state_; }
    GatheringState& state() { return state_; }  // saves

    // A calendar second. `events`: this step's.
    void step(const std::vector<Event>& events);

    // ---- The player ----
    // Puts one in the book for the next evening it can be held (today if there is time to lay the table).
    bool plan(const std::string& kind, const std::string& guests, std::string& error);
    bool callOff(uint32_t id, std::string& error);
    bool putOff(uint32_t id, std::string& error);  // by a day
    bool invite(uint32_t id, const std::string& faction, std::string& error);  // empty: nobody
    bool place(uint32_t id, Entity site, std::string& error);  // which table or campfire
    bool toast(Entity pawn, std::string& error);
    bool option(const std::string& what, bool on);
    bool now(const std::string& kind, std::string& error);  // the developer menu: the table is laid at once

    // Why this can't be held now; empty when it can.
    std::string whyNot(const std::string& kind) const;
    std::vector<std::string> friendsToAsk() const;  // factions, the fondest first
    // How well the one under way goes, 0 to 1, and what of (the window).
    float quality(const Gathering& g) const;

    // ---- Others ----
    // Two have just agreed to marry: true when they wait for their wedding, false when they are married on the spot.
    bool engaged(Entity a, Entity b);
    // These two have a wedding in the book.
    bool promised(Entity a, Entity b) const;
    // People sit at the table, or guests are here for it: nobody sends anything now.
    bool holds() const;
    // The one being prepared, held or cleared away; null for none.
    const Gathering* current() const;
    // Where this pawn has been put in the act under way, or null.
    const GatherPlace* placeOf(Entity pawn) const;
    GatherAct actNow() const;
    // What a faction keeps on this day of the year (Customs defs), or empty.
    std::string factionHoliday(const std::string& faction, int dayOfYear) const;
    // The next holidays, days from now and kind.
    std::vector<std::pair<int, const GatherKind*>> holidaysAhead() const;
    // Food on the tables: which cell of which table, what.
    struct Plate {
        CellPos cell;
        std::string def;
    };
    std::vector<Plate> plates() const;

    // ---- Getting ready (GatherPrepJobs.cpp) ----
    bool wantsItem(Entity item) const;  // a meal or a drink the table still lacks
    int roomFor(const std::string& def) const;
    int lay(Entity item, int count);    // how many of them went on the table
    // The next pole nobody has put up, or false. `index` is what `hang` takes.
    bool poleToHang(int& index, CellPos& cell) const;
    bool hang(int index);

    bool apply(const GatheringCommand& command, std::string& error);
    void view(GatheringView& out) const;  // for drawing
    void hashState(StateHasher& h) const;

private:
    Sim& sim_;
    GatheringRules rules_;
    std::vector<GatherKind> kinds_;
    GatheringState state_;

    int64_t now() const;
    double unit(uint64_t salt, uint64_t who = 0) const;  // 0 to 1, from the seed, the gathering and the second
    Gathering* front();
    Gathering* find(uint32_t id);
    int people() const;
    bool danger() const;
    bool canCome(Entity pawn) const;
    std::string nameOf(Entity pawn) const;
    std::string factionLabel(const std::string& faction) const;
    std::string words(std::string text, const Gathering& g) const;
    int mealTier(const std::string& def) const;  // 0 to 3, -1 not a meal
    bool isDrink(const std::string& def) const;
    int mealsInStore() const;
    void letter(const Gathering& g, const std::string& text, bool good) const;
    Gathering* enter(Gathering g);
    int64_t eveningFor(const GatherKind& kind, int64_t from) const;
    bool chooseSite(Gathering& g, std::string& error) const;
    void chooseFloor(Gathering& g) const;
    void choosePoles(Gathering& g) const;
    std::vector<CellPos> seatsBy(const Gathering& g) const;
    std::vector<CellPos> openRound(CellPos centre, int from, int to) const;

    void planAhead();
    void prepare(Gathering& g);
    void bringGuests(Gathering& g);
    bool ready(Gathering& g);
    void beginAct(Gathering& g, int act);
    void seatEverybody(Gathering& g);
    void minute(Gathering& g);
    void eatUp(Gathering& g);
    void mishap(Gathering& g);
    void marry(Gathering& g);
    void finish(Gathering& g);
    void drop(Gathering& g, const std::string& why);
    void release(Gathering& g, const char* why);
    void giveBack(Gathering& g);
    std::vector<Entity> visitors(const Gathering& g) const;
    std::vector<Entity> guestsFree() const;  // colonists who can come, by id
    bool busy(std::string* why) const;
    std::string whenWords(int64_t at) const;
    void postpone(Gathering& g, const std::string& why);
    bool settle(Entity pawn, CellPos cell, int64_t until);
    void write(Gathering& g, const std::string& line) const;
    void close(Gathering& g, GatherOutcome outcome);
};

}  // namespace colony
