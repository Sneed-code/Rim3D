#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"
#include "ColonySim/ThreatMap.h"
#include "ColonySim/WarMemory.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;
class FighterSystem;
class HealthSystem;
class Map;
class RaidSystem;
class SquadSystem;
class StateHasher;
class Things;
struct GameTime;

// The commander above the squads (docs/design/commander.md). An army is one side's fighters under one commander: it splits
// them into groups (each one a CommandSquad of Squads.h), picks where to attack, keeps some back, sends them where the fight
// goes badly, and pulls out when it is beaten. It only gives squad orders: the squads place their members and the fighter AI
// does the fighting, as ever. Big raids get one by themselves; any other side (the player's too) gets one by CommanderCommand.
//
// Unreal does not include this header: it reads `armies` from the snapshot and sends CommanderCommand.

enum class ArmyStance : uint8_t { Attack, Defend };

enum class ArmyPhase : uint8_t {
    FormUp,    // the groups walk to where each one attacks from
    Fight,     // attacking (or holding, for a defending army)
    Withdraw,  // beaten: on the way back
};

// What a group is for.
enum class ArmyJob : uint8_t { Main, Flank, Scout, Feint, Reserve };
inline constexpr int kArmyJobCount = 5;

// What it is doing now.
enum class ArmyTask : uint8_t {
    March,    // to its place round the enemy, one leg of the way at a time
    Ready,    // there, waiting for the word
    Attack,   // going for the objective
    Wait,     // held back behind the others
    Help,     // on its way to a group in trouble
    Regroup,  // broke and fell back; it comes back as a reserve
    Post,     // defending: holding its part of the line
};
inline constexpr int kArmyTaskCount = 7;

// What a unit is, for choosing its job. Everything is on foot until something says otherwise (setUnitSorter).
enum class ArmyUnit : uint8_t { Foot, Rider, Vehicle, Drone, Mech };
inline constexpr int kArmyUnitCount = 5;

inline constexpr int kArmyNoBearing = 99;  // ArmyGroup::at before its first leg

struct ArmyGroup {
    uint32_t squad = 0;  // its CommandSquad
    ArmyJob job = ArmyJob::Main;
    ArmyTask task = ArmyTask::March;
    int64_t taskSince = 0;  // game second
    int bearing = 0;        // where round the objective it attacks from, in steps of 15 degrees from the army's front
    int at = kArmyNoBearing;  // the bearing it has got to
    uint32_t helps = 0;     // Help: the squad it goes to
    CellPos cell;           // where it was sent last
};

struct Army {
    uint32_t id = 0;
    FactionId side = 0;
    uint32_t raid = 0;  // the raid squad it is (Raids.h), 0 for none
    ArmyStance stance = ArmyStance::Attack;
    ArmyPhase phase = ArmyPhase::FormUp;
    std::string style;  // CommanderRules styles[].name
    std::vector<Entity> members;  // in id order; those the player takes out are dropped, the fallen stay
    int started = 0;
    CellPos objective;
    float frontX = 0.0f;  // from the objective toward where the army came from (unit vector)
    float frontY = -1.0f;
    float rallyX = 0.0f;  // where it started
    float rallyY = 0.0f;
    int64_t phaseSince = 0;
    int64_t contactAt = 0;    // first met the enemy, 0 not yet
    int64_t lastContact = 0;
    int64_t lastSent = 0;     // last sent a reserve
    bool probed = false;      // scouts first: the main attack has been aimed by what they found
    int beaten = 0;           // looks in a row at which it was outmatched with nothing left to send
    int64_t nextThink = 0;
    int tries = 0;            // times it pulled back to come again from another side
    std::vector<ArmyGroup> groups;
};

