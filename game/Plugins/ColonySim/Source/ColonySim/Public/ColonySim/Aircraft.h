#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace colony {

class AirTraffic;
class Map;

class CombatSystem;
class DefDatabase;
class Rng;
class StateHasher;
class Things;

// Flying machines (sneed 2026-12-02, docs/design/aircraft.md): the kestrel gunship, a two-seat VTOL that takes off from
// a pad, tilts its ring fans forward to cruise, orbits a spot and makes gun runs on enemies there, then comes back and
// lands; and the skyrider, a one-seat riding drone the player's colonist sits on and flies, firing its nose turret.
//
// The sim flies them: where each is (metres, z above sea level like Map::heightAt), how fast, which way it points, how
// it is banked and pitched, how far the fan rings are tilted, the landing gear, the fans' spin, the turret's aim, its
// hit points. Unreal only draws that. They are not Things on the map (nothing walks round them); bullets hit them
// through CombatSystem::setAirTargets. Their numbers are the def's `aircraft` block (data/defs/Things/Aircraft.json).
//
// Headings: `yaw` in radians, the nose pointing along (cos yaw, sin yaw) on the map (0 east, pi/2 north). Speeds are
// metres per real second at 1x (a step is 1/30 of one).

enum class AircraftPhase : uint8_t {
    Parked,    // on its gear (or skids), fans still
    Spooling,  // fans winding up on the ground
    Lifting,   // straight up off the pad, gear coming up
    Flying,    // in the air: the autopilot's pattern, or the rider's hands
    Landing,   // over the pad, coming straight down, gear down
    Settling,  // on the ground, fans winding down
    Crashing,  // shot down: falling, spinning, until it hits the ground
    Wreck,     // burnt out where it fell; cleared after a while
    Overturned,  // a ground vehicle on its roof (rolled over); a pawn standing by can tip it back onto its wheels
    Taxiing,   // rolled over the ground by itself, fans still: into a hangar, or out of it before it takes off (air-traffic.md)
};
COLONY_API const char* aircraftPhaseName(AircraftPhase phase);

// What the autopilot is told to do (AircraftCommand orders).
enum class AircraftOrder : uint8_t {
    Hold,    // stay parked (or, flying, hover where it is)
    Patrol,  // circle (cx, cy) and attack enemies near it
    Return,  // fly back to the pad and land
    Depart,  // fly off the map along (cx, cy) (a unit way) at cruise height, the rider's hands off: a trip to another
             // tile (outland.md step 3); the sim takes it off the map once it is far enough out
    Guard,   // a robot (robots.md): keep to its post (cx, cy), shoot what comes near; a drone takes off to do it, then
             // comes back and sits down again
    Ferry,   // a work flight (WorkFlights.h): to (cx, cy) at height goalZ, and hover there until told the next place, pilot or not
};

// The rider's hands this step (PilotCommand): the way to fly on the map (fx, fy; length 0 to 1 is the throttle), up or
// down (-1 to 1), where the turret aims (metres), the trigger, the boost.
struct AircraftInput {
    float fx = 0.0f;
    float fy = 0.0f;
    float up = 0.0f;
    float aimX = 0.0f;
    float aimY = 0.0f;
    float aimZ = 0.0f;
    bool hasAim = false;
    bool fire = false;
    bool boost = false;
    // Right mouse held (sneed 2026-12-03): the nose is steered to `steerYaw` (radians) and pitched to `steerPitch`
    // (degrees, nose up positive), the way the rider looks; let go, it levels out and keeps that heading.
    bool steer = false;
    float steerYaw = 0.0f;
    float steerPitch = 0.0f;
    int64_t step = -1;  // the step it came in; older than a few steps counts as no input
};

