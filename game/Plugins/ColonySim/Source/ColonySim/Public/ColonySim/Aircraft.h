#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace colony {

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
};
COLONY_API const char* aircraftPhaseName(AircraftPhase phase);

// What the autopilot is told to do (AircraftCommand orders).
enum class AircraftOrder : uint8_t {
    Hold,    // stay parked (or, flying, hover where it is)
    Patrol,  // circle (cx, cy) and attack enemies near it
    Return,  // fly back to the pad and land
    Depart,  // fly off the map along (cx, cy) (a unit way) at cruise height, the rider's hands off: a trip to another
             // tile (outland.md step 3); the sim takes it off the map once it is far enough out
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
    // A tank (sneed 2026-12-15): the second trigger fires the coax machine gun (the first fires the main gun), and
    // `smoke` fires a salvo from the smoke dischargers.
    bool fireAlt = false;
    bool smoke = false;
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
    // A two-wheeler (the motorcycle, sneed 2026-12-06): it leans INTO a turn (atan of the sideways g, up to `maxLean`
    // degrees) instead of rolling out of it, and parked with no rider it rests on its stand, tipped `parkRoll` degrees.
    bool lean = false;
    float maxLean = 50.0f;
    float parkRoll = 0.0f;
    // A ground vehicle with a `gun` (the technical): the rider's look turns the turret (up to `turretYawMax` either side)
    // and raises the gun (`gunPitchMin` to `gunPitchMax`); the trigger fires it along that aim.
    bool groundGun = false;
    // Tracks (the Bulwark tank, sneed 2026-12-15, docs/design/tank.md): it turns on the spot by running its tracks
    // against each other (`turnRate` degrees a second standing, `turnAtSpeed` of that at top speed) instead of
    // steering wheels, and reverses straight back when the way wanted is behind it.
    bool tracked = false;
    float turnAtSpeed = 0.5f;
    // A main gun (`cannon`, a Things weapon def) on a turret: the turret turns at `turretRate` degrees a second to the
    // rider's look; the gun leaves from the trunnions (`turretAt` forward, left, up of the middle; `trunnionForward`
    // ahead of the ring) along a barrel `barrelLength` long. One round, then `cannonReloadSteps` to load the next; it
    // carries `cannonAmmo` rounds, topped up beside a vehicle bay of its side. The rider's gun (`gun`) is then the coax.
    DefId cannon;
    int cannonReloadSteps = 180;
    int cannonAmmo = 0;
    float cannonSpread = 0.004f;
    float cannonRange = 300.0f;
    float turretRate = 40.0f;
    float turretAt[3] = {0.0f, 0.0f, 2.0f};
    float trunnionForward = 0.0f;
    float barrelLength = 5.0f;
    // Smoke dischargers: `smokeSalvos` salvos of `smokeGrenades` (a Things weapon def `smokeLauncher`), fanned across
    // the turret's front, `smokeRange` out, `smokeReloadSteps` apart.
    DefId smokeLauncher;
    int smokeSalvos = 0;
    int smokeGrenades = 4;
    float smokeRange = 25.0f;
    int smokeReloadSteps = 900;
    // Heavy armour: a hit under `armorThreshold` damage (rifle and machine gun bullets) only scratches it (`scratch` of
    // it gets through); bigger hits lose `armor` of themselves.
    float armorThreshold = 0.0f;
    float scratch = 1.0f;
    // Below `crippledAt` of its hit points the engine is hit: it makes only `crippledSpeed` of its speed.
    float crippledAt = 0.0f;
    float crippledSpeed = 1.0f;
    // Shot to pieces, its ammunition cooks off `cookOffSeconds` later (the crash blast then; 0: at once).
    float cookOffSeconds = 0.0f;
    // Weight (stats.mass, kg): a heavy machine drives through what is in its way (tank.md "Weight"): plants,
    // things and buildings ahead lose hit points by its weight and speed, people in its way are knocked down and hurt.
    float mass = 0.0f;
    bool crushes = false;
    float halfWidth = 0.8f;   // half its width (m), for what it drives over
    float halfLength = 1.5f;  // half its length (m)
    int passengers = 0;             // colonists who ride along inside on a trip (the shuttle)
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
    // The rider's seat over the skids (forward, left, up) and how near a pawn must stand to get on.
    float seat[3] = {0.0f, 0.0f, 0.95f};
    float mountReach = 3.0f;
    // The wreck's blast where it hits the ground.
    float crashBlastRadius = 4.0f;
    float crashBlastDamage = 60.0f;
    DefId crashBlastType;
    int wreckSeconds = 90;

