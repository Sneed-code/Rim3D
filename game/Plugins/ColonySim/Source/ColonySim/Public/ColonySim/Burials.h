#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;
class FuelSystem;
class HealthSystem;
class JobSystem;
class Map;
class MoodSystem;
class StateHasher;
class Things;
struct Event;
struct GameTime;

// The dead (docs/design/burials.md), on top of the burial places of Facilities.h: who goes in which grave, filling it in and
// digging it up, whose grave it is, funerals, visits, mass graves and pyres, and what the player wants done with a body.
//
// Grief comes only through bonds (decision 0011): whoever cared about the dead is written down when they die, and nobody
// else's mood ever changes because of a body, a burial or a funeral.
//
// All of it is for our own people (sneed 2026-12-22: "enemy deaths dont matter, or graves"; battles have hundreds of
// them). Nobody buries, burns, mourns or mentions an enemy or a stranger; their bodies are gone after two days. Only when
// the player orders it for one body does a hauler take that one to a grave or a pyre.

enum class MournTie : uint8_t { Friend, Lover, Spouse };
struct Mourner {
    Entity who = kNoEntity;
    MournTie tie = MournTie::Friend;
};

// On a dead person: when they died and who misses them. Written by the social system as they are mourned, because a
// marriage ends with a death.
struct DeathRecord {
    int64_t at = 0;
    std::vector<Mourner> mourners;  // by id
};

// What the player wants done with a body.
enum class BodyOrder : uint8_t {
    None,     // our own are buried; strangers lie until they are cleared away
    BuryNow,  // a stranger too
    Burn,     // a pyre or the crematorium only
    Leave,    // nobody touches it, and it isn't cleared away
};
struct BodyMark {
    BodyOrder order = BodyOrder::None;
};

// A line in the grave's book. It stays when the body itself is gone (a mass grave, a pyre).
struct BuriedPerson {
    std::string name;
    int age = 0;        // 0: not known
    bool own = false;   // of our colony
    int64_t died = 0;   // game seconds
    int64_t buried = 0;
    std::string cause;  // "blood loss"; empty if not known
    std::vector<Mourner> mourners;
    std::vector<std::string> missedBy;  // their names, as they were then
};

enum class FuneralState : uint8_t { None, Owed, Underway, Held, Missed };
enum class FuneralOutcome : uint8_t { None, Disgraceful, Lackluster, Good, Heartwarming };
COLONY_API const char* funeralOutcomeName(FuneralOutcome outcome);

// On every building of FacilityKind::Burial once it has been used, ordered or seen.
struct Grave {
    Entity reservedFor = kNoEntity;  // a dead person it is kept for
    bool closed = false;             // filled in
    bool wantClose = false;          // the player asked for a mass grave to be filled in, or a pyre to be lit
    bool wantOpen = false;           // to be dug up
    bool burning = false;            // a lit pyre
    double work = 0.0;               // game seconds of digging done on the job in hand
    std::vector<BuriedPerson> dead;  // oldest first
    FuneralState funeral = FuneralState::None;
    FuneralOutcome outcome = FuneralOutcome::None;
    int64_t funeralAt = 0;           // Owed: since when; Underway: when it ends; Held: when it was
};

// data/defs/Rules/BurialRules.json. The numbers and where they come from are in that file.
struct BurialRules {
    double strangerGoneHours = 48.0;   // a stranger's body is gone after this
    float strangerSeenM = 25.0f;       // not this near the player's own pawn, until twice as long
    int strangersPerMinute = 20;       // a big battle's dead go a few at a time
    double fillSeconds = 288.0;
    double digUpSeconds = 576.0;
    double lightSeconds = 60.0;
    double pyreWaitHours = 6.0;
    double funeralMinutes = 60.0;
    int funeralFromHour = 8;
    int funeralToHour = 19;
    double funeralGiveUpDays = 3.0;
    float funeralRadius = 80.0f;
    int fullAttendance = 10;
    float attendanceShare = 0.7f;
    float speakerShare = 0.3f;
    float guestOpinion = 10.0f;
    float outcomeWeights[4] = {5.0f, 15.0f, 60.0f, 20.0f};
    float speakerReachM = 6.0f;
    float layReachM = 2.5f;

    static BurialRules read(const DefDatabase& defs);
};

enum class GraveTask : uint8_t { None, Fill, DigUp, Light };

