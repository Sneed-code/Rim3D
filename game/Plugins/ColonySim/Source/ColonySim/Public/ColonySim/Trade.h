#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace colony {

struct GuestInfo;

class CombatSystem;
class Economy;
class CustomsSystem;
class FighterSystem;
class HealthSystem;
class JobSystem;
class LandingSystem;
class PrisonerSystem;
class Map;
class RaidSystem;
class Rng;
class StateHasher;
class TalentSystem;
class Things;
struct GameTime;
struct Shuttle;

// Faction goodwill, visitors, traders and trade (task C23). See docs/design/trade.md.
//
// Other factions' people come to the colony in groups ("visits"): visitors who walk in, stay a while and leave; a trade
// caravan, a trader with guards who walks in, waits for the colony to trade and leaves; and an orbital trader, a ship
// that has no pawns, only a stock, for a few hours. A visit is started by `startVisit` (T1's incidents call it; the
// StartVisitCommand is the dev entry point). The colony trades with `TradeCommand`: goods it buys and sells at RimWorld's
// prices, paid in silver items. Unreal does not include this header: it reads `visits` and `goodwill` from the snapshot
// and sends TradeCommand.

// StartVisitCommand's edge for "by shuttle" (docs/design/landing.md).
inline constexpr int kShuttleEdge = -2;

enum class VisitKind : uint8_t {
    Visitors,  // a group of the faction's villagers
    Caravan,   // a trader and guards on foot
    Orbital,   // a trade ship: no pawns, a stock for a few hours
    Settlement,  // the people of a faction's settlement, on its own map (docs/design/settlements.md): they live there
    Convoy,      // goods on their way from town to town (docs/design/convoys.md): ConvoySystem says where it goes
};

enum class VisitPhase : uint8_t {
    Staying,  // here: the colony may trade with a trader
    Leaving,  // walking off the map
    Defending,  // a settlement whose faction is hostile: its people fight for it and nobody trades
};

COLONY_API const char* visitKindName(VisitKind kind);
COLONY_API bool visitKindFromName(const std::string& name, VisitKind& out);
COLONY_API const char* visitPhaseName(VisitPhase phase);

// What a visiting pawn is.
enum class VisitorRole : uint8_t {
    Visitor,
    Trader,
    Guard,
    Slave,  // a person for sale (docs/design/slave-market.md): stands where the trader keeps it
    Arena,  // a fighter of the city's pit (docs/design/arena.md): the arena says where it goes and whom it hits
};

// On every pawn of a visit. These pawns keep their faction but are nobody's enemy: fighters, turrets, the alarm and
// wardens leave them alone. They walk as fighters in the Flee mode (so they never shoot), and the trade system gives their
// goals. Every field is saved.
struct Visitor {
    uint32_t visit = 0;
    VisitorRole role = VisitorRole::Visitor;
};

// A thing for sale or sold, by Things defName.
struct TradeLine {
    std::string thing;
    int count = 0;
};

// One visit. Saved as a whole.
struct Visit {
    uint32_t id = 0;
    VisitKind kind = VisitKind::Visitors;
    VisitPhase phase = VisitPhase::Staying;
    std::string faction;      // Factions defName
    std::string traderKind;   // TraderKinds defName; empty for visitors
    uint32_t side = 0;        // its pawns' Faction id
    int64_t arrivedAt = 0;    // game second
    int64_t leaveAt = 0;      // it starts to leave at this game second
    int64_t nextWander = 0;   // visitors move to a new spot at this game second
    CellPos entry;            // where it walked in
    CellPos spot;             // where it gathers (the trader stands here; a ship drops goods here)
    int silver = 0;           // what the trader can pay with
    std::vector<TradeLine> stock;  // for sale, in defName order; what the colony sells is added to it
    Entity trader = kNoEntity;     // the pawn to trade with; none for a ship, or once it is dead
    std::vector<Entity> members;   // in id order; the dead and those that left are dropped
    int started = 0;
    // A settlement's (saved from trade section 2): when its trader's stock and silver are rolled again, and how far from the
    // spot its people walk (half the base).
    int64_t restockAt = 0;
    int range = 0;       // a convoy: the town (Economy) its goods are for, whose prices it asks
};

// What one faction thinks of the colony: goodwill from -100 to 100. Only factions whose goodwill has changed are listed;
// the others sit at their start (the middle of their `startingGoodwill` range).
struct Standing {
    std::string faction;
    float goodwill = 0.0f;
};

