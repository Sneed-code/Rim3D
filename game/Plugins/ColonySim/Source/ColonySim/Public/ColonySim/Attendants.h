#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

struct GameTime;
class HealthSystem;
class JobSystem;
class MoodSystem;
class SocialSystem;
class StateHasher;
class Things;

// The concubine role (docs/design/concubines.md "The role"): a post in the colony a free adult woman is offered, takes or
// turns down by her own mind, and gives up whenever she likes. It opens a work type of its own: keeping people company, a
// massage, music, a drink poured, talking somebody down from a bad day. It is clothed service work that lifts mood, rest
// and work speed. Lovin has no part in it: nothing here starts, asks for or schedules any.

// On a woman who holds the role.
struct ConcubineRole {
    int64_t since = 0;
};

// On a woman who turned the offer down or gave the role up: she isn't offered it again before this game second.
struct RoleAnswer {
    int64_t nextOffer = 0;
};

// On whoever was looked after: when a visit may come again, and the lift to their work speed until it wears off.
struct Attended {
    int64_t nextVisit = 0;
    int64_t until = 0;
    float workSpeed = 1.0f;    // a new lift takes the place of an equal or weaker one, never adds to it
    int64_t nextMassage = 0;   // from when they are due the service that comes seldom (`everyDays`)
};

// One thing she does for people (AttendantRules.services).
struct AttendantService {
    DefId talk;                // the Interactions def that shows on the two (never rolled as small talk: weight 0)
    std::string name;
    int64_t seconds = 600;
    float moodBelow = -1.0f;   // for somebody whose mood is under this; -1: no matter
    float restBelow = -1.0f;   // for somebody whose rest is under this; -1: no matter
    bool atWork = false;       // may be done for somebody who works on meanwhile
    float rest = 0.0f;         // given at quality 1
    float joy = 0.0f;
    float workSpeed = 0.0f;
    float liftHours = -1.0f;   // how long the work speed lasts; -1: AttendantRules.liftHours
    bool steadyLift = false;   // the work speed is the same whoever does it; else it grows with her quality
    float everyDays = 0.0f;    // over 0: seldom, this many days apart for one person, and then before the others
    std::vector<DefId> seats;  // Things the one looked after goes to for it, the best first; none near: where they are
    bool sits = false;         // she takes any free chair near them herself
};

struct COLONY_API AttendantRules {
    bool present = false;
    std::string workType = "Concubine";
    // Whether she takes the role: base, plus her mood (0 to 1, from 0.5) and what she thinks of her fellow colonists on
    // average (from -1 to 1) by their weights, plus her traits. Never under `minMood`.
    float acceptBase = 0.5f;
    float acceptMood = 0.6f;
    float acceptOpinion = 0.8f;
    float minMood = 25.0f;
    std::vector<std::pair<std::string, float>> traits;
    float askAgainDays = 3.0f;
    // She gives it up on her own: under this mood, about this many days of it in the mean.
    float quitMood = 20.0f;
    float quitDays = 2.0f;
    // Quality of the work: base plus perLevel x Social.
    float qualityBase = 0.5f;
    float qualityPerLevel = 0.05f;
    float visitHours = 8.0f;       // between two visits to one person
    float liftHours = 6.0f;        // how long the work speed lasts
    float minOpinion = -10.0f;     // under this, on either side, they leave each other be
    float opinion = 3.0f;          // what the one looked after then thinks better of her
    float opinionDays = 3.0f;
    std::string opinionLabel = "looked after me";
    float xp = 40.0f;
    float seatRange = 30.0f;       // metres from the one looked after to a seat they go to for it
    float sitRange = 7.0f;         // metres from them to the chair she takes herself (sits)
    float inviteSeconds = 240.0f;  // how long the two may take to get there
    std::vector<std::pair<float, std::string>> thoughts;  // from this quality, this thought's trigger; lowest first
    std::vector<AttendantService> services;               // the first whose need is there, else any without one

    static AttendantRules read(const DefDatabase& defs);
};

class COLONY_API AttendantSystem {
public:
    AttendantSystem(Things& things, SocialSystem& social, HealthSystem& health, MoodSystem& mood, JobSystem& jobs,
                    const DefDatabase& defs, const GameTime& time, uint64_t seed);

    const AttendantRules& rules() const { return rules_; }
    AttendantRules& rules() { return rules_; }  // tests turn numbers
    void setEventLog(std::vector<Event>* events) { events_ = events; }

    bool hasRole(Entity pawn) const;
    // Why the role can't be offered to her now, in plain words; empty: it can. Her answer is her own.
    std::string offerReason(Entity pawn) const;
    float acceptChance(Entity pawn) const;
    // Offers it; she answers at once (an event). False, with the reason, if it can't be offered.
    bool offer(Entity pawn, std::string& error);
    // Gives it up, always and at once, with nothing held against her. False if she doesn't hold it.
    bool giveUp(Entity pawn, std::string& error);

    // The service `attendant` would do for `client` now (an index into rules().services), or -1.
    int serviceFor(Entity attendant, Entity client) const;
    // The same, for the one under way.
    bool stillWanted(Entity attendant, Entity client, int service) const;
    float quality(Entity attendant) const;
    // The service is done: what it gives.
    void finish(Entity attendant, Entity client, int service);
    float workSpeedFactor(Entity pawn) const;

    void step(int64_t now);
    void hashThing(Entity e, StateHasher& h) const;

private:
    bool clientOk(Entity attendant, Entity client) const;
    double unit(Entity pawn, uint64_t salt) const;
    void setRole(Entity pawn, bool on, const char* message);

    Things& things_;
    SocialSystem& social_;
    HealthSystem& health_;
    MoodSystem& mood_;
    JobSystem& jobs_;
    const GameTime& time_;
    uint64_t seed_;
    AttendantRules rules_;
    std::vector<Event>* events_ = nullptr;
};

}  // namespace colony