// The def's `aircraft` block.
struct AircraftSpec {
    bool valid = false;
    bool rideable = false;          // a pawn can sit on it and fly it (the skyrider)
    // A ground vehicle (the quad bike, sneed 2026-12-04): it drives on its wheels over the ground instead of flying. The
    // rider's way is where it steers to (the front wheels turn up to `maxSteer` degrees, a car's turning circle from
    // `wheelBase`), the throttle how fast; a way behind it reverses. Turning hard at speed or crossing a steep slope
    // builds sideways force; past `rollG` (in g) it tips over and throws its rider. A step up higher than `stepUp`
    // metres stops it like a wall (a hard crash past `crashSpeed` hurts it and throws the rider).
    bool ground = false;
    float wheelBase = 1.3f;
    float maxSteer = 35.0f;
    float rollG = 0.85f;
    float reverseSpeed = 4.0f;
    float brake = 9.0f;              // m/s per second, braking or rolling to a stop with no throttle
    float stepUp = 0.35f;
    float crashSpeed = 6.0f;
    float wheelRadius = 0.32f;
    // A boat (docs/design/boats.md): goes on water at least `draft` metres deep, a hull `length` by `beam`, its deck edge `freeboard`
    // over the water. `pivot`: how much of its turn it has standing still (paddles: a lot); `windage`: metres a second it is
    // blown along for each unit of wind; `drag` is how fast it loses way (1/s). `paddled`: no engine. `hold`: kilograms it carries.
    bool boat = false;
    bool paddled = false;
    float draft = 0.3f;
    float length = 5.0f;
    float beam = 1.0f;
    float freeboard = 0.4f;
    float pivot = 0.15f;
    float windage = 0.1f;
    float bowLift = 2.0f;            // degrees at full speed
    float strokeRate = 0.6f;         // turns of the shaft, or strokes, a second at full power
    float hold = 0.0f;
    // A two-wheeler (the motorcycle, sneed 2026-12-06): it leans INTO a turn (atan of the sideways g, up to `maxLean`
    // degrees) instead of rolling out of it, and parked with no rider it rests on its stand, tipped `parkRoll` degrees.
    bool lean = false;
    float maxLean = 50.0f;
    float parkRoll = 0.0f;
    // A ground vehicle with a `gun` (the technical): the rider's look turns the turret (up to `turretYawMax` either side)
    // and raises the gun (`gunPitchMin` to `gunPitchMax`); the trigger fires it along that aim.
    bool groundGun = false;
    // A guard robot or gun drone (sneed 2026-12-22, robots.md): nobody rides it; it guards its post by itself, going at
    // most `leash` metres from it. On the ground (`ground`) it turns on the spot like a tracked machine (`trackWidth`
    // apart). In the air (`rotor`) it flies as a multirotor: it leans to push, up to `maxBank`, its body turning at
    // `bodyRate` degrees a second, slowed by `drag` (1/s) and pushed about by the wind (`gust`, m/s2).
    bool robot = false;
    bool rotor = false;
    bool tiltingFans = false;       // its fans or rings tilt (a tiltRate in the def), so the body leans less
    float leash = 20.0f;
    float trackWidth = 0.9f;
    float turretRate = 120.0f;       // degrees a second
    float clearRadius = 2.0f;        // how far round its middle it keeps clear of what is under it
    float gust = 0.0f;
    float drag = 0.3f;
    float bodyRate = 120.0f;
    // The starship (starship.md): it only sets down where `landLength` x `landWidth` metres are flat and free, people get in
    // at `mountAt` (forward, left) and from `boardReach` metres round it, and it is never shot to pieces (`tough`).
    float landLength = 0.0f;
    float landWidth = 0.0f;
    float mountAt[2] = {0.0f, 0.0f};
    float boardReach = 8.0f;
    bool tough = false;
    bool comesWhenCalled = false;   // flies by itself to somebody who can't get down (the skyrider)
    // Chemfuel (docs/design/oil.md): what its tank holds and what a minute (of real time at 1x) of full power burns; 0: needs none.
    float fuelTank = 0.0f;
    float fuelPerMinute = 0.0f;
    int passengers = 0;             // colonists who ride along inside on a trip (the shuttle)
    float size[3] = {1.0f, 1.0f, 1.0f};  // `aircraft.size`: length, width, height, metres; else measured from what bullets hit
    float maxHp = 300.0f;
    float armor = 0.0f;              // share of each hit's damage stopped (0 to 0.9)
    float hoverSpeed = 8.0f;         // the most it flies with its fans level (m/s)
    float cruiseSpeed = 40.0f;       // the autopilot's cruise
    float maxSpeed = 50.0f;
    float boostSpeed = 0.0f;         // a rider's boost (0: none)
    float accel = 6.0f;              // m/s per second, along and across
    float climbRate = 4.0f;          // m/s up or down
    float tiltRate = 0.25f;          // fan rings tilted from level (0) to cruise (1) in 1/tiltRate seconds
    float turnRate = 30.0f;          // the most it turns, degrees a second
    float maxBank = 35.0f;           // degrees
    float spoolSeconds = 3.0f;
    float spoolDownSeconds = 4.0f;
    float gearSeconds = 2.0f;
    float liftHeight = 8.0f;         // the climb off the pad before it flies on
    float gearUpHeight = 4.0f;       // over the ground before the gear comes up
    float cruiseHeight = 28.0f;      // over the ground
    float attackHeight = 16.0f;
    float minClearance = 2.0f;       // never lower than this over the ground or a roof, except landing
    float maxHeight = 60.0f;
    float orbitRadius = 45.0f;
    float sensorRange = 80.0f;       // enemies this near its patrol spot (or itself) are attacked
    float landSpeed = 2.5f;          // coming down over the pad
    // Weapons: a gun (Things def with verbs) fired from the muzzle offsets in the body (metres: forward, left, up),
    // every `gunEvery` steps for `gunBurst` shots then `gunRest` steps off, within `gunRange`; the turret turns
    // `turretYawMax` degrees each way and tilts `gunPitchMin` to `gunPitchMax`.
    DefId gun;
    int gunEvery = 4;
    int gunBurst = 12;
    int gunRest = 45;
    float gunRange = 70.0f;
    float gunSpread = 0.03f;
    // A rider's gun (the skyrider's minigun, sneed 2026-12-03): winds up for `spinUpSteps`, then fires every `gunEvery`
    // steps while the trigger is held (no bursts); each shot heats it by `heatPerShot` (0 to 1) and it cools by
    // `coolPerStep`, the spread going from `gunSpread` cold to `gunSpreadMax` hot.
    int spinUpSteps = 0;
    float gunSpreadMax = 0.0f;
    float heatPerShot = 0.0f;
    float coolPerStep = 0.0f;
    float turretYawMax = 110.0f;
    float gunPitchMin = -60.0f;
    float gunPitchMax = 10.0f;
    std::vector<float> muzzles;      // triples
    // Rockets (autopilot only): `rocketSalvo` shots `rocketEvery` steps apart once per gun run, nose on within
    // `rocketCone` degrees, nearer than `rocketRange`.
    DefId rocket;
    int rocketSalvo = 0;
    int rocketEvery = 6;
    float rocketRange = 55.0f;
    float rocketCone = 10.0f;
    std::vector<float> rocketMuzzles;
    // Where bullets hit it: spheres in the body (forward, left, up, radius), metres.
    std::vector<float> hitSpheres;
    float hitBound = 0.0f;           // the ball round all of them
    // The rider's seat over the skids (forward, left, up) and how near a pawn must stand to get on.
    float seat[3] = {0.0f, 0.0f, 0.95f};
    // A ground vehicle's other seats (forward, left, up each): passengers who shoot their own guns (riding.md).
    std::vector<float> seats;
    float mountReach = 3.0f;
    // The wreck's blast where it hits the ground.
    float crashBlastRadius = 4.0f;
    float crashBlastDamage = 60.0f;
    DefId crashBlastType;
    int wreckSeconds = 90;