// Saved as a whole (Save.cpp section "commander").
struct CommanderState {
    uint32_t nextId = 1;
    bool raidsOn = true;                  // big raids get a commander
    std::vector<FactionId> without;       // sides whose raids don't (tests and the battle bench)
    std::vector<Army> armies;             // in id order
    // What the factions know of this map and what the raids on it have seen (WarMemory.h).
    bool planning = true;                 // false: raids forget, don't scout or regroup, and small ones have no commander
    std::vector<WarMemory> memories;      // in faction name order
    std::vector<RaidNotes> notes;         // in raid order
};

// The numbers (CommanderRules in data/defs/Rules/CommanderRules.json; all ours).
struct CommanderRules {
    struct Part {
        ArmyJob job = ArmyJob::Main;
        float share = 1.0f;
        int bearing = 0;  // steps of 15 degrees from the bearing the army attacks on
    };
    struct Style {
        std::string name;
        std::string says;           // the ArmyOrder event's words when it begins
        float weight = 1.0f;
        int minSize = 0;            // armies smaller than this don't use it
        std::vector<std::pair<std::string, float>> byFaction;  // factors on the weight, by Factions defName...
        std::vector<std::pair<std::string, float>> byTech;     // ...and by its techLevel
        std::vector<Part> parts;
        float commitSeconds = 15.0f;  // a reserve nobody has needed goes in this long after contact
        float breakLost = 0.5f;       // share of the army lost at which it pulls out
    };
    std::vector<Style> styles;
    bool raids = true;             // big raids get a commander in a new game
    // Factions with `tactics` 1 and more (docs/design/factions.md):
    int smallRaidMin = 5;          // raids this small have one too
    int smallGroupMin = 2;         // ...and split into groups this small
    int regroups = 1;              // times a beaten attack is broken off and tried from another side...
    float regroupRatio = 3.0f;     // ...and by no more than this many to one: then it is over
    float regroupLost = 0.3f;      // ...while it has lost no more than this
    float regroupSeconds = 20.0f;  // it gathers itself this long
    float spotDays = 25.0f;        // a gun seen, or a place where they fell, is worth less every day and forgotten after this
    float gunReach = 30.0f;        // a way in that passes this close to a remembered gun is covered by it
    float fallenReach = 14.0f;
    float gunCost = 1.0f;          // choosing the way in: for each gun that covers all of it,
    float fallenCost = 0.8f;       // for each one of theirs who fell on it,
    float wayRoll = 0.6f;          // and a roll up to this
    int wayTries = 14;             // ways in they weigh up
    float seeRange = 60.0f;
    int raidMin = 14;              // raids of fewer pawns fight as one squad, as before
    int groupMin = 4;              // a part smaller than this joins the main group
    int thinkEvery = 45;           // game seconds (steps) between an army's looks at itself
    float standOff = 45.0f;        // metres from the objective at which groups form up
    float feintOff = 30.0f;        // a feint shows itself this close
    int arcStep = 3;               // walking round the enemy, a leg is at most this many 15 degree steps
    float arrive = 9.0f;           // a group's middle this close to its place is there
    float formUpSeconds = 45.0f;   // longest wait for everyone to be in place
    float flankSeconds = 25.0f;    // once the fight is on, a flank still on its way turns in after this long
    float probeSeconds = 12.0f;    // scouts fight this long before the main attack is aimed
    float engageShare = 0.3f;      // a marching group facing enemies worth this share of itself stops marching and fights
    float nearRange = 40.0f;       // an enemy counts against the group nearest to it, this close
    float reserveGap = 22.0f;      // a reserve stays this far behind the main group
    float reserveDrift = 10.0f;    // and moves up when it is this far from there
    float helpRatio = 1.25f;       // enemies per own fighter at which a group is in trouble...
    float helpLost = 0.25f;        // ...or this share of it down
    float sendSeconds = 5.0f;      // at least this long between two reserves sent
    float pressSeconds = 10.0f;    // a group pinned this long that isn't outnumbered is told to go on
    float withdrawRatio = 2.2f;    // enemies known per own fighter, with no reserve left, at which it pulls out
    int withdrawLooks = 4;         // looks in a row
    float retarget = 8.0f;         // metres the objective moves before the groups are told
    float angleCost = 1.0f;        // choosing where to attack: per 15 degrees round,
    float threatCost = 1.0f;       // per enemy known on that side,
    float blockedCost = 12.0f;     // for a way in that is all walls and water,
    float bearingRoll = 3.0f;      // and a roll up to this
    float postRadius = 14.0f;      // defending: the line stands this far from what it defends
    float quietSeconds = 15.0f;    // no enemy for this long: the attack is over, or defenders go back to their posts
    std::array<ArmyJob, kArmyUnitCount> unitJobs{ArmyJob::Main, ArmyJob::Flank, ArmyJob::Main, ArmyJob::Scout, ArmyJob::Main};
};

