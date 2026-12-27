// Venues: single big places of the city, each on its own oblong of ground (stadium, garrison; later ones the same way).
// A scene file lists them under "venues" ({"id", "type", "x", "y", "yaw"}); streets stop at their ground, no house stands on it, and one
// function per type puts the pieces, people and lamps there. To add a type: write its function (CityVenue<Name>.cpp), give it a
// row in the table in CityVenues.cpp, and its pieces a function in tools/citygen/district/venue_<name>.py.
// Design: docs/design/city-venues.md
#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/CityDistrict.h"

#include <string>
#include <vector>

namespace colony::district {

struct VenueInfo {
    std::string type;
    double halfWidth = 0.0;   // along the front, metres
    double halfDepth = 0.0;
    double halfGate = 0.0;    // the way in through the front; the street before it stays free this far either side
};

inline constexpr double kStationOwnM = 100.0;  // so far from its middle, either way, the big station's line is its own, level with the street

// Every type there is, with the ground it needs. The front looks along local -Y, as everywhere in the city.
COLONY_API const std::vector<VenueInfo>& venueTypes();
// Null when there is no such type.
COLONY_API const VenueInfo* findVenue(const std::string& type);
// The ground a venue takes: its type's, or its own blueprint's (type "Preset"). False when there is no such type.
COLONY_API bool venueGround(const Venue& v, VenueInfo& info);
// Takes out the pre-made buildings (Venue::preset) whose blueprint isn't there; `there` by the blueprints' names.
COLONY_API void keepPresets(Input& in, const std::vector<std::string>& there);
// True when a point lies on a venue's ground, `slack` metres more on every side.
COLONY_API bool onVenue(const Venue& v, double x, double y, double slack = 0.0);

}  // namespace colony::district
