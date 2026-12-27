// Everything that stands along the railway, from the pieces in tools/citygen/district/rail_kit.py (docs/design/railway.md): track,
// bridges, small stops, the port's cranes and ships. Rules, not places: a pure function of the layout and a seed, so the solid shapes
// are the same after a load. The city's own station is a venue of the city (CityVenueStation.cpp).
#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/CityDistrict.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Railway.h"

#include <cstdint>

namespace colony {

// Whose the shapes along the railway are: nobody's building, like the city's own.
inline constexpr Entity kRailStandSolids = static_cast<Entity>(0xFFFFDu);

class DefDatabase;
class Floors;
class Map;

// What is there for good: stops, signals, the quay and its cranes. x, y, z in metres of the map, yaw as in the city.
COLONY_API district::Output railStands(const Map& map, const RailLayout& layout, const RailRules& rules, uint64_t seed);
// The track itself, its bridges, and the crossings where a road goes over it now (`beyondM`: this far past the map's edge, too).
COLONY_API district::Output railTrack(const Map& map, const DefDatabase& defs, const Floors& floors, const RailLayout& layout, uint64_t seed, float beyondM);
// The piers of the line where it runs high over the land, for their solid shapes: nobody walks through them.
COLONY_API district::Output railPiers(const Map& map, const DefDatabase& defs, const RailLayout& layout);
// Gives what stands there its solid shape, and shuts the cells nobody fits in. Returns the number of shapes.
COLONY_API int railSolids(Map& map, const DefDatabase& defs, const district::Output& stands);

}  // namespace colony
