#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class Def;
class Rng;
class Sim;
struct Quest;

// Quests that use the world (docs/design/world-quests.md): "errands". A Quests def of the kind Errand is a job (rescue,
// salvage, hunt...) made of steps; what fills it in is drawn when it is offered: who asks, where, who is in the way, what is
// carried, the pay, and a twist that puts a choice in front of the player on the way. Every one ends in a choice too, and
// what a choice does is a list of effects in the data. All the words are in data/defs/QuestTexts, so they can be swapped as
// a whole; a quest keeps only what was drawn and is worded when it is looked at.

// Somebody a quest is about, who isn't one of the colony's own: made from `seed`, but with this name.
struct GuestInfo {
    uint64_t seed = 0;
    std::string first;
    std::string nick;
    std::string last;
    bool female = false;
    uint32_t quest = 0;
};

// On that person wherever they are (it goes with them from map to map). Saved.
struct QuestGuest {
    uint32_t quest = 0;
    bool leaving = false;  // on the way off the map, for good
    int64_t since = 0;     // when they set off
};

// The head of a faction the story is about (`chief` of its Factions def, docs/design/story.md): on that person, dead or alive,
// whether they were met at home in their village or came along on a raid. Saved.
struct StoryChief {
    std::string faction;     // Factions defName
    bool headTaken = false;  // off the body, by the player's people
};

// How near she comes to speak to one of them: a counter or a desk may stand between.
inline constexpr float kStoryTalkM = 3.4f;

// Somebody of the city a chapter of the story is about (`cast` of its Quests def, StoryCity.cpp): they stand where the city keeps a
// place for them (CityGround::cast), nobody can hurt them, and they have no part in any fight. Saved.
struct StoryPerson {
    std::string key;
    bool talked = false;  // the main character has spoken to them, and the quest hasn't looked yet
    bool bound = false;   // tied up and searched (StoryMission.cpp): lies where put, is carried on the back, sits where seated
};

// Makes `pawn` its faction's chief when it is of that kind (`chief.kind`): its name, and the mark.
COLONY_API void markChief(entt::registry& reg, Entity pawn, const Def* faction, const std::string& kind);

// What was drawn for one errand. Every field is saved.
struct Errand {
    uint64_t seed = 0;         // picks between ways to say a thing
    std::string giver;         // Factions defName; empty for a stranger
    std::string foe;           // whose guards or raiders; empty for nobody
    std::string placeKey;      // its place, as the site system knows it; empty for a job without one
    std::string placeKind;     // SiteKinds defName
    int town = -1;             // the tile of the settlement it is about
    std::string cargo;         // Things defName
    int cargoCount = 0;
    GuestInfo guest;           // seed 0 for none
    bool guestOut = false;     // the guest is with the colony's people (came in, or was set free)
    std::string twist;         // ErrandTwists defName; empty when there is none, or it is behind them
    int64_t twistAt = 0;       // told at this game second (0: by what happens)
    std::string decision;      // what waits for an answer: "" nothing, "twist", "ending"
    int64_t decideBy = 0;      // then its first option is taken
    float payFactor = 1.0f;    // changed by twists
    float goodwill = 0.0f;     // what the asker's side will think of it
    std::string ending;        // the option it ended with (or "late", "lost", "dropped")
    int chain = 0;             // how many errands of the same people led to this one
    std::vector<std::pair<std::string, std::string>> words;  // slot, text
};

// Raiders a choice brings down on the colony later.
struct ErrandRaid {
    std::string faction;
    float share = 1.0f;  // of the colony's own raid points on the day
    int64_t at = 0;
};

// Another job from the same people later.
struct ErrandDue {
    std::string job;    // Quests defName; empty for any
    std::string giver;
    int town = -1;
    int chain = 0;
    int64_t at = 0;
};

// What a place asked for by an errand is called.
struct ErrandPlace {
    std::string key;
    std::string name;
};

struct ErrandOption {
    std::string id;
    std::string label;
    std::string does;    // what comes of it, in plain words made from its effects
    std::string whyNot;  // empty when it can be chosen now
};

class COLONY_API ErrandSystem {
public:
    explicit ErrandSystem(Sim& sim) : sim_(sim) {}

