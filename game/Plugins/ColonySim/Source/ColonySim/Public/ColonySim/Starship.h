#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/ShipGuns.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class AircraftSystem;
class DefDatabase;
class RaidSystem;
class StarPortSystem;
class StateHasher;
class Things;
struct GameTime;
struct Recipe;

// The colony's own starship (sneed 2026-12-23, docs/design/starship.md): one pre-made ship, built section by section on
// a big dock out of parts that each need another industry. Every finished section draws an attack. Its reactor then
// takes RimWorld's 15 days to warm up while raiders keep coming; from then on it is a ship to fly by hand
// (AircraftSystem flies it), with its own guns (ShipBattery), that can cross the world, go up to orbit and land again.
// In orbit it can run its Threshold drive and leave for another star: the end of the main story, not of the game.
//
// This class keeps what the ship is; Sim (StarshipFlight.cpp) moves it between maps and orbit and fires its guns.
enum class StarshipStage : uint8_t {
    None,       // nothing laid down yet
    Building,   // sections going on
    Cold,       // whole, its reactor never started
    WarmingUp,  // the reactor is warming up: the siege
    Ready,      // it flies
    Jumped,     // gone to another star
};
COLONY_API const char* starshipStageName(StarshipStage stage);

// A part of the ship that stands or doesn't (StarshipRules `sections`).
struct StarshipSection {
    std::string name;                // the recipe's `starshipSection` and the model's `section`
    std::string label;
    int units = 1;                   // times its recipe is done
    std::vector<size_t> needs;       // sections that must be whole first
    float attack = 0.0f;             // the raid it draws when whole, as a share of the colony's raid points
};

// The numbers (StarshipRules in data/defs/Rules; the warm-up and its waves are RimWorld's, from ShipRules).
struct StarshipRules {
    std::string craft;               // the Things def with the `aircraft` block
    std::string battery;             // the Ships def with its guns
    std::vector<StarshipSection> sections;
    int dockLong = 72;               // metres of landing pad it needs, joined slabs
    int dockShort = 30;
    double warmUpDays = 15.0;
    double waveFirstHours = 6.0;
    double waveIntervalHours = 36.0;
    float waveFactor = 1.0f;
    std::vector<std::string> waveFactions;
    double lastSiegeHours = 12.0;    // this long before the reactor is up, one last big raid
    float lastSiegeFactor = 2.0f;
    float fuelMax = 3000.0f;         // chemfuel
    float fuelPerSecond = 1.0f;      // in the air, per real second at 1x
    float fuelPerTile = 5.0f;        // crossing the world
    float fuelOrbit = 900.0f;        // up to orbit
    float fuelLanding = 200.0f;      // down again
    float fuelTakeOff = 50.0f;       // it stays on the ground with less
    float grounded = 0.25f;          // with a smaller share of its hull left it can't take off
    float limp = 0.1f;               // in the air it sets down by itself with less
    float patchPerHour = 0.02f;      // its crew patches the hull up to `grounded` wherever it stands
    float gunRange = 220.0f;
    float blindRange = 0.5f;         // share of it with every mast shot off
    float refitHours = 12.0f;        // its crew puts a lost engine back on, away from the dock too
    float refitHealth = 0.25f;       // ... as good as this
    static StarshipRules read(const DefDatabase& defs);
};

// Everything the ship keeps between steps; saved as a whole (section "starship").
struct StarshipState {
    StarshipStage stage = StarshipStage::None;
    float dockX = 0.0f;              // the middle of the dock it is built on (metres)
    float dockY = 0.0f;
    float dockYaw = 0.0f;            // which way its nose points (radians)
    std::vector<int> done;           // units done of each section
    int64_t startedAt = 0;           // the reactor
    int64_t nextWave = 0;
    int waves = 0;
    bool lastSiege = false;          // sent
    float fuel = 0.0f;
    uint32_t craft = 0;              // its id in the AircraftSystem of the map it is on (0: between maps, or in orbit)
    int craftMap = -1;               // that map's tile (-1: the colony's)
    uint8_t craftPhase = 0;          // its AircraftPhase a step ago
    bool orbit = false;
    bool holdFire = false;
    int escaped = 0;
    int64_t jumpedAt = 0;
    std::vector<ShipGunState> guns;
    std::vector<double> parts;       // health of what can be shot off, in the battery's order (only in a save)
    float refit = 0.0f;              // game seconds its crew has worked at putting a lost engine back on
};

class COLONY_API StarshipSystem {
public:
    StarshipSystem(Things& things, RaidSystem& raids, StarPortSystem& ports, AircraftSystem& aircraft, const DefDatabase& defs, const GameTime& time);

    const StarshipRules& rules() const { return rules_; }
    const StarshipState& state() const { return state_; }
    StarshipState& state() { return state_; }
    void setEventLog(std::vector<Event>* events) { events_ = events; }
    const ShipBattery& battery() const { return battery_; }
    ShipBattery& battery() { return battery_; }
    // Whether a gun answers to the pilot when somebody flies it (the others always choose their own targets).
    bool pilotGun(size_t gun) const { return gun < pilotGuns_.size() && pilotGuns_[gun]; }
    // A pilot's gun that looks after itself while the pilot isn't shooting (the chin gun: only it can fire straight down).
    bool guardGun(size_t gun) const { return gun < guardGuns_.size() && guardGuns_[gun]; }
    DefId gunItem(size_t gun) const { return gunItems_[gun]; }  // the RimWorld gun it shoots like
    DefId craftDef() const { return craftDef_; }

    // ---- The dock (BillSystem's gate and finisher) ----
    static bool isShipWork(const Recipe& recipe);
    bool canWork(Entity bench, const Recipe& recipe, std::string* why = nullptr) const;
    bool finish(Entity bench, const Recipe& recipe, std::string& error);
    int sectionIndex(const std::string& name) const;  // -1: none
    bool whole(size_t section) const;
    // Whether the ship under construction takes up this place (metres), so no machine lands there.
    bool holdsDock(float x, float y) const;

    // ---- The reactor ----
    bool startReactor(std::string& error);
    bool finishWarmUp(std::string& error);  // dev
    int64_t warmUpLeft() const;

    // Why it can't take off now, in plain words; empty when it can.
    std::string groundedWhy(float hullShare) const;

    // ---- What was shot off (ShipBattery's parts) ----
    bool isEngine(size_t part) const;
    int lostEngines() const;
    float sight() const;                 // how far its own guns look for targets, metres
    void partLost(size_t part);          // tells the player; with an engine goes the gun that stands on it
    bool partsWhole() const;
    void refitStep(float gameSeconds);   // while it stands: engines first

    bool useFuel(float amount);  // false, and nothing used, when there is less
    void announce(const char* what, float amount = 0.0f) const;

    void step();  // once a game second: the warm-up and its waves
    StarshipState saved() const;
    bool restore(StarshipState state, std::string& error);
    void hashState(StateHasher& h) const;

private:
    bool sendRaid(float factor);

    Things& things_;
    RaidSystem& raids_;
    StarPortSystem& ports_;
    AircraftSystem& aircraft_;
    const DefDatabase& defs_;
    const GameTime& time_;
    StarshipRules rules_;
    StarshipState state_;
    ShipBattery battery_;
    std::vector<bool> pilotGuns_;
    std::vector<bool> guardGuns_;
    std::vector<DefId> gunItems_;
    DefId craftDef_;
    std::vector<Event>* events_ = nullptr;
};

}  // namespace colony
