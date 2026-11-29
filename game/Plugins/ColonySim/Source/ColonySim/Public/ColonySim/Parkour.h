#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <entt/entity/fwd.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;
class HealthSystem;
class Map;
class MeleeSystem;
class StateHasher;
class Things;
struct Mover;
struct Position;

// Parkour (sneed 2026-11-29, docs/design/parkour.md): running into a table, a bench, sandbags or anything low vaults
// over it in stride; running into a wall, a rock face or a roof's edge as high as a person or higher climbs it, and the
// climber stands on top (a wall's top, a roof, a rock top: "top surfaces", or an upper floor); walking off an edge drops,
// and a medium fall ends in a forward roll that keeps the run's momentum, with no damage. Climbing eats stamina fast (a
// full bar is about two storeys); out of it, the climber lets go and falls. Jumping and vaulting cost a little.
//
// The sim decides every move and its timing (a Traverse), and Unreal draws it with the Game Animation Sample's
// traversal clips, warped onto the real edge (docs/design/parkour.md "On screen"). Trees are never climbed.

// The numbers (Rules/ParkourRules). RimWorld has no parkour: all ours.
struct ParkourRules {
    bool enabled = true;
    // Vaulting: a building lower than this many decimetres and at least the first (its fillPercent height, Cover.h),
    // that isn't a seat or a bed (passability Standable) or a door; at most this deep along the way; started this far
    // short of it (from the body's middle); only walking or running at this speed or more (metres per real second).
    int vaultMinDm = 3;
    int vaultMaxDm = 14;
    float vaultMaxDepthM = 2.6f;
    float vaultReachM = 0.55f;
    float vaultLandM = 0.45f;  // where it lands past the far side
    float vaultMinSpeed = 0.8f;
    float vaultMinSeconds = 0.45f;
    float vaultStamina = 5.0f;
    // Heights: a step up of mantleMinM to climbMinM is a mantle (a hop up with the hands); climbMinM to climbMaxM a
    // climb; a step down of more than stepDownM is a drop.
    float mantleMinM = 0.6f;
    float climbMinM = 1.7f;
    float climbMaxM = 6.6f;  // sneed: at most two walls high, cliffs too
    float stepDownM = 0.6f;
    float mantleSeconds = 0.9f;
    // A climb: the run-up and the catch (the hands reach at most catchHeightM above the feet), hand over hand at
    // climbSpeed metres a second for the rest, then the pull over the top. A walk-up climb's catch takes standCatchSeconds.
    float catchHeightM = 3.2f;
    float catchSeconds = 0.75f;
    float standCatchSeconds = 1.0f;
    float climbSpeed = 1.1f;
    float topSeconds = 0.95f;
    float faceGapM = 0.3f;      // the body's middle off the face while it climbs
    float hangM = 1.9f;          // the feet hang this far under the edge with the hands on it
    float climbStaminaPerM = 15.0f;  // sneed: climbing drains it fast
    float pushAlign = 0.7f;      // a push within about 45 degrees of straight at the face starts a climb
    float pushMinSpeed = 0.5f;   // metres per real second the player must push at
    // Falls: under rollFromM a light landing, up to hardFromM a forward roll (still moving) or a crouched landing
    // (dropped standing), above it a hard landing; never any damage (sneed: medium falls roll, no fall damage).
    float gravity = 9.81f;
    float rollFromM = 1.5f;
    float hardFromM = 7.0f;
    float rollSeconds = 0.95f;
    float rollDistanceM = 2.2f;
    float rollMinSpeed = 1.2f;   // metres per real second it must be moving to roll
    float crouchLandSeconds = 0.45f;
    float hardLandSeconds = 1.0f;
    float dropMinCarryM = 0.45f;  // a drop clears the edge by at least this
    float dropMaxSpeed = 7.0f;    // its sideways speed, metres per real second
    float jumpStamina = 10.0f;    // sneed: jumping drains stamina
    // Heights of the drawn things a climber stands on (the same numbers as Unreal's TerrainDraw): a wall and a room's
    // roof are a level high (Map::kLevelHeightM), rock blocks rockTopM.
    float rockTopM = 4.0f;
};

