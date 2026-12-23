#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

namespace colony {

// A means of getting where no path leads: between the ground and the floating tops (docs/design/sky-rocks.md "Ways up and
// home"). One's own wings, a glider down, a free craft. The job system holds them in the order they are tried
// (JobSystem::addWay); a pawn is only offered work one of its means reaches, so for whoever has none nothing ever fails.
//
// Nobody jumps to get home: only these leave an edge.
class COLONY_API WayOver {
public:
    virtual ~WayOver() = default;

    // Whether the pawn has this means now. Asked for every pawn each step on maps with floating tops: keep it cheap.
    virtual bool has(Entity pawn) = 0;
    // Whether it would take the pawn from `from` to `to`, one of them on a top. Asked for every piece of work looked at.
    // Regions has seen to it that no path leads there and that neither end is a shut-in corner.
    virtual bool reaches(Entity pawn, CellPos from, CellPos to) = 0;
    // Sets out for `to`. `walk` is where it has to walk to first (under the open sky, to the craft, to the brink), or its own
    // cell when it can start from there: then the job system calls `travel` each step. False: not possible now after all.
    virtual bool setOut(Entity pawn, CellPos to, CellPos& walk) = 0;
    // Each step on the way. False once it is down again, wherever that is (the job goes on from there on foot, or sets out
    // again), or when it gave up.
    virtual bool travel(Entity pawn) = 0;
    // It is off the ground by this means: the job system starts nothing new for it.
    virtual bool busy(Entity pawn) const = 0;
    // Called each step instead while it is busy and its job has ended or changed: down where it can.
    virtual void comeDown(Entity pawn) = 0;
};

}  // namespace colony