// A trade caravan the colony asked a faction for over the comms console (docs/design/comms-console.md). Saved in section "comms".
struct CaravanRequest {
    std::string faction;     // Factions defName
    std::string traderKind;  // TraderKinds defName; empty for one of the faction's by chance
    int64_t arriveAt = 0;    // game second it walks in
};

// When the colony last asked a faction for a caravan (the request's cooldown). Saved in section "comms".
struct CommsCall {
    std::string faction;
    int64_t at = 0;
};

// One change to a faction's goodwill, for the Factions window's recent changes (docs/design/comms-console.md, Goodwill log).
// Saved in section "comms" (2); not part of the state hash (it changes nothing in the game).
struct GoodwillChange {
    std::string faction;
    float amount = 0.0f;  // after minus before
    std::string reason;   // plain words: "a gift", "a caravan called"...; empty for none given
    int64_t at = 0;       // game second
};

// People of a faction on this map who strike back at the colony for hitting them, whatever their reputation says (docs/design/
// factions.md): a guest shot, the city's guards attacked. Saved in section "grudges".
struct Grudge {
    std::string faction;     // Factions defName
    int strays = 0;          // hits forgiven so far
    int64_t lastHit = 0;     // game second
    int64_t until = 0;       // they fight until then, 0: only strays yet
    int64_t nextWave = 0;    // the faction's `justice` comes then
    int waves = 0;           // that have come
    bool company = false;    // it is only about armed company in the city (docs/design/story.md "Company"): hits cost nothing, each of theirs killed a little
};

struct TradeState {
    std::vector<Visit> visits;       // in id order
    uint32_t nextVisit = 1;
    std::vector<Standing> standings; // in faction name order
    int64_t lastDrift = 0;           // the game day goodwill last drifted back toward its start
    std::vector<CaravanRequest> requests;  // in arrival order (then faction name)
    std::vector<CommsCall> calls;          // in faction name order
    std::vector<Grudge> grudges;              // in faction name order
    std::vector<GoodwillChange> goodwillLog;  // the newest last, at most kGoodwillLogSize
};

inline constexpr size_t kGoodwillLogSize = 60;

// What a faction is to the colony, by goodwill (FactionRules).
enum class Relation : uint8_t { Hostile, Neutral, Ally };

// The numbers from TradeRules and FactionRules (data/defs/Rules). `present` is false when the defs have none.
struct COLONY_API TradeRules {
    bool present = false;
    float colonySellsAt = 0.6f;   // the share of market value a trader pays for what the colony sells (RimWorld wiki)
    float colonyBuysAt = 1.4f;    // and charges for what it sells
    std::map<std::string, float> sellCategoryFactors{{"Furniture", 0.7f}, {"Sculptures", 1.1f}, {"Weapons", 0.2f}, {"Techprints", 0.1f}};
    std::vector<std::string> alwaysAccepted{"Silver", "ComponentIndustrial", "MealSurvivalPack"};
    // Social skill against the price improvement (wiki: 1.5% per level, 30% at 20), and the most any pawn can reach.
    std::vector<std::pair<float, float>> improvementBySocial{{0.0f, 0.0f}, {20.0f, 0.3f}};
    float improvementCap = 0.395f;
    float improvementFloor = -0.5f;   // ours
    float orbitalStayHours = 16.0f;
    float caravanStayHoursMin = 12.0f;   // ours
    float caravanStayHoursMax = 20.0f;
    float visitorStayHoursMin = 6.0f;    // ours
    float visitorStayHoursMax = 14.0f;
    int visitorCountMin = 2;             // ours
    int visitorCountMax = 5;
    int guardCountMin = 2;               // ours
    int guardCountMax = 4;
    float wanderRadius = 9.0f;           // visitors drift this far from the gathering spot
    int wanderEverySeconds = 900;        // ours
    int edgeDepth = 2;                   // cells in from the map edge a visit walks in at
    int leaveTimeoutSeconds = 21600;     // pawns still on the map this long after leaving are gone
    int dropRadius = 6;                  // goods are put down within this many cells of the spot
    float settlementDiscount = 0.02f;    // trading at a settlement adds this to the price improvement (RimWorld wiki)
    float stockShareMin = 0.25f;        // ours: how far a full or an empty town changes what its traders bring
    float stockShareMax = 1.5f;
    float settlementRestockDays = 30.0f; // a settlement's trader rolls its stock again this often (recalled from RimWorld)
    // The comms console's caravan request (TradeRules.comms; wiki: an ally only, 19 goodwill, 4 days between).
    float requestGoodwillCost = 19.0f;
    float requestCooldownDays = 4.0f;
    float requestArrivalDays = 2.0f;     // recalled from RimWorld's code (120,000 ticks), unverified
    float beaconRadius = 7.9f;           // a beacon whose def has no building.tradeRadius
    // FactionRules.
    float hostileAtOrBelow = -75.0f;
    float alliedAtOrAbove = 75.0f;
    float shunsAtOrBelow = -50.0f;     // a faction that can't be an enemy stops visiting and trading here
    int provokeStrays = 2;             // hits nobody ordered that are forgiven within provokeStrayHours
    float provokeStrayHours = 6.0f;
    float provokeHours = 24.0f;        // how long they fight back after the last hit
    float provokeCost = -20.0f;        // reputation, once
    float provokeRenewCost = -5.0f;    // and for hitting them again an hour or more later
    float goodwillMin = -100.0f;
    float goodwillMax = 100.0f;
    float driftPerDay = 0.2f;
    float releaseGoodwill = 12.0f;        // a released prisoner's faction likes the colony this much more (recalled)
    float giftSilverPerPoint = 40.0f;     // a gift gives 1 goodwill per this much market value (recalled)
    float visitorKilledGoodwill = -25.0f; // a visitor dying in the colony costs this (ours)
    float executedGoodwill = -10.0f;      // an executed prisoner costs its faction's goodwill this (ours)

