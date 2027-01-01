// A way through streets and yards for a machine, where the one that people walk leads through a door or an alley (docs/design/riding.md).
#pragma once

#include "ColonySim/Map.h"
#include "ColonySim/Riding.h"

#include <vector>

namespace colony {

// Over squares of two metres with a metre and a half free round them, to the goal or as near to it as there is a way. Empty if it
// can't get nearer than it is.
std::vector<CellPos> rideFitting(const RidingSystem& riding, const Map& map, const Rider& rider, float x, float y, CellPos goal);

}  // namespace colony
