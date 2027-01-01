// The people of the big city (docs/design/city-rooms.md, garrison.md): who works in its shops, offices and workshops and lives in its
// open homes, by the hour of the day, and the garrison's guards with their watches, posts and patrols. They are pawns of the
// city's visits (Trade.h); this says where each of them is wanted and what it is seen doing there, and what guards do about
// raiders, monsters and strangers in rooms that aren't for them.
#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;
class FighterSystem;
class HealthSystem;
class Map;
class StateHasher;
class Things;
class TradeSystem;
struct GameTime;
struct Visit;

// The numbers (CityLifeRules in data/defs/Rules). All ours. Seconds are game seconds: 30 to a real one.
struct COLONY_API CityLifeRules {
    struct Kind {
        std::string kind;  // PawnKinds
        int count = 0;
    };
    bool present = false;
    int workers = 44;          // the city's people who work or live in the open rooms, on top of CityRules `people`
    int keepers = 8;           // ...and on top of those, who keep the other races' stalls
    float nearM = 110.0f;      // rooms this near to the player's people are filled first
    float farM = 170.0f;       // somebody this far from all of them may be moved to a room nearer by
    float hideM = 35.0f;       // ...one no nearer than this
    std::vector<Kind> guards;  // the garrison; in order they fill the watches
    int watches = 3;
    int patrolWait = 240;      // how long a patrol stands at each corner
    float alarmM = 75.0f;      // an enemy this near to the garrison's middle calls everybody out
    float streetM = 45.0f;     // ...this near to a guard, that guard
    float leashM = 55.0f;      // how far they go after one
    int quietSeconds = 900;    // no enemy for so long: back to their posts
    int trespassSeconds = 600; // a stranger in a closed room is told to go; still there after this, it costs
    float trespassGoodwill = -4.0f;
    int recruitHours = 24;     // one of the fallen is replaced after this
    static CityLifeRules read(const DefDatabase& defs);
};

// Every field is saved (section "cityLife").
struct CityPerson {
    Entity pawn = kNoEntity;
    int work = -1;  // in the places it works at (the city's `posts`)
    int home = -1;  // the room it lives in
    int nth = 0;    // ...with others: which of them it is
};

struct CityGuardUp {   // one who has taken up arms
    Entity pawn = kNoEntity;
    int64_t until = 0;
};

struct CityLifeState {
    uint32_t visit = 0;     // the city's people; 0 before they were given anything to do
    uint32_t garrison = 0;  // the garrison's
    std::vector<CityPerson> people;
    std::vector<Entity> guards;  // by place in the garrison; none: fallen, not replaced yet
    std::vector<CityGuardUp> up;
    int64_t alarmUntil = 0;
    int64_t recruitAt = 0;
    int leg = 0;            // the patrol's corner
    int64_t legAt = 0;      // when it got there; 0 on the way
    int area = -1;          // the closed room somebody is in
    int64_t areaSince = 0;
    int64_t finedAt = 0;
    Entity challenger = kNoEntity;  // the guard who walks up to them
    Entity stranger = kNoEntity;
};

// What somebody is seen doing, standing at its place (Sim::addMotions).
struct CityPose {
    std::string act;
    float x = 0.0f;
    float y = 0.0f;
    float faceX = 0.0f;
    float faceY = 0.0f;
    float seatM = 0.0f;
};

class COLONY_API CityLife {
public:
    CityLife(Things& things, Map& map, TradeSystem& trade, FighterSystem& fighters, HealthSystem& health, const DefDatabase& defs, const GameTime& time);

    void setEventLog(std::vector<Event>* log) { events_ = log; }
    const CityLifeRules& rules() const { return rules_; }
    const CityLifeState& state() const { return state_; }
    void setCity(const CityGround& city);  // not saved: the city's ground gives it again
    // One step. True when somebody took up arms or laid them down: whose side they are on has to be worked out again.
    bool step();
    // Whether this one is at work, at home or on duty: it doesn't wander about (TradeSystem::wander).
    bool kept(Entity pawn) const;
    // Its place now is reached and it does what one does there.
    bool pose(Entity pawn, CityPose& out) const;
    // Guards of this faction are fighting something else than the player: they are on the player's side meanwhile (Sim::refreshAllies).
    bool standsTo(const std::string& faction) const;
    // A garrison guard's watch (0 to `watches`), and whether it is on duty at that hour; -1 for anybody else.
    int watchOf(Entity pawn) const;
    bool onDuty(int watch, int hour) const;
    bool restore(CityLifeState state, std::string& error);
    void hashState(StateHasher& h) const;

private:
    struct Room {
        float x = 0.0f;
        float y = 0.0f;
        std::vector<int> work;  // in work_
        std::vector<int> home;  // in home_
        int beds = 0;
        std::string race;       // a stall: only somebody of this race works here, and nobody of them anywhere else
    };
    const CrowdPlace* placeOf(const CityPerson& p, int hour) const;
    const CrowdPlace* placeOf(size_t guard, int hour) const;
    const CrowdPlace* placeNow(Entity pawn) const;
    void openCity(const Visit& visit);
    bool openGarrison();
    void people(const Visit& visit, int hour);
    void keepers(const Visit& visit, bool now);
    const std::string& raceOf(const CityPerson& p) const;  // whose stalls it keeps; empty: none
    void garrison(int hour);
    void patrol(int hour);
    void trespass(int hour);
    void recruit(int hour);
    bool alarms();
    bool raise(Entity pawn, CellPos at);
    bool lower(Entity pawn);
    bool settle(CityPerson& p, int hour, const std::vector<CellPos>& from, float least, float most);
    void send(Entity pawn, CellPos goal);
    void stand(Entity pawn, const CrowdPlace& place);  // puts it there at once
    bool usable(Entity pawn) const;
    std::vector<CellPos> playersPeople() const;
    void letter(const std::string& text, Entity about, int kind) const;
    const Visit* visitOf(uint32_t id) const;

    Things& things_;
    Map& map_;
    TradeSystem& trade_;
    FighterSystem& fighters_;
    HealthSystem& health_;
    const DefDatabase& defs_;
    const GameTime& time_;
    std::vector<Event>* events_ = nullptr;
    CityLifeRules rules_;
    std::vector<Room> rooms_;
    std::vector<CrowdPlace> work_;
    std::vector<CrowdPlace> home_;
    std::vector<CrowdPlace> posts_;   // the garrison's, by what they are for
    std::vector<CrowdPlace> patrol_;
    std::vector<CrowdPlace> mess_;
    std::vector<CrowdPlace> drill_;
    std::vector<CrowdPlace> rest_;
    std::vector<CrowdPlace> bunks_;
    std::vector<district::GuardedArea> guarded_;
    CellPos middle_{-1, -1, 0};
    std::vector<size_t> roster_;  // Kind of each guard
    CityLifeState state_;
    std::string error_;
};

}  // namespace colony
