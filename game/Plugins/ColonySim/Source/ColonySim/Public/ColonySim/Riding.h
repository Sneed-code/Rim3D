#pragma once

#include "ColonySim/Aircraft.h"
#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class AnimalSystem;
class CombatSystem;
class DefDatabase;
class DefenseSystem;
class FighterSystem;
class HealthSystem;
class Map;
class MountCallSystem;
class StateHasher;
class Things;
struct GameTime;
struct Mover;

// Riding (sneed 2026-12-22, docs/design/riding.md): pawns on horses and other big tame animals, and on ground vehicles
// (Aircraft.h "ground"), driving themselves and shooting their own guns from the saddle or the seat.
//
// The PAWN stays the one that moves: orders, routes, the fighter AI and the job system go on as for a pawn on foot, and
// the movement system walks it at its mount's speed. The animal is kept under it (`Mount`), out of the movement and
// animal systems, until it gets off. A vehicle is the other way round: the machine drives (AircraftSystem::drive), its
// driver's route only steers it, and those aboard are kept on their seats.
//
// Unreal reads `mount`, `mountedBy`, `riding`, `rideSeat` and `twist` from the snapshot, asks here only what a pawn may do
// (canRide, shootsOwnGun, inArc), and sends RideCommand, PilotCommand and ShootCommand.

// On a pawn that rides an animal or a ground vehicle. Every field is saved.
struct Rider {
    Entity mount = kNoEntity;  // the animal, or none:
    uint32_t craft = 0;        // the machine (Aircraft::id)
    uint8_t seat = 0;          // 0 the reins or the wheel; 1 on: the passenger seats, in the def's order
    float headX = 1.0f;        // which way the mount points (the rider may twist to shoot)
    float headY = 0.0f;
    float pace = 0.0f;         // metres a step: what the mount has got up to; it gathers and loses speed
    float lift = 0.0f;         // metres the seat holds its body above where it would stand
    float aim = 1.0f;          // times its chance to hit now: moving, and what its hands are busy with
    float wind = 1.0f;         // the animal's gallop left, 0 to 1
    bool blown = false;        // it ran its wind out: no gallop until half of it is back
    bool trip = false;         // riding to get somewhere: gets off by itself near the end of the way
    int8_t way = 1;            // which way round its target it circles (1 left, -1 right)
    int idle = 0;              // steps it has sat there with nothing to do
    int stuck = 0;             // a driver: steps held up, then steps backing off
    int backing = 0;
    bool stay = false;         // a mounted attack: it fights from the saddle or the wheel, and rides its enemies down
    int held = 0;              // steps it has waited behind somebody in its way
    // Climbing up (it is on the mount already; it and the mount do nothing else until it sits): steps left and in all, the
    // side it came from (1 the mount's left, -1 its right), and where it stood.
    int boarding = 0;
    int boardSteps = 0;
    int8_t side = 1;
    float fromX = 0.0f;
    float fromY = 0.0f;
    // The player's hands on an animal's reins (PilotCommand).
    float fx = 0.0f;
    float fy = 0.0f;
    bool boost = false;
    int64_t inputAt = -1;
    // A driver whose vehicle has a gun of its own: where it aims it, and the trigger (the fighter AI sets it).
    bool gunOn = false;
    bool trigger = false;
    float gunX = 0.0f;
    float gunY = 0.0f;
    float gunZ = 0.0f;
};

// A train's number as a rider's `craft` (Trains.h `trainCraft`): it sits in a carriage, and Sim::stepPassengers keeps it there.
inline constexpr uint32_t kTrainCraft = 0x40000000u;
inline bool rideOnTrain(uint32_t craft) { return (craft & 0xC0000000u) == kTrainCraft; }

// On somebody who came to this map on a mount or a machine of their own (no colonist): they get off to fight or when they are there,
// and it comes to them, or they walk back to it, when they have far to go again. Every field is saved.
struct OwnRide {
    Entity mount = kNoEntity;  // or
    uint32_t craft = 0;
};

// On an animal under a rider: nothing else moves it or thinks for it.
struct Mount {
    Entity rider = kNoEntity;
};

// On an animal that is led along by a convoy (Convoys.h `visit`), with a Mount that names who walks in front: nobody rides it,
// and it is moved by the convoy alone. Made again from the convoys when a save is loaded.
struct Led {
    uint32_t visit = 0;
};

