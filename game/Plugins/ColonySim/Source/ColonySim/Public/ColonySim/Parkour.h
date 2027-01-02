#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <entt/entity/fwd.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;
class FallRule;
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
    // Hand over hand starts above a standing reach (the hands' height reaching up from the feet), and climbs in whole
    // cycles of the hand-over-hand clip where it can (sneed 2026-12-09: a one-storey wall was a stretched ledge clip).
    float standReachM = 2.0f;
    float climbCycleM = 1.2f;
    float catchSeconds = 0.75f;
    float standCatchSeconds = 1.0f;
    float climbSpeed = 0.75f;
    float topSeconds = 1.6f;
    float faceGapM = 0.3f;      // the body's middle off the face while it climbs
    float hangM = 1.9f;          // the feet hang this far under the edge with the hands on it
    float climbStaminaPerM = 15.0f;  // sneed: climbing drains it fast
    float pushAlign = 0.7f;      // a push within about 45 degrees of straight at the face starts a climb
    float pushMinSpeed = 0.5f;   // metres per real second the player must push at
    // Falls: under rollFromM a light landing, up to hardFromM a forward roll (still moving) or a crouched landing
    // (dropped standing), above it a hard landing (sneed 2026-12-09: "if its high landing you land flat taking damage ...
    // laying down taking damage then get up slowly"): knocked flat for hardLandDownSeconds, blunt damage of
    // hardLandDamage plus hardLandDamagePerM a metre over hardFromM on the legs and the torso, then the slow get-up.
    // Medium falls still roll, no damage.
    float gravity = 9.81f;
    float rollFromM = 1.5f;
    float hardFromM = 7.0f;
    float rollSeconds = 0.95f;
    float rollDistanceM = 2.2f;
    float rollMinSpeed = 1.2f;   // metres per real second it must be moving to roll
    float crouchLandSeconds = 0.45f;
    float hardLandSeconds = 1.0f;
    float hardLandDamage = 6.0f;
    float hardLandDamagePerM = 3.0f;
    float hardLandDownSeconds = 2.0f;
    float dropMinCarryM = 0.45f;  // a drop clears the edge by at least this
    float dropMaxSpeed = 7.0f;    // its sideways speed, metres per real second
    float jumpStamina = 10.0f;    // sneed: jumping drains stamina
    // The charged jump (talents.md "High jump"): the usual jump's height, how much higher it may go by grabbing an edge it
    // nearly reaches, the furthest it looks for something to land on from standing, its top speed along the ground.
    float jumpHeightM = 0.45f;
    float leapGrabM = 1.0f;
    float leapStandReachM = 1.6f;
    float leapMaxSpeed = 9.0f;
    // The late jump (sneed 2026-12-31, "coyote time"): how long after running off an edge the jump key still jumps, and how
    // far above the feet a top may be that the jump over an edge still gets a foot onto.
    float coyoteSeconds = 0.1f;
    float edgeStepUpM = 0.3f;
    // Heights of the drawn things a climber stands on (the same numbers as Unreal's TerrainDraw): a wall and a room's
    // roof are a level high (Map::kLevelHeightM), rock blocks rockTopM.
    float rockTopM = 4.0f;
    // ---- More moves (sneed 2026-11-29, "ladders, wall runs, hangs, slides"; docs/design/parkour.md "More moves") ----
    // Wall run: sprinting (wallRunMinSpeed metres per real second or more) glancing at a tall face, wallRunMinCos to
    // wallRunMaxCos of the push along the face's way in (about 25 to 70 degrees off straight), runs along it rising
    // wallRunRiseM and kicks off wallRunKickM out, wallRunSeconds in all, at most wallRunLengthM along it. Times and
    // lengths fit Mixamo "Diagonal Wall Run".
    float wallRunMinSpeed = 5.4f;
    float wallRunMinCos = 0.42f;
    float wallRunMaxCos = 0.9f;
    float wallRunLengthM = 3.6f;
    float wallRunRiseM = 1.2f;
    float wallRunKickM = 0.9f;
    float wallRunSeconds = 1.2f;
    float wallRunStamina = 12.0f;
    // Running up a wall: sprinting straight at a face no higher than runUpMaxM runs up it and pulls over in
    // runUpSeconds instead of a catch and hand over hand (Mixamo "Wall Run", up a wall onto a platform).
    float runUpMaxM = 3.4f;
    float runUpSeconds = 1.5f;
    // Slide: sprinting (slideMinSpeed or more) and crouching slides slideDistanceM along the way in slideSeconds,
    // stopping short at anything solid (a wall, a trunk, a body) with a stumble instead of going through it.
    float slideMinSpeed = 5.0f;
    float slideDistanceM = 3.4f;
    float slideSeconds = 1.1f;
    float slideStamina = 6.0f;
    // Skid: a pawn running at skidMinSpeed or more whose way turns back (the cosine between old and new way under
    // skidCos) skids skidDistanceM on along the old way in skidSeconds before it turns (Mixamo "Change Direction").
    float skidMinSpeed = 5.4f;
    float skidCos = -0.5f;
    float skidDistanceM = 1.3f;
    float skidSeconds = 0.6f;
    float skidRunSeconds = 0.4f;   // the sprint before it at least this long (a jitter back and forth never skids)
    // Hanging from an edge: walking (under climbDownMaxSpeed) off an edge more than climbMinM high lowers the player
    // into a hang (hangDownSeconds); from it, sideways shimmies at shimmySpeed, toward the face pulls up (hangUpSeconds),
    // away climbs down the face at downClimbSpeed (or lets go where nothing is under the edge), jump lets go. Hanging
    // costs hangStaminaPerSecond; out of it, the hands let go.
    float climbDownMaxSpeed = 2.6f;
    float hangDownSeconds = 1.1f;
    float hangUpSeconds = 1.3f;
    float shimmySpeed = 0.7f;
    float downClimbSpeed = 0.9f;
    float hangStaminaPerSecond = 3.0f;
};

