#pragma once

#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Api.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Grid.h"
#include "ColonySim/GravityWell.h"
#include "ColonySim/Things.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class CombatSystem;
class CycloneSystem;
class FlungSystem;
class HealthSystem;
class Map;
class Plants;
class Rng;
class Rooms;
class StateHasher;
class ThrowSystem;
struct Event;
struct GameTime;
struct GrenadeDanger;

// Singularities (sneed 2026-12-27, docs/design/abilities.md "Singularity"): a point that everything loose falls towards. What it takes
// flies by the rules everything flies by (FlungSystem, ThrowSystem); this only adds the pull. What is built holds or doesn't by what
// it bears in a storm (CycloneSystem::bears): under that it bends and groans, over it it breaks and is sucked in piece by piece.

// The numbers (Rules/GravityRules). All ours.
struct GravityRules {
    float friction = 0.35f;     // of a loose thing on the ground
    float fullKg = 400.0f;      // up to this weight a body feels all of it
    float standMost = 8.0f;     // metres a second each second somebody on their feet can hold against...
    float crouchFactor = 1.2f;
    float proneFactor = 1.6f;   // ...more, lying down
    float slowFrom = 1.2f;      // from this pull on it is hard to walk away...
    float slowMost = 0.7f;      // ...by this share of the pace at `standMost`
    float topSpeed = 15.0f;     // metres a second a body falls in at, at most
    float crushReach = 1.9f;    // metres from its middle in which it wrings...
    float crush = 5.0f;         // ...this much blunt damage...
    int crushEvery = 15;        // ...every so many steps
    float letGo = 6.0f;         // metres a second it flings what it held when it shuts
    float letGoReach = 3.0f;
    float load = 68.0f;         // pascals on a wall for each metre a second each second
    float roofLoad = 62.0f;
    float hurtLeast = 0.25f;    // what bears too little: this share of its hit points a second...
    float hurtPerExcess = 1.2f; // ...and this for each part over
    float treeHold = 17.0f;     // a sapling stands this pull...
    float treePerRadius = 55.0f; // ...and more for each metre of trunk
    float cropHold = 20.0f;
    int breaks = 6;             // pieces that give way at once (every third of a second)
    int roofs = 6;
    int trees = 3;
    int takes = 4;              // loose things it picks up each step...
    int flying = 40;            // ...and keeps in the air
    float limberWood = 0.42f;   // metres the head of a wall leans before it breaks (drawn)
    float limberMetal = 0.30f;
    float limberStone = 0.13f;
};

class COLONY_API GravitySystem {
public:
    GravitySystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, FlungSystem& flung, ThrowSystem& thrown, CycloneSystem& cyclones,
                  Plants& plants, Rooms& rooms, const DefDatabase& defs, const GameTime& time);
    void readNumbers(const TunedDefs& defs);  // again, when the master menu changed some (AbilityTuning.h)

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    void setSpares(const Spares* spares) { spares_ = spares; }  // whom and what it leaves alone (Spares.h)
    // Off a mount, a wing, a glider: whoever it takes falls by the one rule for bodies in the air. False: they can't be taken.
    void setUnseat(std::function<void(Entity)> hook) { unseat_ = std::move(hook); }
    const GravityRules& rules() const { return rules_; }
    const std::vector<GravityWell>& wells() const { return wells_; }

    // Opens one over the floor there, under a roof lower. Its numbers are held within reason. Its id, 0: too many already.
    uint32_t open(GravityWell well);
    // It draws together and is gone.
    bool shut(uint32_t id);

    // All of them at a point, but not on its own caster.
    GravityPull pullAt(float x, float y, float z, Entity on = kNoEntity) const;
    // What pulls on something built over what it bears: 1 and it gives way. 0: out of reach, or flat on the ground.
    float strainOf(Entity building) const;
    float strainOfRoof(CellPos cell) const;
    float strainOfTree(CellPos cell) const;
    // For what is drawn (gravity::bendAt): the strain each metre a second each second puts on it, the same for neighbours alike.
    float softOf(Entity building) const;
    float softOfRoof(CellPos cell) const;
    // Metres the head of it leans at a strain of 1 (drawn).
    float limberOf(Entity building) const;

    float moveFactor(Entity pawn) const;
    // People who see it get out of its reach.
    void warn(std::vector<GrenadeDanger>& out) const;

    // Before what flies moves.
    void step(Rng& rng);

    void hashState(StateHasher& h) const;
    struct Saved {
        std::vector<GravityWell> wells;
        uint32_t next = 1;
    };
    Saved save() const { return Saved{wells_, next_}; }
    void restore(Saved saved);

private:
    void carry();
    void take(int beat);
    void people();
    void crush(Rng& rng);
    void structures();
    void roofs();
    void plants();
    void close(const GravityWell& w);
    bool near(float x, float y, float more = 0.0f) const;
    float middleOf(Entity pawn) const;
    float chance(uint64_t a, uint64_t salt) const;
    void tell(const char* what, const GravityWell& w, float amount) const;

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    FlungSystem& flung_;
    ThrowSystem& thrown_;
    CycloneSystem& cyclones_;
    Plants& plants_;
    Rooms& rooms_;
    const DefDatabase& defs_;
    const GameTime& time_;
    GravityRules rules_;
    std::vector<GravityWell> wells_;
    std::function<void(Entity)> unseat_;
    std::vector<Event>* events_ = nullptr;
    const Spares* spares_ = nullptr;
    uint32_t next_ = 1;
};

}  // namespace colony