    static TradeRules read(const DefDatabase& defs);
};

// What a person is worth and how the slave market is run (SlaveMarketRules in data/defs/Rules, docs/design/slave-market.md).
struct COLONY_API SlaveMarketRules {
    bool present = false;
    // RimWorld's market value of a person (wiki): the race's base value times these.
    float healthFactorAtZero = 0.2f;   // health takes off up to 80%
    float lostCapacityFactor = 0.6f;   // a capacity that is gone
    float weakCapacityFactor = 0.5f;   // ...or nearly gone, up to 1 at full strength
    std::vector<std::pair<float, float>> skillFactor{{0.0f, 0.2f}, {5.5f, 1.0f}, {20.0f, 3.0f}};  // by the average skill level
    float beautyPerPoint = 0.2f;
    float lowestFactor = 0.1f;
    std::string slaveKind = "MarketSlave";     // PawnKinds: who is for sale
    std::string marketTrader = "SlaveMarket";  // TraderKinds: the market's dealer
    int broughtMin = 1;  // people a caravan or a base whose trader sells them has with it (ours)
    int broughtMax = 3;
    static SlaveMarketRules read(const DefDatabase& defs);
};

// Where a slave market's people stand (CityGround.h).
struct SlaveMarketSpots {
    CellPos dealer;
    std::vector<CellPos> guards;
    std::vector<CellPos> stalls;
};

class COLONY_API TradeSystem {
public:
    TradeSystem(Things& things, Map& map, CombatSystem& combat, FighterSystem& fighters, HealthSystem& health, JobSystem& jobs, RaidSystem& raids,
                const DefDatabase& defs, const GameTime& time, Rng& rng, uint64_t seed);

    const TradeRules& rules() const { return rules_; }
    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // Developer option "Nobody turns hostile" (docs/design/dev-travel.md).
    void setPeace(bool on) { peace_ = on; }
    // One of the colony's people (or its turret) hurt `victim`: guests here and the people of a place the colony visits strike
    // back. Kept until the step's end. `ordered`: the player told it to.
    void hurt(Entity victim, Entity attacker);
    // The faction's people on this map fight the colony from now on, for a while.
    void provoke(const std::string& faction);
    // The guards of `faction` on this map shoot at the player's people for the next `seconds`, and nothing is held against anybody for
    // it: only each of theirs who dies costs `perKill` reputation. Called again it goes on for as long from then.
    void openFire(const std::string& faction, int seconds, float perKill);
    void ceaseFire(const std::string& faction);  // ends what openFire began
    const Grudge* grudge(const std::string& faction) const;
    // It can't be made the colony's enemy (Factions `neverHostile`, `noReputation`): only its people on the map strike back.
    bool neverHostile(const std::string& faction) const;
    // Gives a new visitor its looks (Sim::giveLooks): pawn, seed, female.
    void setLooksMaker(std::function<void(Entity, uint64_t seed, bool female, const std::string& lineage)> maker) { looks_ = std::move(maker); }
    // Dresses a new visitor for the weather once it has its kind's clothes on (Sim::dressForCold).
    void setColdDresser(std::function<void(Entity)> dresser) { coldDresser_ = std::move(dresser); }
    // The scenario's trait-point pool (-1: backstories): people made here follow it, all points spent.
    void setTraitPoints(int points) { traitPoints_ = points; }
    // The protagonist's talents make a better haggler (stat "tradePrice"). Without them nobody has any.
    void setTalents(const TalentSystem* talents) { talents_ = talents; }
    // The difficulty's trade price disadvantage (0 to 0.2): taken off every negotiator's price improvement.
    void setPriceDisadvantage(float disadvantage) { disadvantage_ = disadvantage; }
    // Whether a building does its job (PowerGrid::running): a comms console and a trade beacon need power. Without it
    // every built one counts.
    void setRunning(std::function<bool(Entity)> running) { running_ = std::move(running); }
    // Shuttles (docs/design/landing.md): with them, some visitor groups and caravans come and go by shuttle, and walking
    // visits gather at the landing zone when there is one. Without (null) everyone walks.
    void setLanding(LandingSystem* landing) { landing_ = landing; }
    // Called with the people of a visit who come in from the edge of the map: they may have come on something (riding.md).
    void setRides(std::function<void(const std::vector<Entity>&, const std::string&)> rides) { rides_ = std::move(rides); }
    // A visit's shuttle touched down: its passengers step out of the door. The landing system calls it.
    void shuttleLanded(const Shuttle& shuttle);

