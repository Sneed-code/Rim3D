#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/ColdFlow.h"
#include "ColonySim/Entity.h"

#include <functional>
#include <vector>

namespace colony {

class CombatSystem;
class Map;
class Things;

// What a parcel of blown air or flame meets on a stretch (ColdFlow.h): walls, doors, trunks, furniture, people, ground, water, the
// ceiling under a roof, an energy dome. One rule for the cone of cold and for a dragon's breath.
using WindDome = std::function<bool(float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float& t)>;

// Only who could be in the way is looked at: everybody within `far` metres but the caster, in a fixed order.
COLONY_API std::vector<Entity> windNear(const Things& things, float x, float y, float far, Entity caster);

COLONY_API bool windMeets(const Things& things, const Map& map, const CombatSystem& combat, const WindDome& domes, Entity caster, int level,
                          const std::vector<Entity>& near, const cold::Vec& p, const cold::Vec& q, Entity last, cold::Met& met);

}  // namespace colony