COLONY_API ParkourRules parkourRulesFrom(const DefDatabase& defs);

// What a traverse is.
// WallRun, Slide, Skid, HangDown, HangUp and DownFace came with "More moves" (parkour.md); saves keep the numbers.
// Jet came with the jump pack (aircraft.md "Jump pack"), after DownFace so saves keep the numbers.
enum class TraverseKind : uint8_t { None, Vault, Mantle, Climb, Drop, Land, WallRun, Slide, Skid, HangDown, HangUp, DownFace, Jet, Leap };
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
//  - WallRun: along a face from (x0, y0) to (x1, y1), rising `topZ` over z0 and back down, the face on `side`
//    (1 its right, -1 its left).
//  - Slide and Skid: (x0, y0) to (x1, y1) slowing down; `bumped` when it stopped short at something solid.
//  - HangDown: standing at an edge to hanging under it (then a Hang); HangUp: hanging to standing on the top;
//    DownFace: hanging to the ground under it, hand over hand down the face. (fx, fy) faces the face.
//  - Climb `runUp`: run up the face and over in one (sprinting, a face no higher than runUpMaxM).
//  - Jet: a jump pack's leap: `catchSteps` standing while it spools up, then from (x0, y0, z0) to (x1, y1, z1) along an
//    arc `topZ` metres over the straight line at its middle (it clears what is under it), then a crouched landing.
//  - Leap: a charged jump (the high jump talent): a thrown body's arc from (x0, y0, z0) to (x1, y1, z1), `topZ` as for
//    Jet, its highest point `edgeFar`; it runs on when it lands, or lands hard from too high.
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
    // More moves (version 2 of the save section).
    int side = 0;              // WallRun: the face on the runner's right (1) or left (-1)
    bool runUp = false;        // Climb: run straight up the face
    bool bumped = false;       // Slide, Skid: stopped short at something solid
    float fx = 0.0f;           // HangDown, HangUp, DownFace: the way to the face
    float fy = 0.0f;
    bool freeHang = false;     // HangDown, HangUp, DownFace: nothing under the edge to brace the feet on
};

