#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"

#include <algorithm>
#include <cstdint>

namespace colony {

class DefDatabase;
class Map;
enum class Passage : uint8_t;
struct Footprint;

// How doors work, from the DoorRules def (with these values when the def is missing). Opening and
// closing are part of walking, so they run at RimWorld's walking speed: a RimWorld tick is 1/60 of
// a real second, a sim step 1/30, so a tick is half a step. See docs/design/rooms.md.
struct COLONY_API DoorNumbers {
    int openSteps = 23;        // a pawn waits this long at a closed door: 45 ticks
    int closeDelaySteps = 55;  // the door stays open this long after the last pawn needed it: 110 ticks
    float pathCost = 3.5f;     // metres of walking a path counts a door as: 45 ticks of walking at 4.6 m/s
    // Ours (sneed 2026-12-06): a door swings shut over `closeSteps`, a powered autodoor slides shut slowly over
    // `autoCloseSteps`, and anyone who needs it meanwhile opens it again from where it is. A powered autodoor also starts
    // to open for a friendly pawn walking towards it while it is still `autoOpenReach` metres off along its path.
    int closeSteps = 23;
    int autoCloseSteps = 60;
    float autoOpenReach = 4.0f;

    static DoorNumbers read(const DefDatabase& defs);
};

// What the player told a door to do (sneed 2026-12-25, docs/design/doors.md). Auto: it opens for whoever comes and shuts a
// while after the last one is through. StayOpen: it opens and stays so. StayShut: it shuts once nobody and nothing is in
// it, and is then as good as a wall (Passage::Blocked) until told otherwise.
enum class DoorOrder : uint8_t { Auto, StayOpen, StayShut };

// How a door moves (the def's `door` block, and whether it has the power it needs).
struct DoorDrive {
    float speed = 1.0f;     // times a plain door's opening speed (`openSpeedFactor`)
    bool motor = false;     // opens ahead for a friend coming towards it and shuts slowly (a powered autodoor, `motor`)
    int holdSteps = 0;      // how long it stays open after the last one; 0: DoorNumbers::closeDelaySteps
};

// Something that is not a pawn but goes through doors: one round part of a vehicle (Aircraft.h).
struct DoorCraft {
    float x = 0.0f;
    float y = 0.0f;
    float radius = 0.5f;
    float vx = 0.0f;        // metres a second
    float vy = 0.0f;
    bool friendly = true;   // a motor door opens ahead for it
};

// ONE DOOR OF SEVERAL CELLS (sneed 2026-12-25: "not in segmented teeth"): doors of one def that stand side by side in a
// row are one door. They open, wait, shut and take orders together: every Door in the row always has the same state. The
// movement system finds the rows (MovementSystem::doorRow).
//
// On every door building. A pawn can't walk into a closed door's cell: it stops at the edge and
// the door starts to open; once open, any pawn passes. The door closes `closeDelaySteps` after the
// last step a pawn was in it or waiting at it. The movement system drives it (MovementSystem.h).
struct Door {
    // How far open, in kUnits per step a plain door spends opening (up to openSteps * kUnits): it rises while a pawn
    // needs the door and falls again once the door is closing. Only `open` (all the way) lets pawns through.
    static constexpr int kUnits = 16;
    uint16_t progress = 0;
    uint16_t hold = 0;      // steps left before an open door starts to close
    bool open = false;
    DoorOrder order = DoorOrder::Auto;

    // 0 closed to 1 open, for the door's animation.
    float openFraction(const DoorNumbers& n) const {
        if (open) {
            return 1.0f;
        }
        return n.openSteps > 0 ? std::min(1.0f, static_cast<float>(progress) / static_cast<float>(n.openSteps * kUnits)) : 0.0f;
    }
};

// An open door stops blocking sight and cover, a closed one blocks them again, as its def's
// `fillPercent` says (docs/design/cover.md).
COLONY_API void setDoorSight(Map& map, const Footprint& footprint, bool open);
// Passage::Door as ever, or Passage::Blocked for one the player ordered shut (paths, rooms and regions follow).
COLONY_API void setDoorPassage(Map& map, Entity door, const Footprint& footprint, Passage passage);

}  // namespace colony