    static AircraftSpec read(const Def& def, const DefDatabase& defs);
};

// On an animal that is or was the player's own (MountCalls.h; a machine has it in Aircraft::own). Saved, and it goes over to other maps.
struct OwnMount {
    uint32_t mount = 0;    // CallRecord::id (MountCalls.h); 0 nobody's
    bool former = false;   // dead, or no longer one of theirs: it doesn't come, and still nothing is got out of it
    uint32_t serial = 0;   // which body of that mount it is: an older one that turns up on a map that woke again is put away
    uint64_t look = 0;     // an animal's looks (AnimalSystem::look) as the first body had them, 0: its own
    bool female = false;   // with `look`
};

struct Aircraft {
    uint32_t id = 0;
    DefId def;
    std::string defName;  // the def by name, filled only in saves (AircraftSystem::saved and restore)
    uint32_t faction = 1;  // a FactionId (Fighters.h): kPlayerFaction 1
    AircraftPhase phase = AircraftPhase::Parked;
    int64_t phaseStep = 0;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float vz = 0.0f;
    float yaw = 0.0f;
    float pitch = 0.0f;      // degrees, nose up positive
    float roll = 0.0f;       // degrees, right wing down positive
    float tilt = 0.0f;       // fan rings: 0 level (hover) to 1 tilted for cruise. A boat: water aboard, 1 sinks it
    float gear = 1.0f;       // 1 down, 0 up
    float spin = 0.0f;       // fans: 0 still to 1 full power
    float turretYaw = 0.0f;  // radians off the nose
    float gunPitch = 0.0f;   // radians
    float hp = 0.0f;
    Entity rider = kNoEntity;
    AircraftOrder order = AircraftOrder::Hold;
    float cx = 0.0f;         // patrol spot
    float cy = 0.0f;
    float padX = 0.0f;       // where it took off and lands again
    float padY = 0.0f;
    float padYaw = 0.0f;
    float goalZ = 0.0f;      // Ferry
    bool workUse = true;     // colonists may take it to get to work (WorkFlights.h)
    Entity target = kNoEntity;
    int retargetIn = 0;
    int run = 0;             // gun run: 0 coming in, 1 breaking away
    int gunCooldown = 0;
    int burstLeft = 0;
    int rocketsLeft = 0;
    int rocketCooldown = 0;
    int muzzleNext = 0;
    int shotsFired = 0;
    bool firing = false;     // the gun fired this step (for Unreal's barrel spin and flash)
    float aimPitch = 0.0f;   // the rider's gun pitch (degrees): the steered nose's, back to 0 when let go
    float heat = 0.0f;       // a rider's gun: 0 cold to 1 hot (its spread)
    int spinUp = 0;          // steps the rider's gun has wound up
    float spinRoll = 0.0f;   // Crashing: how fast it rolls over, degrees a second
    float steer = 0.0f;      // ground vehicles: the front wheels' turn (radians, left positive)
    float wheel = 0.0f;      // ground vehicles: how far the wheels have turned (radians, wrapped)
    AircraftInput input;
    float fuel = -1.0f;      // chemfuel in the tank; below 0 it was never filled: full
    OwnMount own;            // the player's own to call (MountCalls.h)
    // Its place (AirTraffic.h). `cleared`: (padX, padY) is a place given to it and kept for it until it stands there. `waitSince`: the
    // step it began to wait for one in the air, -1 not waiting; for one that stands, it isn't rolled into the hangar before then.
    bool cleared = false;
    int8_t padLevel = 0;     // the storey that place is on
    int64_t waitSince = -1;
    float rollX = 0.0f;      // Taxiing: where to
    float rollY = 0.0f;
    float rollYaw = 0.0f;
    uint8_t rollThen = 0;    // Taxiing: 0 stays there, 1 takes off from there. In the air: 2 it can't fly on and comes down
                             // near by, 3 it never stood on this map
    bool alone = false;      // called: it drives itself by `input`, nobody on it
    // Where it lives, while a caravan has it on the road (RoadTraffic.h): its place on that world tile, -1 none.
    int baseTile = -1;
    float baseX = 0.0f;
    float baseY = 0.0f;
};