// Hanging from an edge by the hands (the player's colonist; parkour.md "More moves"). The body is beside the face
// (Position, at the top's level), its feet `hangM` under the edge at `edgeZ`; (fx, fy) the way to the face.
// `shimmy` is the metres a step it moved along the edge last step (positive: to its right, (-fy, fx)).
struct Hang {
    float edgeZ = 0.0f;
    float fx = 0.0f;
    float fy = 0.0f;
    bool freeHang = false;
    float shimmy = 0.0f;
    int64_t started = 0;
};

// What a sprinter was doing last step, so a sudden turn back can skid (parkour.md "More moves").
struct RunMemory {
    float vx = 0.0f;
    float vy = 0.0f;
    int steps = 1;  // steps in a row at a sprint (a skid needs a real run, skidRunSeconds of it)
    int slow = 0;   // short steps since (a step or two of a slow frame's catch-up doesn't end the run)
};

// The player's jump on the spot or in a run: the body goes up in the picture alone, but the sim keeps when, so that one still in
// the air as the run crosses an edge carries over it (ParkourSystem::edgeLeap). `up`: metres it rises.
struct Hop {
    int64_t at = 0;
    float up = 0.45f;
};

// A jump pack's numbers (its def's `jumpPack` block): the furthest it goes, the spool-up, the flight speed, how much
// higher than the start it can land or clear, the lowest arc, the room it keeps over what it flies over.
struct JetJumpSpec {
    float range = 23.9f;
    float warmupSeconds = 0.5f;
    float speed = 14.0f;
    float maxRise = 7.0f;
    float minArc = 2.0f;
    float clearance = 0.5f;
    float arcPerMetre = 0.0f;  // a long leap arcs higher: at least this many metres up per metre across (to maxRise)
    float maxSeconds = 1.0e9f;  // the furthest flight the fuel allows (fuel is air time, sneed 2026-12-07)
};

// A jump pack's fuel, on the worn pack (item) itself; none yet means a full tank.
struct JumpPackFuel {
    float fuel = 0.0f;
};

// Where a traverse puts the body `done` steps in: metres on the map and the feet's height.
COLONY_API void traversePoint(const Traverse& t, int done, float& x, float& y, float& z);