    static AircraftSpec read(const Def& def, const DefDatabase& defs);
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
    float tilt = 0.0f;       // fan rings: 0 level (hover) to 1 tilted for cruise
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
    float trackL = 0.0f;     // tracked: how far each track has run (m, wrapped at 1000)
    float trackR = 0.0f;
    // A main gun (tank.md): rounds aboard, steps left loading the next, smoke salvos left and their reload, the step
    // the ammunition cooks off (-1: none waiting), and what fired this step (Unreal: recoil, flash, sounds).
    int ammo = 0;
    int reload = 0;
    int smokeLeft = 0;
    int smokeCooldown = 0;
    int64_t blastAt = -1;
    bool cannonFired = false;
    bool smokeFired = false;
    uint32_t cannonShots = 0;
    AircraftInput input;
};

struct AircraftSaved {
    uint32_t nextId = 1;
    std::vector<Aircraft> aircraft;
};

class COLONY_API AircraftSystem {
public:
    AircraftSystem(Things& things, CombatSystem& combat, const DefDatabase& defs, Rng& rng);

    // The highest thing to stand on at (x, y): the ground, a roof, a wall's top, a rock top (metres).
    void setGround(std::function<float(float, float)> ground) { ground_ = std::move(ground); }
    // The map's size (m): a ground vehicle stops at its edge as at a wall.
    void setBounds(float width, float height) {
        boundW_ = width;
        boundH_ = height;
    }
    // Whether a pawn is an enemy of a side, alive, awake and worth shooting (Sim fills it in).
    void setEnemy(std::function<bool(uint32_t faction, Entity pawn)> enemy) { enemy_ = std::move(enemy); }
    // Whether a pawn can get on or keep riding (alive, awake, on the map).
    void setCanRide(std::function<bool(Entity pawn)> canRide) { canRide_ = std::move(canRide); }
    // Puts a rider down beside the machine when it lets it off (Sim finds a standable spot).
    void setDropRider(std::function<void(Entity pawn, float x, float y)> dropRider) { dropRider_ = std::move(dropRider); }
    // Throws a rider off (a ground vehicle tipping over or crashing): put down at (x, y), knocked down away from
    // (fromX, fromY), hurt by how fast it was going (m/s). Unset: dropRider.
    void setThrowRider(std::function<void(Entity pawn, float x, float y, float fromX, float fromY, float speed)> throwRider) {
        throwRider_ = std::move(throwRider);
    }
    // Overturned ground vehicles so far, and riders thrown (tests, smoke).
    uint64_t rollovers() const { return rollovers_; }
    // A heavy machine driving into what is in its way (tank.md): the cells its front sweeps this step (centre, its way
    // and half width, metres), its weight (kg) and speed (m/s); the Sim hurts what is there and says how much it held it
    // back (0 nothing, 1 it stopped it this step).
    void setCrush(std::function<float(uint32_t id, float x, float y, float dirX, float dirY, float halfWidth, float mass, float speed)> crush) {
        crush_ = std::move(crush);
    }
    // Whether a machine at (x, y) of a side is beside one of that side's vehicle bays (its rounds are topped up there).
    void setResupply(std::function<bool(uint32_t faction, float x, float y)> resupply) { resupply_ = std::move(resupply); }