// On a pawn climbing down: it stands beside the mount already, and stays there until this is over. Every field is saved.
struct GotOff {
    Entity mount = kNoEntity;
    uint32_t craft = 0;
    uint8_t seat = 0;
    int8_t side = 1;   // as Rider::side
    int left = 0;      // steps
    int steps = 0;
};

// On an animal that wears its saddle and bridle: from its first rider until it next sleeps.
struct Saddled {};

// On a pawn on its way to a mount: it gets on when it is near enough. Every field is saved.
struct MountUp {
    Entity mount = kNoEntity;
    uint32_t craft = 0;
    uint8_t seat = 0;
    bool trip = false;
    int64_t until = 0;  // the step it forgets about it
};

// A def's `riding` block (animals).
struct RideSpec {
    bool valid = false;
    float seatHeight = 1.5f;   // metres over the ground, of an adult of the usual size
    float reach = 2.0f;        // how near a pawn must stand to get on
    float caravanSpeed = 1.0f; // RimWorld's riding speed factor in a caravan
    int onSteps = 75;          // climbing up and down (`mountSteps`, `dismountSteps`; 30 a second)
    int offSteps = 57;
};

// The numbers (RidingRules in data/defs/Rules/RidingRules.json; RimWorld rides only in caravans, so all ours).
struct RidingRules {
    float hipHeight = 0.95f;     // of the standing body the hitboxes are made for
    float everyday = 1.0f;       // times the animal's own speed (RimWorld's): on the way with nothing pressing...
    float run = 1.4f;            // ...in a fight or on a long trip
    float gallop = 2.1f;         // ...at full stretch, while its wind lasts
    float accel = 5.0f;          // metres a second, each second
    float brake = 8.0f;
    float turnDegrees = 170.0f;  // the most an animal turns in a second (the player's hands)
    float gallopSeconds = 25.0f; // of wind
    float windBackSeconds = 40.0f;
    // Times the rider's chance to hit.
    float aimWalk = 0.95f;       // moving slowly (under aimWalkBelow metres a second)...
    float aimRun = 0.8f;
    float aimGallop = 0.6f;      // ...and at aimGallopAbove or more
    float aimWalkBelow = 2.5f;
    float aimGallopAbove = 9.0f;
    float aimDriver = 0.75f;     // one hand on the wheel...
    float aimDriverTwoHands = 0.55f;  // ...or none, with a gun that takes both
    float aimPassenger = 0.95f;
    float arcMounted = 150.0f;   // degrees to either side of the way it points it can shoot
    float arcDriver = 80.0f;
    float arcPassenger = 150.0f;
    float hurtSpeed = 4.0f;      // thrown off at more than this many metres a second it is hurt
    // Fighting from the saddle: it circles its target at `circleShare` of its gun's range.
    float circleShare = 0.55f;
    float circleMin = 10.0f;
    float circleMax = 26.0f;
    float circleStride = 12.0f;  // metres of the ring a leg covers
    float approachShare = 0.85f; // farther than this share of its range it closes in first
    float breakAway = 24.0f;     // a hurt rider or one told to fall back rides this far off at a time
    float meleeOff = 9.0f;       // without a gun it gets off this near its target and fights on foot
    float bodyRadius = 0.55f;    // room an animal and its rider need beside a straight line
    float craftRadius = 1.1f;    // and a vehicle
    // Riding to far jobs.
    bool trips = true;
    float tripMin = 90.0f;       // metres of clear way ahead that make it worth it...
    float tripNear = 14.0f;      // ...with a mount this near
    float tripOff = 4.0f;        // gets off this near the end
    int tripEvery = 45;          // steps between looks
    int tripWaitSeconds = 1800;  // game seconds the animal waits where it was left
    float tripCall = 140.0f;     // none that near: one from this far off is sent to meet them on their way
    int meetMost = 12;           // on their way to somebody at once, on one map
    float fightOff = 35.0f;      // without a mounted attack or an order they get off this near an enemy, or in range of their gun
    float yieldRoom = 1.8f;      // metres they stop short of whoever is in their way
    // Other people coming to the map from its edge (Sim::giveRides).
    float travelChance = 0.6f;   // of a party that may
    float travelWheels = 0.45f;  // of those from Industrial times on: on motorcycles
    int travelMost = 16;         // people; a bigger party walks
    int travelMapMin = 160;      // metres: on a smaller map it isn't worth it
    float mountedAttack = 0.35f; // of the raids that come with mounts: they stay in the saddle
    int craftOnSteps = 75;       // climbing onto or into a vehicle, and out again
    int craftOffSteps = 63;
    float offSpeed = 2.0f;       // off something going faster than this (metres a second) it just jumps
    int idleSteps = 90;          // sat there this long with nothing to do, a colonist gets off
};

