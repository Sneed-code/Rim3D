#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class CommanderSystem;
class DefDatabase;
class FighterSystem;
class HealthSystem;
class Map;
class RaidSystem;
class Rng;
class StateHasher;
class Things;
class TradeSystem;
struct GameTime;

// Friendly factions that fight beside the colony (docs/design/allies.md, sneed 2026-12-22).
//
// A contingent is a group of another faction's fighters on the colony's side. It comes because the colony asked for it
// (paid with goodwill by an ally, or with silver by anyone friendly enough) or, for an ally, by itself when a raid comes.
// It fights as a raid squad that goes for the colony's enemies (RaidSystem, FighterSystem::setAllies), and with enough
// people under a commander. When nobody is left to fight it picks up its wounded and goes home. How it was treated counts:
// its dead, and far more anyone the colony's own people shoot, cost goodwill, and shot at too often it goes home or
// turns on the colony.
//
// One of these per map. Another map's asks the colony's what each faction remembers (setOwner).

enum class AllyPay : uint8_t {
    Goodwill,   // an ally's military aid
    Silver,     // hired
    Volunteer,  // came by itself
};

enum class AllyPhase : uint8_t {
    Coming,     // on its way
    Fighting,
    Gathering,  // the fight is over: it lifts its wounded
    Leaving,    // walking off the map
    Resting,    // its able people are gone; downed ones lie here until some come back for them
};

struct Contingent {
    uint32_t id = 0;
    std::string faction;  // Factions defName
    AllyPay pay = AllyPay::Goodwill;
    AllyPhase phase = AllyPhase::Coming;
    float points = 0.0f;  // raid points it is bought with
    int64_t at = 0;       // game second it walks in; Resting: when somebody comes back for the wounded
    int edge = -1;        // the map edge it walks in at (-1 any)
    bool assault = false;  // it joins the colony's attack on a settlement: Sim::stepAssault walks it in
    std::vector<uint32_t> squads;  // its raid squads, sorted: the one it came as, then any that came for the wounded
    int started = 0;      // people it came with
    int lost = 0;         // of them dead
    int lostToYou = 0;    // of those, killed by the colony's own
    int accidents = 0;    // times the colony's own hit them
    int64_t lastHit = 0;  // step of the last of those
    int64_t quietSince = 0;  // game second since when it has had nobody to fight
    bool fought = false;  // it met an enemy
    bool broke = false;   // it lost too many and ran
    bool fetched = false;  // somebody has come back for the wounded already
};

// What a faction remembers.
struct AllyMemory {
    std::string faction;
    int64_t askAgainAt = 0;  // it can't be asked before this game second
    int helped = 0;          // contingents that came
    int lost = 0;            // people it lost beside the colony
    int lostToYou = 0;       // of them, to the colony's own
};

struct AllyState {
    uint32_t nextId = 1;
    uint32_t seenSquad = 0;  // raids with a lower id have been answered (or not) by volunteers
    int64_t nextThink = 0;
    std::vector<Contingent> contingents;  // in id order
    std::vector<AllyMemory> memory;       // in faction name order
};

// The numbers (AllyRules in data/defs/Rules/AllyRules.json); all ours except goodwillCost and askEveryHours (RimWorld's
// military aid, comms-console.md).
struct AllyRules {
    int thinkEverySeconds = 15;
    float goodwillCost = 31.0f;    // of a usual sized group
    float askEveryHours = 24.0f;
    float hireGoodwill = 0.0f;     // a faction that thinks this well of the colony can be hired
    float silverPerPoint = 1.25f;  // at goodwill 0...
    float silverBestShare = 0.75f;  // ...falling to this share of it at goodwill 100
    float sizeFactor[3] = {0.5f, 1.0f, 2.0f};  // a small, usual or large group: strength and price
    float enemyShare = 0.5f;       // a usual group is worth this share of the enemies on the map
    float pointsMin = 500.0f;      // but at least and at most this many raid points
    float pointsMax = 6000.0f;
    float pointsPerFighter = 130.0f;  // an enemy without a pawn kind counts as this many
    float arriveHours = 0.25f;     // plus hoursPerTile for each tile to its nearest settlement, arriveHoursMax at most
    float hoursPerTile = 0.05f;
    float arriveHoursMax = 1.5f;
    float volunteerChance = 0.35f;  // each ally's, when a raid comes
    float volunteerMinPoints = 400.0f;  // against a raid at least this big
    float volunteerShare = 0.4f;   // worth this share of it
    float quietSeconds = 300.0f;   // nobody to fight for this long: the fight is over
    float gatherSeconds = 3600.0f;  // it looks for its wounded this long at most
    float liftReach = 1.6f;        // metres
    float returnHours = 1.0f;      // after which somebody comes back for wounded left behind
    float lossGoodwill = 20.0f;    // if all of them die; each death its share
    float lossGoodwillHired = 8.0f;
    float helpedGoodwill = 5.0f;   // the enemy beaten side by side (not hired)
    float mournShare = 0.5f;       // this share of them dead: no help for mournDays
    float mournDays = 5.0f;
    int accidentsForgiven = 2;     // times the colony's own may hit them before it costs hitGoodwill
    int accidentGapSteps = 60;     // hits this close together are one
    float hitGoodwill = 3.0f;
    float killGoodwill = 15.0f;    // one of them killed by the colony's own
    int killsToLeave = 2;          // killed by the colony's own: they go home
    int killsToTurn = 3;           // and at this many they turn on it
    static AllyRules read(const DefDatabase& defs);
};

