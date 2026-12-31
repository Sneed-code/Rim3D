#include "ColonySim/UpperFloors.h"

#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Things.h"

namespace colony {

UpperFloors::UpperFloors(Map& map, Rooms& rooms, Things& things, Plants* plants)
    : map_(map), rooms_(rooms), things_(things), plants_(plants) {}

std::string UpperFloors::whyNotPlan(CellPos c) const {
    if (!map_.inBounds(c) || c.level < 1) {
        return "upper floors go on levels 1 to " + std::to_string(Map::kLevels - 1) + " of the map";
    }
    if (map_.upperFloor(c)) {
        return {};
    }
    if (map_.roof(CellPos{c.x, c.y, c.level - 1}) == Roof::Thick) {
        return "the mountain is in the way";
    }
    if (map_.stairwell(c)) {
        return "stairs go up through here: a ceiling can't cover them";
    }
    return {};
}

bool UpperFloors::supportedOrPlanned(CellPos c, const std::function<DefId(CellPos)>& plannedHolderAt) const {
    return map_.inBounds(c) && c.level >= 1 && rooms_.ceilingSupported(CellPos{c.x, c.y, c.level - 1}, &plannedHolderAt);
}

std::string UpperFloors::supportText() const {
    return "nothing holds it up: a ceiling goes on walls, and reaches at most " +
           std::to_string(rooms_.numbers().ceilingSupportCells) + " cells from a wall or column on the level below";
}

bool UpperFloors::supported(CellPos c) const {
    return map_.inBounds(c) && c.level >= 1 && rooms_.ceilingSupported(CellPos{c.x, c.y, c.level - 1});
}

std::string UpperFloors::whyNotLay(CellPos c) const {
    if (std::string why = whyNotPlan(c); !why.empty() || map_.upperFloor(c)) {
        return why;
    }
    const CellPos below{c.x, c.y, c.level - 1};
    if (!rooms_.ceilingSupported(below)) {
        return supportText();
    }
    return {};
}

std::string UpperFloors::whyNotRemove(CellPos c) const {
    if (!map_.upperFloor(c)) {
        return {};
    }
    if (map_.buildingAt(c) != kNoEntity) {
        return "a building stands on it";
    }
    if (!things_.itemsAt(c).empty()) {
        return "something lies on it";
    }
    const entt::registry& reg = things_.registry();
    for (const Entity pawn : reg.view<const Position, const Mover>()) {
        if (cellOf(reg.get<Position>(pawn)) == c) {
            return "someone stands on it";
        }
    }
    return {};
}

bool UpperFloors::lay(CellPos c, std::string* why) {
    std::string reason = whyNotLay(c);
    if (!reason.empty()) {
        if (why != nullptr) {
            *why = std::move(reason);
        }
        return false;
    }
    if (!map_.setUpperFloor(c, true)) {
        return false;
    }
    if (plants_ != nullptr) {
        plants_->remove(CellPos{c.x, c.y, 0});  // no light under a floor
    }
    // The floor runs parallel to the ground under it, so that ground is levelled (docs/design/levelling.md).
    if (map_.groundWalkable(CellPos{c.x, c.y, 0})) {
        map_.levelGround(CellRect{c.x, c.y, 1, 1, 0});
    }
    return true;
}

int UpperFloors::ceilingToRemove(int x, int y) const {
    for (int level = Map::kLevels - 1; level >= 1; --level) {
        const CellPos c{x, y, level};
        if (map_.upperFloor(c)) {
            return whyNotRemove(c).empty() ? level : 0;
        }
    }
    return 0;
}

std::string UpperFloors::whyNotMarkRemove(CellPos c, bool plannedCeiling) const {
    if (!map_.inBounds(c) || c.level < 1) {
        return "ceilings are on the levels above the ground";
    }
    if (plannedCeiling) {
        return {};
    }
    if (!map_.upperFloor(c)) {
        return "there is no ceiling there";
    }
    for (int level = c.level + 1; level < Map::kLevels; ++level) {
        if (map_.upperFloor(CellPos{c.x, c.y, level})) {
            return "take the ceiling above it off first";
        }
    }
    return whyNotRemove(c);
}

bool UpperFloors::remove(CellPos c, std::string* why) {
    std::string reason = whyNotRemove(c);
    if (!reason.empty()) {
        if (why != nullptr) {
            *why = std::move(reason);
        }
        return false;
    }
    return !map_.inBounds(c) || c.level < 1 || map_.setUpperFloor(c, false);
}

}  // namespace colony
