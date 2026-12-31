// People on the roads between the towns (docs/design/road-traffic.md): everybody who lives in a town that trades has reasons to go
// to the next one, stay a few hours and come home. Where they all are is a matter of the calendar (`near`), so it costs nothing;
// only on a map where somebody of the player's stands are they real people in a real car, or on a horse. They keep to the right,
// stop for whoever is in their way, get out to fight, park beside the road where they are going, walk about and drive home.
//
// The same wheels carry the colony's own caravans (Caravans.h `cars`): out to the edge of the map, and back in from it.
//
// One of these per map. The numbers are data/defs/Rules/RoadTrafficRules.json, all ours.
#pragma once

#include "ColonySim/Aircraft.h"
#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class CaravanSystem;
class ConvoySystem;
class DefDatabase;
class Economy;
class FighterSystem;
class HealthSystem;
class Map;
class MountCallSystem;
class RaidSystem;
class RidingSystem;
class Rng;
class StateHasher;
class Things;
class TradeSystem;
class World;
struct GameTime;

// Somebody who goes to and fro between two towns, for good. The same everywhere for one world.
struct RoadTraveller {
    uint32_t key = 0;
    int home = 0;          // towns (Economy)
    int to = 0;
    std::string faction;
    std::string machine;   // Things defName; empty: they ride horses
    int people = 1;
    int64_t leg = 0;       // game seconds from one tile to the next
    int64_t away = 0;      // that they stay there...
    int64_t rest = 0;      // ...and at home
    int64_t offset = 0;
};

enum class RoadPhase : uint8_t {
    Drive,   // on its way to where it stops, or off the map
    Stay,    // parked; they walk about
    Board,   // back to the car
    Fight,   // out of it, weapons in hand
    Walk,    // on foot: the car is gone
    Edge,    // over the edge: the next map takes it, or it is gone
};
COLONY_API const char* roadPhaseName(RoadPhase phase);

// One car (or party on horses) on this map.
struct RoadRun {
    uint32_t id = 0;
    uint32_t key = 0;      // RoadTraveller, 0: the colony's own
    uint32_t visit = 0;    // Trade.h
    int caravan = 0;       // the colony's own: Caravans.h
    bool leaving = false;  // ...and it is on its way out
    std::string faction;
    RoadPhase phase = RoadPhase::Drive;
    uint32_t craft = 0;    // 0: horses, or on foot
    std::vector<Entity> people;  // the driver first
    std::vector<std::pair<float, float>> way;
    int next = 1;
    int callAt = -1;       // it stops at this corner
    bool homecoming = false;     // it lives here: they go indoors
    bool staying = false;        // it is going to that corner to stay a while
    int nextTile = -1;     // the world tile past the edge it leaves by
    int fromTile = -1;     // and the one it came from
    int64_t until = 0;     // Stay: no later than this
    int64_t quietSince = 0;
    int64_t cameAt = 0;
    int64_t strollAt = 0;
    int stuck = 0;
    int backing = 0;
    int held = 0;
    int tries = 0;
    int atEdge = 0;        // steps it has waited there
};

struct RoadState {
    std::vector<RoadRun> runs;
    uint32_t nextId = 1;
    int64_t lookedAt = 0;
    std::map<uint32_t, int64_t> busy;  // the colony's map keeps it for all: no map brings this traveller before then
    bool carsOn = true;                // the player's switches: caravans take the cars along...
    bool outingsOn = true;             // ...and colonists go to town for the day by themselves
    // The day in town that is under way (one at a time) and when the next may be.
    int outing = 0;                    // Caravans.h id, 0 none
    int outingTile = -1;
    uint8_t outingLeg = 0;             // 0 on the way, 1 there, 2 going home
    int64_t outingUntil = 0;
    int64_t nextOuting = 0;
};