// Whether a level link's building is a ladder (its def's building.climb.ladder), not stairs: Unreal draws a ladder
// climb hand over hand (parkour.md "More moves").
COLONY_API bool parkourLadder(const Things& things, Entity building);
// Carrying someone on the back or hauling a thing in the arms (sneed 2026-12-09: "you can't [climb] hauling / carrying
// someone"): no climbing a wall, a ladder or a face while so (stairs and low mantles stay).
COLONY_API bool parkourHandsFull(const entt::registry& reg, Entity pawn);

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
    // `up` metres high (0: jumpHeightM). In the first coyoteSeconds of a fall off an edge it was running over it still jumps, from
    // where it is in the air (parkour.md "The late jump").
    bool jump(Entity pawn, std::string& error, float up = 0.0f);
    bool lateJump() const { return lateJump_; }  // the player's setting (SetCombatOptionsCommand)
    void setLateJump(bool on) { lateJump_ = on; }
    // Whether the jump key would still jump although it falls already.
    bool canLateJump(Entity pawn) const;
    // The jump key facing a wall, a rock face or a roof's edge (sneed 2026-12-07: "T into a wall should climb it"): the
    // face within reach the way (fx, fy) looks (snapped to the nearest side) is climbed or mantled from standing. With
    // `apply` false it only says whether it would (Unreal asks before it plays a jump).
    bool climbAhead(Entity pawn, float fx, float fy, bool apply);
    bool canClimbAhead(Entity pawn, float fx, float fy) const {
        return const_cast<ParkourSystem*>(this)->climbAhead(pawn, fx, fy, false);  // changes nothing without `apply`
    }
    // A jump pack's leap at (tx, ty) (aircraft.md "Jump pack"): as near the point as it can land, at most the pack's
    // range, clearing walls and roofs on the way. False with `error` if it can't (busy, downed, nowhere to land).
    bool jetJump(Entity pawn, float tx, float ty, const JetJumpSpec& spec, int64_t now, std::string& error);
    // The charged jump: `height` metres up, along (dx, dy) at `speed` metres a real second (nought: up on the spot, or
    // onto a top just ahead). It clears and lands on what the arc passes over, with the edge grabbed up to leapGrabM higher, keeps
    // its head under a ceiling and stops short of what it can't pass. Costs the jump's stamina. False with `error` as `jump`.
    bool leap(Entity pawn, float height, float dx, float dy, float speed, int64_t now, std::string& error);
    // The height from which this pawn lands hard.
    float hardFrom(Entity pawn) const;
    // Slide (crouch while sprinting): any pawn moving at slideMinSpeed or more. False with `error` if it can't.
    bool slide(Entity pawn, std::string& error);
    // True while it hangs from an edge (a Hang, or getting into or out of one).
    bool hanging(Entity pawn) const;
    // The player's direct move by (dx, dy) metres while hanging (a Hang): shimmies, pulls up, climbs down or lets go.
    // False if it isn't hanging.
    bool hangMove(Entity pawn, float dx, float dy);

    // ---- Every pawn -----------------------------------------------------------------------------

    // Starts vaults for walkers about to cross something low, moves everyone through their traverses, drains
    // the stamina of wall climbers on links (MovementSystem) and drops those who run out. After movement each step.
    void step(int64_t now);
    // The step it is, for what is asked before step() has its turn: a loaded game has had no last step to know it from.
    void setNow(int64_t now) { now_ = now; }
    // True while the pawn is in a move that rules out attacks, rolls and other moves.
    bool busy(Entity pawn) const;
    // Lets go of a perch (the player let the colonist go): drops it to the surface below if it stands on a top.
    void release(Entity pawn);
    // A body come to rest at height z in a cell of rock or wall (thrown there, or fallen out of the air) lies on its top.
    void settleOnTop(Entity body, float z);
    // Somebody with nothing to do on an upper floor no stairs lead down from (docs/design/levels.md): walks to the nearest
    // edge of the floor and lets itself down there. `cutOff` says who (Sim); it is asked once a minute.
    void setCutOff(std::function<bool(Entity)> cutOff) { cutOff_ = std::move(cutOff); }
    void comeDown(Entity pawn);

    void hash(StateHasher& h) const;

    // Counters for tests and the smoke test.
    uint64_t vaults() const { return vaults_; }
    uint64_t climbs() const { return climbs_; }
    uint64_t drops() const { return drops_; }
    uint64_t hardLandings() const { return hardLandings_; }
    // Comes down on (x, y, z) out of the air, moving (vx, vy) metres a second: a roll on, or a crouch (Glide.h).
    void alight(Entity pawn, float x, float y, float z, int level, bool floor, float vx, float vy, LandingKind kind, int64_t now);
    // A fall that ends in a hard landing (the Sim hurts the body and knocks it flat): the pawn, how far it fell (m), and
    // the way it was going (a unit vector, or nought).
    // Who falls how hard (Falls.h). Unset: hardFromM for everybody, and water is no softer.
    void setFalls(const FallRule* falls) { falls_ = falls; }
    // Sends a body tumbling with this level speed, metres a second (Thrown.h). Unset: nobody steps off a floating rock.
    void setTumble(std::function<bool(Entity, float, float)> fn) { tumble_ = std::move(fn); }
    void setHardLanding(std::function<void(Entity, float, float, float)> fn) { hardLanding_ = std::move(fn); }
    uint64_t rolls() const { return rolls_; }
    uint64_t leaps() const { return leaps_; }
    uint64_t fallsOff() const { return fallsOff_; }
    uint64_t wallRuns() const { return wallRuns_; }
    uint64_t slides() const { return slides_; }
    uint64_t skids() const { return skids_; }
    uint64_t hangs() const { return hangs_; }
    uint64_t jets() const { return jets_; }
    // Lets go from height z over (x, y): the fall a ledge drop starts (tests and scripted falls).
    bool dropFrom(Entity pawn, float x, float y, float z, float ux, float uy, int64_t now) {
        return startDrop(pawn, x, y, z, 0, ux, uy, 0.0f, now, true);
    }
    // Runs off height z over (x, y) at mps metres a second the way (ux, uy) goes: the fall a run off a ledge starts, which
    // lands in a roll when it is fast and high enough (tests of every landing, docs/design/parkour.md).
    bool runOffFrom(Entity pawn, float x, float y, float z, float ux, float uy, float mps, int64_t now) {
        return startDrop(pawn, x, y, z, 0, ux, uy, mps / static_cast<float>(kStepsPerRealSecondAt1x), now, false);
    }

