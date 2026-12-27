#pragma once

#include "ColonySim/Aircraft.h"
#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class AnimalSystem;
class DefDatabase;
class HealthSystem;
class Map;
class RidingSystem;
class StateHasher;
class Things;
struct Event;
struct GameTime;

// Calling your own mount (sneed 2026-12-27, docs/design/mount-calls.md): the player's own horse, utahraptor and motorcycle, one
// of each. The first of a kind the player rides is theirs. Called, it comes from where it is, or from out of sight nearby when
// it is far away, on a way it can really take; sent away, it goes off out of sight and is kept there. Dead or wrecked, another
// comes after `respawnSeconds`. Nothing is ever got out of one: no butchering, dead or alive.
//
// Unreal sends MountCallCommand to the colony's sim, whichever map the player is on, and reads Sim::mountCalls() for its menu.

enum class CallKind : uint8_t { Horse, Raptor, Motorcycle };
inline constexpr int kCallKinds = 3;

// On an animal that is coming or going by itself: the call moves it (with a Mount, so nothing else does).
struct Called {};

// One of the player's mounts, kept by the colony's sim.
struct CallRecord {
    bool owned = false;
    std::string def;
    std::string name;       // the player's name for an animal
    uint32_t serial = 0;
    uint64_t look = 0;
    bool female = false;
    int64_t bornAt = 0;
    bool out = false;       // its body is on a map; else it is away, or dead until readyAt
    bool lost = false;      // it died: what comes next is another
    int tile = -1;          // the world tile of that map, -1 without a world
    float hp = 1.0f;        // the share it had when it was last seen
    float fuel = -1.0f;     // a machine's tank (Aircraft::fuel)
    int64_t readyAt = 0;    // the step it can come from
};

// One on its way, kept by the sim of the map it is on.
struct CallRun {
    uint8_t kind = 0;
    Entity animal = kNoEntity;  // the one or
    uint32_t craft = 0;         // the other
    Entity caller = kNoEntity;
    bool leaving = false;
    std::vector<std::pair<float, float>> way;  // metres, the first where it started
    uint32_t next = 1;
    float aimedX = 0.0f;  // where the caller stood when the way was made
    float aimedY = 0.0f;
    float pace = 0.0f;    // an animal: metres a step
    int stuck = 0;
    int backing = 0;
    int tries = 0;
    int waited = 0;       // steps somebody has been in its way
    int64_t since = 0;    // the step it set out
    int64_t planAt = 0;   // no new way before this step
};

struct MountCallState {
    std::array<CallRecord, kCallKinds> records;  // the colony's sim only
    int8_t last = -1;                            // the kind called, or ridden, last
    std::vector<CallRun> runs;                   // this map
};

// For the player's menu.
enum class CallState : uint8_t { None, Away, Here, Coming, Leaving, Hurt, Resting, Dead };
struct CallView {
    CallState state = CallState::None;  // None: the player hasn't one of that kind
    std::string label;                  // its name, or what it is
    int waitSeconds = 0;                // real seconds at 1x until it can be called (Resting, Dead)
    bool last = false;
};

// The numbers (MountCallRules in data/defs/Rules). All ours.
struct MountCallRules {
    float respawnSeconds = 600.0f;  // real seconds at 1x until another comes for one that died
    float nearM = 90.0f;            // on its own feet from this far off; farther away it is brought closer first, unseen
    float comeFrom = 50.0f;         // metres of way it likes to come from then...
    float comeMin = 18.0f;          // ...and never nearer than this
    float comeMax = 80.0f;
    float openMin = 42.0f;          // with nowhere hidden: at least this far off
    float stopAt = 3.0f;            // how near it stops
    float besideM = 7.0f;           // called standing this near, it is sent away instead
    float goneM = 28.0f;            // sent away, it is gone once it is out of sight and this far off...
    float goneSeconds = 20.0f;      // ...or this long after, out of sight or not
    float giveUpSeconds = 60.0f;
    float again = 6.0f;             // the caller walked this far from where it was going: a new way
    float bikeSpeed = 13.0f;        // m/s
    float restBelow = 0.9f;         // sent away with less of its health than this, it rests for that share of respawnSeconds
    int waitGameSeconds = 5400;     // how long an animal stands and waits where it stopped

    static MountCallRules read(const DefDatabase& defs);
};

// The ways and the coming and going, on one map.
class COLONY_API MountCallSystem {
public:
    MountCallSystem(Things& things, Map& map, HealthSystem& health, AnimalSystem& animals, AircraftSystem& aircraft, RidingSystem& riding,
                    const DefDatabase& defs, const GameTime& time);

    const MountCallRules& rules() const { return rules_; }
    static int kindOf(const Def& def);  // a CallKind, or -1

    // Where one could come to (x, y) from, out of sight, with its way there. False: from nowhere.
    bool wayIn(bool machine, DefId def, Entity caller, float viewX, float viewY, std::vector<std::pair<float, float>>& way) const;
    // From where it is. False: no way.
    bool wayFrom(bool machine, DefId def, Entity caller, float x, float y, std::vector<std::pair<float, float>>& way) const;
    // Off to somewhere the caller doesn't see. False: nowhere to go.
    bool wayOut(bool machine, DefId def, Entity caller, float x, float y, std::vector<std::pair<float, float>>& way) const;

    void start(CallRun run);
    void stop(uint8_t kind);  // it stays where it is
    const CallRun* run(uint8_t kind) const;
    bool sees(Entity caller, float x, float y) const;

    // Before the machines drive. `gone`: the kinds that are out of the caller's sight and to be put away now.
    void step(std::vector<Event>& events, std::vector<uint8_t>& gone);

    MountCallState& state() { return state_; }
    const MountCallState& state() const { return state_; }
    bool restore(MountCallState state, std::string& error);  // after the entities and the machines
    void hashState(StateHasher& h) const;

private:
    struct Flood;
    bool fits(float x, float y, float radius) const;
    // Every place within `far` metres of way from the starting cells. `climb` > 0: no step up steeper than that, going to the
    // starting cells (`inward`) or from them.
    void flood(const std::vector<CellPos>& from, float radius, float climb, bool inward, float far, Flood& out) const;
    std::vector<CellPos> besideCaller(Entity caller, float radius) const;
    bool backTo(const Flood& f, int cell, bool inward, bool machine, float climb, std::vector<std::pair<float, float>>& way) const;
    bool stepAnimal(CallRun& run, std::vector<Event>& events);
    bool stepCraft(CallRun& run, std::vector<Event>& events);
    bool replan(CallRun& run);
    float clearAhead(const CallRun& run, float x, float y, float hx, float hy, float look) const;
    void arrived(const CallRun& run, std::vector<Event>& events, bool gaveUp);
    void letGo(const CallRun& run);

    Things& things_;
    Map& map_;
    HealthSystem& health_;
    AnimalSystem& animals_;
    AircraftSystem& aircraft_;
    RidingSystem& riding_;
    const DefDatabase& defs_;
    const GameTime& time_;
    MountCallRules rules_;
    MountCallState state_;
};

}  // namespace colony