// Who is in the air this step, and who gives way to whom (AircraftTraffic.cpp).
struct AirBody {
    uint32_t id = 0;       // 0: a shuttle of LandingSystem's
    int rank = 0;          // the higher one keeps its way; between equals the older craft
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float yaw = 0.0f;
    float length = 1.0f;
    float width = 1.0f;
    float height = 2.0f;
    int column = 0;        // straight down (-1): nobody goes under it; straight up (1): nobody goes over it
};

struct AircraftSaved {
    uint32_t nextId = 1;
    std::vector<Aircraft> aircraft;
};

// An enemy machine for a fighter to shoot at (AircraftSystem::nearestHostile): where to aim, ahead of it if it moves.
struct HostileMachine {
    uint32_t id = 0;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float height = 0.0f;  // over the ground
};

// The water's height over still water at a place and step, for waves `height` metres high (AircraftBoats.cpp).
COLONY_API float boatWave(float x, float y, int64_t step, float height);

class COLONY_API AircraftSystem {
public:
    AircraftSystem(Things& things, CombatSystem& combat, const DefDatabase& defs, Rng& rng);

    // The highest thing to stand on at (x, y): the ground, a roof, a wall's top, a rock top (metres).
    // The surface under a point, for something at height fromZ (floating rocks count only from beside or above them).
    void setGround(std::function<float(float, float, float)> ground) { ground_ = std::move(ground); }
    // Rock hung in the air that a ridden craft can't fly through; unset on maps without any.
    void setSolid(std::function<bool(float, float, float)> solid) { solid_ = std::move(solid); }
    // The same for a machine that rolls and stands at height z: a floor under a roof counts (it drives into a garage).
    void setRollGround(std::function<float(float x, float y, float z, bool doorsOpen)> ground) { rollGround_ = std::move(ground); }
    // Who may set down where, and who gives way in the air. Unset: every craft for itself.
    void setTraffic(AirTraffic* traffic) { traffic_ = traffic; }
    // Whether a parked one is wanted where it stands (people are getting in): it isn't rolled into the hangar.
    void setStays(std::function<bool(uint32_t)> stays) { stays_ = std::move(stays); }
    // The map's size (m): a ground vehicle stops at its edge as at a wall.
    void setBounds(float width, float height) {
        boundW_ = width;
        boundH_ = height;
    }
    // Past that edge, whether a ground vehicle can stand at (x, y) (one connected world). Unset: the edge stops it.
    void setOutside(std::function<bool(float x, float y)> outside) { outside_ = std::move(outside); }
    // A machine from another map, as it was there, under a new id; nobody is on it.
    uint32_t bringOver(Aircraft a);
    void seat(uint32_t id, Entity rider, const AircraftInput& input);  // straight onto its controls
    // Whether a pawn is an enemy of a side, alive, awake and worth shooting (Sim fills it in).
    void setEnemy(std::function<bool(uint32_t faction, Entity pawn)> enemy) { enemy_ = std::move(enemy); }
    // Whether nothing blocks the line between two points (metres). Robots hold their fire at a wall. Unset: always clear.
    void setSees(std::function<bool(float x0, float y0, float z0, float x1, float y1, float z1)> sees) { sees_ = std::move(sees); }
    // Whether a pawn can get on or keep riding (alive, awake, on the map).
    void setCanRide(std::function<bool(Entity pawn)> canRide) { canRide_ = std::move(canRide); }
    // Puts a rider down beside the machine when it lets it off (Sim finds a standable spot).
    void setDropRider(std::function<void(Entity pawn, float x, float y, float fromZ)> dropRider) { dropRider_ = std::move(dropRider); }
    // The wind, map units (Weather: strength times direction), told every step. Waves and drifting boats go by it.
    void setWind(float x, float y) {
        windX_ = x;
        windY_ = y;
    }
    // Whether a machine with a `landLength` has room to stand there (metres, radians). Unset: always.
    void setRoomToLand(std::function<bool(float x, float y, float yaw, float length, float width)> room) { room_ = std::move(room); }
    // Throws a rider off (a ground vehicle tipping over or crashing): put down at (x, y), knocked down away from
    // (fromX, fromY), going (vx, vy) metres a second as the vehicle did. Unset: dropRider.
    void setThrowRider(std::function<void(Entity pawn, float x, float y, float fromX, float fromY, float vx, float vy)> throwRider) {
        throwRider_ = std::move(throwRider);
    }
    // Overturned ground vehicles so far, and riders thrown (tests, smoke).
    uint64_t rollovers() const { return rollovers_; }

