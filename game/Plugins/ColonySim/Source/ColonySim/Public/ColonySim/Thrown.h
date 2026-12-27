#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Defs.h"

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace colony {

class AircraftSystem;
class CombatSystem;
class FallRule;
class FighterSystem;
class HealthSystem;
class Map;
class Rng;
class StateHasher;
class Things;
struct GameTime;
struct Position;

// Thrown bodies (sneed 2026-12-23, docs/design/thrown-bodies.md): one rule for everyone who is flung through the air. A big
// beast's grab, a vehicle that runs someone down and a rider thrown off all give a body a speed; from there it flies, strikes
// walls, furniture, people and the ground, bounces, slides, is hurt by how hard it struck each, lies there and gets up.

enum class ThrowCause : uint8_t { Beast, Vehicle, Rider, Flight, Mind, Blow, Wind };  // Blow: struck by something that flew

// On a body in the air or still tumbling. Its Position moves with it. Every field is saved.
struct Thrown {
    float vx = 0.0f;  // metres a step
    float vy = 0.0f;
    float vz = 0.0f;
    float z = 0.0f;   // the middle of the body, metres above sea level
    ThrowCause cause = ThrowCause::Beast;
    Entity by = kNoEntity;      // the beast or driver: hits are its doing
    Entity last = kNoEntity;    // whom it flew into last: not twice
    int steps = 0;
    int still = 0;              // steps it has lain still
    int bounces = 0;
};

// On a pawn in a beast's jaws, carried about with the head, or in a flyer's feet (`flown`: FlightSystem moves it). Saved.
struct Held {
    Entity by = kNoEntity;
    float z = 0.0f;  // the middle of the body, metres above the ground under it
    bool flown = false;
    bool mind = false;  // held up by an ability (abilities.md), which moves it; flown is set too
};

// On a beast whose def has a `grab` block. Every field is saved.
struct Grab {
    Entity prey = kNoEntity;
    int step = 0;             // steps into the grab, 0 between grabs; past its last step: it walks about with them (GrabSpec::keep)
    int64_t readyAt = 0;      // the step it may grab again
    bool caught = false;      // it has them
    float health = 0.0f;      // its hit points when it caught them
    float slide = 0.0f;       // metres a step it still steps up to them
};

// On a pawn a vehicle has just struck, so one pass strikes once. Saved.
struct RunDown {
    int64_t until = 0;
};

// On a heavy runner that has just run into someone: the share of its pace it has left; back to full within a second. Saved.
struct Checked {
    float keep = 1.0f;
};

// The numbers (Rules/ThrowRules). RimWorld throws nobody about, so all ours; the flight itself is plain physics.
struct ThrowRules {
    float bodyRadius = 0.28f;
    float wallBounce = 0.35f;       // of the speed into it a wall gives back
    float wallKeep = 0.75f;         // of the speed along it is left
    float groundBounce = 0.25f;
    float groundFriction = 0.6f;    // how hard the ground holds a body that lands or slides on it (a body on grass or dirt)
    float safeSpeed = 5.0f;         // metres a second it can strike something at unhurt...
    float hurtBase = 3.0f;          // ...then this much blunt damage...
    float hurtPerMetre = 3.0f;      // ...and this for each metre of the fall that ends in that speed (parkour's hard landing)
    float hurtMost = 90.0f;
    int restSteps = 45;             // it lies still this long before it gets up...
    float restPerHurt = 1.5f;       // ...and this many more for each point of damage
    int restMost = 180;
    float knockSpeed = 3.0f;        // a body flying into someone at this speed bowls them over
    // Vehicles.
    float hitSpeed = 4.0f;          // under this a vehicle only shoves people out of the way
    float give = 0.2f;              // how springy a body against a bumper is (restitution)
    float lift = 0.3f;              // of the speed it gives a body goes up
    float liftMost = 6.0f;          // metres a second
    float throwSpeed = 2.5f;        // a body heavy enough to be given less than this is only hurt
    int runDownSteps = 45;          // the same body isn't struck again for this long
    float runKg = 150.0f;           // a beast, mount or mech this heavy strikes as a vehicle does at a run
    // Riders.
    float riderKeep = 0.9f;         // of the mount's speed a thrown rider keeps
    float riderUp = 2.6f;           // metres a second it goes up
    float riderSide = 1.6f;
    float catchKg = 75.0f;          // a beast's `flingSpeed` is for a body of this weight; a heavier one flies slower
};

// One grab (def `grab`, docs/design/thrown-bodies.md "The grab"). Steps are counted from its start and match the clip.
struct GrabSpec {
    int64_t cooldown = 750;
    int64_t missCooldown = 240;
    float minRange = 5.0f;
    float maxRange = 7.5f;
    float maxKg = 200.0f;
    int aimSteps = 14;      // it follows its prey this long; then it can be dodged
    int closeStep = 28;
    int flingStep = 110;
    int endStep = 138;
    float catchRadius = 1.5f;
    float stepUp = 1.6f;    // metres it steps to reach them
    float bite = 45.0f;     // its teeth, as when it bites in a fight
    std::vector<int> shakes;
    float shakeDamage = 6.0f;
    float penetration = 0.67f;  // of armour, by its teeth: their power times RimWorld's 0.015
    float letGo = 60.0f;    // damage it takes that makes it drop them
    float flingSpeed = 9.0f;
    float flingUp = 5.0f;
    float flingLeft = 50.0f;  // degrees to its left
    bool keep = false;        // it doesn't fling them: from flingStep on it has them aboard and goes its way with them
    struct Key {
        float step = 0.0f, ahead = 0.0f, left = 0.0f, up = 0.0f;  // left: the beast's own, as the clip has it
    };
    std::vector<Key> track;  // where the jaws are, metres from its feet, by step
};

class COLONY_API ThrowSystem {
public:
    ThrowSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, AircraftSystem& aircraft,
                FighterSystem& fighters, const DefDatabase& defs, const GameTime& time);

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // A flying body struck a building (Topple): the body, the building, the way it went, metres a second.
    // A body that came to rest at height z where nobody can stand: up onto the top of the rock or wall there.
    void setSettle(std::function<void(Entity body, float z)> settle) { settle_ = std::move(settle); }
    void setBump(std::function<void(Entity body, Entity building, float dx, float dy, float speed)> bump) { bump_ = std::move(bump); }
    const ThrowRules& rules() const { return rules_; }

    // Flings a pawn (or a dead or downed body) from where it is, its middle `up` metres over the ground, at this speed in
    // metres a second. False for one that can't be thrown (off the map, riding, not on the ground level).
    bool fling(Entity pawn, float vx, float vy, float vz, float up, ThrowCause cause, Entity by);
    bool flying(Entity pawn) const;
    // A flyer takes hold of a body, and lets it go again with the speed it has (metres a second). `z` as Held's.
    bool seize(Entity prey, Entity by, float z);
    void release(Entity prey, float vx, float vy, float vz, Entity by, ThrowCause cause = ThrowCause::Flight);
    // A flying body meets a person: FlungSystem's one rule for blows. Returns the share of its speed it keeps.
    void setBlow(std::function<float(Entity body, Entity met, int part, const Thrown& t, float kg, Rng& rng)> blow) { blow_ = std::move(blow); }
    // Loose things on the ground in a flying body's way.
    void setShove(std::function<float(Entity body, const Position& at, const Thrown& t, float kg)> shove) { shove_ = std::move(shove); }
    bool held(Entity pawn) const;

    // A beast tries to grab `prey` (AnimalFights' chase). True when the grab has begun.
    bool startGrab(Entity beast, Entity prey);
    bool grabbing(Entity beast) const;
    // Whom a beast that keeps its prey is walking about with; kNoEntity for none.
    Entity aboard(Entity beast) const;
    // Asked when a beast that keeps its prey has them: false, and it flings them as any other would (RaidSystem says who
    // may be taken). `freed`: someone who was aboard is out of its hold again.
    void setKeeper(std::function<bool(Entity beast, Entity prey)> kept, std::function<void(Entity prey)> freed) {
        kept_ = std::move(kept);
        freed_ = std::move(freed);
    }
    const GrabSpec* grabSpec(Entity beast) const;

    // Heights that kill, and water that saves (Falls.h). Unset: neither.
    void setFalls(const FallRule* falls) { falls_ = falls; }
    // The hurt of striking something at `speed` metres a second.
    float impactDamage(float speed) const;

    // Each step, after movement and the vehicles: grabs, vehicles into people, bodies in the air.
    void step(Rng& rng);

    // A train's car, nobody's vehicle, at this speed (metres a second): whoever is in its way is struck as by any vehicle.
    struct TrainRam {
        float x = 0.0f, y = 0.0f;
        float dirX = 1.0f, dirY = 0.0f;  // the way it goes
        float speed = 0.0f;
        float half = 0.0f, wide = 0.0f;
        float kg = 0.0f;
    };
    void trainStep(const std::vector<TrainRam>& cars, Rng& rng);

    void hashThing(Entity e, StateHasher& h) const;

    uint64_t flings() const { return flings_; }
    uint64_t impacts() const { return impacts_; }
    uint64_t grabs() const { return grabs_; }
    uint64_t runDowns() const { return runDowns_; }

private:
    void grabStep(Entity beast, Rng& rng);
    void letGoOf(Entity prey);
    void dropPrey(Entity beast, const GrabSpec& s, const Grab& g);
    void bite(Entity beast, Entity prey, const GrabSpec& s, float power, int nth, float z, Rng& rng);
    void vehicleStep(Rng& rng);
    // Something heavy on the move: a vehicle, or a beast, mount or mech at a run.
    struct Ram {
        float x = 0.0f, y = 0.0f, vx = 0.0f, vy = 0.0f;  // metres, metres a second
        float dirX = 1.0f, dirY = 0.0f;
        float half = 0.0f, wide = 0.0f;                  // its size either way
        float kg = 0.0f;
        Entity driver = kNoEntity;
        bool beast = false;
        bool alone = false;  // nobody at the wheel: on its way to somebody by itself
    };
    float strike(const Ram& a, Entity pawn, Rng& rng);
    void near(const Ram& ram, float reach, Entity skip);
    void flyStep(Entity body, Rng& rng);
    void land(Entity body);
    void hurt(Entity body, float amount, Entity by, Rng& rng);
    void tell(Entity body, Entity target, const char* what, float speed, float z);
    void keepDown(Entity pawn);
    float massKg(Entity pawn) const;
    float hitPointsOf(Entity pawn) const;
    bool friends(Entity a, Entity b) const;

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    AircraftSystem& aircraft_;
    FighterSystem& fighters_;
    const DefDatabase& defs_;
    const GameTime& time_;
    ThrowRules rules_;
    const FallRule* falls_ = nullptr;
    std::unordered_map<uint32_t, GrabSpec> grabSpecs_;  // by DefId value
    std::vector<Event>* events_ = nullptr;
    std::function<void(Entity, Entity, float, float, float)> bump_;
    std::function<void(Entity, float)> settle_;
    std::function<bool(Entity, Entity)> kept_;
    std::function<void(Entity)> freed_;
    std::function<float(Entity, Entity, int, const Thrown&, float, Rng&)> blow_;
    std::function<float(Entity, const Position&, const Thrown&, float)> shove_;
    std::vector<Entity> order_;
    std::vector<Entity> bodies_;
    std::vector<Entity> near_;
    uint64_t flings_ = 0;
    uint64_t impacts_ = 0;
    uint64_t grabs_ = 0;
    uint64_t runDowns_ = 0;
};

}  // namespace colony
