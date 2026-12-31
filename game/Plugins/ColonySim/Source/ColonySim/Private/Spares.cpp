#include "ColonySim/Spares.h"

#include "ColonySim/Health.h"
#include "ColonySim/Things.h"

namespace colony {

bool Spares::operator()(Entity by, Entity thing) const {
    if ((!friends && !built) || by == thing || !ours(by)) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    if (!reg.valid(thing) || !reg.all_of<Thing>(thing)) {
        return false;
    }
    if (reg.get<Thing>(thing).category != ThingCategory::Pawn) {
        return built;
    }
    const Health* h = reg.try_get<Health>(thing);
    return friends && (h == nullptr || !h->dead) && friend_ && friend_(by, thing);
}

bool Spares::ground(Entity by, CellPos cell) const {
    if (!buildings(by)) {
        return false;
    }
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            const CellPos near{cell.x + dx, cell.y + dy, cell.level};
            if (map_.inBounds(near) && (map_.buildingAt(near) != kNoEntity || !things_.itemsAt(near).empty())) {
                return true;
            }
        }
    }
    return false;
}

}  // namespace colony
