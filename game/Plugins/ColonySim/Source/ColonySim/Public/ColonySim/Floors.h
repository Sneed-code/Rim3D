#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Grid.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class Map;
class StateHasher;

// The floors laid on the ground, a floating rock's top included (docs/design/room-stats.md): at most one per cell, a Terrain def
// from data/defs/Terrain/Floors.json (wood floor, stone tiles...). A floor sets the cell's beauty
// and cleanliness in place of the bare ground's, and is the reason dirt can be dropped: pawns pick
// dirt up on bare ground and drop it on floors.
//
// Floors are not things. Colonists lay them from floor plans (Construction::placeFloorPlan,
// docs/design/construction.md "Floors"); PlaceFloorCommand lays them at once (dev).
class COLONY_API Floors {
public:
    Floors(Map& map, const DefDatabase& defs);

    // The floor on a cell, or an invalid DefId.
    DefId at(CellPos c) const;
    // What the floor on a cell is made of (granite stone tiles, a fabric's carpet), or an invalid DefId for a floor of
    // no stuff or none (sneed 2026-12-07: floors drawn in their material, a new material replaces the old floor).
    DefId stuffAt(CellPos c) const;
    // Lays a floor (replacing any) made of `stuff` (invalid for none), or takes it off with an invalid DefId. False if
    // the cell is off the map or is water or rock, or `floor` is not a floor def.
    bool set(CellPos c, DefId floor, DefId stuff = DefId{});
    bool isFloorDef(DefId def) const;

    size_t count() const { return floors_.size(); }
    // Every floor as (Map::surfaceIndex, def), in cell order.
    const std::map<int, DefId>& all() const { return floors_; }
    // Goes up whenever a floor is laid or taken off.
    uint64_t changes() const { return changes_; }

    void hashState(StateHasher& h) const;
    // Replaces every floor (loading a save). False, leaving none, on a cell off the map or a def
    // that is not a floor.
    bool restore(const std::vector<std::pair<int, DefId>>& floors);
    // After restore: what each floor is made of (cell index, stuff), from saves that keep it. Cells with no floor are skipped.
    void restoreStuff(const std::vector<std::pair<int, DefId>>& stuff);
    // Every floor's stuff as (cell index, stuff), in cell order; floors of no stuff are left out.
    const std::map<int, DefId>& allStuff() const { return stuff_; }

private:
    // Laid floors are firm, sharp ground (Map::setFirm); the dirt and stone of old roads (visual.noTile) follows the land.
    void tellGround(int index, DefId floor);

    Map& map_;
    const DefDatabase& defs_;
    std::map<int, DefId> floors_;
    std::map<int, DefId> stuff_;  // only floors made of something
    uint64_t changes_ = 0;
};

}  // namespace colony
