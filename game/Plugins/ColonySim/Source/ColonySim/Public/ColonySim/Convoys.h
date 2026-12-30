// Convoys (docs/design/convoys.md): the goods the towns send each other (Economy.h) are only numbers, until somebody of the
// player's stands on a map they pass through. Then they are here: a wagon master and guards, pack animals, drawn wagons or
// trucks on the road, a goods train at its stop, with the real goods aboard. The player can deal with them, be paid to walk
// along as a guard, make them hand the goods over or rob them; robbers come for them too. What is taken is missing in the town
// that waited for it. When they leave the map the rest goes on as numbers, and the next map picks it up from there.
//
// One of these per map. The numbers are data/defs/Rules/ConvoyRules.json, all ours. Unreal reads `convoys` in the snapshot and
// sends ConvoyCommand.
#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Trains.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class AircraftSystem;
struct AircraftSpec;
class AnimalSystem;
class DefDatabase;
class Economy;
class FighterSystem;
class Floors;
class HealthSystem;
class Map;
class RaidSystem;
class RidingSystem;
class Rng;
class StateHasher;
class Things;
class World;
struct EconomyFreight;
struct GameTime;

enum class ConvoyWay : uint8_t { Pack, Wagon, Truck, Train };

enum class ConvoyPhase : uint8_t {
    Rolling,   // on its way over the map
    Halted,    // it stands: the player waved it down, it calls at the colony or its town, or its train is at the stop
    Fighting,  // robbers, or the colony, have come for it
    Lost,      // its people are gone: the goods lie where they stopped, for whoever takes them
};

// Something that carries goods: an animal, a drawn wagon, a truck or a goods car. All of them hold an equal share.
struct ConvoyCarrier {
    Entity beast = kNoEntity;   // a pack animal, or the one that draws the wagon
    uint32_t craft = 0;         // a truck (Aircraft::id)
    int8_t car = -1;            // which car of the train
    bool wagon = false;
    bool loaded = true;
    bool here = false;          // on the map (it comes in and goes out behind the leader)
    bool gone = false;          // off the map again
    float back = 0.0f;          // metres behind the leader, of the beast; a wagon rolls kConvoyHitchM behind that
    float x = 0.0f;             // a wagon's middle
    float y = 0.0f;
    float dirX = 1.0f;          // which way it points
    float dirY = 0.0f;
    float rolled = 0.0f;        // metres its wheels have turned
};

struct Convoy {
    uint32_t visit = 0;         // its people and goods (Trade.h)
    uint32_t freight = 0;       // Economy; 0 once the towns have written it off
    std::string faction;
    int from = 0;               // towns (Economy)
    int to = 0;
    ConvoyWay way = ConvoyWay::Pack;
    ConvoyPhase phase = ConvoyPhase::Rolling;
    int next = 0;               // where it goes on when it leaves the map: an index into its route
    bool arrives = false;       // its goods are for the town on this map
    Entity leader = kNoEntity;  // walks or drives in front
    bool rejoin = false;        // it has to walk back to the head of the column first
    std::string beast;          // Things defName of its animals
    float worth = 0.0f;         // market value of the goods the town still waits for (what the colony bought of them counts)
    std::vector<CellPos> path;  // the corners of its way over the map
    int corner = 0;
    int callAt = -1;            // it stops at this corner for a while
    std::vector<std::pair<float, float>> trail;  // where the leader went, the newest last, half a metre apart
    float out = 0.0f;           // metres the head of the column is past the edge of the map
    float outX = 0.0f;
    float outY = 0.0f;
    std::vector<ConvoyCarrier> carriers;
    int64_t haltUntil = 0;      // game second
    int64_t cameAt = 0;
    // Guarding.
    bool hired = false;
    bool paid = false;
    int looks = 0;              // looks taken since it was hired, and at how many of them one of the colony's was near
    int watched = 0;
    bool saved = false;         // robbers were beaten off with the colony's help
    // Robbers.
    int64_t ambushAt = 0;       // 0: none
    std::string robbers;        // Factions defName
    std::vector<Entity> gang;
    int gangSize = 0;
    int64_t lootSince = 0;      // since when the robbers have had the goods to themselves
    bool byColony = false;      // the colony attacked it
    int64_t quietSince = 0;
    std::vector<TradeLine> spoils;  // Lost: what is still on the carriers
    // A goods train.
    int line = -1;
    int number = 0;
    bool kept = false;          // the train is held here for its sake
};

struct ConvoyState {
    std::vector<Convoy> convoys;   // in visit order
    int64_t nextCall = 0;          // no convoy goes out of its way to the colony before this game second
    std::vector<HeldTrain> trains;  // the map's trains that stand here (Trains.h), saved with these
};

