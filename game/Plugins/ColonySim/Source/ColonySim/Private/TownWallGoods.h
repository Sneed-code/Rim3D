// What a town keeps in store of the stuffs it is built of (docs/design/town-ai.md "Repairs").
#pragma once

#include "ColonySim/Defs.h"

#include <cstdint>
#include <map>
#include <string>

#include <entt/entity/registry.hpp>

namespace colony {

class Construction;
struct TownLifeRules;

// Goods for a few walls of every kind the town `townId` has standing, by def name.
std::map<std::string, int> townWallGoods(const entt::registry& reg, const Construction& construction, const DefDatabase& defs, const TownLifeRules& rules, uint32_t townId);

}  // namespace colony