    // ---- Commands ----
    // A new machine of a def with an `aircraft` block, parked at (x, y) on the ground with its nose along `yaw`.
    bool spawn(DefId def, float x, float y, float yaw, uint32_t faction, uint32_t& id, std::string& error);
    // Gunship orders. Patrol starts it up if parked; Return brings it home; Hold parks it (lands where it is).
    bool order(uint32_t id, AircraftOrder order, float x, float y, std::string& error);
    // Off on a trip: takes off if parked and flies away along (wayX, wayY), rider or not (outland.md step 3).
    bool depart(uint32_t id, float wayX, float wayY, std::string& error);
    // A machine arriving from a trip: in the air at (x, y), cruise height, coming in to land at (padX, padY).
    bool arrive(DefId def, float x, float y, float padX, float padY, float hp, uint32_t faction, uint32_t& id, std::string& error);
    // A pawn gets on (it must be near and the machine parked or hovering low) or off.
    bool mount(uint32_t id, Entity pawn, std::string& error);
    bool dismount(Entity pawn, std::string& error);
    // The rider's hands this step.
    bool pilot(Entity pawn, const AircraftInput& input, std::string& error);
    bool remove(uint32_t id);
    // Takes a machine away with its rider still aboard (off on a trip; the rider is the caller's to move).
    bool takeAway(uint32_t id);

    // ---- Every step ----
    void step(int64_t now);

    // ---- Combat ----
    // The nearest of a bullet's step from (x0, y0, z0) to (x1, y1, z1) that meets a machine (`t` 0 to 1 along it);
    // never its own shooter's machine.
    bool hitTest(float x0, float y0, float z0, float x1, float y1, float z1, Entity launcher, float& t, uint32_t& id) const;
    void damage(uint32_t id, float amount, Entity by);
    // Mends a machine by `amount` hit points, up to its most (the star port's repair bill, star-port.md).
    void repair(uint32_t id, float amount);

    // ---- Reading ----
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

    AircraftSaved saved() const;
    bool restore(const AircraftSaved& saved, std::string& error);
    void hashState(StateHasher& h) const;

private:
    Aircraft* get(uint32_t id);
    float groundAt(float x, float y) const;
    float clearanceGround(const Aircraft& a) const;
    void setPhase(Aircraft& a, AircraftPhase phase);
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
    void driveTracks(Aircraft& a, const AircraftSpec& s, float fx, float fy, float throttle, float& speed, float& yawRate);
    bool blockedByCrush(Aircraft& a, const AircraftSpec& s, float speed);
    void tankGuns(Aircraft& a, const AircraftSpec& s, bool fresh);
    void fireCannon(Aircraft& a, const AircraftSpec& s);
    void fireSmoke(Aircraft& a, const AircraftSpec& s);
    void cookOff(Aircraft& a, const AircraftSpec& s);
public:
    // Where the main gun's muzzle is now and which way it points (unit), on the map.
    void cannonMuzzle(const Aircraft& a, const AircraftSpec& s, float& x, float& y, float& z, float& dx, float& dy, float& dz) const;
private:
    void overturn(Aircraft& a, float side);

    Things& things_;
    CombatSystem& combat_;
    const DefDatabase& defs_;
    Rng& rng_;
    std::function<float(float, float)> ground_;
    float boundW_ = 0.0f;  // 0: no edge
    float boundH_ = 0.0f;
    std::function<bool(uint32_t, Entity)> enemy_;
    std::function<bool(Entity)> canRide_;
    std::function<void(Entity, float, float)> dropRider_;
    std::function<void(Entity, float, float, float, float, float)> throwRider_;
    std::function<float(uint32_t, float, float, float, float, float, float, float)> crush_;
    std::function<bool(uint32_t, float, float)> resupply_;
    uint64_t rollovers_ = 0;
    std::vector<Aircraft> aircraft_;
    mutable std::deque<std::pair<DefId, AircraftSpec>> specs_;  // a deque: spec() pointers stay good as it grows
    uint32_t nextId_ = 1;
    int64_t now_ = 0;
    uint64_t shots_ = 0;
};

}  // namespace colony