    // ---- Goodwill ----
    // A faction's goodwill with the colony now.
    float goodwill(const std::string& faction) const;
    // Changes it by `delta`, within the limits; a permanent enemy stays at its lowest. False for an unknown faction. A change
    // that moves it goes in the goodwill log with `reason`.
    bool adjustGoodwill(const std::string& faction, float delta, std::string& error, const std::string& reason = std::string());
    Relation relation(const std::string& faction) const;
    // Whether the faction is the colony's enemy now (a permanent enemy, or goodwill at -75 or less): raids may come from it.
    bool hostile(const std::string& faction) const { return relation(faction) == Relation::Hostile; }
    // The Factions defName a pawn belongs to (empty for the player's side and for sides that are not a faction).
    std::string factionOf(Entity pawn) const;
    // The colony gives the faction of visit `visit` the `items` lying on the map; its goodwill rises by their market value over
    // `giftSilverPerPoint`. A caravan's trader or a ship adds the goods to its stock. All or nothing.
    bool gift(uint32_t visit, const std::vector<TradeLine>& items, std::string& error);
    // A prisoner was put to death: its faction's goodwill drops (`executedGoodwill`). The executions task calls it.
    void noteExecuted(Entity prisoner);
    // A warden has seized one of a visit's pawns for an arrest: it leaves its visit, and its faction turns hostile at once
    // (goodwill drops to `hostileAtOrBelow`, as RimWorld's Faction.Notify_MemberCaptured), which sends its visits away.
    void noteArrested(Entity pawn);

    // ---- One traveller (Travellers.h) ----
    // One of a faction's people walks in alone, waits near the colony for `hours` and then goes; kNoEntity if nobody can.
    Entity sendTraveller(const std::string& faction, float hours, std::string& error);
    // The same for somebody who wants to live with the colony (Newcomers.h): dressed as this PawnKinds def, of this lineage.
    // A `strong` one can fight, and is trained and equipped like its own people's raiders.
    Entity sendNewcomer(const std::string& faction, const std::string& kind, const std::string& lineage, bool strong, float hours, std::string& error);
    // A pawn already on the map becomes a visitor of `faction` by itself for `hours`.
    void hostAlone(const std::string& faction, Entity pawn, float hours);
    // It is in no visit any more; a visit of nobody else is over without a word.
    void takeOut(Entity pawn);
    // It stands with this visit's people and leaves with them. False if there is no such visit.
    bool joinVisit(uint32_t visit, Entity pawn);
    // A visit stays until `until` at least and nobody of it wanders off by itself before then (Gatherings.h).
    void keepVisit(uint32_t visit, int64_t until);
    // One of a visit's people goes to this cell and stands there.
    void sendTo(Entity pawn, CellPos cell);
    // Its visit, if it has one, sets off home now.
    void sendHome(Entity pawn);