    // Whether this job could be offered now: a world, and what it needs within reach.
    bool canOffer(const Def& job) const;
    // Draws everything for a new offer. False, with a reason, when it can't be made up after all.
    bool draw(Quest& quest, const Def& job, const ErrandDue* again, std::string& error);
    bool accept(Quest& quest, std::string& error);
    // The player's answer to the choice in front of them (an ErrandOption's id).
    bool choose(Quest& quest, const std::string& option, std::string& error);
    // Gives an accepted errand up: as if its time had run out.
    bool abandon(Quest& quest, std::string& error);
    // It is over with no mark against anybody (dev tools).
    void drop(Quest& quest) { failed(quest, "gone"); }
    void step(Quest& quest);
    // Raids and jobs that are due, and guests walking off.
    void stepAll();

    // ---- Words ------------------------------------------------------------------------------------
    std::string title(const Quest& quest) const;
    std::string offerText(const Quest& quest) const;
    std::string giverName(const Quest& quest) const;
    // What is asked now: the choice waiting, or how it ended.
    std::string nowText(const Quest& quest) const;
    std::string stepLabel(const Quest& quest, size_t step) const;
    int stepNeed(const Quest& quest, const std::string& goal) const;
    std::string placeName(const std::string& key) const;  // empty when no errand asked for it
    std::vector<ErrandOption> options(const Quest& quest) const;
    // A line of QuestTexts ("job.offer"): one of its ways to say it, with the quest's words put in. Empty when there is none.
    std::string line(const Quest& quest, const std::string& path) const;

    // Where the quest's guest is: the sim whose map or caravan they are with. False when they are nowhere (dead and gone).
    struct GuestAt {
        Sim* map = nullptr;
        Entity pawn = kNoEntity;
        int tile = -1;         // the world tile, on a map or with a caravan standing there; -1 on the road
        bool onMap = false;
        bool dead = false;
    };
    bool findGuest(uint32_t quest, GuestAt& out) const;

private:
    struct Town {
        int tile = -1;
        std::string faction;
        std::string name;
        int hops = 0;
    };
    Sim& sim_;

    const Def* job(const Quest& quest) const;
    const Def* rules() const;
    const Def* texts() const;
    int64_t now() const;
    std::vector<Town> townsNear(int most) const;
    void word(Quest& quest, const std::string& slot, const std::string& text) const;
    std::string fill(const Quest& quest, std::string text) const;
    std::string pickLine(const std::string& path, Rng& rng) const;
    void setPay(Quest& quest, float value, Rng& rng) const;
    void setPrize(Quest& quest, const Def& job, float value, Rng& rng) const;
    float tuned(const std::string& key) const;  // a knob of the tuning menu (QuestTuning.h)
    std::string pickOften(const std::string& knob, const std::vector<std::string>& from, Rng& rng) const;
    double effectChance(const Def& def, const std::string& effect) const;
    float effectGoodwill(const Quest& quest, const Def& def, const std::string& effect) const;
    int effectXp(const Def& def, const std::string& effect) const;
    void drawTwist(Quest& quest, const Def& job, Rng& rng) const;
    float payValue(const Quest& quest) const;
    int silverWorth(const Quest& quest, double share) const;
    std::string payText(const Quest& quest, float factor) const;
    std::string countText(const std::string& thing, int count) const;

    // The options of the choice now open: the def they are in and the path of the list.
    const Def* optionList(const Quest& quest, std::string& path) const;
    std::string whyNot(const Quest& quest, const Def& def, const std::string& effects) const;
    std::string tell(const Quest& quest, const Def& def, const std::string& effects) const;
    void apply(Quest& quest, const Def& def, const std::string& effects);
    void open(Quest& quest, const char* which);
    void end(Quest& quest, bool well, const std::string& ending);
    void failed(Quest& quest, const std::string& how);
    int stepHave(Quest& quest, const std::string& goal, size_t step);
    void letter(const Quest& quest, const std::string& text, bool good) const;

    // Goods and people.
    int cargoAtHome(const Quest& quest) const;
    int cargoAtTown(const Quest& quest) const;
    int takeCargo(const Quest& quest, int count);
    int takeFrom(Sim& map, const std::string& thing, int count, int tile);
    void guestLeaves(const Quest& quest);
    void removePawn(Sim& map, Entity pawn);
    bool markPlace(const Quest& quest, const std::string& key, Rng& rng);
    void nameplace(const std::string& key, const std::string& name);
};

}  // namespace colony
