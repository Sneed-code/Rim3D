#include "ColonySim/Designations.h"

#include "ColonySim/Hash.h"
#include "ColonySim/Map.h"

namespace colony {

const char* designationKindName(DesignationKind kind) {
    switch (kind) {
        case DesignationKind::None: return "None";
        case DesignationKind::Mine: return "Mine";
        case DesignationKind::CutPlant: return "CutPlant";
        case DesignationKind::HarvestPlant: return "HarvestPlant";
        case DesignationKind::RemoveFloor: return "RemoveFloor";
        case DesignationKind::AddWindow: return "AddWindow";
        case DesignationKind::RemoveWindow: return "RemoveWindow";
        case DesignationKind::RemoveCeiling: return "RemoveCeiling";
    }
    return "?";
}

int Designations::indexOf(CellPos c) const {
    if ((c.level == Map::kSkyLevel || c.level == Map::kDeepLevel) && map_.inBounds(c)) {
        return map_.width() * map_.height() * (c.level == Map::kDeepLevel ? 2 : 1) + map_.index(c);
    }
    return map_.onGround(c) ? map_.index(c) : -1;
}

CellPos Designations::cellOf(int index) const {
    const int ground = map_.width() * map_.height();
    return index < ground ? map_.cellAt(index) : map_.cellAt(index % ground, index < 2 * ground ? Map::kSkyLevel : Map::kDeepLevel);
}

DesignationKind Designations::at(CellPos c) const {
    const int index = indexOf(c);
    if (index < 0) {
        return DesignationKind::None;
    }
    const auto it = marks_.find(index);
    return it == marks_.end() ? DesignationKind::None : it->second;
}

bool Designations::set(CellPos c, DesignationKind kind) {
    const int index = indexOf(c);
    if (index < 0) {
        return false;
    }
    if (kind == DesignationKind::None) {
        marks_.erase(index);
    } else {
        marks_[index] = kind;
    }
    return true;
}

size_t Designations::countOf(DesignationKind kind) const {
    size_t n = 0;
    for (const auto& mark : marks_) {
        n += mark.second == kind ? 1 : 0;
    }
    return n;
}

void Designations::hashState(StateHasher& h) const {
    h.add(static_cast<uint64_t>(marks_.size()));
    for (const auto& [cell, kind] : marks_) {
        h.add(cell);
        h.add(static_cast<int>(kind));
    }
}

bool Designations::restore(const std::vector<std::pair<int, DesignationKind>>& marks) {
    marks_.clear();
    for (const auto& [cell, kind] : marks) {
        if (kind == DesignationKind::None || cell < 0 || !map_.inBounds(cellOf(cell)) || indexOf(cellOf(cell)) != cell) {
            marks_.clear();
            return false;
        }
        marks_[cell] = kind;
    }
    return true;
}

}  // namespace colony