    // ---- Visits ----
    // A visit of `faction` walks in at `edge` (0 north, 1 east, 2 south, 3 west, -1 any) or, for a ship, arrives. With
    // shuttles, `edge` kShuttleEdge brings visitors or a caravan by shuttle, and -1 does so at LandingRules' chance.
    // `traderKind` names a TraderKinds def for a caravan or ship (empty: one of the faction's kinds for that way, by
    // chance). Fails, with a reason in plain words, for a faction that can't visit or trade, is hostile to the colony or has
    // no such kind. `id` is the new visit's.
    bool startVisit(const std::string& faction, VisitKind kind, const std::string& traderKind, int edge, uint32_t& id,
                    std::string& error);
    const Visit* find(uint32_t id) const;
    const TradeState& state() const { return state_; }
    // These visits are off the books at once, no hard feelings (their pawns are the caller's).
    void dropVisits(const std::vector<uint32_t>& ids);
    // A city's crowd places (CityGround.h): its people start at them and walk from one to another. Not saved: the Sim gives
    // them again when it is made. Empty: a settlement's people walk about at random.
    static constexpr int kCrowdRangeM = 80;  // ours: how far from the square they are used
    // Whom of its people somebody else sends about just now (CityLife.h): they don't wander.
    void setKept(std::function<bool(Entity)> kept) { kept_ = std::move(kept); }
    // What race somebody who lives in this city is (cityRace), from a drawn number; for its people, guards, fighters and those for sale
    // whose faction or kind doesn't say. Never somebody the story names. Unset: their faction's own.
    void setTownRace(std::function<std::string(uint64_t)> race) { townRace_ = std::move(race); }
    void setCrowdPlaces(std::vector<CellPos> places) { crowdPlaces_ = std::move(places); }
    // The people of a faction's settlement (docs/design/settlements.md), made with its map: `residents` pawns around `spot`, who
    // walk within `range` cells of it for good. A faction at peace with the colony has a trader of one of its `traders.base`
    // kinds standing at the spot (when it trades), guards and villagers; a hostile one has fighters of its `pawnKinds`
    // who defend the base. `id` is the new visit's.
    // `more` ordinary people on top of them (a city's rooms, CityLife.h).
    bool startSettlement(const std::string& faction, CellPos spot, int range, int residents, uint32_t& id, std::string& error, int more = 0);
    // Towns (docs/design/town-ai.md): the town brain drives a town's settlement visit. Its people stop wandering and its
    // trader's stock is never rolled again (the town's own stores are set with setVisitStock).
    void townControl(uint32_t id);
    // One more person for a settlement visit (a town's newcomer) at `cell`: a guard or a villager of the faction's kinds.
    // `kind`: a PawnKinds def of its own instead (the village's chief). `lineage`: of this race, where the kind doesn't say (a race's own stall).
    Entity addSettlementMember(uint32_t id, bool guard, CellPos cell, std::string& error, const std::string& kind = std::string(),
                               const std::string& lineage = std::string());
    // Whether a settlement of this faction is to have its chief in it (Sim::shareStory).
    void setChiefWanted(std::function<bool(const std::string& faction)> wanted) { chiefWanted_ = std::move(wanted); }
    // A visit's trader stock and silver, set from outside (a town's offers).
    void setVisitStock(uint32_t id, std::vector<TradeLine> stock, int silver);
    // Another map's trade system asks the colony's for goodwill: the colony's standings are the only ones, so gifts, a
    // killed visitor and hostility on that map are the colony's. Not saved: the colony sets it when the map is made or loaded.
    void setGoodwillOwner(TradeSystem* owner) { owner_ = owner; }

    // ---- Convoys (Convoys.h) ----
    // Goods on the road: `traders` people who deal and drive, `guards` who walk with them, at `entry`, with these goods for town
    // `town`. They go where ConvoySystem sends them, and their visit ends when it says so.
    bool startConvoy(const std::string& faction, const std::string& traderKind, CellPos entry, int traders, int guards, std::vector<TradeLine> stock,
                     int silver, int town, uint32_t& id, std::string& error);
    Visit* convoy(uint32_t id);
    // People who are on this map already (they came over from the next one, RoadTraffic.h) become such a visit.
    bool adoptConvoy(const std::string& faction, const std::string& traderKind, const std::vector<Entity>& people, int silver, int town, uint32_t& id);
    // They stop being guests and fight, or put their arms down again where they stand.
    void convoyArms(uint32_t id, bool up);
    // They drop everything and make for the nearest edge.
    void convoyRuns(uint32_t id);
    // It is over; whoever is left is the caller's.
    void convoyOver(uint32_t id) { dropVisits({id}); }
    void putDown(CellPos at, const std::string& thing, int count) { dropGoods(at, thing, count); }

