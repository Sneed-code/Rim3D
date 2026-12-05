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
    return {};
}

bool UpperFloors::supported(CellPos c) const {
    return map_.inBounds(c) && c.level >= 1 && rooms_.roofSupported(CellPos{c.x, c.y, c.level - 1});
}

std::string UpperFloors::whyNotLay(CellPos c) const {
    if (std::string why = whyNotPlan(c); !why.empty() || map_.upperFloor(c)) {
        return why;
    }
    const CellPos below{c.x, c.y, c.level - 1};
    if (!rooms_.roofSupported(below)) {
        return "nothing holds it up: it needs a wall or column within " +
               std::to_string(static_cast<int>(rooms_.numbers().roofSupportRadius)) + " m on the level below";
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
