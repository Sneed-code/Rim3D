#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Grid.h"

#include <functional>
#include <string>

namespace colony {

class Map;
class Plants;
class Rooms;
class Things;

// Upper floors (task M1, docs/design/levels.md): the floor of a cell on level 1 or above, which
// pawns walk and build on and which is the roof of the cell below. It needs holding up like a
// roof: a wall or column (or rock, under level 1) within the roof support radius on the level
// below, and no mountain roof under it. It can only be taken up when nothing stands on it.
//
// Laying one is the PlaceUpperFloorCommand for now (instant, like floors); the work to build one
// comes with stairs (M2), and floors that fall when their walls go with M3.
class COLONY_API UpperFloors {
public:
    UpperFloors(Map& map, Rooms& rooms, Things& things, Plants* plants = nullptr);

    Rooms& rooms() const { return rooms_; }
    // Why an upper floor can't be laid on the cell, or empty if it can (or is there already).
    std::string whyNotLay(CellPos c) const;
    // Why an upper floor can't even be planned on the cell (off the map, the ground level, the mountain), or empty.
    // A plan may go where nothing holds it up yet (sneed 2026-12-05: floors planned before the walls); builders leave
    // it until a wall or column is in reach (supported).
    std::string whyNotPlan(CellPos c) const;
    // A wall, column or rock within the roof support radius on the level below holds the cell up.
    bool supported(CellPos c) const;
    // Held up once the walls planned with it are built: a finished holder, or one `plannedHolderAt` says is planned, in
    // reach on the level below (sneed 2026-12-07: "it won't let you build without support").
    bool supportedOrPlanned(CellPos c, const std::function<DefId(CellPos)>& plannedHolderAt) const;
    // The reason given when nothing holds a ceiling up.
    std::string supportText() const;
    // Why the upper floor on the cell can't be taken up, or empty if it can (or there is none).
    std::string whyNotRemove(CellPos c) const;
    // Lays or takes up the floor of one cell. False, with the reason in `why`, if it can't be.
    bool lay(CellPos c, std::string* why = nullptr);
    bool remove(CellPos c, std::string* why = nullptr);
    // The "Remove ceiling" tool (sneed 2026-12-10). A mark is kept on the ground cell of the column (designations are
    // ground only) and takes the top ceiling there: its level, or 0 if none can be taken up.
    int ceilingToRemove(int x, int y) const;
    // Why the tool can't mark the ceiling cell `c`, or empty. A ceiling still only planned is fine (`plannedCeiling`):
    // the tool cancels that plan.
    std::string whyNotMarkRemove(CellPos c, bool plannedCeiling) const;

private:
    Map& map_;
    Rooms& rooms_;
    Things& things_;
    Plants* plants_;  // cleared from under a new floor; may be null
};

}  // namespace colony
