// The few children of the big city (docs/design/town-children.md): they walk beside a grown-up, play, sit by their door and go
// home for the night.
//
// A child is NOT a pawn. It has no Entity, no health, no things and no Colonist record, so nothing that works on pawns can ever
// reach one: no order, shot, blow, blast, capture, sale, bond, gathering or colony has anything to take hold of. This class only
// reads the world (const Things, const TradeSystem) and writes nothing but its own list and the snapshot's view of it. Every pawn
// there is is an adult (kAdultAge in Colonist.h). Keep both so: never give a child an Entity.
//
// Nothing here changes the game's course, so it isn't saved or hashed: a loaded town's children come out of their doors again.
#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Random.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;
class Map;
class Things;
class TradeSystem;
struct CityGround;
struct Event;
struct GameTime;
struct Visit;

// The numbers (TownChildrenRules in data/defs/Rules). All ours. Metres, real seconds at 1x, clock hours.
struct TownChildrenRules {
    static constexpr int kMostEver = 6;  // whatever the data says: they are scarce
    bool present = false;
    int most = 4;
    int fromHour = 8;
    int toHour = 18;
    float walkSpeed = 1.0f;
    float runSpeed = 2.8f;
    float doorRange = 70.0f;      // their homes, from where one arrives
    float playRange = 35.0f;      // from their own door
    float companionRange = 30.0f;
    float marketDistance = 40.0f;  // they never go nearer to the slave market
    float arenaDistance = 78.0f;   // nor to the fighting pit
    float shotRange = 80.0f;       // danger nearer than this sends all of them indoors
    float fightRange = 35.0f;
    int calmSeconds = 120;         // and they stay in until it has been quiet for so long
    std::vector<std::string> looks;  // models (tools/children/children.json), one child each
    static TownChildrenRules read(const DefDatabase& defs);
};

enum class ChildDoing : uint8_t { Indoors, WithAdult, ToPlay, Play, Sit, Home, Shelter };
COLONY_API const char* childDoingName(ChildDoing doing);

enum class ChildPose : uint8_t { Stand, Walk, Run, Play, Sit };

struct TownChild {
    std::string look;
    CellPos door;
    float x = 0.0f;  // map metres
    float y = 0.0f;
    float yaw = 0.0f;    // radians
    float speed = 0.0f;  // metres a real second, this step
    ChildDoing doing = ChildDoing::Indoors;
    int64_t until = 0;   // the step it has had enough
    Entity adult = kNoEntity;  // only read: whom it walks beside
    std::vector<CellPos> path;
    size_t next = 0;
    CellPos goal;
    PathTicket ticket;
    int64_t askAgain = 0;
};

// What Unreal draws. Those indoors are not in it.
struct TownChildView {
    int id = 0;
    std::string look;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float yaw = 0.0f;
    float speed = 0.0f;
    ChildPose pose = ChildPose::Stand;
};

class COLONY_API TownChildren {
public:
    TownChildren(const Things& things, Map& map, const TradeSystem& trade, const DefDatabase& defs, const GameTime& time, uint64_t seed);

    // The city they live in. Without one there are none.
    void setCity(const CityGround& city);
    // One step. `events` since `firstEvent` are this step's.
    void step(const std::vector<Event>& events, size_t firstEvent);
    void view(std::vector<TownChildView>& out) const;

    const TownChildrenRules& rules() const { return rules_; }
    const std::vector<TownChild>& children() const { return children_; }
    // Whether a place is too near the slave market or the pit for them.
    bool offLimits(float x, float y) const;

private:
    const Visit* town() const;
    bool danger(const std::vector<Event>& events, size_t firstEvent) const;
    bool companionFit(Entity adult) const;
    void decide(TownChild& c);
    void enter(TownChild& c, ChildDoing doing, int seconds);
    void goTo(TownChild& c, CellPos goal);
    bool goesAstray(float x, float y, const std::vector<CellPos>& path) const;
    bool follow(TownChild& c, float speed);  // true once there
    bool moveTowards(TownChild& c, float x, float y, float speed);
    void giveWay(TownChild& c);
    int seconds(int least, int most);

    const Things& things_;
    Map& map_;
    const TradeSystem& trade_;
    const GameTime& time_;
    TownChildrenRules rules_;
    Rng rng_;          // its own: the game's dice never notice them
    Pathfinder paths_;  // its own as well, for the same reason
    std::vector<TownChild> children_;
    std::vector<CellPos> playPlaces_;
    std::vector<CellPos> keepAway_;  // slave market
    CellPos arena_{-1, -1, 0};
    std::vector<uint8_t> offCosts_;  // by cell: what a way through such a place costs
    int64_t calmAt_ = 0;
};

}  // namespace colony
