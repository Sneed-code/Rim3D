#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Random.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace colony {

class AnimalSystem;
class CombatSystem;
class Farming;
class Fire;
class HealthSystem;
class Map;
class MoodSystem;
class NarratorSystem;
class Plants;
class PowerGrid;
class StateHasher;
class Things;
class Weather;
struct Event;
struct GameTime;

// Disasters and bad events (task T3, docs/design/disasters.md): the narrator's trouble that is not a raid, a
// disease or a prison break. Each is an incident worker (`NarratorSystem::setWorker`) that either does its
// harm at once (short circuit, crop blight, manhunter pack, mad animal) or starts a **condition** that lasts a
// while and is worked out here every step (solar flare, toxic fallout, volcanic winter, flashstorm, psychic
// drone, psychic soothe).
//
// Unreal does not include this header: it reads the Letter, DisasterStarted, DisasterEnded and LightningStrike
// events, and the shorthand in `Sim::disasters()` once the snapshot has a view of it.

enum class DisasterKind : uint8_t {
    SolarFlare,     // every power net is dark
    ToxicFallout,   // pawns outdoors take toxic buildup, plants outdoors die
    VolcanicWinter, // colder and darker
    Flashstorm,     // lightning strikes in a circle
    PsychicDrone,   // one sex's mood falls (`level` 0 to 3)
    PsychicSoothe,  // one sex's mood rises
    Cyclone,        // a storm from CycloneSystem is on its way or over the map (cyclone.md): only says so, the wind is worked there
    Eruption,       // likewise the volcano, from its first rumble until it dies down (volcano.md)
    VolcanicAsh,    // ash falls: dark, and bad to breathe out of doors
};
inline constexpr int kDisasterKindCount = 9;

COLONY_API const char* disasterKindName(DisasterKind kind);

// One condition that is on now. Saved as a whole (section "disasters").
struct DisasterCondition {
    DisasterKind kind = DisasterKind::SolarFlare;
    int64_t startedAt = 0;  // game second
    int64_t endsAt = 0;
    int level = 0;          // drone: 0 low to 3 extreme
    bool female = false;    // drone and soothe: the sex it works on
    CellPos centre;         // flashstorm: the middle of the storm
    float radius = 0.0f;    // flashstorm
    int64_t nextStrike = 0; // flashstorm: game second of the next bolt
};

// A crop plant with the blight: it spreads to the plants of its kind next to it and dies at `dies`.
struct BlightedPlant {
    CellPos cell;
    int64_t dies = 0;  // game second
};

struct DisasterState {
    uint64_t rngState = 0;
    uint64_t rngIncrement = 0;
    std::vector<DisasterCondition> active;  // in the order they began
    uint32_t started = 0;                   // conditions begun so far
    std::vector<BlightedPlant> blighted;    // in the order they caught it
};

class COLONY_API DisasterSystem {
public:
    DisasterSystem(NarratorSystem& narrator, PowerGrid& power, Weather& weather, Plants& plants, Farming& farming,
                   Things& things, HealthSystem& health, MoodSystem& mood, AnimalSystem& animals, Fire& fire,
                   CombatSystem& combat, const Map& map, const DefDatabase& defs, const GameTime& time, uint64_t seed);
    ~DisasterSystem();
    DisasterSystem(const DisasterSystem&) = delete;
    DisasterSystem& operator=(const DisasterSystem&) = delete;

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // Cells blight can't reach (a sealed glass house, docs/design/glass-houses.md). Not saved.
    void setShelter(std::function<bool(CellPos)> shelter) { shelter_ = std::move(shelter); }

    // Conditions something on the map keeps up without an end of their own (a Remnant cluster's machines, MechClusters.h):
    // whether one of this kind is on, and the drone's level on a colonist of a sex (-1 for none). Not saved here.
    void setCauses(std::function<bool(DisasterKind)> causes, std::function<int(bool female)> drone) {
        causes_ = std::move(causes);
        drone_ = std::move(drone);
    }
    // One of this kind is on, whatever keeps it up.
    bool felt(DisasterKind kind) const { return isActive(kind) || (causes_ && causes_(kind)); }

    // One game second, after the clock has advanced: ends the conditions that are over and works the rest.
    void step();

    // Conditions on now.
    const std::vector<DisasterCondition>& active() const { return state_.active; }
    bool isActive(DisasterKind kind) const;
    // Give the plant at `cell` the blight (if it is a `crop` and nothing shelters it); false if it can't catch it.
    bool blightPlant(CellPos cell, DefId crop);
    // Plants with the blight now.
    const std::vector<BlightedPlant>& blighted() const { return state_.blighted; }
    // Starts a condition now for `hours` game hours without the narrator (tests, dev tools). False if one of that kind is on.
    bool begin(DisasterKind kind, double hours);
    // Dev tools: the condition of this kind is over with the next step; the plants there are healthy again.
    void endNow(DisasterKind kind);
    void cureBlight(const std::vector<CellPos>& cells);

    // After loading a save.
    DisasterState state() const;
    void restore(const DisasterState& state);
    // Tells the power grid and the weather what the conditions that are on do to them. Every step, and once a loaded game's
    // clock is set: the grid steps before the disasters, and lit up for a second in the middle of a solar flare.
    void applyConditions();
    void hashState(StateHasher& h) const;

private:
    struct Numbers;
    bool begin(DisasterCondition condition);
    void registerWorkers();
    void emit(int type, const DisasterCondition& c, const char* verb);
    void hourly();
    void toxicHour();
    void breatheAsh();
    void blightHour();
    bool isBlighted(CellPos cell) const;
    void strike(DisasterCondition& storm);
    std::vector<Entity> colonists() const;
    std::vector<CellPos> colonistCells() const;

    bool ashKnown_ = true;  // somebody may still have it on the lungs (after loading: looked at once)
    NarratorSystem& narrator_;
    PowerGrid& power_;
    Weather& weather_;
    Plants& plants_;
    Farming& farming_;
    Things& things_;
    HealthSystem& health_;
    MoodSystem& mood_;
    AnimalSystem& animals_;
    Fire& fire_;
    CombatSystem& combat_;
    const Map& map_;
    const DefDatabase& defs_;
    const GameTime& time_;
    std::vector<Event>* events_ = nullptr;
    std::function<bool(CellPos)> shelter_;
    std::function<bool(DisasterKind)> causes_;
    std::function<int(bool)> drone_;
    Rng rng_;
    DisasterState state_;  // the random stream in it is only filled in by state()
    std::unique_ptr<Numbers> numbers_;
};

}  // namespace colony
