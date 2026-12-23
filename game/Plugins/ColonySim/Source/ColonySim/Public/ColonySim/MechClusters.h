#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class Rng;
class Sim;
class StateHasher;
enum class DisasterKind : uint8_t;
using FactionId = uint32_t;

// Remnant clusters (docs/design/mech-clusters.md; RimWorld's mech clusters): a fortress of the Remnant that falls out of
// the sky piece by piece, stands asleep, and does something to the whole map until it is torn down.
//
// Everything is made by rules. A Things def with a `warCluster` block is a building a cluster may bring (`cost` points,
// `weight`, `role`, where it stands); the Rules def ClusterRules says how the points are spent, how the rings are laid out and
// when a cluster wakes. Nothing here knows a building by its name.
//
// The same skyfall brings reinforcements a beacon calls and raids that drop on the colony (`dropMechs`).

// What a cluster building is for (`warCluster.role`). Causers stand in the middle, turrets on the rim.
enum class ClusterRole : uint8_t {
    None,
    Causer,     // does something to the whole map (`warCluster.condition`)
    Turret,     // a Remnant turret (`turret`), awake with the cluster
    Mortar,     // shells the colony on its own clock, asleep or not
    Shield,     // `energyShield`: ground (bullets) or sky (shells)
    Assembler,  // makes a machine a day while awake
    Capsule,    // lets its machines out when the cluster wakes
    Beacon,     // calls more down when the cluster wakes
    Proximity,  // wakes it when a person comes near
    Countdown,  // wakes it after some days
    Power,      // an unstable cell: goes up when it is hurt
    Node,       // a lamp
    Cover,      // low walls in front of the turrets
};

// Where things stand in a planned cluster, cells from its middle. `rides`: comes down with the piece before it.
struct ClusterItem {
    DefId def;
    DefId stuff;
    ClusterRole role = ClusterRole::None;  // None for a machine
    int x = 0;  // lowest corner of the footprint
    int y = 0;
    Rot4 rot = Rot4::North;
    bool rides = false;
};

struct ClusterPlan {
    std::vector<ClusterItem> items;  // in the order they land
    int radius = 0;                  // cells from the middle to the furthest edge
    float mechPoints = 0.0f;         // what was spent on machines and on buildings
    float buildingPoints = 0.0f;
};

// Lays a cluster out for `points`. Pure: the same rng gives the same cluster.
COLONY_API ClusterPlan planCluster(const DefDatabase& defs, float points, Rng& rng);

enum class ClusterPhase : uint8_t {
    Falling,  // its pieces are still coming down
    Asleep,
    Awake,    // its machines hold their ground round it and shoot whoever they see
    Assault,  // it has been hurt too badly: they go for the colony
    Beaten,   // everything that matters is wrecked
};
COLONY_API const char* clusterPhaseName(ClusterPhase phase);

// On every building and machine of a cluster. Saved and hashed.
struct ClusterPart {
    uint32_t cluster = 0;
    ClusterRole role = ClusterRole::None;
    bool asleep = true;
    CellPos home;        // where a machine stands guard
    int64_t dueAt = 0;   // the game second it does its next thing (a causer or mortar starting, an assembler's next machine...)
    int made = 0;        // machines an assembler made, 1 for a capsule or beacon that has done its work
    int lastHp = 0;      // to see that it was hurt
    bool on = false;     // a causer that is working
};

// A piece on its way down. `cluster` 0: a machine that attacks as soon as it stands.
struct SkyFall {
    uint32_t id = 0;
    uint32_t cluster = 0;
    DefId def;
    DefId stuff;
    ClusterRole role = ClusterRole::None;
    CellPos cell;       // lowest corner of the footprint, or a machine's cell
    Rot4 rot = Rot4::North;
    bool rides = false;
    int64_t startsAt = 0;  // step it comes into view
    int64_t landsAt = 0;   // step it strikes the ground
};

struct MechCluster {
    uint32_t id = 0;
    ClusterPhase phase = ClusterPhase::Falling;
    CellPos centre;
    int radius = 0;
    float points = 0.0f;
    int64_t bornAt = 0;    // game second
    int64_t wakesAt = 0;   // game second a timer wakes it (0: none)
    bool noticed = false;  // a proximity sensor has seen somebody: `wakesAt` is seconds away
    int landed = 0;        // buildings that matter (causers, turrets, mortars, assemblers) that landed
    std::string weather;   // the weather its controller holds
    bool female = false;   // the sex its droner and suppressor work on
    float killed = 0.0f;   // metres its defoliator has reached
};

struct ClusterState {
    uint64_t rngState = 0;
    uint64_t rngIncrement = 0;
    uint32_t nextId = 1;
    std::vector<MechCluster> clusters;
    std::vector<SkyFall> falls;  // by id

    // Remnant commanders (BossRules): how often each was called and how many have fallen, by def name.
    struct Boss {
        std::string def;
        int called = 0;
        int fallen = 0;
    };
    std::vector<Boss> bosses;