    // ---- Commands ----
    // A new machine of a def with an `aircraft` block, parked at (x, y) on the ground with its nose along `yaw`.
    bool spawn(DefId def, float x, float y, float yaw, uint32_t faction, uint32_t& id, std::string& error);
    // A new boat in the water at (x, y), or as near as there is room for it.
    bool launch(DefId def, float x, float y, float yaw, uint32_t faction, uint32_t& id, std::string& error);
    // Whether a boat of that kind floats free there: deep enough all along its hull, no jetty or building in the way.
    bool boatFits(const AircraftSpec& s, float x, float y, float yaw) const;
    // Where somebody stands to get in or out of a boat lying where `a` does: the nearest dry or wadeable cell beside its hull to
    // (x, y). False when there is only deep water round it.
    bool boatLanding(const Aircraft& a, float x, float y, CellPos& out) const;
    float hullGap(const Aircraft& a, float x, float y) const;  // metres from a point to its side, 0 aboard
    bool boatRoom(const AircraftSpec& s, float& x, float& y, float& yaw) const;  // the nearest place within 20 m it could go in
    void pumpOut(uint32_t id);
    void keepRolling(uint32_t id, float vx, float vy);  // one that came over from another map, at its speed
    void setBase(uint32_t id, int tile);  // it comes back to where it stands now (Aircraft::baseTile)
    void setCondition(uint32_t id, float hp, float fuel);  // as it was when it sailed off another map
    float boatSurface(float x, float y) const;  // the water's height, the ground's where there is none
    float waveHeight(float x, float y) const;   // metres, boatWave's `height`
    // Gunship orders. Patrol starts it up if parked; Return brings it home; Hold parks it (lands where it is).
    bool order(uint32_t id, AircraftOrder order, float x, float y, std::string& error);
    // A robot's post: where it stands and which way it faces (radians). A drone lands there.
    void setMap(Map& map) { map_ = &map; }
    bool guard(uint32_t id, float x, float y, float yaw, std::string& error);
    // A work flight: takes off with `pilot` at the controls (or nobody), goes to each place it is sent, and is set down there.
    // `takeOver`: the player has the controls now, or nobody flies it on.
    bool ferry(uint32_t id, Entity pilot, std::string& error);
    bool ferryTo(uint32_t id, float x, float y, float z);
    bool setDown(uint32_t id, float x, float y, float yaw);
    void takeOver(uint32_t id);
    // Keeps a place for a machine on its way (a work flight's pad), so nobody else is sent there.
    void keepPlace(uint32_t id, float x, float y, float yaw, int level);
    bool setWorkUse(uint32_t id, bool on);
    bool grounded(uint32_t id) const { return grounded_.count(id) != 0; }
    // Off on a trip: takes off if parked and flies away along (wayX, wayY), rider or not (outland.md step 3).
    bool depart(uint32_t id, float wayX, float wayY, std::string& error);
    // Straight up and out of the sky, rider or not (the starship, to orbit).
    bool ascend(uint32_t id, std::string& error);
    // One that arrived has no old place on this map: near (x, y) it looks for a pad, the landing zone or open ground.
    void arrivedNew(uint32_t id, float x, float y, int level);
    // The autopilot takes it to (x, y) and sets it down there, whoever is at the controls.
    bool bringDown(uint32_t id, float x, float y, float yaw);
    // Nobody can take it up while `why` isn't empty (the starship without fuel; told again every step, not saved).
    void setGrounded(uint32_t id, const std::string& why);
    // A machine arriving from a trip: in the air at (x, y), cruise height, coming in to land at (padX, padY).
    bool arrive(DefId def, float x, float y, float padX, float padY, float hp, uint32_t faction, uint32_t& id, std::string& error);
    // A pawn gets on (it must be near and the machine parked or hovering low) or off.
    bool mount(uint32_t id, Entity pawn, std::string& error);
    bool dismount(Entity pawn, std::string& error);
    // The rider's hands this step.
    bool pilot(Entity pawn, const AircraftInput& input, std::string& error);
    // A called machine's way this step, with nobody on it (MountCalls.h); `on` false: it stops and stands there.
    void driveAlone(uint32_t id, const AircraftInput& input, bool on);
    // Puts a ground vehicle down there on its wheels, standing still.
    void place(uint32_t id, float x, float y, float yaw);
    void setOwn(uint32_t id, const OwnMount& own, uint32_t faction);
    bool remove(uint32_t id);
    // Takes a machine away with its rider still aboard (off on a trip; the rider is the caller's to move).
    bool takeAway(uint32_t id);
    void shift(uint32_t id, float dx, float dy);  // a ground machine pushed on, over a line between two maps