struct RoadTrafficRules {
    bool present = false;
    int lookEverySeconds = 60;
    int perTown = 4;
    int nearestTowns = 4;         // they choose among so many
    int mostTiles = 40;           // and go no farther than this
    int mostHere = 4;             // on one map at once
    int mapMin = 200;             // metres: a smaller map has no through traffic
    float secondsPerTileWheels = 2600.0f;
    float secondsPerTileHorse = 7200.0f;
    float awayHoursMin = 4.0f;
    float awayHoursMax = 14.0f;
    float restHoursMin = 16.0f;
    float restHoursMax = 60.0f;
    float homeMinutes = 40.0f;    // outside their door before they go in
    float replaceDays = 12.0f;    // somebody else travels instead of the dead
    float speed = 11.0f;          // metres a second, on a road
    float townSpeed = 6.0f;       // where people live
    float townReach = 90.0f;      // metres from the middle of the place
    float laneM = 1.6f;           // to the right of the middle
    float strollM = 24.0f;
    float strollMinutes = 25.0f;
    float sightM = 28.0f;         // enemies of the colony get out at this
    float dangerM = 45.0f;        // somebody who comes for them
    float quietSeconds = 240.0f;
    std::vector<std::string> machines;
    std::vector<std::string> machineTechs;  // of those who have them; the others ride
    std::string mount = "Horse";
    std::string traderKind = "RoadTraveller";
    // The colony's own.
    float caravanFactor = 0.2f;   // a caravan's speed factor for each metre a second of its slowest car's top speed
    float caravanThrottle = 0.6f; // how much of its full thirst a car has on the way
    float fuelLeft = 0.15f;       // a car with less in its tank stays at home
    int outingPeople = 2;
    int outingStayAtHome = 3;     // able people who have to be left
    int outingTiles = 8;
    float outingHours = 5.0f;
    float outingEveryDays = 4.0f;
    int outingFrom = 7;           // o'clock
    int outingTo = 11;
    static RoadTrafficRules read(const DefDatabase& defs);
};

// On whoever sits in a car this drives: RidingSystem keeps its hands off. Made again from the runs when a save is loaded.
struct RoadDriver {
    uint32_t run = 0;
};

class COLONY_API RoadTraffic {
public:
    RoadTraffic(Things& things, Map& map, HealthSystem& health, FighterSystem& fighters, RaidSystem& raids, TradeSystem& trade, ConvoySystem& convoys,
                AircraftSystem& aircraft, RidingSystem& riding, MountCallSystem& calls, CaravanSystem& caravans, const DefDatabase& defs,
                const GameTime& time, Rng& rng);

    const RoadTrafficRules& rules() const { return rules_; }
    const RoadState& state() const { return state_; }
    RoadState& state() { return state_; }
    // As ConvoySystem::setEconomy. Null: nobody travels.
    void setEconomy(Economy* economy, const World* world, int tile, bool home);
    void setOwner(RoadTraffic* owner) { owner_ = owner; }  // the colony's: it knows who is on the road and who is dead
    // One connected world: at the edge it waits to be handed to the next map (Sim::passRoads).
    void setJoined(bool on) { joined_ = on; }
    // Whether there is room for a car near a cell (Sim::roomForMachine).
    void setRoom(std::function<bool(CellPos, CellPos&)> room) { room_ = std::move(room); }

    void step();   // once a game second, before the fighters: who comes, who goes where
    void steer();  // every step, before the machines move

    // ---- Everybody's ----
    const std::vector<RoadTraveller>& travellers() const;
    const std::vector<int>& routeOf(const RoadTraveller& t) const;
    // Where one is now: an index into its route, whether on the way out, and whether it is standing at that end.
    int placeOf(const RoadTraveller& t, int64_t at, bool& outward, bool& standing) const;
    // Brings one onto this map now, whatever the calendar says (the developer menu, tests). `arrives`: its journey ends here.
    bool bring(uint32_t key, std::string& error);
    const RoadRun* find(uint32_t id) const;
    // At the edge with nobody to take it: off the map for good.
    void leave(uint32_t id);
    // One that comes over from the next map: its people and its car are on this one now. False: there is no way on for it here.
    bool takeOver(const RoadRun& from, const std::vector<Entity>& people, uint32_t craft, int fromTile, uint32_t visit);
    bool canTakeOver(const RoadRun& from, int fromTile) const;
    // Lets go of a run without touching its people (they are on another map now).
    void drop(uint32_t id);