COLONY_API ParkourRules parkourRulesFrom(const DefDatabase& defs);

// What a traverse is.
enum class TraverseKind : uint8_t { None, Vault, Mantle, Climb, Drop, Land };
// How a drop ends (Drop), or the landing under way (Land).
enum class LandingKind : uint8_t { Light, Roll, Crouch, Hard };

// A pawn in the middle of a parkour move. While it has one, nothing else moves it (walking, the player's moves) and it
// can't attack or roll. The sim moves it along simple lines (below); Unreal draws the clip warped onto the same points.
//  - Vault: (x0, y0) to (x1, y1) at the pawn's own pace, over the obstacle from `edge` to `edgeFar` metres along, its
//    top at `topZ`. Same level, on the ground the whole way.
//  - Mantle and Climb: to the face (`edge` along, less faceGapM) and up it, then over the edge onto the top at (x1, y1,
//    z1). The first `catchSteps` are the run-up and catch, the next `loopSteps` hand over hand, the rest the pull over.
//  - Drop: falling from (x0, y0, z0) to (x1, y1, z1), `landing` saying how it lands.
//  - Land: a roll from (x0, y0) to (x1, y1), or a crouched or hard landing standing still.
struct Traverse {
    TraverseKind kind = TraverseKind::None;
    LandingKind landing = LandingKind::Light;
    float x0 = 0.0f;
    float y0 = 0.0f;
    float z0 = 0.0f;
    float x1 = 0.0f;
    float y1 = 0.0f;
    float z1 = 0.0f;
    int level1 = 0;            // the level it ends on
    bool perchAtEnd = false;   // ends standing on a top surface (Perch), not a floor
    float edge = 0.0f;         // metres from (x0, y0) along the way to the obstacle or the face
    float edgeFar = 0.0f;      // Vault: to the obstacle's far side
    float topZ = 0.0f;         // Vault: the obstacle's top; Mantle and Climb: the edge it pulls itself over
    float speed = 0.0f;        // metres per step it came in at (the gait it is drawn with; a drop's and a roll's carry)
    int steps = 0;             // its length
    int done = 0;              // steps of it so far
    int catchSteps = 0;        // Mantle and Climb
    int loopSteps = 0;         // Climb
    float staminaPerStep = 0.0f;  // Climb: drawn while it rises
    int64_t started = 0;       // the step it began (Unreal tells two moves of the same kind apart by it)
    float hang = 0.0f;         // Climb: how far the feet hang under the hands
    float zNow = 0.0f;         // where its feet are now (heights in the middle of a move aren't the map's)
};

// Where a traverse puts the body `done` steps in: metres on the map and the feet's height.
COLONY_API void traversePoint(const Traverse& t, int done, float& x, float& y, float& z);

// A pawn standing on a top surface (a wall's top, a roof, a rock top) rather than a floor: its Position's level is the
// level it stands on and `z` the top's height. Only the player's colonist gets there (by climbing).
struct Perch {
    float z = 0.0f;
};

// What stands in a map column for someone at a level (ParkourSystem::column).
struct ParkourColumn {
    enum class Kind : uint8_t { Blocked, Surface, Vault, Drop } kind = Kind::Blocked;
    int level = 0;       // Surface: the level stood on
    float z = 0.0f;      // Surface: its height
    bool floor = false;  // Surface: a floor (walkable cell) rather than a top surface
};

class COLONY_API ParkourSystem {
public:
    ParkourSystem(Map& map, Things& things, MeleeSystem& melee, HealthSystem& health);
    void setRules(const ParkourRules& rules) { rules_ = rules; }
    const ParkourRules& rules() const { return rules_; }

    // ---- The map as a climber sees it -----------------------------------------------------------