// An order a group just got, for things that follow an army without being fighters in it (setOrderHook).
struct ArmyOrder {
    uint32_t army = 0;
    FactionId side = 0;
    uint32_t squad = 0;
    ArmyJob job = ArmyJob::Main;
    ArmyTask task = ArmyTask::March;
    CellPos cell;
};

class COLONY_API CommanderSystem {
public:
    CommanderSystem(Things& things, Map& map, FighterSystem& fighters, HealthSystem& health, SquadSystem& squads, RaidSystem& raids,
                    const DefDatabase& defs, const GameTime& time, uint64_t seed);

    const CommanderRules& rules() const { return rules_; }
    const CommanderState& state() const { return state_; }
    void setEventLog(std::vector<Event>* events) { events_ = events; }

    // Riders, vehicles, drones and mechs: says what a fighter is, so it gets the job rules().unitJobs names for it. A pure
    // function of the sim's state (it isn't saved). Unset, everyone is on foot.
    void setUnitSorter(std::function<ArmyUnit(Entity)> sorter) { sorter_ = std::move(sorter); }
    // Called with every order a group gets: a unit that is no Fighter (a crewed vehicle, a drone swarm) can follow it.
    void setOrderHook(std::function<void(const ArmyOrder&)> hook) { hook_ = std::move(hook); }

    // Commands (CommanderCommand). `pawns` become one army going for `cell` or defending it. `style` is a style's name, or
    // empty for a pick. The player's pawns are drafted. False with a reason in plain words.
    bool start(const std::vector<Entity>& pawns, ArmyStance stance, CellPos cell, const std::string& style, std::string& error);
    // The armies `pawns` are in end; they stay where they are.
    bool stop(const std::vector<Entity>& pawns, std::string& error);
    // Raids get commanders or not: all of them (`side` 0) or one side's.
    void setRaids(bool on, FactionId side);

    // The raid squad `raid` is under a commander: it gives the members their orders (RaidSystem asks).
    bool commandsRaid(uint32_t raid) const;
    // The raid runs or is over: its army ends.
    void releaseRaid(uint32_t raid);

    // Planning (CommanderPlans.cpp, docs/design/commander.md "Plans and memory").
    void setPlanning(bool on) { state_.planning = on; }
    // How much a faction thinks: 0 straight in, 1 a commander and a memory, 2 scouts too. 0 while planning is off.
    int tactics(const std::string& faction) const;
    const WarMemory* memory(const std::string& faction) const;
    // What it costs to walk from `entry` to `target`, by what the faction remembers.
    float danger(const std::string& faction, CellPos entry, CellPos target) const;
    // A factor on how much a strategy appeals to the faction, by what beat it before.
    float strategyFactor(const std::string& faction, RaidStrategyId strategy) const;
    // Somebody of raid `raid` got off the map: what the raid saw is known at home. `scouts`: they had a good look.
    void reported(uint32_t raid, bool scouts);
    // `watcher` looks round: guns and people it can see go in its raid's notes (scouts, who don't fight).
    void lookAround(uint32_t raid, Entity watcher);

    const Army* find(uint32_t id) const;
    // The army that `squad` (a CommandSquad id) is a group of, 0 for none.
    uint32_t armyOfSquad(uint32_t squad) const;