struct BurialLinks {
    const SocialSystem* social = nullptr;
    MoodSystem* mood = nullptr;
    FuelSystem* fuel = nullptr;
    std::vector<Event>* events = nullptr;
    std::function<void(Entity)> strip;         // lays a body's clothes and weapons beside it
    std::function<void(CellPos, int)> ash;     // ash on the ground
    std::function<void(Entity)> clear;         // takes a body off the map with all it carries
    std::function<void(Entity, Entity)> laid;  // a body has been laid in a burial place (Customs.h)
    std::function<bool()> danger;              // enemies are about: no funeral now
};

class COLONY_API Burials {
public:
    Burials(Things& things, Map& map, HealthSystem& health, JobSystem& jobs, Facilities& facilities, const DefDatabase& defs, const GameTime& time);
    void setLinks(BurialLinks links) { links_ = std::move(links); }
    BurialRules& rules() { return rules_; }
    const BurialRules& rules() const { return rules_; }

    void step();

    // ---- Who misses whom ------------------------------------------------------------------------
    // Called by the social system when a person has died, before their marriage ends. Strangers leave no record.
    void died(Entity dead, std::vector<Mourner> mourners);
    bool misses(Entity pawn, Entity dead) const;
    // Someone it cared about has lain unburied for more than a day (and nobody said to leave them).
    bool friendUnburied(Entity pawn) const;

    // ---- Burial places (asked by Facilities) ----------------------------------------------------
    const Grave* grave(Entity building) const;  // null while nothing has been done with it
    int capacity(Entity building) const;
    bool isPyre(Entity building) const;
    // Whether this place takes this body now.
    bool takes(Entity building, Entity body, std::string* why = nullptr) const;
    // Whether haulers may take this body away now.
    bool readyToBury(Entity body) const;
    // How much a hauler prefers this place for this body (metres it would walk further).
    float preference(Entity building, Entity body) const;
    // A mass grave or pyre keeps nothing but the names: the clothes and weapons come off beside it first.
    void beforeBuried(Entity building, Entity body);
    // The body is in: writes the grave's book; in a mass grave or on a pyre the body itself is gone afterwards.
    void buried(Entity building, Entity body);
    // A cremation bill takes animals; a person only when the player said to burn that body.
    bool keptFromFire(Entity body) const;
    // Whether this person would go to this grave to remember somebody.
    bool worthVisiting(Entity building, Entity pawn) const;
    void visited(Entity building, Entity pawn);

    // ---- Digging --------------------------------------------------------------------------------
    GraveTask task(Entity building) const;
    // A second of work by this pawn; true when it is finished.
    bool work(Entity building, double seconds, std::string& error);
    // The grave, near this pawn, for the body it has laid down by hand; kNoEntity for none. A stranger is let in too then.
    Entity graveInReach(Entity pawn, Entity body);

    // ---- Funerals -------------------------------------------------------------------------------
    bool startFuneral(Entity building, std::string& error);
    // Those who are at the graveside now.
    std::vector<Entity> atFuneral(Entity building) const;
    // 0 to 1: how many came of those who could, and who spoke.
    float funeralQuality(Entity building, const std::vector<Entity>& present) const;

    // ---- The panel: burial places and bodies ----------------------------------------------------
    std::vector<std::string> lines(Entity e) const;
    std::vector<FacilityAction> actions(Entity e) const;
    std::vector<Entity> candidates(Entity building) const;  // the bodies a grave can be kept for
    bool command(Entity e, const std::string& action, Entity pawn, std::string& error);

    void hashThing(Entity e, StateHasher& h) const;

private:
    Grave& graveOf(Entity building);
    BodyOrder orderOf(Entity body) const;
    int64_t diedAt(Entity body) const;
    double num(Entity building, const char* field, double fallback) const;
    std::string nameOf(Entity pawn) const;
    void note(Entity building, Entity who, const std::string& text) const;
    bool canCome(Entity pawn) const;
    bool ownBody(Entity body) const;
    std::vector<Entity> guests(Entity building, bool freeOnly) const;
    void endFuneral(Entity building, Grave& g);
    void stepFunerals();
    void stepPyres();
    void burnOut(Entity building);
    void clearStrangers();

    Things& things_;
    Map& map_;
    HealthSystem& health_;
    JobSystem& jobs_;
    Facilities& facilities_;
    const DefDatabase& defs_;
    const GameTime& time_;
    BurialRules rules_;
    BurialLinks links_;
};

// "day 12 of the dry season, 6651": how dates read on a grave.
COLONY_API std::string graveDate(int64_t seconds);

}  // namespace colony
