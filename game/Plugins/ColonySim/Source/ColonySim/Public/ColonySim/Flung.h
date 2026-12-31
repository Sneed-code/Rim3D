#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class CombatSystem;
class HealthSystem;
class Map;
class Rng;
class StateHasher;
class Things;
class ThrowSystem;
class ToppleSystem;
struct GameTime;
struct TraceHit;

// Flung things (sneed 2026-12-24, docs/design/abilities.md "One rule for what flies"): anything loose, an item or a piece of
// furniture that isn't bolted down, going through the air as a solid box with a weight, a size and a spin of its own. It
// falls, knocks into walls, people and other loose things, passes on its momentum, tumbles over the ground and comes to rest.
// People are thrown by ThrowSystem (thrown-bodies.md); both ask the same rules here for what a blow does.
//
// While a thing flies it is off the map (Things::despawn), so nobody hauls or blocks on it; at rest it goes back on it.

// What a thing is made of, as far as a blow goes.
enum class FlungStuff : uint8_t { Metal, Stone, Wood, Crate, Soft };

// The numbers (Rules/FlingRules). All ours; RimWorld throws nothing about.
struct FlingRules {
    float hurtPerRootJoule = 0.7f;       // damage = this x hardness x the root of the energy the blow takes up (joules)
    float structurePerRootJoule = 1.0f;  // the same for what it does to a wall, a door or a piece of furniture
    float selfShare = 0.25f;             // of that share the flung thing takes itself
    float hurtMost = 150.0f;
    float penetrationPerRootJoule = 0.004f;  // of armour
    float bruise = 1.5f;                 // damage under this does nothing
    float give = 0.2f;                   // how springy a blow is (restitution)
    float bounce = 0.22f;                // off the ground
    float friction = 0.55f;
    float loose = 1.4f;                  // metres a second: a loose thing given more than this goes flying too
    float looseBig = 2.6f;               // the same for a piece of furniture
    int most = 48;                       // things in the air at once; more stay where they lie
    int longest = 600;                   // steps until one that won't lie still is put down
    float hardness[5] = {1.0f, 0.9f, 0.7f, 0.55f, 0.15f};  // by FlungStuff
    float bodyHardness = 0.3f;           // a person's own body
    float density[5] = {4200.0f, 2300.0f, 600.0f, 450.0f, 380.0f};  // kilograms a cubic metre as it lies, for the size of an item
};

// One thing in the air, or held up by a mind. Every field is saved.
struct FlungBody {
    Entity thing = kNoEntity;
    float x = 0.0f, y = 0.0f, z = 0.0f;     // its middle, metres, z above sea level
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;  // metres a second
    float qw = 1.0f, qx = 0.0f, qy = 0.0f, qz = 0.0f;  // how it is turned, from how it stood
    float wx = 0.0f, wy = 0.0f, wz = 0.0f;  // its spin, radians a second, about the map's axes
    float hx = 0.1f, hy = 0.1f, hz = 0.1f;  // half its size
    float kg = 1.0f;
    int level = 0;
    FlungStuff stuff = FlungStuff::Crate;
    Entity by = kNoEntity;    // whose doing
    Entity last = kNoEntity;  // what it struck last: not twice
    bool held = false;        // the ability that holds it moves it; no weight of its own meanwhile
    int steps = 0;
    int still = 0;
    int bounces = 0;
    uint8_t rotation = 0;     // a building's facing when it was picked up
};

class COLONY_API FlungSystem {
public:
    FlungSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, ToppleSystem& topple, ThrowSystem& thrown,
                const DefDatabase& defs, const GameTime& time);

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    const FlingRules& rules() const { return rules_; }
    const std::vector<FlungBody>& bodies() const { return bodies_; }
    const FlungBody* find(Entity thing) const;
    FlungBody* find(Entity thing);

    // Whether a thing is loose: an item or a corpse item, or furniture that isn't bolted down. `why` in plain words when not.
    bool loose(Entity thing, std::string* why = nullptr) const;
    float massKg(Entity thing) const;
    FlungStuff stuffOf(Entity thing) const;
    // Half its size as it stands, metres (a building's own x and y, not turned).
    void halfSize(Entity thing, float& hx, float& hy, float& hz) const;

    // Takes a loose thing off the map into the air where it is, at rest. Null when it isn't loose or too much flies already.
    FlungBody* lift(Entity thing, Entity by);
    // The same with a speed (metres a second); something struck it or threw it.
    bool fling(Entity thing, float vx, float vy, float vz, Entity by);
    // Puts it on the map where it is, now.
    void settle(Entity thing);
    void forget(Entity thing);  // it went elsewhere or is no more

    // One rule for every blow. `kg` at (vx, vy, vz) metres a second, `hardness` 0 to 1, meets the pawn in the body part `part`:
    // the pawn is hurt and flung, knocked down or staggered by the momentum it is given. Returns the share of its speed
    // along the blow the thing keeps.
    struct Blow {
        Entity from = kNoEntity;  // the flying thing or body
        Entity by = kNoEntity;
        float kg = 1.0f;
        float vx = 0.0f, vy = 0.0f, vz = 0.0f;
        float hardness = 1.0f;
        DefId damage;  // invalid: Blunt
        float sharp = 0.0f;  // penetration a blade adds
    };
    float strikePawn(Entity pawn, int part, const Blow& blow, Rng& rng);
    // Loose things within `reach` of (x, y) at height `z`: the nearest gets its share of the momentum and goes flying.
    // Returns the share of its speed the striker keeps (1: nothing was there).
    float shoveLoose(float x, float y, float z, int level, float reach, const Blow& blow);
    // A building in the way: hurt, knocked over or, when it isn't bolted down and is given enough, sent flying. Returns true
    // when it no longer stands there.
    bool strikeBuilding(const TraceHit& hit, const Blow& blow);
    // The damage a blow of this kind does to a person of `kg`, for the aim display.
    float damageOn(float blowKg, float speed, float hardness, float kg) const;
    float hardnessOf(FlungStuff stuff) const { return rules_.hardness[static_cast<int>(stuff)]; }

    void step(Rng& rng);

    void hashState(StateHasher& h) const;
    std::vector<FlungBody> save() const { return bodies_; }
    void restore(std::vector<FlungBody> bodies) { bodies_ = std::move(bodies); }

    uint64_t blows() const { return blows_; }
    uint64_t landed() const { return landed_; }

private:
    void fly(FlungBody b, Rng& rng);
    void tumble(FlungBody& b, float dt, float& struck);
    bool putDown(FlungBody& b);
    void tell(const FlungBody& b, Entity target, const char* what, float speed);
    float pawnKg(Entity pawn) const;

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    ToppleSystem& topple_;
    ThrowSystem& thrown_;
    const DefDatabase& defs_;
    const GameTime& time_;
    FlingRules rules_;
    std::vector<FlungBody> bodies_;  // by entity
    std::vector<Event>* events_ = nullptr;
    uint64_t blows_ = 0;
    uint64_t landed_ = 0;
};

// Turns a vector by the body's quaternion.
COLONY_API void flungTurn(const FlungBody& b, float& x, float& y, float& z);
// The way the surface faces that a flight along (ux, uy, uz) struck; `hit.cell.level` its level.
void flungFace(const Map& map, const TraceHit& hit, float ux, float uy, float uz, float& nx, float& ny, float& nz);

}  // namespace colony