struct RidingSaved {
    bool trips = true;         // colonists may ride and drive to far jobs (the player's switch)
    uint32_t playersCraft = 0; // the machine the player last drove: nobody borrows it
};

class COLONY_API RidingSystem {
public:
    RidingSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, FighterSystem& fighters,
                 AnimalSystem& animals, AircraftSystem& aircraft, const DefDatabase& defs, const GameTime& time);

    const RidingRules& rules() const { return rules_; }
    void setDefense(const DefenseSystem* defense) { defense_ = defense; }
    // Puts a pawn down at (x, y), on the nearest clear spot (Sim::putRiderDown).
    void setPutDown(std::function<void(Entity, float, float)> putDown) { putDown_ = std::move(putDown); }
    // Throws a pawn off, put down at (x, y), away from (fromX, fromY), going (vx, vy) metres a second (Sim::throwRiderDown).
    void setThrow(std::function<void(Entity, float, float, float, float, float, float)> fling) { throw_ = std::move(fling); }
    // Whether something else has hold of the pawn (a vault, a load on its shoulder): it can't get on.
    void setBusy(std::function<bool(Entity)> busy) { busy_ = std::move(busy); }
    // Past the map's edge, whether a mount can stand at (x, y) (one connected world). Unset: it stops at the edge.
    void setOutside(std::function<bool(float x, float y, float radius)> outside) { outside_ = std::move(outside); }
    // Slows for the weather and the dark, as on foot.
    void setCalls(MountCallSystem* calls) { calls_ = calls; }  // brings mounts to those with far to go
    void setGround(std::function<float(CellPos)> factor) { groundFactor_ = std::move(factor); }

    const RideSpec* spec(DefId def) const;  // null: nobody rides that

    // ---- Getting on and off ----
    // Whether this animal can carry this pawn: rideable, grown, well, nobody on it, and (unless `any`) tame and its side's.
    bool canRide(Entity pawn, Entity animal, bool any, std::string& error) const;
    // On at once; `near` asks that the pawn stands within reach.
    bool mount(Entity pawn, Entity animal, bool near, std::string& error, bool any = false);
    // Seat 0 is the wheel; 255 the first free one.
    bool mountCraft(Entity pawn, uint32_t craft, uint8_t seat, bool near, std::string& error);
    bool dismount(Entity pawn, std::string& error);
    // Off at once and hard: shot out of the saddle, or the mount went down.
    void throwOff(Entity pawn);
    // A drafted pawn walks to the mount and gets on when it is there (RideCommand).
    bool orderMount(Entity pawn, Entity animal, uint32_t craft, int seat, std::string& error);
    // The pawn is gone from the map with what it rode (a raider that got away).
    void leaveWith(Entity pawn);

    // The player's hands on the reins (PilotCommand for a pawn on an animal).
    bool pilot(Entity pawn, float fx, float fy, bool boost, std::string& error);

    // ---- Every step ----
    void prepare();  // before anyone moves: gets on, falls off, drives, sets the pace
    void sync();     // after everyone has moved: the mount under its rider, the rider on its seat

    // ---- Reading ----
    const Rider* of(Entity pawn) const;
    bool onAnimal(Entity pawn) const;
    bool drives(Entity pawn) const;       // at the wheel of a ground vehicle
    // Whether the pawn may shoot its own gun from where it sits: any animal, and any seat of a ground vehicle but the wheel
    // of one whose wheel fires a gun of its own.
    bool shootsOwnGun(Entity pawn) const;
    bool inArc(Entity pawn, float x, float y) const;
    bool boarding(Entity pawn) const;     // on its way up: neither rides nor shoots yet
    bool gettingOff(Entity pawn) const;   // on its way down: stays where it is
    void cutGettingOff(Entity pawn);      // it has something quicker to do (a shot, a jump)
    // The gun it fights with from there: its reach in metres (its vehicle's own for a gun truck's driver).
    float range(Entity pawn) const;
    DefId mountedGun(Entity pawn) const;  // that vehicle's gun; none for anyone else
    // The movement system's pace for the pawn (metres a step): below 0 it isn't riding, 0 it stays where it is.
    float movePace(Entity pawn) const;
    float bodyRadius(const Rider& r) const { return r.mount != kNoEntity ? rules_.bodyRadius : rules_.craftRadius; }
    // Cells a mount can go: open ground, no door, not deep water.
    bool openCell(CellPos c) const;
    // Metres of the pawn's route ahead a mount can follow, up to `most`.
    float openWay(Entity pawn, const Mover& mover, float most, bool& ends) const;
    // How fast somebody at a wheel may go for the people in front of it: 0, it has to stop for them.
    float roomFor(Entity driver, float speed, float brake);
    bool straightClear(const Rider& r, float x, float y, float toX, float toY) const;

    bool tripsOn() const { return saved_.trips; }
    void setTrips(bool on) { saved_.trips = on; }
    void notePlayersCraft(uint32_t craft) { saved_.playersCraft = craft; }
    const RidingSaved& saved() const { return saved_; }
    void restore(const RidingSaved& saved) { saved_ = saved; }
    void hashState(StateHasher& h) const;
    void hashThing(Entity e, StateHasher& h) const;

    // Counters for tests and simrun.
    uint64_t mounted() const { return mounts_; }
    uint64_t thrown() const { return throws_; }
    uint64_t trips() const { return tripCount_; }

