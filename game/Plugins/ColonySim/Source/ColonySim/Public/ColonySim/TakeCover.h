#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class CombatSystem;
class DefDatabase;
class HealthSystem;
class Map;
class StateHasher;
class Things;

// Taking cover (sneed 2026-11-29, docs/design/take-cover.md): press the cover key next to a wall, sandbags or anything
// that hides a body and the pawn puts its back to it, standing behind tall cover and crouched behind low cover. Walking
// then slides it along the cover and stops at the ends. At an end, aiming steps it out round the side and back in when
// the aim is let go. No shooting over the top for now (sneed). Pushing away from it for leaveSeconds, rolling or the key
// again leaves it. Bullets need nothing new: the body really is behind the cover, and really out of it while it leans.

// The numbers (Rules/CoverRules). RimWorld has no cover stance: all ours.
struct CoverRules {
    bool enabled = true;
    float reachM = 1.4f;        // cover at most this far from the body's middle can be taken
    int lowMinDm = 6;           // an obstacle at least this tall (decimetres, Cover.h heights) hides a crouched body
    float wallGapM = 0.34f;     // the body's middle off the cover's face while in it
    float enterSeconds = 0.35f;  // the step back into it
    float moveSpeed = 2.0f;     // most metres per real second along it
    float edgeM = 0.3f;         // this close to an end counts as at the end (it can lean out there)
    float endM = 0.08f;         // how far short of the end the body's middle stops
    float peekM = 0.75f;        // how far out round the side the body leans to aim
    float peekOutM = 0.12f;     // and this far out from the face
    float peekSeconds = 0.22f;
    float leaveSeconds = 2.0f;  // sneed: hold a way out of it for 2 s to break cover
};

COLONY_API CoverRules coverRulesFrom(const DefDatabase& defs);

// A pawn in cover. (nx, ny) is the way it faces out of the cover (a compass way: the cover is behind it); its right is
// (-ny, nx). `line` is the face's coordinate on the axis of (nx, ny) (x when nx is not 0, else y).
struct InCover {
    int nx = 0;
    int ny = 1;
    int level = 0;
    bool low = false;
    float line = 0.0f;
    Stance before = Stance::Standing;        // the stance it had before (it goes back to it on leaving)
    int enterLeft = 0;        // steps of the step into cover still to go
    float fromX = 0.0f;       // where that step started
    float fromY = 0.0f;
    float homeX = 0.0f;       // where it stands in cover (it leans out from here and comes back)
    float homeY = 0.0f;
    int8_t peek = 0;          // leaning out to its left (-1) or right (1); 0 tucked in
    int peekSteps = 0;        // how far out, 0 to the rules' peekSeconds in steps
    bool aiming = false;      // the aim key held
    int awaySteps = 0;        // steps it has pushed away from the cover in a row
    float slide = 0.0f;       // metres it moved along the cover last step (positive: to its right)
    bool slid = false;        // a move came this step
};

// What Unreal draws (ThingView::cover).
struct CoverView {
    bool on = false;
    bool low = false;
    float nx = 0.0f;      // the way out of the cover
    float ny = 0.0f;
    int8_t edge = 0;      // at its left (-1) or right (1) end, else 0
    int8_t peek = 0;      // leaning out that way
    float peekShare = 0.0f;  // 0 tucked in to 1 all the way out
    float entering = 0.0f;   // 0 to 1 while stepping into it (1 done)
    float slide = 0.0f;      // metres per real second along it this step (positive to its right)
};

class COLONY_API CoverTaker {
public:
    CoverTaker(Map& map, Things& things, HealthSystem& health, CombatSystem& combat);
    void setRules(const CoverRules& rules) { rules_ = rules; }
    const CoverRules& rules() const { return rules_; }

    // Takes the nearest cover in reach (preferring the way it faces). False with `error` if there is none or it can't.
    bool take(Entity pawn, std::string& error);
    // Leaves cover (the key again, a roll, a jump, a move it was made to do). Nothing if not in cover.
    void leave(Entity pawn);
    bool inCover(Entity pawn) const;
    // The aim key held (true) or let go (false): at an end, leans out round the side, back in when let go.
    bool aim(Entity pawn, bool aiming, std::string& error);
    // The player's direct move by (dx, dy) metres while in cover: slides along it (stopping at the ends), or counts the
    // push away from it (leaveSeconds of it leaves). True if cover took the move; false (and not in cover any more) if
    // the push broke it and the usual move goes ahead.
    bool move(Entity pawn, float dx, float dy);
    // Steps into cover, leans out and back, leaves cover that is gone, a pawn knocked down, downed or stunned.
    void step();
    // What Unreal draws for a pawn in cover (on false if none).
    CoverView view(Entity pawn) const;
    // Drawn only (nothing changes): a pawn not in cover but standing beside cover on the side of (tx, ty) (its fight
    // target's way), as if it had taken it. on false if there is none.
    CoverView viewToward(Entity pawn, float tx, float ty) const;

    // The cover cell's kind behind a place: 0 none, 1 low, 2 tall.
    int coverClass(CellPos c) const;

    void hash(StateHasher& h) const;
    uint64_t taken() const { return taken_; }
    uint64_t peeks() const { return peeks_; }

private:
    // Along its right, from the cover cell behind (x, y): where the cover of the same kind starts and ends (metres on
    // the right's axis).
    bool extent(const InCover& c, float x, float y, float& lo, float& hi) const;
    int8_t edgeOf(const InCover& c, float x, float y) const;

    Map& map_;
    Things& things_;
    HealthSystem& health_;
    CombatSystem& combat_;
    CoverRules rules_;
    std::vector<Entity> order_;
    uint64_t taken_ = 0;
    uint64_t peeks_ = 0;
};

}  // namespace colony