struct ConvoyRules {
    bool present = false;
    int lookEverySeconds = 60;
    int most = 2;                   // on one map at once
    float callEveryHours = 30.0f;   // one that passes next to the colony comes by to trade, no more often than this
    float callHours = 2.5f;
    float hailHours = 1.0f;
    float hailReach = 40.0f;        // metres from the leader at which one of the colony's is heard
    float takeReach = 5.0f;         // metres from a wagon to unload it
    float worthEachWagon = 420.0f;
    float worthEachBeast = 260.0f;
    float worthEachTruck = 900.0f;
    int mostWagons = 4;
    int mostBeasts = 6;
    int mostTrucks = 3;
    int guardsMin = 2;
    int guardsMax = 6;
    float worthEachGuard = 450.0f;
    int silverMin = 250;
    int silverMax = 800;
    float payBase = 30.0f;          // silver for guarding it all the way over a map
    float payShare = 0.05f;         // and this share of what the goods are worth
    float payFought = 0.1f;         // and of it again when robbers were beaten off
    float watchReach = 45.0f;
    float watchedLeast = 0.5f;      // less than this share of the time near it: no pay
    float guardGoodwill = 2.0f;
    float helpGoodwill = 6.0f;      // robbers beaten off with the colony's help
    float robGoodwill = -12.0f;     // the owner's, on top of what attacking its people costs
    float robGoodwillOther = -5.0f; // the town's that waited, when it is another faction's
    float demandGoodwill = -15.0f;  // goods handed over at gunpoint
    float demandOdds = 2.0f;        // they hand them over to so many times their own strength
    float ambushChance = 0.3f;
    float ambushPerWorth = 0.00006f;
    float trainAmbushChance = 0.12f;
    float gangPerGuard = 1.3f;
    int gangMost = 12;
    float gangShare = 0.4f;         // so few of them left: they run
    float lostShare = 0.34f;        // so few of the convoy's people left: they run
    float lootSeconds = 240.0f;     // the robbers need to carry the goods off
    float spilled = 0.25f;          // of what they leave behind
    float sightM = 28.0f;           // enemies of the colony shoot at its people from here
    float standsHours = 8.0f;       // a train waits so long for the line to be cleared, then goes back
    std::string traderKind = "RoadConvoy";
    std::map<std::string, ConvoyWay> wayByTech;
    std::vector<std::string> beastsHot;
    std::vector<std::string> beastsCold;
    std::vector<std::string> beasts;
    std::vector<std::string> draught;
    std::string truck = "Vehicle_Technical";
    std::map<std::string, std::string> say;  // sentences by what happens
    static ConvoyRules read(const DefDatabase& defs);
};

inline constexpr float kConvoyHitchM = 3.6f;  // from the middle of the animal that draws it to the middle of a wagon

class COLONY_API ConvoySystem {
public:
    ConvoySystem(Things& things, Map& map, const Floors& floors, HealthSystem& health, FighterSystem& fighters, RaidSystem& raids, TradeSystem& trade,
                 AnimalSystem& animals, AircraftSystem& aircraft, RidingSystem& riding, const DefDatabase& defs, const GameTime& time, Rng& rng);

    const ConvoyRules& rules() const { return rules_; }
    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // The colony's economy and this map's tile in its world; `home`: the colony lives on this map. Null: no convoys.
    void setEconomy(Economy* economy, const World* world, int tile, bool home);
    void setTrains(TrainSystem* trains);
    // Something is under way at home already: no robbers (Sim::homeBusy).
    void setBusy(std::function<bool()> busy) { busy_ = std::move(busy); }
    void setPeace(bool on) { peace_ = on; }

    // Before the raids and fighters: what passes, who comes, where they go. Once a step.
    void step();
    // After everyone has moved: the animals and wagons follow.
    void follow();
    // Convoys whose map is gone go on as numbers: `live` are the tiles whose maps are there. The colony's sim calls it.
    static void freeStranded(Economy& economy, const std::vector<int>& live);

    // ---- What the player does (ConvoyCommand). `pawn` is one of the colony's near it; false, with why. ----
    // It stops to talk for a while; again: it goes on.
    bool hail(uint32_t visit, Entity pawn, std::string& error);
    bool guard(uint32_t visit, Entity pawn, std::string& error);
    // Hand it over: they do when they are badly outnumbered, else they fight.
    bool demand(uint32_t visit, Entity pawn, std::string& error);
    // The colony's own attack: its people fight from now on.
    bool attack(uint32_t visit, Entity pawn, std::string& error);
    // Takes the goods off one carrier (its index), once nobody defends it.
    bool unload(uint32_t visit, Entity pawn, int carrier, std::string& error);
    // Why a carrier can't be unloaded now; empty when it can.
    std::string guardedBy(const Convoy& c) const;

    // The developer menu's and tests': the load is on this map now, whatever the calendar says. False if there is no way for it here;
    // `anywhere`: also when its road is somewhere else.
    bool bring(uint32_t freight, std::string& error, bool anywhere = false);
    // Robbers come for it now.
    bool ambush(uint32_t visit, std::string& error);

