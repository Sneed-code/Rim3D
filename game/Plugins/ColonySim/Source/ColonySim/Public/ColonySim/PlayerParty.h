#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/JobType.h"

#include <entt/entity/registry.hpp>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class AircraftSystem;
class CombatSystem;
class DefDatabase;
class FighterSystem;
class HealthSystem;
class JobSystem;
class Map;
class PawnCarrier;
class RidingSystem;
class Rooms;
class StateHasher;
class Things;
struct Event;
struct GameTime;

// The player's party (sneed 2027-01-01, docs/design/party.md): people who go along with the player's character and help by
// themselves. Nobody orders them about: they follow, do what the player is doing (dig where he digs, fell where he fells,
// carry what lies about), fight when there is a fight, look after the hurt, ride when he rides, keep low when he does. Not
// drafting, which stays what it was. Any number of them.
//
// Who is in it is a part on the pawn (PartyMember), so it goes with the pawn from map to map and stays on it when it dies.
// On the colony's own map they live their normal lives until the player calls them (PartyState::called); everywhere else they
// are always with him, unless he told them to wait. Sim::party() is the one list of them all, on whatever map.
//
// Each map's Sim has one of these. The colony's tells the others who leads and where he went (PartyLead, every step).

enum class PartyOrder : uint8_t { With, Wait };

struct PartyMember {
    bool in = false;                      // in the party (false: only in a group, or about to be dropped)
    PartyOrder order = PartyOrder::With;  // Wait: stays round `post` until told to come
    uint16_t groups = 0;                  // the quick groups it is in, bit 0 for group 1 to bit 8 for group 9
    CellPos post;
    // What PlayerParty last made of it. Saved, so that a loaded game goes on the same.
    bool with = false;    // goes with the player now: its jobs come from the party, not from the work list
    bool low = false;     // keeps low: the player is creeping
    bool ride = false;    // in a saddle or a seat for as long as the player is
    bool fight = false;   // has the Fighter the party gave it
    bool behind = false;  // in a fight that isn't for it: behind the others
    uint8_t hurry = 0;    // 0 its everyday pace, 1 running, 2 as fast as it can
    uint16_t slot = 0;    // its place round the player
    CellPos to{-1, -1, 0};      // where that is now
    CellPos mark{-1, -1, 0};    // the rock or plant it marked for itself, as the player's hand would
    Entity carry = kNoEntity;   // the downed friend it is going to pick up
};

// Whether a pawn goes with the player now: everything else that gives people things to do leaves it to the party.
inline bool partyWith(const entt::registry& reg, Entity pawn) {
    const PartyMember* m = reg.valid(pawn) ? reg.try_get<PartyMember>(pawn) : nullptr;
    return m != nullptr && m->in && m->with;
}

// The numbers (Rules/PartyRules). RimWorld has no party: all ours.
struct PartyRules {
    int thinkEvery = 15;           // steps between two looks at where everybody belongs
    float spacing = 1.6f;          // metres between people standing round the player
    float behindM = 2.5f;          // their middle is this far behind him while he walks
    float settleM = 7.0f;          // he has to go this far from where he was busy for them to drop their work and follow
    float settleSeconds = 2.0f;    // real seconds in one place before they look for something to do
    float workRadius = 24.0f;      // metres round him they work in
    float markRadius = 30.0f;      // and in which the player's own marks (mine, cut) are theirs to do first
    float digRadius = 9.0f;        // rock without a mark they dig, round the rock he digs
    float veinRadius = 18.0f;      // ore of the kind he digs
    float treeRadius = 26.0f;      // trees and plants of the kind he cuts
    int pillarEvery = 6;           // under a mountain every sixth rock each way stays, so that the roof does
    float copySeconds = 25.0f;     // real seconds they go on with what he last did while he stays there
    float runBehind = 7.0f;        // this far behind they run...
    float sprintBehind = 22.0f;    // ...and sprint
    float sightM = 50.0f;          // enemies this near him who know of somebody are a fight
    float waitSightM = 30.0f;      // the same for somebody waiting
    float attackSeconds = 8.0f;    // real seconds after his last shot or blow in which he is attacking
    float attackM = 80.0f;         // enemies this far from him are then theirs as well
    float calmSeconds = 5.0f;      // real seconds without a fight before they go back to what they did
    float fightLeash = 16.0f;      // metres from their place round him they go in a fight, more the bigger the party
    float waitLeash = 9.0f;
    float behindFightM = 16.0f;    // who doesn't fight keeps this far behind him
    float mountM = 30.0f;          // mounts and seats this near are theirs when he rides
    float carryM = 120.0f;         // a downed friend this near is carried along when he goes on
    float trapM = 45.0f;           // in a place with somebody's traps this near they walk in his footsteps
    static PartyRules read(const DefDatabase& defs);
};

// What one map keeps of it (saved, section "party").
struct PartyState {
    bool called = false;   // the colony's alone: at home too they are with the player
    std::vector<CellPos> trail;  // where he walked lately, oldest first
    bool camped = false;
    float campX = 0.0f;    // the place he is busy at
    float campY = 0.0f;
    int campLevel = 0;
    int64_t campAt = 0;    // steps
    int64_t attackAt = -1000000;  // his last shot or blow
    int64_t fightAt = -1000000;   // the last step there was a fight for them
    bool fighting = false;
    JobType copy = JobType::None;  // what he did last, where, on what and when
    std::string copyDef;
    std::string copyWork;
    CellPos copyCell;
    int64_t copyAt = -1000000;
};