    // ---- Every step ----
    void step(int64_t now);
    // The step it is, for what is asked before step() has its turn: a loaded game has had no last step to know it from.
    void setNow(int64_t now) { now_ = now; }

    // ---- Combat ----
    // The nearest of a bullet's step from (x0, y0, z0) to (x1, y1, z1) that meets a machine (`t` 0 to 1 along it);
    // never its own shooter's machine (nor `aboard`, the one the shooter sits in as a passenger).
    bool hitTest(float x0, float y0, float z0, float x1, float y1, float z1, Entity launcher, float& t, uint32_t& id,
                 uint32_t aboard = 0) const;
    void damage(uint32_t id, float amount, Entity by);
    // A ground vehicle ran into a body and lost `lost` metres a second of its speed: enough of that at once is a crash, as
    // into a wall (docs/design/thrown-bodies.md).
    void checkSpeed(uint32_t id, float lost);
    // Mends a machine by `amount` hit points, up to its most (the star port's repair bill, star-port.md).
    void repair(uint32_t id, float amount);

    // The nearest robot of another side within `range` metres, up and working.
    bool nearestHostile(uint32_t faction, float x, float y, float range, HostileMachine& out) const;

    // The rules it picks targets by (Sim's): an enemy of that side, and nothing in the way.
    bool hostile(uint32_t faction, Entity pawn) const { return enemy_ && enemy_(faction, pawn); }
    bool sees(float x0, float y0, float z0, float x1, float y1, float z1) const { return !sees_ || sees_(x0, y0, z0, x1, y1, z1); }