    // ---- Comms console and trade beacons (docs/design/comms-console.md) ----
    // A built, powered comms console. With `user`, one that pawn can walk up to; without (kNoEntity), any. kNoEntity if none.
    Entity commsConsole(Entity user = kNoEntity) const;
    // The built, powered orbital trade beacons, in id order.
    std::vector<Entity> tradeBeacons() const;
    // The cells an orbital trader buys from: within each powered beacon's radius and not cut off from it by a wall or a
    // door. Sorted.
    std::vector<CellPos> beaconCells() const;
    // How many of a thing lie on the beacons' cells (what a ship can be sold or given).
    int beaconHas(const std::string& thing) const;
    // `negotiator` uses a comms console to ask `faction` for a trade caravan (`traderKind`, or empty for any of its own). The
    // faction must be an ally and not asked in the last `requestCooldownDays`; it costs `requestGoodwillCost` goodwill and
    // the caravan walks in `requestArrivalDays` later. False, with a reason in plain words, when it can't be done.
    bool requestCaravan(const std::string& faction, const std::string& traderKind, Entity negotiator, std::string& error);

    // ---- Trade ----
    // How many silver the colony has: the silver lying on the map.
    int silverOnMap() const;
    // The colony pays `count` silver for something that isn't goods (hired fighters, Allies.h). False if it hasn't got it.
    bool paySilver(int count, std::string& error);
    // How many of a thing the colony has to sell: the stacks lying on the map.
    int colonyHas(const std::string& thing) const;
    // The share a negotiator's skill and talents take off what the colony pays and add to what it gets (a pawn without a
    // Social skill, or none, counts as level 0).
    float priceImprovement(Entity negotiator) const;
    // Whether this visit's trader takes `def` from the colony.
    bool accepts(const Visit& visit, const Def& def) const;
    // The usual price of one unit: what the colony pays a trader for it (`colonyBuys`), or gets (not rounded). Nobody
    // pays more for a thing than they would sell it for.
    float unitPrice(const Def& def, bool colonyBuys, float improvement) const;
    // The living economy (Economy.h): whose prices this map's traders ask, and the world tile the map is. Null: prices
    // never move. The economy is the colony's, whatever map this is.
    void setEconomy(Economy* economy, int tile) {
        economy_ = economy;
        tile_ = tile;
    }
    const Economy* economy() const { return economy_; }
    // The town a visit's prices are those of: a settlement's own, for a caravan the one it set out from, for a ship what
    // the ships overhead deal in. Below 0 without an economy.
    int townOf(const Visit& visit) const;
    // The share this visit's trader takes off for `negotiator`: priceImprovement and a settlement's discount.
    float improvementWith(const Visit& visit, Entity negotiator) const;
    // What a deal comes to before it is rounded, a silver amount a line: selling fills the trader's town and buying empties it,
    // so the more of a thing changes hands the worse its price gets. The lines must name goods that have a value.
    struct Quote {
        double buyTotal = 0.0;
        double sellTotal = 0.0;
        std::vector<double> buy;   // as the lines given
        std::vector<double> sell;
    };
    Quote quote(const Visit& visit, float improvement, const std::vector<TradeLine>& buy, const std::vector<TradeLine>& sell) const;
    // One unit now, with the town's prices, and which way they lean: 1 dearer than usual, -1 cheaper; `why` in a few words.
    float priceNow(const Visit& visit, const Def& def, bool colonyBuys, float improvement) const;
    int priceArrow(const Visit& visit, const Def& def, std::string& why) const;
    // The trade, as the TradeCommand does it. The colony buys `buy` from the trader's stock and sells `sell` from what lies
    // on the map; the difference is paid in silver items (a trader with less silver than it owes takes the goods that are
    // left over for nothing). All or nothing. `negotiator` is a colonist of the player.
    bool trade(uint32_t visit, Entity negotiator, const std::vector<TradeLine>& buy, const std::vector<TradeLine>& sell,
               std::string& error);

    // ---- The arena (docs/design/arena.md) and the garrison (garrison.md), whose people have the role Guard ----
    // The pit's fighters come to live there, one of each of `kinds` (PawnKinds) at `cells`, as a visit of the city's own faction that
    // ends only when they are all gone. False, with the reason (empty: shut because that faction is the colony's enemy).
    bool startArena(CellPos centre, const std::vector<std::string>& kinds, const std::vector<CellPos>& cells, uint32_t& id, std::vector<Entity>& made,
                    std::string& error, VisitorRole role = VisitorRole::Arena);
    // A new fighter of `kind` for one who died; kNoEntity with the reason when there can't be one.
    // Somebody of the story, of the town's own people, at a place of their own: `who` says their name, whether it is a woman, and with
    // its seed what they look like. kNoEntity, with a reason, if they can't be.
    Entity placePerson(const std::string& kind, CellPos cell, const GuestInfo& who, int age, std::string& error);
    Entity arenaStandIn(uint32_t visit, const std::string& kind, CellPos cell, std::string& error, VisitorRole role = VisitorRole::Arena);