    // ---- The colony's own ----
    // Cars for so many people, the nearest to (x, y) first; empty when they don't all fit in.
    std::vector<uint32_t> carsFor(int people, float x, float y) const;
    bool usable(uint32_t craft) const;  // still there and running
    int seatsOf(uint32_t craft) const;
    // Everybody is in: off it goes to the edge. False: no way for wheels.
    // `from`: it stands at home now and comes back there.
    bool sendOut(int caravan, uint32_t craft, const std::vector<Entity>& people, CellPos exit);
    // Back in from the edge with `people` aboard. False: put down on foot instead.
    bool bringIn(Aircraft body, const std::vector<Entity>& people, CellPos entry);
    // The car is over the edge: off the map with it. Its people are the caravan's to move.
    Aircraft takeOff(uint32_t craft);
    int seatsOf(const Aircraft& body) const;
    // How fast a caravan with these goes, against one on foot (Caravans.h speedFactor); 0 once a tank is dry.
    double caravanFactor(const std::vector<uint32_t>& cars, const std::vector<Aircraft>& rides) const;
    void burn(std::vector<Aircraft>& rides, double rate) const;  // one second on the road
    bool getIn(Entity pawn, uint32_t craft);   // when it stands beside it
    void letOut(Entity pawn);
    bool seated(Entity pawn) const;
    CellPos besideCar(uint32_t craft, float x, float y) const;  // where to stand to get in, coming from (x, y); x -1: nowhere
    // The run a car is on, null none.
    const RoadRun* runOf(uint32_t craft) const;
    void callOff(uint32_t craft);  // it stops where it is and they get out

    void forget(Entity thing);
    bool restore(RoadState state, std::string& error);
    void hashState(StateHasher& h) const;

private:
    struct Passage {
        int in = -1;   // sides, World's directions; -1: it starts or ends here
        int out = -1;
        bool staying = false;
    };
    int64_t now() const;
    std::map<uint32_t, int64_t>& busy() { return owner_ != nullptr ? owner_->state_.busy : state_.busy; }
    void look();
    bool come(const RoadTraveller& t, const Passage& p, std::string& error);
    bool planWay(const RoadTraveller& t, const Passage& p, RoadRun& run) const;
    bool passageFrom(const RoadTraveller& t, int fromTile, Passage& p) const;
    void lay(const std::vector<CellPos>& path, int callAt, bool out, RoadRun& run) const;
    bool think(RoadRun& run);  // false: it is over
    bool thinkOwn(RoadRun& run);
    bool allIn(RoadRun& run);         // gets everybody to the car and in; true when they are
    void getOut(RoadRun& run);
    void arrive(RoadRun& run);
    void walkOn(RoadRun& run);
    void stroll(RoadRun& run);
    void finish(RoadRun& run, bool gone);
    void again(RoadRun& run) const;   // the way from where it stands
    void around(RoadRun& run, float x, float y) const;
    void drive(RoadRun& run);
    void tag(const RoadRun& run, bool on);
    bool atEnd(const RoadRun& run, float x, float y) const;
    bool threatened(const RoadRun& run, float x, float y) const;
    bool where(const RoadRun& run, float& x, float& y) const;
    float roomAhead(const RoadRun& run, const Aircraft& a, float look, float brake, float& atX, float& atY);
    int colonyNear(float x, float y, float reach) const;
    bool aboard(const RoadRun& run, Entity e) const;
    void middle(float& x, float& y) const;

    Things& things_;
    Map& map_;
    HealthSystem& health_;
    FighterSystem& fighters_;
    RaidSystem& raids_;
    TradeSystem& trade_;
    ConvoySystem& convoys_;
    AircraftSystem& aircraft_;
    RidingSystem& riding_;
    MountCallSystem& calls_;
    CaravanSystem& caravans_;
    const DefDatabase& defs_;
    const GameTime& time_;
    Rng& rng_;
    RoadTrafficRules rules_;
    RoadState state_;
    Economy* economy_ = nullptr;
    const World* world_ = nullptr;
    RoadTraffic* owner_ = nullptr;
    int tile_ = -1;
    bool home_ = false;
    bool joined_ = false;
    std::function<bool(CellPos, CellPos&)> room_;
    mutable bool known_ = false;
    mutable std::vector<RoadTraveller> travellers_;
    mutable std::vector<std::pair<uint32_t, int>> here_;  // whose route goes over this tile, and where on it
};

}  // namespace colony
