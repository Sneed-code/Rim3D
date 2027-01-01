// The city's named places one can fast travel to (docs/design/fast-travel.md); stampCity calls both, the result is CityGround::landmarks.
#pragma once

#include "ColonySim/CityDistrict.h"
#include "ColonySim/CityGround.h"

#include <string>
#include <vector>

namespace colony {

class DefDatabase;
class Map;

// Those of a scene, with the ground each takes and where one would stand before it. Ask before the world's roads and railways are added:
// they make open ground of some plots.
std::vector<CityLandmark> planCityLandmarks(const DefDatabase& defs, const std::string& scene, const district::Input& in, double ox, double oy);
// Puts each one's arrival on clear ground that can be walked to, and into `out`; the map must be finished.
void placeCityLandmarks(std::vector<CityLandmark> marks, const district::Input& in, Map& map, CityGround& out);

}  // namespace colony