// What help from a faction would be now, for the window and the command.
struct AllyTerms {
    bool can = false;
    std::string why;       // in plain words, when it can't
    float points = 0.0f;   // raid points
    int people = 0;        // about how many that is
    float goodwill = 0.0f;  // the price, one of these two
    int silver = 0;
    float hours = 0.0f;    // until they walk in
};

class COLONY_API AllySystem {
public:
    AllySystem(Things& things, Map& map, HealthSystem& health, FighterSystem& fighters, RaidSystem& raids, CommanderSystem& commander,
               TradeSystem& trade, const DefDatabase& defs, const GameTime& time, Rng& rng);

    const AllyRules& rules() const { return rules_; }
    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // Another map: the colony's keeps the memory and its trade system the silver.
    void setOwner(AllySystem* owner) { owner_ = owner; }
    // Developer option "Nobody turns hostile" (docs/design/dev-travel.md): nobody to fight, so everyone goes home.
    void setPeace(bool on) { peace_ = on; }
    // How far a faction's nearest standing settlement is from this map in world tiles, and the map edge on that side.
    // False if it has none. Without it (or without a world) every faction is near.
    void setHomeFinder(std::function<bool(const std::string&, int&, int&)> finder) { home_ = std::move(finder); }

    // What `faction` would send now. `size` 0 small, 1 usual, 2 large. `assault`: to an attack on a settlement.
    AllyTerms terms(const std::string& faction, AllyPay pay, int size, bool assault) const;
    // Asks for it and pays. `edge` is where an attack's group walks in, `hours` from now. The new contingent's id, or 0 with why.
    uint32_t ask(const std::string& faction, AllyPay pay, int size, bool assault, int edge, float hours, std::string& error);
    // Sends a faction's people home (one still on its way turns round; nothing is paid back).
    bool sendHome(const std::string& faction, std::string& error);
    // An attack's group walked in as raid squad `squad`, or couldn't (0).
    void arrived(uint32_t contingent, uint32_t squad);
    // The attack is over: groups on their way to it turn round.
    void callOff();

    // The faction fights beside the colony here, whatever its goodwill.
    bool fighting(const std::string& faction) const;
    // One of the colony's own people or slaves in their right mind: what they do, the colony answers for.
    bool colonysOwn(Entity pawn) const;
    // Able enemies of the colony standing on the map, and their raid points.
    int enemies(float* points = nullptr) const;
    // Its people on the map who are up, and those down.
    void count(const Contingent& c, int& able, int& downed) const;

    // Contingents arrive, stop fighting, lift their wounded and go. After the raids, before the commander.
    void step();
    // The combat hurt hook. Only noted: settle() answers it.
    void hurt(Entity victim, Entity attacker);
    // At the end of the step: what this step's hits and deaths (`events`, killers named) mean for those who came to help.
    void settle(const std::vector<Event>& events);

    const AllyState& state() const { return state_; }
    bool restore(AllyState state, std::string& error);
    void hashState(StateHasher& h) const;

private:
    int64_t now() const;
    std::string nameOf(const std::string& faction, bool capital) const;
    void say(const Contingent* c, const std::string& faction, std::string message);
    Contingent* bySquad(uint32_t squad);
    AllyMemory& memory(const std::string& faction);
    const AllyMemory* remembered(const std::string& faction) const;
    TradeSystem& bank() const { return owner_ != nullptr ? owner_->trade_ : trade_; }
    void change(const std::string& faction, float goodwill, const char* why);
    void people(const Contingent& c, std::vector<Entity>& able, std::vector<Entity>& downed) const;
    void walkIn(Contingent& c);
    void volunteers();
    void think(Contingent& c);
    void gather(Contingent& c);
    void lift(Contingent& c);
    void goHome(Contingent& c, const char* why);
    void finish(const Contingent& c);
    void turn(const std::string& faction);

    Things& things_;
    Map& map_;
    HealthSystem& health_;
    FighterSystem& fighters_;
    RaidSystem& raids_;
    CommanderSystem& commander_;
    TradeSystem& trade_;
    const DefDatabase& defs_;
    const GameTime& time_;
    Rng& rng_;
    AllyRules rules_;
    AllyState state_;
    AllySystem* owner_ = nullptr;
    bool peace_ = false;
    std::vector<Event>* events_ = nullptr;
    std::function<bool(const std::string&, int&, int&)> home_;
    std::vector<std::pair<Entity, Entity>> hits_;  // (victim, attacker) of this step; empty between steps
};

COLONY_API const char* allyPhaseName(AllyPhase phase);

}  // namespace colony
