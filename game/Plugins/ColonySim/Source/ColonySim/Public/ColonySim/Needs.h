#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"

#include <entt/entity/fwd.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class HealthSystem;
class Things;

// Food and rest, hourly schedules and beds (task C6). See docs/design/needs.md.
//
// Unreal does not include this header: it reads each pawn's food and rest from the snapshot and
// changes schedules and bed owners through commands (docs/design/bridge.md).

// What a pawn should be doing in an hour of the day (RimWorld's timetable).
enum class ScheduleKind : uint8_t {
    Anything,  // work, and sleep when tired
    Work,      // work; sleeps only when very tired
    Joy,       // recreation: no work; the pawn plays, sits or strolls (Recreation.h)
    Sleep,     // go to bed when rested less than NeedRules.rest.fallAsleepBelow
};

COLONY_API const char* scheduleKindName(ScheduleKind kind);

// A pawn's food and rest, 0 (empty) to 1 (full), as RimWorld's Food and Rest needs. Pawns that
// work have them when the defs have a NeedRules def.
struct Needs {
    float food = 1.0f;
    float rest = 1.0f;
    // Malnutrition severity, 0 to 1: rises while food is 0, falls otherwise; death at 1.
    float malnutrition = 0.0f;
    // The game second before which the pawn doesn't look for food again after finding none.
    int64_t foodSearchAfter = 0;
    // A colonist's physique (docs/design/body-builds.md): how much fatter and stronger food and work have made them than
    // they came, -1 to 1 each. 0 for everyone else.
    float fat = 0.0f;
    float muscle = 0.0f;
};

// How food and hard work change a colonist's body, and what the body then does for them (Rules/NeedRules `physique`; ours,
// RimWorld has none). Each day fat and muscle go `ratePerDay` of the way to where this day's food and work would settle.
struct PhysiqueRules {
    bool present = false;
    float fatPerDay = 0.0f;
    float musclePerDay = 0.0f;
    float fatFed = 0.0f;           // where fat settles by hunger band
    float fatHungry = 0.0f;
    float fatStarving = 0.0f;
    float fatHardWork = 0.0f;      // added while at hard work
    float muscleHardWork = 0.0f;
    float muscleRest = 0.0f;
    float muscleStarving = 0.0f;
    float most = 0.0f;             // neither goes further than this from 0
    float meleePerMuscle = 0.0f;   // shares added at 1
    float meleePerFat = 0.0f;
    float carryPerMuscle = 0.0f;
    float hungerPerMuscle = 0.0f;
    float hungerPerFat = 0.0f;
    COLONY_API static PhysiqueRules read(const DefDatabase& defs);

    // What shows and counts: steps of a twentieth, so a few hours' drift is nothing at all.
    static float shown(float v) { return std::round(v * 20.0f) / 20.0f; }
    float melee(const Needs* n) const { return n ? 1.0f + meleePerMuscle * shown(n->muscle) + meleePerFat * shown(n->fat) : 1.0f; }
    float carry(const Needs* n) const { return n ? 1.0f + carryPerMuscle * shown(n->muscle) : 1.0f; }
    float hunger(const Needs* n) const { return n ? 1.0f + hungerPerMuscle * shown(n->muscle) + hungerPerFat * shown(n->fat) : 1.0f; }
};

// One entry per hour of the day, 0 to 23.
struct Schedule {
    std::array<ScheduleKind, 24> hours{};  // all Anything
};

// On a bed building (a def with `building.bed`): who sleeps in it. A pawn owns at most one bed.
struct Bed {
    std::vector<Entity> owners;  // at most the def's `building.sleepingSlots`; slot i is the i-th footprint cell
};

// How high a bed's mattress is over the floor, metres: visual.sleepHeight, a bunk bed's visual.sleepHeights by bunk; without
// either a bedroll's pad, a sleeping spot's bare ground, or an ordinary bed.
COLONY_API float mattressTop(const Def& bed, size_t bunk = 0);

// The numbers from the NeedRules def (data/defs/Rules). `present` is false when the defs have
// none, in which case pawns get no needs.
struct COLONY_API NeedRules {
    bool present = false;

    // Food: 1 is a full stomach. A pawn seeks food below `seekBelow`.
    float foodSeekBelow = 0.3f;
    float foodHungryBelow = 0.25f;
    float foodRavenousBelow = 0.125f;
    // Fall rate is the pawn def's `race.foodPerDay` times these factors for the three bands.
    float foodFallFactorFed = 1.0f;
    float foodFallFactorHungry = 0.5f;
    float foodFallFactorRavenous = 0.25f;
    float defaultFoodPerDay = 1.6f;
    float malnutritionPerDay = 0.48f;
    double ingestSeconds = 720.0;  // eating one sitting of a food whose def has no `ingestible.baseIngestSeconds`
    int maxNumToIngestAtOnce = 20;
    float eatSpotRadius = 40.0f;  // how far from the food a chair at a table is looked for, metres
    // sneed (2026-11-16): better food fills more. A food's nutrition is its def's `stats.nutrition` times the factor
    // for its `ingestible.preferability` (`food.nutritionFactor.<preferability>`, 1 for any not listed).
    std::vector<std::pair<std::string, float>> nutritionFactors;
    // sneed (2026-11-16): a starving pawn (an empty stomach, malnutrition building) moves, attacks and works at
    // this fraction of its speed (`food.starvingSpeedFactor`).
    float starvingSpeedFactor = 1.0f;