    // After the raids, before the squads.
    void step();

    bool restore(CommanderState state, std::string& error);
    void hashState(StateHasher& h) const;

    // Counters for tests and simrun.
    struct Stats {
        uint64_t armies = 0;
        uint64_t helped = 0;     // reserves (or idle groups) sent to a group in trouble
        uint64_t committed = 0;  // reserves sent in with nobody in trouble
        uint64_t rejoined = 0;   // broken groups that came back as a reserve
        uint64_t pulledOut = 0;
        uint64_t regrouped = 0;  // attacks broken off to come again from another side
    };
    const Stats& stats() const { return stats_; }

private:
    struct GroupLook {
        int members = 0;
        int able = 0;
        int started = 0;
        float x = 0.0f;
        float y = 0.0f;
        float facing = 0.0f;  // enemies counted against it
        bool engaged = false;
        Entity lead = kNoEntity;
    };
    struct Foe {
        Entity pawn = kNoEntity;
        float x = 0.0f;
        float y = 0.0f;
        float weight = 1.0f;
    };
    void adoptRaids();
    bool begin(Army army, std::string& error);
    void split(Army& army, const CommanderRules::Style& style, int bearing);
    const CommanderRules::Style& pickStyle(const Army& army, const std::string& faction) const;
    const CommanderRules::Style& styleOf(const Army& army) const;
    void look(Army& army);
    void think(Army& army);
    void thinkFormUp(Army& army);
    void thinkFight(Army& army);
    void thinkDefend(Army& army);
    // The bearing to attack on, by what the army knows of the enemy and the way in.
    int chooseBearing(const Army& army, CellPos from) const;
    bool placeAt(const Army& army, int bearing, float off, CellPos from, CellPos& out) const;
    bool openNear(CellPos at, CellPos from, int radius, CellPos& out) const;
    // The next leg toward a group's bearing, or Ready.
    void march(Army& army, size_t i);
    bool give(Army& army, size_t i, ArmyTask task, uint8_t goal, CellPos cell, float radius = 0.0f);
    void attack(Army& army, size_t i);
    void holdBack(Army& army, size_t i);
    int worst(const Army& army, size_t except) const;
    void withdraw(Army& army);
    // Breaks a beaten attack off, to come again from another side. False when it is too late or it has tried already.
    bool regroup(Army& army, float against);
    void thinkRegroup(Army& army);
    void watchRaids();
    RaidNotes* notesOf(uint32_t raid);
    void learn(const RaidNotes& notes, bool scouts);
    float spotWorth(const WarSpot& spot) const;
    int raidMinOf(const std::string& faction) const;
    int groupMinOf(const Army& army) const;
    // Ends the army; its squads go too unless `keep`.
    void dissolve(Army& army, bool keep);
    void say(const Army& army, std::string message, CellPos cell);
    int64_t now() const;
    int64_t steps(float seconds) const;

    Things& things_;
    Map& map_;
    FighterSystem& fighters_;
    HealthSystem& health_;
    SquadSystem& squads_;
    RaidSystem& raids_;
    const DefDatabase& defs_;
    const GameTime& time_;
    uint64_t seed_;
    CommanderRules rules_;
    CommanderState state_;
    Stats stats_;
    std::vector<Event>* events_ = nullptr;
    std::function<ArmyUnit(Entity)> sorter_;
    std::function<void(const ArmyOrder&)> hook_;
    // Scratch of one look; nothing of it lasts between armies.
    std::vector<GroupLook> looks_;
    std::vector<Foe> foes_;
    std::vector<uint32_t> stamp_;  // by entity index
    uint32_t stampNow_ = 0;
    int able_ = 0;
};

COLONY_API const char* armyJobName(ArmyJob job);
COLONY_API const char* armyTaskName(ArmyTask task);
COLONY_API const char* armyPhaseName(ArmyPhase phase);

}  // namespace colony
