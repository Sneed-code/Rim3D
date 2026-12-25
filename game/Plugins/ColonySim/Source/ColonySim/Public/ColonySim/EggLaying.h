#pragma once

// People who lay eggs (docs/design/egg-laying.md): a race's gene with an `eggs` block. Every few days a grown woman of it lays one
// on her bed, just after she woke or just before she goes to sleep, then carries it to the food store. Until then she holds it. The egg is food like a
// hen's: it can be cooked, eaten, sold and it spoils. It never hatches. Nothing here knows a race.

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace colony {

struct GameTime;
struct Job;
class JobSystem;
class Map;
class MoodSystem;
class Rooms;
class StateHasher;
class Things;

// What she is at, in this order. The egg lies there from `Drop` on.
enum class EggPhase : uint8_t { None, Undress, Squat, Strain, Drop, Look, Rise, Dress };
inline constexpr size_t kEggPhases = 8;
inline constexpr int kEggPushes = 3;  // she bears down this often while straining

// Whether her trousers are off then: from halfway through undressing to halfway through dressing.
constexpr bool eggBare(EggPhase phase, float share) {
    return phase == EggPhase::Undress ? share >= 0.45f : phase == EggPhase::Dress ? share < 0.55f : phase != EggPhase::None;
}

// A gene's `eggs` block.
struct EggSpec {
    DefId thing;
    int64_t intervalSeconds = 0;
    int count = 1;
};

// Rules/EggLaying: the same for every race.
struct EggLayingRules {
    std::array<float, kEggPhases> seconds{0.0f, 2.6f, 1.8f, 8.0f, 1.4f, 2.4f, 1.8f, 2.6f};  // by EggPhase, real seconds at 1x
    float afterWakingHours = 0.25f;  // as long as this it still counts as waking; later she holds it until bedtime
    float retryHours = 1.0f;   // called away, she tries again no sooner than this
    int spotCells = 12;        // how far she looks for a quiet spot without a bed
    float spotApart = 4.0f;    // metres from anybody else
    std::string mood = "LaidEgg";

    static EggLayingRules read(const DefDatabase& defs);
};

// On a woman who lays. Saved.
struct EggClock {
    int64_t laidAt = 0;         // game second of the last one (made up for the first)
    int64_t wokeAt = -1;        // game second she last woke; -1: not yet, or that waking has had its turn
    int64_t tryAt = 0;          // game second from which she may try again after she was called away
    Entity egg = kNoEntity;     // the one she still has to carry off
};

class COLONY_API EggLaying {
public:
    EggLaying(Things& things, Map& map, JobSystem& jobs, MoodSystem& mood, Rooms& rooms, const DefDatabase& defs, const GameTime& time, uint64_t seed);

    const EggLayingRules& rules() const { return rules_; }
    void setEventLog(std::vector<Event>* events) { events_ = events; }

    // What she lays; null: she doesn't (no such gene, a man, not grown up).
    const EggSpec* specOf(Entity pawn) const;
    bool due(Entity pawn) const;
    // Her next thing to do about it, or nothing. `toBed`: she is about to lie down.
    bool think(Entity pawn, Job& out, bool toBed);
    void woke(Entity pawn);
    // One game second of JobType::LayEgg at its place. True: over.
    bool work(Entity pawn, Job& job);

    // Where a job is: the phase, and how far through it (0 to 1).
    EggPhase phase(const Job& job, float& share) const;
    // The game second of the job at which `phase` begins.
    float startOf(EggPhase phase) const;

    // The way she faces there: up her bed, so that wings and tail have its open end behind them. False: any way.
    bool faces(const Job& job, float& x, float& y) const;

    void hashThing(Entity thing, StateHasher& hasher) const;

private:
    EggClock& clockOf(Entity pawn, const EggSpec& spec);
    // Her own bed's cell to squat in, at its foot end; false: she has none, or none one can squat on.
    bool onBed(Entity pawn, CellPos& cell, Entity& bed) const;
    bool spot(Entity pawn, CellPos& cell) const;
    bool free(Entity pawn, CellPos cell) const;
    bool clearBed(Entity pawn, Entity egg, Job& out) const;

    Things& things_;
    Map& map_;
    JobSystem& jobs_;
    MoodSystem& mood_;
    Rooms& rooms_;
    const DefDatabase& defs_;
    const GameTime& time_;
    uint64_t seed_;
    EggLayingRules rules_;
    std::unordered_map<std::string, EggSpec> byGene_;  // only looked up, never walked
    std::vector<Event>* events_ = nullptr;
};

}  // namespace colony