    // ---- Reading ----
    bool waiting(const Aircraft& a) const;  // in the air with nowhere to land yet
    bool standing(const Aircraft& a) const;  // on the ground: parked, winding up or down, rolled about
    const std::vector<Aircraft>& all() const { return aircraft_; }
    const Aircraft* find(uint32_t id) const;
    const Aircraft* ridden(Entity pawn) const;  // the machine a pawn sits on, or null
    const AircraftSpec* spec(DefId def) const;
    // Where its seat is now (metres) and which way the rider faces.
    void seatAt(const Aircraft& a, float& x, float& y, float& z) const;
    // A point in the body (forward, left, up metres) on the map, with its pitch, roll and yaw.
    void bodyPoint(const Aircraft& a, float f, float l, float u, float& x, float& y, float& z) const;
    // Shots fired by every machine so far (tests).
    uint64_t shotsFired() const { return shots_; }

    // Whether it burns fuel: the colony's own machines with a tank (raiders and robots bring what they need).
    bool burnsFuel(const Aircraft& a) const;
    float fuelShare(const Aircraft& a) const;  // 0 to 1, -1 for one that burns none
    float fuelRoom(uint32_t id) const;         // units its tank still takes
    float addFuel(uint32_t id, float units);   // returns what went in

    AircraftSaved saved() const;
    bool restore(const AircraftSaved& saved, std::string& error);
    // After a load: the step the last one ran at, so an order given before the next step counts as fresh.
    void setClock(int64_t now) { now_ = now; }
    void hashState(StateHasher& h) const;

private:
    Aircraft* get(uint32_t id);
    float groundAt(float x, float y) const;
    float rollGround(const Aircraft& a, float x, float y, bool doorsOpen = false) const;
    float clearanceGround(const Aircraft& a) const;
    void setPhase(Aircraft& a, AircraftPhase phase);
    // Traffic (AircraftTraffic.cpp, air-traffic.md).
    float standGround(const Aircraft& a) const;  // under its wheels, whatever roof is over it
    bool beginFlight(Aircraft& a, std::string& error);  // winds up, or rolls out from under a roof first
    void setDownHere(Aircraft& a, const AircraftSpec& s);  // where it is, or on the nearest place nobody stands on
    // Others about: it goes up and comes down over its own place and crosses between at a height of its own.
    bool crowded(const Aircraft& a) const;
    float wayHeight(const Aircraft& a, const AircraftSpec& s) const;  // over the ground
    void lookAtAir();
    void givePlaces();
    void holdAt(const Aircraft& a, const AircraftSpec& s, float& x, float& y, float& z, float& yaw) const;  // its place in the stack
    void keepApart(const Aircraft& a, const AircraftSpec& s, float& wantVx, float& wantVy, float& wantZ, float& wantSpeed) const;
    void overTheLand(const Aircraft& a, const AircraftSpec& s, float& wantVx, float& wantVy, float& wantZ, float& wantSpeed) const;
    void pushApart();
    bool airClear(const Aircraft& a, const AircraftSpec& s, bool up) const;  // the way straight down (or up)
    void roll(Aircraft& a, const AircraftSpec& s);
    bool spent(const Aircraft& a, const AircraftSpec& s) const;
    void parkedCraft(Aircraft& a, const AircraftSpec& s);
    void autopilot(Aircraft& a, const AircraftSpec& s, float& wantVx, float& wantVy, float& wantZ, float& wantYaw,
                   bool& cruise, float& wantSpeed);
    void flyTowards(Aircraft& a, const AircraftSpec& s, float wantVx, float wantVy, float wantZ, float wantYaw, bool cruise,
                    float wantSpeed);
    void aimTurret(Aircraft& a, const AircraftSpec& s, float tx, float ty, float tz);
    bool turretOn(const Aircraft& a, const AircraftSpec& s, float tx, float ty, float tz) const;
    void fireGun(Aircraft& a, const AircraftSpec& s, float tx, float ty, float tz, bool rockets);
    void riderGun(Aircraft& a, const AircraftSpec& s, bool trigger);
public:
    // A rider's gun: where it points (metres from the machine's middle along it) and its spread now (radians-ish, the
    // share fireFrom takes). The crosshair Unreal draws is this line.
    static void riderAim(const Aircraft& a, float& dx, float& dy, float& dz);
    static float riderSpread(const AircraftSpec& s, float heat);
private:
    void pickTarget(Aircraft& a, const AircraftSpec& s);
    void crash(Aircraft& a);
    void letRiderOff(Aircraft& a);
    void throwRiderOff(Aircraft& a, float speed);
    void drive(Aircraft& a, const AircraftSpec& s, int64_t now);
    void overturn(Aircraft& a, float side);
    // Boats (AircraftBoats.cpp).
    void sail(Aircraft& a, const AircraftSpec& s, int64_t now);
    void sink(Aircraft& a, const AircraftSpec& s, int64_t now);
    void boatRide(Aircraft& a, const AircraftSpec& s, int64_t now, float turn, float ahead);
    bool boatClear(const Aircraft& a, const AircraftSpec& s, float x, float y, float yaw) const;
    void floatFree(Aircraft& a, const AircraftSpec& s);
    // Robots and drones (AircraftRobots.cpp, robots.md).
    struct EnemyList {
        uint32_t faction;
        int64_t step;  // when it was made: good for that step only
        std::vector<Entity> pawns;
    };
    const std::vector<Entity>& enemiesOf(uint32_t faction);
    void robotWatch(Aircraft& a, const AircraftSpec& s);
    bool robotSees(const Aircraft& a, const AircraftSpec& s, Entity target) const;
    void robotFight(Aircraft& a, const AircraftSpec& s, float share);
    bool robotClear(const Aircraft& a, const AircraftSpec& s, float yaw, float far) const;
    void robotRoll(Aircraft& a, const AircraftSpec& s);
    void droneFly(Aircraft& a, const AircraftSpec& s);
    void droneFall(Aircraft& a, const AircraftSpec& s);
    void wreckSlide(Aircraft& a);
    // The machines standing or rolling on the ground are solid to walkers, by their measured shape (Solids.json).
    void robotSolids();
    void blast(const Aircraft& a, const AircraftSpec& s, float penetration);

