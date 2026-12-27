#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

struct Position;
class AnimalSystem;
class DefDatabase;
class FighterSystem;
class HealthSystem;
class Map;
class MonsterSystem;
class Rng;
class StateHasher;
class Things;
struct BurrowView;  // Snapshot.h
struct GameTime;

// What the insects of a brood mound notice, and the colony's order to destroy one (docs/design/monsters.md "Insects think").
//
//  - Noise: shots, blasts, picks and drills near a mound add up there and fade again. A little sends a few insects to look;
//    a lot, or one of them hurt, turns out the whole nest, which then follows further from home.
//  - Drilling: a deep drill at work now and then wakes insects far below. A warning, and a while later they come up beside it.
//  - The order: the armed colonists (or only those the player drafted) go to the mound and take it apart, fighting whatever
//    comes at them on the way, then go back to work.
//
// Numbers: the `nest` block of the Hive def.
struct COLONY_API MoundRules {
    // How loud a thing is and how far off a mound hears it, in metres; it counts less the further off it is.
    float shot = 1.0f;              // heard as far as the animals hear the gun (AnimalSystem::hearingOf)
    float blast = 3.0f, blastRange = 70.0f;
    float dug = 0.6f, digRange = 18.0f;       // a rock cell breaking
    float digging = 0.1f;                     // a pick at work, every kMoundCheckEvery steps
    float drilling = 0.15f, drillRange = 40.0f;  // a drill at work, the same
    double halfLife = 1200.0;       // seconds in which half of it is forgotten
    float scoutAt = 1.0f;           // noise that sends `scouts` insects to look, once in `scoutEvery` seconds
    int scouts = 2;
    double scoutEvery = 900.0;
    float angryAt = 6.0f;           // noise that turns the nest out
    double angrySeconds = 1800.0;
    float angryLeash = 60.0f;       // metres from its mounds an angry nest follows
    float nestRange = 20.0f;        // mounds this near to each other are one nest
    float intruderRange = 20.0f;    // whoever is this near the noise is who made it
    // Drilling (RimWorld's deep drill infestation).
    double drillMtbDays = 0.0;      // mean days of drilling between two of them for one drill; 0: never
    double drillCooldownDays = 7.0;
    float drillCooldownRange = 10.0f;
    double drillDelay = 840.0;      // seconds between the warning and the insects
    float drillPoints = 200.0f;     // combat power that comes up, at least, and at most
    float drillPointsMost = 1000.0f;
};

struct MoundHive {
    Entity hive = kNoEntity;
    float noise = 0.0f;
    CellPos heard;             // where most of it came from
    int64_t scoutAfter = 0;
    int64_t angryUntil = 0;
    friend bool operator==(const MoundHive&, const MoundHive&) = default;
};

struct MoundDig {
    CellPos cell;
    int64_t due = 0;
    float points = 0.0f;
    friend bool operator==(const MoundDig&, const MoundDig&) = default;
};

struct MoundDrill {
    CellPos cell;
    int64_t until = 0;         // nothing comes up at a drill near here before
    friend bool operator==(const MoundDrill&, const MoundDrill&) = default;
};

struct MoundState {
    std::vector<MoundHive> hives;    // only mounds that have heard something
    std::vector<MoundDig> digs;
    std::vector<MoundDrill> drills;
    std::vector<Entity> marked;     // mounds the player wants destroyed, in the order they were marked
    std::vector<Entity> party;      // the colonists sent
    std::vector<Entity> called;     // those of them this drafted, and lets go again afterwards
    friend bool operator==(const MoundState&, const MoundState&) = default;
};

class COLONY_API MoundSystem {
public:
    MoundSystem(Things& things, Map& map, HealthSystem& health, FighterSystem& fighters, AnimalSystem& animals, MonsterSystem& monsters,
               const DefDatabase& defs, const GameTime& time, Rng& rng);

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    const MoundRules& rules() const { return rules_; }

    // Sends the colony at a mound, or calls it off. Sends the drafted colonists if there are any, else every armed one that can go.
    bool order(Entity hive, bool on, std::string& error);
    bool ordered(Entity hive) const;
    bool isHive(Entity thing) const;
    // 0 quiet, 1 some of its insects have gone to look, 2 it is out to kill.
    uint8_t mood(Entity hive) const;
    // Metres from this mound at which its insects give someone up; `usual` unless it is angry.
    float leashOf(Entity hive, float usual) const;
    // The insects begin to dig their way up beside `cell` (the drill's incident; a dev tool and test hook).
    void digUp(CellPos cell, float points, double seconds);

    // The ground heaving where insects are on their way up, for Unreal to draw like a burrower's trail.
    void addDigging(std::vector<BurrowView>& out) const;

    // Once a game second, with the events of the step.
    void step(const std::vector<Event>& events, size_t from);
    // At the end of every step: mounds and people gone from the world are out of its lists, so a game saved now loads.
    void dropGone();

    const MoundState& state() const { return state_; }
    bool restore(MoundState state, std::string& error);
    void hashState(StateHasher& h) const;

private:
    MoundHive& entry(Entity hive);
    void hear(const std::vector<Entity>& hives, CellPos at, float loudness, float range);
    void anger(const std::vector<Entity>& hives, Entity hive, Entity target);
    void look(const std::vector<Entity>& hives);
    void workNoise(const std::vector<Entity>& hives);
    void drillStep(Entity drill, CellPos cell);
    void digStep();
    void raidStep();
    void endRaid();
    bool canGo(Entity pawn) const;
    bool insect(Entity e) const;
    Entity hiveOf(const std::vector<Entity>& hives, const Position& at, float range) const;
    std::vector<Entity> insectsOf(const std::vector<Entity>& hives, Entity hive) const;
    Entity personNear(CellPos cell, float range) const;
    void news(const char* what, Entity thing, CellPos cell, int count);

    Things& things_;
    Map& map_;
    HealthSystem& health_;
    FighterSystem& fighters_;
    AnimalSystem& animals_;
    MonsterSystem& monsters_;
    const DefDatabase& defs_;
    const GameTime& time_;
    Rng& rng_;
    std::vector<Event>* events_ = nullptr;
    MoundRules rules_;
    MoundState state_;
    DefId hiveDef_;
    std::vector<DefId> insectDefs_;
    std::vector<uint8_t> drillDefs_;  // by DefId.value: 1 for a deep drill
};

}  // namespace colony