private:
    bool startVault(Entity pawn, const Position& pos, float ux, float uy, float speed, int64_t now, bool player);
    bool startClimb(Entity pawn, const Position& pos, float fromZ, float ux, float uy, float speed, const ParkourColumn& top,
                    float edge, int64_t now, bool apply = true);
    bool startDrop(Entity pawn, float x, float y, float z, int level, float ux, float uy, float speed, int64_t now,
                   bool letGo);
    void dropTo(Entity pawn, float x, float y, float z, float x1, float y1, float landZ, int landLevel, bool floor, float speed, int64_t now,
                bool letGo);
    bool stepOffRock(Entity pawn, const Position& pos, float z, float ux, float uy, float speed);
    void startLand(Entity pawn, Traverse& t, int64_t now);
    void advance(Entity pawn, Traverse& t, int64_t now);
    void finish(Entity pawn, const Traverse& t);
    // More moves (ParkourMoves.cpp).
    bool startWallRun(Entity pawn, const Position& pos, float ux, float uy, float speed, int nx, int ny, int64_t now);
    bool startSlide(Entity pawn, const Position& pos, float ux, float uy, float speed, TraverseKind kind, int64_t now);
    bool startHangDown(Entity pawn, const Position& pos, float fromZ, float ux, float uy, int64_t now);
    void hangStep(Entity pawn, Hang& hang, int64_t now);
    void letGoOfHang(Entity pawn, int64_t now);
    void watchSkids(int64_t now);
    // How far along (ux, uy) from (x, y) a body can go (at most `most` metres) before it meets something solid.
    float clearAhead(float x, float y, int level, float ux, float uy, float most, Entity self) const;
    // Distance along (ux, uy) from (x, y) to where the body's edge meets the next cell's boundary toward the face.
    float distanceToCell(float x, float y, float ux, float uy, int cx, int cy) const;

    Map& map_;
    Things& things_;
    MeleeSystem& melee_;
    HealthSystem& health_;
    ParkourRules rules_;
    const FallRule* falls_ = nullptr;
    std::function<bool(Entity, float, float)> tumble_;
    int64_t now_ = 0;
    std::vector<Entity> order_;
    bool lateJump_ = true;
    // Over an edge in a jump of its own: from (x, y, z), rising at `rise` metres a second, `mps` along (ux, uy), to wherever that
    // comes down. False if nowhere.
    bool edgeLeap(Entity pawn, float x, float y, float z, float ux, float uy, float mps, float rise, int64_t now);
    bool hopOver(Entity pawn, const Position& pos, float standZ, float ux, float uy, float speed);
    uint64_t vaults_ = 0;
    uint64_t climbs_ = 0;
    uint64_t drops_ = 0;
    uint64_t hardLandings_ = 0;
    uint64_t leaps_ = 0;
    std::function<void(Entity, float, float, float)> hardLanding_;
    std::function<bool(Entity)> cutOff_;
    uint64_t rolls_ = 0;
    uint64_t fallsOff_ = 0;
    uint64_t wallRuns_ = 0;
    uint64_t slides_ = 0;
    uint64_t skids_ = 0;
    uint64_t hangs_ = 0;
    uint64_t jets_ = 0;
};

}  // namespace colony