    bool empty() const { return clusters.empty() && falls.empty() && bosses.empty(); }
};

struct ClusterMech;  // MechClusters.cpp

class COLONY_API ClusterSystem {
public:
    explicit ClusterSystem(Sim& sim, uint64_t seed);

    // A cluster falls near the colony (`points` 0: what the colony is worth; never under the rules' minimum). `at` picks the
    // middle for tests and dev tools. False, with a reason, if nothing fits.
    bool drop(float points, std::string& error, const CellPos* at = nullptr);
    // Machines worth `points` fall in a ring round `centre` and attack as soon as they stand. Returns how many are coming.
    int dropMechs(float points, CellPos centre, float loM, float hiM, uint32_t cluster = 0);
    // A Remnant raid out of the sky, close to the colony.
    bool raidFromSky(float points, std::string& error);

    // A commander and its escort come down on the colony, a bigger wave each time (BossRules). `asked`: a binder calls it, so
    // the colony must have one, the commander before it must have fallen, and none may be about.
    bool callBoss(const std::string& def, bool asked, std::string& error);
    bool canCallBoss(const std::string& def, std::string& why) const;
    void bossFell(Entity pawn);
    // A Remnant machine with its weapon, on its feet and with nothing to do yet.
    Entity makeMachine(DefId def, CellPos cell, uint32_t cluster);

    // These clusters and these falls (by id) are off the books at once (dev tools; what stands on the map is the caller's).
    void forgetAll(const std::vector<uint32_t>& ids, const std::vector<uint32_t>& falls);

    // Wakes a cluster now. `why` ends the sentence "The remnant cluster is awake: ...".
    void wake(uint32_t id, const char* why);
    // The combat hurt hook, and the one for a building shot to pieces. What follows (waking, a capsule opening) comes with
    // the next step(), not in the middle of the shooting.
    void hurt(Entity victim);
    void wrecked(Entity building);
    // One game step.
    void step();

    const std::vector<MechCluster>& clusters() const { return state_.clusters; }
    const std::vector<SkyFall>& falls() const { return state_.falls; }
    const MechCluster* find(uint32_t id) const;
    // Danger ground: colonists doing their own work keep out of it.
    bool unsafe(CellPos cell) const;
    // One line about a cluster building or machine for its panel; empty for anything else.
    std::string statusOf(Entity e) const;

    // What the causers that are working do to the map (asked by weather, power, mood and the disasters).
    float skyFactor() const { return skyFactor_; }
    double temperatureOffset() const { return temperature_; }
    bool causes(DisasterKind kind) const;
    // The drone's strength (0 low to 3 extreme) on a colonist of this sex, -1 for none.
    int droneOn(bool female) const { return drone_[female ? 1 : 0]; }

    ClusterState state() const;
    void restore(const ClusterState& state);
    void hashState(StateHasher& h) const;
    void hashPart(Entity e, StateHasher& h) const;

private:
    struct Rules;

    Sim& sim_;
    ClusterState state_;
    // Worked out again every step from the parts, never saved.
    float skyFactor_ = 1.0f;
    double temperature_ = 0.0;
    bool blackout_ = false;
    bool toxic_ = false;
    int drone_[2] = {-1, -1};
    // Hurt or wrecked since the last step; always empty between steps, so never saved.
    struct Alarm {
        uint32_t cluster = 0;
        ClusterRole role = ClusterRole::None;  // of a wrecked building
        bool unspent = false;                  // it was a capsule or beacon that had not done its work
        CellPos cell;
    };
    std::vector<Alarm> alarms_;

    Rules rules() const;
    Rng takeRng();
    void giveRng(const Rng& rng);
    MechCluster* findMutable(uint32_t id);
    std::vector<Entity> parts(uint32_t id) const;
    bool fits(const ClusterPlan& plan, CellPos centre, bool strict) const;
    bool findPlace(const ClusterPlan& plan, Rng& rng, CellPos& out) const;
    void land(const SkyFall& fall, Rng& rng);
    Entity stand(const SkyFall& fall, CellPos cell);
    void rouse(MechCluster& cluster, Entity e, Rng& rng);
    void release(uint32_t cluster, ClusterRole role, CellPos at, Rng& rng);  // a capsule's machines, a beacon's call
    int dropForce(const std::vector<ClusterMech>& force, CellPos centre, float loM, float hiM, uint32_t cluster);
    void watch(MechCluster& cluster, Rng& rng);
    void work(MechCluster& cluster, Entity e, Rng& rng);
    void assault(MechCluster& cluster);
    void finish(MechCluster& cluster);
    void attack(Entity mech);
    void refreshConditions(bool effects);
    void letter(const std::string& text, CellPos cell, int kind) const;
    bool colonyMiddle(CellPos& out) const;
};

// A cluster machine or turret that is still asleep: nobody's enemy until it wakes.
COLONY_API bool clusterAsleep(const entt::registry& reg, Entity e);

}  // namespace colony