// Who leads, as this map sees it. Not saved: the colony's sim says it at the start of every step.
struct PartyLead {
    Entity pawn = kNoEntity;  // the player's character, if it is on this map
    bool home = false;        // this is the colony's map
    bool called = false;
    bool over = false;        // he went over the line to the next tile: that way, this map's metres
    float overX = 0.0f;
    float overY = 0.0f;
    bool rides = false;       // and in a saddle or at a wheel: they take what stands about too
    bool operator==(const PartyLead&) const = default;
};

// What a member does now (JobSystem::partyStep).
enum class PartyDo : uint8_t {
    Follow,  // go to PartyMember::to and nothing else
    Near,    // work near the player, else stand there
    Stay,    // waits at its post: looks after itself and the hurt there
    Sit,     // on a seat or in a saddle: nothing
};

// What the player is doing with his hands, for who can do the same.
struct PartyCopy {
    JobType type = JobType::None;
    DefId def;       // the rock, ore or plant
    DefId workType;
    CellPos cell;
};

class COLONY_API PlayerParty {
public:
    PlayerParty(Things& things, Map& map, HealthSystem& health, JobSystem& jobs, FighterSystem& fighters, CombatSystem& combat,
                RidingSystem& riding, AircraftSystem& aircraft, PawnCarrier& carrier, Rooms& rooms, const DefDatabase& defs,
                const GameTime& time);
    PlayerParty(const PlayerParty&) = delete;
    PlayerParty& operator=(const PlayerParty&) = delete;

    const PartyRules& rules() const { return rules_; }
    PartyState& state() { return state_; }
    const PartyState& state() const { return state_; }
    const PartyLead& lead() const { return lead_; }
    void setLead(const PartyLead& lead) { lead_ = lead; }

    // Whether a pawn of this map can be in it at all: one of the player's own people or machines. False with the reason.
    bool fits(Entity pawn, std::string& why) const;
    bool join(Entity pawn, std::string& why);
    void leave(Entity pawn);
    void setOrder(Entity pawn, PartyOrder order);
    void setGroup(Entity pawn, int group, bool on);  // 1 to 9

    // Every step, before the squads and the fighters; `from`: the step's first event.
    void step(const std::vector<Event>& events, size_t from);

    // For the job system.
    PartyDo todo(Entity pawn) const;
    bool busyHere() const;                     // the player has been in one place long enough to work round it
    void centre(float& x, float& y) const;     // of that place
    bool careful() const { return careful_; }  // in his footsteps only
    PartyCopy copying() const;
    // A way to PartyMember::to in his footsteps or straight, if there is one without asking the pathfinder.
    bool route(Entity pawn, CellPos to, std::vector<CellPos>& path) const;
    // The nearest rock or plant of the kind the player is at which `pawn` could take and nobody has: marked for it.
    bool pickLike(Entity pawn, const PartyCopy& copy, CellPos& out);

    // Whether a mark was made or taken away since this was last asked (Unreal draws them).
    bool takeMarksChanged() { return std::exchange(marksChanged_, false); }

    void hashThing(Entity e, StateHasher& h) const;
    void hashState(StateHasher& h) const;

private:
    void noteLeader(const std::vector<Event>& events, size_t from);
    void think();
    void places(const std::vector<Entity>& members);
    bool placeFor(Entity pawn, int slot, CellPos& out) const;
    void fights(const std::vector<Entity>& members);
    void seats(const std::vector<Entity>& members);
    void carries(const std::vector<Entity>& members);
    void dropMarks(const std::vector<Entity>& members);
    void letGo(Entity pawn, PartyMember& m);
    bool fightsFor(Entity pawn) const;  // able and armed, and not one to run
    bool following(const PartyMember& m) const;
    int64_t steps(float seconds) const;

    Things& things_;
    Map& map_;
    HealthSystem& health_;
    JobSystem& jobs_;
    FighterSystem& fighters_;
    CombatSystem& combat_;
    RidingSystem& riding_;
    AircraftSystem& aircraft_;
    PawnCarrier& carrier_;
    Rooms& rooms_;
    const DefDatabase& defs_;
    const GameTime& time_;
    PartyRules rules_;
    PartyState state_;
    PartyLead lead_;
    bool careful_ = false;  // worked out at the start of every step
    bool traps_ = false;    // the same: somebody's traps near him
    bool marksChanged_ = false;
    std::vector<Entity> order_;
};

// One of the party, on whatever map (Sim::party()): the one list of them, for quests, travel and the panel.
struct PartyPerson {
    int tile = -1;                // the other map it is on, -1 the colony's own
    Entity pawn = kNoEntity;      // there
    Entity colonist = kNoEntity;  // its entity in the colony's sim: the same at home, the place kept for it elsewhere
    bool waits = false;
    bool with = false;            // with the player now
    bool sameMap = false;         // on the map he is on
    bool downed = false;
    bool dead = false;
};

}  // namespace colony
