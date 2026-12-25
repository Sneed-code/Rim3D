#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace colony {

class CombatSystem;
class DefDatabase;
class HealthSystem;
class Map;
class ParkourSystem;
class PitchedRoofs;
class Plants;
class Rng;
class StateHasher;
class Things;
class ThrowSystem;
struct Event;
struct GameTime;

// Creatures that run on walls (docs/design/wall-running.md; sneed 2026-12-25: "small fast rapid and jump off walls and stuff
// (and run on walls etc)"). One rule for any creature whose def has a `wallRun` block: every side of a wall, a rock face or
// a trunk and every roof is ground to it. It finds its way over all of them at once, turns inner and outer corners, leaps
// from one to the next, and throws itself off them at whoever it is after.

enum class WallMove : uint8_t {
    Ground = 0,  // on its feet like anybody else: walking, paths and melee have it
    Run = 1,     // on its way over whatever is there
    Leap = 2,    // in the air between two places
};
inline constexpr int kWallMoves = 3;

// A place on its way: where its feet are and which way is up for it there.
struct WallPoint {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float nx = 0.0f;
    float ny = 0.0f;
    float nz = 1.0f;
    bool leap = false;  // the stretch that ends here goes through the air
};

// On a pawn from its first run on. Saved (section "wallRun"). While `move` isn't Ground the pawn counts as aloft
// (aloftNow): nothing else moves it, and its Position is the place under or beside it on level 0.
struct WallRunner {
    WallMove move = WallMove::Ground;
    int step = 0;            // steps in this move
    WallPoint at;            // where it is
    float lift = 0.0f;       // metres over the ground
    float fx = 1.0f;         // the way its nose points, across `at`'s up
    float fy = 0.0f;
    float fz = 0.0f;
    float vx = 0.0f;         // metres a second
    float vy = 0.0f;
    float vz = 0.0f;
    std::vector<WallPoint> way;
    int next = 0;            // the point of the way it is making for
    WallPoint from;          // a leap: its two ends...
    WallPoint to;
    int leapSteps = 0;       // ...and how long it takes
    bool strikes = false;    // the way ends in a leap at `prey`
    Entity prey = kNoEntity;
    float aimX = 0.0f;       // where its prey (or its goal) was when the way was found
    float aimY = 0.0f;
    int64_t thinkAt = 0;     // no new way before this step
    int64_t perchAt = 0;     // on its feet at its prey's: back up onto something from this step on
    int64_t landedAt = -1;   // the step its last strike came down
    int leaps = 0;           // counted: a creature's own dice are rolled with it
};

// A def's `wallRun` block.
struct WallRunSpec {
    float speed = 9.0f;        // metres a second on any surface
    float ride = 1.5f;         // metres up a wall it runs along it
    float liking = 0.55f;      // a metre of wall or roof counts as this much of a metre on the ground: under 1 it seeks them out
    float climb = 9.0f;        // the highest wall it goes over
    float leap = 5.5f;         // metres it jumps from one place to the next
    float leapSpeed = 11.0f;   // metres a second across, in the air
    float strikeMin = 1.8f;    // it leaps at its prey from between these two, off a wall, a trunk or a roof
    float strikeMax = 6.5f;
    float power = 10.0f;       // the blow it lands with
    float penetration = 0.15f;
    DefId damage;
    int staySteps = 45;        // on the ground at its prey's it fights about this long, then goes back up
    float bodyKg = 20.0f;
};

class COLONY_API WallRunSystem {
public:
    WallRunSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, ParkourSystem& parkour, const Plants& plants,
                  ThrowSystem& thrown, const DefDatabase& defs, const GameTime& time);

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    void setPitchedRoofs(const PitchedRoofs* roofs) { pitched_ = roofs; }
    // It came down on somebody: whether they go down under it (FighterSystem::landPounce).
    void setLanded(std::function<void(Entity pawn, Entity prey)> landed) { landed_ = std::move(landed); }

    const WallRunSpec* specOf(Entity pawn) const;
    const WallRunner* of(Entity pawn) const;
    // Off its own feet: on a wall, a roof or a trunk, on its way there, or in the air.
    bool running(Entity pawn) const;

    // Sets out for `prey` over whatever is there, to leap at it. False when the plain way over the ground is as good: no wall,
    // trunk or roof on the way is worth it. Asked again while it runs, it turns to where the prey has gone.
    bool chase(Entity pawn, Entity prey);
    // The same to a place: a lair, a way off the map.
    bool go(Entity pawn, float x, float y);
    // Away from its prey's feet, up onto the best place near by to leap at it from again, and from there it does.
    bool perch(Entity pawn, Entity prey);
    // Down to the ground by the shortest way.
    bool comeDown(Entity pawn);

    void step(Rng& rng);

    uint64_t runs() const { return runs_; }        // counters for tests and simrun
    uint64_t leaps() const { return leaps_; }
    uint64_t strikes() const { return strikes_; }
    uint64_t falls() const { return falls_; }

    void hashThing(Entity e, StateHasher& h) const;

    // What stands in one column of the map, for one that runs over all of it.
    struct Column {
        float ground = 0.0f;
        float top = 0.0f;       // the roof, wall top or rock top over it; no higher than `ground`: none
        float solid = 0.0f;     // it is wall or rock from the ground to here; no higher than `ground`: it is not
        float ceiling = 0.0f;   // under a roof: how high it is inside; no higher than `ground`: open sky
        bool floor = false;     // the ground can be stood on
        bool inside = false;
        bool trunk = false;     // a trunk thick and high enough to run round
        float tx = 0.0f;
        float ty = 0.0f;
        float tr = 0.0f;
        float th = 0.0f;
    };
    Column column(int x, int y) const;
    // Whether a body leaping from `a` to `b` meets nothing on the way.
    bool clear(const WallPoint& a, const WallPoint& b, const WallRunSpec& spec) const;

private:
    enum class Aim : uint8_t { Prey, Place, Perch, Down };
    struct Search;

    bool plan(Entity pawn, Aim aim, Entity prey, float x, float y);
    void advance(Entity pawn, WallRunner& w, const WallRunSpec& spec, Rng& rng);
    void setOffLeap(Entity pawn, WallRunner& w, const WallRunSpec& spec);
    void airStep(Entity pawn, WallRunner& w, const WallRunSpec& spec, Rng& rng);
    void touchDown(Entity pawn, WallRunner& w);
    void strike(Entity pawn, WallRunner& w, const WallRunSpec& spec, Rng& rng);
    void fall(Entity pawn, WallRunner& w);
    void put(Entity pawn, WallRunner& w, const WallPoint& p);
    int64_t now() const;

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    ParkourSystem& parkour_;
    const Plants& plants_;
    ThrowSystem& thrown_;
    const DefDatabase& defs_;
    const GameTime& time_;
    const PitchedRoofs* pitched_ = nullptr;
    std::vector<Event>* events_ = nullptr;
    std::function<void(Entity, Entity)> landed_;
    std::unordered_map<uint32_t, WallRunSpec> specs_;  // by the race's def
    uint64_t runs_ = 0;
    uint64_t leaps_ = 0;
    uint64_t strikes_ = 0;
    uint64_t falls_ = 0;
};

}  // namespace colony