    // ---- People (docs/design/slave-market.md) ----
    const SlaveMarketRules& marketRules() const { return marketRules_; }
    void setPrisoners(PrisonerSystem* prisoners) { prisoners_ = prisoners; }
    // What each faction likes, wears and keeps (docs/design/customs.md).
    void setCustoms(CustomsSystem* customs) { customs_ = customs; }
    // What a gift of so many of `def` counts for with `faction`, in silver; `say` gathers what they say about it.
    double giftWorth(const std::string& faction, const Def& def, int count, std::string* say = nullptr) const;
    // Whether this visit's trader buys people from the colony (`colonySells`) or sells them. Never a ship.
    bool dealsInPeople(const Visit& visit, bool colonySells) const;
    // The people of the visit that are for sale, in id order.
    std::vector<Entity> peopleForSale(const Visit& visit) const;
    // RimWorld's market value of a person: health, capacities, skills, traits, beauty, plus its implants.
    float personValue(Entity pawn) const;
    // What the colony pays for it or gets for it, in whole silver.
    int personPrice(Entity pawn, bool colonyBuys, const Visit& visit, Entity negotiator) const;
    // Buys `pawn` from the trader (it becomes the colony's slave) or sells it one of the colony's prisoners or slaves. Paid in
    // silver, as goods are. All or nothing.
    bool tradePerson(uint32_t visit, Entity negotiator, Entity pawn, bool buy, std::string& error);
    // Where the city's slave market keeps its people. Not saved: the Sim gives it again when it is made.
    void setMarketSpots(SlaveMarketSpots spots) { market_ = std::move(spots); }
    // Its dealer, guards and the people for sale: a visit of its own beside the town's, whose people stand where they are put.
    // With a hostile faction the market is shut and `id` is 0.
    bool startSlaveMarket(const std::string& faction, uint32_t& id, std::string& error);
    // The market's visit on this map, 0 for none.
    uint32_t marketVisit() const;

    // Visitors move about, groups leave when their time is up, pawns that reach the edge are gone, goodwill drifts. Runs once a step.
    // `events` are this step's: a released prisoner pleases its faction, a visitor's death angers it.
    void step(const std::vector<Event>& events);

    // Call before a thing is destroyed: it leaves its visit.
    void forget(Entity thing);
    // At the end of every step: who is gone from the world is in no visit, so a game saved now loads.
    void dropGone();
    // After loading a save. False if it doesn't fit the defs.
    bool restore(TradeState state, std::string& error);
    void hashState(StateHasher& h) const;
    void hashThing(Entity e, StateHasher& h) const;

private:
    struct KindInfo {
        const Def* def = nullptr;
        std::string defName;
        std::string race;
        std::vector<std::string> weapons;
        struct Wear {
            std::string thing;
            float chance = 1.0f;
            std::string stuff;  // what it is made of, for things made of a stuff (a clan warrior's wooden shield)
        };
        std::vector<Wear> apparel;
        std::string lineage;               // of this race whatever its faction or kind says
        const Def* trainedBy = nullptr;    // a soldier of this faction (Troops.h), whoever it comes with
    };