    Things& things_;
    CombatSystem& combat_;
    const DefDatabase& defs_;
    Rng& rng_;
    std::function<float(float, float, float)> ground_;
    std::function<bool(float, float, float)> solid_;
    float seenFrom_ = 0.0f;  // how high the craft being looked after is; 0: the land itself
    void keepOutOfRock(Aircraft& a, float x, float y, float z);
    float windX_ = 0.0f;
    float windY_ = 0.0f;
    std::function<float(float, float, float, bool)> rollGround_;
    float boundW_ = 0.0f;  // 0: no edge
    std::function<bool(float, float)> outside_;
    float boundH_ = 0.0f;
    std::function<bool(uint32_t, Entity)> enemy_;
    std::function<bool(Entity)> canRide_;
    std::function<bool(float, float, float, float, float, float)> sees_;
    std::function<bool(float, float, float, float, float)> room_;
    std::map<uint32_t, std::string> grounded_;
    std::vector<EnemyList> enemyLists_;
    Map* map_ = nullptr;
    std::map<uint32_t, std::array<int, 4>> solidAt_;  // where each one's shape stands now, in coarse steps (def last)
    std::function<void(Entity, float, float, float)> dropRider_;
    std::function<void(Entity, float, float, float, float, float, float)> throwRider_;
    AirTraffic* traffic_ = nullptr;
    std::vector<AirBody> air_;
    std::function<bool(uint32_t)> stays_;
    std::map<uint32_t, int> queue_;  // who waits in the air, and which place in the stack it has
    uint64_t rollovers_ = 0;
    std::vector<Aircraft> aircraft_;
    mutable std::deque<std::pair<DefId, AircraftSpec>> specs_;  // a deque: spec() pointers stay good as it grows
    uint32_t nextId_ = 1;
    int64_t now_ = 0;
    uint64_t shots_ = 0;
};

}  // namespace colony