    // Rest: 1 is fully rested.
    float restFallPerDayRested = 0.95f;
    float restFallPerDayDrowsy = 0.66f;
    float restFallPerDayTired = 0.28f;
    float restFallPerDayExhausted = 0.57f;
    float restDrowsyBelow = 0.28f;
    float restTiredBelow = 0.14f;
    float restExhaustedBelow = 0.01f;
    float restGainPerDay = 2.285714f;  // asleep, at rest effectiveness 1
    float groundRestEffectiveness = 0.8f;
    float fallAsleepBelow = 0.75f;      // in a Sleep hour
    float wakeAt = 1.0f;                // asleep in a Sleep hour
    float wakeOutsideSleepAt = 0.7f;    // asleep in any other hour
    float riseSeconds = 0.0f;           // game seconds to sit up and get out of a bed (docs/design/mocap-clips.md)
    // In a Sleep hour a sleeper stays in bed until the Sleep hours end, even once fully rested
    // (sneed, 2026-11-16: the default is always to rest at night). False: it wakes at `wakeAt`.
    bool sleepThroughNight = false;
    // Outside Sleep hours a pawn naps when rest falls under these (Anything and Joy hours, Work hours).
    // Read from `rest.napBelow` and `rest.napBelowWork`; without them, the Drowsy and Tired levels.
    float napBelow = 0.28f;
    float napBelowWork = 0.14f;
    // An Exhausted pawn (rest at the bottom band) works, aims, shoots and swings at this share of its
    // speed and accuracy (sneed: -25% at 0% rest). 1 = no penalty.
    float exhaustedPerformance = 1.0f;
    // The protagonist has no rest need (sneed, 2026-11-16): sleeping only passes the night, Palworld style
    // (SleepCommand). They may lie down from `nightFromHour` and wake at `nightToHour`.
    int nightFromHour = 18;
    int nightToHour = 6;
    // The default schedule: Sleep from `sleepFromHour` through `sleepToHour` (wrapping midnight).
    int sleepFromHour = 22;
    int sleepToHour = 5;
    // ... and Joy from `joyFromHour` through `joyToHour` (-1: none), read from JoyRules (Recreation.h).
    int joyFromHour = -1;
    int joyToHour = -1;

    static NeedRules read(const DefDatabase& defs);
    Schedule standardSchedule() const;
    float nutritionFactor(const std::string& preferability) const;
};

// Which band a level is in.
enum class FoodBand : uint8_t { Fed, Hungry, Ravenous, Malnourished };
enum class RestBand : uint8_t { Rested, Drowsy, Tired, Exhausted };
COLONY_API FoodBand foodBandOf(const NeedRules& rules, float food);
COLONY_API RestBand restBandOf(const NeedRules& rules, float rest);
// Starving: a pawn with needs whose stomach is empty (food 0, malnutrition building).
COLONY_API bool isStarving(const entt::registry& reg, Entity pawn);

// Runs every pawn's needs once per game second: food and rest fall, rest rises in bed,
// malnutrition builds when the stomach is empty and kills at 1. Eating and sleeping are jobs
// (Jobs.h); this only keeps the numbers.
class COLONY_API NeedsSystem {
public:
    NeedsSystem(Things& things, HealthSystem& health, const DefDatabase& defs);

    const NeedRules& rules() const { return rules_; }
    // The rest gained per game day lying in `bed` (kNoEntity: on the ground): the rules' rate times
    // the bed def's `stats.bedRestEffectiveness`.
    float restGainPerDay(Entity bed) const;
    // Work speed, aim and attack speed, shooting accuracy: `exhaustedPerformance` for an Exhausted pawn,
    // else 1. The protagonist is never tired.
    float performanceFactor(Entity pawn) const;

    // Pawns that sleep somewhere off the map (a caravan resting for the night): they rest as on the ground.
    void setRestingElsewhere(std::function<bool(Entity)> resting) { restingElsewhere_ = std::move(resting); }
    // The bed somebody who is down lies in, or none (JobSystem::bedUnder).
    void setBedUnder(std::function<Entity(Entity)> under) { bedUnder_ = std::move(under); }
    // What a pawn's rest falls by is multiplied by this (drugs: a stimulant slows it, a withdrawal speeds it).
    // People in a pod: their needs stand still (Facilities.h).
    void setPaused(std::function<bool(Entity)> paused) { paused_ = std::move(paused); }
    // What a bed's surroundings do to who sleeps in it: times the rest gained, times the hunger (sleep accelerators).
    void setBedFactors(std::function<float(Entity)> rest, std::function<float(Entity)> hunger) {
        bedRest_ = std::move(rest);
        bedHunger_ = std::move(hunger);
    }
    void setRestFallFactor(std::function<float(Entity)> factor) { restFallFactor_ = std::move(factor); }

    void step();

private:
    std::function<bool(Entity)> restingElsewhere_;
    std::function<Entity(Entity)> bedUnder_;
    std::function<bool(Entity)> paused_;
    std::function<float(Entity)> bedRest_;
    std::function<float(Entity)> bedHunger_;
    Things& things_;
    HealthSystem& health_;
    const DefDatabase& defs_;
    NeedRules rules_;
    PhysiqueRules physique_;
    std::function<float(Entity)> restFallFactor_;
};

}  // namespace colony
