#pragma once

// What a town's people are seen doing in the hours their work leaves (docs/design/town-ai.md "A town you can watch"):
// a smith at the anvil, a shopkeeper behind the counter, someone sweeping their own doorstep, two who stop to talk, a
// guard at the gate. The TownLife def lists the chores; this picks one for a resident whose job is over and works it
// (JobType::TownChore). It makes nothing and uses nothing up: what the town lives on is still done by the job system's
// own work (sowing, cooking, hauling, building) and the town brain. Every pick is a pure function of the town, the
// resident and the game second, so nothing here is saved but the job itself.

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace colony {

struct GameTime;
struct Job;
struct Town;
struct TownResident;
struct TownSite;
struct TownWorker;
class JobSystem;
class Map;
class Rooms;
class Things;
class TownBrain;
class Weather;

// Where a chore is done.
enum class ChorePlace : uint8_t { Thing, Seat, Open, Door, Beast, Field, Post, Path, Person, Guest, Beside, Wall, With };
// Which side of a thing one stands at.
enum class ChoreSide : uint8_t { Any, Front, Back };
// When it may be done, a bit each: in a work hour, on guard, in the free hours, awake at night.
inline constexpr uint8_t kChoreWork = 1;
inline constexpr uint8_t kChoreGuard = 2;
inline constexpr uint8_t kChoreRelax = 4;
inline constexpr uint8_t kChoreNight = 8;
// Two who do something together stand face to face this many game seconds before it begins, so that they start as one.
inline constexpr int64_t kTownTogetherSeconds = 20;
inline constexpr uint8_t kChoreStartled = 16;  // and nothing else: a shot was heard (Town::startledUntil)

// One line of the TownLife def's `chores`.
struct TownChore {
    std::string id;
    uint32_t roles = 0;  // a bit per TownRole; 0: anybody
    ChorePlace place = ChorePlace::Thing;
    ChoreSide side = ChoreSide::Any;
    std::vector<DefId> things;
    std::vector<std::string> purposes;  // in or beside buildings with one of these purposes ...
    uint32_t kinds = 0;                 // ... or of one of these TownSiteKinds; neither: anywhere in town
    std::vector<std::string> styles;    // only these peoples; none: all
    std::string act;                    // the motion (Motions `acts`); empty: just standing there
    float minutesFrom = 10.0f;
    float minutesTo = 20.0f;
    int hourFrom = 0;
    int hourTo = 24;
    float weight = 1.0f;
    uint8_t when = kChoreWork;
    int most = 0;        // at once in the whole town; 0: any number
    int needs = -1;      // the chore somebody must be busy with (its index)
    bool home = false;   // at their own house only
    bool dry = false;    // not in the rain
    bool share = false;  // several may use one thing
    bool wary = false;   // only in a town that mistrusts the colony
    // A chore for two (ChorePlace::With): somebody of the town who is at one of these (their indices) is joined in it.
    std::vector<int> with;
    bool across = false;  // on the far side of what the other one works at; else by `side`: right before them, behind them, or anywhere beside them
    int out = 1;          // this many cells off
    bool leads = false;   // the one who comes is the lead of the motion for two, else its partner
    int rounds = 0;       // it lasts this many times its motion instead of `minutes`
    int then = -1;        // the chore that follows at once (its index), by the same one
    std::string load;     // what is carried on the way there (a Motions `when`, drawn over the walk)
};

struct COLONY_API TownLifeRules {
    bool present = false;
    std::vector<TownChore> chores;
    std::vector<float> tradeFirst;  // by TownRole
    float relaxFirst = 0.5f;
    float buildersFirst = 0.15f;
    float farMetres = 220.0f;
    float farTimes = 4.0f;
    float talkMetres = 25.0f;
    float waryBelow = 0.0f;
    float waryNear = 3.0f;
    float waryFar = 9.0f;
    int sightMetres = 35;
    int sightSeconds = 5;
    int startledMetres = 60;     // a shot, a blast or a blow this near the town's edge ends every chore
    int64_t startledSeconds = 900;
    std::map<std::string, int> hoursLater;  // by style
    // Repairs (SimTownLife.cpp)
    uint32_t builders = 0;  // a bit per TownRole
    float sitesPerBuilder = 1.0f;
    int sitesMost = 10;
    int lookAhead = 60;
    int hitPointsPerUnit = 40;
    float workPerHitPoint = 3.0f;
    std::map<std::string, std::string> materials;  // by the thing's `visual.sound.material`
    std::string otherwise = "WoodLog";
    int buyHour = 7;
    float buyShare = 0.4f;
    // Away
    int64_t awayAfterSeconds = 3600;
    float awayWorkShare = 0.35f;
    float awaySecondsPerHitPoint = 42.0f;
    int awayTidyHours = 24;

    static TownLifeRules read(const DefDatabase& defs);
};

class COLONY_API TownLife {
public:
    TownLife(Things& things, Map& map, JobSystem& jobs, const Weather& weather, Rooms& rooms, const DefDatabase& defs,
             const GameTime& time, uint64_t seed);

    const TownLifeRules& rules() const { return rules_; }
    TownLifeRules& rules() { return rules_; }  // tests turn numbers
    // The towns (none until one is stamped), and whether a faction mistrusts the colony.
    void setTowns(std::function<const TownBrain*()> towns) { towns_ = std::move(towns); }
    void setWary(std::function<bool(const std::string& faction)> wary) { wary_ = std::move(wary); }
    // How many game seconds the motion for an act lasts, `two`: the one for two (0: none), for chores counted in rounds.
    void setLengths(std::function<int64_t(const std::string& act, bool two)> lengths) { lengths_ = std::move(lengths); }

    // A chore for a town's worker now. `first`: asked before its real work, so only as often as its role puts its own
    // trade first; else whatever fits. False: none.
    bool think(Entity pawn, Job& out, bool first);
    // The chore under way still makes sense (its thing stands, the hour is right).
    bool fits(Entity pawn, const Job& job, std::string& why) const;
    // One game second of it, at its place. True: over.
    bool work(Entity pawn, Job& job);
    const TownChore* chore(const Job& job) const;
    int indexOf(const std::string& id) const;  // -1: none
    // How many game seconds a chore for two has been under way: below 0 the two still line up (kTownTogetherSeconds).
    int64_t since(const Job& job) const;
    // A town got new pieces: look again what stands where.
    void changed() { places_.clear(); }

private:
    struct Places {
        std::vector<std::vector<Entity>> things;  // by chore: what it may be done at (a Thing or Seat), sorted
        std::vector<Entity> homeSeats;            // every seat of the town
    };

    const Places& placesOf(const Town& t);
    const Town* townOf(Entity pawn, const TownResident*& resident) const;
    uint8_t whenNow(const TownResident& r) const;
    int hourOf(const Town& t) const;
    bool hoursFit(const Town& t, const TownChore& c) const;
    bool inPlace(const TownSite& s, const TownChore& c) const;
    bool somebodyNear(const Town& t) const;
    int64_t lasts(const TownChore& c) const;
    bool standable(Entity pawn, const TownWorker& at, CellPos c) const;
    bool standBeside(Entity pawn, const TownWorker& at, const CellRect& rect, const struct Footprint* print, ChoreSide side, CellPos& out) const;
    bool ringCell(Entity pawn, const TownWorker& at, CellPos centre, int nearest, int furthest, uint64_t salt, CellPos& out) const;
    bool find(Entity pawn, const Town& t, const TownResident& r, const TownWorker& at, int index, uint64_t salt, Job& out);
    bool talks(Entity a, Entity b, int64_t until);
    uint64_t roll(const Town& t, const TownResident& r, uint64_t salt) const;

    Things& things_;
    Map& map_;
    JobSystem& jobs_;
    const Weather& weather_;
    Rooms& rooms_;
    const DefDatabase& defs_;
    const GameTime& time_;
    uint64_t seed_;
    TownLifeRules rules_;
    DefId chat_;
    DefId deepTalk_;
    int64_t showSeconds_ = 120;
    std::function<const TownBrain*()> towns_;
    std::function<bool(const std::string&)> wary_;
    std::function<int64_t(const std::string&, bool)> lengths_;
    std::map<Entity, std::pair<int, int64_t>> next_;  // whose chore just ended: what follows it, and when that was
    std::map<uint32_t, Places> places_;
};

}  // namespace colony