    int64_t now() const;
    // A stall of the market nobody stands in.
    bool freeStall(const Visit& visit, CellPos& out) const;
    // New people for the free stalls.
    bool fillStalls(Visit& visit, std::string& error);
    // The people a trader who sells them brings along.
    void bringPeople(const std::string& traderKind, std::vector<std::pair<std::string, VisitorRole>>& bring);
    // After goodwill fell: a faction that is hostile now sends its visits away.
    void sendAwayIfHostile(const std::string& faction);
    float startGoodwill(const std::string& faction) const;
    Entity sendOne(const std::string& faction, const std::string& kind, const std::string& lineage, bool strong, float hours, std::string& error);
    bool readKind(const std::string& kindName, KindInfo& out, std::string& error) const;
    // The same for somebody who lives here, of `faction`: in the city with a race of their own (setTownRace).
    bool readTownKind(const std::string& faction, const std::string& kindName, KindInfo& out, std::string& error) const;
    bool pickEntry(const CellPos& target, int edge, CellPos& entry) const;
    // Adds `count` pawn kinds from the faction's `list` (names, or {kind, weight}) to `out`, by weight.
    bool pickKinds(const Def& faction, const char* list, VisitorRole role, int count, std::vector<std::pair<std::string, VisitorRole>>& out,
                   std::string& error) const;
    // Open cells a metre apart (every other cell) reachable from `from`, nearest first.
    std::vector<CellPos> cellsAround(CellPos from, size_t count) const;
    // Makes the pawns of `bring` in `cells` and joins them to the visit; `defending` makes hostile fighters, not visitors.
    void spawnGroup(Visit& visit, const std::vector<std::pair<std::string, VisitorRole>>& bring, const std::vector<KindInfo>& infos,
                    const std::vector<CellPos>& cells, bool defending);
    bool spawnPawn(Visit& visit, const KindInfo& kind, VisitorRole role, CellPos cell, uint64_t base, bool defending = false, const GuestInfo* who = nullptr, int age = 0);
    // A trader's silver and stock, rolled from its kind (a settlement's again every `settlementRestockDays`).
    void rollStock(Visit& visit);
    void leave(Visit& visit);
    struct Struck {
        uint32_t side = 0;
        bool guest = false;    // a visitor, not somebody already fighting
        bool ordered = false;  // the player told it to
    };
    void answerHits();
    void stepGrudges();
    void calm(Visit& visit);
    float companyPerKill_ = -1.0f;
    std::vector<Struck> struck_;  // hit this step; emptied by step()
    void wander(Visit& visit);
    // A settlement's people fight for it from now on: they are no longer visitors, and nobody trades there.
    void defend(Visit& visit, bool guardsOnly = false);
    // A cell for a settlement's pawn within its range of the spot, by chance.
    bool settlementCell(const Visit& visit, CellPos& out) const;
    CellPos edgeGoal(Entity pawn) const;
    // Where a leaving pawn walks: its visit's shuttle door if it came by one that still stands, else the nearest edge.
    CellPos leaveGoal(const Visit& visit, Entity pawn) const;
    // Where a walking visit gathers: the landing zone's middle if there is one, else the colony's.
    bool gatherSpot(float mx, float my, CellPos& spot) const;
    bool nearestFree(float x, float y, CellPos from, int radius, CellPos& out) const;
    void dropGoods(CellPos at, const std::string& thing, int count);
    // Where a visit's bought goods go down: its spot, or for a ship the first beacon.
    CellPos dropSpot(const Visit& visit) const;
    // Up to `count` of a thing from the stacks lying on `cells` (all the map when null), lowest id first. Returns how many.
    int takeFromMap(const std::string& thing, int count, const std::vector<CellPos>* cells = nullptr);
    int countOnMap(const std::string& thing, const std::vector<CellPos>* cells) const;
    // A ship needs a powered console (one `negotiator` can reach, if given) and a powered beacon. Empty when it may trade.
    std::string orbitalBlocker(Entity negotiator) const;
    bool builtAndRunning(Entity building) const;
    void arriveRequested();
    float sellFactor(const Def& def) const;
    void emit(EventType type, uint32_t visit, Entity thing, float amount, const std::string& message) const;

    Economy* economy_ = nullptr;
    int tile_ = -1;
    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    FighterSystem& fighters_;
    HealthSystem& health_;
    JobSystem& jobs_;
    RaidSystem& raids_;
    const DefDatabase& defs_;
    const GameTime& time_;
    Rng& rng_;
    uint64_t seed_;
    std::vector<CellPos> crowdPlaces_;
    std::function<bool(Entity)> kept_;
    std::function<std::string(uint64_t)> townRace_;
    TradeRules rules_;
    SlaveMarketRules marketRules_;
    SlaveMarketSpots market_;
    PrisonerSystem* prisoners_ = nullptr;
    CustomsSystem* customs_ = nullptr;
    TradeState state_;
    const TalentSystem* talents_ = nullptr;
    LandingSystem* landing_ = nullptr;
    float disadvantage_ = 0.0f;
    std::vector<Event>* events_ = nullptr;
    bool peace_ = false;
    std::function<void(Entity, uint64_t, bool, const std::string&)> looks_;
    std::function<void(Entity)> coldDresser_;
    std::function<void(const std::vector<Entity>&, const std::string&)> rides_;
    int traitPoints_ = -1;
    std::function<bool(Entity)> running_;
    TradeSystem* owner_ = nullptr;
    std::function<bool(const std::string&)> chiefWanted_;
};

}  // namespace colony