    // The road over this map for others than convoys (RoadTraffic.h): from the side `in` to the side `out` (World's directions; -1: from
    // or to the place itself, and then home the way it came), stopping at corner `callAt` of the way with `call`. `truck` with `wide`.
    bool wayOver(int in, int out, bool call, bool wide, const AircraftSpec* truck, std::vector<CellPos>& path, int& callAt, bool& road) const;

    // Its people fight beside the colony, against robbers (Sim::refreshAllies).
    bool beside(const std::string& faction) const;
    const Convoy* find(uint32_t visit) const;
    // What the next train that way over this map's line carries for the towns; null: nothing, or the map met it already.
    const EconomyFreight* loadFor(int line, bool outward) const;
    // How strong its people are against the colony's near it: above demandOdds they hand the goods over.
    float odds(const Convoy& c) const;
    int payFor(const Convoy& c) const;
    // Where a carrier is, on the map: false when it isn't on it.
    bool carrierAt(const Convoy& c, size_t carrier, float& x, float& y) const;
    // Where it is: who leads it, or where that one was last.
    bool leaderAt(const Convoy& c, float& x, float& y) const;
    int able(const Convoy& c) const;

    // Call before a thing is destroyed.
    void forget(Entity thing);
    const ConvoyState& state() const { return state_; }
    ConvoyState saveState() const;
    bool restore(ConvoyState state, std::string& error);
    void hashState(StateHasher& h) const;

private:
    struct ConvoyPassage {
        int in = -1;     // the sides (World's directions) it comes in and goes out by; -1: this is where it starts or ends
        int out = -1;
        int next = 0;
        bool call = false;
    };
    int64_t now() const;
    Convoy* get(uint32_t visit);
    bool someoneHere() const;
    void look();
    bool passes(const EconomyFreight& f, bool anyTime, ConvoyPassage& p) const;
    bool come(const EconomyFreight& f, const ConvoyPassage& p, std::string& error);
    bool comeByTrain(const EconomyFreight& f, const TrainPass& pass, std::string& error);
    bool plan(const ConvoyPassage& p, bool wide, const AircraftSpec* truck, std::vector<CellPos>& path, int& callAt, bool& road) const;
    std::vector<TradeLine> goodsOf(const EconomyFreight& f, float& worth);
    void think(Convoy& c);
    bool stepTrain(Convoy& c);   // false: it has gone
    void lookForTrains();
    void lead(Convoy& c);
    void stand(Convoy& c, float hours);
    void goOn(Convoy& c);
    void startFight(Convoy& c);
    void fight(Convoy& c);
    void comeAsGang(Convoy& c);
    void gangRuns(Convoy& c);
    void lose(Convoy& c);
    void lootLost(Convoy& c);
    void takeLoad(Convoy& c, float worth, const char* news);
    void pay(Convoy& c);
    bool finished(Convoy& c);
    void end(Convoy& c);
    void unhitch(Convoy& c, ConvoyCarrier& carrier);
    void dropCarriers(Convoy& c);
    // Puts a carrier's share of the goods down beside it; what they are worth.
    float drop(Convoy& c, size_t carrier, float share);
    void crew(Convoy& c, std::vector<Entity>& out) const;
    void aboard(Convoy& c);
    int colonyNear(float x, float y, float reach) const;  // how many of the colony's able people
    float valueOf(const std::vector<TradeLine>& lines) const;
    bool trailAt(const Convoy& c, float back, float& x, float& y) const;
    void tell(const Convoy& c, const char* what, float mood);
    std::string words(const Convoy& c, std::string text) const;
    Entity spokesman(const Convoy& c) const;
    bool near(const Convoy& c, Entity pawn, float reach, std::string& error) const;
    void hurtFeelings(const Convoy& c, float owner, float other, const char* why);

    Things& things_;
    Map& map_;
    const Floors& floors_;
    HealthSystem& health_;
    FighterSystem& fighters_;
    RaidSystem& raids_;
    TradeSystem& trade_;
    AnimalSystem& animals_;
    AircraftSystem& aircraft_;
    RidingSystem& riding_;
    const DefDatabase& defs_;
    const GameTime& time_;
    Rng& rng_;
    ConvoyRules rules_;
    ConvoyState state_;
    Economy* economy_ = nullptr;
    const World* world_ = nullptr;
    TrainSystem* trains_ = nullptr;
    int tile_ = -1;
    bool home_ = false;
    bool peace_ = false;
    std::function<bool()> busy_;
    std::vector<Event>* events_ = nullptr;
    std::vector<std::vector<std::string>> wares_;  // by kind of goods: what traders deal in
};

COLONY_API const char* convoyWayName(ConvoyWay way);
COLONY_API const char* convoyPhaseName(ConvoyPhase phase);

}  // namespace colony
