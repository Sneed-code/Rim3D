#pragma once

#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/HoldByWeight.h"

#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class CombatSystem;
class Fire;
class HealthSystem;
class Map;
class Rng;
class Spares;
class StateHasher;
class Things;

// Frost nova (sneed 2026-12-31, docs/design/abilities.md "Frost nova"): a ring of frost runs out over the ground from the caster's feet and
// freezes the feet of whoever it passes to it. They go nowhere, but above the knee they are free: they shoot, swing, block and cast. It
// holds by weight (HoldByWeight.h), and like all ice it thaws, melts in fire, and breaks when whoever stands in it is hit hard enough.

struct NovaNumbers {
    float radius = 8.0f;      // metres
    float speed = 18.0f;      // metres a second the ring runs
    float damage = 3.0f;
    float penetration = 0.0f;
    DefId damageType;
    HoldByWeight hold;
    float breaks = 10.0f;     // hit points lost that crack it
    float high = 1.2f;        // metres over the ground feet are out of its reach
    float melt = 3.0f;        // times as fast it goes in a fire
};

// The ring, while it runs and a moment longer for the eye. Every field is saved.
struct NovaRing {
    uint32_t id = 0;
    Entity caster = kNoEntity;
    std::string ability;
    float x = 0.0f, y = 0.0f, z = 0.0f;  // on the floor
    float radius = 8.0f, speed = 18.0f;
    int level = 0;
    int age = 0;                 // steps
    uint32_t seed = 0;
    std::vector<uint8_t> cells;  // which of the square of cells round it the ring gets to: walls keep it out
    std::vector<Entity> done;    // whom it has passed, sorted
    int half() const { return static_cast<int>(std::ceil(radius)) + 1; }
    float at() const { return std::min(radius, speed * static_cast<float>(age) / 30.0f); }  // metres out it is now
};

// Somebody whose feet are in the ice. Every field is saved.
struct FrozenFeet {
    uint32_t id = 0;
    Entity thing = kNoEntity;
    Entity caster = kNoEntity;
    std::string ability;
    float x = 0.0f, y = 0.0f, z = 0.0f;  // where they stand fast, on the floor
    int level = 0;
    int stepsLeft = 0, stepsMost = 0;
    int age = 0;
    float health = 0.0f;   // of theirs, a step ago
    float harm = 0.0f;     // taken since
    float melted = 0.0f;   // of a step, by fire
    float wayX = 1.0f, wayY = 0.0f;  // the way the ring went by
    uint32_t seed = 0;     // no two alike
};

// On a pawn whose feet are held: it can't walk, roll, jump, dash, climb or take off. FrostNovaSystem puts it there and takes it away.
struct FeetHeld {
    int stepsLeft = 0;
};

class COLONY_API FrostNovaSystem {
public:
    FrostNovaSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, Fire& fire, const DefDatabase& defs);
    void readNumbers(const TunedDefs& defs);  // again, when the master menu changed some (AbilityTuning.h)

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    void setSpares(const Spares* spares) { spares_ = spares; }  // whom it leaves alone (Spares.h)
    // Whether a force field stands between.
    void setDomes(std::function<bool(float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float& t)> hook) { domes_ = std::move(hook); }

    const NovaNumbers* numbers(const std::string& ability) const;
    const std::vector<NovaRing>& rings() const { return rings_; }
    const std::vector<FrozenFeet>& feet() const { return feet_; }
    const FrozenFeet* find(Entity thing) const;
    // Seconds it would hold that one; 0: it wouldn't at all.
    float holdFor(Entity thing, const NovaNumbers& n) const;
    bool held(Entity pawn) const { return !feet_.empty() && find(pawn) != nullptr; }
    float moveFactor(Entity pawn) const { return held(pawn) ? 0.0f : 1.0f; }

    // The ring starts there. Its id, 0 when there is no such spell.
    uint32_t burst(Entity caster, const std::string& ability, float x, float y, int level, uint32_t seed);
    void step(Rng& rng);  // after everything that hurts and moves
    void forget(Entity thing);

    void hashState(StateHasher& h) const;
    struct Saved {
        std::vector<NovaRing> rings;
        std::vector<FrozenFeet> feet;
        uint32_t next = 1;
    };
    Saved save() const { return Saved{rings_, feet_, next_}; }
    void restore(const Saved& saved);

private:
    void run(NovaRing& ring, const NovaNumbers& n, Rng& rng);
    void hold(const NovaRing& ring, const NovaNumbers& n, Entity pawn);
    void letGo(const FrozenFeet& f, const char* what);
    void tell(const char* what, Entity by, const std::string& ability, Entity target, float x, float y, float z, int level, float amount);
    float hitPoints(Entity pawn) const;

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    Fire& fire_;
    const DefDatabase& defs_;
    std::vector<std::pair<std::string, NovaNumbers>> numbers_;
    std::vector<NovaRing> rings_;    // by id
    std::vector<FrozenFeet> feet_;   // by thing
    uint32_t next_ = 1;
    std::function<bool(float, float, float, float, float, float, Entity, float&)> domes_;
    std::vector<Event>* events_ = nullptr;
    const Spares* spares_ = nullptr;
};

}  // namespace colony