private:
    int64_t now() const;
    void settle(Entity pawn, Rider& r);           // lift and heading as it gets on
    void letGo(Entity pawn, const Rider& r);      // the mount's side of getting off
    void startOn(Entity pawn, Rider& r, float fromX, float fromY) const;  // the climb up...
    void startOff(Entity pawn, const Rider& r);   // ...and down, once it stands beside the mount
    void lookForTrips();
    void tryMountUp(Entity pawn, const MountUp& up);
    void rideAnimal(Entity pawn, Rider& r);
    void handsOnReins(Entity pawn, Rider& r);
    void drive(Entity pawn, Rider& r);
    void passenger(Entity pawn, Rider& r);
    float wantedPace(Entity pawn, Rider& r, float own) const;
    void updateAim(Entity pawn, Rider& r) const;
    bool endTrip(Entity pawn, Rider& r, const Mover& mover);
    bool walksFar(Entity pawn) const;  // may take a mount for the way it is on
    void keepOwnRides();
    bool askFor(Entity pawn, Entity animal, uint32_t craft, float x, float y);
    void gatherBodies();
    float yieldTo(Entity pawn, const Rider& r, float x, float y, float hx, float hy, float speed, float brake);

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    FighterSystem& fighters_;
    AnimalSystem& animals_;
    AircraftSystem& aircraft_;
    const DefDatabase& defs_;
    const GameTime& time_;
    const DefenseSystem* defense_ = nullptr;
    MountCallSystem* calls_ = nullptr;
    struct Walker {
        float x, y, vx, vy;
        Entity e;
    };
    std::vector<Walker> bodies_;  // the people on the ground this step, by x, for those who ride among them
    int64_t bodiesAt_ = -1;
    std::function<void(Entity, float, float)> putDown_;
    std::function<void(Entity, float, float, float, float, float, float)> throw_;
    std::function<bool(Entity)> busy_;
    std::function<bool(float, float, float)> outside_;
    std::function<float(CellPos)> groundFactor_;
    RidingRules rules_;
    RidingSaved saved_;
    mutable std::deque<std::pair<DefId, RideSpec>> specs_;
    std::vector<Entity> order_;
    uint64_t mounts_ = 0;
    uint64_t throws_ = 0;
    uint64_t tripCount_ = 0;
};

// Whether this rider rides its enemies down on purpose: a mounted attack, the player's order, or flight from a fight. Everybody else
// stops for whoever is in the way, and the player's own riding is the player's business.
COLONY_API bool ridesDown(const entt::registry& reg, Entity rider);

// Metres a pawn's body is held up by what it rides (0 on foot): CombatSystem adds it to every height it works out.
COLONY_API float rideLift(const entt::registry& reg, Entity pawn);

// Sine and cosine that every platform works out alike.
COLONY_API void rideSinCos(float angle, float& s, float& c);

}  // namespace colony
