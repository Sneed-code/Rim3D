#include "ColonySim/Floors.h"

#include "ColonySim/Hash.h"
#include "ColonySim/Map.h"

namespace colony {

Floors::Floors(Map& map, const DefDatabase& defs) : map_(map), defs_(defs) {}

void Floors::tellGround(int index, DefId floor) {
    if (index < map_.width() * map_.height()) {  // ground cells come first (Map::surfaceIndex)
        map_.setFirm(map_.cellAt(index), Map::kFirmFloor, floor.valid() && !defs_.get(floor).flag("visual.noTile"));
    }
}

DefId Floors::at(CellPos c) const {
    if (!map_.surface(c)) {
        return DefId{};
    }
    const auto it = floors_.find(map_.surfaceIndex(c));
    return it == floors_.end() ? DefId{} : it->second;
}

DefId Floors::stuffAt(CellPos c) const {
    if (!map_.surface(c)) {
        return DefId{};
    }
    const auto it = stuff_.find(map_.surfaceIndex(c));
    return it == stuff_.end() ? DefId{} : it->second;
}

bool Floors::isFloorDef(DefId def) const {
    return def.valid() && def.value < defs_.size() && defs_.get(def).kind() == "Terrain" &&
           (defs_.get(def).text("designationCategory") == "Floors" || defs_.get(def).flag("kitFloor"));  // or a pre-made building's own
}

bool Floors::set(CellPos c, DefId floor, DefId stuff) {
    if (!map_.surface(c) || !map_.groundWalkable(c)) {
        return false;
    }
    const int index = map_.surfaceIndex(c);
    if (!floor.valid()) {
        stuff_.erase(index);
        if (floors_.erase(index) > 0) {
            tellGround(index, DefId{});
            ++changes_;
        }
        return true;
    }
    if (!isFloorDef(floor)) {
        return false;
    }
    const auto it = floors_.find(index);
    const auto old = stuff_.find(index);
    const DefId oldStuff = old == stuff_.end() ? DefId{} : old->second;
    if (it == floors_.end() || it->second != floor || oldStuff != stuff) {
        floors_[index] = floor;
        tellGround(index, floor);
        if (stuff.valid()) {
            stuff_[index] = stuff;
        } else {
            stuff_.erase(index);
        }
        ++changes_;
    }
    return true;
}

void Floors::hashState(StateHasher& h) const {
    h.add(static_cast<uint64_t>(floors_.size()));
    for (const auto& [index, def] : floors_) {
        h.add(index);
        h.add(def.value);
    }
    if (stuff_.empty()) {
        return;  // hashes as before stuff was kept
    }
    h.add(static_cast<uint64_t>(stuff_.size()));
    for (const auto& [index, def] : stuff_) {
        h.add(index);
        h.add(def.value);
    }
}

bool Floors::restore(const std::vector<std::pair<int, DefId>>& floors) {
    for (const auto& [index, def] : floors_) {
        tellGround(index, DefId{});
    }
    floors_.clear();
    stuff_.clear();
    ++changes_;
    for (const auto& [index, def] : floors) {
        if (index < 0 || index >= map_.surfaceCells() || !isFloorDef(def)) {
            floors_.clear();
            return false;
        }
        floors_[index] = def;
        tellGround(index, def);
    }
    return true;
}

void Floors::restoreStuff(const std::vector<std::pair<int, DefId>>& stuff) {
    for (const auto& [index, def] : stuff) {
        if (def.valid() && floors_.count(index) > 0) {
            stuff_[index] = def;
        }
    }
    ++changes_;
}

}  // namespace colony