    // The top surface of a column that is stood on at `level` (1 or up): over a full-height wall, door or column (a
    // level up), over a room's roof (a level up), over rock or the mountain's roof (rockTopM over the ground). NaN if
    // none (or the cell at `level` has a floor: that is walked on as usual). Trees are never tops.
    float topSurface(CellPos c) const;
    // Whether a cell holds something that stops a climber and has to be climbed (a full-height wall, door or column, rock).
    bool tallBlocker(CellPos c) const;
    // Whether a cell holds something low enough to vault (ParkourRules vaultMinDm to vaultMaxDm); its top height if so.
    bool vaultable(CellPos c, float& topZ) const;
    // What a climber standing at `level` (on a floor or a top) meets in column (x, y): the surface it can stand on there
    // (climbing up past tall blockers), something to vault, a drop (nothing at its level), or a block.
    ParkourColumn column(int x, int y, int level) const;
    // The highest surface at (x, y) not above `fromZ` + 0.2, for a fall from there. False if none (inside a wall).
    bool surfaceBelow(float x, float y, float fromZ, int& level, float& z, bool& floor) const;
    // The height a pawn's feet are at: its traverse's, its perch's, or the map's.
    float feetZ(Entity pawn) const;

    // ---- The player's colonist ------------------------------------------------------------------

    // The player's direct move by (dx, dy) metres this step. Takes it over and returns true when parkour moves the
    // pawn instead: on a top surface (walking along it, stepping off it, up onto a higher one), or walking off an upper
    // floor's edge or onto a top from a floor. False: the usual move applies.
    bool directMove(Entity pawn, float dx, float dy);
    // After the usual move: the player pushed (wantX, wantY) metres and got (gotX, gotY). A push into a face starts a
    // climb or a mantle, into a low block a vault. True if a move started.
    bool pushed(Entity pawn, float wantX, float wantY, float gotX, float gotY);
    // The player's jump (Space): costs jumpStamina. False if there is too little (souls on) or the pawn can't jump now.
    bool jump(Entity pawn, std::string& error);

    // ---- Every pawn -----------------------------------------------------------------------------

    // Starts vaults for walkers about to cross something low, moves everyone through their traverses, drains
    // the stamina of wall climbers on links (MovementSystem) and drops those who run out. After movement each step.
    void step(int64_t now);
    // True while the pawn is in a move that rules out attacks, rolls and other moves.
    bool busy(Entity pawn) const;
    // Lets go of a perch (the player let the colonist go): drops it to the surface below if it stands on a top.
    void release(Entity pawn);

    void hash(StateHasher& h) const;

    // Counters for tests and the smoke test.
    uint64_t vaults() const { return vaults_; }
    uint64_t climbs() const { return climbs_; }
    uint64_t drops() const { return drops_; }
    uint64_t rolls() const { return rolls_; }
    uint64_t fallsOff() const { return fallsOff_; }

private:
    bool startVault(Entity pawn, const Position& pos, float ux, float uy, float speed, int64_t now, bool player);
    bool startClimb(Entity pawn, const Position& pos, float fromZ, float ux, float uy, float speed, const ParkourColumn& top,
                    float edge, int64_t now);
    bool startDrop(Entity pawn, float x, float y, float z, int level, float ux, float uy, float speed, int64_t now,
                   bool letGo);
    void startLand(Entity pawn, Traverse& t, int64_t now);
    void advance(Entity pawn, Traverse& t, int64_t now);
    void finish(Entity pawn, const Traverse& t);
    // Distance along (ux, uy) from (x, y) to where the body's edge meets the next cell's boundary toward the face.
    float distanceToCell(float x, float y, float ux, float uy, int cx, int cy) const;

    Map& map_;
    Things& things_;
    MeleeSystem& melee_;
    HealthSystem& health_;
    ParkourRules rules_;
    int64_t now_ = 0;
    std::vector<Entity> order_;
    uint64_t vaults_ = 0;
    uint64_t climbs_ = 0;
    uint64_t drops_ = 0;
    uint64_t rolls_ = 0;
    uint64_t fallsOff_ = 0;
};

}  // namespace colony
